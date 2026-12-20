#pragma once

#include "../memory/memory.h"

namespace features
{
    class EdgeJump
    {
    public:
        static void Run(const Memory& memory) noexcept;
        static void Shutdown() noexcept;
    };
}
