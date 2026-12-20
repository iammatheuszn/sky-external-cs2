#pragma once

#include <d3d11.h>
#include "imgui.h"
#include "profile.h"

struct ImFont;

extern ImFont* InterBlack;
extern ImFont* InterBold;
extern ImFont* InterBold12;
extern ImFont* InterExtraBold;
extern ImFont* InterExtraLight;
extern ImFont* InterLight;
extern ImFont* InterMedium;
extern ImFont* InterRegular;
extern ImFont* InterSemiBold;
extern ImFont* InterThin;
extern ImFont* InterSmall;
extern ImFont* InterTiny;
extern ImFont* InterTitle;
extern ImFont* InterSub;
extern ImFont* InterTimer;
extern ImFont* StratumEsp;
extern ImFont* CsgoIcons;
extern ImFont* CsgoIconsSmall;

extern ID3D11ShaderResourceView* MascotTexture;
extern ID3D11ShaderResourceView* ProfilePhoto;
extern ID3D11ShaderResourceView* DiscordAvatar;

namespace SkyMenu
{
    void Draw();
    void StartSplash();
    bool SplashActive();
    void DrawSplash();
}
