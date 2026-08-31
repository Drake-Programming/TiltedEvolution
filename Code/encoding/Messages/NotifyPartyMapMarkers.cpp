#include <Messages/NotifyPartyMapMarkers.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

void NotifyPartyMapMarkers::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    Serialization::WriteVarInt(aWriter, Markers.size());
    for (const auto& marker : Markers)
        marker.Serialize(aWriter);
}

void NotifyPartyMapMarkers::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ServerMessage::DeserializeRaw(aReader);
    const auto count = Serialization::ReadVarInt(aReader);
    Markers.resize(count);
    for (auto& marker : Markers)
        marker.Deserialize(aReader);
}
