#pragma once

#include "imgui.h"

namespace Cheat
{
    class Options
    {
    public:
        struct All
        {
            // ---------------- Aimbot ----------------
            bool EnableAimbot = false;
            int AimBind = 0;
            int AimBindState = 0;
            bool aimVisibleOnly = false;
            bool aimTeamTarget = false;
            bool showfov = false;
            ImVec4 fovcolor = ImColor(255, 255, 255, 255);

            int aimMaxDistance = 200;
            int fov = 100;
            int smoothingX = 5;
            int smoothingY = 5;
            int hitboxtarget = 0;      // 0 Head, 1 Neck, 2 Chest
            int aimType = 0;           // 0 Hold, 1 Toggle

            // ---------------- Triggerbot ----------------
            bool enableautofire = false;
            int autofireBind = 0;
            int autofireBindState = 0;
            bool triggerVisibleOnly = false; // legacy; triggerbot is autowall only
            bool triggerTeamTarget = false;
            bool triggerShowFov = false;
            ImVec4 triggerFovColor = ImColor(255, 255, 255, 255);

            int triggerMaxDistance = 80;
            int triggerFov = 90;
            int triggerMinDelay = 10;
            int triggerMaxDelay = 15;
            int triggerType = 0;       // 0 Crosshair, 1 Fov
            int autofiremode = 0;      // 0 Hold, 1 Toggle (Target Type)
            bool triggerAutowall = true;
            int triggerHitChance = 75;
            int triggerMinDamage = 90;
            int triggerHitParts = 1;       // bitmask: 1 Head, 2 Body, 4 Arms, 8 Legs
            int triggerDelayAfter = 100;
            int triggerRandomize = 5;
            int triggerReaction = 0;
            bool triggerLethalOnly = false;
            bool triggerAutoStop = false;
            bool triggerPredictive = true;

            // ---------------- RCS ----------------
            bool enableRCS = false;
            float rcsStrength = 1.0f;

            // ---------------- ESP Players ----------------
            bool enableESP = false;
            bool skeleton = false;
            int SkeletonThickness = 1;
            ImVec4 skeletoncolor = ImColor(255, 255, 255, 210);
            bool boneMarker = false;
            ImVec4 bonecolor = ImColor(255, 255, 255, 255);
            bool chinaHat = false;
            ImVec4 chinaHatColor = ImColor(255, 255, 255, 255);
            bool box = false;
            bool boxCorner = false;
            int cornerSize = 16;
            ImVec4 cornercolor = ImColor(255, 255, 255, 255);
            ImVec4 boxcolor = ImColor(255, 255, 255, 255);
            bool playerName = false;
            int playerNamePos = 1;   // 0 Top, 1 Bottom
            ImVec4 PNcolor = ImColor(255, 255, 255, 255);
            bool playerDistance = false;
            ImVec4 distancecolor = ImColor(255, 255, 255, 255);
            bool playerMoney = false;
            ImVec4 moneycolor = ImColor(255, 255, 255, 255);
            bool playerLines = false;
            ImVec4 linescolor = ImColor(255, 255, 255, 160);
            bool lifebar = false;
            int lifebarpos = 0;      // 0 Left, 1 Right
            bool armorbar = false;
            int armorbarpos = 1;     // 0 Left, 1 Right
            bool healthText = false;
            int healthTextPos = 0;   // 0 Left, 1 Right
            bool armorText = false;
            int armorTextPos = 1;    // 0 Left, 1 Right
            bool weaponIcon = false;
            int weaponIconPos = 0;   // 0 Top, 1 Bottom
            ImVec4 WIcolor = ImColor(255, 255, 255, 255);
            ImVec4 healthColor = ImColor(120, 255, 120, 255);
            ImVec4 armorColor = ImColor(150, 190, 255, 255);
            bool chams = false;
            ImVec4 chamsColor = ImColor(86, 192, 251, 255);

