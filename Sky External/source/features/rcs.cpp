#include "rcs.h"
#include "frame.h"
#include "../globals/globals.h"
#include "../offsets/offsets.h"
#include "Options.hpp"
#include <algorithm>
#include <cmath>

namespace features
{
    void RCS::Run(const Memory& memory) noexcept
    {
        auto& options = g_Options.All;
        const float strength = std::clamp(options.rcsStrength, 0.0f, 1.0f);
        const bool firing = frame.valid && frame.inputAllowed && options.enableRCS && strength > 0.005f &&
            frame.punch.has_value() && frame.shots >= 1 && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;

        static bool active = false;
        static Vector3 base{};
        static Vector3 lastWritten{};
        static std::uintptr_t lastPawn = 0;

        if (!firing)
        {
            active = false;
            lastPawn = 0;
            return;
        }
        if (frame.localPawn != lastPawn)
        {
            active = false;
            lastPawn = frame.localPawn;
        }

        const Vector3 current = frame.angles;
        if (!active)
        {
            base = current;
            lastWritten = current;
            active = true;
        }
        else
        {
            Vector3 delta = current - lastWritten;
            delta.y = std::remainder(delta.y, 360.0f);
            base.x = std::clamp(base.x + delta.x, -89.0f, 89.0f);
            base.y = std::remainder(base.y + delta.y, 360.0f);
        }

        Vector3 compensated = base;
        compensated.x = std::clamp(base.x - frame.punch->x * strength, -89.0f, 89.0f);
        compensated.y = std::remainder(base.y - frame.punch->y * strength, 360.0f);
        compensated.z = 0.0f;
        if (!Finite(compensated))
            return;

        std::uintptr_t currentPawn = 0;
        if (memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, currentPawn) &&
            currentPawn == frame.localPawn &&
            memory.Write(globals::client + offsets::dwViewAngles, compensated))
        {
            frame.angles = compensated;
            lastWritten = compensated;
        }
    }
}
