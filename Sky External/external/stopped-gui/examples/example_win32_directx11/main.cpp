#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui_internal.h"

#include "imgui.h"
#include "imstb_truetype.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <d3d11.h>
#include <d3dx11.h>
#include <tchar.h>
#include <string>

#include "Fonts.hpp"
#include "FontAwesome6.hpp"
#include "FontAwesome.hpp"
#include "Options.hpp"
#include <iostream>

#include <cmath>
#include "Fonts/PhotoBytes.hpp"
#include "Fonts/ImageBytes.hpp"
#include "Fonts/MascotBytes.hpp"
#include "Fonts/CsgoIconFont.hpp"
#include "sky_menu.h"
#include "profile.h"

// Data
static ID3D11Device*            g_pd3dDevice = nullptr;
static ID3D11DeviceContext*     g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*          g_pSwapChain = nullptr;
static UINT                     g_ResizeWidth = 0, g_ResizeHeight = 0;
static ID3D11RenderTargetView*  g_mainRenderTargetView = nullptr;

// Forward declarations of helper functions
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

#ifdef TEMPLEWARE_STOPPED_GUI_HOST
#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif
namespace
{
    // Keeps the in-game overlay sampling at 180 Hz without blocking Present() on vblank.
    void PaceOverlayFrame()
    {
        static HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr,
            CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
        static LARGE_INTEGER frequency{};
        static LARGE_INTEGER next{};
        if (!frequency.QuadPart)
            QueryPerformanceFrequency(&frequency);
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        const LONGLONG period = frequency.QuadPart / 180;
        if (!next.QuadPart || next.QuadPart < now.QuadPart)
            next.QuadPart = now.QuadPart;
        next.QuadPart += period;
        if (next.QuadPart <= now.QuadPart)
            return;
        const LONGLONG remaining = next.QuadPart - now.QuadPart;
        const LONGLONG wait100ns = remaining * 10000000LL / frequency.QuadPart;
        if (timer && wait100ns > 0)
        {
            LARGE_INTEGER due{};
            due.QuadPart = -wait100ns;
            if (SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
                WaitForSingleObject(timer, INFINITE);
        }
        else
        {
            Sleep(1);
        }
    }
}
#endif

ImFont* FontAwesomeRegular = nullptr;
ImFont* FontAwesomeSolid = nullptr;
ImFont* FontAwesomeSolid14 = nullptr;
ImFont* FontAwesomeBrands = nullptr;
ImFont* CsgoIcons = nullptr;
ImFont* CsgoIconsSmall = nullptr;

ImFont* InterBlack = nullptr;
ImFont* InterBold = nullptr;
ImFont* InterBold12 = nullptr;
ImFont* InterExtraBold = nullptr;
ImFont* InterExtraLight = nullptr;
ImFont* InterLight = nullptr;
ImFont* InterMedium = nullptr;
ImFont* InterRegular = nullptr;
ImFont* InterSemiBold = nullptr;
ImFont* InterThin = nullptr;
ImFont* InterSmall = nullptr;
ImFont* InterTiny = nullptr;
ImFont* InterTitle = nullptr;
ImFont* InterSub = nullptr;
ImFont* InterTimer = nullptr;
ImFont* StratumEsp = nullptr;


ID3D11ShaderResourceView* Logo;
ID3D11ShaderResourceView* ProfilePhoto = nullptr;
ID3D11ShaderResourceView* MascotTexture = nullptr;
ID3D11ShaderResourceView* DiscordAvatar = nullptr;

int CurrentTab = 0;
bool Keytest;
static int slider;

int hitbox_selected = 0;
const char* hitbox_items = "Head\0Neck\0Chest\0\0";



int main(int, char**)
{
    WNDCLASSEXW wc = { sizeof(wc), 0, WndProc, 0L, 0L, GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr, L"SkyExternalOverlay", nullptr };
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    ::RegisterClassExW(&wc);
    HWND hwnd = ::CreateWindowW(wc.lpszClassName, L"Sky External", WS_OVERLAPPEDWINDOW, 100, 100, 1280, 800, nullptr, nullptr, wc.hInstance, nullptr);

    if (!CreateDeviceD3D(hwnd))
    {
        CleanupDeviceD3D();
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ::ShowWindow(hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    //io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    //io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls

    ImGuiStyle* Style = &ImGui::GetStyle();

    Style->WindowRounding = 7;
    Style->WindowBorderSize = 1;
    Style->WindowPadding = ImVec2(0, 0);
    Style->WindowShadowSize = 0;
    Style->ScrollbarSize = 8;

    Style->Colors[ImGuiCol_Separator] = ImColor(0, 0, 0, 0);
    Style->Colors[ImGuiCol_SeparatorActive] = ImColor(0, 0, 0, 0);
    Style->Colors[ImGuiCol_SeparatorHovered] = ImColor(0, 0, 0, 0);
    Style->Colors[ImGuiCol_ResizeGrip] = ImColor(0, 0, 0, 0);
    Style->Colors[ImGuiCol_ResizeGripActive] = ImColor(0, 0, 0, 0);
    Style->Colors[ImGuiCol_ResizeGripHovered] = ImColor(0, 0, 0, 0);

    Style->Colors[ImGuiCol_WindowBg] = ImColor(12, 12, 12, 255);
    Style->Colors[ImGuiCol_ChildBg] = ImColor(0, 0, 0, 0);
    Style->Colors[ImGuiCol_Border] = ImColor(23, 24, 25);
    Style->Colors[ImGuiCol_Text] = ImColor(1.f, 1.f, 1.f, 0.8f);
    Style->Colors[ImGuiCol_TextSelectedBg] = ImColor(75, 70, 175, 100);

    // Inter SemiBold (600) is the primary UI typeface. Add it first so it is also the ImGui default font.
    InterSemiBold = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterSemiBold_compressed_data, InterSemiBold_compressed_size, 16);
    InterRegular = InterSemiBold;
    InterMedium = InterSemiBold;
    InterTitle = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterSemiBold_compressed_data, InterSemiBold_compressed_size, 42);
    InterSub = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterSemiBold_compressed_data, InterSemiBold_compressed_size, 14);
    InterTimer = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterSemiBold_compressed_data, InterSemiBold_compressed_size, 26);
    InterSmall = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterSemiBold_compressed_data, InterSemiBold_compressed_size, 12);
    StratumEsp = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(
        InterBold_compressed_data, InterBold_compressed_size, 12);
    InterTiny = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterSemiBold_compressed_data, InterSemiBold_compressed_size, 11);
    InterBold = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterBold_compressed_data, InterBold_compressed_size, 16);
    InterBold12 = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(InterBold_compressed_data, InterBold_compressed_size, 12);
    InterBlack = InterBold;
    InterExtraBold = InterBold;
    InterExtraLight = InterSemiBold;
    InterLight = InterSemiBold;
    InterThin = InterSemiBold;

    {
        static const ImWchar faRanges[] = { ICON_MIN_FA, ICON_MAX_FA, 0 };
        ImFontConfig faConfig;
        faConfig.OversampleH = 1;
        faConfig.OversampleV = 1;
        FontAwesomeSolid = ImGui::GetIO().Fonts->AddFontFromMemoryCompressedTTF(
            FontAwesome6Solid_compressed_data, FontAwesome6Solid_compressed_size, 15.0f, &faConfig, faRanges);
    }
    {
        ImFontConfig csgoConfig;
        csgoConfig.FontDataOwnedByAtlas = false;
        csgoConfig.OversampleH = 2;
        csgoConfig.OversampleV = 2;
        csgoConfig.PixelSnapH = true;
        CsgoIcons = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
            const_cast<unsigned char*>(CsgoIconFont_data), CsgoIconFont_size, 24.0f, &csgoConfig);
        CsgoIconsSmall = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(
            const_cast<unsigned char*>(CsgoIconFont_data), CsgoIconFont_size, 17.0f, &csgoConfig);
    }


    D3DX11CreateShaderResourceViewFromMemory(g_pd3dDevice, PhotoBytes, sizeof(PhotoBytes), nullptr, nullptr, &ProfilePhoto, nullptr);
    D3DX11CreateShaderResourceViewFromMemory(g_pd3dDevice, LogoBytes, sizeof(LogoBytes), nullptr, nullptr, &Logo, nullptr);
    D3DX11CreateShaderResourceViewFromMemory(g_pd3dDevice, MascotBytes, sizeof(MascotBytes), nullptr, nullptr, &MascotTexture, nullptr);

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    bool show_demo_window = true;
    bool show_another_window = false;
    ImVec4 clear_color = ImVec4(0.f, 0.f, 0.f, 1.00f);
