#include <Services/PartyTransitionService.h>

#include <Services/OverlayService.h>
#include <Services/PartyService.h>
#include <Services/TransportService.h>

#include <Events/DisconnectedEvent.h>
#include <Events/PartyLeftEvent.h>
#include <Events/PartyJoinedEvent.h>
#include <Events/UpdateEvent.h>

#include <Messages/NotifyPartyMapMarkers.h>
#include <Messages/NotifyPartyTransitionCommand.h>
#include <Messages/NotifyPartyTransitionProposal.h>
#include <Messages/PartyTransitionReadyRequest.h>
#include <Messages/PartyTransitionVoteRequest.h>
#include <Messages/RequestPartyTransition.h>
#include <Messages/RequestPartyMapMarkers.h>

#include <OverlayApp.hpp>
#include <Structs/GridCellCoords.h>

#include <AI/Movement/PlayerControls.h>
#include <ExtraData/ExtraMapMarker.h>
#include <Forms/TESObjectCELL.h>
#include <Forms/TESWorldSpace.h>
#include <Forms/ActorValueInfo.h>
#include <Games/Skyrim/Interface/UI.h>
#include <PlayerCharacter.h>
#include <Services/PapyrusService.h>
#include <TESObjectREFR.h>
#include <VersionDb.h>
#include <World.h>

namespace
{
constexpr auto kStableWorldDelay = 500ms;
constexpr auto kMapMarkerScanInterval = 1s;
} // namespace

PartyTransitionService::PartyTransitionService(World& aWorld, entt::dispatcher& aDispatcher, TransportService& aTransport) noexcept
    : m_world(aWorld)
    , m_transport(aTransport)
    , m_updateConnection(aDispatcher.sink<UpdateEvent>().connect<&PartyTransitionService::OnUpdate>(this))
    , m_disconnectedConnection(aDispatcher.sink<DisconnectedEvent>().connect<&PartyTransitionService::OnDisconnected>(this))
    , m_partyLeftConnection(aDispatcher.sink<PartyLeftEvent>().connect<&PartyTransitionService::OnPartyLeft>(this))
    , m_partyJoinedConnection(aDispatcher.sink<PartyJoinedEvent>().connect<&PartyTransitionService::OnPartyJoined>(this))
    , m_proposalConnection(aDispatcher.sink<NotifyPartyTransitionProposal>().connect<&PartyTransitionService::OnProposal>(this))
    , m_commandConnection(aDispatcher.sink<NotifyPartyTransitionCommand>().connect<&PartyTransitionService::OnCommand>(this))
    , m_mapMarkersConnection(aDispatcher.sink<NotifyPartyMapMarkers>().connect<&PartyTransitionService::OnMapMarkers>(this))
{
}

bool PartyTransitionService::TryRequestFastTravel(TESObjectREFR* apMarker) noexcept
{
    if (!apMarker || !m_transport.IsConnected() || !m_world.GetServerSettings().PartyTransitionAuthority || !m_world.GetPartyService().IsInParty())
        return false;

    const auto* pExtraMarker = static_cast<ExtraMapMarker*>(apMarker->extraData.GetByType(ExtraDataType::MapMarker));
    if (!pExtraMarker || !pExtraMarker->MarkerData || !(pExtraMarker->MarkerData->Flags & MapMarkerData::CanTravelTo))
        return false;

    if (m_transitionId != 0 || m_locked)
    {
        m_world.GetOverlayService().SendSystemMessage("A party transition is already active.");
        return true;
    }

    if (!IsSafeToTransition(true))
    {
        m_world.GetOverlayService().SendSystemMessage("Party travel is unavailable while combat, death, or loading is active.");
        return true;
    }

    if (m_world.GetPartyService().IsLeader() && !CanLeaderFastTravel())
    {
        m_world.GetOverlayService().SendSystemMessage("The party leader cannot fast travel right now.");
        return true;
    }

    RequestPartyTransition request{};
    request.Kind = PartyTransitionKind::WorldFastTravel;
    if (!m_world.GetModSystem().GetServerModId(apMarker->formID, request.Target.ReferenceId))
    {
        m_world.GetOverlayService().SendSystemMessage("This map marker cannot be identified by the server.");
        return true;
    }
    if (const auto* pCell = apMarker->GetParentCellEx())
        m_world.GetModSystem().GetServerModId(pCell->formID, request.Target.CellId);
    if (const auto* pWorldSpace = apMarker->GetWorldSpace())
        m_world.GetModSystem().GetServerModId(pWorldSpace->formID, request.Target.WorldSpaceId);
    request.Target.Position = apMarker->position;
    if (const char* pName = pExtraMarker->MarkerData->Name.value.AsAscii())
        request.Target.Name = pName;

    SetLocked(true);
    if (!m_transport.Send(request))
        ClearTransition();
    return true;
}

