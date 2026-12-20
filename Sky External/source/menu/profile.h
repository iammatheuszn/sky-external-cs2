#pragma once

#include <d3d11.h>

extern ID3D11ShaderResourceView* DiscordAvatar;

namespace Profile
{
    void Start();
    void Stop();
    void Poll(ID3D11Device* device);
    const char* Name();
}
