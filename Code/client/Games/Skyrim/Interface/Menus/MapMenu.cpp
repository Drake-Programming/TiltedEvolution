
#include <TiltedOnlinePCH.h>

#include <Interface/Menus/MapMenu.h>

#include <Interface/MessageBoxData.h>
#include <Interface/UI.h>
#include <Services/PartyTransitionService.h>
#include <TESObjectREFR.h>
#include <World.h>

namespace
{
TP_THIS_FUNCTION(TQueueMessage, void, MessageBoxData);
TQueueMessage* RealQueueMessage{};

void TP_MAKE_THISCALL(HookQueueMessage, MessageBoxData)
{
    auto* pFastTravel = apThis && apThis->Callback ? Cast<FastTravelConfirmCallback>(apThis->Callback) : nullptr;
    auto* pMarker = pFastTravel && pFastTravel->MapMenuInstance ? pFastTravel->MapMenuInstance->GetSelectedMarker() : nullptr;

    if (pMarker && World::Get().GetPartyTransitionService().TryRequestFastTravel(pMarker))
    {
        // Vanilla has not queued its confirmation yet, so closing the map here
        // cannot start the original trip. The approved leader later invokes
        // Game.FastTravel with this exact marker.
        UI::Get()->CloseAllMenus();
        return;
    }

    TiltedPhoques::ThisCall(RealQueueMessage, apThis);
}
} // namespace

TESObjectREFR* MapMenu::GetSelectedMarker() const noexcept
{
    // MapMenu::RUNTIME_DATA begins at 0x40 on SE/AE and mapMarker is
    // ObjectRefHandle +0x18 within it. This offset is unchanged on 1.6.1170
    // and the current 1.7.99 layout.
    const auto* pHandle = reinterpret_cast<const BSPointerHandle<TESObjectREFR>*>(reinterpret_cast<const uint8_t*>(this) + 0x58);
    return pHandle && *pHandle ? TESObjectREFR::GetByHandle(pHandle->handle.iBits) : nullptr;
}

static TiltedPhoques::Initializer s_partyFastTravelHook(
    []()
    {
        POINTER_SKYRIMSE(TQueueMessage, s_queueMessage, 52271);
        RealQueueMessage = s_queueMessage.Get();
        TP_HOOK(&RealQueueMessage, HookQueueMessage);
    });
