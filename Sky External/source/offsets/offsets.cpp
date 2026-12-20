#include "offsets.h"
#include "../globals/globals.h"
#include <string>
#include <Windows.h>
#include <winhttp.h>
#include <memory>
#include <iostream>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

bool Get(std::string url, std::string& response)
{
    response.clear();
    const std::wstring wideUrl(url.begin(), url.end());
    URL_COMPONENTS components = {};
    components.dwStructSize = sizeof(components);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wideUrl.c_str(), 0, 0, &components) || components.nScheme != INTERNET_SCHEME_HTTPS)
        return false;
    using InternetHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    InternetHandle session(WinHttpOpen(L"SkyExternal/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 5000, 5000, 5000, 10000))
        return false;
    const std::wstring hostname(components.lpszHostName, components.dwHostNameLength);
    const std::wstring path(components.lpszUrlPath, components.dwUrlPathLength);
    InternetHandle connection(WinHttpConnect(session.get(), hostname.c_str(), components.nPort, 0), WinHttpCloseHandle);
    if (!connection)
        return false;
    InternetHandle request(WinHttpOpenRequest(connection.get(), L"GET", path.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    if (!request || !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request.get(), nullptr))
        return false;
    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX) || status != 200)
        return false;
    constexpr std::size_t maximumBytes = 8 * 1024 * 1024;
    const ULONGLONG deadline = GetTickCount64() + 30000;
    char buffer[16384];
    for (;;)
    {
        DWORD received = 0;
        if (GetTickCount64() >= deadline || !WinHttpReadData(request.get(), buffer, sizeof(buffer), &received))
            return false;
        if (received == 0)
            return !response.empty();
        if (response.size() > maximumBytes - received)
            return false;
        response.append(buffer, received);
    }
}

