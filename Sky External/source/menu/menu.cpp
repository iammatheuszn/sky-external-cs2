#include "menu.h"
#include <d3d11.h>
#include "stopped_host.h"
#include "../globals/globals.h"
#include "../features/frame.h"
#include "../features/bhop.h"
#include "../features/jumpbug.h"
#include "../features/edgejump.h"
#include "../features/nade_helper.h"
#include "../vesta/vesta_bridge.h"
#include "../features/aimbot.h"
#include "../features/triggerbot.h"
#include "../features/rcs.h"
#include "../features/noflash.h"
#include "../features/shadowplay/ShadowPlayPatch.hpp"
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "Options.hpp"
#include "sky_menu.h"
#include "../config/config.h"
#include <algorithm>
#include <atomic>
#include <cstdio>

int StoppedGuiMain(int, char**);
extern ImFont* InterRegular;
extern ImFont* InterSemiBold;
extern ImFont* InterBold12;
extern ID3D11ShaderResourceView* MascotTexture;

namespace
{
    struct OverlayHost
    {
        HWND window = nullptr;
        HWND targetWindow = nullptr;
        HANDLE targetProcess = nullptr;
        const Memory* memory = nullptr;
        DWORD targetProcessId = 0;
        RECT bounds = {};
        int menuKey = VK_INSERT;
        bool keyDown = false;
        bool menuRequested = false;
        bool interactive = false;
        bool shown = false;
        bool closing = false;
        bool failed = false;
        bool notified = false;
        bool autoOpened = false;
        bool splashStarted = false;
        ULONGLONG notificationStart = 0;
        ULONGLONG notificationUntil = 0;
    };

    OverlayHost host;
    std::atomic<bool> g_cursorGuard{ false };
    std::atomic<HWND> g_cursorWindow{ nullptr };
    std::atomic<bool> g_guardRunning{ false };

    DWORD WINAPI CursorGuardThread(LPVOID)
    {
        while (g_guardRunning.load())
        {
            const HWND window = g_cursorWindow.load();
            if (g_cursorGuard.load() && window && IsWindow(window) && GetForegroundWindow() == window)
                ClipCursor(nullptr);
            Sleep(2);
        }
        return 0;
    }

    void CloseOverlay()
    {
        if (host.closing)
            return;
        host.closing = true;
        globals::isRunning = false;
        gui::isRunning = false;
        if (host.window)
            PostMessageW(host.window, WM_CLOSE, 0, 0);
    }

    void ReportHostFailure(const wchar_t* operation)
    {
        const DWORD error = GetLastError();
        host.failed = true;
        wchar_t message[256] = {};
        swprintf_s(message, L"%s failed (Windows error %lu).", operation, error);
        MessageBoxW(nullptr, message, L"Sky External", MB_OK | MB_ICONERROR);
        CloseOverlay();
    }

    void ForceForeground(HWND window)
    {
        if (!window || !IsWindow(window))
            return;
        const HWND foreground = GetForegroundWindow();
        const DWORD currentThread = GetCurrentThreadId();
        DWORD foregroundThread = 0;
        if (foreground && foreground != window)
            foregroundThread = GetWindowThreadProcessId(foreground, nullptr);
        const bool attached = foregroundThread && foregroundThread != currentThread &&
            AttachThreadInput(currentThread, foregroundThread, TRUE) != 0;
        BringWindowToTop(window);
        SetForegroundWindow(window);
        SetFocus(window);
        if (attached)
            AttachThreadInput(currentThread, foregroundThread, FALSE);
    }

    void CenterCursor()
    {
        RECT client = {};
        POINT origin = {};
        if (!host.window || !GetClientRect(host.window, &client) || !ClientToScreen(host.window, &origin))
            return;
        ClipCursor(nullptr);
        SetCursorPos(origin.x + client.right / 2, origin.y + client.bottom / 2);
    }

