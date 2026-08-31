#pragma once

#include "Message.h"
#include <Structs/PartyTransition.h>

struct PartyTransitionReadyRequest final : ClientMessage
{
    static constexpr ClientOpcode Opcode = kPartyTransitionReadyRequest;

    PartyTransitionReadyRequest()
        : ClientMessage(Opcode)
    {
    }

    void SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept override;
    void DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept override;

    uint64_t TransitionId{};
    PartyTransitionReadyStage Stage{PartyTransitionReadyStage::LeaderRendezvous};
    PartyTransitionFailure Failure{PartyTransitionFailure::None};
    PartyTransitionTarget Target{};
};