bool PartyTransitionService::TryRequestDoor(TESObjectREFR* apDoor) noexcept
{
    if (!apDoor || !m_transport.IsConnected() || !m_world.GetServerSettings().PartyTransitionAuthority || !m_world.GetPartyService().IsInParty())
        return false;

    if (m_transitionId != 0 || m_locked)
    {
        m_world.GetOverlayService().SendSystemMessage("A party transition is already active.");
        return true;
    }

    if (!IsSafeToTransition())
    {
        m_world.GetOverlayService().SendSystemMessage("Party travel is unavailable while combat, death, or loading is active.");
        return true;
    }

    RequestPartyTransition request{};
    request.Kind = PartyTransitionKind::TeleportDoor;
    if (!m_world.GetModSystem().GetServerModId(apDoor->formID, request.Target.ReferenceId))
    {
        m_world.GetOverlayService().SendSystemMessage("This door cannot be identified by the server.");
        return true;
    }

    if (const auto* pCell = apDoor->GetParentCellEx())
        m_world.GetModSystem().GetServerModId(pCell->formID, request.Target.CellId);
    if (const auto* pWorldSpace = apDoor->GetWorldSpace())
        m_world.GetModSystem().GetServerModId(pWorldSpace->formID, request.Target.WorldSpaceId);
    request.Target.Position = apDoor->position;
    request.Target.Name = apDoor->GetName();

    SetLocked(true);
    if (!m_transport.Send(request))
        ClearTransition();
    return true;
}

void PartyTransitionService::Vote(const uint64_t aTransitionId, const bool aApprove) noexcept
{
    if (m_transitionId != aTransitionId)
        return;
    PartyTransitionVoteRequest request{};
    request.TransitionId = aTransitionId;
    request.Approve = aApprove;
    request.Failure = aApprove ? PartyTransitionFailure::None : PartyTransitionFailure::Rejected;
    m_transport.Send(request);
}

bool PartyTransitionService::IsSafeToTransition(const bool aAllowMapMenu) const noexcept
{
    const auto* pPlayer = PlayerCharacter::Get();
    if (!pPlayer || !pPlayer->parentCell || pPlayer->IsDead() || pPlayer->IsInCombat() || pPlayer->actorState.IsBleedingOut())
        return false;

    const auto* pUI = UI::Get();
    if (!pUI || pUI->GetMenuOpen("Loading Menu"))
        return false;

    constexpr const char* blockingMenus[]{"Dialogue Menu", "ContainerMenu", "InventoryMenu", "MagicMenu",      "Lockpicking Menu", "Sleep/Wait Menu",
                                          "Journal Menu",  "Crafting Menu", "BarterMenu",    "MessageBoxMenu", "Console"};
    for (const char* pMenu : blockingMenus)
    {
        if (pUI->GetMenuOpen(pMenu))
            return false;
    }
    return aAllowMapMenu || !pUI->GetMenuOpen("MapMenu");
}

bool PartyTransitionService::CanLeaderFastTravel() const noexcept
{
    const auto* pPlayer = PlayerCharacter::Get();
    if (!pPlayer || pPlayer->GetActorValue(ActorValueInfo::kInventoryWeight) > pPlayer->GetActorValue(ActorValueInfo::kCarryWeight))
        return false;

    GLOBAL_PAPYRUS_FUNCTION(bool, Game, IsFastTravelEnabled);
    return s_pIsFastTravelEnabled();
}