    HWND FindTargetWindow()
    {
        struct Search { HWND window = nullptr; long long area = 0; } search;
        EnumWindows([](HWND window, LPARAM parameter) -> BOOL
        {
            DWORD processId = 0;
            GetWindowThreadProcessId(window, &processId);
            if (window == host.window || processId != host.targetProcessId ||
                !IsWindowVisible(window) || GetWindow(window, GW_OWNER))
                return TRUE;
            RECT client = {};
            if (!GetClientRect(window, &client))
                return TRUE;
            const long long area = static_cast<long long>(client.right) * client.bottom;
            auto& candidate = *reinterpret_cast<Search*>(parameter);
            if (area > candidate.area)
                candidate = { window, area };
            return TRUE;
        }, reinterpret_cast<LPARAM>(&search));
        return search.window;
    }

    bool AlignToTarget()
    {
        RECT client = {};
        POINT origin = {};
        if (!GetClientRect(host.targetWindow, &client) || !ClientToScreen(host.targetWindow, &origin) ||
            client.right <= 0 || client.bottom <= 0)
            return false;
        const RECT bounds = { origin.x, origin.y, origin.x + client.right, origin.y + client.bottom };
        if (!EqualRect(&bounds, &host.bounds))
        {
            if (!SetWindowPos(host.window, HWND_TOPMOST, origin.x, origin.y,
                client.right, client.bottom, SWP_NOACTIVATE | SWP_NOOWNERZORDER))
            {
                ReportHostFailure(L"Positioning overlay");
                return false;
            }
            host.bounds = bounds;
        }
        return true;
    }

    void SetInteractive(bool interactive)
    {
        if (host.interactive == interactive)
            return;
        LONG_PTR style = GetWindowLongPtrW(host.window, GWL_EXSTYLE);
        style = interactive ? style & ~(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE) :
            style | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
        SetLastError(0);
        if (!SetWindowLongPtrW(host.window, GWL_EXSTYLE, style) && GetLastError())
        {
            ReportHostFailure(L"Changing overlay input mode");
            return;
        }
        
        
        
        SetWindowPos(host.window, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        if (!interactive)
            ReleaseCapture();
        EnableWindow(host.window, interactive ? TRUE : FALSE);
        host.interactive = interactive;
        globals::MenuVisible = interactive;
        ImGui::GetIO().MouseDrawCursor = interactive;
        if (!interactive)
        {
            ImGui::ClearActiveID();
            ImGui::GetIO().AddFocusEvent(false);
        }
    }

    void ApplyStreamMode()
    {
        Core::Features::ShadowPlayPatch::Tick(g_Options.Others.StreamMode);
        if (!host.window || !IsWindow(host.window))
            return;
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
        const DWORD desired = g_Options.Others.StreamMode ? WDA_EXCLUDEFROMCAPTURE : WDA_NONE;
        static DWORD lastDesired = 0xffffffffu;
        static HWND lastWindow = nullptr;
        static ULONGLONG nextVerify = 0;
        const ULONGLONG now = GetTickCount64();
        if (lastWindow == host.window && lastDesired == desired && now < nextVerify)
            return;
        DWORD current = 0;
        if (GetWindowDisplayAffinity(host.window, &current) && current == desired)
        {
            lastDesired = desired;
            lastWindow = host.window;
            nextVerify = now + 750;
            return;
        }
        SetWindowDisplayAffinity(host.window, desired);
        lastDesired = desired;
        lastWindow = host.window;
        nextVerify = now + 250;
    }

    void SetSplashBackdropBlur(bool enabled)
    {
        if (!host.window || !IsWindow(host.window))
            return;
        struct AccentPolicy
        {
            DWORD state;
            DWORD flags;
            DWORD gradientColor;
            DWORD animationId;
        };
        struct WindowCompositionAttributeData
        {
            DWORD attribute;
            void* data;
            SIZE_T size;
        };
        using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WindowCompositionAttributeData*);
        static auto setAttribute = reinterpret_cast<SetWindowCompositionAttributeFn>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
        if (!setAttribute)
            return;
        AccentPolicy policy = {};
        if (enabled)
        {
            policy.state = 3; 
            policy.flags = 0;
            policy.gradientColor = 0x33121010; 
        }
        WindowCompositionAttributeData data = {};
        data.attribute = 19; 
        data.data = &policy;
        data.size = sizeof(policy);
        setAttribute(host.window, &data);
    }

