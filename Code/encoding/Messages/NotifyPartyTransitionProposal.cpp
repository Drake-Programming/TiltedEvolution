#include <Messages/NotifyPartyTransitionProposal.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

void NotifyPartyTransitionProposal::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    Serialization::WriteVarInt(aWriter, TransitionId);
    Serialization::WriteVarInt(aWriter, DeadlineTick);
    Serialization::WriteVarInt(aWriter, InitiatorPlayerId);
    Serialization::WriteVarInt(aWriter, LeaderPlayerId);
    aWriter.WriteBits(static_cast<uint8_t>(Kind), 8);
    Target.Serialize(aWriter);
}

void NotifyPartyTransitionProposal::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ServerMessage::DeserializeRaw(aReader);
    TransitionId = Serialization::ReadVarInt(aReader);
    DeadlineTick = Serialization::ReadVarInt(aReader);
    InitiatorPlayerId = Serialization::ReadVarInt(aReader) & 0xFFFFFFFF;
    LeaderPlayerId = Serialization::ReadVarInt(aReader) & 0xFFFFFFFF;
    uint64_t value = 0;
    aReader.ReadBits(value, 8);
    Kind = static_cast<PartyTransitionKind>(value & 0xFF);
    Target.Deserialize(aReader);
}
