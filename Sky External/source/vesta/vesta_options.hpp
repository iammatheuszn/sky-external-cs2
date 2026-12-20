#pragma once

#include <config/settings.hpp>

namespace sky_vesta
{
    void SyncOptions();
    config::visual_profile::player PlayerOptions(bool teammates);
    config::visual_profile::chams ChamsOptions(bool teammates);
}
