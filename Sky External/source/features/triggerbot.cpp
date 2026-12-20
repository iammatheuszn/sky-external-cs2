#include "triggerbot.h"
#include "../vesta/vesta_bridge.h"

namespace features
{
    void TriggerBot::Release() noexcept { sky_vesta::CancelInput(); }
    void TriggerBot::Reset() noexcept { sky_vesta::CancelInput(); }
}
