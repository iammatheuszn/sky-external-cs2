#pragma once
#include <windows.h>
class Memory;

namespace gui
{
    inline bool isRunning = true;

    int Run(const Memory& memory) noexcept;
}
