#pragma once

#include "Message.h"
#include <Structs/GameId.h>

using TiltedPhoques::Vector;

struct RequestPartyMapMarkers final : ClientMessage
{
    static constexpr ClientOpcode Opcode = kRequestPartyMapMarkers;

    RequestPartyMapMarkers()
        : ClientMessage(Opcode)
    {
    }

    void SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept override;
    void DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept override;

    Vector<GameId> Markers{};
    bool IsSnapshot{};
};
