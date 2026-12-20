#pragma once

#include <windows.h>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;
struct ImDrawList;
struct ImVec2;

namespace sky_vesta
{
    bool Initialize(HWND overlay, ID3D11Device* device, ID3D11DeviceContext* context) noexcept;
    void Update(HWND gameWindow, bool visible, bool inputReady, bool menuOpen, const char* mapName) noexcept;
    void Draw() noexcept;
    void RenderModels(ID3D11RenderTargetView* target) noexcept;
    void CancelInput() noexcept;
    void Shutdown() noexcept;
    const char* LastError() noexcept;
    bool RenderingTeammates() noexcept;
    bool MovementTaken() noexcept;
    void FillArrow(ImDrawList* canvas, const ImVec2* points, unsigned int color);
}
