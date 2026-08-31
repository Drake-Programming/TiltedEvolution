#include <Services/PartyTransitionService.h>

#include <Components.h>
#include <GameServer.h>
#include <World.h>

#include <Events/PlayerLeaveEvent.h>
#include <Events/UpdateEvent.h>

#include <Messages/NotifyPartyMapMarkers.h>
#include <Messages/NotifyPartyTransitionCommand.h>
#include <Messages/NotifyPartyTransitionProposal.h>
#include <Messages/PartyTransitionReadyRequest.h>
#include <Messages/PartyTransitionVoteRequest.h>
#include <Messages/RequestPartyMapMarkers.h>
#include <Messages/RequestPartyTransition.h>

namespace
{
constexpr uint64_t kVoteTimeoutMs = 20000;
constexpr uint64_t kExecutionTimeoutMs = 60000;
} // namespace

PartyTransitionService::PartyTransitionService(World& aWorld, entt::dispatcher& aDispatcher) noexcept
    : m_world(aWorld)
    , m_updateConnection(aDispatcher.sink<UpdateEvent>().connect<&PartyTransitionService::OnUpdate>(this))
    , m_playerLeaveConnection(aDispatcher.sink<PlayerLeaveEvent>().connect<&PartyTransitionService::OnPlayerLeave>(this))
    , m_transitionRequestConnection(aDispatcher.sink<PacketEvent<RequestPartyTransition>>().connect<&PartyTransitionService::OnTransitionRequest>(this))
    , m_voteRequestConnection(aDispatcher.sink<PacketEvent<PartyTransitionVoteRequest>>().connect<&PartyTransitionService::OnVoteRequest>(this))
    , m_readyRequestConnection(aDispatcher.sink<PacketEvent<PartyTransitionReadyRequest>>().connect<&PartyTransitionService::OnReadyRequest>(this))
    , m_mapMarkersRequestConnection(aDispatcher.sink<PacketEvent<RequestPartyMapMarkers>>().connect<&PartyTransitionService::OnMapMarkersRequest>(this))
{
}

std::optional<uint32_t> PartyTransitionService::GetPartyId(const Player* apPlayer) const noexcept
{
    if (!apPlayer || !apPlayer->GetParty().JoinedPartyId)
        return std::nullopt;
    return *apPlayer->GetParty().JoinedPartyId;
}

bool PartyTransitionService::PopulatePlayerTarget(const Player* apPlayer, PartyTransitionTarget& aTarget) const noexcept
{
    if (!apPlayer || !apPlayer->GetCharacter())
        return false;

    const auto entity = *apPlayer->GetCharacter();
    const auto* pMovement = m_world.try_get<MovementComponent>(entity);
    if (!pMovement)
        return false;

    const auto& cell = apPlayer->GetCellComponent();
    aTarget.WorldSpaceId = cell.WorldSpaceId;
    aTarget.CellId = cell.Cell;
    aTarget.Position = pMovement->Position;
    return true;
}

PartyTransitionService::Transaction* PartyTransitionService::FindTransactionByPartyId(const uint32_t aPartyId) noexcept
{
    if (!m_transactions.contains(aPartyId))
        return nullptr;
    return &m_transactions.at(aPartyId);
}

PartyTransitionService::Transaction* PartyTransitionService::FindTransaction(const Player* apPlayer, const uint64_t aTransitionId) noexcept
{
    const auto partyId = GetPartyId(apPlayer);
    if (!partyId)
        return nullptr;

    Transaction* pTransaction = FindTransactionByPartyId(*partyId);
    if (!pTransaction || pTransaction->Id != aTransitionId)
        return nullptr;
    return pTransaction;
}

