#include "menu/menu.h"
#include "memory/memory.h"
#include "globals/globals.h"
#include "threads/threads.h"
#include "offsets/offsets.h"
#include "config/config.h"

#include <thread>

int __stdcall wWinMain(HINSTANCE instance, HINSTANCE previousInstance, PWSTR arguments, int commandShow)
{
    HANDLE singleInstance = CreateMutexW(nullptr, TRUE, L"Local\\SkyExternalSingleInstance");
    if (!singleInstance || GetLastError() == ERROR_ALREADY_EXISTS)
    {
        if (singleInstance)
            CloseHandle(singleInstance);
        return EXIT_FAILURE;
    }

    if (!offsets::UpdateOffset())
    {
        MessageBoxA(nullptr, "Failed to load offsets. Please check your internet connection and try again.", "Sky External - Error", MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }

    static const auto memory = Memory("cs2.exe");

    if (!memory.IsValid())
    {
        DWORD error = GetLastError();
        char errorMsg[256];
        snprintf(errorMsg, sizeof(errorMsg), 
            "Failed to attach to cs2.exe.\n\n"
            "Please ensure:\n"
            "1. Counter-Strike 2 is running\n"
            "2. You have sufficient permissions (try running as Administrator)\n"
            "3. No antivirus is blocking the application\n\n"
            "Error code: %lu", error);
        MessageBoxA(nullptr, errorMsg, "Sky External - Error", MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }

    globals::client = memory.GetModuleAddress("client.dll");
    if (globals::client == 0)
    {
        MessageBoxA(nullptr, "Failed to find client.dll module. Please make sure Counter-Strike 2 is running.", "Sky External - Error", MB_OK | MB_ICONERROR);
        return EXIT_FAILURE;
    }

    if (!offsets::ResolveEntityList(memory))
        OutputDebugStringW(L"Sky External: entity list signature not found; using the downloaded offset.\n");

    config::ConfigSystem::Load();

    return gui::Run(memory);
}
