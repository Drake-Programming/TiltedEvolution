#include <Structs/PartyTransition.h>
#include <TiltedCore/Serialization.hpp>

using TiltedPhoques::Serialization;

bool PartyTransitionTarget::operator==(const PartyTransitionTarget& acRhs) const noexcept
{
    return ReferenceId == acRhs.ReferenceId && WorldSpaceId == acRhs.WorldSpaceId && CellId == acRhs.CellId && Position == acRhs.Position && Name == acRhs.Name;
}

void PartyTransitionTarget::Serialize(TiltedPhoques::Buffer::Writer& aWriter) const noexcept
{
    ReferenceId.Serialize(aWriter);
    WorldSpaceId.Serialize(aWriter);
    CellId.Serialize(aWriter);
    Position.Serialize(aWriter);
    Serialization::WriteString(aWriter, Name);
}

void PartyTransitionTarget::Deserialize(TiltedPhoques::Buffer::Reader& aReader) noexcept
{
    ReferenceId.Deserialize(aReader);
    WorldSpaceId.Deserialize(aReader);
    CellId.Deserialize(aReader);
    Position.Deserialize(aReader);
    Name = Serialization::ReadString(aReader);
}