void PartyTransitionService::OnTransitionRequest(const PacketEvent<RequestPartyTransition>& acMessage) noexcept
{
    auto reject = [&](const PartyTransitionFailure aFailure)
    {
        Transaction rejected{};
        rejected.Kind = acMessage.Packet.Kind;
        SendCommand(rejected, acMessage.pPlayer, PartyTransitionCommand::Abort, {}, aFailure);
    };

    if (!m_world.GetPartyService().IsPlayerInParty(acMessage.pPlayer))
    {
        reject(PartyTransitionFailure::PartyChanged);
        return;
    }

    if (!GameServer::Get()->IsPartyTransitionAuthorityEnabled())
    {
        reject(PartyTransitionFailure::InvalidPhase);
        return;
    }

    if ((acMessage.Packet.Kind != PartyTransitionKind::TeleportDoor && acMessage.Packet.Kind != PartyTransitionKind::WorldFastTravel) || !acMessage.Packet.Target.ReferenceId)
    {
        reject(PartyTransitionFailure::InvalidTarget);
        return;
    }

    const auto partyId = GetPartyId(acMessage.pPlayer);
    auto* pParty = m_world.GetPartyService().GetPlayerParty(acMessage.pPlayer);
    if (!partyId || !pParty)
    {
        reject(PartyTransitionFailure::PartyChanged);
        return;
    }

    if (m_transactions.contains(*partyId))
    {
        reject(PartyTransitionFailure::PartyBusy);
        return;
    }

    Transaction transaction{};
    transaction.Id = m_nextTransitionId++;
    if (transaction.Id == 0)
        transaction.Id = m_nextTransitionId++;
    transaction.PartyId = *partyId;
    transaction.InitiatorId = acMessage.pPlayer->GetId();
    transaction.LeaderId = pParty->LeaderPlayerId;
    transaction.Kind = acMessage.Packet.Kind;
    transaction.Target = acMessage.Packet.Target;
    transaction.Deadline = GameServer::Get()->GetTick() + kVoteTimeoutMs;
    if (!PopulatePlayerTarget(acMessage.pPlayer, transaction.Source))
    {
        reject(PartyTransitionFailure::UnsafeState);
        return;
    }

    for (Player* pPlayer : pParty->Members)
        transaction.Members.insert(pPlayer->GetId());
    transaction.Approvals.insert(transaction.InitiatorId);

    NotifyPartyTransitionProposal proposal{};
    proposal.TransitionId = transaction.Id;
    proposal.DeadlineTick = transaction.Deadline;
    proposal.InitiatorPlayerId = transaction.InitiatorId;
    proposal.LeaderPlayerId = transaction.LeaderId;
    proposal.Kind = transaction.Kind;
    proposal.Target = transaction.Target;

    const bool inserted = m_transactions.emplace(*partyId, std::move(transaction)).second;
    if (!inserted)
        return;

    Transaction* pTransaction = FindTransactionByPartyId(*partyId);
    if (!pTransaction)
        return;

    for (const uint32_t playerId : pTransaction->Members)
    {
        if (Player* pPlayer = m_world.GetPlayerManager().GetById(playerId))
            pPlayer->Send(proposal);
    }

    spdlog::info("Party transition {} proposed by player {} for party {}", pTransaction->Id, pTransaction->InitiatorId, pTransaction->PartyId);

    if (pTransaction->Approvals.size() == pTransaction->Members.size())
        BeginExecution(*pTransaction);
}

void PartyTransitionService::OnVoteRequest(const PacketEvent<PartyTransitionVoteRequest>& acMessage) noexcept
{
    Transaction* pTransaction = FindTransaction(acMessage.pPlayer, acMessage.Packet.TransitionId);
    if (!pTransaction || pTransaction->CurrentPhase != Phase::Voting || !pTransaction->Members.contains(acMessage.pPlayer->GetId()))
        return;

    if (!acMessage.Packet.Approve)
    {
        Abort(*pTransaction, acMessage.Packet.Failure == PartyTransitionFailure::None ? PartyTransitionFailure::Rejected : acMessage.Packet.Failure);
        return;
    }

    pTransaction->Approvals.insert(acMessage.pPlayer->GetId());
    if (pTransaction->Approvals.size() == pTransaction->Members.size())
        BeginExecution(*pTransaction);
}

void PartyTransitionService::BeginExecution(Transaction& aTransaction) noexcept
{
    Player* pLeader = m_world.GetPlayerManager().GetById(aTransaction.LeaderId);
    if (!pLeader)
    {
        Abort(aTransaction, PartyTransitionFailure::Disconnected);
        return;
    }

    aTransaction.Deadline = GameServer::Get()->GetTick() + kExecutionTimeoutMs;
    const auto& leaderCell = pLeader->GetCellComponent();
    const bool sameSource = leaderCell.Cell == aTransaction.Source.CellId && leaderCell.WorldSpaceId == aTransaction.Source.WorldSpaceId;
    if (aTransaction.LeaderId != aTransaction.InitiatorId && !sameSource)
    {
        aTransaction.CurrentPhase = Phase::LeaderRendezvous;
        SendCommand(aTransaction, pLeader, PartyTransitionCommand::LeaderRendezvous, aTransaction.Source);
        return;
    }

    ExecuteLeaderAction(aTransaction);
}