    void UpdateOverlayHost(ImGuiContext*, ImGuiContextHook*)
    {
        if (host.closing)
            return;
        ImGui::SetAccentColor(g_Options.Others.MenuColor);
        if (WaitForSingleObject(host.targetProcess, 0) != WAIT_TIMEOUT)
        {
            CloseOverlay();
            return;
        }
        DWORD processId = 0;
        if (host.targetWindow)
            GetWindowThreadProcessId(host.targetWindow, &processId);
        if (processId != host.targetProcessId)
            host.targetWindow = FindTargetWindow();
        const HWND foreground = GetForegroundWindow();
        if (foreground == host.window && !host.menuRequested)
            ForceForeground(host.targetWindow);
        const bool relevantFocus = host.targetWindow &&
            (foreground == host.targetWindow || foreground == host.window);
        const int configuredKey = g_Options.Others.MenuKey;
        const int menuKey = configuredKey > 0 && configuredKey < 256 ? configuredKey : VK_INSERT;
        const bool down = (GetAsyncKeyState(menuKey) & 0x8000) != 0;
        if (host.menuKey != menuKey)
        {
            host.menuKey = menuKey;
            host.keyDown = down;
        }
        bool opening = false;
        bool closingMenu = false;
        if (down && !host.keyDown && relevantFocus)
        {
            host.menuRequested = !host.menuRequested;
            opening = host.menuRequested;
            closingMenu = !host.menuRequested;
        }
        host.keyDown = down;
        const bool visible = relevantFocus && IsWindowVisible(host.targetWindow) &&
            !IsIconic(host.targetWindow) && AlignToTarget();
        if (!visible)
        {
            static bool hiddenBlurReset = false;
            if (!hiddenBlurReset)
            {
                hiddenBlurReset = true;
                SetSplashBackdropBlur(false);
            }
            g_cursorGuard.store(false);
            SetInteractive(false);
            host.menuRequested = false;
            if (host.shown)
                SetWindowPos(host.window, nullptr, 0, 0, 0, 0,
                    SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_HIDEWINDOW);
            host.shown = false;
            Sleep(16);
            return;
        }
        if (!host.shown)
        {
            if (!SetWindowPos(host.window, HWND_TOPMOST, 0, 0, 0, 0,
                SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW))
            {
                ReportHostFailure(L"Showing overlay");
                return;
            }
            host.shown = true;
        }
        ApplyStreamMode();
        {
            static bool backdropBlur = false;
            const bool wantBlur = SkyMenu::SplashActive();
            if (backdropBlur != wantBlur)
            {
                backdropBlur = wantBlur;
                SetSplashBackdropBlur(wantBlur);
            }
        }
        if (!host.splashStarted)
        {
            host.splashStarted = true;
            SkyMenu::StartSplash();
        }
        if (!host.notified && !SkyMenu::SplashActive())
        {
            host.notificationStart = GetTickCount64();
            host.notificationUntil = host.notificationStart + 4000;
            host.notified = true;
        }
        if (!host.autoOpened)
        {
            host.autoOpened = true;
            if (!host.menuRequested)
            {
                host.menuRequested = true;
                opening = true;
            }
        }

        if (closingMenu)
        {
            SetInteractive(false);
            ForceForeground(host.targetWindow);
            ClipCursor(nullptr);
        }
        else
        {
            SetInteractive(host.menuRequested);
            if (opening)
            {
                CenterCursor();
                ClipCursor(nullptr);
                ForceForeground(host.window);
                ClipCursor(nullptr);
                ImGui::GetIO().AddFocusEvent(true);
            }
        }
        g_cursorGuard.store(host.interactive && GetForegroundWindow() == host.window);
        if (host.interactive && GetForegroundWindow() == host.window)
            ClipCursor(nullptr);
    }

