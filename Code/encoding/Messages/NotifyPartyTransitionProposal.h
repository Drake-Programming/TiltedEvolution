#pragma once

#include "Message.h"
#include <Structs/PartyTransition.h>

struct NotifyPartyTransitionProposal final : ServerMessage
{
    static constexpr ServerOpcode Opcode = kNotifyPartyTransitionProposal;

    NotifyPartyTransitionProposal()
        : ServerMessage(Opcode)
    {
    }

    void SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept override;
    void DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept override;

    uint64_t TransitionId{};
    uint64_t DeadlineTick{};
    uint32_t InitiatorPlayerId{};
    uint32_t LeaderPlayerId{};
    PartyTransitionKind Kind{PartyTransitionKind::TeleportDoor};
    PartyTransitionTarget Target{};
};