bool offsets::UpdateOffset()
{
    const std::string offsetsUrl    = "https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/offsets.json";
    const std::string buttonsUrl    = "https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/buttons.json";
    const std::string client_dllUrl = "https://raw.githubusercontent.com/a2x/cs2-dumper/main/output/client_dll.json";
    std::string offsetsData, buttonsData, client_dllData;

    if (!Get(offsetsUrl, offsetsData))
    {
        std::cerr << "[ERROR] Failed to fetch offsets.json" << std::endl;
        return false;
    }
    if (!Get(buttonsUrl, buttonsData))
    {
        std::cerr << "[ERROR] Failed to fetch buttons.json" << std::endl;
        return false;
    }
    if (!Get(client_dllUrl, client_dllData))
    {
        std::cerr << "[ERROR] Failed to fetch client_dll.json" << std::endl;
        return false;
    }

    json offsetsJson, client_dllJson, buttonsJson;
    try {
        offsetsJson = json::parse(offsetsData);
        json client_dllFull = json::parse(client_dllData);
        if (!client_dllFull.contains("client.dll") || !client_dllFull["client.dll"].contains("classes"))
        {
            std::cerr << "[ERROR] Invalid client_dll.json structure" << std::endl;
            return false;
        }
        client_dllJson = client_dllFull["client.dll"]["classes"];
        buttonsJson = json::parse(buttonsData);
    }
    catch (const json::exception& e)
    {
        std::cerr << "[ERROR] JSON parsing failed: " << e.what() << std::endl;
        return false;
    }

    auto GetOffset = [](const json& j, const std::string& path) -> std::ptrdiff_t {
        try {
            if (j.contains(path) && j[path].is_number())
                return j[path].get<std::ptrdiff_t>();
        }
        catch (...) {}
        return 0;
    };

    auto GetFieldOffset = [](const json& classes, const std::string& className, const std::string& fieldName) -> std::ptrdiff_t {
        try {
            if (classes.contains(className) && 
                classes[className].contains("fields") && 
                classes[className]["fields"].contains(fieldName))
            {
                return classes[className]["fields"][fieldName].get<std::ptrdiff_t>();
            }
        }
        catch (...) {}
        return 0;
    };

    dwLocalPlayerPawn = GetOffset(offsetsJson["client.dll"], "dwLocalPlayerPawn");
    dwLocalPlayerController = GetOffset(offsetsJson["client.dll"], "dwLocalPlayerController");
    dwEntityList = GetOffset(offsetsJson["client.dll"], "dwEntityList");
    dwViewMatrix = GetOffset(offsetsJson["client.dll"], "dwViewMatrix");
    dwViewAngles = GetOffset(offsetsJson["client.dll"], "dwViewAngles");
    dwCSGOInput = GetOffset(offsetsJson["client.dll"], "dwCSGOInput");
    dwPlantedC4 = GetOffset(offsetsJson["client.dll"], "dwPlantedC4");
    dwGlobalVars = GetOffset(offsetsJson["client.dll"], "dwGlobalVars");
    dwGameRules = GetOffset(offsetsJson["client.dll"], "dwGameRules");
    dwViewRender = GetOffset(offsetsJson["client.dll"], "dwViewRender");
    
    m_ViewAngles = GetFieldOffset(client_dllJson, "C_CSGOInput", "m_ViewAngles");

    m_pCameraServices = GetFieldOffset(client_dllJson, "C_BasePlayerPawn", "m_pCameraServices");
    m_glowColorOverride = GetFieldOffset(client_dllJson, "CGlowProperty", "m_glowColorOverride");
    m_iFOV = GetFieldOffset(client_dllJson, "CCSPlayerBase_CameraServices", "m_iFOV");
    m_iFOVStart = GetFieldOffset(client_dllJson, "CCSPlayerBase_CameraServices", "m_iFOVStart");
    m_vecCsViewPunchAngle = GetFieldOffset(client_dllJson, "CPlayer_CameraServices", "m_vecCsViewPunchAngle");
    m_bGlowing = GetFieldOffset(client_dllJson, "CGlowProperty", "m_bGlowing");
    m_bIsScoped = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_bIsScoped");
    attack = GetOffset(buttonsJson["client.dll"], "attack");
    m_iIDEntIndex = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_iIDEntIndex");
    flFlashDuration = GetFieldOffset(client_dllJson, "C_CSPlayerPawnBase", "m_flFlashDuration");
    m_iShotsFired = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_iShotsFired");
    m_aimPunchAngle = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_aimPunchAngle");

    m_hPawn = GetFieldOffset(client_dllJson, "CBasePlayerController", "m_hPawn");
    m_hPlayerPawn = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_hPlayerPawn");
    m_iConnected = GetFieldOffset(client_dllJson, "CBasePlayerController", "m_iConnected");
    m_bPawnIsAlive = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_bPawnIsAlive");
    m_Glow = GetFieldOffset(client_dllJson, "C_BaseModelEntity", "m_Glow");
    m_iHealth = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_iHealth");
    m_iTeamNum = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_iTeamNum");
    m_vOldOrigin = GetFieldOffset(client_dllJson, "C_BasePlayerPawn", "m_vOldOrigin");
    m_entitySpottedState = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_entitySpottedState");
    m_vecViewOffset = GetFieldOffset(client_dllJson, "C_BaseModelEntity", "m_vecViewOffset");
    m_fFlags = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_fFlags");
    m_vecVelocity = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_vecVelocity");
    m_bOnGroundLastTick = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_bOnGroundLastTick");
    
    m_bIsLocalPlayerController = GetFieldOffset(client_dllJson, "CBasePlayerController", "m_bIsLocalPlayerController");
    m_pGameSceneNode = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_pGameSceneNode");
    m_modelState = GetFieldOffset(client_dllJson, "CSkeletonInstance", "m_modelState");
    m_vecAbsOrigin = GetFieldOffset(client_dllJson, "CGameSceneNode", "m_vecAbsOrigin");
    m_iszPlayerName = GetFieldOffset(client_dllJson, "CBasePlayerController", "m_iszPlayerName");
    m_pAimPunchServices = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_pAimPunchServices");
    m_flSimulationTime = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_flSimulationTime");
    m_hGroundEntity = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_hGroundEntity");
    m_pWeaponServices = GetFieldOffset(client_dllJson, "C_BasePlayerPawn", "m_pWeaponServices");
    m_hActiveWeapon = GetFieldOffset(client_dllJson, "CPlayer_WeaponServices", "m_hActiveWeapon");
    m_AttributeManager = GetFieldOffset(client_dllJson, "C_EconEntity", "m_AttributeManager");
    m_Item = GetFieldOffset(client_dllJson, "C_AttributeContainer", "m_Item");
    m_iItemDefinitionIndex = GetFieldOffset(client_dllJson, "C_EconItemView", "m_iItemDefinitionIndex");

    m_ArmorValue = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_ArmorValue");
    m_pObserverServices = GetFieldOffset(client_dllJson, "C_BasePlayerPawn", "m_pObserverServices");
    m_hObserverTarget = GetFieldOffset(client_dllJson, "CPlayer_ObserverServices", "m_hObserverTarget");
    m_iObserverMode = GetFieldOffset(client_dllJson, "CPlayer_ObserverServices", "m_iObserverMode");
    m_hObserverPawn = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_hObserverPawn");
    m_pInGameMoneyServices = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_pInGameMoneyServices");
    m_iAccount = GetFieldOffset(client_dllJson, "CCSPlayerController_InGameMoneyServices", "m_iAccount");
    m_bSpotted = GetFieldOffset(client_dllJson, "EntitySpottedState_t", "m_bSpotted");
    m_bSpottedByMask = GetFieldOffset(client_dllJson, "EntitySpottedState_t", "m_bSpottedByMask");
    m_bBombTicking = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_bBombTicking");
    m_flC4Blow = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_flC4Blow");
    m_flTimerLength = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_flTimerLength");
    m_nBombSite = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_nBombSite");
    m_bBeingDefused = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_bBeingDefused");
    m_flDefuseCountDown = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_flDefuseCountDown");
    m_flDefuseLength = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_flDefuseLength");
    m_bBombDefused = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_bBombDefused");
    m_bHasExploded = GetFieldOffset(client_dllJson, "C_PlantedC4", "m_bHasExploded");
    m_hOwnerEntity = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_hOwnerEntity");
    m_pEntity = GetFieldOffset(client_dllJson, "CEntityInstance", "m_pEntity");
    m_designerName = GetFieldOffset(client_dllJson, "CEntityIdentity", "m_designerName");
    m_bBombPlanted = GetFieldOffset(client_dllJson, "C_C4", "m_bBombPlanted");
    m_flDetonateTime = GetFieldOffset(client_dllJson, "C_BaseGrenade", "m_flDetonateTime");
    m_bIsSmokeGrenade = GetFieldOffset(client_dllJson, "C_BaseGrenade", "m_bIsSmokeGrenade");
    m_flFlashBangTime = GetFieldOffset(client_dllJson, "C_CSPlayerPawnBase", "m_flFlashBangTime");
    m_flFlashOverlayAlpha = GetFieldOffset(client_dllJson, "C_CSPlayerPawnBase", "m_flFlashOverlayAlpha");
    m_flFlashMaxAlpha = GetFieldOffset(client_dllJson, "C_CSPlayerPawnBase", "m_flFlashMaxAlpha");
    m_iGlowType = GetFieldOffset(client_dllJson, "CGlowProperty", "m_iGlowType");
    m_nGlowRange = GetFieldOffset(client_dllJson, "CGlowProperty", "m_nGlowRange");
    m_nGlowRangeMin = GetFieldOffset(client_dllJson, "CGlowProperty", "m_nGlowRangeMin");
    m_bEligibleForScreenHighlight = GetFieldOffset(client_dllJson, "CGlowProperty", "m_bEligibleForScreenHighlight");
    m_fGlowColor = GetFieldOffset(client_dllJson, "CGlowProperty", "m_fGlowColor");
    m_angEyeAngles = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_angEyeAngles");
    m_bIsDefusing = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_bIsDefusing");
    m_iPing = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_iPing");
    m_bPawnHasHelmet = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_bPawnHasHelmet");
    m_bPawnHasDefuser = GetFieldOffset(client_dllJson, "CCSPlayerController", "m_bPawnHasDefuser");
    m_iClip1 = GetFieldOffset(client_dllJson, "C_BasePlayerWeapon", "m_iClip1");
    m_nSubclassID = GetFieldOffset(client_dllJson, "C_BaseEntity", "m_nSubclassID");
    m_iMaxClip1 = GetFieldOffset(client_dllJson, "CBasePlayerWeaponVData", "m_iMaxClip1");
    m_flSpawnTime = GetFieldOffset(client_dllJson, "C_BaseCSGrenadeProjectile", "m_flSpawnTime");
    m_bDidSmokeEffect = GetFieldOffset(client_dllJson, "C_SmokeGrenadeProjectile", "m_bDidSmokeEffect");
    m_nSmokeEffectTickBegin = GetFieldOffset(client_dllJson, "C_SmokeGrenadeProjectile", "m_nSmokeEffectTickBegin");
    m_nFireEffectTickBegin = GetFieldOffset(client_dllJson, "C_Inferno", "m_nFireEffectTickBegin");
    m_bFireIsBurning = GetFieldOffset(client_dllJson, "C_Inferno", "m_bFireIsBurning");
    m_fireCount = GetFieldOffset(client_dllJson, "C_Inferno", "m_fireCount");
    m_firePositions = GetFieldOffset(client_dllJson, "C_Inferno", "m_firePositions");
    m_nDecoyShotTick = GetFieldOffset(client_dllJson, "C_DecoyProjectile", "m_nDecoyShotTick");
    m_bFreezePeriod = GetFieldOffset(client_dllJson, "C_CSGameRules", "m_bFreezePeriod");
    m_bTeamIntroPeriod = GetFieldOffset(client_dllJson, "C_CSGameRules", "m_bTeamIntroPeriod");
    m_bGamePaused = GetFieldOffset(client_dllJson, "C_GameRules", "m_bGamePaused");
    m_bIsBuyMenuOpen = GetFieldOffset(client_dllJson, "C_CSPlayerPawn", "m_bIsBuyMenuOpen");

    if (dwLocalPlayerPawn == 0 || dwLocalPlayerController == 0 || dwEntityList == 0 || 
        dwViewAngles == 0 || m_iHealth == 0 || m_iTeamNum == 0)
    {
        std::cerr << "[ERROR] Critical offsets are zero or invalid" << std::endl;
        std::cerr << "  dwLocalPlayerPawn: " << dwLocalPlayerPawn << std::endl;
        std::cerr << "  dwLocalPlayerController: " << dwLocalPlayerController << std::endl;
        std::cerr << "  dwEntityList: " << dwEntityList << std::endl;
        std::cerr << "  dwViewAngles: " << dwViewAngles << std::endl;
        return false;
    }

    std::cout << "[SUCCESS] Offsets loaded successfully" << std::endl;
    return true;
}

