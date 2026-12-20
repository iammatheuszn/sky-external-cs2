#include "nade_helper.h"
#include "../vesta/vesta_bridge.h"

namespace features
{
    void NadeHelper::Shutdown() noexcept { sky_vesta::CancelInput(); }
}
