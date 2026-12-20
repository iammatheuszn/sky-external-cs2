#pragma once

#include "../memory/memory.h"

namespace features
{
    class NoFlash
    {
    public:
        static void Run(const Memory& memory) noexcept;
        static void Restore(const Memory& memory) noexcept;
    };
}
