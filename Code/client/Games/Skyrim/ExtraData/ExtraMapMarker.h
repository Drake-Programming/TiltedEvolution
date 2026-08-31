#pragma once

#include <ExtraData/ExtraData.h>
#include <Interface/HUD/MapMarkerData.h>

struct ExtraMapMarker : BSExtraData
{
    inline static constexpr auto eExtraData = ExtraDataType::MapMarker;

    MapMarkerData* MarkerData{};
};

static_assert(sizeof(ExtraMapMarker) == 0x18);
