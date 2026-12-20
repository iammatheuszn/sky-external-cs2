#include "profile.h"

#include <d3d11.h>
#include <d3dx11.h>
#include <json.hpp>
#include <winhttp.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#pragma comment(lib, "winhttp.lib")

namespace
{
    std::mutex g_mutex;
    std::string g_name = "Sky External";
    std::vector<unsigned char> g_avatarBytes;
    std::atomic<bool> g_avatarUpdated{ false };
    HANDLE g_stop = nullptr;
    HANDLE g_worker = nullptr;
    ID3D11ShaderResourceView* g_avatar = nullptr;

    bool Stopping()
    {
        return g_stop && WaitForSingleObject(g_stop, 0) == WAIT_OBJECT_0;
    }

    bool Transfer(HANDLE pipe, void* data, DWORD size, bool reading)
    {
        const ULONGLONG deadline = GetTickCount64() + 1500;
        HANDLE event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!event)
            return false;
        DWORD total = 0;
        while (total < size && !Stopping() && GetTickCount64() < deadline)
        {
            OVERLAPPED operation = {};
            operation.hEvent = event;
            ResetEvent(event);
            DWORD transferred = 0;
            auto* bytes = static_cast<unsigned char*>(data) + total;
            const BOOL immediate = reading ? ReadFile(pipe, bytes, size - total, &transferred, &operation) :
                WriteFile(pipe, bytes, size - total, &transferred, &operation);
            if (!immediate)
            {
                if (GetLastError() != ERROR_IO_PENDING)
                    break;
                HANDLE events[] = { g_stop, event };
                const ULONGLONG now = GetTickCount64();
                const DWORD remaining = now < deadline ? static_cast<DWORD>(deadline - now) : 0;
                if (WaitForMultipleObjects(2, events, FALSE, remaining) != WAIT_OBJECT_0 + 1)
                {
                    CancelIoEx(pipe, &operation);
                    GetOverlappedResult(pipe, &operation, &transferred, TRUE);
                    break;
                }
                if (!GetOverlappedResult(pipe, &operation, &transferred, FALSE))
                    break;
            }
            if (!transferred)
                break;
            total += transferred;
        }
        CloseHandle(event);
        return total == size && !Stopping();
    }

    bool ReadExact(HANDLE pipe, void* data, DWORD size)
    {
        return Transfer(pipe, data, size, true);
    }

    bool WriteExact(HANDLE pipe, const void* data, DWORD size)
    {
        return Transfer(pipe, const_cast<void*>(data), size, false);
    }

    std::string ReadDiscordFrame(HANDLE pipe)
    {
        for (int attempt = 0; attempt < 5 && !Stopping(); ++attempt)
        {
            unsigned int header[2] = {};
            if (!ReadExact(pipe, header, sizeof(header)) || header[1] > 1024 * 1024)
                return {};
            std::string payload(header[1], '\0');
            if (header[1] && !ReadExact(pipe, payload.data(), header[1]))
                return {};
            if (header[0] == 1)
                return payload;
            if (header[0] != 3)
                return {};
            header[0] = 4;
            if (!WriteExact(pipe, header, sizeof(header)) ||
                (header[1] && !WriteExact(pipe, payload.data(), header[1])))
                return {};
        }
        return {};
    }

    bool HttpGet(const std::wstring& url, std::vector<unsigned char>& out)
    {
        out.clear();
        URL_COMPONENTS components = {};
        components.dwStructSize = sizeof(components);
        components.dwHostNameLength = static_cast<DWORD>(-1);
        components.dwUrlPathLength = static_cast<DWORD>(-1);
        components.dwExtraInfoLength = static_cast<DWORD>(-1);
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components))
            return false;
        const std::wstring host(components.lpszHostName, components.dwHostNameLength);
        std::wstring path(components.lpszUrlPath, components.dwUrlPathLength);
        if (components.dwExtraInfoLength)
            path.append(components.lpszExtraInfo, components.dwExtraInfoLength);

        HINTERNET session = WinHttpOpen(L"SkyExternal/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!session)
            return false;
        WinHttpSetTimeouts(session, 1000, 2000, 2000, 3000);
        const ULONGLONG deadline = GetTickCount64() + 12000;
        HINTERNET connection = WinHttpConnect(session, host.c_str(), components.nPort, 0);
        HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
        bool ok = false;
        static const wchar_t* const requestHeaders =
            L"User-Agent: Mozilla/5.0\r\nAccept: image/png,image/*;q=0.8,*/*;q=0.5\r\n";
        if (request && WinHttpSendRequest(request, requestHeaders, static_cast<DWORD>(-1L),
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr))
        {
            DWORD status = 0;
            DWORD statusSize = sizeof(status);
            if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) && status == 200)
            {
                ok = true;
                unsigned char buffer[8192];
                for (;;)
                {
                    if (Stopping() || GetTickCount64() >= deadline)
                    {
                        ok = false;
                        break;
                    }
                    DWORD received = 0;
                    if (!WinHttpReadData(request, buffer, sizeof(buffer), &received))
                    {
                        ok = false;
                        break;
                    }
                    if (received == 0)
                        break;
                    out.insert(out.end(), buffer, buffer + received);
                    if (out.size() > 4 * 1024 * 1024)
                    {
                        ok = false;
                        break;
                    }
                }
            }
        }
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return ok && !out.empty();
    }

    bool FetchDiscordProfile()
    {
        std::string username;
        std::string userId;
        std::string avatarHash;
        bool connected = false;

        for (int index = 0; index < 10 && !connected && !Stopping(); ++index)
        {
            wchar_t pipeName[64] = {};
            swprintf_s(pipeName, L"\\\\.\\pipe\\discord-ipc-%d", index);
            HANDLE pipe = CreateFileW(pipeName, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
            if (pipe == INVALID_HANDLE_VALUE)
                continue;

            const char* handshake = "{\"v\":1,\"client_id\":\"345229890980937739\"}";
            const unsigned int handshakeLength = static_cast<unsigned int>(std::strlen(handshake));
            unsigned int header[2] = { 0, handshakeLength };
            if (WriteExact(pipe, header, sizeof(header)) && WriteExact(pipe, handshake, handshakeLength))
            {
                for (int attempt = 0; attempt < 5; ++attempt)
                {
                    const std::string frame = ReadDiscordFrame(pipe);
                    if (frame.empty())
                        break;
                    try
                    {
                        const nlohmann::json message = nlohmann::json::parse(frame);
                        if (message.value("evt", std::string()) != "READY")
                            continue;
                        const nlohmann::json& data = message.contains("data") ? message["data"] : nlohmann::json::object();
                        if (!data.contains("user") || !data["user"].is_object())
                            break;
                        const nlohmann::json& user = data["user"];
                        if (user.contains("global_name") && user["global_name"].is_string())
                            username = user["global_name"].get<std::string>();
                        if (username.empty() && user.contains("username") && user["username"].is_string())
                            username = user["username"].get<std::string>();
                        if (user.contains("id") && user["id"].is_string())
                            userId = user["id"].get<std::string>();
                        if (user.contains("avatar") && user["avatar"].is_string())
                            avatarHash = user["avatar"].get<std::string>();
                        connected = true;
                        break;
                    }
                    catch (...)
                    {
                        break;
                    }
                }
            }
            CloseHandle(pipe);
        }

        if (connected && !username.empty())
        {
            std::string clean;
            for (const char c : username)
                if (static_cast<unsigned char>(c) >= 0x20)
                    clean.push_back(c);
            if (clean.size() > 48)
                clean.resize(48);
            std::lock_guard<std::mutex> lock(g_mutex);
            g_name = clean.empty() ? "Sky External" : clean;
        }

        if (connected && !userId.empty())
        {
            std::string path;
            if (!avatarHash.empty())
                path = "/avatars/" + userId + "/" + avatarHash + ".png?size=128";
            else
                path = "/embed/avatars/0.png";
            const std::wstring url = L"https://cdn.discordapp.com" + std::wstring(path.begin(), path.end());
            std::vector<unsigned char> bytes;
            if (!Stopping() && HttpGet(url, bytes) && !Stopping())
            {
                std::lock_guard<std::mutex> lock(g_mutex);
                g_avatarBytes.swap(bytes);
                g_avatarUpdated = true;
                return true;
            }
        }
        return false;
    }

    DWORD WINAPI Worker(LPVOID)
    {
        while (!Stopping())
        {
            bool success = false;
            try { success = FetchDiscordProfile(); }
            catch (...) { OutputDebugStringW(L"Sky External: Discord profile fetch failed.\n"); }
            if (WaitForSingleObject(g_stop, success ? 60000 : 5000) != WAIT_TIMEOUT)
                break;
        }
        return 0;
    }
}

