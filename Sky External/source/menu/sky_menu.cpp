#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui_internal.h"
#include "imgui.h"

#include "sky_menu.h"
#include "Options.hpp"
#include "stopped_host.h"
#include "../radar/radar_web.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

namespace
{
    enum SubTab
    {
        SUB_NONE = 0,
        SUB_AIMBOT,
        SUB_TRIGGERBOT,
        SUB_RCS,
        SUB_PLAYERS,
        SUB_TEAM,
        SUB_WORLD,
        SUB_MISC,
        SUB_GRENADE_HELPER,
        SUB_RADAR_WEB,
        SUB_GENERAL
    };

    int currentMainTab = -1;
    SubTab selectedSubTab = SUB_NONE;
    float indicatorAnimY = 0.0f;
    float targetIndicatorY = 0.0f;
    bool initialized = false;

    constexpr float HeaderHeight = 62.0f;
    constexpr float SidebarWidth = 190.0f;
    constexpr float LogoSize = 42.0f;
    constexpr float CardGap = 18.0f;
    const ImVec2 BaseMenuSize(860.0f, 560.0f);

    ImVec2 CurrentMenuSize()
    {
        return BaseMenuSize;
    }

    ImVec2 menuWindowPos(0.0f, 0.0f);
    bool menuWindowPosInitialized = false;

    ULONGLONG splashStartTick = 0;
    bool splashStarted = false;
    bool splashDone = false;
    constexpr ULONGLONG SplashDurationMs = 2800;
    constexpr ULONGLONG SplashHoldMs = 2000;

    void EnsureMenuWindowPos()
    {
        if (menuWindowPosInitialized)
            return;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        const ImVec2 menuSize = CurrentMenuSize();
        if (g_Options.Others.MenuPosSaved)
            menuWindowPos = ImVec2(g_Options.Others.MenuX, g_Options.Others.MenuY);
        else
            menuWindowPos = ImVec2((display.x - menuSize.x) * 0.5f, (display.y - menuSize.y) * 0.5f);
        menuWindowPosInitialized = true;
    }

    ImRect HeaderLogoRect()
    {
        EnsureMenuWindowPos();
        const ImVec2 menuSize = CurrentMenuSize();
        const ImVec2 center(menuWindowPos.x + menuSize.x * 0.5f, menuWindowPos.y + HeaderHeight * 0.5f);
        return ImRect(ImVec2(center.x - LogoSize * 0.5f, center.y - LogoSize * 0.5f),
            ImVec2(center.x + LogoSize * 0.5f, center.y + LogoSize * 0.5f));
    }

