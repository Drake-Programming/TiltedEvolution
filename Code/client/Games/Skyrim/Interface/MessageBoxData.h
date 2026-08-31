#pragma once

#include <Interface/IMessageBoxCallback.h>

struct MessageBoxData
{
    virtual ~MessageBoxData() = default;

    uint8_t Pad08[0x38]{};
    IMessageBoxCallback* Callback{};
    uint8_t Pad48[0x8]{};
};

static_assert(offsetof(MessageBoxData, Callback) == 0x40);
static_assert(sizeof(MessageBoxData) == 0x50);