namespace
{
    ID3D11ShaderResourceView* CreateAvatarTexture(ID3D11Device* device, const std::vector<unsigned char>& bytes)
    {
        using Microsoft::WRL::ComPtr;
        if (!device || bytes.empty())
            return nullptr;
        ComPtr<IWICImagingFactory> factory;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory))))
            return nullptr;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        if (FAILED(factory->CreateStream(&stream)) ||
            FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(bytes.data()), static_cast<DWORD>(bytes.size()))) ||
            FAILED(factory->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) ||
            FAILED(decoder->GetFrame(0, &frame)) ||
            FAILED(factory->CreateFormatConverter(&converter)) ||
            FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone,
                nullptr, 0.0, WICBitmapPaletteTypeCustom)))
            return nullptr;
        UINT width = 0, height = 0;
        if (FAILED(converter->GetSize(&width, &height)) || !width || !height || width > 2048 || height > 2048)
            return nullptr;
        std::vector<unsigned char> pixels(static_cast<std::size_t>(width) * height * 4);
        if (FAILED(converter->CopyPixels(nullptr, width * 4, static_cast<UINT>(pixels.size()), pixels.data())))
            return nullptr;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = pixels.data();
        data.SysMemPitch = width * 4;
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> view;
        if (FAILED(device->CreateTexture2D(&desc, &data, &texture)) ||
            FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &view)))
            return nullptr;
        return view.Detach();
    }
}

