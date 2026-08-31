#pragma once

#include <Structs/GameId.h>
#include <Structs/Vector3_NetQuantize.h>

using TiltedPhoques::String;

enum class PartyTransitionKind : uint8_t
{
    TeleportDoor,
    WorldFastTravel
};

enum class PartyTransitionCommand : uint8_t
{
    Lock,
    LeaderRendezvous,
    ExecuteDoor,
    ExecuteFastTravel,
    Regroup,
    Complete,
    Abort
};

enum class PartyTransitionReadyStage : uint8_t
{
    LeaderRendezvous,
    LeaderDestination,
    MemberRegrouped
};

enum class PartyTransitionFailure : uint8_t
{
    None,
    Rejected,
    VoteTimeout,
    ExecutionTimeout,
    PartyBusy,
    UnsafeState,
    InvalidTarget,
    LeaderRestricted,
    LoadFailed,
    Disconnected,
    PartyChanged,
    InvalidPhase
};

struct PartyTransitionTarget
{
    bool operator==(const PartyTransitionTarget& acRhs) const noexcept;

    void Serialize(TiltedPhoques::Buffer::Writer& aWriter) const noexcept;
    void Deserialize(TiltedPhoques::Buffer::Reader& aReader) noexcept;

    GameId ReferenceId{};
    GameId WorldSpaceId{};
    GameId CellId{};
    Vector3_NetQuantize Position{};
    String Name{};
};