void PartyTransitionService::OnProposal(const NotifyPartyTransitionProposal& acMessage) noexcept
{
    if (m_transitionId != 0 && m_transitionId != acMessage.TransitionId)
    {
        PartyTransitionVoteRequest reject{};
        reject.TransitionId = acMessage.TransitionId;
        reject.Failure = PartyTransitionFailure::PartyBusy;
        m_transport.Send(reject);
        return;
    }

    m_transitionId = acMessage.TransitionId;
    m_kind = acMessage.Kind;
    SetLocked(true);

    const bool leaderCannotFastTravel =
        acMessage.Kind == PartyTransitionKind::WorldFastTravel && acMessage.LeaderPlayerId == m_transport.GetLocalPlayerId() && !CanLeaderFastTravel();
    if (!IsSafeToTransition() || leaderCannotFastTravel)
    {
        PartyTransitionVoteRequest reject{};
        reject.TransitionId = acMessage.TransitionId;
        reject.Failure = leaderCannotFastTravel ? PartyTransitionFailure::LeaderRestricted : PartyTransitionFailure::UnsafeState;
        m_transport.Send(reject);
        return;
    }

    ShowProposal(acMessage);
}

void PartyTransitionService::ShowProposal(const NotifyPartyTransitionProposal& acMessage) const noexcept
{
    auto* pOverlay = m_world.GetOverlayService().GetOverlayApp();
    if (!pOverlay)
        return;
    auto pArguments = CefListValue::Create();
    pArguments->SetDouble(0, static_cast<double>(acMessage.TransitionId));
    pArguments->SetInt(1, acMessage.InitiatorPlayerId);
    pArguments->SetInt(2, static_cast<int>(acMessage.Kind));
    pArguments->SetString(3, acMessage.Target.Name.c_str());
    pArguments->SetBool(4, acMessage.InitiatorPlayerId == m_transport.GetLocalPlayerId());
    pOverlay->ExecuteAsync("partyTransitionProposal", pArguments);
}

void PartyTransitionService::OnCommand(const NotifyPartyTransitionCommand& acMessage) noexcept
{
    if (acMessage.Command == PartyTransitionCommand::Abort && acMessage.TransitionId == 0)
    {
        ClearTransition();
        m_world.GetOverlayService().SendSystemMessage(fmt::format("Party travel could not start (reason {}).", static_cast<uint8_t>(acMessage.Failure)));
        return;
    }
    if (m_transitionId != 0 && acMessage.TransitionId != m_transitionId)
        return;

    m_transitionId = acMessage.TransitionId;
    m_kind = acMessage.Kind;

    switch (acMessage.Command)
    {
    case PartyTransitionCommand::LeaderRendezvous:
        if (!MovePlayer(acMessage.Target))
            SendReady(PartyTransitionReadyStage::LeaderRendezvous, PartyTransitionFailure::LoadFailed);
        else
            StartWaiting(WaitState::LeaderRendezvous, acMessage.Target);
        break;
    case PartyTransitionCommand::ExecuteDoor: ExecuteDoor(acMessage.Target); break;
    case PartyTransitionCommand::ExecuteFastTravel: ExecuteFastTravel(acMessage.Target); break;
    case PartyTransitionCommand::Regroup:
        if (!MovePlayer(acMessage.Target))
            SendReady(PartyTransitionReadyStage::MemberRegrouped, PartyTransitionFailure::LoadFailed);
        else
            StartWaiting(WaitState::MemberRegroup, acMessage.Target);
        break;
    case PartyTransitionCommand::Complete:
        m_world.GetOverlayService().SendSystemMessage("Party travel completed.");
        ClearTransition();
        break;
    case PartyTransitionCommand::Abort:
        m_world.GetOverlayService().SendSystemMessage(fmt::format("Party travel was canceled (reason {}).", static_cast<uint8_t>(acMessage.Failure)));
        ClearTransition();
        break;
    default: break;
    }
}