    void DrawLoadedNotification()
    {
        const ULONGLONG now = GetTickCount64();
        if (!host.notificationUntil || now >= host.notificationUntil)
            return;
        float alpha = 1.0f;
        const ULONGLONG elapsed = now - host.notificationStart;
        const ULONGLONG remaining = host.notificationUntil - now;
        if (remaining < 600)
            alpha = static_cast<float>(remaining) / 600.0f;
        else if (elapsed < 180)
            alpha = static_cast<float>(elapsed) / 180.0f;
        alpha = std::clamp(alpha, 0.0f, 1.0f);
        const int alphaByte = static_cast<int>(255.0f * alpha);
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        constexpr float width = 244.0f;
        constexpr float height = 56.0f;
        constexpr float margin = 18.0f;
        const float top = g_Options.All.Watermark ? 84.0f : margin;
        const ImVec2 minimum(display.x - margin - width, top);
        const ImVec2 maximum(display.x - margin, top + height);
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        draw->AddRectFilled(ImVec2(minimum.x + 1.0f, minimum.y + 2.0f), ImVec2(maximum.x + 1.0f, maximum.y + 2.0f),
            IM_COL32(0, 0, 0, static_cast<int>(70.0f * alpha)), 9.0f);
        draw->AddRectFilled(minimum, maximum, IM_COL32(20, 20, 21, alphaByte), 9.0f);
        draw->AddRect(minimum, maximum, IM_COL32(40, 41, 44, alphaByte), 9.0f);
        const ImU32 accentColor = ImGui::GetAccentColorU32(alpha);
        float textX = minimum.x + 25.0f;
        if (MascotTexture)
        {
            const float logo = 42.0f;
            draw->AddImage(MascotTexture, ImVec2(minimum.x + 10.0f, minimum.y + (height - logo) * 0.5f),
                ImVec2(minimum.x + 10.0f + logo, minimum.y + (height - logo) * 0.5f + logo),
                ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, alphaByte));
            textX = minimum.x + 62.0f;
        }
        draw->AddRectFilled(ImVec2(textX - 8.0f, minimum.y + 12.0f),
            ImVec2(textX - 5.0f, maximum.y - 12.0f), accentColor, 1.5f);
        ImGui::PushFont(InterSemiBold);
        const ImVec2 titleSize = ImGui::CalcTextSize("Menu Carregado!");
        draw->AddText(ImVec2(textX + 2.0f, minimum.y + (height - titleSize.y) * 0.5f),
            IM_COL32(255, 255, 255, alphaByte), "Menu Carregado!");
        ImGui::PopFont();
    }

    void UpdateFeatures(ImGuiContext*, ImGuiContextHook*)
    {
        if (host.closing || !host.memory)
            return;
        config::ConfigSystem::AutoSave();
        ImGui::SetAccentColor(g_Options.Others.MenuColor);
        const bool gameFocused = host.shown && !host.menuRequested &&
            GetForegroundWindow() == host.targetWindow;
        const Memory& memory = *host.memory;
        globals::NoFlashEnabled = g_Options.All.NoFlash;
        globals::BunnyHopEnabled = g_Options.All.BunnyHop;
        features::SampleFrame(memory, host.shown, gameFocused);
        sky_vesta::Update(host.targetWindow, host.shown, gameFocused, host.menuRequested, features::frame.mapName);
        features::ApplyMisc(memory, host.targetWindow);
        features::Aimbot::Run(memory);
        features::RCS::Run(memory);
        features::NoFlash::Run(memory);
        if (!sky_vesta::MovementTaken())
        {
            features::Bhop::Run(memory);
            features::JumpBug::Run(memory);
            features::EdgeJump::Run(memory);
        }
        else
        {
            features::Bhop::Shutdown();
            features::JumpBug::Shutdown();
            features::EdgeJump::Shutdown();
        }
        if (host.shown)
        {
            sky_vesta::Draw();
            features::DrawPlayers();
            features::DrawWorld();
            features::DrawScreenOverlays();
            DrawLoadedNotification();
            SkyMenu::DrawSplash();
        }
    }

    bool ConfigureOverlayWindow()
    {
        host.window = static_cast<HWND>(ImGui::GetMainViewport()->PlatformHandleRaw);
        if (!host.window)
            return false;
        SetLastError(0);
        if (!SetWindowLongPtrW(host.window, GWL_STYLE, WS_POPUP) && GetLastError())
            return false;
        LONG_PTR style = GetWindowLongPtrW(host.window, GWL_EXSTYLE);
        style = (style | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE) & ~WS_EX_APPWINDOW;
        SetLastError(0);
        if (!SetWindowLongPtrW(host.window, GWL_EXSTYLE, style) && GetLastError())
            return false;
        if (!SetLayeredWindowAttributes(host.window, 0, 255, LWA_ALPHA))
            return false;
        EnableWindow(host.window, FALSE);
        g_cursorWindow.store(host.window);
        ImGui_ImplWin32_EnableAlphaCompositing(host.window);
        if (!SetWindowPos(host.window, HWND_TOPMOST, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED))
            return false;
        host.targetWindow = FindTargetWindow();
        if (host.targetWindow)
        {
            if (IsIconic(host.targetWindow))
                ShowWindow(host.targetWindow, SW_RESTORE);
            ForceForeground(host.targetWindow);
            AlignToTarget();
        }
        return !host.closing;
    }
}

