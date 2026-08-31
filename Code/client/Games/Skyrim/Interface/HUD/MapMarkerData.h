#pragma once

#include <Components/TESFullName.h>

struct MapMarkerData
{
    enum Flag : uint8_t
    {
        None = 0,
        Visible = 1 << 0,
        CanTravelTo = 1 << 1,
    };

    TESFullName Name;
    uint8_t Flags{};
    uint8_t OriginalFlags{};
    uint16_t Type{};
};

static_assert(offsetof(MapMarkerData, Flags) == 0x10);
static_assert(sizeof(MapMarkerData) == 0x18);