bool offsets::ResolveEntityList(const Memory& memory)
{
    
    
    
    constexpr std::uintptr_t highestAddress = 0x00007fffffffffff;
    constexpr std::size_t chunkSize = 1 << 20;
    const std::uintptr_t base = globals::client;
    const std::uintptr_t moduleSize = memory.GetModuleSize("client.dll");
    if (!base || !moduleSize)
        return false;
    std::vector<std::uint8_t> chunk(chunkSize);
    for (std::uintptr_t offset = 0; offset < moduleSize; offset += chunkSize)
    {
        const std::size_t length = static_cast<std::size_t>(
            (std::min)(static_cast<std::uintptr_t>(chunkSize), moduleSize - offset));
        if (!memory.copy(base + offset, chunk.data(), length))
            continue;
        for (std::size_t index = 0; index + 13 <= length; ++index)
        {
            if (chunk[index] != 0x48 || chunk[index + 1] != 0x89 || chunk[index + 2] != 0x0D ||
                chunk[index + 7] != 0xE9 || chunk[index + 12] != 0xCC)
                continue;
            std::int32_t displacement = 0;
            std::memcpy(&displacement, chunk.data() + index + 3, sizeof(displacement));
            const std::uintptr_t instruction = base + offset + index;
            const std::uintptr_t target = instruction + 7 + displacement;
            if (target < base || target >= base + moduleSize)
                continue;
            std::uintptr_t list = 0;
            if (!memory.TryRead(target, list) || list < 0x10000 || list > highestAddress)
                continue;
            const std::ptrdiff_t delta = static_cast<std::ptrdiff_t>(target - base) - dwEntityList;
            dwEntityList = static_cast<std::ptrdiff_t>(target - base);
            wchar_t report[128] = {};
            swprintf_s(report, L"Sky External: entity list resolved by signature (delta %lld).\n",
                static_cast<long long>(delta));
            OutputDebugStringW(report);
            return true;
        }
    }
    return false;
}
