#include <Messages/PartyTransitionVoteRequest.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

void PartyTransitionVoteRequest::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    Serialization::WriteVarInt(aWriter, TransitionId);
    aWriter.WriteBits(static_cast<uint8_t>(Failure), 8);
    Serialization::WriteBool(aWriter, Approve);
}

void PartyTransitionVoteRequest::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ClientMessage::DeserializeRaw(aReader);
    TransitionId = Serialization::ReadVarInt(aReader);
    uint64_t value = 0;
    aReader.ReadBits(value, 8);
    Failure = static_cast<PartyTransitionFailure>(value & 0xFF);
    Approve = Serialization::ReadBool(aReader);
}
