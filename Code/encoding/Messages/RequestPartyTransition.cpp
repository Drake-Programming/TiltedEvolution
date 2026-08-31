#include <Messages/RequestPartyTransition.h>

void RequestPartyTransition::SerializeRaw(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    aWriter.WriteBits(static_cast<uint8_t>(Kind), 8);
    Target.Serialize(aWriter);
}

void RequestPartyTransition::DeserializeRaw(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ClientMessage::DeserializeRaw(aReader);
    uint64_t value = 0;
    aReader.ReadBits(value, 8);
    Kind = static_cast<PartyTransitionKind>(value & 0xFF);
    Target.Deserialize(aReader);
}