void PartyTransitionService::ExecuteFastTravel(const PartyTransitionTarget& acTarget) noexcept
{
    auto* pPlayer = PlayerCharacter::Get();
    auto* pMarker = Cast<TESObjectREFR>(TESForm::GetById(m_world.GetModSystem().GetGameId(acTarget.ReferenceId)));
    if (!pPlayer || !pPlayer->parentCell || !pMarker)
    {
        SendReady(PartyTransitionReadyStage::LeaderDestination, PartyTransitionFailure::InvalidTarget);
        return;
    }
    if (!CanLeaderFastTravel())
    {
        SendReady(PartyTransitionReadyStage::LeaderDestination, PartyTransitionFailure::LeaderRestricted);
        return;
    }

    m_world.GetModSystem().GetServerModId(pPlayer->parentCell->formID, m_sourceCellId);
    m_sourcePosition = pPlayer->position;
    if (const auto* pWorldSpace = pPlayer->GetWorldSpace())
        m_world.GetModSystem().GetServerModId(pWorldSpace->formID, m_sourceWorldSpaceId);
    else
        m_sourceWorldSpaceId = {};

    StartWaiting(WaitState::LeaderDestination, acTarget);

    GLOBAL_PAPYRUS_FUNCTION(void, Game, FastTravel, TESObjectREFR*);
    s_pFastTravel(pMarker);
}

void PartyTransitionService::ExecuteDoor(const PartyTransitionTarget& acTarget) noexcept
{
    auto* pPlayer = PlayerCharacter::Get();
    if (!pPlayer || !pPlayer->parentCell)
    {
        SendReady(PartyTransitionReadyStage::LeaderDestination, PartyTransitionFailure::UnsafeState);
        return;
    }

    m_world.GetModSystem().GetServerModId(pPlayer->parentCell->formID, m_sourceCellId);
    m_sourcePosition = pPlayer->position;
    if (const auto* pWorldSpace = pPlayer->GetWorldSpace())
        m_world.GetModSystem().GetServerModId(pWorldSpace->formID, m_sourceWorldSpaceId);
    else
        m_sourceWorldSpaceId = {};

    const uint32_t doorId = m_world.GetModSystem().GetGameId(acTarget.ReferenceId);
    auto* pDoor = Cast<TESObjectREFR>(TESForm::GetById(doorId));
    if (!pDoor || pDoor->GetParentCellEx() != pPlayer->parentCell)
    {
        SendReady(PartyTransitionReadyStage::LeaderDestination, PartyTransitionFailure::InvalidTarget);
        return;
    }

    m_waitState = WaitState::LeaderDestination;
    m_sawLoadingMenu = false;
    m_stableSince = {};
    pDoor->Activate(pPlayer, 0, nullptr, 1, 0);
}

bool PartyTransitionService::MovePlayer(const PartyTransitionTarget& acTarget) noexcept
{
    TESObjectCELL* pCell = nullptr;
    if (!acTarget.WorldSpaceId)
    {
        pCell = Cast<TESObjectCELL>(TESForm::GetById(m_world.GetModSystem().GetGameId(acTarget.CellId)));
    }
    else
    {
        auto* pWorldSpace = Cast<TESWorldSpace>(TESForm::GetById(m_world.GetModSystem().GetGameId(acTarget.WorldSpaceId)));
        if (pWorldSpace)
        {
            const auto coords = GridCellCoords::CalculateGridCellCoords(acTarget.Position);
            pCell = pWorldSpace->LoadCell(coords.X, coords.Y);
        }
    }
    if (!pCell)
        return false;
    PlayerCharacter::Get()->MoveTo(pCell, acTarget.Position);
    return true;
}

bool PartyTransitionService::IsAtTarget(const PartyTransitionTarget& acTarget) const noexcept
{
    const auto* pPlayer = PlayerCharacter::Get();
    if (!pPlayer || !pPlayer->parentCell)
        return false;
    GameId cell{};
    GameId world{};
    m_world.GetModSystem().GetServerModId(pPlayer->parentCell->formID, cell);
    if (const auto* pWorldSpace = pPlayer->GetWorldSpace())
        m_world.GetModSystem().GetServerModId(pWorldSpace->formID, world);
    return cell == acTarget.CellId && world == acTarget.WorldSpaceId;
}