            // Vesta-style player ESP additions
            bool boxFill = false;
            bool boxOutline = true;
            ImVec4 boxOccludedColor = ImColor(160, 50, 50, 180);
            ImVec4 boxFillColor = ImColor(60, 200, 100, 80);
            ImVec4 boxFillOccludedColor = ImColor(100, 100, 110, 80);
            ImVec4 skeletonOccludedColor = ImColor(255, 255, 255, 140);
            bool headCircle = false;
            ImVec4 headCircleColor = ImColor(255, 255, 255, 255);
            bool viewLine = false;
            int viewLineLength = 50;
            ImVec4 viewLineColor = ImColor(255, 255, 255, 255);
            bool offscreenArrows = false;
            int offscreenArrowSize = 22;
            int offscreenArrowRadius = 377;
            ImVec4 offscreenArrowColor = ImColor(204, 230, 241, 255);
            bool weaponAmmo = false;
            int weaponDisplay = 0;   // 0 Icon, 1 Text, 2 Icon + Text

            // ---------------- ESP Team ----------------
            bool enableESPTeam = false;
            bool teamSkeleton = false;
            bool teamBoneMarker = false;
            bool teamChinaHat = false;
            bool teamBox = false;
            bool teamBoxCorner = false;
            int teamCornerSize = 16;
            bool teamName = false;
            bool teamDistance = false;
            bool teamMoney = false;
            bool teamLines = false;
            bool teamHealthBar = false;
            bool teamArmorBar = false;
            bool teamHealthText = false;
            bool teamArmorText = false;
            bool teamWeapon = false;
            bool teamChams = false;
            int teamSkeletonThickness = 1;
            int teamWeaponPos = 0;
            int teamNamePos = 1;
            int teamHealthTextPos = 0;
            int teamArmorTextPos = 1;
            int teamHealthBarPos = 0;
            int teamArmorBarPos = 1;
            ImVec4 teamSkeletonColor = ImColor(255, 255, 255, 210);
            ImVec4 teamBoneColor = ImColor(255, 255, 255, 255);
            ImVec4 teamChinaHatColor = ImColor(255, 255, 255, 255);
            ImVec4 teamCornerColor = ImColor(255, 255, 255, 255);
            ImVec4 teamBoxColor = ImColor(255, 255, 255, 255);
            ImVec4 teamNameColor = ImColor(255, 255, 255, 255);
            ImVec4 teamDistanceColor = ImColor(255, 255, 255, 255);
            ImVec4 teamMoneyColor = ImColor(255, 255, 255, 255);
            ImVec4 teamLinesColor = ImColor(255, 255, 255, 160);
            ImVec4 teamWeaponColor = ImColor(255, 255, 255, 255);
            ImVec4 teamChamsColor = ImColor(86, 192, 251, 255);
            bool teamBoxFill = false;
            bool teamBoxOutline = true;
            ImVec4 teamBoxOccludedColor = ImColor(160, 50, 50, 180);
            ImVec4 teamBoxFillColor = ImColor(60, 200, 100, 80);
            ImVec4 teamBoxFillOccludedColor = ImColor(100, 100, 110, 80);
            ImVec4 teamSkeletonOccludedColor = ImColor(255, 255, 255, 140);
            bool teamHeadCircle = false;
            ImVec4 teamHeadCircleColor = ImColor(255, 255, 255, 255);
            bool teamViewLine = false;
            int teamViewLineLength = 50;
            ImVec4 teamViewLineColor = ImColor(255, 255, 255, 255);
            bool teamWeaponAmmo = false;
            int teamWeaponDisplay = 0;

            // ---------------- ESP World ----------------
            bool enableESPWorld = false;
            bool worldC4Dropped = false;
            bool worldC4Player = false;
            bool worldWeaponDropped = false;
            bool worldChicken = false;
            bool worldHostage = false;
            bool worldGrenades = false;
            int c4Style = 0;         // 0 Icon, 1 Name
            int weaponStyle = 0;     // 0 Icon, 1 Name
            int grenadeStyle = 0;    // 0 Icon, 1 Name
            ImVec4 playerC4Color = ImColor(255, 85, 85, 255);
            ImVec4 chickenColor = ImColor(255, 255, 255, 255);
            ImVec4 droppedWeaponColor = ImColor(255, 255, 255, 255);
            ImVec4 hostageColor = ImColor(255, 255, 255, 255);
            ImVec4 grenadeColor = ImColor(255, 255, 255, 255);
            ImVec4 droppedC4Color = ImColor(255, 180, 60, 255);

