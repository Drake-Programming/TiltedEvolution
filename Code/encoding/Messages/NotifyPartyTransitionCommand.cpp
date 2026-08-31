#include <Messages/NotifyPartyTransitionCommand.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

void NotifyPartyTransitionCommand::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    Serialization::WriteVarInt(aWriter, TransitionId);
    aWriter.WriteBits(static_cast<uint8_t>(Command), 8);
    aWriter.WriteBits(static_cast<uint8_t>(Kind), 8);
    aWriter.WriteBits(static_cast<uint8_t>(Failure), 8);
    Target.Serialize(aWriter);
}

void NotifyPartyTransitionCommand::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ServerMessage::DeserializeRaw(aReader);
    TransitionId = Serialization::ReadVarInt(aReader);
    uint64_t value = 0;
    aReader.ReadBits(value, 8);
    Command = static_cast<PartyTransitionCommand>(value & 0xFF);
    aReader.ReadBits(value, 8);
    Kind = static_cast<PartyTransitionKind>(value & 0xFF);
    aReader.ReadBits(value, 8);
    Failure = static_cast<PartyTransitionFailure>(value & 0xFF);
    Target.Deserialize(aReader);
}
