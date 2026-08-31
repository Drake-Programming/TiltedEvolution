#pragma once

#include <Structs/PartyTransition.h>

struct World;
struct TransportService;
struct UpdateEvent;
struct DisconnectedEvent;
struct PartyLeftEvent;
struct PartyJoinedEvent;
struct NotifyPartyTransitionProposal;
struct NotifyPartyTransitionCommand;
struct NotifyPartyMapMarkers;
struct TESObjectREFR;

struct PartyTransitionService
{
    PartyTransitionService(World& aWorld, entt::dispatcher& aDispatcher, TransportService& aTransport) noexcept;
    ~PartyTransitionService() noexcept = default;

    TP_NOCOPYMOVE(PartyTransitionService);

    [[nodiscard]] bool TryRequestDoor(TESObjectREFR* apDoor) noexcept;
    [[nodiscard]] bool TryRequestFastTravel(TESObjectREFR* apMarker) noexcept;
    void Vote(uint64_t aTransitionId, bool aApprove) noexcept;

private:
    enum class WaitState : uint8_t
    {
        None,
        LeaderRendezvous,
        LeaderDestination,
        MemberRegroup
    };

    void OnUpdate(const UpdateEvent& acEvent) noexcept;
    void OnDisconnected(const DisconnectedEvent&) noexcept;
    void OnPartyLeft(const PartyLeftEvent&) noexcept;
    void OnPartyJoined(const PartyJoinedEvent&) noexcept;
    void OnProposal(const NotifyPartyTransitionProposal& acMessage) noexcept;
    void OnCommand(const NotifyPartyTransitionCommand& acMessage) noexcept;
    void OnMapMarkers(const NotifyPartyMapMarkers& acMessage) noexcept;

    [[nodiscard]] bool IsSafeToTransition(bool aAllowMapMenu = false) const noexcept;
    [[nodiscard]] bool CanLeaderFastTravel() const noexcept;
    [[nodiscard]] bool MovePlayer(const PartyTransitionTarget& acTarget) noexcept;
    [[nodiscard]] bool IsAtTarget(const PartyTransitionTarget& acTarget) const noexcept;
    [[nodiscard]] bool IsWorldStable() const noexcept;
    void StartWaiting(WaitState aState, const PartyTransitionTarget& acTarget) noexcept;
    void SendReady(PartyTransitionReadyStage aStage, PartyTransitionFailure aFailure = PartyTransitionFailure::None) noexcept;
    void SetLocked(bool aLocked) noexcept;
    void ClearTransition() noexcept;
    void ExecuteDoor(const PartyTransitionTarget& acTarget) noexcept;
    void ExecuteFastTravel(const PartyTransitionTarget& acTarget) noexcept;
    void ShowProposal(const NotifyPartyTransitionProposal& acMessage) const noexcept;
    void ScanAndSendMapMarkers(bool aSnapshot) noexcept;

    World& m_world;
    TransportService& m_transport;
    uint64_t m_transitionId{};
    PartyTransitionKind m_kind{PartyTransitionKind::TeleportDoor};
    PartyTransitionTarget m_waitTarget{};
    GameId m_sourceWorldSpaceId{};
    GameId m_sourceCellId{};
    Vector3_NetQuantize m_sourcePosition{};
    WaitState m_waitState{WaitState::None};
    std::chrono::steady_clock::time_point m_stableSince{};
    bool m_locked{};
    bool m_sawLoadingMenu{};
    std::chrono::steady_clock::time_point m_nextMapMarkerScan{};
    Set<GameId> m_lastSentMapMarkers{};

    entt::scoped_connection m_updateConnection;
    entt::scoped_connection m_disconnectedConnection;
    entt::scoped_connection m_partyLeftConnection;
    entt::scoped_connection m_partyJoinedConnection;
    entt::scoped_connection m_proposalConnection;
    entt::scoped_connection m_commandConnection;
    entt::scoped_connection m_mapMarkersConnection;
};