namespace Profile
{
    void Start()
    {
        if (g_worker)
            return;
        g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!g_stop)
            return;
        g_worker = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        if (!g_worker)
        {
            CloseHandle(g_stop);
            g_stop = nullptr;
        }
    }

    void Stop()
    {
        if (g_stop)
            SetEvent(g_stop);
        if (g_worker)
        {
            CancelSynchronousIo(g_worker);
            WaitForSingleObject(g_worker, INFINITE);
            CloseHandle(g_worker);
            g_worker = nullptr;
        }
        if (g_stop)
        {
            CloseHandle(g_stop);
            g_stop = nullptr;
        }
        DiscordAvatar = nullptr;
        if (g_avatar)
        {
            g_avatar->Release();
            g_avatar = nullptr;
        }
        std::lock_guard<std::mutex> lock(g_mutex);
        g_avatarBytes.clear();
        g_avatarUpdated = false;
    }

    void Poll(ID3D11Device* device)
    {
        if (!device || !g_avatarUpdated.exchange(false))
            return;
        std::vector<unsigned char> bytes;
        {
            std::lock_guard<std::mutex> lock(g_mutex);
            bytes = g_avatarBytes;
        }
        if (bytes.empty())
            return;
        static bool comInitialized = false;
        if (!comInitialized)
        {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            comInitialized = true;
        }
        ID3D11ShaderResourceView* view = CreateAvatarTexture(device, bytes);
        if (!view)
            D3DX11CreateShaderResourceViewFromMemory(device, bytes.data(), bytes.size(), nullptr, nullptr, &view, nullptr);
        if (view)
        {
            if (g_avatar)
                g_avatar->Release();
            g_avatar = view;
            DiscordAvatar = view;
            OutputDebugStringW(L"Sky External: Discord avatar loaded.");
        }
        else
        {
            OutputDebugStringW(L"Sky External: Discord avatar decoding failed.");
        }
    }

    const char* Name()
    {
        static char buffer[64] = "Sky External";
        std::lock_guard<std::mutex> lock(g_mutex);
        std::snprintf(buffer, sizeof(buffer), "%s", g_name.c_str());
        return buffer;
    }
}