void PartyTransitionService::ExecuteLeaderAction(Transaction& aTransaction) noexcept
{
    Player* pLeader = m_world.GetPlayerManager().GetById(aTransaction.LeaderId);
    if (!pLeader)
    {
        Abort(aTransaction, PartyTransitionFailure::Disconnected);
        return;
    }

    aTransaction.CurrentPhase = Phase::LeaderExecuting;
    aTransaction.Deadline = GameServer::Get()->GetTick() + kExecutionTimeoutMs;
    const auto command = aTransaction.Kind == PartyTransitionKind::TeleportDoor ? PartyTransitionCommand::ExecuteDoor : PartyTransitionCommand::ExecuteFastTravel;
    SendCommand(aTransaction, pLeader, command, aTransaction.Target);
}

void PartyTransitionService::OnReadyRequest(const PacketEvent<PartyTransitionReadyRequest>& acMessage) noexcept
{
    Transaction* pTransaction = FindTransaction(acMessage.pPlayer, acMessage.Packet.TransitionId);
    if (!pTransaction)
        return;
    if (acMessage.Packet.Failure != PartyTransitionFailure::None)
    {
        Abort(*pTransaction, acMessage.Packet.Failure);
        return;
    }

    if (acMessage.Packet.Stage == PartyTransitionReadyStage::LeaderRendezvous)
    {
        if (pTransaction->CurrentPhase != Phase::LeaderRendezvous || acMessage.pPlayer->GetId() != pTransaction->LeaderId)
            return;
        ExecuteLeaderAction(*pTransaction);
        return;
    }

    if (acMessage.Packet.Stage == PartyTransitionReadyStage::LeaderDestination)
    {
        if (pTransaction->CurrentPhase != Phase::LeaderExecuting || acMessage.pPlayer->GetId() != pTransaction->LeaderId)
            return;
        if (!acMessage.Packet.Target.CellId && !acMessage.Packet.Target.WorldSpaceId)
        {
            Abort(*pTransaction, PartyTransitionFailure::LoadFailed);
            return;
        }
        BeginRegroup(*pTransaction, acMessage.Packet.Target);
        return;
    }

    if (acMessage.Packet.Stage == PartyTransitionReadyStage::MemberRegrouped && pTransaction->CurrentPhase == Phase::Regrouping)
    {
        pTransaction->PendingRegroup.erase(acMessage.pPlayer->GetId());
        if (pTransaction->PendingRegroup.empty())
            Complete(*pTransaction);
    }
}

void PartyTransitionService::BeginRegroup(Transaction& aTransaction, const PartyTransitionTarget& acDestination) noexcept
{
    aTransaction.CurrentPhase = Phase::Regrouping;
    aTransaction.Deadline = GameServer::Get()->GetTick() + kExecutionTimeoutMs;
    for (const uint32_t playerId : aTransaction.Members)
    {
        if (playerId == aTransaction.LeaderId)
            continue;
        if (Player* pPlayer = m_world.GetPlayerManager().GetById(playerId))
        {
            aTransaction.PendingRegroup.insert(playerId);
            SendCommand(aTransaction, pPlayer, PartyTransitionCommand::Regroup, acDestination);
        }
    }

    if (aTransaction.PendingRegroup.empty())
        Complete(aTransaction);
}

void PartyTransitionService::Complete(Transaction& aTransaction) noexcept
{
    const auto partyId = aTransaction.PartyId;
    BroadcastCommand(aTransaction, PartyTransitionCommand::Complete, {});
    spdlog::info("Party transition {} completed for party {}", aTransaction.Id, partyId);
    m_transactions.erase(partyId);
}

