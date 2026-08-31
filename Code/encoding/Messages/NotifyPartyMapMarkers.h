#pragma once

#include "Message.h"
#include <Structs/GameId.h>

using TiltedPhoques::Vector;

struct NotifyPartyMapMarkers final : ServerMessage
{
    static constexpr ServerOpcode Opcode = kNotifyPartyMapMarkers;

    NotifyPartyMapMarkers()
        : ServerMessage(Opcode)
    {
    }

    void SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept override;
    void DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept override;

    Vector<GameId> Markers{};
};