bool PartyTransitionService::IsWorldStable() const noexcept
{
    auto* pPlayer = PlayerCharacter::Get();
    return pPlayer && pPlayer->parentCell && pPlayer->GetNiNode() && !UI::Get()->GetMenuOpen("Loading Menu");
}

void PartyTransitionService::StartWaiting(const WaitState aState, const PartyTransitionTarget& acTarget) noexcept
{
    m_waitState = aState;
    m_waitTarget = acTarget;
    m_stableSince = {};
    m_sawLoadingMenu = UI::Get()->GetMenuOpen("Loading Menu");
}

void PartyTransitionService::OnUpdate(const UpdateEvent&) noexcept
{
    const auto now = std::chrono::steady_clock::now();
    if (m_world.GetServerSettings().PartyTransitionAuthority && m_world.GetPartyService().IsInParty() && now >= m_nextMapMarkerScan)
    {
        m_nextMapMarkerScan = now + kMapMarkerScanInterval;
        ScanAndSendMapMarkers(false);
    }

    if (m_waitState == WaitState::None)
        return;

    if (UI::Get()->GetMenuOpen("Loading Menu"))
    {
        m_sawLoadingMenu = true;
        m_stableSince = {};
        return;
    }

    bool atDestination = false;
    if (m_waitState == WaitState::LeaderDestination)
    {
        const auto* pPlayer = PlayerCharacter::Get();
        if (pPlayer && pPlayer->parentCell)
        {
            GameId cell{};
            GameId world{};
            m_world.GetModSystem().GetServerModId(pPlayer->parentCell->formID, cell);
            if (const auto* pWorldSpace = pPlayer->GetWorldSpace())
                m_world.GetModSystem().GetServerModId(pWorldSpace->formID, world);
            const bool moved = glm::distance(static_cast<const glm::vec3&>(pPlayer->position), static_cast<const glm::vec3&>(m_sourcePosition)) > 128.f;
            if (m_kind == PartyTransitionKind::WorldFastTravel)
                atDestination = m_sawLoadingMenu && (cell != m_sourceCellId || world != m_sourceWorldSpaceId || moved);
            else
                atDestination =
                    (m_sawLoadingMenu && (cell != m_sourceCellId || world != m_sourceWorldSpaceId)) || (cell == m_sourceCellId && world == m_sourceWorldSpaceId && moved);
        }
    }
    else
    {
        atDestination = IsAtTarget(m_waitTarget);
    }

    if (!atDestination || !IsWorldStable())
    {
        m_stableSince = {};
        return;
    }

    if (m_stableSince == std::chrono::steady_clock::time_point{})
    {
        m_stableSince = now;
        return;
    }
    if (now - m_stableSince < kStableWorldDelay)
        return;

    const auto completedState = m_waitState;
    m_waitState = WaitState::None;
    if (completedState == WaitState::LeaderRendezvous)
        SendReady(PartyTransitionReadyStage::LeaderRendezvous);
    else if (completedState == WaitState::LeaderDestination)
        SendReady(PartyTransitionReadyStage::LeaderDestination);
    else if (completedState == WaitState::MemberRegroup)
        SendReady(PartyTransitionReadyStage::MemberRegrouped);
}

void PartyTransitionService::SendReady(const PartyTransitionReadyStage aStage, const PartyTransitionFailure aFailure) noexcept
{
    PartyTransitionReadyRequest request{};
    request.TransitionId = m_transitionId;
    request.Stage = aStage;
    request.Failure = aFailure;
    if (aFailure == PartyTransitionFailure::None)
    {
        const auto* pPlayer = PlayerCharacter::Get();
        if (pPlayer && pPlayer->parentCell)
        {
            m_world.GetModSystem().GetServerModId(pPlayer->parentCell->formID, request.Target.CellId);
            if (const auto* pWorldSpace = pPlayer->GetWorldSpace())
                m_world.GetModSystem().GetServerModId(pWorldSpace->formID, request.Target.WorldSpaceId);
            request.Target.Position = pPlayer->position;
        }
    }
    m_transport.Send(request);
}

