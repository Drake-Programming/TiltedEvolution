#pragma once

struct IMessageBoxCallback
{
    enum class Message : uint32_t
    {
        Cancel = 0,
        Accept = 1,
        Alternate = 2,
    };

    virtual ~IMessageBoxCallback() = default;
    virtual void Run(Message aMessage) = 0;

    uint32_t RefCount{};
    uint32_t Unknown{};
};

static_assert(sizeof(IMessageBoxCallback) == 0x10);
