#include "edgejump.h"
#include "frame.h"
#include "Options.hpp"
#include <Windows.h>
#include <cmath>

namespace features
{
    namespace
    {
        bool spaceDown = false;
        bool wasOnGround = false;
        ULONGLONG spaceDownAt = 0;
        ULONGLONG nextProbe = 0;

        bool SendSpace(bool down) noexcept
        {
            INPUT input = {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_SPACE;
            input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
            return SendInput(1, &input, sizeof(INPUT)) == 1;
        }

        void ReleaseSpace() noexcept
        {
            if (spaceDown)
            {
                SendSpace(false);
                spaceDown = false;
            }
        }
    }

    void EdgeJump::Shutdown() noexcept
    {
        ReleaseSpace();
        wasOnGround = false;
        spaceDownAt = 0;
        nextProbe = 0;
    }

    void EdgeJump::Run(const Memory& memory) noexcept
    {
        auto& o = g_Options.All;
        DWORD foregroundPid = 0;
        if (const HWND foreground = GetForegroundWindow())
            GetWindowThreadProcessId(foreground, &foregroundPid);
        const bool keyHeld = o.EdgeJumpKey > 0 && o.EdgeJumpKey < 256 &&
            (GetAsyncKeyState(o.EdgeJumpKey) & 0x8000) != 0;
        const bool active = o.EdgeJump && keyHeld && frame.valid && frame.inputAllowed && frame.localAlive &&
            frame.motionValid && frame.velocityValid && foregroundPid == frame.processId;
        if (!active)
        {
            Shutdown();
            return;
        }

        const ULONGLONG now = GetTickCount64();
        if (spaceDown)
        {
            if (now - spaceDownAt >= 32)
                ReleaseSpace();
            return;
        }

        const bool onGround = (frame.flags & 1u) != 0;
        const float speed2d = std::sqrt(frame.velocity.x * frame.velocity.x + frame.velocity.y * frame.velocity.y);

        if (onGround)
        {
            if (!wasOnGround)
                nextProbe = 0;
            wasOnGround = true;
            if (speed2d < 70.0f || frame.velocity.z > 60.0f || now < nextProbe)
                return;
            nextProbe = now + 20;
            const float inv = 1.0f / speed2d;
            const float dirX = frame.velocity.x * inv;
            const float dirY = frame.velocity.y * inv;
            
            
            const Vector3 from{ frame.localOrigin.x + dirX * 18.0f, frame.localOrigin.y + dirY * 18.0f,
                frame.localOrigin.z + 4.0f };
            const Vector3 to{ from.x, from.y, from.z - 16.0f };
            bool hit = false;
            if (!TraceWorldRay(memory, from, to, hit))
                return;
            if (!hit)
            {
                if (SendSpace(true))
                {
                    spaceDown = true;
                    spaceDownAt = now;
                }
            }
        }
        else
        {
            if (wasOnGround && frame.velocity.z <= 8.0f)
            {
                if (SendSpace(true))
                {
                    spaceDown = true;
                    spaceDownAt = now;
                }
            }
            wasOnGround = false;
        }
    }
}