    float SmoothStep(float t)
    {
        t = std::clamp(t, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    void ColorRow(const char* label, ImVec4* color, const char* id)
    {
        ImGui::PushFont(InterRegular);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine();
        ImGui::SetCursorPosX(ImGui::GetWindowSize().x - 48.0f);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() - 1.0f);
        if (ImGui::ColorButton(id, *color, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_AlphaPreviewHalf, ImVec2(22, 22)))
            ImGui::OpenPopup(id);
        if (ImGui::BeginPopup(id))
        {
            ImGui::ColorPicker4("##picker", reinterpret_cast<float*>(color),
                ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_AlphaBar |
                ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_PickerHueWheel);
            ImGui::EndPopup();
        }
        ImGui::PopFont();
    }

    bool RedButton(const char* label, const ImVec2& size)
    {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (window->SkipItems)
            return false;
        const ImGuiID id = window->GetID(label);
        const ImVec2 pos = window->DC.CursorPos;
        const ImRect bb(pos, pos + size);
        ImGui::ItemSize(size, 0.0f);
        if (!ImGui::ItemAdd(bb, id))
            return false;
        bool hovered = false, held = false;
        const bool pressed = ImGui::ButtonBehavior(bb, id, &hovered, &held);

        static std::unordered_map<ImGuiID, float> anim;
        float& value = anim[id];
        value += ((hovered || held ? 1.0f : 0.0f) - value) * std::clamp(ImGui::GetIO().DeltaTime * 12.0f, 0.0f, 1.0f);

        auto mix = [](ImU32 a, ImU32 b, float t) -> ImU32
        {
            const ImVec4 va = ImGui::ColorConvertU32ToFloat4(a);
            const ImVec4 vb = ImGui::ColorConvertU32ToFloat4(b);
            return ImGui::ColorConvertFloat4ToU32(ImVec4(va.x + (vb.x - va.x) * t, va.y + (vb.y - va.y) * t,
                va.z + (vb.z - va.z) * t, va.w + (vb.w - va.w) * t));
        };
        const ImU32 background = mix(IM_COL32(15, 15, 17, 255), IM_COL32(20, 20, 23, 255), value);
        const ImU32 pressedColor = IM_COL32(24, 24, 28, 255);
        const ImU32 backgroundFinal = mix(background, pressedColor, held ? 1.0f : 0.0f);

        ImDrawList* draw = window->DrawList;
        if (value > 0.01f)
        {
            draw->AddRectFilled(bb.Min - ImVec2(3, 3), bb.Max + ImVec2(3, 3),
                ImGui::GetAccentColorU32(0.18f * value), 10.0f);
        }
        draw->AddRectFilled(bb.Min, bb.Max, backgroundFinal, 7.0f);
        if (value > 0.01f)
            draw->AddRect(bb.Min, bb.Max, ImGui::GetAccentColorU32(value), 7.0f, 0, 1.3f + value * 0.7f);

        ImGui::PushFont(InterBold);
        const ImVec2 textSize = ImGui::CalcTextSize(label);
        const ImVec2 textPos(bb.Min.x + (size.x - textSize.x) * 0.5f, bb.Min.y + (size.y - textSize.y) * 0.5f);
        const ImU32 textColor = mix(IM_COL32(235, 70, 70, 255), IM_COL32(255, 94, 94, 255), value);
        draw->AddText(textPos, textColor, label);
        ImGui::PopFont();
        return pressed;
    }

    bool AccentButton(const char* label, const ImVec2& size, const bool enabled = true)
    {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        if (window->SkipItems)
            return false;
        const ImGuiID id = window->GetID(label);
        const ImVec2 pos = window->DC.CursorPos;
        const ImRect bb(pos, pos + size);
        ImGui::ItemSize(size, 0.0f);
        if (!ImGui::ItemAdd(bb, id))
            return false;
        bool hovered = false, held = false;
        const bool pressed = enabled && ImGui::ButtonBehavior(bb, id, &hovered, &held);
        if (!enabled)
        {
            hovered = false;
            held = false;
        }

        static std::unordered_map<ImGuiID, float> anim;
        float& value = anim[id];
        value += ((hovered || held ? 1.0f : 0.0f) - value) * std::clamp(ImGui::GetIO().DeltaTime * 12.0f, 0.0f, 1.0f);
        auto mix = [](ImU32 a, ImU32 b, float t) -> ImU32
        {
            const ImVec4 va = ImGui::ColorConvertU32ToFloat4(a);
            const ImVec4 vb = ImGui::ColorConvertU32ToFloat4(b);
            return ImGui::ColorConvertFloat4ToU32(ImVec4(va.x + (vb.x - va.x) * t, va.y + (vb.y - va.y) * t,
                va.z + (vb.z - va.z) * t, va.w + (vb.w - va.w) * t));
        };
        ImDrawList* draw = window->DrawList;
        if (enabled)
        {
            const ImU32 base = mix(IM_COL32(16, 17, 20, 255), IM_COL32(22, 24, 29, 255), value);
            const ImU32 background = mix(base, IM_COL32(28, 31, 38, 255), held ? 1.0f : 0.0f);
            if (value > 0.01f)
                draw->AddRectFilled(bb.Min - ImVec2(3, 3), bb.Max + ImVec2(3, 3),
                    ImGui::GetAccentColorU32(0.16f * value), 10.0f);
            draw->AddRectFilled(bb.Min, bb.Max, background, 7.0f);
            const ImU32 border = mix(IM_COL32(40, 42, 47, 255), ImGui::GetAccentColorU32(1.0f),
                std::clamp(0.25f + value * 0.75f, 0.0f, 1.0f));
            draw->AddRect(bb.Min, bb.Max, border, 7.0f, 0, 1.0f + value * 0.6f);
        }
        else
        {
            draw->AddRectFilled(bb.Min, bb.Max, IM_COL32(15, 15, 17, 255), 7.0f);
            draw->AddRect(bb.Min, bb.Max, IM_COL32(28, 29, 32, 255), 7.0f, 0, 1.0f);
        }

        ImGui::PushFont(InterBold);
        const ImVec2 textSize = ImGui::CalcTextSize(label);
        const ImVec2 textPos(bb.Min.x + (size.x - textSize.x) * 0.5f, bb.Min.y + (size.y - textSize.y) * 0.5f);
        const ImU32 textColor = enabled
            ? mix(IM_COL32(225, 229, 236, 255), IM_COL32(255, 255, 255, 255), value)
            : IM_COL32(96, 98, 104, 255);
        draw->AddText(textPos, textColor, label);
        ImGui::PopFont();
        return pressed;
    }

    ImU32 StatusDotColor(const std::string& phase)
    {
        if (phase == "online")
            return IM_COL32(82, 210, 126, 255);
        if (phase == "starting" || phase == "reconnecting")
            return IM_COL32(245, 190, 80, 255);
        if (phase == "error" || phase == "tunnel_error")
            return IM_COL32(235, 82, 82, 255);
        if (phase == "offline")
            return ImGui::GetAccentColorU32(0.95f);
        return IM_COL32(110, 112, 118, 255);
    }

    void InitState()
    {
        if (initialized)
            return;
        currentMainTab = 0;
        selectedSubTab = SUB_AIMBOT;
        indicatorAnimY = targetIndicatorY = HeaderHeight + 10.0f + 3.0f;
        initialized = true;
    }

    template <typename Draw>
    void SingleCard(const char* title, Draw draw)
    {
        const ImVec2 contentSize = ImGui::GetWindowSize();
        const float cardWidth = (contentSize.x - 40.0f - CardGap) * 0.5f;
        const float cardHeight = contentSize.y - 26.0f;
        ImGui::CustomChild(title, ImVec2(cardWidth, cardHeight));
        draw();
        ImGui::EndCustomChild();
    }

    template <typename LeftDraw, typename RightDraw>
    void TwoCards(const char* leftTitle, LeftDraw left, const char* rightTitle, RightDraw right)
    {
        const ImVec2 contentSize = ImGui::GetWindowSize();
        const float cardWidth = (contentSize.x - 40.0f - CardGap) * 0.5f;
        const float cardHeight = contentSize.y - 26.0f;

        ImGui::CustomChild(leftTitle, ImVec2(cardWidth, cardHeight));
        left();
        ImGui::EndCustomChild();

        ImGui::SetCursorPos(ImVec2(20.0f + cardWidth + CardGap, 0.0f));
        ImGui::BeginGroup();
        ImGui::CustomChild(rightTitle, ImVec2(cardWidth, cardHeight));
        right();
        ImGui::EndCustomChild();
        ImGui::EndGroup();
    }

    void DrawAimbotTab()
    {
        auto& o = g_Options.All;
        TwoCards("AIMBOT", [&]()
        {
            ImGui::Checkbox("Enabled", &o.EnableAimbot);
            ImGui::KeyBind("Bind", &o.AimBind, &o.AimBindState);
            ImGui::Checkbox("Visible Only", &o.aimVisibleOnly);
            ImGui::Checkbox("Team Target", &o.aimTeamTarget);
            ImGui::Checkbox("Draw Fov", &o.showfov);
            if (o.showfov)
                ColorRow("Fov Color", &o.fovcolor, "##aim_fov_color");
        }, "AIMBOT SETTINGS", [&]()
        {
            ImGui::SliderInt("Max Distance", &o.aimMaxDistance, 10, 1000, "%dm");
            ImGui::SliderInt("Fov", &o.fov, 10, 500, "%dpx");
            ImGui::SliderInt("Smooth Horizontal", &o.smoothingX, 1, 20, "%d");
            ImGui::SliderInt("Smooth Vertical", &o.smoothingY, 1, 20, "%d");
            ImGui::Combo("Hitbox", &o.hitboxtarget, "Head\0Neck\0Chest\0");
            ImGui::Combo("Aim Type", &o.aimType, "Hold\0Toggle\0");
        });
    }

    void DrawTriggerTab()
    {
        auto& o = g_Options.All;
        TwoCards("TRIGGERBOT", [&]()
        {
            ImGui::Checkbox("Enabled", &o.enableautofire);
            ImGui::KeyBind("Bind", &o.autofireBind, &o.autofireBindState);
            ImGui::Combo("Activation", &o.autofiremode, "Hold\0Toggle\0");
            ImGui::Checkbox("Visible Only", &o.triggerVisibleOnly);
            ImGui::Checkbox("Team Target", &o.triggerTeamTarget);
            ImGui::Checkbox("Auto Wall", &o.triggerAutowall);
            ImGui::Checkbox("Draw Fov", &o.triggerShowFov);
            if (o.triggerShowFov || o.triggerType == 1)
                ColorRow("Fov Color", &o.triggerFovColor, "##trigger_fov_color");
            ImGui::Checkbox("Lethal Only", &o.triggerLethalOnly);
            ImGui::Checkbox("Predictive", &o.triggerPredictive);
            ImGui::Checkbox("Auto Stop", &o.triggerAutoStop);
        }, "TRIGGERBOT SETTINGS", [&]()
        {
            ImGui::Combo("Trigger Type", &o.triggerType, "Crosshair\0FOV\0");
            if (o.triggerType == 1 || o.triggerShowFov)
                ImGui::SliderInt("Fov", &o.triggerFov, 10, 500, "%dpx");
            ImGui::SliderInt("Max Distance", &o.triggerMaxDistance, 1, 500, "%dm");
            ImGui::SliderInt("Min Delay", &o.triggerMinDelay, 0, 1000, "%dms");
            ImGui::SliderInt("Delay Jitter", &o.triggerRandomize, 0, 100, "+/-%dms");
            ImGui::SliderInt("Delay After", &o.triggerDelayAfter, 0, 1000, "%dms");
            ImGui::SliderInt("Reaction", &o.triggerReaction, 0, 500, "%dms");
            ImGui::SliderInt("Hit Chance", &o.triggerHitChance, 1, 100, "%d%%");
            ImGui::SliderInt("Min Damage", &o.triggerMinDamage, 0, 130, "%d");
        });
    }

    void DrawRcsTab()
    {
        auto& o = g_Options.All;
        TwoCards("RCS", [&]()
        {
            ImGui::Checkbox("Enabled", &o.enableRCS);
        }, "RCS SETTINGS", [&]()
        {
            ImGui::SliderFloat("RCS Strength", &o.rcsStrength, 0.0f, 1.0f, "%.2f");
        });
    }

    void DrawPlayerFeatureSettings(const char* prefix, bool team, decltype(g_Options.All)& o)
    {
        auto colorRow = [&](const char* label, ImVec4& color, const char* id)
        {
            char unique[96] = {};
            std::snprintf(unique, sizeof(unique), "%s_%s", id, prefix);
            ColorRow(label, &color, unique);
        };
        const bool skeleton = team ? o.teamSkeleton : o.skeleton;
        const bool headCircle = team ? o.teamHeadCircle : o.headCircle;
        const bool viewLine = team ? o.teamViewLine : o.viewLine;
        const bool offscreen = !team && o.offscreenArrows;
        const bool boneMarker = team ? o.teamBoneMarker : o.boneMarker;
        const bool chinaHat = team ? o.teamChinaHat : o.chinaHat;
        const bool box = team ? (o.teamBox || o.teamBoxCorner) : (o.box || o.boxCorner);
        const bool corner = team ? o.teamBoxCorner : o.boxCorner;
        const bool boxFill = team ? o.teamBoxFill : o.boxFill;
        const bool name = team ? o.teamName : o.playerName;
        const bool distance = team ? o.teamDistance : o.playerDistance;
        const bool money = team ? o.teamMoney : o.playerMoney;
        const bool lines = team ? o.teamLines : o.playerLines;
        const bool healthBar = team ? o.teamHealthBar : o.lifebar;
        const bool armorBar = team ? o.teamArmorBar : o.armorbar;
        const bool healthText = team ? o.teamHealthText : o.healthText;
        const bool armorText = team ? o.teamArmorText : o.armorText;
        const bool weapon = team ? o.teamWeapon : o.weaponIcon;
        const bool chams = team ? o.teamChams : o.chams;

        if (skeleton)
        {
            ImGui::SliderInt("Skeleton Thickness", team ? &o.teamSkeletonThickness : &o.SkeletonThickness, 1, 5, "%d");
            colorRow("Skeleton Color", team ? o.teamSkeletonColor : o.skeletoncolor, "col_skel");
            colorRow("Occluded Skeleton", team ? o.teamSkeletonOccludedColor : o.skeletonOccludedColor, "col_skel_occ");
        }
        if (headCircle)
            colorRow("Head Circle Color", team ? o.teamHeadCircleColor : o.headCircleColor, "col_headcircle");
        if (viewLine)
        {
            ImGui::SliderInt("View Line Length", team ? &o.teamViewLineLength : &o.viewLineLength, 5, 300, "%d");
            colorRow("View Line Color", team ? o.teamViewLineColor : o.viewLineColor, "col_viewline");
        }
        if (offscreen)
        {
            ImGui::SliderInt("Arrow Size", &o.offscreenArrowSize, 6, 64, "%dpx");
            ImGui::SliderInt("Arrow Radius", &o.offscreenArrowRadius, 40, 800, "%dpx");
            colorRow("Arrow Color", o.offscreenArrowColor, "col_arrow");
        }
        if (boneMarker)
            colorRow("Bone Color", team ? o.teamBoneColor : o.bonecolor, "col_bone");
        if (chinaHat)
            colorRow("China Hat Color", team ? o.teamChinaHatColor : o.chinaHatColor, "col_chinahat");
        if (box)
        {
            ImGui::Checkbox("Box Fill", team ? &o.teamBoxFill : &o.boxFill);
            ImGui::Checkbox("Box Outline", team ? &o.teamBoxOutline : &o.boxOutline);
            colorRow(corner ? "Corner Color" : "Box Color",
                corner ? (team ? o.teamCornerColor : o.cornercolor) : (team ? o.teamBoxColor : o.boxcolor), "col_box");
            colorRow("Occluded Color", team ? o.teamBoxOccludedColor : o.boxOccludedColor, "col_box_occ");
            if (corner)
                ImGui::SliderInt("Corner Size", team ? &o.teamCornerSize : &o.cornerSize, 2, 40, "%dpx");
            if (boxFill)
            {
                colorRow("Fill Visible", team ? o.teamBoxFillColor : o.boxFillColor, "col_boxfill");
                colorRow("Fill Occluded", team ? o.teamBoxFillOccludedColor : o.boxFillOccludedColor, "col_boxfill_occ");
            }
        }
        if (name)
        {
            ImGui::Combo("Name Pos", team ? &o.teamNamePos : &o.playerNamePos, "Top\0Bottom\0");
            colorRow("Name Color", team ? o.teamNameColor : o.PNcolor, "col_name");
        }
        if (distance)
            colorRow("Distance Color", team ? o.teamDistanceColor : o.distancecolor, "col_dist");
        if (money)
            colorRow("Money Color", team ? o.teamMoneyColor : o.moneycolor, "col_money");
        if (lines)
            colorRow("Lines Color", team ? o.teamLinesColor : o.linescolor, "col_lines");
        if (healthBar || healthText)
        {
            if (healthBar)
                ImGui::Combo("Health Bar Pos", team ? &o.teamHealthBarPos : &o.lifebarpos, "Left\0Right\0Top\0Bottom\0");
            colorRow("Health Color", o.healthColor, "col_health");
        }
        if (armorBar || armorText)
        {
            if (armorBar)
                ImGui::Combo("Armor Bar Pos", team ? &o.teamArmorBarPos : &o.armorbarpos, "Left\0Right\0Top\0Bottom\0");
            colorRow("Armor Color", o.armorColor, "col_armor");
        }
        if (weapon)
        {
            ImGui::Combo("Weapon Display", team ? &o.teamWeaponDisplay : &o.weaponDisplay, "Icon\0Text\0Icon + Text\0");
            ImGui::Checkbox("Weapon Ammo", team ? &o.teamWeaponAmmo : &o.weaponAmmo);
            ImGui::Combo("Weapon Pos", team ? &o.teamWeaponPos : &o.weaponIconPos, "Top\0Bottom\0");
            colorRow("Weapon Color", team ? o.teamWeaponColor : o.WIcolor, "col_weapon");
        }
        if (chams)
            colorRow("Chams Color", team ? o.teamChamsColor : o.chamsColor, "col_chams");
    }

    void DrawPlayersTab()
    {
        auto& o = g_Options.All;
        TwoCards("ESP PLAYERS", [&]()
        {
            ImGui::Checkbox("Enabled", &o.enableESP);
            ImGui::Checkbox("Skeleton", &o.skeleton);
            ImGui::Checkbox("Bone Marker", &o.boneMarker);
            ImGui::Checkbox("China Hat", &o.chinaHat);
            ImGui::Checkbox("Box", &o.box);
            ImGui::Checkbox("Box Corner", &o.boxCorner);
            ImGui::Checkbox("Name", &o.playerName);
            ImGui::Checkbox("Distance", &o.playerDistance);
            ImGui::Checkbox("Money", &o.playerMoney);
            ImGui::Checkbox("Lines", &o.playerLines);
            ImGui::Checkbox("Health Bar", &o.lifebar);
            ImGui::Checkbox("Armor Bar", &o.armorbar);
            ImGui::Checkbox("Health Text", &o.healthText);
            ImGui::Checkbox("Armor Text", &o.armorText);
            ImGui::Checkbox("Weapon", &o.weaponIcon);
            ImGui::Checkbox("Chams", &o.chams);
            ImGui::Checkbox("Head Circle", &o.headCircle);
            ImGui::Checkbox("View Line", &o.viewLine);
            ImGui::Checkbox("Offscreen Arrows", &o.offscreenArrows);
        }, "VISUALS SETTINGS", [&]()
        {
            DrawPlayerFeatureSettings("enemy", false, o);
        });
    }

    void DrawTeamTab()
    {
        auto& o = g_Options.All;
        TwoCards("ESP TEAM", [&]()
        {
            ImGui::Checkbox("Enabled", &o.enableESPTeam);
            ImGui::Checkbox("Skeleton", &o.teamSkeleton);
            ImGui::Checkbox("Bone Marker", &o.teamBoneMarker);
            ImGui::Checkbox("China Hat", &o.teamChinaHat);
            ImGui::Checkbox("Box", &o.teamBox);
            ImGui::Checkbox("Box Corner", &o.teamBoxCorner);
            ImGui::Checkbox("Name", &o.teamName);
            ImGui::Checkbox("Distance", &o.teamDistance);
            ImGui::Checkbox("Money", &o.teamMoney);
            ImGui::Checkbox("Lines", &o.teamLines);
            ImGui::Checkbox("Health Bar", &o.teamHealthBar);
            ImGui::Checkbox("Armor Bar", &o.teamArmorBar);
            ImGui::Checkbox("Health Text", &o.teamHealthText);
            ImGui::Checkbox("Armor Text", &o.teamArmorText);
            ImGui::Checkbox("Weapon", &o.teamWeapon);
            ImGui::Checkbox("Chams", &o.teamChams);
            ImGui::Checkbox("Head Circle", &o.teamHeadCircle);
            ImGui::Checkbox("View Line", &o.teamViewLine);
        }, "VISUALS TEAM", [&]()
        {
            DrawPlayerFeatureSettings("team", true, o);
        });
    }

    void DrawWorldTab()
    {
        auto& o = g_Options.All;
        TwoCards("ESP WORLD", [&]()
        {
            ImGui::Checkbox("Enabled", &o.enableESPWorld);
            ImGui::Checkbox("C4 Dropped", &o.worldC4Dropped);
            ImGui::Checkbox("C4 Player", &o.worldC4Player);
            ImGui::Checkbox("Weapon Dropped", &o.worldWeaponDropped);
            ImGui::Checkbox("Chicken", &o.worldChicken);
            ImGui::Checkbox("Refem", &o.worldHostage);
            ImGui::Checkbox("Show Grenades", &o.worldGrenades);
            ImGui::Checkbox("Item Name", &o.worldItemName);
            ImGui::Checkbox("Item Ammo", &o.worldItemAmmo);
            ImGui::Checkbox("Bomb Indicator", &o.worldBombIndicator);
        }, "VISUALS WORLD", [&]()
        {
            ImGui::SliderInt("Max Distance", &o.worldMaxDistance, 5, 200, "%dm");
            if (o.worldWeaponDropped)
            {
                ColorRow("Weapon Color", &o.droppedWeaponColor, "##wcol_weapon");
                ImGui::Combo("Weapon Style", &o.weaponStyle, "Icon\0Name\0");
            }
            if (o.worldC4Dropped)
            {
                ColorRow("C4 Dropped Color", &o.droppedC4Color, "##wcol_c4drop");
                ImGui::Combo("C4 Style", &o.c4Style, "Icon\0Name\0");
            }
            if (o.worldC4Player)
                ColorRow("Player C4 Color", &o.playerC4Color, "##wcol_c4player");
            if (o.worldChicken)
                ColorRow("Chicken Color", &o.chickenColor, "##wcol_chicken");
            if (o.worldHostage)
                ColorRow("Hostage Color", &o.hostageColor, "##wcol_hostage");
            if (o.worldGrenades)
            {
                ImGui::Combo("Projectile Mode", &o.worldProjectileMode, "Indicator\0Text\0");
                ImGui::Checkbox("Projectile Icon", &o.worldProjectileIcon);
                ImGui::Checkbox("Projectile Timer", &o.worldProjectileTimer);
                ImGui::Checkbox("Inferno Bounds", &o.worldProjectileInferno);
                ColorRow("Grenade Color", &o.grenadeColor, "##wcol_grenade");
                ColorRow("HE Color", &o.projectileHeColor, "##pcol_he");
                ColorRow("Flash Color", &o.projectileFlashColor, "##pcol_flash");
                ColorRow("Smoke Color", &o.projectileSmokeColor, "##pcol_smoke");
                ColorRow("Molotov Color", &o.projectileMolotovColor, "##pcol_molo");
            }
            if (o.worldBombIndicator)
            {
                ImGui::Checkbox("Bomb Timer", &o.worldBombTimer);
                ImGui::Checkbox("Bomb Info", &o.worldBombInfo);
                ImGui::Checkbox("Bomb Safe Zone", &o.worldBombSafeZone);
                ColorRow("Bomb Timer Color", &o.worldBombTimerColor, "##wcol_bombtimer");
            }
        });
    }

    void DrawMiscTab()
    {
        auto& o = g_Options.All;
        TwoCards("EXPLOITS", [&]()
        {
            ImGui::Checkbox("No Flash", &o.NoFlash);
            ImGui::Checkbox("Reveal Radar", &o.RevealRadar);
            ImGui::Checkbox("Bunny Hop", &o.BunnyHop);
            ImGui::Checkbox("Jump Bug", &o.JumpBug);
            ImGui::Checkbox("Edge Jump", &o.EdgeJump);
            ImGui::Checkbox("Auto Accept", &o.AutoAccept);
            ImGui::Checkbox("Crosshair Scope", &o.CrosshairOnScope);
        }, "CAMERA", [&]()
        {
            if (ImGui::Checkbox("FOV Changer", &o.FovChanger) && !o.FovChanger)
                o.FovValue = 90;
            if (o.FovChanger)
                ImGui::SliderInt("FOV", &o.FovValue, 60, 140, "%d");
            ImGui::Checkbox("Aspect Ratio", &o.AspectRatio);
            if (o.AspectRatio)
            {
                ImGui::PushID("aspect_ratio_value");
                ImGui::SliderFloat("Aspect Ratio", &o.AspectRatioValue, 0.50f, 4.00f, "%.2f",
                    ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoRoundToFormat);
                ImGui::PopID();
            }
        });
    }

    void DrawGrenadeHelperTab()
    {
        auto& o = g_Options.All;
        TwoCards("GRENADE HELPER", [&]()
        {
            ImGui::Checkbox("Enabled", &o.NadeHelper);
            if (o.NadeHelper)
            {
                ImGui::KeyBind("Aim Key", &o.nadeAimKey, &o.nadeAimKeyState);
                ImGui::Checkbox("Aim Assist", &o.nadeAimAssist);
                ImGui::Checkbox("Auto Release", &o.nadeAutoRelease);
                ImGui::Checkbox("Show Action", &o.nadeShowAction);
                ImGui::Checkbox("Show Distance", &o.nadeShowDistance);
            }
        }, "GRENADE SETTINGS", [&]()
        {
            if (!o.NadeHelper)
                return;
            if (o.nadeAimAssist)
                ImGui::SliderInt("Aim Smoothing", &o.nadeAimSmoothing, 1, 100, "%d");
            ImGui::SliderFloat("Aim Threshold", &o.nadeAimThreshold, 0.05f, 5.0f, "%.2f");
            ImGui::SliderInt("Lock Time", &o.nadeLockTimeMs, 0, 2000, "%dms");
            ImGui::SliderFloat("Nade Draw Dist", &o.nadeDrawDistance, 100.0f, 2000.0f, "%.0f");
            ImGui::SliderFloat("Stand Dist", &o.nadeStandDistance, 50.0f, 1000.0f, "%.0f");
            ImGui::SliderFloat("Stand Radius", &o.nadeStandRadius, 5.0f, 100.0f, "%.0f");
            ImGui::SliderFloat("Release Radius", &o.nadeReleaseRadius, 1.0f, 100.0f, "%.0f");
            ImGui::SliderFloat("Height Tolerance", &o.nadeHeightTolerance, 1.0f, 100.0f, "%.0f");
            ColorRow("Plaque Accent", &o.nadePlaqueAccent, "##nade_accent");
            ColorRow("Stand Marker", &o.nadeStandMarker, "##nade_marker");
        });
    }

    void DrawRadarWebTab()
    {
        auto& o = g_Options.All;
        const auto status = sky_radar::GetStatus();
        static double copiedUntil = 0.0;
        static std::string linkShown{};
        if (linkShown != status.publicUrl)
        {
            linkShown = status.publicUrl;
            copiedUntil = 0.0;
        }
        const bool canStart = status.enabled && status.inMatch && status.supportedMap && !status.siteCreated &&
            !status.sessionActive;
        TwoCards("RADAR WEB", [&]()
        {
            if (ImGui::Checkbox("Enabled", &o.RadarWeb))
                sky_radar::SetEnabled(o.RadarWeb);
            if (!o.RadarWeb)
                return;
            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            const float buttonWidth = (std::max)(120.0f, ImGui::GetContentRegionAvail().x - 2.0f);
            if (AccentButton("Online", ImVec2(buttonWidth, 38.0f), canStart))
                sky_radar::RequestOnline();
        }, "STATUS", [&]()
        {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            ImGui::PushFont(InterSemiBold);
            const float lineHeight = ImGui::GetTextLineHeight();
            const ImVec2 rowPos = ImGui::GetCursorScreenPos();
            draw->AddCircleFilled(ImVec2(rowPos.x + 4.0f, rowPos.y + lineHeight * 0.5f), 4.0f,
                StatusDotColor(status.phase));
            ImGui::Dummy(ImVec2(14.0f, lineHeight));
            ImGui::SameLine(0.0f, 2.0f);
            ImGui::TextUnformatted(status.statusText.c_str());
            ImGui::PopFont();

            if (!status.detail.empty() && (status.phase == "error" || status.phase == "tunnel_error" ||
                                              status.phase == "reconnecting"))
            {
                ImGui::Dummy(ImVec2(0.0f, 4.0f));
                ImGui::PushFont(InterSmall);
                ImGui::PushStyleColor(ImGuiCol_Text, status.phase == "reconnecting"
                    ? ImVec4(0.95f, 0.77f, 0.38f, 0.9f) : ImVec4(0.92f, 0.42f, 0.42f, 0.9f));
                ImGui::TextWrapped("%s", status.detail.c_str());
                ImGui::PopStyleColor();
                ImGui::PopFont();
            }

            if (!status.publicUrl.empty())
            {
                ImGui::Dummy(ImVec2(0.0f, 10.0f));
                ImGui::PushFont(InterSmall);
                ImGui::TextColored(ImVec4(0.58f, 0.60f, 0.64f, 1.0f), "Site Link");
                ImGui::PopFont();
                ImGui::Dummy(ImVec2(0.0f, 2.0f));

                const float fullWidth = (std::max)(100.0f, ImGui::GetContentRegionAvail().x - 2.0f);
                const float innerPadding = 10.0f;
                const float wrapWidth = (std::max)(60.0f, fullWidth - innerPadding * 2.0f);
                ImGui::PushFont(InterSmall);
                const ImVec2 textSize = ImGui::CalcTextSize(status.publicUrl.c_str(), nullptr, false, wrapWidth);
                ImGui::PopFont();
                const float boxHeight = textSize.y + 18.0f;
                const ImVec2 boxMin = ImGui::GetCursorScreenPos();
                draw->AddRectFilled(boxMin, ImVec2(boxMin.x + fullWidth, boxMin.y + boxHeight),
                    IM_COL32(12, 13, 15, 255), 6.0f);
                draw->AddRect(boxMin, ImVec2(boxMin.x + fullWidth, boxMin.y + boxHeight),
                    IM_COL32(34, 36, 40, 255), 6.0f);

                ImGui::SetCursorScreenPos(ImVec2(boxMin.x + innerPadding, boxMin.y + 9.0f));
                ImGui::PushFont(InterSmall);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.93f, 1.0f, 0.96f));
                ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrapWidth);
                ImGui::TextUnformatted(status.publicUrl.c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopStyleColor();
                ImGui::PopFont();
                ImGui::SetCursorScreenPos(ImVec2(boxMin.x, boxMin.y + boxHeight + 8.0f));

                const bool copied = ImGui::GetTime() < copiedUntil;
                const bool canCopy = status.online;
                if (AccentButton(copied ? "Copied" : "Copy Link", ImVec2(fullWidth, 34.0f), canCopy) &&
                    sky_radar::CopyLink())
                    copiedUntil = ImGui::GetTime() + 1.5;
            }
        });
    }

    void DrawGeneralTab()
    {
        SingleCard("GENERAL", [&]()
        {
            ImGui::KeyBind("Menu Key", &g_Options.Others.MenuKey, &g_Options.Others.MenuKeyState);
            ColorRow("Menu Color", &g_Options.Others.MenuColor, "##menu_color");
            ImGui::Checkbox("Stream Mode", &g_Options.Others.StreamMode);
            ImGui::Checkbox("Watermark", &g_Options.All.Watermark);
            ImGui::Checkbox("Features List", &g_Options.All.FeaturesList);
            ImGui::Checkbox("Spectator List", &g_Options.All.SpectatorList);
            ImGui::Checkbox("Bomb Panel", &g_Options.All.BombPanel);
            ImGui::Dummy(ImVec2(0.0f, 4.0f));
            const float buttonWidth = (std::max)(120.0f, ImGui::GetContentRegionAvail().x - 2.0f);
            if (RedButton("UNLOAD", ImVec2(buttonWidth, 38.0f)))
                RequestStoppedGuiShutdown();
        });
    }
}

