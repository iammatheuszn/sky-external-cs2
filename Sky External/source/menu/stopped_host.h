#pragma once
#include <windows.h>

BOOL WINAPI ShowStoppedGuiWindow(HWND window, int command);
bool ShouldDrawStoppedGuiMenu();
bool OverlayHostAcceptsInput();
void RequestStoppedGuiShutdown();
struct ID3D11RenderTargetView;
void RenderStoppedGuiFeatures(ID3D11RenderTargetView* target);
void ShutdownStoppedGuiFeatures();

#ifdef TEMPLEWARE_STOPPED_GUI_HOST
#define ShowWindow ShowStoppedGuiWindow
#endif
