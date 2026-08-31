#include <Messages/PartyTransitionReadyRequest.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

void PartyTransitionReadyRequest::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    Serialization::WriteVarInt(aWriter, TransitionId);
    aWriter.WriteBits(static_cast<uint8_t>(Stage), 8);
    aWriter.WriteBits(static_cast<uint8_t>(Failure), 8);
    Target.Serialize(aWriter);
}

void PartyTransitionReadyRequest::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ClientMessage::DeserializeRaw(aReader);
    TransitionId = Serialization::ReadVarInt(aReader);
    uint64_t value = 0;
    aReader.ReadBits(value, 8);
    Stage = static_cast<PartyTransitionReadyStage>(value & 0xFF);
    aReader.ReadBits(value, 8);
    Failure = static_cast<PartyTransitionFailure>(value & 0xFF);
    Target.Deserialize(aReader);
}
