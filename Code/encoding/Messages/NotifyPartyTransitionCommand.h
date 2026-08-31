#pragma once

#include "Message.h"
#include <Structs/PartyTransition.h>

struct NotifyPartyTransitionCommand final : ServerMessage
{
    static constexpr ServerOpcode Opcode = kNotifyPartyTransitionCommand;

    NotifyPartyTransitionCommand()
        : ServerMessage(Opcode)
    {
    }

    void SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept override;
    void DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept override;

    uint64_t TransitionId{};
    PartyTransitionCommand Command{PartyTransitionCommand::Lock};
    PartyTransitionKind Kind{PartyTransitionKind::TeleportDoor};
    PartyTransitionFailure Failure{PartyTransitionFailure::None};
    PartyTransitionTarget Target{};
};
