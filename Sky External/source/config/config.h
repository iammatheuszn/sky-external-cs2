#pragma once

#include <Windows.h>
#include <filesystem>
#include <fstream>
#include <string>

#include "json.hpp"
#include "Options.hpp"
#include "../features/frame.h"

namespace config
{
    class ConfigSystem
    {
    private:
        static constexpr const char* DefaultName = "settings";

        static std::filesystem::path GetConfigFolder()
        {
            wchar_t profile[MAX_PATH] = {};
            const DWORD length = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
            std::filesystem::path folder;
            if (length > 0 && length < MAX_PATH)
                folder = std::filesystem::path(profile);
            else
            {
                std::error_code ec;
                folder = std::filesystem::current_path(ec);
            }
            folder /= L".skyexternal";
            std::error_code ec;
            std::filesystem::create_directories(folder, ec);
            return folder;
        }

        static std::filesystem::path GetConfigPath(const std::string& configName)
        {
            const std::string fileName = (configName.empty() ? std::string(DefaultName) : configName) + ".json";
            return GetConfigFolder() / fileName;
        }

        static bool WriteTextFile(const std::filesystem::path& path, const std::string& text)
        {
            std::filesystem::path temporary = path;
            temporary += L".tmp";
            {
                std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
                if (!stream.is_open())
                    return false;
                stream.write(text.data(), static_cast<std::streamsize>(text.size()));
                if (!stream.good())
                    return false;
            }
            if (MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
                return true;
            std::error_code ec;
            std::filesystem::rename(temporary, path, ec);
            return !ec;
        }

        static nlohmann::json BuildJson()
        {
            nlohmann::json j;
            auto& o = g_Options.All;
            auto putColor = [&j](const char* key, const ImVec4& color)
            {
                j[key] = { color.x, color.y, color.z, color.w };
            };

            
            j["EnableAimbot"] = o.EnableAimbot;
            j["AimBind"] = o.AimBind;
            j["aimVisibleOnly"] = o.aimVisibleOnly;
            j["aimTeamTarget"] = o.aimTeamTarget;
            j["showfov"] = o.showfov;
            putColor("fovcolor", o.fovcolor);
            j["aimMaxDistance"] = o.aimMaxDistance;
            j["fov"] = o.fov;
            j["smoothingX"] = o.smoothingX;
            j["smoothingY"] = o.smoothingY;
            j["hitboxtarget"] = o.hitboxtarget;
            j["aimType"] = o.aimType;

            
            j["enableautofire"] = o.enableautofire;
            j["autofireBind"] = o.autofireBind;
            j["triggerVisibleOnly"] = o.triggerVisibleOnly;
            j["triggerTeamTarget"] = o.triggerTeamTarget;
            j["triggerShowFov"] = o.triggerShowFov;
            putColor("triggerFovColor", o.triggerFovColor);
            j["triggerMaxDistance"] = o.triggerMaxDistance;
            j["triggerFov"] = o.triggerFov;
            j["triggerMinDelay"] = o.triggerMinDelay;
            j["triggerMaxDelay"] = o.triggerMaxDelay;
            j["triggerType"] = o.triggerType;
            j["autofiremode"] = o.autofiremode;
            j["triggerAutowall"] = o.triggerAutowall;
            j["triggerHitChance"] = o.triggerHitChance;
            j["triggerMinDamage"] = o.triggerMinDamage;
            j["triggerHitParts"] = o.triggerHitParts;
            j["triggerDelayAfter"] = o.triggerDelayAfter;
            j["triggerRandomize"] = o.triggerRandomize;
            j["triggerReaction"] = o.triggerReaction;
            j["triggerLethalOnly"] = o.triggerLethalOnly;
            j["triggerAutoStop"] = o.triggerAutoStop;
            j["triggerPredictive"] = o.triggerPredictive;

            
            j["enableRCS"] = o.enableRCS;
            j["rcsStrength"] = o.rcsStrength;

            
            j["enableESP"] = o.enableESP;
            j["skeleton"] = o.skeleton;
            j["SkeletonThickness"] = o.SkeletonThickness;
            putColor("skeletoncolor", o.skeletoncolor);
            j["boneMarker"] = o.boneMarker;
            putColor("bonecolor", o.bonecolor);
            j["chinaHat"] = o.chinaHat;
            putColor("chinaHatColor", o.chinaHatColor);
            j["box"] = o.box;
            j["boxCorner"] = o.boxCorner;
            j["cornerSize"] = o.cornerSize;
            putColor("cornercolor", o.cornercolor);
            putColor("boxcolor", o.boxcolor);
            j["playerName"] = o.playerName;
            j["playerNamePos"] = o.playerNamePos;
            putColor("PNcolor", o.PNcolor);
            j["playerDistance"] = o.playerDistance;
            putColor("distancecolor", o.distancecolor);
            j["playerMoney"] = o.playerMoney;
            putColor("moneycolor", o.moneycolor);
            j["playerLines"] = o.playerLines;
            putColor("linescolor", o.linescolor);
            j["lifebar"] = o.lifebar;
            j["lifebarpos"] = o.lifebarpos;
            j["armorbar"] = o.armorbar;
            j["armorbarpos"] = o.armorbarpos;
            j["healthText"] = o.healthText;
            j["healthTextPos"] = o.healthTextPos;
            j["armorText"] = o.armorText;
            j["armorTextPos"] = o.armorTextPos;
            j["weaponIcon"] = o.weaponIcon;
            j["weaponIconPos"] = o.weaponIconPos;
            putColor("WIcolor", o.WIcolor);
            putColor("healthColor", o.healthColor);
            putColor("armorColor", o.armorColor);
            j["chams"] = o.chams;
            putColor("chamsColor", o.chamsColor);
            j["boxFill"] = o.boxFill;
            j["boxOutline"] = o.boxOutline;
            putColor("boxOccludedColor", o.boxOccludedColor);
            putColor("boxFillColor", o.boxFillColor);
            putColor("boxFillOccludedColor", o.boxFillOccludedColor);
            putColor("skeletonOccludedColor", o.skeletonOccludedColor);
            j["headCircle"] = o.headCircle;
            putColor("headCircleColor", o.headCircleColor);
            j["viewLine"] = o.viewLine;
            j["viewLineLength"] = o.viewLineLength;
            putColor("viewLineColor", o.viewLineColor);
            j["offscreenArrows"] = o.offscreenArrows;
            j["offscreenArrowSize"] = o.offscreenArrowSize;
            j["offscreenArrowRadius"] = o.offscreenArrowRadius;
            putColor("offscreenArrowColor", o.offscreenArrowColor);
            j["weaponAmmo"] = o.weaponAmmo;
            j["weaponDisplay"] = o.weaponDisplay;

            
            j["enableESPTeam"] = o.enableESPTeam;
            j["teamSkeleton"] = o.teamSkeleton;
            j["teamBoneMarker"] = o.teamBoneMarker;
            j["teamChinaHat"] = o.teamChinaHat;
            j["teamBox"] = o.teamBox;
            j["teamBoxCorner"] = o.teamBoxCorner;
            j["teamCornerSize"] = o.teamCornerSize;
            j["teamName"] = o.teamName;
            j["teamDistance"] = o.teamDistance;
            j["teamMoney"] = o.teamMoney;
            j["teamLines"] = o.teamLines;
            j["teamHealthBar"] = o.teamHealthBar;
            j["teamArmorBar"] = o.teamArmorBar;
            j["teamHealthText"] = o.teamHealthText;
            j["teamArmorText"] = o.teamArmorText;
            j["teamWeapon"] = o.teamWeapon;
            j["teamChams"] = o.teamChams;
            j["teamSkeletonThickness"] = o.teamSkeletonThickness;
            j["teamWeaponPos"] = o.teamWeaponPos;
            j["teamNamePos"] = o.teamNamePos;
            j["teamHealthTextPos"] = o.teamHealthTextPos;
            j["teamArmorTextPos"] = o.teamArmorTextPos;
            j["teamHealthBarPos"] = o.teamHealthBarPos;
            j["teamArmorBarPos"] = o.teamArmorBarPos;
            putColor("teamSkeletonColor", o.teamSkeletonColor);
            putColor("teamBoneColor", o.teamBoneColor);
            putColor("teamChinaHatColor", o.teamChinaHatColor);
            putColor("teamCornerColor", o.teamCornerColor);
            putColor("teamBoxColor", o.teamBoxColor);
            putColor("teamNameColor", o.teamNameColor);
            putColor("teamDistanceColor", o.teamDistanceColor);
            putColor("teamMoneyColor", o.teamMoneyColor);
            putColor("teamLinesColor", o.teamLinesColor);
            putColor("teamWeaponColor", o.teamWeaponColor);
            putColor("teamChamsColor", o.teamChamsColor);
            j["teamBoxFill"] = o.teamBoxFill;
            j["teamBoxOutline"] = o.teamBoxOutline;
            putColor("teamBoxOccludedColor", o.teamBoxOccludedColor);
            putColor("teamBoxFillColor", o.teamBoxFillColor);
            putColor("teamBoxFillOccludedColor", o.teamBoxFillOccludedColor);
            putColor("teamSkeletonOccludedColor", o.teamSkeletonOccludedColor);
            j["teamHeadCircle"] = o.teamHeadCircle;
            putColor("teamHeadCircleColor", o.teamHeadCircleColor);
            j["teamViewLine"] = o.teamViewLine;
            j["teamViewLineLength"] = o.teamViewLineLength;
            putColor("teamViewLineColor", o.teamViewLineColor);
            j["teamWeaponAmmo"] = o.teamWeaponAmmo;
            j["teamWeaponDisplay"] = o.teamWeaponDisplay;

            
            j["enableESPWorld"] = o.enableESPWorld;
            j["worldC4Dropped"] = o.worldC4Dropped;
            j["worldC4Player"] = o.worldC4Player;
            j["worldWeaponDropped"] = o.worldWeaponDropped;
            j["worldChicken"] = o.worldChicken;
            j["worldHostage"] = o.worldHostage;
            j["worldGrenades"] = o.worldGrenades;
            j["c4Style"] = o.c4Style;
            j["weaponStyle"] = o.weaponStyle;
            j["grenadeStyle"] = o.grenadeStyle;
            putColor("playerC4Color", o.playerC4Color);
            putColor("chickenColor", o.chickenColor);
            putColor("droppedWeaponColor", o.droppedWeaponColor);
            putColor("hostageColor", o.hostageColor);
            putColor("grenadeColor", o.grenadeColor);
            putColor("droppedC4Color", o.droppedC4Color);
            j["worldMaxDistance"] = o.worldMaxDistance;
            j["worldItemName"] = o.worldItemName;
            j["worldItemAmmo"] = o.worldItemAmmo;
            j["worldProjectileMode"] = o.worldProjectileMode;
            j["worldProjectileIcon"] = o.worldProjectileIcon;
            j["worldProjectileTimer"] = o.worldProjectileTimer;
            j["worldProjectileInferno"] = o.worldProjectileInferno;
            putColor("projectileDefaultColor", o.projectileDefaultColor);
            putColor("projectileHeColor", o.projectileHeColor);
            putColor("projectileFlashColor", o.projectileFlashColor);
            putColor("projectileSmokeColor", o.projectileSmokeColor);
            putColor("projectileMolotovColor", o.projectileMolotovColor);
            putColor("projectileDecoyColor", o.projectileDecoyColor);
            j["worldBombIndicator"] = o.worldBombIndicator;
            j["worldBombTimer"] = o.worldBombTimer;
            j["worldBombInfo"] = o.worldBombInfo;
            putColor("worldBombActiveColor", o.worldBombActiveColor);
            putColor("worldBombColorT", o.worldBombColorT);
            putColor("worldBombColorCT", o.worldBombColorCT);
            putColor("worldBombTimerColor", o.worldBombTimerColor);
            j["worldBombSafeZone"] = o.worldBombSafeZone;

            
            j["NoFlash"] = o.NoFlash;
            j["BunnyHop"] = o.BunnyHop;
            j["JumpBug"] = o.JumpBug;
            j["EdgeJump"] = o.EdgeJump;
            j["EdgeJumpKey"] = o.EdgeJumpKey;
            j["AutoStop"] = o.AutoStop;
            j["AutoAccept"] = o.AutoAccept;
            j["BombPanel"] = o.BombPanel;
            j["SpectatorList"] = o.SpectatorList;
            j["Watermark"] = o.Watermark;
            j["FeaturesList"] = o.FeaturesList;
            j["RevealRadar"] = o.RevealRadar;
            j["FovChanger"] = o.FovChanger;
            j["FovValue"] = o.FovValue;
            j["AspectRatio"] = o.AspectRatio;
            j["AspectRatioValue"] = o.AspectRatioValue;
            j["CrosshairOnScope"] = o.CrosshairOnScope;
            j["RadarWeb"] = o.RadarWeb;
            j["NadeHelper"] = o.NadeHelper;
            j["nadeAimKey"] = o.nadeAimKey;
            j["nadeDrawDistance"] = o.nadeDrawDistance;
            j["nadeStandDistance"] = o.nadeStandDistance;
            j["nadeStandRadius"] = o.nadeStandRadius;
            j["nadeReleaseRadius"] = o.nadeReleaseRadius;
            j["nadeHeightTolerance"] = o.nadeHeightTolerance;
            j["nadeShowAction"] = o.nadeShowAction;
            j["nadeShowDistance"] = o.nadeShowDistance;
            j["nadeAimAssist"] = o.nadeAimAssist;
            j["nadeAutoRelease"] = o.nadeAutoRelease;
            j["nadeAimSmoothing"] = o.nadeAimSmoothing;
            j["nadeAimThreshold"] = o.nadeAimThreshold;
            j["nadeLockTimeMs"] = o.nadeLockTimeMs;
            putColor("nadePlaqueBackground", o.nadePlaqueBackground);
            putColor("nadePlaqueText", o.nadePlaqueText);
            putColor("nadePlaqueAccent", o.nadePlaqueAccent);
            putColor("nadeStandMarker", o.nadeStandMarker);
            putColor("nadeStandMarkerActive", o.nadeStandMarkerActive);
            putColor("nadeAimMarker", o.nadeAimMarker);
            j["BombESP"] = o.BombESP;
            j["DroppedItems"] = o.DroppedItems;
            j["ProjectileESP"] = o.ProjectileESP;

            
            j["CaptureBypass"] = g_Options.Others.CaptureBypass;
            j["StreamMode"] = g_Options.Others.StreamMode;
            j["StretchedPanel"] = g_Options.Others.StretchedPanel;
            j["MenuKey"] = g_Options.Others.MenuKey;
            putColor("MenuColor", g_Options.Others.MenuColor);
            j["MenuX"] = g_Options.Others.MenuX;
            j["MenuY"] = g_Options.Others.MenuY;
            j["MenuPosSaved"] = g_Options.Others.MenuPosSaved;

            
            const features::PanelPositions positions = features::GetPanelPositions();
            const auto panelJson = [](const features::PanelPosition& position)
            {
                return nlohmann::json{ { "valid", position.valid }, { "x", position.x }, { "y", position.y } };
            };
            j["panels"] = {
                { "watermark", panelJson(positions.watermark) },
                { "featuresList", panelJson(positions.featuresList) },
                { "spectatorList", panelJson(positions.spectatorList) },
                { "bomb", panelJson(positions.bomb) }
            };
            return j;
        }

        static void ApplyJson(const nlohmann::json& j)
        {
            if (!j.is_object())
                return;
            auto& o = g_Options.All;
            const auto getBool = [&j](const char* key, bool& value)
            {
                if (j.contains(key) && j[key].is_boolean())
                    value = j[key].get<bool>();
            };
            const auto getInt = [&j](const char* key, int& value)
            {
                if (j.contains(key) && j[key].is_number())
                    value = j[key].get<int>();
            };
            const auto getFloat = [&j](const char* key, float& value)
            {
                if (j.contains(key) && j[key].is_number())
                    value = j[key].get<float>();
            };
            const auto getColor = [&j](const char* key, ImVec4& color)
            {
                if (j.contains(key) && j[key].is_array() && j[key].size() == 4)
                {
                    color.x = j[key][0].get<float>();
                    color.y = j[key][1].get<float>();
                    color.z = j[key][2].get<float>();
                    color.w = j[key][3].get<float>();
                }
            };

            
            getBool("EnableAimbot", o.EnableAimbot);
            getInt("AimBind", o.AimBind);
            getBool("aimVisibleOnly", o.aimVisibleOnly);
            getBool("aimTeamTarget", o.aimTeamTarget);
            getBool("showfov", o.showfov);
            getColor("fovcolor", o.fovcolor);
            getInt("aimMaxDistance", o.aimMaxDistance);
            getInt("fov", o.fov);
            getInt("smoothingX", o.smoothingX);
            getInt("smoothingY", o.smoothingY);
            getInt("hitboxtarget", o.hitboxtarget);
            getInt("aimType", o.aimType);

            
            getBool("enableautofire", o.enableautofire);
            getInt("autofireBind", o.autofireBind);
            getBool("triggerVisibleOnly", o.triggerVisibleOnly);
            getBool("triggerTeamTarget", o.triggerTeamTarget);
            getBool("triggerShowFov", o.triggerShowFov);
            getColor("triggerFovColor", o.triggerFovColor);
            getInt("triggerMaxDistance", o.triggerMaxDistance);
            getInt("triggerFov", o.triggerFov);
            getInt("triggerMinDelay", o.triggerMinDelay);
            getInt("triggerMaxDelay", o.triggerMaxDelay);
            getInt("triggerType", o.triggerType);
            getInt("autofiremode", o.autofiremode);
            getBool("triggerAutowall", o.triggerAutowall);
            getInt("triggerHitChance", o.triggerHitChance);
            getInt("triggerMinDamage", o.triggerMinDamage);
            getInt("triggerHitParts", o.triggerHitParts);
            getInt("triggerDelayAfter", o.triggerDelayAfter);
            getInt("triggerRandomize", o.triggerRandomize);
            getInt("triggerReaction", o.triggerReaction);
            getBool("triggerLethalOnly", o.triggerLethalOnly);
            getBool("triggerAutoStop", o.triggerAutoStop);
            getBool("triggerPredictive", o.triggerPredictive);

            
            getBool("enableRCS", o.enableRCS);
            getFloat("rcsStrength", o.rcsStrength);

            
            getBool("enableESP", o.enableESP);
            getBool("skeleton", o.skeleton);
            getInt("SkeletonThickness", o.SkeletonThickness);
            getColor("skeletoncolor", o.skeletoncolor);
            getBool("boneMarker", o.boneMarker);
            getColor("bonecolor", o.bonecolor);
            getBool("chinaHat", o.chinaHat);
            getColor("chinaHatColor", o.chinaHatColor);
            getBool("box", o.box);
            getBool("boxCorner", o.boxCorner);
            getInt("cornerSize", o.cornerSize);
            getColor("cornercolor", o.cornercolor);
            getColor("boxcolor", o.boxcolor);
            getBool("playerName", o.playerName);
            getInt("playerNamePos", o.playerNamePos);
            getColor("PNcolor", o.PNcolor);
            getBool("playerDistance", o.playerDistance);
            getColor("distancecolor", o.distancecolor);
            getBool("playerMoney", o.playerMoney);
            getColor("moneycolor", o.moneycolor);
            getBool("playerLines", o.playerLines);
            getColor("linescolor", o.linescolor);
            getBool("lifebar", o.lifebar);
            getInt("lifebarpos", o.lifebarpos);
            getBool("armorbar", o.armorbar);
            getInt("armorbarpos", o.armorbarpos);
            getBool("healthText", o.healthText);
            getInt("healthTextPos", o.healthTextPos);
            getBool("armorText", o.armorText);
            getInt("armorTextPos", o.armorTextPos);
            getBool("weaponIcon", o.weaponIcon);
            getInt("weaponIconPos", o.weaponIconPos);
            getColor("WIcolor", o.WIcolor);
            getColor("healthColor", o.healthColor);
            getColor("armorColor", o.armorColor);
            getBool("chams", o.chams);
            getColor("chamsColor", o.chamsColor);
            getBool("boxFill", o.boxFill);
            getBool("boxOutline", o.boxOutline);
            getColor("boxOccludedColor", o.boxOccludedColor);
            getColor("boxFillColor", o.boxFillColor);
            getColor("boxFillOccludedColor", o.boxFillOccludedColor);
            getColor("skeletonOccludedColor", o.skeletonOccludedColor);
            getBool("headCircle", o.headCircle);
            getColor("headCircleColor", o.headCircleColor);
            getBool("viewLine", o.viewLine);
            getInt("viewLineLength", o.viewLineLength);
            getColor("viewLineColor", o.viewLineColor);
            getBool("offscreenArrows", o.offscreenArrows);
            getInt("offscreenArrowSize", o.offscreenArrowSize);
            getInt("offscreenArrowRadius", o.offscreenArrowRadius);
            getColor("offscreenArrowColor", o.offscreenArrowColor);
            getBool("weaponAmmo", o.weaponAmmo);
            getInt("weaponDisplay", o.weaponDisplay);

            
            getBool("enableESPTeam", o.enableESPTeam);
            getBool("teamSkeleton", o.teamSkeleton);
            getBool("teamBoneMarker", o.teamBoneMarker);
            getBool("teamChinaHat", o.teamChinaHat);
            getBool("teamBox", o.teamBox);
            getBool("teamBoxCorner", o.teamBoxCorner);
            getInt("teamCornerSize", o.teamCornerSize);
            getBool("teamName", o.teamName);
            getBool("teamDistance", o.teamDistance);
            getBool("teamMoney", o.teamMoney);
            getBool("teamLines", o.teamLines);
            getBool("teamHealthBar", o.teamHealthBar);
            getBool("teamArmorBar", o.teamArmorBar);
            getBool("teamHealthText", o.teamHealthText);
            getBool("teamArmorText", o.teamArmorText);
            getBool("teamWeapon", o.teamWeapon);
            getBool("teamChams", o.teamChams);
            getInt("teamSkeletonThickness", o.teamSkeletonThickness);
            getInt("teamWeaponPos", o.teamWeaponPos);
            getInt("teamNamePos", o.teamNamePos);
            getInt("teamHealthTextPos", o.teamHealthTextPos);
            getInt("teamArmorTextPos", o.teamArmorTextPos);
            getInt("teamHealthBarPos", o.teamHealthBarPos);
            getInt("teamArmorBarPos", o.teamArmorBarPos);
            getColor("teamSkeletonColor", o.teamSkeletonColor);
            getColor("teamBoneColor", o.teamBoneColor);
            getColor("teamChinaHatColor", o.teamChinaHatColor);
            getColor("teamCornerColor", o.teamCornerColor);
            getColor("teamBoxColor", o.teamBoxColor);
            getColor("teamNameColor", o.teamNameColor);
            getColor("teamDistanceColor", o.teamDistanceColor);
            getColor("teamMoneyColor", o.teamMoneyColor);
            getColor("teamLinesColor", o.teamLinesColor);
            getColor("teamWeaponColor", o.teamWeaponColor);
            getColor("teamChamsColor", o.teamChamsColor);
            getBool("teamBoxFill", o.teamBoxFill);
            getBool("teamBoxOutline", o.teamBoxOutline);
            getColor("teamBoxOccludedColor", o.teamBoxOccludedColor);
            getColor("teamBoxFillColor", o.teamBoxFillColor);
            getColor("teamBoxFillOccludedColor", o.teamBoxFillOccludedColor);
            getColor("teamSkeletonOccludedColor", o.teamSkeletonOccludedColor);
            getBool("teamHeadCircle", o.teamHeadCircle);
            getColor("teamHeadCircleColor", o.teamHeadCircleColor);
            getBool("teamViewLine", o.teamViewLine);
            getInt("teamViewLineLength", o.teamViewLineLength);
            getColor("teamViewLineColor", o.teamViewLineColor);
            getBool("teamWeaponAmmo", o.teamWeaponAmmo);
            getInt("teamWeaponDisplay", o.teamWeaponDisplay);

            
            getBool("enableESPWorld", o.enableESPWorld);
            getBool("worldC4Dropped", o.worldC4Dropped);
            getBool("worldC4Player", o.worldC4Player);
            getBool("worldWeaponDropped", o.worldWeaponDropped);
            getBool("worldChicken", o.worldChicken);
            getBool("worldHostage", o.worldHostage);
            getBool("worldGrenades", o.worldGrenades);
            getInt("c4Style", o.c4Style);
            getInt("weaponStyle", o.weaponStyle);
            getInt("grenadeStyle", o.grenadeStyle);
            getColor("playerC4Color", o.playerC4Color);
            getColor("chickenColor", o.chickenColor);
            getColor("droppedWeaponColor", o.droppedWeaponColor);
            getColor("hostageColor", o.hostageColor);
            getColor("grenadeColor", o.grenadeColor);
            getColor("droppedC4Color", o.droppedC4Color);
            getInt("worldMaxDistance", o.worldMaxDistance);
            getBool("worldItemName", o.worldItemName);
            getBool("worldItemAmmo", o.worldItemAmmo);
            getInt("worldProjectileMode", o.worldProjectileMode);
            getBool("worldProjectileIcon", o.worldProjectileIcon);
            getBool("worldProjectileTimer", o.worldProjectileTimer);
            getBool("worldProjectileInferno", o.worldProjectileInferno);
            getColor("projectileDefaultColor", o.projectileDefaultColor);
            getColor("projectileHeColor", o.projectileHeColor);
            getColor("projectileFlashColor", o.projectileFlashColor);
            getColor("projectileSmokeColor", o.projectileSmokeColor);
            getColor("projectileMolotovColor", o.projectileMolotovColor);
            getColor("projectileDecoyColor", o.projectileDecoyColor);
            getBool("worldBombIndicator", o.worldBombIndicator);
            getBool("worldBombTimer", o.worldBombTimer);
            getBool("worldBombInfo", o.worldBombInfo);
            getColor("worldBombActiveColor", o.worldBombActiveColor);
            getColor("worldBombColorT", o.worldBombColorT);
            getColor("worldBombColorCT", o.worldBombColorCT);
            getColor("worldBombTimerColor", o.worldBombTimerColor);
            getBool("worldBombSafeZone", o.worldBombSafeZone);

            
            getBool("NoFlash", o.NoFlash);
            getBool("BunnyHop", o.BunnyHop);
            getBool("JumpBug", o.JumpBug);
            getBool("EdgeJump", o.EdgeJump);
            getInt("EdgeJumpKey", o.EdgeJumpKey);
            getBool("AutoStop", o.AutoStop);
            getBool("AutoAccept", o.AutoAccept);
            getBool("BombPanel", o.BombPanel);
            getBool("SpectatorList", o.SpectatorList);
            getBool("Watermark", o.Watermark);
            getBool("FeaturesList", o.FeaturesList);
            getBool("RevealRadar", o.RevealRadar);
            getBool("FovChanger", o.FovChanger);
            getInt("FovValue", o.FovValue);
            getBool("AspectRatio", o.AspectRatio);
            getFloat("AspectRatioValue", o.AspectRatioValue);
            getBool("CrosshairOnScope", o.CrosshairOnScope);
            getBool("RadarWeb", o.RadarWeb);
            getBool("NadeHelper", o.NadeHelper);
            getInt("nadeAimKey", o.nadeAimKey);
            getFloat("nadeDrawDistance", o.nadeDrawDistance);
            getFloat("nadeStandDistance", o.nadeStandDistance);
            getFloat("nadeStandRadius", o.nadeStandRadius);
            getFloat("nadeReleaseRadius", o.nadeReleaseRadius);
            getFloat("nadeHeightTolerance", o.nadeHeightTolerance);
            getBool("nadeShowAction", o.nadeShowAction);
            getBool("nadeShowDistance", o.nadeShowDistance);
            getBool("nadeAimAssist", o.nadeAimAssist);
            getBool("nadeAutoRelease", o.nadeAutoRelease);
            getInt("nadeAimSmoothing", o.nadeAimSmoothing);
            getFloat("nadeAimThreshold", o.nadeAimThreshold);
            getInt("nadeLockTimeMs", o.nadeLockTimeMs);
            getColor("nadePlaqueBackground", o.nadePlaqueBackground);
            getColor("nadePlaqueText", o.nadePlaqueText);
            getColor("nadePlaqueAccent", o.nadePlaqueAccent);
            getColor("nadeStandMarker", o.nadeStandMarker);
            getColor("nadeStandMarkerActive", o.nadeStandMarkerActive);
            getColor("nadeAimMarker", o.nadeAimMarker);
            getBool("BombESP", o.BombESP);
            getBool("DroppedItems", o.DroppedItems);
            getBool("ProjectileESP", o.ProjectileESP);

            
            getBool("CaptureBypass", g_Options.Others.CaptureBypass);
            getBool("StreamMode", g_Options.Others.StreamMode);
            getBool("StretchedPanel", g_Options.Others.StretchedPanel);
            getInt("MenuKey", g_Options.Others.MenuKey);
            getColor("MenuColor", g_Options.Others.MenuColor);
            getFloat("MenuX", g_Options.Others.MenuX);
            getFloat("MenuY", g_Options.Others.MenuY);
            getBool("MenuPosSaved", g_Options.Others.MenuPosSaved);

            if (j.contains("panels") && j["panels"].is_object())
            {
                const auto& pj = j["panels"];
                features::PanelPositions positions;
                const auto readPosition = [&pj](const char* key, features::PanelPosition& position)
                {
                    if (pj.contains(key) && pj[key].is_object())
                    {
                        position.valid = pj[key].value("valid", false);
                        position.x = pj[key].value("x", 0.0f);
                        position.y = pj[key].value("y", 0.0f);
                    }
                };
                readPosition("watermark", positions.watermark);
                readPosition("featuresList", positions.featuresList);
                readPosition("spectatorList", positions.spectatorList);
                readPosition("bomb", positions.bomb);
                features::SetPanelPositions(positions);
            }

            
            o.AimBindState = 0;
            o.autofireBindState = 0;
            o.nadeAimKeyState = 0;
            o.aimToggled = false;
            o.triggerToggled = false;
            g_Options.Others.MenuKeyState = 0;
        }

        inline static std::string lastSerialized;
        inline static ULONGLONG lastAutoSaveTick = 0;

    public:
        static bool Load(const std::string& configName = DefaultName)
        {
            const auto path = GetConfigPath(configName);
            if (!std::filesystem::exists(path))
            {
                lastSerialized = BuildJson().dump();
                return false;
            }
            try
            {
                std::ifstream stream(path, std::ios::binary);
                if (!stream.is_open())
                    return false;
                nlohmann::json j;
                stream >> j;
                ApplyJson(j);
                lastSerialized = BuildJson().dump();
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        static void Save(const std::string& configName = DefaultName)
        {
            try
            {
                const std::string text = BuildJson().dump(2);
                if (WriteTextFile(GetConfigPath(configName), text) && configName == DefaultName)
                    lastSerialized = BuildJson().dump();
            }
            catch (...)
            {
            }
        }

        static void AutoSave()
        {
            const ULONGLONG now = GetTickCount64();
            if (lastAutoSaveTick && now - lastAutoSaveTick < 450)
                return;
            lastAutoSaveTick = now;
            try
            {
                const std::string text = BuildJson().dump();
                if (text == lastSerialized)
                    return;
                if (WriteTextFile(GetConfigPath(DefaultName), text))
                    lastSerialized = text;
            }
            catch (...)
            {
            }
        }

        static void Flush()
        {
            try
            {
                const std::string text = BuildJson().dump(2);
                if (WriteTextFile(GetConfigPath(DefaultName), text))
                    lastSerialized = BuildJson().dump();
            }
            catch (...)
            {
            }
        }
    };
}