void PartyTransitionService::SetLocked(const bool aLocked) noexcept
{
    if (m_locked == aLocked)
        return;
    m_locked = aLocked;
    if (auto* pControls = PlayerControls::GetInstance())
    {
        pControls->SetBlockPlayerInput(aLocked);
        pControls->SetEnabled(!aLocked);
    }
}

void PartyTransitionService::ClearTransition() noexcept
{
    if (m_transitionId != 0)
    {
        if (auto* pOverlay = m_world.GetOverlayService().GetOverlayApp())
        {
            auto pArguments = CefListValue::Create();
            pArguments->SetDouble(0, static_cast<double>(m_transitionId));
            pOverlay->ExecuteAsync("partyTransitionResolved", pArguments);
        }
    }
    m_transitionId = 0;
    m_waitState = WaitState::None;
    m_stableSince = {};
    m_sawLoadingMenu = false;
    SetLocked(false);
}

void PartyTransitionService::OnDisconnected(const DisconnectedEvent&) noexcept
{
    ClearTransition();
}

void PartyTransitionService::OnPartyLeft(const PartyLeftEvent&) noexcept
{
    m_lastSentMapMarkers.clear();
    ClearTransition();
}

void PartyTransitionService::OnPartyJoined(const PartyJoinedEvent&) noexcept
{
    m_lastSentMapMarkers.clear();
    ScanAndSendMapMarkers(true);
}

void PartyTransitionService::ScanAndSendMapMarkers(const bool aSnapshot) noexcept
{
    auto* pPlayer = PlayerCharacter::Get();
    if (!pPlayer || !m_transport.IsConnected() || !m_world.GetPartyService().IsInParty())
        return;

    int major{}, minor{}, revision{}, build{};
    VersionDb::Get().GetExecutableVersion(major, minor, revision, build);
    const bool isPost1170Layout = major > 1 || (major == 1 && (minor > 7 || (minor == 7 && revision >= 99)));
    const auto markerOffset = isPost1170Layout ? 0x508 : 0x500;
    const auto* pMarkers = reinterpret_cast<const GameArray<uint32_t>*>(reinterpret_cast<const uint8_t*>(pPlayer) + markerOffset);
    if (!pMarkers || pMarkers->length > 16384 || (pMarkers->length != 0 && !pMarkers->data))
        return;

    Set<GameId> discovered{};
    for (uint32_t i = 0; i < pMarkers->length; ++i)
    {
        const uint32_t handle = pMarkers->data[i];
        auto* pMarker = TESObjectREFR::GetByHandle(handle);
        if (!pMarker)
            continue;
        const auto* pExtraMarker = static_cast<ExtraMapMarker*>(pMarker->extraData.GetByType(ExtraDataType::MapMarker));
        if (!pExtraMarker || !pExtraMarker->MarkerData || !(pExtraMarker->MarkerData->Flags & MapMarkerData::CanTravelTo))
            continue;
        GameId markerId{};
        if (m_world.GetModSystem().GetServerModId(pMarker->formID, markerId))
            discovered.insert(markerId);
    }

    if (!aSnapshot && discovered == m_lastSentMapMarkers)
        return;

    RequestPartyMapMarkers request{};
    request.IsSnapshot = aSnapshot;
    request.Markers.assign(discovered.begin(), discovered.end());
    if (m_transport.Send(request))
        m_lastSentMapMarkers = std::move(discovered);
}

void PartyTransitionService::OnMapMarkers(const NotifyPartyMapMarkers& acMessage) noexcept
{
    for (const auto& markerId : acMessage.Markers)
    {
        auto* pMarker = Cast<TESObjectREFR>(TESForm::GetById(m_world.GetModSystem().GetGameId(markerId)));
        if (!pMarker || !pMarker->extraData.Contains(ExtraDataType::MapMarker))
            continue;
        pMarker->AddToMap(true);
        pMarker->EnableFastTravel(true);
        m_lastSentMapMarkers.insert(markerId);
    }
}
