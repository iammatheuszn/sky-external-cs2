#include "jumpbug.h"
#include "frame.h"
#include "Options.hpp"
#include <Windows.h>
#include <cmath>

namespace features
{
    namespace
    {
        bool duckOwned = false;
        bool fallingArmed = false;
        ULONGLONG lastJumpTick = 0;

        bool PhysicalCtrlHeld() noexcept
        {
            return (GetAsyncKeyState(VK_LCONTROL) & 0x8000) != 0 ||
                (GetAsyncKeyState(VK_RCONTROL) & 0x8000) != 0;
        }

        bool SendKey(WORD vk, bool down) noexcept
        {
            INPUT input = {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = vk;
            input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
            return SendInput(1, &input, sizeof(INPUT)) == 1;
        }

        void ReleaseDuck() noexcept
        {
            if (!duckOwned)
                return;
            if (!SendKey(VK_LCONTROL, false))
                OutputDebugStringW(L"Sky External: releasing jump bug crouch failed.\n");
            duckOwned = false;
        }

        void TapJumpAndUnduck() noexcept
        {
            INPUT inputs[3] = {};
            UINT count = 0;
            if (duckOwned)
            {
                inputs[count].type = INPUT_KEYBOARD;
                inputs[count].ki.wVk = VK_LCONTROL;
                inputs[count].ki.dwFlags = KEYEVENTF_KEYUP;
                ++count;
                duckOwned = false;
            }
            inputs[count].type = INPUT_KEYBOARD;
            inputs[count].ki.wVk = VK_SPACE;
            ++count;
            inputs[count].type = INPUT_KEYBOARD;
            inputs[count].ki.wVk = VK_SPACE;
            inputs[count].ki.dwFlags = KEYEVENTF_KEYUP;
            ++count;
            SendInput(count, inputs, sizeof(INPUT));
        }
    }

    void JumpBug::Shutdown() noexcept
    {
        ReleaseDuck();
        fallingArmed = false;
        lastJumpTick = 0;
    }

    void JumpBug::Run(const Memory&) noexcept
    {
        DWORD foregroundPid = 0;
        if (const HWND foreground = GetForegroundWindow())
            GetWindowThreadProcessId(foreground, &foregroundPid);
        const bool active = g_Options.All.JumpBug && frame.valid && frame.inputAllowed &&
            frame.motionValid && frame.velocityValid && foregroundPid == frame.processId &&
            frame.localAlive;
        if (!active)
        {
            Shutdown();
            return;
        }

        const bool onGround = (frame.flags & 1u) != 0;
        const float vz = frame.velocity.z;
        const ULONGLONG now = GetTickCount64();

        if (!onGround)
        {
            if (vz > 60.0f)
            {
                fallingArmed = false;
                ReleaseDuck();
                return;
            }
            if (vz < -120.0f)
            {
                fallingArmed = true;
                if (!duckOwned && !PhysicalCtrlHeld())
                    duckOwned = SendKey(VK_LCONTROL, true);
            }
            return;
        }

        if (!fallingArmed)
        {
            ReleaseDuck();
            return;
        }

        fallingArmed = false;
        if (now - lastJumpTick < 35)
        {
            ReleaseDuck();
            return;
        }
        lastJumpTick = now;
        TapJumpAndUnduck();
    }
}