void PartyTransitionService::Abort(Transaction& aTransaction, const PartyTransitionFailure aFailure) noexcept
{
    const auto partyId = aTransaction.PartyId;
    BroadcastCommand(aTransaction, PartyTransitionCommand::Abort, {}, aFailure);
    spdlog::info("Party transition {} aborted for party {} with reason {}", aTransaction.Id, partyId, static_cast<uint8_t>(aFailure));
    m_transactions.erase(partyId);
}

void PartyTransitionService::AbortParty(const uint32_t aPartyId, const PartyTransitionFailure aFailure) noexcept
{
    if (Transaction* pTransaction = FindTransactionByPartyId(aPartyId))
        Abort(*pTransaction, aFailure);
}

void PartyTransitionService::OnUpdate(const UpdateEvent&) noexcept
{
    const uint64_t now = GameServer::Get()->GetTick();
    Vector<uint32_t> expired{};
    for (const auto& [partyId, transaction] : m_transactions)
    {
        if (now >= transaction.Deadline)
            expired.push_back(partyId);
    }
    for (const uint32_t partyId : expired)
    {
        Transaction* pTransaction = FindTransactionByPartyId(partyId);
        if (!pTransaction)
            continue;
        const auto failure = pTransaction->CurrentPhase == Phase::Voting ? PartyTransitionFailure::VoteTimeout : PartyTransitionFailure::ExecutionTimeout;
        Abort(*pTransaction, failure);
    }
}

void PartyTransitionService::OnPlayerLeave(const PlayerLeaveEvent& acEvent) noexcept
{
    if (const auto partyId = GetPartyId(acEvent.pPlayer))
        AbortParty(*partyId, PartyTransitionFailure::Disconnected);
}

void PartyTransitionService::SendCommand(
    const Transaction& acTransaction, Player* apPlayer, const PartyTransitionCommand aCommand, const PartyTransitionTarget& acTarget,
    const PartyTransitionFailure aFailure) const noexcept
{
    if (!apPlayer)
        return;
    NotifyPartyTransitionCommand command{};
    command.TransitionId = acTransaction.Id;
    command.Command = aCommand;
    command.Kind = acTransaction.Kind;
    command.Failure = aFailure;
    command.Target = acTarget;
    apPlayer->Send(command);
}

void PartyTransitionService::BroadcastCommand(
    const Transaction& acTransaction, const PartyTransitionCommand aCommand, const PartyTransitionTarget& acTarget, const PartyTransitionFailure aFailure) const noexcept
{
    for (const uint32_t playerId : acTransaction.Members)
        SendCommand(acTransaction, m_world.GetPlayerManager().GetById(playerId), aCommand, acTarget, aFailure);
}

bool PartyTransitionService::IsTransitionDoor(const uint32_t aPartyId, const GameId& acDoorId, const Player* apSender) const noexcept
{
    const auto it = m_transactions.find(aPartyId);
    if (it == m_transactions.end())
        return false;
    const auto& transaction = it->second;
    return transaction.Kind == PartyTransitionKind::TeleportDoor && transaction.CurrentPhase == Phase::LeaderExecuting &&
           transaction.LeaderId == (apSender ? apSender->GetId() : 0) && transaction.Target.ReferenceId == acDoorId;
}

void PartyTransitionService::OnMapMarkersRequest(const PacketEvent<RequestPartyMapMarkers>& acMessage) noexcept
{
    if (!GameServer::Get()->IsPartyTransitionAuthorityEnabled())
        return;
    const auto partyId = GetPartyId(acMessage.pPlayer);
    auto* pParty = m_world.GetPartyService().GetPlayerParty(acMessage.pPlayer);
    if (!partyId || !pParty)
        return;
    for (const auto& marker : acMessage.Packet.Markers)
    {
        if (marker)
            pParty->MapMarkers.insert(marker);
    }
    BroadcastMapMarkers(*partyId);
}

void PartyTransitionService::BroadcastMapMarkers(const uint32_t aPartyId) const noexcept
{
    const auto* pParty = m_world.GetPartyService().GetById(aPartyId);
    if (!pParty)
        return;
    NotifyPartyMapMarkers notify{};
    notify.Markers.assign(pParty->MapMarkers.begin(), pParty->MapMarkers.end());
    for (Player* pPlayer : pParty->Members)
        pPlayer->Send(notify);
}
