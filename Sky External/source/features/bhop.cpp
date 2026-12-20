#include "bhop.h"
#include "frame.h"
#include "Options.hpp"
#include <chrono>
#include <cmath>

namespace features
{
    namespace
    {
        HHOOK gate = nullptr;
        bool physicalSpace = false;
        bool ownedSpace = false;
        bool textEntry = false;
        std::uintptr_t previousPawn = 0;
        float previousSimulation = -1;
        std::chrono::steady_clock::time_point lastTap;

        bool SpaceTransition(bool down)
        {
            INPUT input = {};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = VK_SPACE;
            input.ki.dwFlags = down ? 0 : KEYEVENTF_KEYUP;
            if (SendInput(1, &input, sizeof(INPUT)) != 1)
                return false;
            ownedSpace = down;
            return true;
        }

        LRESULT CALLBACK SpaceGate(int code, WPARAM message, LPARAM parameter)
        {
            if (code >= HC_ACTION)
            {
                const auto& event = *reinterpret_cast<const KBDLLHOOKSTRUCT*>(parameter);
                const bool injected = (event.flags & LLKHF_INJECTED) != 0;
                const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
                const bool up = message == WM_KEYUP || message == WM_SYSKEYUP;
                DWORD foregroundPid = 0;
                GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
                const bool active = frame.inputAllowed && frame.valid && g_Options.All.BunnyHop &&
                    foregroundPid == frame.processId;
                if (!injected && down && active)
                {
                    if (event.vkCode == 'Y' || event.vkCode == 'U')
                        textEntry = true;
                    if (event.vkCode == VK_RETURN || event.vkCode == VK_ESCAPE)
                        textEntry = false;
                }
                if (!injected && event.vkCode == VK_SPACE && (down || up))
                {
                    physicalSpace = down;
                    if (active && !textEntry)
                        return 1;
                }
            }
            return CallNextHookEx(gate, code, message, parameter);
        }
    }

    void Bhop::Shutdown() noexcept
    {
        if (ownedSpace && !SpaceTransition(false))
            OutputDebugStringW(L"Sky External: releasing owned jump input failed.\n");
        if (gate)
            UnhookWindowsHookEx(gate);
        gate = nullptr;
        physicalSpace = false;
        textEntry = false;
        previousPawn = 0;
        previousSimulation = -1;
        lastTap = {};
    }

    void Bhop::Run(const Memory&) noexcept
    {
        const bool active = frame.valid && frame.inputAllowed && frame.motionValid && g_Options.All.BunnyHop;
        if (!active)
        {
            const bool restore = gate && physicalSpace && frame.valid && frame.inputAllowed && !textEntry;
            Shutdown();
            if (restore)
            {
                SpaceTransition(true);
                ownedSpace = false;
            }
            return;
        }
        if (!gate)
        {
            physicalSpace = (GetAsyncKeyState(VK_SPACE) & 0x8000) != 0;
            gate = SetWindowsHookExW(WH_KEYBOARD_LL, SpaceGate, GetModuleHandleW(nullptr), 0);
            if (!gate)
            {
                g_Options.All.BunnyHop = false;
                OutputDebugStringW(L"Sky External: jump input gate unavailable; bunny hop disabled.\n");
                return;
            }
            if (physicalSpace)
                SpaceTransition(false);
        }
        if (previousPawn != frame.localPawn)
        {
            previousPawn = frame.localPawn;
            previousSimulation = -1;
        }
        if (ownedSpace && !SpaceTransition(false))
            return;
        const auto now = std::chrono::steady_clock::now();
        if (textEntry || !physicalSpace || !(frame.flags & 1u) || frame.simulationTime == previousSimulation ||
            now - lastTap <= std::chrono::milliseconds(16))
            return;
        INPUT tap[2] = {};
        tap[0].type = tap[1].type = INPUT_KEYBOARD;
        tap[0].ki.wVk = tap[1].ki.wVk = VK_SPACE;
        tap[1].ki.dwFlags = KEYEVENTF_KEYUP;
        const UINT delivered = SendInput(2, tap, sizeof(INPUT));
        ownedSpace = delivered == 1;
        if (delivered != 2)
        {
            g_Options.All.BunnyHop = false;
            if (ownedSpace)
                SpaceTransition(false);
            OutputDebugStringW(L"Sky External: jump tap failed; bunny hop disabled.\n");
            return;
        }
        previousSimulation = frame.simulationTime;
        lastTap = now;
    }
}