namespace SkyMenu
{
    void StartSplash()
    {
        if (splashStarted)
            return;
        splashStarted = true;
        splashDone = false;
        splashStartTick = GetTickCount64();
    }

    bool SplashActive()
    {
        if (!splashStarted || splashDone)
            return false;
        if (GetTickCount64() - splashStartTick >= SplashDurationMs)
        {
            splashDone = true;
            return false;
        }
        return true;
    }

    void DrawSplash()
    {
        if (!SplashActive())
            return;
        EnsureMenuWindowPos();
        const ULONGLONG now = GetTickCount64();
        const float elapsed = static_cast<float>(now - splashStartTick);
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        ImDrawList* draw = ImGui::GetForegroundDrawList();

        const float alphaIn = SmoothStep(std::clamp(elapsed / 380.0f, 0.0f, 1.0f));
        const float transition = SmoothStep(std::clamp((elapsed - static_cast<float>(SplashHoldMs)) /
            static_cast<float>(SplashDurationMs - SplashHoldMs), 0.0f, 1.0f));
        const float dimAlpha = (elapsed < static_cast<float>(SplashHoldMs)) ? alphaIn : (1.0f - transition);
        draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, IM_COL32(8, 8, 10, static_cast<int>(195.0f * dimAlpha)));

        const ImRect target = HeaderLogoRect();
        const float startSize = 200.0f;
        const ImVec2 startCenter(display.x * 0.5f, display.y * 0.44f);
        const ImVec2 startMin(startCenter.x - startSize * 0.5f, startCenter.y - startSize * 0.5f);
        const ImVec2 startMax(startCenter.x + startSize * 0.5f, startCenter.y + startSize * 0.5f);
        const ImVec2 logoMin(startMin.x + (target.Min.x - startMin.x) * transition,
            startMin.y + (target.Min.y - startMin.y) * transition);
        const ImVec2 logoMax(startMax.x + (target.Max.x - startMax.x) * transition,
            startMax.y + (target.Max.y - startMax.y) * transition);
        if (MascotTexture)
        {
            draw->AddImage(MascotTexture, logoMin, logoMax, ImVec2(0, 0), ImVec2(1, 1),
                IM_COL32(255, 255, 255, static_cast<int>(255.0f * alphaIn)));
        }

