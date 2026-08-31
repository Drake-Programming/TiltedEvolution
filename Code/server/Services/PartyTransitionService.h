#pragma once

#include <Events/PacketEvent.h>
#include <Structs/PartyTransition.h>

struct World;
struct Player;
struct UpdateEvent;
struct PlayerLeaveEvent;
struct RequestPartyTransition;
struct PartyTransitionVoteRequest;
struct PartyTransitionReadyRequest;
struct RequestPartyMapMarkers;

struct PartyTransitionService
{
    PartyTransitionService(World& aWorld, entt::dispatcher& aDispatcher) noexcept;
    ~PartyTransitionService() noexcept = default;

    TP_NOCOPYMOVE(PartyTransitionService);

    void AbortParty(uint32_t aPartyId, PartyTransitionFailure aFailure) noexcept;
    [[nodiscard]] bool IsTransitionDoor(uint32_t aPartyId, const GameId& acDoorId, const Player* apSender) const noexcept;

private:
    enum class Phase : uint8_t
    {
        Voting,
        LeaderRendezvous,
        LeaderExecuting,
        Regrouping
    };

    struct Transaction
    {
        uint64_t Id{};
        uint64_t Deadline{};
        uint32_t PartyId{};
        uint32_t InitiatorId{};
        uint32_t LeaderId{};
        PartyTransitionKind Kind{PartyTransitionKind::TeleportDoor};
        Phase CurrentPhase{Phase::Voting};
        PartyTransitionTarget Target{};
        PartyTransitionTarget Source{};
        TiltedPhoques::Set<uint32_t> Members{};
        TiltedPhoques::Set<uint32_t> Approvals{};
        TiltedPhoques::Set<uint32_t> PendingRegroup{};
    };

    void OnUpdate(const UpdateEvent& acEvent) noexcept;
    void OnPlayerLeave(const PlayerLeaveEvent& acEvent) noexcept;
    void OnTransitionRequest(const PacketEvent<RequestPartyTransition>& acMessage) noexcept;
    void OnVoteRequest(const PacketEvent<PartyTransitionVoteRequest>& acMessage) noexcept;
    void OnReadyRequest(const PacketEvent<PartyTransitionReadyRequest>& acMessage) noexcept;
    void OnMapMarkersRequest(const PacketEvent<RequestPartyMapMarkers>& acMessage) noexcept;

    [[nodiscard]] std::optional<uint32_t> GetPartyId(const Player* apPlayer) const noexcept;
    [[nodiscard]] bool PopulatePlayerTarget(const Player* apPlayer, PartyTransitionTarget& aTarget) const noexcept;
    [[nodiscard]] Transaction* FindTransactionByPartyId(uint32_t aPartyId) noexcept;
    [[nodiscard]] Transaction* FindTransaction(const Player* apPlayer, uint64_t aTransitionId) noexcept;
    void BeginExecution(Transaction& aTransaction) noexcept;
    void ExecuteLeaderAction(Transaction& aTransaction) noexcept;
    void BeginRegroup(Transaction& aTransaction, const PartyTransitionTarget& acDestination) noexcept;
    void Complete(Transaction& aTransaction) noexcept;
    void Abort(Transaction& aTransaction, PartyTransitionFailure aFailure) noexcept;
    void SendCommand(
        const Transaction& acTransaction, Player* apPlayer, PartyTransitionCommand aCommand, const PartyTransitionTarget& acTarget,
        PartyTransitionFailure aFailure = PartyTransitionFailure::None) const noexcept;
    void BroadcastCommand(
        const Transaction& acTransaction, PartyTransitionCommand aCommand, const PartyTransitionTarget& acTarget,
        PartyTransitionFailure aFailure = PartyTransitionFailure::None) const noexcept;
    void BroadcastMapMarkers(uint32_t aPartyId) const noexcept;

    World& m_world;
    Map<uint32_t, Transaction> m_transactions{};
    uint64_t m_nextTransitionId{1};

    entt::scoped_connection m_updateConnection;
    entt::scoped_connection m_playerLeaveConnection;
    entt::scoped_connection m_transitionRequestConnection;
    entt::scoped_connection m_voteRequestConnection;
    entt::scoped_connection m_readyRequestConnection;
    entt::scoped_connection m_mapMarkersRequestConnection;
};