BOOL WINAPI ShowStoppedGuiWindow(HWND, int) { return FALSE; }
bool ShouldDrawStoppedGuiMenu() { return host.menuRequested && host.shown && !host.closing; }
bool OverlayHostAcceptsInput() { return host.interactive && host.menuRequested && host.shown && !host.closing; }
void RequestStoppedGuiShutdown() { CloseOverlay(); }

void RenderStoppedGuiFeatures(ID3D11RenderTargetView* target) { sky_vesta::RenderModels(target); }
void ShutdownStoppedGuiFeatures() { sky_vesta::Shutdown(); }

bool InitializeStoppedGui(ID3D11Device* device, ID3D11DeviceContext* deviceContext)
{
    if (!ImGui_ImplDX11_Init(device, deviceContext) || !ConfigureOverlayWindow())
    {
        ReportHostFailure(L"Initializing overlay");
        return false;
    }
    if (!sky_vesta::Initialize(host.window, device, deviceContext))
    {
        MessageBoxA(host.window, sky_vesta::LastError(), "Sky External - Vesta", MB_OK | MB_ICONERROR);
        host.failed = true;
        CloseOverlay();
        return false;
    }
    ImGuiContextHook hostHook;
    hostHook.Type = ImGuiContextHookType_NewFramePre;
    hostHook.Callback = UpdateOverlayHost;
    ImGui::AddContextHook(ImGui::GetCurrentContext(), &hostHook);
    ImGuiContextHook featuresHook;
    featuresHook.Type = ImGuiContextHookType_EndFramePre;
    featuresHook.Callback = UpdateFeatures;
    ImGui::AddContextHook(ImGui::GetCurrentContext(), &featuresHook);
    return true;
}

int gui::Run(const Memory& memory) noexcept
{
    host = {};
    host.memory = &memory;
    host.targetProcessId = memory.GetProcessId();
    host.targetProcess = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, host.targetProcessId);
    if (!host.targetProcess)
    {
        ReportHostFailure(L"Opening target process");
        return EXIT_FAILURE;
    }
    host.keyDown = (GetAsyncKeyState(VK_INSERT) & 0x8000) != 0;
    globals::MenuVisible = false;
    ImGui_ImplWin32_EnableDpiAwareness();
    g_guardRunning.store(true);
    HANDLE guardThread = CreateThread(nullptr, 0, CursorGuardThread, nullptr, 0, nullptr);
    features::StartAspectWriter(memory);
    const int result = StoppedGuiMain(0, nullptr);
    sky_vesta::Shutdown();
    config::ConfigSystem::Flush();
    features::StopAspectWriter();
    g_guardRunning.store(false);
    g_cursorGuard.store(false);
    if (guardThread)
    {
        WaitForSingleObject(guardThread, INFINITE);
        CloseHandle(guardThread);
    }
    g_cursorWindow.store(nullptr);
    features::frame = {};
    features::RestoreMemoryEdits(memory);
    features::StopInput();
    const bool failed = host.failed;
    if (GetForegroundWindow() == host.window && IsWindow(host.targetWindow))
        SetForegroundWindow(host.targetWindow);
    globals::isRunning = false;
    isRunning = false;
    CloseHandle(host.targetProcess);
    host = {};
    return failed ? EXIT_FAILURE : result;
}
