#include <Messages/RequestPartyMapMarkers.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

void RequestPartyMapMarkers::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    Serialization::WriteBool(aWriter, IsSnapshot);
    Serialization::WriteVarInt(aWriter, Markers.size());
    for (const auto& marker : Markers)
        marker.Serialize(aWriter);
}

void RequestPartyMapMarkers::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ClientMessage::DeserializeRaw(aReader);
    IsSnapshot = Serialization::ReadBool(aReader);
    const auto count = Serialization::ReadVarInt(aReader);
    Markers.resize(count);
    for (auto& marker : Markers)
        marker.Deserialize(aReader);
}
