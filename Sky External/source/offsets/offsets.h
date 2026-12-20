#pragma once

#include <locale>
#include <json.hpp>
#include "../memory/memory.h"

using json = nlohmann::json;

namespace offsets 
{
    inline std::ptrdiff_t dwLocalPlayerPawn;
    inline std::ptrdiff_t dwLocalPlayerController;
    inline std::ptrdiff_t dwEntityList;
    inline std::ptrdiff_t dwViewMatrix;
    inline std::ptrdiff_t dwViewAngles;
    inline std::ptrdiff_t dwCSGOInput;
    inline std::ptrdiff_t dwPlantedC4;
    inline std::ptrdiff_t dwGlobalVars;
    inline std::ptrdiff_t dwGameRules;
    inline std::ptrdiff_t dwViewRender;
    
    inline std::ptrdiff_t m_ViewAngles;

    inline std::ptrdiff_t m_pCameraServices;
    inline std::ptrdiff_t m_glowColorOverride;
    inline std::ptrdiff_t m_iFOV;
    inline std::ptrdiff_t m_bGlowing;
    inline std::ptrdiff_t m_bIsScoped;
    inline std::ptrdiff_t attack;
    inline std::ptrdiff_t m_iIDEntIndex;
    inline std::ptrdiff_t flFlashDuration;
    inline std::ptrdiff_t m_iShotsFired;
    inline std::ptrdiff_t m_aimPunchAngle;

    inline std::ptrdiff_t m_hPawn;
    inline std::ptrdiff_t m_hPlayerPawn;
    inline std::ptrdiff_t m_iConnected;
    inline std::ptrdiff_t m_bPawnIsAlive;
    inline std::ptrdiff_t m_Glow;
    inline std::ptrdiff_t m_iHealth;
    inline std::ptrdiff_t m_iTeamNum;
    inline std::ptrdiff_t m_vOldOrigin;
    inline std::ptrdiff_t m_entitySpottedState;
    inline std::ptrdiff_t m_vecViewOffset;
    inline std::ptrdiff_t m_fFlags;
    inline std::ptrdiff_t m_vecVelocity;
    inline std::ptrdiff_t m_bOnGroundLastTick;
    inline std::ptrdiff_t m_bIsLocalPlayerController;
    inline std::ptrdiff_t m_pGameSceneNode;
    inline std::ptrdiff_t m_modelState;
    inline std::ptrdiff_t m_vecAbsOrigin;
    inline std::ptrdiff_t m_iszPlayerName;
    inline std::ptrdiff_t m_pAimPunchServices;
    inline std::ptrdiff_t m_flSimulationTime;
    inline std::ptrdiff_t m_hGroundEntity;
    inline std::ptrdiff_t m_pWeaponServices;
    inline std::ptrdiff_t m_hActiveWeapon;
    inline std::ptrdiff_t m_AttributeManager;
    inline std::ptrdiff_t m_Item;
    inline std::ptrdiff_t m_iItemDefinitionIndex;

    
    inline std::ptrdiff_t m_ArmorValue;
    inline std::ptrdiff_t m_pObserverServices;
    inline std::ptrdiff_t m_hObserverTarget;
    inline std::ptrdiff_t m_iObserverMode;
    inline std::ptrdiff_t m_hObserverPawn;
    inline std::ptrdiff_t m_pInGameMoneyServices;
    inline std::ptrdiff_t m_iAccount;
    inline std::ptrdiff_t m_bSpotted;
    inline std::ptrdiff_t m_bSpottedByMask;
    inline std::ptrdiff_t m_bBombTicking;
    inline std::ptrdiff_t m_flC4Blow;
    inline std::ptrdiff_t m_flTimerLength;
    inline std::ptrdiff_t m_nBombSite;
    inline std::ptrdiff_t m_bBeingDefused;
    inline std::ptrdiff_t m_flDefuseCountDown;
    inline std::ptrdiff_t m_flDefuseLength;
    inline std::ptrdiff_t m_bBombDefused;
    inline std::ptrdiff_t m_bHasExploded;
    inline std::ptrdiff_t m_hOwnerEntity;
    inline std::ptrdiff_t m_pEntity;
    inline std::ptrdiff_t m_designerName;
    inline std::ptrdiff_t m_bBombPlanted;
    inline std::ptrdiff_t m_flDetonateTime;
    inline std::ptrdiff_t m_bIsSmokeGrenade;
    inline std::ptrdiff_t m_flFlashBangTime;
    inline std::ptrdiff_t m_flFlashOverlayAlpha;
    inline std::ptrdiff_t m_flFlashMaxAlpha;
    inline std::ptrdiff_t m_iGlowType;
    inline std::ptrdiff_t m_nGlowRange;
    inline std::ptrdiff_t m_nGlowRangeMin;
    inline std::ptrdiff_t m_bEligibleForScreenHighlight;
    inline std::ptrdiff_t m_fGlowColor;
    inline std::ptrdiff_t m_vecCsViewPunchAngle;
    inline std::ptrdiff_t m_iFOVStart;
    inline std::ptrdiff_t m_angEyeAngles;
    inline std::ptrdiff_t m_bIsDefusing;
    inline std::ptrdiff_t m_iPing;
    inline std::ptrdiff_t m_bPawnHasHelmet;
    inline std::ptrdiff_t m_bPawnHasDefuser;
    inline std::ptrdiff_t m_iClip1;
    inline std::ptrdiff_t m_nSubclassID;
    inline std::ptrdiff_t m_iMaxClip1;
    inline std::ptrdiff_t m_flSpawnTime;
    inline std::ptrdiff_t m_bDidSmokeEffect;
    inline std::ptrdiff_t m_nSmokeEffectTickBegin;
    inline std::ptrdiff_t m_nFireEffectTickBegin;
    inline std::ptrdiff_t m_bFireIsBurning;
    inline std::ptrdiff_t m_fireCount;
    inline std::ptrdiff_t m_firePositions;
    inline std::ptrdiff_t m_nDecoyShotTick;
    inline std::ptrdiff_t m_bFreezePeriod;
    inline std::ptrdiff_t m_bTeamIntroPeriod;
    inline std::ptrdiff_t m_bGamePaused;
    inline std::ptrdiff_t m_bIsBuyMenuOpen;

    bool UpdateOffset();
    bool ResolveEntityList(const Memory& memory);
}