#ifdef TEMPLEWARE_STOPPED_GUI_HOST
    clear_color.w = 0.0f;
#endif

    Profile::Start();

    bool done = false;
    while (!done)
    {
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done)
            break;

        if (g_ResizeWidth != 0 && g_ResizeHeight != 0)
        {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        Profile::Poll(g_pd3dDevice);
#ifdef TEMPLEWARE_STOPPED_GUI_HOST
        if (ShouldDrawStoppedGuiMenu())
#endif
        {
            SkyMenu::Draw();
        }
        ImGui::EndFrame();
        ImGui::Render();
        const float clear_color_with_alpha[4] = { clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
#ifdef TEMPLEWARE_STOPPED_GUI_HOST
        RenderStoppedGuiFeatures(g_mainRenderTargetView);
#endif
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

#ifdef TEMPLEWARE_STOPPED_GUI_HOST
        if (ShouldDrawStoppedGuiMenu())
        {
            g_pSwapChain->Present(1, 0);
        }
        else
        {
            g_pSwapChain->Present(0, 0);
            PaceOverlayFrame();
        }
#else
        g_pSwapChain->Present(1, 0);
#endif
    }

    Profile::Stop();
#ifdef TEMPLEWARE_STOPPED_GUI_HOST
    ShutdownStoppedGuiFeatures();
#endif
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D();
    ::DestroyWindow(hwnd);
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return 0;
}

bool CreateDeviceD3D(HWND hWnd)
{
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    HRESULT res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res == DXGI_ERROR_UNSUPPORTED)
        res = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, createDeviceFlags, featureLevelArray, 2, D3D11_SDK_VERSION, &sd, &g_pSwapChain, &g_pd3dDevice, &featureLevel, &g_pd3dDeviceContext);
    if (res != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D()
{
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void CreateRenderTarget()
{
    ID3D11Texture2D* pBackBuffer;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget()
{
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
#ifdef TEMPLEWARE_STOPPED_GUI_HOST
    const bool acceptsInput = OverlayHostAcceptsInput();
    if (msg == WM_NCHITTEST)
        return acceptsInput ? HTCLIENT : HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE && !acceptsInput)
        return MA_NOACTIVATE;
    if (!acceptsInput && msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST)
        return 0;
#endif
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg)
    {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam); // Queue resize
        g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
            return 0;
        break;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}
