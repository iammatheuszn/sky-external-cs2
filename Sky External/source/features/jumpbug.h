#pragma once
#include "../memory/memory.h"

namespace features
{
    class JumpBug
    {
    public:
        static void Run(const Memory& memory) noexcept;
        static void Shutdown() noexcept;
    };
}
