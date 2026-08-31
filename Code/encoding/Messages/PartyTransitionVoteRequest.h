#pragma once

#include "Message.h"
#include <Structs/PartyTransition.h>

struct PartyTransitionVoteRequest final : ClientMessage
{
    static constexpr ClientOpcode Opcode = kPartyTransitionVoteRequest;

    PartyTransitionVoteRequest()
        : ClientMessage(Opcode)
    {
    }

    void SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept override;
    void DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept override;

    uint64_t TransitionId{};
    PartyTransitionFailure Failure{PartyTransitionFailure::None};
    bool Approve{};
};