        const float titleAlpha = alphaIn * (1.0f - std::clamp((elapsed - 1850.0f) / 320.0f, 0.0f, 1.0f));
        if (titleAlpha > 0.01f)
        {
            const int alphaByte = static_cast<int>(255.0f * titleAlpha);
            ImGui::PushFont(InterTitle);
            const char* title = "Sky External";
            const ImVec2 titleSize = ImGui::CalcTextSize(title);
            const float titleY = startCenter.y + startSize * 0.5f + 16.0f;
            draw->AddText(ImVec2(display.x * 0.5f - titleSize.x * 0.5f, titleY + 2.0f),
                IM_COL32(0, 0, 0, static_cast<int>(160.0f * titleAlpha)), title);
            draw->AddText(ImVec2(display.x * 0.5f - titleSize.x * 0.5f, titleY), IM_COL32(255, 255, 255, alphaByte), title);
            ImGui::PopFont();

            ImGui::PushFont(InterSub);
            const char* subtitle = "COUNTER-STRIKE 2";
            const ImVec2 subSize = ImGui::CalcTextSize(subtitle);
            const float subX = display.x * 0.5f - subSize.x * 0.5f;
            const float subY = titleY + titleSize.y + 8.0f;
            const float lineWidth = 26.0f;
            draw->AddRectFilled(ImVec2(subX - lineWidth - 10.0f, subY + subSize.y * 0.5f - 1.0f),
                ImVec2(subX - 10.0f, subY + subSize.y * 0.5f + 1.0f), ImGui::GetAccentColorU32(titleAlpha), 1.0f);
            draw->AddRectFilled(ImVec2(subX + subSize.x + 10.0f, subY + subSize.y * 0.5f - 1.0f),
                ImVec2(subX + subSize.x + 10.0f + lineWidth, subY + subSize.y * 0.5f + 1.0f), ImGui::GetAccentColorU32(titleAlpha), 1.0f);
            draw->AddText(ImVec2(subX, subY), ImGui::GetAccentColorU32(titleAlpha), subtitle);
            ImGui::PopFont();
        }
    }

    void Draw()
    {
        InitState();
        ImGui::SetAccentColor(g_Options.Others.MenuColor);
        EnsureMenuWindowPos();

        static bool dragging = false;
        static ImVec2 dragOffset;

        const ImVec2 menuSize = CurrentMenuSize();
        {
            const ImVec2 display = ImGui::GetIO().DisplaySize;
            static ImVec2 previousSize(0.0f, 0.0f);
            if (menuSize.x != previousSize.x || menuSize.y != previousSize.y)
            {
                if (previousSize.x > 0.0f && !g_Options.Others.MenuPosSaved)
                    menuWindowPos = ImVec2((display.x - menuSize.x) * 0.5f, (display.y - menuSize.y) * 0.5f);
                previousSize = menuSize;
            }
            menuWindowPos.x = std::clamp(menuWindowPos.x, 0.0f, (std::max)(0.0f, display.x - menuSize.x));
            menuWindowPos.y = std::clamp(menuWindowPos.y, 0.0f, (std::max)(0.0f, display.y - menuSize.y));
            if (g_Options.Others.MenuPosSaved)
            {
                g_Options.Others.MenuX = menuWindowPos.x;
                g_Options.Others.MenuY = menuWindowPos.y;
            }
        }
        ImGui::SetNextWindowSize(menuSize);
        ImGui::SetNextWindowPos(menuWindowPos, ImGuiCond_Always);

        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse;
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(10 / 255.f, 10 / 255.f, 11 / 255.f, 1.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);

        if (ImGui::Begin("##MainWindow", nullptr, flags))
        {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 winPos = ImGui::GetWindowPos();
            const ImVec2 winSize = ImGui::GetWindowSize();
            const ImVec2 mouse = ImGui::GetIO().MousePos;

            
            ImGui::SetCursorScreenPos(winPos);
            ImGui::InvisibleButton("##drag_area", ImVec2(winSize.x, HeaderHeight));
            if (ImGui::IsItemActive())
            {
                if (!dragging)
                {
                    dragging = true;
                    dragOffset = ImVec2(mouse.x - winPos.x, mouse.y - winPos.y);
                }
            }
            else
            {
                dragging = false;
            }
            if (dragging)
            {
                const ImVec2 display = ImGui::GetIO().DisplaySize;
                menuWindowPos = ImVec2(mouse.x - dragOffset.x, mouse.y - dragOffset.y);
                menuWindowPos.x = std::clamp(menuWindowPos.x, 0.0f, (std::max)(0.0f, display.x - menuSize.x));
                menuWindowPos.y = std::clamp(menuWindowPos.y, 0.0f, (std::max)(0.0f, display.y - menuSize.y));
                g_Options.Others.MenuX = menuWindowPos.x;
                g_Options.Others.MenuY = menuWindowPos.y;
                g_Options.Others.MenuPosSaved = true;
            }

            
            draw->AddRectFilled(winPos, ImVec2(winPos.x + winSize.x, winPos.y + HeaderHeight),
                IM_COL32(10, 10, 11, 255), 8.0f, ImDrawFlags_RoundCornersTop);
            if (MascotTexture && !SkyMenu::SplashActive() && (splashDone || !splashStarted))
            {
                const ImVec2 center(winPos.x + winSize.x * 0.5f, winPos.y + HeaderHeight * 0.5f);
                const float logo = LogoSize;
                draw->AddImage(MascotTexture, ImVec2(center.x - logo * 0.5f, center.y - logo * 0.5f),
                    ImVec2(center.x + logo * 0.5f, center.y + logo * 0.5f));
            }

            
            draw->AddRectFilled(ImVec2(winPos.x, winPos.y + HeaderHeight),
                ImVec2(winPos.x + SidebarWidth, winPos.y + winSize.y), IM_COL32(12, 12, 14, 255));
            draw->AddLine(ImVec2(winPos.x + SidebarWidth, winPos.y + HeaderHeight),
                ImVec2(winPos.x + SidebarWidth, winPos.y + winSize.y), IM_COL32(27, 27, 31, 255), 1.0f);
            const float headerLineY = std::floor(winPos.y + HeaderHeight);
            draw->AddRectFilled(ImVec2(std::floor(winPos.x), headerLineY),
                ImVec2(std::floor(winPos.x + winSize.x), headerLineY + 1.0f), IM_COL32(35, 35, 36, 255));

            const ImU32 accent = ImGui::GetAccentColorU32();
            const ImVec4 textHighlight(1, 1, 1, 1);
            const ImVec4 textNormal(0.5f, 0.5f, 0.53f, 1);

            ImGui::SetCursorScreenPos(ImVec2(winPos.x + 10, winPos.y + HeaderHeight + 10));
            ImGui::BeginChild("##Sidebar", ImVec2(SidebarWidth - 20, winSize.y - HeaderHeight - 20), false, ImGuiWindowFlags_NoScrollbar);
            ImDrawList* sidebarDraw = ImGui::GetWindowDrawList();

            auto SidebarTab = [&](const char* name, int tabIndex, SubTab firstSubTab)
            {
                const bool selected = currentMainTab == tabIndex;
                ImGui::PushStyleColor(ImGuiCol_Text, selected ? textHighlight : textNormal);
                ImGui::PushFont(InterRegular);
                const ImVec2 rowPos = ImGui::GetCursorScreenPos();
                ImGui::InvisibleButton(name, ImVec2(ImGui::GetContentRegionAvail().x, 25.0f));
                if (ImGui::IsItemClicked())
                {
                    currentMainTab = tabIndex;
                    selectedSubTab = firstSubTab;
                }
                const ImVec2 dot(rowPos.x + 5.0f, rowPos.y + 12.5f);
                sidebarDraw->AddCircleFilled(dot, 2.0f, accent, 20);
                const ImU32 tabTextColor = selected ? IM_COL32(255, 255, 255, 255) : IM_COL32(128, 128, 135, 255);
                sidebarDraw->AddText(ImVec2(rowPos.x + 14.0f, rowPos.y + (25.0f - ImGui::GetTextLineHeight()) * 0.5f), tabTextColor, name);
                ImGui::PopFont();
                ImGui::PopStyleColor();
                if (selected)
                    targetIndicatorY = rowPos.y - winPos.y;
            };

            auto SubtabSelectable = [&](const char* name, SubTab subTabId)
            {
                const bool selected = selectedSubTab == subTabId;
                const ImVec2 cursorPos = ImGui::GetCursorScreenPos();
                const float offsetX = 22.0f;

                ImGui::PushStyleColor(ImGuiCol_Text, selected ? textHighlight : textNormal);
                ImGui::SetCursorScreenPos(ImVec2(cursorPos.x + offsetX, cursorPos.y));
                ImGui::PushFont(InterRegular);
                ImGui::TextUnformatted(name);
                ImGui::PopFont();
                ImGui::PopStyleColor();

                char buttonId[48] = {};
                std::snprintf(buttonId, sizeof(buttonId), "##subtab_%d", static_cast<int>(subTabId));
                ImGui::SetCursorScreenPos(ImVec2(cursorPos.x, cursorPos.y - 2.0f));
                ImGui::InvisibleButton(buttonId, ImVec2(140, 22));
                if (ImGui::IsItemClicked())
                    selectedSubTab = subTabId;
                const bool rowHovered = ImGui::IsItemHovered();
                (void)rowHovered;

                const float dotY = cursorPos.y + ImGui::GetTextLineHeight() * 0.5f;
                const ImVec2 dot(cursorPos.x + 10.0f, dotY);
                sidebarDraw->AddCircleFilled(dot, 2.0f, accent, 20);
            };

            SidebarTab("Aim Assistance", 0, SUB_AIMBOT);
            if (currentMainTab == 0)
            {
                SubtabSelectable("Aim Bot", SUB_AIMBOT);
                SubtabSelectable("Trigger Bot", SUB_TRIGGERBOT);
                SubtabSelectable("RCS", SUB_RCS);
            }
            SidebarTab("Visuals", 1, SUB_PLAYERS);
            if (currentMainTab == 1)
            {
                SubtabSelectable("Esp Players", SUB_PLAYERS);
                SubtabSelectable("Esp Team", SUB_TEAM);
                SubtabSelectable("Esp World", SUB_WORLD);
            }
            SidebarTab("Misc", 2, SUB_MISC);
            if (currentMainTab == 2)
            {
                SubtabSelectable("Exploits", SUB_MISC);
                SubtabSelectable("Grenade Helper", SUB_GRENADE_HELPER);
                SubtabSelectable("Radar Web", SUB_RADAR_WEB);
            }
            SidebarTab("Settings", 3, SUB_GENERAL);
            if (currentMainTab == 3)
                SubtabSelectable("General", SUB_GENERAL);


            
            {
                const char* displayName = Profile::Name();
                char nameBuffer[32] = {};
                std::snprintf(nameBuffer, sizeof(nameBuffer), "%.18s", displayName && displayName[0] ? displayName : "Sky External");

                const float cardMinX = winPos.x + 10.0f;
                const float cardMaxX = winPos.x + SidebarWidth - 10.0f;
                const float cardMaxY = winPos.y + winSize.y - 8.0f;
                const float cardMinY = cardMaxY - 52.0f;
                draw->AddRectFilled(ImVec2(cardMinX, cardMinY), ImVec2(cardMaxX, cardMaxY), IM_COL32(17, 17, 19, 255), 8.0f);

                const ImVec2 avatarCenter(cardMinX + 26.0f, cardMinY + 26.0f);
                const float avatarRadius = 17.0f;
                ID3D11ShaderResourceView* avatar = DiscordAvatar ? DiscordAvatar : ProfilePhoto;
                if (avatar)
                    draw->AddImageRounded(avatar, avatarCenter - ImVec2(avatarRadius, avatarRadius),
                        avatarCenter + ImVec2(avatarRadius, avatarRadius), ImVec2(0, 0), ImVec2(1, 1),
                        IM_COL32(255, 255, 255, 255), avatarRadius);
                draw->AddCircle(avatarCenter, avatarRadius, IM_COL32(30, 30, 34, 255), 48, 2.0f);
                if (!avatar)
                    draw->AddCircleFilled(avatarCenter, avatarRadius, ImGui::GetAccentColorU32(0.25f), 48);

                ImGui::PushFont(InterMedium);
                draw->AddText(ImVec2(cardMinX + 48.0f, cardMinY + 8.0f), IM_COL32(255, 255, 255, 255), nameBuffer);
                ImGui::PopFont();
                ImGui::PushFont(InterBold);
                draw->AddText(ImVec2(cardMinX + 48.0f, cardMinY + 28.0f), IM_COL32(115, 115, 115, 255), "client");
                ImGui::PopFont();
            }

            
            indicatorAnimY += (targetIndicatorY - indicatorAnimY) * 0.2f;
            draw->AddRectFilled(ImVec2(winPos.x, winPos.y + indicatorAnimY),
                ImVec2(winPos.x + 3, winPos.y + indicatorAnimY + 25), accent, 1.5f);

            ImGui::EndChild();

            
            ImGui::SetCursorPos(ImVec2(SidebarWidth + 10, HeaderHeight + 10));
            ImGui::BeginChild("##Content", ImVec2(winSize.x - SidebarWidth - 20, winSize.y - HeaderHeight - 20), false);
            static SubTab lastContentSubTab = SUB_NONE;
            if (selectedSubTab != lastContentSubTab)
            {
                lastContentSubTab = selectedSubTab;
                ImGui::SetScrollY(0.0f);
            }
            ImGui::SetCursorPos(ImVec2(20, 0));
            ImGui::BeginGroup();
            switch (selectedSubTab)
            {
            case SUB_AIMBOT: DrawAimbotTab(); break;
            case SUB_TRIGGERBOT: DrawTriggerTab(); break;
            case SUB_RCS: DrawRcsTab(); break;
            case SUB_PLAYERS: DrawPlayersTab(); break;
            case SUB_TEAM: DrawTeamTab(); break;
            case SUB_WORLD: DrawWorldTab(); break;
            case SUB_MISC: DrawMiscTab(); break;
            case SUB_GRENADE_HELPER: DrawGrenadeHelperTab(); break;
            case SUB_RADAR_WEB: DrawRadarWebTab(); break;
            case SUB_GENERAL: DrawGeneralTab(); break;
            default: break;
            }
            ImGui::EndGroup();
            ImGui::EndChild();
        }
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
    }
}