            // Vesta-style world ESP additions
            int worldMaxDistance = 40;
            bool worldItemName = false;
            bool worldItemAmmo = true;
            int worldProjectileMode = 0;   // 0 Indicator, 1 Text
            bool worldProjectileIcon = true;
            bool worldProjectileTimer = true;
            bool worldProjectileInferno = true;
            ImVec4 projectileDefaultColor = ImColor(195, 200, 215, 200);
            ImVec4 projectileHeColor = ImColor(220, 150, 150, 220);
            ImVec4 projectileFlashColor = ImColor(230, 220, 150, 220);
            ImVec4 projectileSmokeColor = ImColor(160, 200, 180, 220);
            ImVec4 projectileMolotovColor = ImColor(220, 170, 130, 220);
            ImVec4 projectileDecoyColor = ImColor(200, 200, 200, 200);
            bool worldBombIndicator = true;
            bool worldBombTimer = true;
            bool worldBombInfo = true;
            ImVec4 worldBombActiveColor = ImColor(255, 200, 50, 255);
            ImVec4 worldBombColorT = ImColor(255, 180, 50, 255);
            ImVec4 worldBombColorCT = ImColor(50, 180, 255, 255);
            ImVec4 worldBombTimerColor = ImColor(255, 220, 100, 255);
            bool worldBombSafeZone = false;

            // ---------------- Misc ----------------
            bool NoFlash = false;
            bool BunnyHop = false;
            bool JumpBug = false;
            bool EdgeJump = false;
            int EdgeJumpKey = VK_XBUTTON1;
            bool AutoStop = false;
            bool AutoAccept = false;
            bool BombPanel = false;
            bool SpectatorList = false;
            bool Watermark = true;
            bool FeaturesList = false;
            bool RevealRadar = false;
            bool FovChanger = false;
            int FovValue = 90;
            bool AspectRatio = false;
            float AspectRatioValue = 1.777778f;
            bool CrosshairOnScope = true;
            bool RadarWeb = false;
            bool NadeHelper = false;
            int nadeAimKey = VK_XBUTTON2;
            int nadeAimKeyState = 0;
            float nadeDrawDistance = 800.0f;
            float nadeStandDistance = 220.0f;
            float nadeStandRadius = 22.0f;
            float nadeReleaseRadius = 6.0f;
            float nadeHeightTolerance = 8.0f;
            bool nadeShowAction = true;
            bool nadeShowDistance = true;
            bool nadeAimAssist = true;
            bool nadeAutoRelease = true;
            int nadeAimSmoothing = 18;
            float nadeAimThreshold = 0.35f;
            int nadeLockTimeMs = 45;
            ImVec4 nadePlaqueBackground = ImColor(12, 13, 18, 205);
            ImVec4 nadePlaqueText = ImColor(245, 245, 250, 255);
            ImVec4 nadePlaqueAccent = ImColor(120, 170, 255, 255);
            ImVec4 nadeStandMarker = ImColor(120, 170, 255, 235);
            ImVec4 nadeStandMarkerActive = ImColor(110, 235, 140, 245);
            ImVec4 nadeAimMarker = ImColor(245, 245, 250, 235);

            // Legacy toggles kept so older configs do not break.
            bool BombESP = false;
            bool DroppedItems = false;
            bool ProjectileESP = false;

            // Runtime state (not persisted)
            bool aimToggled = false;
            bool triggerToggled = false;
        } All;

        struct Others
        {
            bool CaptureBypass = false;   // legacy key
            bool StreamMode = false;
            bool StretchedPanel = false;
            int MenuKey = VK_INSERT;
            int MenuKeyState = 0;
            ImVec4 MenuColor = ImVec4(86 / 255.f, 192 / 255.f, 251 / 255.f, 1.f);
            float MenuX = 0.0f;
            float MenuY = 0.0f;
            bool MenuPosSaved = false;
        } Others;
    };
}

inline Cheat::Options g_Options;
