#define IMGUI_DEFINE_MATH_OPERATORS
#include "frame.h"
#include "imgui_internal.h"
#include "bhop.h"
#include "jumpbug.h"
#include "edgejump.h"
#include "triggerbot.h"
#include "nade_helper.h"
#include "../globals/globals.h"
#include "../offsets/offsets.h"
#include "Options.hpp"
#include "sky_menu.h"
#include "FontAwesome.hpp"
#include "noflash.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>
#include <string_view>

extern ImFont* FontAwesomeSolid;
extern ImFont* CsgoIcons;
extern ImFont* CsgoIconsSmall;

namespace features
{
    const char* ItemIconGlyph(std::uint16_t item) noexcept;

    namespace
    {
        constexpr std::size_t ControllerSlots = 65;
        constexpr std::size_t SlotStride = 0x70;
        constexpr std::size_t ChunkTableOffset = 0x10;
        constexpr std::size_t SlotHandleOffset = 0x10;
        constexpr std::uint32_t IndexMask = 0x7fff;
        constexpr std::uint32_t SlotMask = 0x1ff;
        constexpr std::uint32_t ChunkShift = 9;
        constexpr std::uint32_t InvalidHandle = 0xffffffffu;
        constexpr std::uint32_t EmptyHandle = 0xfffffffeu;
        constexpr std::uintptr_t LowestUserAddress = 0x10000;
        constexpr int JointPelvis = 1;
        constexpr int JointSpine0 = 2;
        constexpr int JointSpine1 = 3;
        constexpr int JointSpine2 = 4;
        constexpr int JointSpine3 = 5;
        constexpr int JointNeck = 6;
        constexpr int JointHead = 7;
        constexpr int JointClavicleL = 8;
        constexpr int JointShoulderL = 9;
        constexpr int JointElbowL = 10;
        constexpr int JointHandL = 11;
        constexpr int JointClavicleR = 12;
        constexpr int JointShoulderR = 13;
        constexpr int JointElbowR = 14;
        constexpr int JointHandR = 15;
        constexpr int JointHipL = 17;
        constexpr int JointKneeL = 18;
        constexpr int JointFootHeelL = 19;
        constexpr int JointHipR = 20;
        constexpr int JointKneeR = 21;
        constexpr int JointFootHeelR = 22;

        template <typename T>
        bool ReadField(const Memory& memory, std::uintptr_t base, std::ptrdiff_t offset, T& value) noexcept
        {
            return offset != 0 && memory.TryRead(base + offset, value);
        }

        std::uintptr_t ReadEntitySlot(const Memory& memory, std::uintptr_t list, std::uint32_t handle,
            bool serial) noexcept
        {
            if (!list || handle == InvalidHandle || handle == EmptyHandle)
                return 0;
            const std::uint32_t chunkIndex = (handle & IndexMask) >> ChunkShift;
            std::uintptr_t chunk = 0;
            if (!memory.TryRead(list + ChunkTableOffset + chunkIndex * sizeof(std::uintptr_t), chunk) || !chunk)
                return 0;
            const std::uintptr_t address = chunk + (handle & SlotMask) * SlotStride;
            std::uintptr_t entity = 0;
            if (!memory.TryRead(address, entity))
                return 0;
            if (serial)
            {
                std::uint32_t resident = 0;
                if (!memory.TryRead(address + SlotHandleOffset, resident) || resident != handle)
                    return 0;
            }
            return entity >= LowestUserAddress ? entity : 0;
        }

        bool ReadControllers(const Memory& memory, std::uintptr_t list,
            std::array<std::uintptr_t, ControllerSlots>& out) noexcept
        {
            out.fill(0);
            if (!list)
                return false;
            std::uintptr_t chunk = 0;
            if (!memory.TryRead(list + ChunkTableOffset, chunk) || !chunk)
                return false;
            std::array<std::uint8_t, ControllerSlots * SlotStride> bytes{};
            if (!memory.copy(chunk, bytes.data(), bytes.size()))
                return false;
            for (std::size_t index = 1; index < out.size(); ++index)
            {
                std::uintptr_t entity = 0;
                std::memcpy(&entity, bytes.data() + index * SlotStride, sizeof(entity));
                if (entity >= LowestUserAddress)
                    out[index] = entity;
            }
            return true;
        }

        std::uint16_t ReadItemIndex(const Memory& memory, std::uintptr_t entity) noexcept
        {
            std::uint16_t item = 0;
            if (offsets::m_AttributeManager && offsets::m_Item && offsets::m_iItemDefinitionIndex)
                memory.TryRead(entity + offsets::m_AttributeManager + offsets::m_Item + offsets::m_iItemDefinitionIndex, item);
            return item;
        }

        std::uintptr_t ReadWeaponVData(const Memory& memory, std::uintptr_t weapon) noexcept
        {
            std::uintptr_t vdata = 0;
            if (weapon && offsets::m_nSubclassID)
                memory.TryRead(weapon + offsets::m_nSubclassID + 0x8, vdata);
            return vdata >= LowestUserAddress ? vdata : 0;
        }

        int ReadMaxClip(const Memory& memory, std::uintptr_t weapon) noexcept
        {
            int maxClip = 0;
            const std::uintptr_t vdata = ReadWeaponVData(memory, weapon);
            if (vdata && offsets::m_iMaxClip1)
                memory.TryRead(vdata + offsets::m_iMaxClip1, maxClip);
            return std::clamp(maxClip, 0, 1000);
        }

        bool ReadMapName(const Memory& memory, std::uintptr_t globalVars, char (&out)[64]) noexcept
        {
            static std::uintptr_t cachedOffset = 0;
            static ULONGLONG lastProbe = 0;
            out[0] = 0;
            if (!globalVars)
                return false;
            const auto tryRead = [&](std::uintptr_t address, char (&candidate)[64]) -> bool
            {
                candidate[0] = 0;
                std::uintptr_t ptr = 0;
                if (!memory.TryRead(address, ptr) || ptr < LowestUserAddress)
                    return false;
                char buffer[64] = {};
                if (!memory.copy(ptr, buffer, sizeof(buffer)))
                    return false;
                std::size_t length = 0;
                bool separator = false;
                for (; length < sizeof(buffer) - 1 && buffer[length]; ++length)
                {
                    const unsigned char c = static_cast<unsigned char>(buffer[length]);
                    if (c == 32 || c == 13 || c == 10 || c == 9)
                        break;
                    const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                        c == '_' || c == '-' || c == '.' || c == 47 || c == 92;
                    if (!ok || length >= sizeof(out) - 1)
                        return false;
                    separator |= (c == '_' || c == 47 || c == 92);
                }
                if (length < 3 || !separator)
                    return false;
                std::memcpy(candidate, buffer, length);
                candidate[length] = 0;
                return true;
            };
            if (cachedOffset && tryRead(globalVars + cachedOffset, out))
                return true;
            cachedOffset = 0;
            const ULONGLONG now = GetTickCount64();
            if (lastProbe && now - lastProbe < 250)
                return false;
            lastProbe = now;
            std::uintptr_t fallbackOffset = 0;
            char fallback[64] = {};
            for (std::uintptr_t off = 0x150; off <= 0x1f0; off += 8)
            {
                char candidate[64] = {};
                if (!tryRead(globalVars + off, candidate))
                    continue;
                
                if (!std::strpbrk(candidate, "/\\."))
                {
                    cachedOffset = off;
                    std::memcpy(out, candidate, sizeof(candidate));
                    return true;
                }
                if (!fallbackOffset)
                {
                    fallbackOffset = off;
                    std::memcpy(fallback, candidate, sizeof(fallback));
                }
            }
            if (fallbackOffset)
            {
                cachedOffset = fallbackOffset;
                std::memcpy(out, fallback, sizeof(fallback));
                return true;
            }
            return false;
        }

        struct WeaponName
        {
            std::uint16_t item;
            const char* shortName;
            const char* fullName;
        };

        constexpr WeaponName WeaponNames[] =
        {
            { 1, "DEAGLE", "Desert Eagle" }, { 2, "DUAL", "Dual Berettas" }, { 3, "FIVE", "Five-SeveN" },
            { 4, "GLOCK", "Glock-18" }, { 7, "AK", "AK-47" }, { 8, "AUG", "AUG" }, { 9, "AWP", "AWP" },
            { 10, "FAMAS", "FAMAS" }, { 11, "G3SG1", "G3SG1" }, { 13, "GALIL", "Galil AR" },
            { 14, "M249", "M249" }, { 16, "M4", "M4A4" }, { 17, "MAC10", "MAC-10" }, { 19, "P90", "P90" },
            { 23, "MP5", "MP5-SD" }, { 24, "UMP", "UMP-45" }, { 25, "XM1014", "XM1014" },
            { 26, "BIZON", "PP-Bizon" }, { 27, "MAG7", "MAG-7" }, { 28, "NEGEV", "Negev" },
            { 29, "SAWED", "Sawed-Off" }, { 30, "TEC9", "Tec-9" }, { 31, "ZEUS", "Zeus x27" },
            { 32, "P2000", "P2000" }, { 33, "MP7", "MP7" }, { 34, "MP9", "MP9" }, { 35, "NOVA", "Nova" },
            { 36, "P250", "P250" }, { 38, "SCAR", "SCAR-20" }, { 39, "SG553", "SG 553" },
            { 40, "SSG", "SSG 08" }, { 42, "KNIFE", "Knife" }, { 43, "FLASH", "Flashbang" },
            { 44, "HE", "HE Grenade" }, { 45, "SMOKE", "Smoke Grenade" }, { 46, "MOLO", "Molotov" },
            { 47, "DECOY", "Decoy Grenade" }, { 48, "INC", "Incendiary" }, { 49, "C4", "C4 Bomb" },
            { 59, "KNIFE", "Knife" }, { 60, "M4-S", "M4A1-S" }, { 61, "USP-S", "USP-S" }, { 63, "CZ75", "CZ75-Auto" },
            { 64, "R8", "R8 Revolver" }
        };

        const WeaponName* FindWeapon(std::uint16_t item) noexcept
        {
            for (const auto& entry : WeaponNames)
                if (entry.item == item)
                    return &entry;
            return nullptr;
        }

        float WeaponBaseDamage(std::uint16_t item) noexcept
        {
            switch (item)
            {
            case 1: return 53.0f;   
            case 2: return 38.0f;
            case 3: return 32.0f;
            case 4: return 30.0f;
            case 7: return 36.0f;   
            case 8: return 28.0f;
            case 9: return 115.0f;  
            case 10: return 30.0f;
            case 11: return 80.0f;
            case 13: return 30.0f;
            case 14: return 32.0f;
            case 16: return 33.0f;  
            case 17: return 29.0f;
            case 19: return 26.0f;
            case 23: return 27.0f;
            case 24: return 35.0f;
            case 25: return 20.0f;
            case 26: return 27.0f;
            case 27: return 30.0f;
            case 28: return 35.0f;
            case 29: return 32.0f;
            case 30: return 33.0f;
            case 31: return 500.0f;
            case 32: return 35.0f;
            case 33: return 29.0f;
            case 34: return 26.0f;
            case 35: return 26.0f;
            case 36: return 38.0f;
            case 38: return 80.0f;
            case 39: return 30.0f;
            case 40: return 88.0f;
            case 60: return 38.0f;  
            case 61: return 35.0f;
            case 63: return 33.0f;
            case 64: return 86.0f;
            default: return 30.0f;
            }
        }

        struct EspStyle
        {
            bool skeleton = false;
            bool boneMarker = false;
            bool chinaHat = false;
            bool box = false;
            bool boxCorner = false;
            bool name = false;
            bool distance = false;
            bool money = false;
            bool lines = false;
            bool healthBar = false;
            bool armorBar = false;
            bool healthText = false;
            bool armorText = false;
            bool weapon = false;
            bool chams = false;
            int cornerSize = 14;
            int skeletonThickness = 1;
            int namePos = 1;
            int healthTextPos = 0;
            int armorTextPos = 1;
            int healthBarPos = 0;
            int armorBarPos = 1;
            int weaponPos = 0;
            ImVec4 skeletonColor = ImColor(255, 255, 255, 210);
            ImVec4 boneColor = ImColor(255, 255, 255, 255);
            ImVec4 chinaHatColor = ImColor(255, 255, 255, 255);
            ImVec4 cornerColor = ImColor(255, 255, 255, 255);
            ImVec4 boxColor = ImColor(255, 255, 255, 255);
            ImVec4 nameColor = ImColor(255, 255, 255, 255);
            ImVec4 distanceColor = ImColor(255, 255, 255, 255);
            ImVec4 moneyColor = ImColor(255, 255, 255, 255);
            ImVec4 linesColor = ImColor(255, 255, 255, 160);
            ImVec4 healthColor = ImColor(120, 255, 120, 255);
            ImVec4 armorColor = ImColor(150, 190, 255, 255);
            ImVec4 weaponColor = ImColor(255, 255, 255, 255);
            ImVec4 chamsColor = ImColor(86, 192, 251, 255);
            
            bool boxFill = false;
            bool boxOutline = true;
            bool headCircle = false;
            bool viewLine = false;
            bool offscreenArrows = false;
            bool weaponAmmo = false;
            int weaponDisplay = 0;
            int viewLineLength = 50;
            int offscreenArrowSize = 22;
            int offscreenArrowRadius = 377;
            ImVec4 boxOccludedColor = ImColor(160, 50, 50, 180);
            ImVec4 boxFillColor = ImColor(60, 200, 100, 80);
            ImVec4 boxFillOccludedColor = ImColor(100, 100, 110, 80);
            ImVec4 skeletonOccludedColor = ImColor(255, 255, 255, 140);
            ImVec4 headCircleColor = ImColor(255, 255, 255, 255);
            ImVec4 viewLineColor = ImColor(255, 255, 255, 255);
            ImVec4 offscreenArrowColor = ImColor(204, 230, 241, 255);
        };

        EspStyle PlayerStyle()
        {
            const auto& o = g_Options.All;
            EspStyle s;
            s.skeleton = o.skeleton; s.boneMarker = o.boneMarker; s.chinaHat = o.chinaHat; s.box = o.box; s.boxCorner = o.boxCorner;
            s.name = o.playerName; s.distance = o.playerDistance; s.money = o.playerMoney; s.lines = o.playerLines;
            s.healthBar = o.lifebar; s.armorBar = o.armorbar; s.healthText = o.healthText; s.armorText = o.armorText;
            s.weapon = o.weaponIcon; s.chams = o.chams;
            s.cornerSize = o.cornerSize; s.skeletonThickness = o.SkeletonThickness;
            s.namePos = o.playerNamePos; s.healthTextPos = o.healthTextPos; s.armorTextPos = o.armorTextPos;
            s.healthBarPos = o.lifebarpos; s.armorBarPos = o.armorbarpos; s.weaponPos = o.weaponIconPos;
            s.skeletonColor = o.skeletoncolor; s.boneColor = o.bonecolor; s.chinaHatColor = o.chinaHatColor; s.cornerColor = o.cornercolor;
            s.boxColor = o.boxcolor; s.nameColor = o.PNcolor; s.distanceColor = o.distancecolor;
            s.moneyColor = o.moneycolor; s.linesColor = o.linescolor; s.healthColor = o.healthColor;
            s.armorColor = o.armorColor; s.weaponColor = o.WIcolor; s.chamsColor = o.chamsColor;
            s.boxFill = o.boxFill; s.boxOutline = o.boxOutline; s.headCircle = o.headCircle; s.viewLine = o.viewLine;
            s.offscreenArrows = o.offscreenArrows;
           
            s.weaponAmmo = o.weaponAmmo; s.weaponDisplay = o.weaponDisplay;
            s.viewLineLength = o.viewLineLength; s.offscreenArrowSize = o.offscreenArrowSize;
            s.offscreenArrowRadius = o.offscreenArrowRadius; s.boxOccludedColor = o.boxOccludedColor;
            s.boxFillColor = o.boxFillColor; s.boxFillOccludedColor = o.boxFillOccludedColor;
            s.skeletonOccludedColor = o.skeletonOccludedColor; s.headCircleColor = o.headCircleColor;
            s.viewLineColor = o.viewLineColor; s.offscreenArrowColor = o.offscreenArrowColor;
            return s;
        }

        EspStyle TeamStyle()
        {
            const auto& o = g_Options.All;
            EspStyle s;
            s.skeleton = o.teamSkeleton; s.boneMarker = o.teamBoneMarker; s.chinaHat = o.teamChinaHat; s.box = o.teamBox; s.boxCorner = o.teamBoxCorner;
            s.name = o.teamName; s.distance = o.teamDistance; s.money = o.teamMoney; s.lines = o.teamLines;
            s.healthBar = o.teamHealthBar; s.armorBar = o.teamArmorBar; s.healthText = o.teamHealthText;
            s.armorText = o.teamArmorText; s.weapon = o.teamWeapon; s.chams = o.teamChams;
            s.cornerSize = o.teamCornerSize; s.skeletonThickness = o.teamSkeletonThickness;
            s.namePos = o.teamNamePos; s.healthTextPos = o.teamHealthTextPos; s.armorTextPos = o.teamArmorTextPos;
            s.healthBarPos = o.teamHealthBarPos; s.armorBarPos = o.teamArmorBarPos; s.weaponPos = o.teamWeaponPos;
            s.skeletonColor = o.teamSkeletonColor; s.boneColor = o.teamBoneColor; s.chinaHatColor = o.teamChinaHatColor; s.cornerColor = o.teamCornerColor;
            s.boxColor = o.teamBoxColor; s.nameColor = o.teamNameColor; s.distanceColor = o.teamDistanceColor;
            s.moneyColor = o.teamMoneyColor; s.linesColor = o.teamLinesColor;
            s.healthColor = o.healthColor; s.armorColor = o.armorColor; s.weaponColor = o.teamWeaponColor;
            s.chamsColor = o.teamChamsColor;
            s.boxFill = o.teamBoxFill; s.boxOutline = o.teamBoxOutline; s.headCircle = o.teamHeadCircle;
            s.viewLine = o.teamViewLine;
           
           
            s.weaponAmmo = o.teamWeaponAmmo; s.weaponDisplay = o.teamWeaponDisplay;
            s.viewLineLength = o.teamViewLineLength; s.offscreenArrowSize = o.offscreenArrowSize;
            s.offscreenArrowRadius = o.offscreenArrowRadius; s.boxOccludedColor = o.teamBoxOccludedColor;
            s.boxFillColor = o.teamBoxFillColor; s.boxFillOccludedColor = o.teamBoxFillOccludedColor;
            s.skeletonOccludedColor = o.teamSkeletonOccludedColor; s.headCircleColor = o.teamHeadCircleColor;
            s.viewLineColor = o.teamViewLineColor; s.offscreenArrowColor = o.offscreenArrowColor;
            return s;
        }

        void CenteredText(ImDrawList* draw, float centerX, float y, const char* text, ImU32 color, ImFont* font = nullptr)
        {
            if (!text || !text[0])
                return;
            if (font)
                ImGui::PushFont(font);
            const ImVec2 size = ImGui::CalcTextSize(text);
            draw->AddText(ImVec2(centerX - size.x * 0.5f + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 210), text);
            draw->AddText(ImVec2(centerX - size.x * 0.5f, y), color, text);
            if (font)
                ImGui::PopFont();
        }

        void SideText(ImDrawList* draw, float x, float y, const char* text, ImU32 color, ImFont* font = nullptr)
        {
            if (!text || !text[0])
                return;
            if (font)
                ImGui::PushFont(font);
            draw->AddText(ImVec2(x + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 210), text);
            draw->AddText(ImVec2(x, y), color, text);
            if (font)
                ImGui::PopFont();
        }

        struct EspSmoothState
        {
            std::uintptr_t pawn = 0;
            ULONGLONG lastTick = 0;
            std::array<ImVec2, 24> joints = {};
            std::array<bool, 24> jointValid = {};
            ImVec2 top = ImVec2(0, 0);
            ImVec2 feet = ImVec2(0, 0);
            bool boxValid = false;
        };

        std::unordered_map<std::uintptr_t, EspSmoothState> g_espSmooth;



        void DrawPlayerEsp(ImDrawList* draw, const PlayerSample& player, const EspStyle& style)
        {
            const ImVec2 display = ImGui::GetIO().DisplaySize;
            const bool bonesOk = player.bonesValid;
            Vector3 headWorld, feetWorld = player.origin;
            if (bonesOk)
            {
                headWorld = player.bones[JointHead].position;
                headWorld.z += 5.0f;
            }
            else
            {
                headWorld = player.origin;
                headWorld.z += 72.0f;
            }
            ImVec2 rawTop, rawFeet;
            if (!Project(headWorld, rawTop) || !Project(feetWorld, rawFeet))
                return;

            const ULONGLONG now = GetTickCount64();
            EspSmoothState& cache = g_espSmooth[player.pawn];
            if (cache.pawn != player.pawn || now - cache.lastTick > 350)
            {
                cache = {};
                cache.pawn = player.pawn;
            }
            const bool fresh = cache.lastTick == 0;
            const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
            const float blend = fresh ? 1.0f : 1.0f - std::exp(-dt * 22.0f);
            cache.lastTick = now;
            if (!cache.boxValid)
            {
                cache.top = rawTop;
                cache.feet = rawFeet;
                cache.boxValid = true;
            }
            else
            {
                cache.top = cache.top + (rawTop - cache.top) * blend;
                cache.feet = cache.feet + (rawFeet - cache.feet) * blend;
            }
            const ImVec2 top = cache.top;
            const ImVec2 feet = cache.feet;
            const float height = feet.y - top.y;
            if (height < 4.0f || height > display.y * 2.0f)
                return;
            const float width = height * 0.46f;
            const float left = top.x - width * 0.5f;
            const float right = left + width;
            const bool visible = player.visible;
            const auto pick = [&](const ImVec4& shown, const ImVec4& hidden) -> ImU32
            {
                return ImGui::ColorConvertFloat4ToU32(visible ? shown : hidden);
            };
            const auto color32 = [](const ImVec4& value) -> ImU32
            {
                return ImGui::ColorConvertFloat4ToU32(value);
            };

            std::array<ImVec2, 24> joints{};
            std::array<bool, 24> jointValid{};
            if (bonesOk)
            {
                for (int index = 0; index < 24; ++index)
                {
                    ImVec2 raw;
                    if (!Project(player.bones[index].position, raw))
                        continue;
                    if (!cache.jointValid[index])
                    {
                        cache.joints[index] = raw;
                        cache.jointValid[index] = true;
                    }
                    else
                    {
                        cache.joints[index] = cache.joints[index] + (raw - cache.joints[index]) * blend;
                    }
                    joints[index] = cache.joints[index];
                    jointValid[index] = true;
                }
            }
            auto Joint = [&](int index, ImVec2& out) -> bool
            {
                if (!jointValid[index])
                    return false;
                out = joints[index];
                return true;
            };

            if (style.lines)
            {
                const ImU32 color = color32(style.linesColor);
                draw->AddLine(ImVec2(display.x * 0.5f, display.y), ImVec2(top.x, feet.y), IM_COL32(0, 0, 0, 120), 1.6f);
                draw->AddLine(ImVec2(display.x * 0.5f, display.y), ImVec2(top.x, feet.y), color, 1.0f);
            }


            const bool drawBox = style.box || style.boxCorner;
            if (drawBox)
            {
                const bool cornered = style.boxCorner;
                const ImU32 boxColor = cornered ? pick(style.cornerColor, style.boxOccludedColor)
                                                : pick(style.boxColor, style.boxOccludedColor);
                if (style.boxFill)
                {
                    const ImU32 fill = pick(style.boxFillColor, style.boxFillOccludedColor);
                    draw->AddRectFilled(ImVec2(left + 1.0f, top.y + 1.0f), ImVec2(right - 1.0f, feet.y - 1.0f), fill);
                }
                if (cornered)
                {
                    const float len = static_cast<float>(std::clamp(style.cornerSize, 2, 40));
                    const float c = (std::min)(len, (std::min)(width, height) * 0.4f);
                    if (style.boxOutline)
                    {
                        const ImU32 shadow = IM_COL32(0, 0, 0, 190);
                        for (int corner = 0; corner < 4; ++corner)
                        {
                            const bool isLeft = (corner & 1) == 0;
                            const bool isTop = (corner & 2) == 0;
                            const float x = isLeft ? left : right;
                            const float y = isTop ? top.y : feet.y;
                            const float hx = isLeft ? x + c : x - c;
                            const float hy = isTop ? y + c : y - c;
                            draw->AddLine(ImVec2(x, y), ImVec2(hx, y), shadow, 3.0f);
                            draw->AddLine(ImVec2(x, y), ImVec2(x, hy), shadow, 3.0f);
                        }
                    }
                    for (int corner = 0; corner < 4; ++corner)
                    {
                        const bool isLeft = (corner & 1) == 0;
                        const bool isTop = (corner & 2) == 0;
                        const float x = isLeft ? left : right;
                        const float y = isTop ? top.y : feet.y;
                        const float hx = isLeft ? x + c : x - c;
                        const float hy = isTop ? y + c : y - c;
                        draw->AddLine(ImVec2(x, y), ImVec2(hx, y), boxColor, 1.0f);
                        draw->AddLine(ImVec2(x, y), ImVec2(x, hy), boxColor, 1.0f);
                    }
                }
                else
                {
                    if (style.boxOutline)
                    {
                        draw->AddRect(ImVec2(left - 1.0f, top.y - 1.0f), ImVec2(right + 1.0f, feet.y + 1.0f),
                            IM_COL32(0, 0, 0, 180), 0.0f, 0, 1.0f);
                        draw->AddRect(ImVec2(left, top.y), ImVec2(right, feet.y), IM_COL32(0, 0, 0, 200), 0.0f, 0, 2.0f);
                    }
                    draw->AddRect(ImVec2(left, top.y), ImVec2(right, feet.y), boxColor, 0.0f, 0, 1.0f);
                }
            }

            if (style.chinaHat)
            {
                const ImU32 color = color32(style.chinaHatColor);
                const float hatHeight = std::clamp(height * 0.085f, 6.0f, 12.0f);
                const ImVec2 apex(top.x, top.y - hatHeight);
                const ImVec2 leftBase(left + width * 0.12f, top.y);
                const ImVec2 rightBase(right - width * 0.12f, top.y);
                draw->AddTriangleFilled(apex, leftBase, rightBase, IM_COL32(0, 0, 0, 200));
                draw->AddTriangleFilled(ImVec2(apex.x, apex.y + 2.0f), ImVec2(leftBase.x + 2.0f, leftBase.y), ImVec2(rightBase.x - 2.0f, rightBase.y), color);
                draw->AddTriangle(apex, leftBase, rightBase, color, 1.2f);
            }

            if (style.boneMarker)
            {
                const ImU32 color = color32(style.boneColor);
                ImVec2 headScreen(top.x, top.y + 4.0f);
                Joint(JointHead, headScreen);
                draw->AddCircleFilled(headScreen, 3.6f, IM_COL32(0, 0, 0, 200), 10);
                draw->AddCircleFilled(headScreen, 2.1f, color, 10);
            }

            if (style.headCircle && bonesOk)
            {
                ImVec2 headScreen;
                if (Joint(JointHead, headScreen))
                {
                    const float radius = std::clamp(height * 0.085f, 3.0f, 120.0f);
                    const ImU32 color = color32(style.headCircleColor);
                    draw->AddCircle(headScreen, radius + 1.2f, IM_COL32(0, 0, 0, 180), 32, 2.0f);
                    draw->AddCircle(headScreen, radius, color, 32, 1.0f);
                }
            }

            if (style.viewLine && bonesOk && player.eyeAnglesValid)
            {
                const float pitch = player.eyeAngles.x * 3.14159265f / 180.0f;
                const float yaw = player.eyeAngles.y * 3.14159265f / 180.0f;
                const Vector3 forward{ std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), -std::sin(pitch) };
                const Vector3 startWorld = player.bones[JointHead].position;
                const Vector3 endWorld = startWorld + forward * static_cast<float>(std::clamp(style.viewLineLength, 5, 300));
                ImVec2 startScreen, endScreen;
                if (Project(startWorld, startScreen) && Project(endWorld, endScreen))
                {
                    const ImU32 color = color32(style.viewLineColor);
                    draw->AddLine(startScreen, endScreen, IM_COL32(0, 0, 0, 160), 2.4f);
                    draw->AddLine(startScreen, endScreen, color, 1.0f);
                }
            }

            if (bonesOk && style.skeleton)
            {
                static constexpr std::array<std::pair<int, int>, 18> links = {{ {JointHead, JointNeck}, {JointNeck, JointSpine3},
                    {JointSpine3, JointSpine2}, {JointSpine2, JointSpine1}, {JointSpine1, JointSpine0},
                    {JointSpine0, JointPelvis}, {JointNeck, JointShoulderL}, {JointShoulderL, JointElbowL},
                    {JointElbowL, JointHandL}, {JointNeck, JointShoulderR}, {JointShoulderR, JointElbowR},
                    {JointElbowR, JointHandR}, {JointPelvis, JointHipL}, {JointHipL, JointKneeL},
                    {JointKneeL, JointFootHeelL}, {JointPelvis, JointHipR}, {JointHipR, JointKneeR},
                    {JointKneeR, JointFootHeelR} }};
                const ImU32 color = pick(style.skeletonColor, style.skeletonOccludedColor);
                const float thickness = static_cast<float>(std::clamp(style.skeletonThickness, 1, 5));
                for (const auto& link : links)
                {
                    ImVec2 a, b;
                    if (Joint(link.first, a) && Joint(link.second, b))
                        draw->AddLine(a, b, color, thickness);
                }
            }

            const float fractionHealth = std::clamp(player.health / 100.0f, 0.0f, 1.0f);
            const float fractionArmor = std::clamp(player.armor / 100.0f, 0.0f, 1.0f);
            const float barWidth = 3.0f;
            if (style.healthBar || style.armorBar)
            {
                int slot = 0;
                auto drawBar = [&](bool rightSide, float fraction, const ImVec4& fullColor, bool gradient)
                {
                    const float offset = 6.0f + slot * 5.0f;
                    const float x = rightSide ? right + offset : left - offset - barWidth;
                    const float topY = top.y;
                    const float h = height;
                    draw->AddRectFilled(ImVec2(x - 1.0f, topY - 1.0f), ImVec2(x + barWidth + 1.0f, topY + h + 1.0f),
                        IM_COL32(0, 0, 0, 220));
                    draw->AddRectFilled(ImVec2(x, topY), ImVec2(x + barWidth, topY + h), IM_COL32(10, 10, 14, 220));
                    const float fillHeight = h * fraction;
                    ImVec4 fill = fullColor;
                    if (gradient)
                    {
                        const ImVec4 low(220.0f / 255.0f, 50.0f / 255.0f, 50.0f / 255.0f, fullColor.w);
                        fill.x = low.x + (fullColor.x - low.x) * fraction;
                        fill.y = low.y + (fullColor.y - low.y) * fraction;
                        fill.z = low.z + (fullColor.z - low.z) * fraction;
                    }
                    draw->AddRectFilled(ImVec2(x, topY + (h - fillHeight)), ImVec2(x + barWidth, topY + h), color32(fill));
                };
                if (style.healthBar)
                {
                    drawBar(style.healthBarPos == 1, fractionHealth, style.healthColor, true);
                    ++slot;
                }
                if (style.armorBar)
                {
                    drawBar(style.armorBarPos == 1, fractionArmor, style.armorColor, false);
                    ++slot;
                }
            }

            if (style.healthText || style.armorText)
            {
                int line = 0;
                auto drawSideValue = [&](bool rightSide, const std::string& text, ImU32 color)
                {
                    ImGui::PushFont(StratumEsp);
                    const ImVec2 size = ImGui::CalcTextSize(text.c_str());
                    const float x = rightSide ? right + 6.0f : left - 6.0f - size.x;
                    const float y = top.y + height * 0.28f + line * 13.0f;
                    SideText(draw, x, y, text.c_str(), color);
                    ImGui::PopFont();
                    ++line;
                };
                if (style.healthText)
                    drawSideValue(style.healthTextPos == 1, std::to_string(player.health), color32(style.healthColor));
                if (style.armorText)
                    drawSideValue(style.armorTextPos == 1, std::to_string(player.armor), color32(style.armorColor));
            }

            float statusX = right + 7.0f;
            float statusY = top.y - 1.0f;
            auto addStatus = [&](const std::string& text, ImU32 color)
            {
                if (text.empty())
                    return;
                ImGui::PushFont(StratumEsp);
                SideText(draw, statusX, statusY, text.c_str(), color);
                const float lineHeight = ImGui::CalcTextSize(text.c_str()).y + 1.0f;
                ImGui::PopFont();
                statusY += lineHeight;
            };
            if (style.money && player.money > 0)
                addStatus("$" + std::to_string(player.money), color32(style.moneyColor));
            if (style.distance)
            {
                char buffer[24] = {};
                std::snprintf(buffer, sizeof(buffer), "%dm", static_cast<int>(std::lround(player.distance)));
                addStatus(buffer, color32(style.distanceColor));
            }

            const bool nameAbove = style.namePos == 0;
            if (style.name && player.name[0])
            {
                if (nameAbove)
                    CenteredText(draw, top.x, top.y - 16.0f, player.name.data(), color32(style.nameColor), StratumEsp);
                else
                    CenteredText(draw, top.x, feet.y + 4.0f, player.name.data(), color32(style.nameColor), StratumEsp);
            }

            if (style.weapon)
            {
                const bool showIcon = style.weaponDisplay != 1;
                const bool showText = style.weaponDisplay != 0;
                const char* glyph = ItemIconGlyph(player.weapon);
                const char* label = showText ? WeaponShortLabel(player.weapon) : nullptr;
                const bool ammoValid = player.maxAmmo > 0 && player.ammo >= 0;
                const std::string ammoText = (style.weaponAmmo && ammoValid)
                    ? std::to_string(std::clamp(player.ammo, 0, player.maxAmmo)) : std::string();
                const ImU32 weaponColor = color32(style.weaponColor);
                const bool drawAbove = style.weaponPos == 0;
                float y = drawAbove ? top.y - 16.0f : feet.y + 4.0f;
                if (style.name && player.name[0] && nameAbove == drawAbove)
                    y += drawAbove ? -14.0f : 14.0f;
                float iconWidth = 0.0f;
                if (showIcon && glyph && CsgoIconsSmall)
                {
                    ImGui::PushFont(CsgoIconsSmall);
                    const ImVec2 iconSize = ImGui::CalcTextSize(glyph);
                    iconWidth = iconSize.x;
                    const float iconX = top.x - iconSize.x * 0.5f;
                    if (drawAbove)
                        y -= iconSize.y + 2.0f;
                    if (ammoValid && style.weaponAmmo)
                    {
                        const float fraction = std::clamp(static_cast<float>(player.ammo) / player.maxAmmo, 0.0f, 1.0f);
                        const ImU32 empty = IM_COL32(225, 55, 65, 245);
                        draw->AddText(ImVec2(iconX, y), empty, glyph);
                        if (fraction > 0.0f)
                        {
                            const float splitX = iconX + iconSize.x * (1.0f - fraction);
                            draw->PushClipRect(ImVec2(splitX, y - 2.0f), ImVec2(iconX + iconSize.x + 2.0f, y + iconSize.y + 2.0f), true);
                            draw->AddText(ImVec2(iconX, y), weaponColor, glyph);
                            draw->PopClipRect();
                        }
                    }
                    else
                    {
                        draw->AddText(ImVec2(iconX + 1.0f, y + 1.0f), IM_COL32(0, 0, 0, 220), glyph);
                        draw->AddText(ImVec2(iconX, y), weaponColor, glyph);
                    }
                    ImGui::PopFont();
                    if (!drawAbove)
                        y += iconSize.y + 1.0f;
                }
                if (showText && label)
                {
                    std::string text = label;
                    if (!ammoText.empty() && !(showIcon && ammoValid))
                        text += "  " + ammoText;
                    if (drawAbove)
                    {
                        ImGui::PushFont(StratumEsp);
                        const float th = ImGui::CalcTextSize(text.c_str()).y;
                        ImGui::PopFont();
                        y -= th + 1.0f;
                    }
                    CenteredText(draw, top.x, y, text.c_str(), weaponColor, StratumEsp);
                    if (!drawAbove)
                    {
                        ImGui::PushFont(StratumEsp);
                        y += ImGui::CalcTextSize(text.c_str()).y + 1.0f;
                        ImGui::PopFont();
                    }
                }
                if (!ammoText.empty() && showIcon && ammoValid)
                {
                    if (!showText || !label)
                        y = drawAbove ? y - 15.0f : feet.y + 4.0f;
                    SideText(draw, top.x + iconWidth * 0.5f + 3.0f, y, ammoText.c_str(), weaponColor, StratumEsp);
                }
            }
        }

        void DrawOffscreenArrows(ImDrawList* draw, const PlayerSample& player, const EspStyle& style)
        {
            if (!style.offscreenArrows || player.teammate || player.health <= 0)
                return;
            const ImVec2 display = ImGui::GetIO().DisplaySize;
            const float centerX = display.x * 0.5f;
            const float centerY = display.y * 0.5f;
            const float size = static_cast<float>((std::max)(6, style.offscreenArrowSize));
            const float maxRadius = (std::max)(20.0f, (std::min)(centerX, centerY) - size * 2.0f);
            const float radius = std::clamp(static_cast<float>(style.offscreenArrowRadius), 20.0f, maxRadius);
            const auto& m = frame.matrix;
            if (m[3][3] == 0.0f)
                return;
            Vector3 target = player.origin;
            target.z += 36.0f;
            const float clipX = m[0][0] * target.x + m[0][1] * target.y + m[0][2] * target.z + m[0][3];
            const float clipY = m[1][0] * target.x + m[1][1] * target.y + m[1][2] * target.z + m[1][3];
            const float clipW = m[3][0] * target.x + m[3][1] * target.y + m[3][2] * target.z + m[3][3];
            if (std::abs(clipW) < 0.0001f)
                return;
            float ndcX = clipX / clipW;
            float ndcY = clipY / clipW;
            const bool behind = clipW < 0.0f;
            if (!behind && std::abs(ndcX) <= 1.0f && std::abs(ndcY) <= 1.0f)
                return;
            if (behind)
            {
                ndcX = -ndcX;
                ndcY = -ndcY;
            }
            float dirX = ndcX;
            float dirY = -ndcY;
            const float length = std::sqrt(dirX * dirX + dirY * dirY);
            if (!std::isfinite(length) || length < 1e-4f)
                return;
            dirX /= length;
            dirY /= length;
            const float anchorX = centerX + dirX * radius;
            const float anchorY = centerY + dirY * radius;
            const float perpX = -dirY;
            const float perpY = dirX;
            const auto point = [&](float forward, float side) -> ImVec2
            {
                return ImVec2(anchorX + dirX * forward + perpX * side, anchorY + dirY * forward + perpY * side);
            };
            const float tipForward = size * 0.78f;
            const float baseForward = -size * 0.52f;
            const ImVec2 tip = point(tipForward, 0.0f);
            const ImVec2 leftBase = point(baseForward, -size * 0.54f);
            const ImVec2 rightBase = point(baseForward, size * 0.54f);
            const ImVec2 notch = point(baseForward + (tipForward - baseForward) / 4.0f, 0.0f);
            const ImVec2 perimeter[4] = { tip, rightBase, notch, leftBase };
            ImVec4 color = style.offscreenArrowColor;
            const float phase = 0.5f - 0.5f * static_cast<float>(std::cos((static_cast<double>(GetTickCount64()) / 1000.0) * 3.141592653589793));
            color.w = std::clamp(color.w, 0.0f, 1.0f) * (0.72f + 0.28f * phase);
            const ImU32 arrowFill = ImGui::ColorConvertFloat4ToU32(color);
            draw->AddTriangleFilled(perimeter[0], perimeter[1], perimeter[2], arrowFill);
            draw->AddTriangleFilled(perimeter[0], perimeter[2], perimeter[3], arrowFill);
        }

        struct ScanCache
        {
            std::array<WorldSample, 256> items = {};
            std::size_t count = 0;
            ULONGLONG nextScan = 0;
        };
        ScanCache scanCache;

        void ScanWorld(const Memory& memory) noexcept
        {
            auto& out = scanCache.items;
            scanCache.count = 0;
            if (!offsets::m_pEntity || !offsets::m_designerName || !offsets::m_pGameSceneNode)
                return;
            constexpr std::size_t Slots = 512;
            constexpr std::uintptr_t MaxChunks = 8;
            std::vector<std::uint8_t> block(Slots * SlotStride);
            for (std::uintptr_t chunkIndex = 0; chunkIndex < MaxChunks && scanCache.count < out.size(); ++chunkIndex)
            {
                std::uintptr_t chunk = 0;
                if (!memory.TryRead(frame.entityList + ChunkTableOffset + chunkIndex * sizeof(std::uintptr_t), chunk) || !chunk)
                    continue;
                if (!memory.copy(chunk, block.data(), block.size()))
                    continue;
                for (std::size_t slot = 0; slot < Slots && scanCache.count < out.size(); ++slot)
                {
                    if (chunkIndex == 0 && slot < 64)
                        continue;
                    std::uintptr_t entity = 0;
                    std::memcpy(&entity, block.data() + slot * SlotStride, sizeof(entity));
                    if (entity < LowestUserAddress)
                        continue;
                    std::uintptr_t identity = 0;
                    if (!ReadField(memory, entity, offsets::m_pEntity, identity) || identity < LowestUserAddress)
                        continue;
                    std::uintptr_t namePtr = 0;
                    if (!ReadField(memory, identity, offsets::m_designerName, namePtr) || namePtr < LowestUserAddress)
                        continue;
                    char cls[48] = {};
                    if (!memory.copy(namePtr, cls, sizeof(cls) - 1))
                        continue;
                    WorldSample sample;
                    sample.entity = entity;
                    bool relevant = false;
                    if (std::strstr(cls, "planted_c4"))
                    {
                        continue; 
                    }
                    else if (std::strcmp(cls, "chicken") == 0)
                    {
                        sample.kind = WorldKind::Chicken;
                        relevant = true;
                    }
                    else if (std::strstr(cls, "hostage"))
                    {
                        sample.kind = WorldKind::Hostage;
                        relevant = true;
                    }
                    else if (std::strstr(cls, "_projectile") || std::strstr(cls, "inferno"))
                    {
                        sample.kind = WorldKind::Grenade;
                        relevant = true;
                        if (std::strstr(cls, "inferno"))
                        {
                            sample.item = 48;
                            sample.inferno = true;
                            int fireCount = 0;
                            if (ReadField(memory, entity, offsets::m_fireCount, fireCount) && fireCount <= 0)
                                continue;
                            ReadField(memory, entity, offsets::m_nFireEffectTickBegin, sample.effectTickBegin);
                            sample.expireTime = static_cast<float>(sample.effectTickBegin) / 64.0f + 7.0f;
                        }
                        else
                        {
                            if (std::strstr(cls, "smoke")) sample.item = 45;
                            else if (std::strstr(cls, "flash")) sample.item = 43;
                            else if (std::strstr(cls, "incendiary")) sample.item = 48;
                            else if (std::strstr(cls, "molotov")) sample.item = 46;
                            else if (std::strstr(cls, "decoy")) sample.item = 47;
                            else sample.item = 44;
                            ReadField(memory, entity, offsets::m_flSpawnTime, sample.spawnTime);
                            ReadField(memory, entity, offsets::m_flDetonateTime, sample.detonateTime);
                            if (sample.item == 45)
                            {
                                std::uint8_t active = 0;
                                ReadField(memory, entity, offsets::m_bDidSmokeEffect, active);
                                sample.smokeActive = active != 0;
                                ReadField(memory, entity, offsets::m_nSmokeEffectTickBegin, sample.effectTickBegin);
                            }
                            else if (sample.item == 47)
                            {
                                ReadField(memory, entity, offsets::m_nDecoyShotTick, sample.effectTickBegin);
                            }
                        }
                    }
                    else if (std::strncmp(cls, "weapon_", 7) == 0)
                    {
                        sample.item = ReadItemIndex(memory, entity);
                        if (sample.item == 0 || sample.item == 42 || sample.item == 59 || sample.item >= 500)
                            continue;
                        if (sample.item == 49)
                        {
                            std::uint8_t planted = 0;
                            ReadField(memory, entity, offsets::m_bBombPlanted, planted);
                            if (planted)
                                continue;
                            sample.kind = WorldKind::DroppedC4;
                        }
                        else
                        {
                            sample.kind = WorldKind::Weapon;
                            ReadField(memory, entity, offsets::m_iClip1, sample.ammo);
                            sample.maxAmmo = ReadMaxClip(memory, entity);
                        }
                        relevant = true;
                    }
                    if (!relevant)
                        continue;
                    std::snprintf(sample.tag.data(), sample.tag.size(), "%s", cls);
                    
                    if (sample.kind == WorldKind::Weapon || sample.kind == WorldKind::DroppedC4)
                    {
                        std::uint32_t owner = 0;
                        if (ReadField(memory, entity, offsets::m_hOwnerEntity, owner) &&
                            owner != 0 && owner != InvalidHandle && owner != EmptyHandle &&
                            EntityAt(memory, owner, false))
                            continue;
                    }
                    out[scanCache.count++] = sample;
                }
            }
        }

        struct PanelState
        {
            ImVec2 pos = ImVec2(0.0f, 0.0f);
            bool initialized = false;
            bool dragging = false;
            ImVec2 dragOffset = ImVec2(0.0f, 0.0f);
            float alpha = 0.0f;
        };

        struct PanelLayout
        {
            PanelState watermark;
            PanelState features;
            PanelState spectators;
            PanelState bomb;
        };

        PanelLayout panels;

        constexpr float PanelRadius = 9.0f;
        constexpr float PanelHeaderHeight = 40.0f;
        constexpr float PanelLogoSize = 24.0f;
        constexpr float PanelTextX = 50.0f;
        constexpr ImU32 PanelBackground = IM_COL32(12, 12, 12, 255);
        constexpr ImU32 PanelBorder = IM_COL32(23, 24, 25, 255);

        void InitializePanel(PanelState& state, ImVec2 defaultPos)
        {
            if (!state.initialized)
            {
                state.pos = defaultPos;
                state.initialized = true;
            }
        }

        ImRect PanelBounds(const PanelState& state, const ImVec2& size)
        {
            return ImRect(state.pos, state.pos + size);
        }

        bool PanelHovered(const PanelState& state, const ImVec2& size)
        {
            if (!state.initialized || !globals::MenuVisible)
                return false;
            return PanelBounds(state, size).Contains(ImGui::GetIO().MousePos);
        }

        void DragPanel(PanelState& state, const ImVec2& size)
        {
            if (!globals::MenuVisible)
            {
                state.dragging = false;
                return;
            }
            ImGuiIO& io = ImGui::GetIO();
            const ImVec2 display = io.DisplaySize;
            const float maxX = (std::max)(0.0f, display.x - size.x);
            const float maxY = (std::max)(0.0f, display.y - size.y);
            state.pos.x = std::clamp(state.pos.x, 0.0f, maxX);
            state.pos.y = std::clamp(state.pos.y, 0.0f, maxY);

            const bool inside = PanelBounds(state, size).Contains(io.MousePos);
            if (!state.dragging && inside && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                state.dragging = true;
                state.dragOffset = io.MousePos - state.pos;
            }
            if (state.dragging)
            {
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
                {
                    state.pos = io.MousePos - state.dragOffset;
                    state.pos.x = std::clamp(state.pos.x, 0.0f, maxX);
                    state.pos.y = std::clamp(state.pos.y, 0.0f, maxY);
                }
                else
                {
                    state.dragging = false;
                }
            }
        }

        ImU32 FadeColor(ImU32 color, float alpha)
        {
            const float base = static_cast<float>((color >> IM_COL32_A_SHIFT) & 0xFF);
            const ImU32 faded = static_cast<ImU32>(std::clamp(base * alpha, 0.0f, 255.0f));
            return (color & ~IM_COL32_A_MASK) | (faded << IM_COL32_A_SHIFT);
        }

        void DrawPanelFrame(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum, bool highlight, float alpha = 1.0f)
        {
            draw->AddRectFilled(ImVec2(minimum.x + 1.0f, minimum.y + 2.0f),
                ImVec2(maximum.x + 1.0f, maximum.y + 2.0f), FadeColor(IM_COL32(0, 0, 0, 75), alpha), PanelRadius);
            draw->AddRectFilled(minimum, maximum, FadeColor(PanelBackground, alpha), PanelRadius);
            draw->AddRect(minimum, maximum, FadeColor(PanelBorder, alpha), PanelRadius);
            if (highlight)
                draw->AddRect(ImVec2(minimum.x + 0.5f, minimum.y + 0.5f),
                    ImVec2(maximum.x - 0.5f, maximum.y - 0.5f), ImGui::GetAccentColorU32(0.55f * alpha), PanelRadius, 0, 1.0f);
        }

        void DrawPanelHeader(ImDrawList* draw, ImVec2 minimum, float width, const char* title,
            const char* rightText = nullptr, ImU32 rightColor = 0, float alpha = 1.0f)
        {
            float x = minimum.x + 10.0f;
            if (MascotTexture)
            {
                const float logoY = minimum.y + (PanelHeaderHeight - PanelLogoSize) * 0.5f;
                draw->AddImage(MascotTexture, ImVec2(x, logoY), ImVec2(x + PanelLogoSize, logoY + PanelLogoSize),
                    ImVec2(0, 0), ImVec2(1, 1), FadeColor(IM_COL32(255, 255, 255, 255), alpha));
                x += PanelLogoSize + 6.0f;
            }
            draw->AddRectFilled(ImVec2(x, minimum.y + 10.0f), ImVec2(x + 3.0f, minimum.y + PanelHeaderHeight - 10.0f),
                ImGui::GetAccentColorU32(alpha), 1.5f);
            x += 10.0f;
            ImGui::PushFont(InterSemiBold);
            const ImVec2 titleSize = ImGui::CalcTextSize(title);
            draw->AddText(ImVec2(x, minimum.y + (PanelHeaderHeight - titleSize.y) * 0.5f),
                FadeColor(IM_COL32(255, 255, 255, 255), alpha), title);
            ImGui::PopFont();
            if (rightText && rightText[0])
            {
                ImGui::PushFont(InterBold12);
                const ImVec2 rightSize = ImGui::CalcTextSize(rightText);
                draw->AddText(ImVec2(minimum.x + width - 12.0f - rightSize.x,
                    minimum.y + (PanelHeaderHeight - rightSize.y) * 0.5f + 1.0f), FadeColor(rightColor, alpha), rightText);
                ImGui::PopFont();
            }
        }

        float MeasurePanelWidth(const char* title, const char* rightText, float bodyWidth)
        {
            ImGui::PushFont(InterSemiBold);
            const float titleWidth = ImGui::CalcTextSize(title).x;
            ImGui::PopFont();
            float rightWidth = 0.0f;
            if (rightText && rightText[0])
            {
                ImGui::PushFont(InterBold12);
                rightWidth = ImGui::CalcTextSize(rightText).x;
                ImGui::PopFont();
            }
            const float headerWidth = PanelTextX + titleWidth + (rightWidth > 0.0f ? 18.0f + rightWidth : 0.0f) + 12.0f;
            return (std::max)(headerWidth, bodyWidth);
        }

        void DrawWatermark(ImDrawList* draw)
        {
            if (!g_Options.All.Watermark)
                return;
            char fps[32] = {};
            std::snprintf(fps, sizeof(fps), "%d FPS", frame.gameFps);
            ImGui::PushFont(InterSemiBold);
            const float nameWidth = ImGui::CalcTextSize("Sky External").x;
            ImGui::PopFont();
            ImGui::PushFont(InterBold12);
            const float fpsWidth = ImGui::CalcTextSize(fps).x;
            ImGui::PopFont();
            const float width = PanelTextX + nameWidth + 18.0f + fpsWidth + 12.0f;
            const ImVec2 size(width, PanelHeaderHeight);
            PanelState& state = panels.watermark;
            const ImVec2 displaySize = ImGui::GetIO().DisplaySize;
            InitializePanel(state, ImVec2(displaySize.x - width - 16.0f, 16.0f));
            DragPanel(state, size);
            const bool highlight = PanelHovered(state, size) || state.dragging;
            DrawPanelFrame(draw, state.pos, state.pos + size, highlight);
            DrawPanelHeader(draw, state.pos, width, "Sky External", fps, ImGui::GetAccentColorU32());
        }

        void DrawFeaturesList(ImDrawList* draw)
        {
            if (!g_Options.All.FeaturesList)
                return;
            struct Row { std::string label; std::string key; };
            std::vector<Row> rows;
            const auto& o = g_Options.All;
            rows.push_back({ "Menu", KeyName(g_Options.Others.MenuKey) });
            if (o.EnableAimbot)
                rows.push_back({ "Aimbot", o.AimBind > 0 ? KeyName(o.AimBind) : (o.aimType == 1 ? std::string("Toggle") : std::string("Always")) });
            if (o.enableautofire)
                rows.push_back({ "Triggerbot", o.autofireBind > 0 ? KeyName(o.autofireBind) : (o.autofiremode == 1 ? std::string("Toggle") : std::string("Always")) });
            if (o.enableRCS) rows.push_back({ "RCS", "On" });
            if (o.NoFlash) rows.push_back({ "No Flash", "On" });
            if (o.BunnyHop) rows.push_back({ "Bunny Hop", "Space" });
            if (o.JumpBug) rows.push_back({ "Jump Bug", "On" });
            if (o.EdgeJump) rows.push_back({ "Edge Jump", o.EdgeJumpKey > 0 ? KeyName(o.EdgeJumpKey) : std::string("On") });
            if (o.NadeHelper) rows.push_back({ "Grenade Helper", o.nadeAimKey > 0 ? KeyName(o.nadeAimKey) : std::string("On") });
            if (o.RevealRadar) rows.push_back({ "Reveal Radar", "On" });
            if (o.FovChanger)
            {
                char buffer[24] = {};
                std::snprintf(buffer, sizeof(buffer), "%d", std::clamp(o.FovValue, 60, 140));
                rows.push_back({ "FOV Changer", buffer });
            }
            if (o.AspectRatio)
            {
                char buffer[24] = {};
                std::snprintf(buffer, sizeof(buffer), "%.2f", std::clamp(o.AspectRatioValue, 1.0f, 3.0f));
                rows.push_back({ "Aspect Ratio", buffer });
            }
            ImGui::PushFont(InterSmall);
            float labelWidth = 0.0f, keyWidth = 0.0f;
            for (const auto& row : rows)
            {
                labelWidth = (std::max)(labelWidth, ImGui::CalcTextSize(row.label.c_str()).x);
                keyWidth = (std::max)(keyWidth, ImGui::CalcTextSize(row.key.c_str()).x);
            }
            ImGui::PopFont();
            const float bodyWidth = 14.0f + labelWidth + 24.0f + keyWidth + 14.0f;
            const float width = (std::max)(MeasurePanelWidth("FEATURES LIST", nullptr, bodyWidth), 178.0f);
            const float rowHeight = 17.0f;
            const float height = PanelHeaderHeight + 6.0f + static_cast<float>(rows.size()) * rowHeight + 8.0f;
            const ImVec2 size(width, height);
            PanelState& state = panels.features;
            InitializePanel(state, ImVec2(16.0f, 64.0f));
            DragPanel(state, size);
            const bool highlight = PanelHovered(state, size) || state.dragging;
            DrawPanelFrame(draw, state.pos, state.pos + size, highlight);
            DrawPanelHeader(draw, state.pos, width, "FEATURES LIST");
            float rowY = state.pos.y + PanelHeaderHeight + 6.0f;
            ImGui::PushFont(InterSmall);
            for (const auto& row : rows)
            {
                draw->AddText(ImVec2(state.pos.x + 14.0f, rowY), IM_COL32(210, 210, 210, 255), row.label.c_str());
                const float keyX = state.pos.x + width - 14.0f - ImGui::CalcTextSize(row.key.c_str()).x;
                draw->AddText(ImVec2(keyX, rowY), ImGui::GetAccentColorU32(0.95f), row.key.c_str());
                rowY += rowHeight;
            }
            ImGui::PopFont();
        }

        void DrawSpectatorList(ImDrawList* draw)
        {
            if (!g_Options.All.SpectatorList)
                return;
            const std::size_t visible = std::min<std::size_t>(frame.spectatorCount, 8);
            char countText[16] = {};
            std::snprintf(countText, sizeof(countText), "%zu", visible);
            const float width = (std::max)(MeasurePanelWidth("SPECTATOR LIST", countText, 200.0f), 196.0f);
            const float rowHeight = 19.0f;
            const float rowCount = static_cast<float>(visible);
            const float height = PanelHeaderHeight + 6.0f + rowCount * rowHeight + (visible > 0 ? 8.0f : 4.0f);
            const ImVec2 size(width, height);
            PanelState& state = panels.spectators;
            InitializePanel(state, ImVec2(16.0f, 252.0f));
            DragPanel(state, size);
            const bool highlight = PanelHovered(state, size) || state.dragging;
            DrawPanelFrame(draw, state.pos, state.pos + size, highlight);
            DrawPanelHeader(draw, state.pos, width, "SPECTATOR LIST", visible > 0 ? countText : nullptr,
                ImGui::GetAccentColorU32());
            float rowY = state.pos.y + PanelHeaderHeight + 6.0f;
            if (visible > 0)
            {
                ImGui::PushFont(InterSmall);
                for (std::size_t i = 0; i < visible; ++i)
                {
                    char buffer[48] = {};
                    std::snprintf(buffer, sizeof(buffer), "%.36s", frame.spectators[i].data());
                    draw->AddCircleFilled(ImVec2(state.pos.x + 16.0f, rowY + 7.0f), 2.2f, ImGui::GetAccentColorU32());
                    draw->AddText(ImVec2(state.pos.x + 24.0f, rowY), IM_COL32(225, 225, 225, 255), buffer);
                    rowY += rowHeight;
                }
                ImGui::PopFont();
            }
        }

        struct BombPanelSnapshot
        {
            bool valid = false;
            int site = 0;
            float timeLeft = 0.0f;
            bool defusing = false;
            float defuseLeft = 0.0f;
            bool localAlive = false;
            int localHealth = 0;
            float damage = 0.0f;
        };

        void DrawBombPanel(ImDrawList* draw)
        {
            static BombPanelSnapshot snapshot{};
            PanelState& state = panels.bomb;
            const bool active = g_Options.All.BombPanel && frame.bombValid && frame.bombTicking && !frame.bombDefused;
            if (active)
            {
                snapshot.valid = true;
                snapshot.site = frame.bombSite;
                snapshot.timeLeft = frame.bombTimeLeft;
                snapshot.defusing = frame.bombDefusing && frame.bombDefuseLeft > 0.0f;
                snapshot.defuseLeft = frame.bombDefuseLeft;
                snapshot.localAlive = frame.localAlive;
                snapshot.localHealth = frame.localHealth;
                snapshot.damage = frame.bombDamage;
            }
            const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.1f);
            const float target = active ? 1.0f : 0.0f;
            const float duration = active ? 0.15f : 0.22f;
            if (state.alpha < target)
                state.alpha = (std::min)(target, state.alpha + dt / duration);
            else
                state.alpha = (std::max)(target, state.alpha - dt / duration);
            if (state.alpha <= 0.001f || !snapshot.valid)
                return;
            const float alpha = state.alpha * state.alpha * (3.0f - 2.0f * state.alpha);

            char site[16] = {};
            std::snprintf(site, sizeof(site), "SITE %c", snapshot.site == 1 ? 'B' : 'A');
            const float width = (std::max)(MeasurePanelWidth("BOMB PLANTED", site, 236.0f), 240.0f);
            const bool defusing = snapshot.defusing && snapshot.defuseLeft > 0.0f;
            const float height = defusing ? 110.0f : 96.0f;
            const ImVec2 size(width, height);
            const ImVec2 display = ImGui::GetIO().DisplaySize;
            InitializePanel(state, ImVec2((display.x - width) * 0.5f, 16.0f));
            if (active)
                DragPanel(state, size);
            const bool highlight = active && (PanelHovered(state, size) || state.dragging);
            DrawPanelFrame(draw, state.pos, state.pos + size, highlight, alpha);
            DrawPanelHeader(draw, state.pos, width, "BOMB PLANTED", site, ImGui::GetAccentColorU32(), alpha);

            const int total = static_cast<int>(std::floor((std::max)(0.0f, snapshot.timeLeft)));
            const int tenths = static_cast<int>(std::floor(((std::max)(0.0f, snapshot.timeLeft) - total) * 10.0f)) % 10;
            char timer[24] = {};
            std::snprintf(timer, sizeof(timer), "%d:%02d.%d", total / 60, total % 60, tenths);
            const ImU32 timerColor = snapshot.timeLeft <= 6.0f ? IM_COL32(235, 65, 70, 255) : IM_COL32(255, 255, 255, 255);
            ImGui::PushFont(InterTimer);
            draw->AddText(ImVec2(state.pos.x + 14.0f, state.pos.y + 42.0f), FadeColor(timerColor, alpha), timer);
            ImGui::PopFont();

            if (snapshot.localAlive && snapshot.localHealth > 0)
            {
                char info[64] = {};
                const int damage = static_cast<int>(std::lround(snapshot.damage));
                const int hpAfter = std::clamp(snapshot.localHealth - damage, 0, 100);
                std::snprintf(info, sizeof(info), "Damage %d  |  HP %d -> %d", damage, snapshot.localHealth, hpAfter);
                ImGui::PushFont(InterSmall);
                draw->AddText(ImVec2(state.pos.x + 14.0f, state.pos.y + 73.0f),
                    FadeColor(IM_COL32(175, 175, 175, 255), alpha), info);
                if (defusing)
                {
                    char defuse[48] = {};
                    std::snprintf(defuse, sizeof(defuse), "Defusing %.1fs", snapshot.defuseLeft);
                    draw->AddText(ImVec2(state.pos.x + 14.0f, state.pos.y + 90.0f), ImGui::GetAccentColorU32(alpha), defuse);
                }
                ImGui::PopFont();
            }
        }
    }

    namespace
    {
        
        
        
        struct RemoteSection
        {
            std::string name;
            std::uintptr_t begin = 0;
            std::size_t length = 0;
            DWORD characteristics = 0;
        };

        struct BytePattern
        {
            std::vector<std::uint8_t> bytes;
            std::vector<std::uint8_t> masks;
            std::size_t size() const noexcept { return bytes.size(); }
        };

        BytePattern ParsePattern(const char* text)
        {
            BytePattern pattern;
            if (!text)
                return pattern;
            const char* cursor = text;
            while (*cursor)
            {
                while (*cursor == ' ' || *cursor == '\t' || *cursor == '\n')
                    ++cursor;
                if (!*cursor)
                    break;
                const char* start = cursor;
                while (*cursor && *cursor != ' ' && *cursor != '\t' && *cursor != '\n')
                    ++cursor;
                const std::size_t len = static_cast<std::size_t>(cursor - start);
                if (len == 0)
                    continue;
                if ((len == 1 && start[0] == '?') || (len == 2 && start[0] == '?' && start[1] == '?'))
                {
                    pattern.bytes.push_back(0);
                    pattern.masks.push_back(0);
                    continue;
                }
                auto hex = [](char c) -> int
                {
                    if (c >= '0' && c <= '9') return c - '0';
                    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                    return -1;
                };
                if (len < 1 || len > 2)
                    continue;
                int hi = hex(start[0]);
                int lo = len == 2 ? hex(start[1]) : -1;
                if (hi < 0 || (len == 2 && lo < 0))
                    continue;
                const std::uint8_t value = static_cast<std::uint8_t>(len == 2 ? (hi << 4) | lo : hi);
                pattern.bytes.push_back(value);
                pattern.masks.push_back(0xff);
            }
            return pattern;
        }

        bool MatchPatternAt(const std::uint8_t* data, const BytePattern& pattern) noexcept
        {
            for (std::size_t i = 0; i < pattern.bytes.size(); ++i)
                if (pattern.masks[i] && data[i] != pattern.bytes[i])
                    return false;
            return true;
        }

        bool ReadRemoteSections(const Memory& memory, std::uintptr_t moduleBase, std::vector<RemoteSection>& sections)
        {
            sections.clear();
            if (!moduleBase)
                return false;
            IMAGE_DOS_HEADER dos{};
            if (!memory.TryRead(moduleBase, dos) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0)
                return false;
            IMAGE_NT_HEADERS64 nt{};
            if (!memory.copy(moduleBase + static_cast<std::uintptr_t>(dos.e_lfanew), &nt, sizeof(nt)) ||
                nt.Signature != IMAGE_NT_SIGNATURE || nt.FileHeader.NumberOfSections == 0 ||
                nt.FileHeader.NumberOfSections > 128)
                return false;
            const std::uintptr_t sectionStart = moduleBase + static_cast<std::uintptr_t>(dos.e_lfanew) +
                sizeof(DWORD) + sizeof(IMAGE_FILE_HEADER) + nt.FileHeader.SizeOfOptionalHeader;
            std::array<IMAGE_SECTION_HEADER, 128> headers{};
            const std::size_t headerBytes = static_cast<std::size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
            if (!memory.copy(sectionStart, headers.data(), headerBytes))
                return false;
            for (std::size_t i = 0; i < nt.FileHeader.NumberOfSections; ++i)
            {
                const auto& header = headers[i];
                const std::size_t virtualSize = header.Misc.VirtualSize ? header.Misc.VirtualSize : header.SizeOfRawData;
                if (!virtualSize || !header.VirtualAddress)
                    continue;
                RemoteSection section;
                const char* nameBegin = reinterpret_cast<const char*>(header.Name);
                std::size_t nameLength = 0;
                while (nameLength < 8 && nameBegin[nameLength])
                    ++nameLength;
                section.name.assign(nameBegin, nameLength);
                section.begin = moduleBase + header.VirtualAddress;
                section.length = virtualSize;
                section.characteristics = header.Characteristics;
                sections.push_back(std::move(section));
            }
            return !sections.empty();
        }

        std::uintptr_t ScanPatternRange(const Memory& memory, std::uintptr_t begin, std::size_t length,
            const BytePattern& pattern, std::vector<std::uintptr_t>* matches = nullptr)
        {
            if (!pattern.size() || !begin || !length)
                return 0;
            constexpr std::size_t ChunkSize = 512 * 1024;
            const std::size_t overlap = pattern.size() - 1;
            std::vector<std::uint8_t> buffer(ChunkSize + overlap);
            std::uintptr_t first = 0;
            std::size_t position = 0;
            while (position < length)
            {
                const std::size_t remaining = length - position;
                const std::size_t readSize = (std::min)(remaining, ChunkSize + overlap);
                if (readSize < pattern.size())
                    break;
                if (!memory.copy(begin + position, buffer.data(), readSize))
                {
                    position += ChunkSize;
                    continue;
                }
                const std::size_t scanLimit = readSize - pattern.size() + 1;
                for (std::size_t i = 0; i < scanLimit; ++i)
                {
                    if (!MatchPatternAt(buffer.data() + i, pattern))
                        continue;
                    const std::uintptr_t address = begin + position + i;
                    if (!first)
                        first = address;
                    if (matches)
                        matches->push_back(address);
                    else
                        return address;
                }
                if (readSize <= overlap)
                    break;
                position += readSize - overlap;
            }
            return first;
        }

        std::uintptr_t FindPatternInSections(const Memory& memory, std::uintptr_t moduleBase,
            const char* patternText, DWORD requiredCharacteristics = 0, DWORD forbiddenCharacteristics = 0)
        {
            const BytePattern pattern = ParsePattern(patternText);
            if (!pattern.size())
                return 0;
            std::vector<RemoteSection> sections;
            if (!ReadRemoteSections(memory, moduleBase, sections))
                return 0;
            for (const auto& section : sections)
            {
                if ((section.characteristics & requiredCharacteristics) != requiredCharacteristics)
                    continue;
                if (forbiddenCharacteristics && (section.characteristics & forbiddenCharacteristics))
                    continue;
                if (const auto found = ScanPatternRange(memory, section.begin, section.length, pattern))
                    return found;
            }
            return 0;
        }

        std::uintptr_t FindPointerInSections(const Memory& memory, std::uintptr_t moduleBase, std::uintptr_t value,
            DWORD requiredCharacteristics)
        {
            if (!value)
                return 0;
            std::vector<RemoteSection> sections;
            if (!ReadRemoteSections(memory, moduleBase, sections))
                return 0;
            for (const auto& section : sections)
            {
                if ((section.characteristics & requiredCharacteristics) != requiredCharacteristics)
                    continue;
                if ((section.characteristics & IMAGE_SCN_MEM_EXECUTE) && !(requiredCharacteristics & IMAGE_SCN_MEM_EXECUTE))
                    continue;
                constexpr std::size_t ChunkSize = 512 * 1024;
                std::vector<std::uint8_t> buffer(ChunkSize + sizeof(std::uintptr_t));
                std::size_t position = 0;
                while (position + sizeof(std::uintptr_t) <= section.length)
                {
                    const std::size_t readSize = (std::min)(section.length - position, ChunkSize + sizeof(std::uintptr_t) - 1);
                    if (readSize < sizeof(std::uintptr_t))
                        break;
                    if (!memory.copy(section.begin + position, buffer.data(), readSize))
                    {
                        position += ChunkSize;
                        continue;
                    }
                    const std::size_t limit = readSize - sizeof(std::uintptr_t) + 1;
                    for (std::size_t i = 0; i < limit; i += sizeof(std::uintptr_t))
                    {
                        std::uintptr_t candidate = 0;
                        std::memcpy(&candidate, buffer.data() + i, sizeof(candidate));
                        if (candidate == value)
                            return section.begin + position + i;
                    }
                    if (limit <= sizeof(std::uintptr_t))
                        break;
                    position += readSize - (sizeof(std::uintptr_t) - 1);
                    while (position % sizeof(std::uintptr_t))
                        --position;
                }
            }
            return 0;
        }

        
        
        
        struct ConvarRegistry
        {
            bool attempted = false;
            bool ready = false;
            DWORD processId = 0;
            ULONGLONG lastAttempt = 0;
            std::unordered_map<std::string, std::uintptr_t> variables;
        };

        ConvarRegistry g_convarRegistry;

        bool IsValidCvarName(std::string_view name) noexcept
        {
            if (name.size() < 2 || name.size() >= 127)
                return false;
            for (const char c : name)
            {
                if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
                    return false;
            }
            return true;
        }

        std::uintptr_t FindCCvarObject(const Memory& memory)
        {
            const std::uintptr_t tierBase = memory.GetModuleAddress("tier0.dll");
            if (!tierBase)
                return 0;
            std::vector<RemoteSection> sections;
            if (!ReadRemoteSections(memory, tierBase, sections))
                return 0;

            constexpr char classDecorated[] = ".?AVCCvar@@";
            std::uintptr_t nameString = 0;
            for (const auto& section : sections)
            {
                if ((section.characteristics & IMAGE_SCN_CNT_INITIALIZED_DATA) == 0 ||
                    (section.characteristics & IMAGE_SCN_MEM_READ) == 0)
                    continue;
                constexpr std::size_t ChunkSize = 512 * 1024;
                std::vector<std::uint8_t> buffer(ChunkSize + sizeof(classDecorated));
                std::size_t position = 0;
                while (position + sizeof(classDecorated) <= section.length + sizeof(classDecorated) && position < section.length)
                {
                    const std::size_t remaining = section.length - position;
                    const std::size_t readSize = (std::min)(remaining, ChunkSize + sizeof(classDecorated) - 1);
                    if (readSize < sizeof(classDecorated))
                        break;
                    if (!memory.copy(section.begin + position, buffer.data(), readSize))
                    {
                        position += ChunkSize;
                        continue;
                    }
                    for (std::size_t i = 0; i + sizeof(classDecorated) <= readSize; ++i)
                    {
                        if (buffer[i] == '.' && std::memcmp(buffer.data() + i, classDecorated, sizeof(classDecorated)) == 0)
                        {
                            nameString = section.begin + position + i;
                            break;
                        }
                    }
                    if (nameString)
                        break;
                    if (readSize <= sizeof(classDecorated))
                        break;
                    position += readSize - (sizeof(classDecorated) - 1);
                }
                if (nameString)
                    break;
            }
            if (!nameString)
                return 0;
            const std::uintptr_t typeDescriptor = nameString - 0x10;
            const std::uint32_t descriptorRva = static_cast<std::uint32_t>(typeDescriptor - tierBase);

            std::uintptr_t completeLocator = 0;
            for (const auto& section : sections)
            {
                if (section.name != ".rdata")
                    continue;
                constexpr std::size_t ChunkSize = 1024 * 1024;
                std::vector<std::uint8_t> buffer(ChunkSize + 0x20);
                std::size_t position = 0;
                while (position + 0x18 <= section.length)
                {
                    const std::size_t readSize = (std::min)(section.length - position, ChunkSize + 0x18);
                    if (readSize < 0x18)
                        break;
                    if (!memory.copy(section.begin + position, buffer.data(), readSize))
                    {
                        position += ChunkSize;
                        continue;
                    }
                    const std::size_t limit = readSize - 0x18 + 1;
                    for (std::size_t offset = 0; offset < limit; offset += 8)
                    {
                        std::uint32_t signature = 0, subobjectOffset = 0, candidate = 0;
                        std::memcpy(&signature, buffer.data() + offset, 4);
                        std::memcpy(&subobjectOffset, buffer.data() + offset + 4, 4);
                        std::memcpy(&candidate, buffer.data() + offset + 0x0c, 4);
                        if (signature == 1 && subobjectOffset == 0 && candidate == descriptorRva)
                        {
                            completeLocator = section.begin + position + offset;
                            break;
                        }
                    }
                    if (completeLocator)
                        break;
                    if (limit <= 8)
                        break;
                    position += ((readSize - 0x17) / 8) * 8;
                }
                if (completeLocator)
                    break;
            }
            if (!completeLocator)
                return 0;
            const std::uintptr_t reference = FindPointerInSections(memory, tierBase, completeLocator, IMAGE_SCN_MEM_READ);
            if (!reference)
                return 0;
            const std::uintptr_t vtable = reference + sizeof(std::uintptr_t);
            return FindPointerInSections(memory, tierBase, vtable, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE);
        }

        void EnsureConvarRegistry(const Memory& memory)
        {
            if (!memory.IsValid())
                return;
            const DWORD pid = memory.GetProcessId();
            if (g_convarRegistry.processId != pid)
            {
                g_convarRegistry = {};
                g_convarRegistry.processId = pid;
            }
            const ULONGLONG now = GetTickCount64();
            if (g_convarRegistry.ready)
                return;
            if (g_convarRegistry.attempted && now - g_convarRegistry.lastAttempt < 12000)
                return;
            g_convarRegistry.attempted = true;
            g_convarRegistry.lastAttempt = now;

            const std::uintptr_t cvar = FindCCvarObject(memory);
            if (!cvar)
                return;
            static constexpr std::uintptr_t headOffsets[] = { 0x48, 0x40, 0x50, 0x58, 0x60, 0x68 };
            constexpr std::size_t NodesPerChunk = 4096;
            constexpr std::size_t NodeStride = 16;
            constexpr std::size_t MaxChunks = 8;
            std::vector<std::uint8_t> buffer(NodesPerChunk * NodeStride);
            for (const std::uintptr_t headOffset : headOffsets)
            {
                std::uintptr_t base = 0;
                if (!memory.TryRead(cvar + headOffset, base) || base < 0x10000)
                    continue;
                std::unordered_map<std::string, std::uintptr_t> variables;
                bool hasCrosshair = false;
                for (std::size_t chunk = 0; chunk < MaxChunks; ++chunk)
                {
                    if (!memory.copy(base + chunk * buffer.size(), buffer.data(), buffer.size()))
                        break;
                    for (std::size_t node = 0; node < NodesPerChunk; ++node)
                    {
                        std::uintptr_t convar = 0;
                        std::memcpy(&convar, buffer.data() + node * NodeStride, sizeof(convar));
                        if (convar < 0x10000 || convar > 0x00007fffffffffffULL)
                            continue;
                        std::uintptr_t nameAddress = 0;
                        if (!memory.TryRead(convar, nameAddress) || nameAddress < 0x10000 || nameAddress > 0x00007fffffffffffULL)
                            continue;
                        std::array<char, 128> name{};
                        if (!memory.copy(nameAddress, name.data(), name.size() - 1))
                            continue;
                        const std::string_view text{ name.data() };
                        if (!IsValidCvarName(text))
                            continue;
                        if (text.rfind("cl_crosshair", 0) == 0)
                            hasCrosshair = true;
                        variables.try_emplace(std::string(text), convar);
                    }
                }
                if (variables.size() >= 200 && hasCrosshair)
                {
                    g_convarRegistry.variables = std::move(variables);
                    g_convarRegistry.ready = true;
                    return;
                }
            }
        }

        bool ReadConvarNumber(const Memory& memory, const char* name, float& value)
        {
            value = 0.0f;
            if (!g_convarRegistry.ready || !name)
                return false;
            const auto found = g_convarRegistry.variables.find(name);
            if (found == g_convarRegistry.variables.end())
                return false;
            std::array<std::uint8_t, 0x5c> data{};
            if (!memory.copy(found->second, data.data(), data.size()))
                return false;
            std::uint32_t type = 0;
            std::memcpy(&type, data.data() + 0x28, sizeof(type));
            if (type == 7)
            {
                float raw = 0.0f;
                std::memcpy(&raw, data.data() + 0x58, sizeof(raw));
                if (!std::isfinite(raw))
                    return false;
                value = raw;
                return true;
            }
            if (type == 3)
            {
                std::int32_t raw = 0;
                std::memcpy(&raw, data.data() + 0x58, sizeof(raw));
                value = static_cast<float>(raw);
                return true;
            }
            if (type == 0)
            {
                value = data[0x58] ? 1.0f : 0.0f;
                return true;
            }
            return false;
        }

        struct CrosshairSettings
        {
            bool loaded = false;
            bool convarReady = false;
            int style = 4;          
            int length = 2;
            int thickness = 2;
            int gap = 1;
            int screenHeight = 1080;
            int red = 0, green = 255, blue = 57, alpha = 255;
            int outlineMode = 0;    
            int outlineRed = 0, outlineGreen = 0, outlineBlue = 0, outlineAlpha = 255;
            bool tStyle = false;
            bool dot = false;
            int sniperWidth = 1;
        };

        CrosshairSettings g_crosshair;
        ULONGLONG g_crosshairRefresh = 0;

        void RefreshCrosshairSettings(const Memory& memory)
        {
            const ULONGLONG now = GetTickCount64();
            if (g_crosshair.loaded && now - g_crosshairRefresh < 350)
                return;
            g_crosshairRefresh = now;
            EnsureConvarRegistry(memory);
            if (!g_convarRegistry.ready)
                return;

            auto readInt = [&](const char* name, int& out) -> bool
            {
                float value = 0.0f;
                if (!ReadConvarNumber(memory, name, value) || !std::isfinite(value))
                    return false;
                out = static_cast<int>(std::lround(value));
                return true;
            };

            int value = 0;
            float legacy = 0.0f;
            CrosshairSettings next{};
            next.loaded = true;
            next.convarReady = true;

            if (readInt("cl_crosshairstyle", value))
                next.style = std::clamp(value, 0, 9);
            if (readInt("cl_crosshair_length", value))
                next.length = std::clamp(value, 0, 255);
            else if (ReadConvarNumber(memory, "cl_crosshairsize", legacy))
                next.length = std::clamp(static_cast<int>(std::lround(legacy)), 0, 255);
            if (readInt("cl_crosshair_thickness", value))
                next.thickness = std::clamp(value, 0, 32);
            else if (ReadConvarNumber(memory, "cl_crosshairthickness", legacy))
                next.thickness = std::clamp(static_cast<int>(std::lround(legacy)), 0, 32);
            if (readInt("cl_crosshair_gap", value))
                next.gap = std::clamp(value, -3840, 3840);
            else if (ReadConvarNumber(memory, "cl_crosshairgap", legacy))
                next.gap = std::clamp(static_cast<int>(std::lround(legacy)), -3840, 3840);
            if (readInt("cl_crosshair_screen_height", value) && value > 0)
                next.screenHeight = std::clamp(value, 240, 4320);

            bool haveRgb = false;
            if (readInt("cl_crosshaircolor_r", value)) { next.red = std::clamp(value, 0, 255); haveRgb = true; }
            if (readInt("cl_crosshaircolor_g", value)) { next.green = std::clamp(value, 0, 255); haveRgb = true; }
            if (readInt("cl_crosshaircolor_b", value)) { next.blue = std::clamp(value, 0, 255); haveRgb = true; }
            if (!haveRgb && readInt("cl_crosshaircolor", value))
            {
                switch (value)
                {
                case 0: next.red = 50; next.green = 250; next.blue = 50; break;
                case 1: next.red = 250; next.green = 250; next.blue = 50; break;
                case 2: next.red = 50; next.green = 50; next.blue = 250; break;
                case 3: next.red = 50; next.green = 250; next.blue = 250; break;
                case 5: next.red = 250; next.green = 250; next.blue = 250; break;
                default: break;
                }
            }
            if (readInt("cl_crosshaircolor_a", value))
                next.alpha = std::clamp(value, 0, 255);
            else if (readInt("cl_crosshairalpha", value))
                next.alpha = std::clamp(value, 0, 255);

            if (readInt("cl_crosshair_drawoutline", value))
                next.outlineMode = std::clamp(value, 0, 2);
            else if (readInt("cl_crosshairdrawoutline", value))
                next.outlineMode = value > 0 ? 1 : 0;
            if (readInt("cl_crosshairoutline_r", value)) next.outlineRed = std::clamp(value, 0, 255);
            if (readInt("cl_crosshairoutline_g", value)) next.outlineGreen = std::clamp(value, 0, 255);
            if (readInt("cl_crosshairoutline_b", value)) next.outlineBlue = std::clamp(value, 0, 255);
            if (readInt("cl_crosshairoutline_a", value)) next.outlineAlpha = std::clamp(value, 0, 255);

            if (readInt("cl_crosshair_t", value))
                next.tStyle = value != 0;
            if (readInt("cl_crosshairdot", value))
                next.dot = value != 0;
            if (readInt("cl_crosshair_sniper_width", value))
                next.sniperWidth = std::clamp(value, 1, 32);

            g_crosshair = next;
        }

        bool IsSniperWeapon(std::uint16_t item) noexcept
        {
            return item == 9 || item == 11 || item == 38 || item == 40 || item == 8 || item == 39;
        }

        void DrawScopeCrosshair(ImDrawList* draw, const ImVec2& display)
        {
            if (!g_Options.All.CrosshairOnScope || !frame.valid || !frame.localAlive)
                return;
            if (!frame.scoped && !IsSniperWeapon(frame.localWeapon))
                return;
            if (!g_crosshair.loaded)
            {
                
                g_crosshair.style = 4;
                g_crosshair.length = 5;
                g_crosshair.thickness = 1;
                g_crosshair.gap = 0;
                g_crosshair.screenHeight = 1080;
                g_crosshair.red = 0;
                g_crosshair.green = 255;
                g_crosshair.blue = 57;
                g_crosshair.alpha = 255;
                g_crosshair.outlineMode = 1;
                g_crosshair.outlineRed = 0;
                g_crosshair.outlineGreen = 0;
                g_crosshair.outlineBlue = 0;
                g_crosshair.outlineAlpha = 255;
                g_crosshair.tStyle = false;
                g_crosshair.dot = false;
                g_crosshair.sniperWidth = 1;
                g_crosshair.loaded = true;
            }
            const int alpha = std::clamp(g_crosshair.alpha, 0, 255);
            if (alpha <= 0)
                return;
            const ImU32 color = IM_COL32(g_crosshair.red, g_crosshair.green, g_crosshair.blue, alpha);
            const int outlineAlpha = g_crosshair.outlineMode > 0 ? std::clamp(g_crosshair.outlineAlpha, 0, 255) : 0;
            const ImU32 outlineColor = IM_COL32(g_crosshair.outlineRed, g_crosshair.outlineGreen,
                g_crosshair.outlineBlue, outlineAlpha);

            const float scale = std::clamp(display.y / static_cast<float>((std::max)(1, g_crosshair.screenHeight)), 0.5f, 4.0f);
            int thickness = (std::max)(1, static_cast<int>(std::lround(g_crosshair.thickness * scale)));
            if (frame.scoped && g_crosshair.sniperWidth > 1)
                thickness = (std::max)(thickness, static_cast<int>(std::lround(g_crosshair.sniperWidth * scale)));
            const int length = (std::max)(0, static_cast<int>(std::lround(g_crosshair.length * scale)));
            int gap = static_cast<int>(std::lround(g_crosshair.gap * scale));
            if (g_crosshair.style != 2)
                gap = (std::max)(0, gap);
            const int outlineWidth = outlineAlpha > 0 ? (std::max)(1, static_cast<int>(std::lround(scale))) : 0;

            const int centerX = static_cast<int>(display.x * 0.5f);
            const int centerY = static_cast<int>(display.y * 0.5f);

            auto bar = [&](int x0, int y0, int x1, int y1)
            {
                if (x1 <= x0 || y1 <= y0)
                    return;
                if (outlineWidth > 0)
                {
                    const bool half = g_crosshair.outlineMode == 2;
                    const int left = half ? x0 : x0 - outlineWidth;
                    const int top = half ? y0 : y0 - outlineWidth;
                    const int right = x1 + outlineWidth;
                    const int bottom = y1 + outlineWidth;
                    draw->AddRectFilled(ImVec2(static_cast<float>(left), static_cast<float>(top)),
                        ImVec2(static_cast<float>(right), static_cast<float>(bottom)), outlineColor);
                }
                draw->AddRectFilled(ImVec2(static_cast<float>(x0), static_cast<float>(y0)),
                    ImVec2(static_cast<float>(x1), static_cast<float>(y1)), color);
            };

            const int half = thickness / 2;
            const int leftEdge = centerX - half;
            const int topEdge = centerY - half;

            auto drawCross = [&]()
            {
                if (length > 0)
                {
                    bar(centerX - gap - length, topEdge, centerX - gap, topEdge + thickness);
                    bar(centerX + gap, topEdge, centerX + gap + length, topEdge + thickness);
                    bar(leftEdge, centerY + gap, leftEdge + thickness, centerY + gap + length);
                    if (!g_crosshair.tStyle)
                        bar(leftEdge, centerY - gap - length, leftEdge + thickness, centerY - gap);
                }
                if (g_crosshair.dot)
                    bar(leftEdge, topEdge, leftEdge + thickness, topEdge + thickness);
            };

            switch (g_crosshair.style)
            {
            case 6: 
                bar(leftEdge, topEdge, leftEdge + thickness, topEdge + thickness);
                break;
            case 3:
            case 1: 
            {
                const float radius = static_cast<float>((std::max)(gap + thickness, 4));
                if (outlineWidth > 0)
                    draw->AddCircle(ImVec2(static_cast<float>(centerX), static_cast<float>(centerY)),
                        radius + outlineWidth, outlineColor, 48, static_cast<float>(thickness + outlineWidth * 2));
                draw->AddCircle(ImVec2(static_cast<float>(centerX), static_cast<float>(centerY)),
                    radius, color, 48, static_cast<float>(thickness));
                if (g_crosshair.dot)
                    bar(leftEdge, topEdge, leftEdge + thickness, topEdge + thickness);
                break;
            }
            case 7:
            case 9: 
            {
                if (length > 0)
                {
                    const float offset = static_cast<float>((std::max)((std::min)(gap, 1), 1));
                    const float reach = offset + static_cast<float>(length);
                    const float thicknessF = static_cast<float>(thickness);
                    auto diagonal = [&](float sx, float sy)
                    {
                        const ImVec2 a(static_cast<float>(centerX) + sx * offset * 0.7071f,
                            static_cast<float>(centerY) + sy * offset * 0.7071f);
                        const ImVec2 b(static_cast<float>(centerX) + sx * reach * 0.7071f,
                            static_cast<float>(centerY) + sy * reach * 0.7071f);
                        if (outlineWidth > 0)
                            draw->AddLine(a, b, outlineColor, thicknessF + outlineWidth * 2.0f);
                        draw->AddLine(a, b, color, thicknessF);
                    };
                    diagonal(1, 1);
                    diagonal(1, -1);
                    diagonal(-1, 1);
                    diagonal(-1, -1);
                }
                if (g_crosshair.dot)
                    bar(leftEdge, topEdge, leftEdge + thickness, topEdge + thickness);
                break;
            }
            case 8: 
            {
                const float radius = static_cast<float>((std::max)(gap, 1));
                const float thicknessF = static_cast<float>(thickness);
                if (outlineWidth > 0)
                    draw->AddRect(ImVec2(static_cast<float>(centerX) - radius - outlineWidth * 0.5f,
                        static_cast<float>(centerY) - radius - outlineWidth * 0.5f),
                        ImVec2(static_cast<float>(centerX) + radius + outlineWidth * 0.5f,
                            static_cast<float>(centerY) + radius + outlineWidth * 0.5f),
                        outlineColor, 0.0f, 0, thicknessF + outlineWidth * 2.0f);
                draw->AddRect(ImVec2(static_cast<float>(centerX) - radius, static_cast<float>(centerY) - radius),
                    ImVec2(static_cast<float>(centerX) + radius, static_cast<float>(centerY) + radius),
                    color, 0.0f, 0, thicknessF);
                if (g_crosshair.dot)
                    bar(leftEdge, topEdge, leftEdge + thickness, topEdge + thickness);
                break;
            }
            default: 
                drawCross();
                break;
            }
        }

        
        
        
        constexpr std::uintptr_t kTraceMaskPlayerVisible = 0x1C1043ULL;
        constexpr std::uintptr_t kTraceLayer = 4;
        constexpr std::uintptr_t kTraceFilterSkipCollision = 15;
        constexpr const char* kTraceShapePattern = "48 89 54 24 ?? 48 89 4C 24 ?? 55 53 56 57 41 54 41 56 41 57 48 8D AC 24 ?? ?? ?? ?? B8";
        constexpr const char* kTraceShapeLegacyPattern = "48 89 5C 24 ?? 48 89 4C 24 ?? 55 57";
        constexpr const char* kInitTraceFilterPattern = "48 89 5C 24 ?? 48 89 74 24 ?? 57 48 83 EC ?? 0F B6 41 ?? 33 FF 24";
        constexpr const char* kGameTraceManagerPattern = "4C 8B 2D ?? ?? ?? ?? 24";

        
        const std::uint8_t kTraceStubBytes[] = {
            0x4C, 0x8B, 0xD9, 0x48, 0x83, 0xEC, 0x38, 0x49, 0x8B, 0x03, 0x49, 0x8B, 0x53, 0x10, 0x4D, 0x8B,
            0x43, 0x18, 0x4D, 0x8B, 0x4B, 0x20, 0x4D, 0x8B, 0x53, 0x28, 0x4C, 0x89, 0x54, 0x24, 0x20, 0x4D,
            0x8B, 0x53, 0x30, 0x4C, 0x89, 0x54, 0x24, 0x28, 0x49, 0x8B, 0x4B, 0x08, 0xFF, 0xD0, 0x48, 0x83,
            0xC4, 0x38, 0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3
        };
        const std::uint8_t kInitStubBytes[] = {
            0x4C, 0x8B, 0xD9, 0x48, 0x83, 0xEC, 0x38, 0x49, 0x8B, 0x03, 0x49, 0x8B, 0x4B, 0x08, 0x49, 0x8B,
            0x53, 0x10, 0x4D, 0x8B, 0x43, 0x18, 0x4D, 0x8B, 0x4B, 0x20, 0x4D, 0x8B, 0x53, 0x28, 0x4C, 0x89,
            0x54, 0x24, 0x20, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x38, 0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3
        };

        struct TraceRemoteState
        {
            bool attempted = false;
            bool available = false;
            bool filterReady = false;
            DWORD processId = 0;
            ULONGLONG lastAttempt = 0;
            std::uintptr_t fnTraceShape = 0;
            std::uintptr_t fnInitFilter = 0;
            std::uintptr_t gameTraceManager = 0;
            std::uintptr_t filterLocalPawn = 0;
            std::uintptr_t remoteBase = 0;
            std::uintptr_t stubTrace = 0;
            std::uintptr_t stubInit = 0;
            std::uintptr_t ctxTrace = 0;
            std::uintptr_t ctxInit = 0;
            std::uintptr_t ray = 0;
            std::uintptr_t start = 0;
            std::uintptr_t end = 0;
            std::uintptr_t filter = 0;
            std::uintptr_t trace = 0;
        };

        TraceRemoteState g_traceRemote;

        bool WriteRemoteBytes(const Memory& memory, std::uintptr_t address, const void* data, std::size_t size)
        {
            if (!address || !data || !size)
                return false;
            SIZE_T written = 0;
            return WriteProcessMemory(memory.NativeHandle(), reinterpret_cast<LPVOID>(address), data, size, &written) &&
                written == size;
        }

        bool RunRemoteThread(const Memory& memory, std::uintptr_t startAddress, std::uintptr_t parameter, DWORD timeoutMs)
        {
            if (!startAddress)
                return false;
            HANDLE thread = CreateRemoteThread(memory.NativeHandle(), nullptr, 0,
                reinterpret_cast<LPTHREAD_START_ROUTINE>(startAddress), reinterpret_cast<LPVOID>(parameter), 0, nullptr);
            if (!thread)
                return false;
            const DWORD wait = WaitForSingleObject(thread, timeoutMs);
            DWORD exitCode = 1;
            if (wait == WAIT_OBJECT_0)
                GetExitCodeThread(thread, &exitCode);
            CloseHandle(thread);
            return wait == WAIT_OBJECT_0 && exitCode != 0;
        }

        void ShutdownTraceRemote()
        {
            if (g_traceRemote.remoteBase)
            {
                const HANDLE handle = OpenProcess(PROCESS_VM_OPERATION, FALSE, g_traceRemote.processId);
                if (handle)
                {
                    VirtualFreeEx(handle, reinterpret_cast<LPVOID>(g_traceRemote.remoteBase), 0, MEM_RELEASE);
                    CloseHandle(handle);
                }
            }
            g_traceRemote = {};
        }

        bool InitializeTraceRemote(const Memory& memory)
        {
            if (!memory.IsValid())
                return false;
            const DWORD pid = memory.GetProcessId();
            if (g_traceRemote.processId != pid)
            {
                if (g_traceRemote.remoteBase)
                    ShutdownTraceRemote();
                g_traceRemote = {};
                g_traceRemote.processId = pid;
            }
            if (g_traceRemote.available)
                return true;
            const ULONGLONG now = GetTickCount64();
            if (g_traceRemote.attempted && now - g_traceRemote.lastAttempt < 10000)
                return false;
            g_traceRemote.attempted = true;
            g_traceRemote.lastAttempt = now;

            const std::uintptr_t clientBase = memory.GetModuleAddress("client.dll");
            if (!clientBase)
                return false;
            g_traceRemote.fnTraceShape = FindPatternInSections(memory, clientBase, kTraceShapePattern, IMAGE_SCN_MEM_EXECUTE);
            if (!g_traceRemote.fnTraceShape)
                g_traceRemote.fnTraceShape = FindPatternInSections(memory, clientBase, kTraceShapeLegacyPattern, IMAGE_SCN_MEM_EXECUTE);
            g_traceRemote.fnInitFilter = FindPatternInSections(memory, clientBase, kInitTraceFilterPattern, IMAGE_SCN_MEM_EXECUTE);
            if (!g_traceRemote.fnTraceShape || !g_traceRemote.fnInitFilter)
                return false;

            const std::uintptr_t managerRef = FindPatternInSections(memory, clientBase, kGameTraceManagerPattern, IMAGE_SCN_MEM_EXECUTE);
            if (!managerRef)
                return false;
            std::int32_t displacement = 0;
            if (!memory.TryRead<std::int32_t>(managerRef + 3, displacement))
                return false;
            const std::uintptr_t managerGlobal = managerRef + 7 + static_cast<std::intptr_t>(displacement);
            if (!memory.TryRead<std::uintptr_t>(managerGlobal, g_traceRemote.gameTraceManager) ||
                g_traceRemote.gameTraceManager < 0x10000)
                return false;

            constexpr std::size_t BlockSize = 0x1000;
            void* remote = VirtualAllocEx(memory.NativeHandle(), nullptr, BlockSize, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (!remote)
                return false;
            g_traceRemote.remoteBase = reinterpret_cast<std::uintptr_t>(remote);
            std::vector<std::uint8_t> zeros(BlockSize, 0);
            if (!WriteRemoteBytes(memory, g_traceRemote.remoteBase, zeros.data(), zeros.size()))
            {
                ShutdownTraceRemote();
                return false;
            }
            g_traceRemote.stubTrace = g_traceRemote.remoteBase + 0x000;
            g_traceRemote.stubInit = g_traceRemote.remoteBase + 0x080;
            g_traceRemote.ctxTrace = g_traceRemote.remoteBase + 0x100;
            g_traceRemote.ctxInit = g_traceRemote.remoteBase + 0x180;
            g_traceRemote.ray = g_traceRemote.remoteBase + 0x200;
            g_traceRemote.start = g_traceRemote.remoteBase + 0x280;
            g_traceRemote.end = g_traceRemote.remoteBase + 0x290;
            g_traceRemote.filter = g_traceRemote.remoteBase + 0x2C0;
            g_traceRemote.trace = g_traceRemote.remoteBase + 0x340;
            if (!WriteRemoteBytes(memory, g_traceRemote.stubTrace, kTraceStubBytes, sizeof(kTraceStubBytes)) ||
                !WriteRemoteBytes(memory, g_traceRemote.stubInit, kInitStubBytes, sizeof(kInitStubBytes)))
            {
                ShutdownTraceRemote();
                return false;
            }
            g_traceRemote.available = true;
            return true;
        }

        bool EnsureTraceFilter(const Memory& memory, std::uintptr_t localPawn)
        {
            if (!InitializeTraceRemote(memory))
                return false;
            if (g_traceRemote.filterReady && g_traceRemote.filterLocalPawn == localPawn)
                return true;
            struct InitContext
            {
                std::uintptr_t fn;
                std::uintptr_t filter;
                std::uintptr_t skipPawn;
                std::uintptr_t mask;
                std::uintptr_t layer;
                std::uintptr_t fifth;
            };
            InitContext ctx{};
            ctx.fn = g_traceRemote.fnInitFilter;
            ctx.filter = g_traceRemote.filter;
            ctx.skipPawn = localPawn;
            ctx.mask = kTraceMaskPlayerVisible;
            ctx.layer = kTraceLayer;
            ctx.fifth = kTraceFilterSkipCollision;
            std::array<std::uint8_t, 0x60> zero{};
            if (!WriteRemoteBytes(memory, g_traceRemote.filter, zero.data(), zero.size()) ||
                !WriteRemoteBytes(memory, g_traceRemote.ctxInit, &ctx, sizeof(ctx)))
                return false;
            if (!RunRemoteThread(memory, g_traceRemote.stubInit, g_traceRemote.ctxInit, 600))
                return false;
            g_traceRemote.filterReady = true;
            g_traceRemote.filterLocalPawn = localPawn;
            return true;
        }

        enum class TraceOutcome
        {
            Unavailable = 0,
            Visible,
            Blocked
        };

        TraceOutcome TracePlayerRaw(const Memory& memory, std::uintptr_t localPawn, std::uintptr_t targetPawn,
            const Vector3& from, const Vector3& to)
        {
            if (!localPawn || !targetPawn)
                return TraceOutcome::Unavailable;
            if (!EnsureTraceFilter(memory, localPawn))
                return TraceOutcome::Unavailable;
            struct TraceContext
            {
                std::uintptr_t fn;
                std::uintptr_t manager;
                std::uintptr_t ray;
                std::uintptr_t start;
                std::uintptr_t end;
                std::uintptr_t filter;
                std::uintptr_t trace;
            };
            TraceContext ctx{};
            ctx.fn = g_traceRemote.fnTraceShape;
            ctx.manager = g_traceRemote.gameTraceManager;
            ctx.ray = g_traceRemote.ray;
            ctx.start = g_traceRemote.start;
            ctx.end = g_traceRemote.end;
            ctx.filter = g_traceRemote.filter;
            ctx.trace = g_traceRemote.trace;
            const float startPos[3] = { from.x, from.y, from.z };
            const float endPos[3] = { to.x, to.y, to.z };
            std::array<std::uint8_t, 0x120> zeroTrace{};
            std::array<std::uint8_t, 0x40> zeroRay{};
            if (!WriteRemoteBytes(memory, g_traceRemote.ray, zeroRay.data(), zeroRay.size()) ||
                !WriteRemoteBytes(memory, g_traceRemote.start, startPos, sizeof(startPos)) ||
                !WriteRemoteBytes(memory, g_traceRemote.end, endPos, sizeof(endPos)) ||
                !WriteRemoteBytes(memory, g_traceRemote.trace, zeroTrace.data(), zeroTrace.size()) ||
                !WriteRemoteBytes(memory, g_traceRemote.ctxTrace, &ctx, sizeof(ctx)))
                return TraceOutcome::Unavailable;
            if (!RunRemoteThread(memory, g_traceRemote.stubTrace, g_traceRemote.ctxTrace, 200))
                return TraceOutcome::Unavailable;
            std::uintptr_t hitEntity = 0;
            float fraction = 0.0f;
            if (!memory.TryRead<std::uintptr_t>(g_traceRemote.trace + 0x8, hitEntity) ||
                !memory.TryRead<float>(g_traceRemote.trace + 0xAC, fraction))
                return TraceOutcome::Unavailable;
            if (hitEntity == targetPawn || fraction >= 0.999f)
                return TraceOutcome::Visible;
            return TraceOutcome::Blocked;
        }

        bool TraceWorldRaw(const Memory& memory, std::uintptr_t localPawn, const Vector3& from, const Vector3& to, bool& hit)
        {
            hit = false;
            if (!localPawn || !EnsureTraceFilter(memory, localPawn))
                return false;
            struct TraceContext
            {
                std::uintptr_t fn;
                std::uintptr_t manager;
                std::uintptr_t ray;
                std::uintptr_t start;
                std::uintptr_t end;
                std::uintptr_t filter;
                std::uintptr_t trace;
            };
            TraceContext ctx{};
            ctx.fn = g_traceRemote.fnTraceShape;
            ctx.manager = g_traceRemote.gameTraceManager;
            ctx.ray = g_traceRemote.ray;
            ctx.start = g_traceRemote.start;
            ctx.end = g_traceRemote.end;
            ctx.filter = g_traceRemote.filter;
            ctx.trace = g_traceRemote.trace;
            const float startPos[3] = { from.x, from.y, from.z };
            const float endPos[3] = { to.x, to.y, to.z };
            std::array<std::uint8_t, 0x120> zeroTrace{};
            std::array<std::uint8_t, 0x40> zeroRay{};
            if (!WriteRemoteBytes(memory, g_traceRemote.ray, zeroRay.data(), zeroRay.size()) ||
                !WriteRemoteBytes(memory, g_traceRemote.start, startPos, sizeof(startPos)) ||
                !WriteRemoteBytes(memory, g_traceRemote.end, endPos, sizeof(endPos)) ||
                !WriteRemoteBytes(memory, g_traceRemote.trace, zeroTrace.data(), zeroTrace.size()) ||
                !WriteRemoteBytes(memory, g_traceRemote.ctxTrace, &ctx, sizeof(ctx)))
                return false;
            if (!RunRemoteThread(memory, g_traceRemote.stubTrace, g_traceRemote.ctxTrace, 200))
                return false;
            std::uintptr_t hitEntity = 0;
            float fraction = 1.0f;
            if (!memory.TryRead<std::uintptr_t>(g_traceRemote.trace + 0x8, hitEntity) ||
                !memory.TryRead<float>(g_traceRemote.trace + 0xAC, fraction))
                return false;
            hit = hitEntity >= LowestUserAddress && fraction < 0.999f;
            return true;
        }

        struct VisibilityCacheEntry
        {
            std::uintptr_t localPawn = 0;
            ULONGLONG timestamp = 0;
            bool visible = false;
        };

        std::unordered_map<std::uintptr_t, VisibilityCacheEntry> g_visibilityCache;

        void ResetRemoteHelpers() noexcept
        {
            std::unordered_map<std::uintptr_t, VisibilityCacheEntry>().swap(g_visibilityCache);
            ShutdownTraceRemote();
            g_convarRegistry = {};
            g_crosshair = {};
            g_crosshairRefresh = 0;
        }
    }

    bool IsPlayerVisible(const Memory& memory, std::uintptr_t targetPawn, const Vector3& point) noexcept
    {
        if (!frame.valid || !frame.localPawn || !targetPawn)
            return false;
        const ULONGLONG now = GetTickCount64();
        const auto cached = g_visibilityCache.find(targetPawn);
        if (cached != g_visibilityCache.end() && cached->second.localPawn == frame.localPawn &&
            now - cached->second.timestamp < 90)
            return cached->second.visible;
        TraceOutcome outcome = TraceOutcome::Unavailable;
        if (frame.eye.x != 0.0f || frame.eye.y != 0.0f || frame.eye.z != 0.0f)
            outcome = TracePlayerRaw(memory, frame.localPawn, targetPawn, frame.eye, point);
        bool visible = false;
        if (outcome == TraceOutcome::Visible)
            visible = true;
        else if (outcome == TraceOutcome::Blocked)
            visible = false;
        else
        {
            
            const PlayerSample* sample = nullptr;
            for (std::size_t i = 0; i < frame.count; ++i)
                if (frame.players[i].pawn == targetPawn)
                {
                    sample = &frame.players[i];
                    break;
                }
            if (!sample)
                return false;
            visible = sample->teammate || !sample->spottedKnown || sample->spotted;
        }
        g_visibilityCache[targetPawn] = { frame.localPawn, now, visible };
        return visible;
    }

    bool TraceWorldRay(const Memory& memory, const Vector3& from, const Vector3& to, bool& hit) noexcept
    {
        if (!frame.valid || !frame.localPawn)
            return false;
        return TraceWorldRaw(memory, frame.localPawn, from, to, hit);
    }

    bool Finite(const Vector3& value) noexcept
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z) &&
            std::abs(value.x) < 1000000 && std::abs(value.y) < 1000000 && std::abs(value.z) < 1000000;
    }

    bool Project(const Vector3& world, ImVec2& screen) noexcept
    {
        if (!frame.valid || !Finite(world))
            return false;
        const auto& matrix = frame.matrix;
        const float depth = matrix[3][0] * world.x + matrix[3][1] * world.y + matrix[3][2] * world.z + matrix[3][3];
        if (!std::isfinite(depth) || depth < 0.01f)
            return false;
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        const float horizontal = matrix[0][0] * world.x + matrix[0][1] * world.y + matrix[0][2] * world.z + matrix[0][3];
        const float vertical = matrix[1][0] * world.x + matrix[1][1] * world.y + matrix[1][2] * world.z + matrix[1][3];
        screen = ImVec2(size.x * 0.5f * (1 + horizontal / depth), size.y * 0.5f * (1 - vertical / depth));
        return std::isfinite(screen.x) && std::isfinite(screen.y) &&
            std::abs(screen.x) < size.x * 4 && std::abs(screen.y) < size.y * 4;
    }

    std::uintptr_t EntityAt(const Memory& memory, std::uint32_t handle, bool serial) noexcept
    {
        return ReadEntitySlot(memory, frame.entityList, handle, serial);
    }

    float EstimateWeaponDamage(std::uint16_t item, float distanceMeters, bool throughWall) noexcept
    {
        float damage = WeaponBaseDamage(item);
        damage *= std::pow(0.985f, (std::max)(0.0f, distanceMeters) * 0.2f);
        if (throughWall)
            damage *= 0.55f;
        return (std::max)(1.0f, damage);
    }

    const char* WeaponShortLabel(std::uint16_t item) noexcept
    {
        if (const WeaponName* entry = FindWeapon(item))
            return entry->shortName;
        return item >= 500 ? "KNIFE" : nullptr;
    }

    const char* WeaponFullName(std::uint16_t item) noexcept
    {
        if (const WeaponName* entry = FindWeapon(item))
            return entry->fullName;
        return item >= 500 ? "Knife" : nullptr;
    }

    const char* ItemIconGlyph(std::uint16_t item) noexcept
    {
        switch (item)
        {
        case 1: return "E";
        case 2: return "F";
        case 3: return "H";
        case 4: return "K";
        case 7: return "A";
        case 8: return "B";
        case 9: return "C";
        case 10: return "G";
        case 11: return "J";
        case 13: return "l";
        case 14: return "O";
        case 16: return "N";
        case 17: return "P";
        case 19: return "Q";
        case 23: case 33: return "X";
        case 24: return "T";
        case 25: return "U";
        case 26: return "V";
        case 27: return "Z";
        case 28: return "W";
        case 29: return "a";
        case 30: return "c";
        case 31: return "f";
        case 32: return "i";
        case 34: return "b";
        case 35: return "d";
        case 36: return "g";
        case 38: return "Y";
        case 39: return "R";
        case 40: return "e";
        case 42: case 59: return "M";
        case 43: return "I";
        case 44: return "L";
        case 45: return "S";
        case 46: return "h";
        case 47: return "j";
        case 48: return "m";
        case 49: return "D";
        case 60: return "t";
        case 61: return "r";
        case 62: return "v";
        case 63: return "o";
        case 64: return "s";
        default:
            return item >= 500 ? "M" : nullptr;
        }
    }

    const char* KeyName(int vk) noexcept
    {
        static thread_local char buffer[16];
        switch (vk)
        {
        case 0: return "None";
        case VK_LBUTTON: return "Mouse 1";
        case VK_RBUTTON: return "Mouse 2";
        case VK_MBUTTON: return "Mouse 3";
        case VK_XBUTTON1: return "Mouse 4";
        case VK_XBUTTON2: return "Mouse 5";
        case VK_INSERT: return "INS";
        case VK_DELETE: return "DEL";
        case VK_HOME: return "HOME";
        case VK_END: return "END";
        case VK_PRIOR: return "PGUP";
        case VK_NEXT: return "PGDN";
        case VK_TAB: return "TAB";
        case VK_SPACE: return "SPACE";
        case VK_LSHIFT: case VK_RSHIFT: return "SHIFT";
        case VK_LCONTROL: case VK_RCONTROL: return "CTRL";
        case VK_LMENU: case VK_RMENU: return "ALT";
        case VK_RETURN: return "ENTER";
        case VK_ESCAPE: return "ESC";
        case VK_CAPITAL: return "CAPS";
        case VK_BACK: return "BACKSPACE";
        case VK_F1: return "F1"; case VK_F2: return "F2"; case VK_F3: return "F3"; case VK_F4: return "F4";
        case VK_F5: return "F5"; case VK_F6: return "F6"; case VK_F7: return "F7"; case VK_F8: return "F8";
        case VK_F9: return "F9"; case VK_F10: return "F10"; case VK_F11: return "F11"; case VK_F12: return "F12";
        default: break;
        }
        if (vk >= 'A' && vk <= 'Z')
        {
            buffer[0] = static_cast<char>(vk);
            buffer[1] = '\0';
            return buffer;
        }
        if (vk >= '0' && vk <= '9')
        {
            buffer[0] = static_cast<char>(vk);
            buffer[1] = '\0';
            return buffer;
        }
        std::snprintf(buffer, sizeof(buffer), "0x%02X", vk & 0xFF);
        return buffer;
    }

    void SampleFrame(const Memory& memory, bool visible, bool inputAllowed) noexcept
    {
        frame = {};
        if (!visible || !globals::client || !offsets::dwViewMatrix || !offsets::dwEntityList)
            return;
        if (!memory.TryRead(globals::client + offsets::dwEntityList, frame.entityList) || !frame.entityList)
            return;
        if (!memory.TryRead(globals::client + offsets::dwViewMatrix, frame.matrix))
            return;
        for (const auto& row : frame.matrix)
            for (const float value : row)
                if (!std::isfinite(value))
                    return;
        frame.processId = memory.GetProcessId();

        std::uintptr_t globalVars = 0;
        if (offsets::dwGlobalVars)
            memory.TryRead(globals::client + offsets::dwGlobalVars, globalVars);
        if (globalVars)
        {
            int frameCount = 0;
            if (memory.TryRead(globalVars + 0x4, frameCount))
            {
                static ULONGLONG lastSampleTick = 0;
                static int lastFrameCount = 0;
                static int measuredFps = 0;
                const ULONGLONG now = GetTickCount64();
                if (lastSampleTick != 0 && now > lastSampleTick)
                {
                    const ULONGLONG elapsed = now - lastSampleTick;
                    if (elapsed >= 400)
                    {
                        const int delta = frameCount - lastFrameCount;
                        if (delta >= 0)
                            measuredFps = std::clamp(static_cast<int>(std::lround(delta * 1000.0 / static_cast<double>(elapsed))), 0, 1000);
                        lastSampleTick = now;
                        lastFrameCount = frameCount;
                    }
                }
                else
                {
                    lastSampleTick = now;
                    lastFrameCount = frameCount;
                }
                frame.gameFps = measuredFps;
            }
            float curtime = 0.0f;
            if (memory.TryRead(globalVars + 0x30, curtime) && std::isfinite(curtime))
                frame.gameTime = curtime;
            static char cachedMap[64] = {};
            char probedMap[64] = {};
            if (ReadMapName(memory, globalVars, probedMap))
                std::memcpy(cachedMap, probedMap, sizeof(cachedMap));
            std::memcpy(frame.mapName, cachedMap, sizeof(frame.mapName));
        }
        if (offsets::dwGameRules)
        {
            std::uintptr_t rules = 0;
            if (memory.TryRead(globals::client + offsets::dwGameRules, rules) && rules >= LowestUserAddress)
            {
                std::uint8_t freeze = 0, intro = 0, paused = 0;
                ReadField(memory, rules, offsets::m_bFreezePeriod, freeze);
                ReadField(memory, rules, offsets::m_bTeamIntroPeriod, intro);
                ReadField(memory, rules, offsets::m_bGamePaused, paused);
                frame.throwAllowed = freeze == 0 && intro == 0 && paused == 0;
            }
        }

        if (offsets::dwLocalPlayerController)
            memory.TryRead(globals::client + offsets::dwLocalPlayerController, frame.localController);
        if (offsets::dwLocalPlayerPawn)
            memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, frame.localPawn);

        Vector3 angles{};
        if (offsets::dwViewAngles && memory.TryRead(globals::client + offsets::dwViewAngles, angles) && Finite(angles))
            frame.angles = angles;

        int health = 0;
        Vector3 origin{}, viewOffset{};
        if (frame.localPawn && offsets::m_iHealth &&
            memory.TryRead(frame.localPawn + offsets::m_iHealth, health) && health >= 1 && health <= 100)
        {
            frame.localAlive = true;
            frame.localHealth = health;
            if (offsets::m_iTeamNum)
                memory.TryRead(frame.localPawn + offsets::m_iTeamNum, frame.team);
            if (ReadField(memory, frame.localPawn, offsets::m_vOldOrigin, origin) && Finite(origin))
            {
                frame.localOrigin = origin;
                if (ReadField(memory, frame.localPawn, offsets::m_vecViewOffset, viewOffset) && Finite(viewOffset))
                    frame.eye = origin + viewOffset;
                else
                    frame.eye = origin;
            }
            ReadField(memory, frame.localPawn, offsets::m_ArmorValue, frame.localArmor);
            std::uint8_t buying = 0;
            if (ReadField(memory, frame.localPawn, offsets::m_bIsBuyMenuOpen, buying))
                frame.buying = buying != 0;
        }
        else
        {
            if (frame.localController && offsets::m_iTeamNum)
                memory.TryRead(frame.localController + offsets::m_iTeamNum, frame.team);
            if (frame.localPawn && ReadField(memory, frame.localPawn, offsets::m_vOldOrigin, origin) && Finite(origin))
            {
                frame.localOrigin = origin;
                frame.eye = origin;
            }
        }

        if (frame.localPawn && offsets::m_bIsScoped)
        {
            std::uint8_t scoped = 0;
            frame.scoped = memory.TryRead<std::uint8_t>(frame.localPawn + offsets::m_bIsScoped, scoped) && scoped != 0;
        }

        if (frame.localPawn && offsets::m_pWeaponServices && offsets::m_hActiveWeapon)
        {
            std::uintptr_t weaponServices = 0;
            std::uint32_t weaponHandle = 0;
            if (memory.TryRead(frame.localPawn + offsets::m_pWeaponServices, weaponServices) && weaponServices &&
                memory.TryRead(weaponServices + offsets::m_hActiveWeapon, weaponHandle))
            {
                const std::uintptr_t weapon = EntityAt(memory, weaponHandle);
                if (weapon)
                {
                    ReadField(memory, weapon, offsets::m_AttributeManager + offsets::m_Item + offsets::m_iItemDefinitionIndex, frame.localWeapon);
                    frame.localWeaponEntity = weapon;
                    frame.localWeaponVData = ReadWeaponVData(memory, weapon);
                    ReadField(memory, weapon, offsets::m_iClip1, frame.localAmmo);
                    frame.localMaxAmmo = ReadMaxClip(memory, weapon);
                }
            }
        }

        if (frame.localController && offsets::m_pInGameMoneyServices && offsets::m_iAccount)
        {
            std::uintptr_t services = 0;
            int account = 0;
            if (memory.TryRead(frame.localController + offsets::m_pInGameMoneyServices, services) && services &&
                memory.TryRead(services + offsets::m_iAccount, account))
                frame.localMoney = account;
        }

        frame.valid = true;
        frame.inputAllowed = inputAllowed && frame.localAlive;
        ReadField(memory, frame.localPawn, offsets::m_iShotsFired, frame.shots);
        ReadField(memory, frame.localPawn, offsets::m_iIDEntIndex, frame.crosshairIndex);
        frame.flash = 0.0f;
        frame.flashKnown = ReadField(memory, frame.localPawn, offsets::flFlashDuration, frame.flash) && std::isfinite(frame.flash);
        if (!frame.flashKnown)
            frame.flash = 0.0f;
        Vector3 punch{};
        bool havePunch = false;
        if (frame.localPawn && offsets::m_pCameraServices && offsets::m_vecCsViewPunchAngle)
        {
            std::uintptr_t cameraServices = 0;
            if (memory.TryRead(frame.localPawn + offsets::m_pCameraServices, cameraServices) && cameraServices &&
                memory.TryRead(cameraServices + offsets::m_vecCsViewPunchAngle, punch) && Finite(punch))
            {
                frame.punch = punch;
                havePunch = true;
            }
        }
        if (!havePunch && offsets::m_aimPunchAngle &&
            ReadField(memory, frame.localPawn, offsets::m_aimPunchAngle, punch) && Finite(punch))
            frame.punch = punch;
        frame.motionValid = ReadField(memory, frame.localPawn, offsets::m_fFlags, frame.flags) &&
            ReadField(memory, frame.localPawn, offsets::m_flSimulationTime, frame.simulationTime) &&
            std::isfinite(frame.simulationTime);
        frame.velocity = {};
        frame.velocityValid = ReadField(memory, frame.localPawn, offsets::m_vecVelocity, frame.velocity) &&
            Finite(frame.velocity);

        std::array<std::uintptr_t, ControllerSlots> controllers{};
        if (!ReadControllers(memory, frame.entityList, controllers))
        {
            frame.valid = false;
            return;
        }
        int localSlot = 0;
        for (std::size_t i = 1; i < controllers.size(); ++i)
            if (frame.localController && controllers[i] == frame.localController)
                localSlot = static_cast<int>(i);

        for (std::size_t i = 1; i < controllers.size(); ++i)
        {
            const std::uintptr_t controller = controllers[i];
            if (!controller || frame.count == frame.players.size())
                continue;
            std::uint32_t handle = 0;
            if (!ReadField(memory, controller, offsets::m_hPlayerPawn, handle))
                continue;
            PlayerSample player;
            player.controller = controller;
            player.pawn = EntityAt(memory, handle);
            if (!player.pawn || player.pawn == frame.localPawn ||
                !memory.TryRead(player.pawn + offsets::m_iHealth, player.health) || player.health < 1 || player.health > 100 ||
                !ReadField(memory, player.pawn, offsets::m_iTeamNum, player.team) ||
                !ReadField(memory, player.pawn, offsets::m_vOldOrigin, player.origin) || !Finite(player.origin))
                continue;
            player.teammate = frame.team != 0 && player.team == frame.team;
            ReadField(memory, player.pawn, offsets::m_ArmorValue, player.armor);
            std::uint8_t helmet = 0, defuser = 0, scoped = 0, defusing = 0;
            float flashTime = 0.0f;
            ReadField(memory, controller, offsets::m_bPawnHasHelmet, helmet);
            ReadField(memory, controller, offsets::m_bPawnHasDefuser, defuser);
            ReadField(memory, player.pawn, offsets::m_bIsScoped, scoped);
            ReadField(memory, player.pawn, offsets::m_bIsDefusing, defusing);
            ReadField(memory, player.pawn, offsets::m_flFlashBangTime, flashTime);
            player.helmet = helmet != 0;
            player.defuser = defuser != 0;
            player.scoped = scoped != 0;
            player.defusing = defusing != 0;
            player.flashed = std::isfinite(flashTime) && flashTime > 0.0f;
            ReadField(memory, controller, offsets::m_iPing, player.ping);
            Vector3 eyeVelocity{};
            if (ReadField(memory, player.pawn, offsets::m_vecVelocity, eyeVelocity) && Finite(eyeVelocity))
            {
                player.velocity = eyeVelocity;
                player.velocityValid = true;
            }
            Vector3 eyeAngles{};
            if (ReadField(memory, player.pawn, offsets::m_angEyeAngles, eyeAngles) && Finite(eyeAngles))
            {
                player.eyeAngles = eyeAngles;
                player.eyeAnglesValid = true;
            }

            if (offsets::m_pInGameMoneyServices && offsets::m_iAccount)
            {
                std::uintptr_t services = 0;
                int account = 0;
                if (memory.TryRead(controller + offsets::m_pInGameMoneyServices, services) && services &&
                    memory.TryRead(services + offsets::m_iAccount, account))
                    player.money = account;
            }

            std::uintptr_t scene = 0, cache = 0;
            constexpr int RequiredBones = 24;
            if (memory.TryRead(player.pawn + offsets::m_pGameSceneNode, scene) && scene &&
                memory.TryRead(scene + offsets::m_modelState + BoneCacheOffset, cache) && cache &&
                memory.copy(cache, player.bones.data(), sizeof(BoneTransform) * RequiredBones))
            {
                bool valid = true;
                for (int boneIndex = 0; boneIndex < RequiredBones; ++boneIndex)
                    if (!Finite(player.bones[boneIndex].position))
                        valid = false;
                if (valid)
                {
                    const Vector3 head = player.bones[JointHead].position;
                    const Vector3 delta = head - player.origin;
                    const float distanceSquared = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
                    valid = (head.x != 0.0f || head.y != 0.0f || head.z != 0.0f) &&
                        distanceSquared > 1.0f && distanceSquared < 90000.0f;
                }
                player.bonesValid = valid;
            }
            if (offsets::m_iszPlayerName && memory.copy(controller + offsets::m_iszPlayerName, player.name.data(), player.name.size()))
                player.name.back() = '\0';
            else
                player.name = {};
            std::uintptr_t services = 0;
            std::uint32_t weaponHandle = 0;
            if (offsets::m_pWeaponServices && offsets::m_hActiveWeapon &&
                memory.TryRead(player.pawn + offsets::m_pWeaponServices, services) && services &&
                memory.TryRead(services + offsets::m_hActiveWeapon, weaponHandle))
            {
                const std::uintptr_t weapon = EntityAt(memory, weaponHandle);
                if (weapon)
                {
                    ReadField(memory, weapon, offsets::m_AttributeManager + offsets::m_Item + offsets::m_iItemDefinitionIndex, player.weapon);
                    ReadField(memory, weapon, offsets::m_iClip1, player.ammo);
                    player.maxAmmo = ReadMaxClip(memory, weapon);
                }
            }

            
            
            bool haveFlag = false, haveMask = false, spotted = false;
            std::uint8_t spottedFlag = 0;
            std::uint64_t spottedMask = 0;
            if (offsets::m_entitySpottedState)
            {
                haveFlag = ReadField(memory, player.pawn, offsets::m_entitySpottedState + offsets::m_bSpotted, spottedFlag);
                haveMask = ReadField(memory, player.pawn, offsets::m_entitySpottedState + offsets::m_bSpottedByMask, spottedMask);
            }
            if (haveMask && localSlot > 0)
            {
                const int bitA = localSlot - 1;
                const int bitB = localSlot;
                spotted = ((spottedMask >> bitA) & 1u) != 0 || (bitB < 63 && ((spottedMask >> bitB) & 1u) != 0) ||
                    (spottedMask == 0 && spottedFlag != 0);
            }
            else
            {
                spotted = spottedFlag != 0;
            }
            if (!haveMask && !haveFlag)
            {
                player.spotted = true;
                player.spottedKnown = false;
            }
            else
            {
                player.spotted = spotted;
                player.spottedKnown = true;
            }
            player.visible = player.teammate || !player.spottedKnown || player.spotted;

            const Vector3 from = frame.localAlive ? frame.localOrigin : frame.eye;
            const Vector3 delta = player.origin - from;
            player.distance = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z) * 0.01905f;

            std::uint32_t afterHandle = 0;
            std::uintptr_t afterScene = 0;
            if (!memory.TryRead(controller + offsets::m_hPlayerPawn, afterHandle) || afterHandle != handle ||
                !memory.TryRead(player.pawn + offsets::m_pGameSceneNode, afterScene) || afterScene != scene ||
                EntityAt(memory, handle) != player.pawn)
                continue;
            frame.players[frame.count++] = player;
        }

        
        
        frame.spectatorCount = 0;
        if (frame.localPawn && frame.localController && offsets::m_pObserverServices && offsets::m_hObserverTarget &&
            offsets::m_hPlayerPawn && offsets::m_iHealth)
        {
            std::uintptr_t watchedPawn = frame.localAlive ? frame.localPawn : 0;
            if (!watchedPawn)
            {
                std::uintptr_t localServices = 0;
                std::uint32_t localTargetHandle = 0;
                if (memory.TryRead<std::uintptr_t>(frame.localPawn + offsets::m_pObserverServices, localServices) &&
                    localServices &&
                    memory.TryRead<std::uint32_t>(localServices + offsets::m_hObserverTarget, localTargetHandle) &&
                    localTargetHandle != 0 && localTargetHandle < 0xfffffff0u)
                {
                    const std::uintptr_t target = EntityAt(memory, localTargetHandle);
                    int targetHealth = 1;
                    if (target && target != frame.localPawn &&
                        memory.TryRead<int>(target + offsets::m_iHealth, targetHealth) && targetHealth > 0)
                        watchedPawn = target;
                }
            }
            if (watchedPawn)
            {
                std::array<std::uintptr_t, 16> listed{};
                std::size_t listedCount = 0;
                for (std::size_t i = 1; i < controllers.size() && frame.spectatorCount < frame.spectators.size(); ++i)
                {
                    const std::uintptr_t controller = controllers[i];
                    if (!controller || controller == frame.localController)
                        continue;
                    if (offsets::m_iConnected)
                    {
                        int connected = -1;
                        if (!memory.TryRead<int>(controller + offsets::m_iConnected, connected) || connected != 0)
                            continue;
                    }
                    if (offsets::m_bPawnIsAlive)
                    {
                        bool pawnAlive = true;
                        if (!memory.TryRead<bool>(controller + offsets::m_bPawnIsAlive, pawnAlive) || pawnAlive)
                            continue;
                    }
                    std::uint32_t playerHandle = 0;
                    if (!memory.TryRead<std::uint32_t>(controller + offsets::m_hPlayerPawn, playerHandle) ||
                        playerHandle == 0 || playerHandle >= 0xfffffff0u)
                        continue;
                    const std::uintptr_t ownPawn = EntityAt(memory, playerHandle);
                    if (!ownPawn || ownPawn == frame.localPawn || ownPawn == watchedPawn)
                        continue;
                    std::uint32_t afterHandle = 0;
                    if (!memory.TryRead<std::uint32_t>(controller + offsets::m_hPlayerPawn, afterHandle) ||
                        afterHandle != playerHandle)
                        continue;
                    int ownHealth = 1;
                    if (!memory.TryRead<int>(ownPawn + offsets::m_iHealth, ownHealth) || ownHealth > 0)
                        continue;
                    std::uintptr_t spectatorPawn = 0;
                    if (offsets::m_hObserverPawn)
                    {
                        std::uint32_t observerHandle = 0;
                        if (memory.TryRead<std::uint32_t>(controller + offsets::m_hObserverPawn, observerHandle) &&
                            observerHandle != 0 && observerHandle < 0xfffffff0u)
                            spectatorPawn = EntityAt(memory, observerHandle);
                    }
                    if (!spectatorPawn)
                        spectatorPawn = ownPawn;
                    if (!spectatorPawn || spectatorPawn == frame.localPawn || spectatorPawn == watchedPawn)
                        continue;
                    std::uintptr_t observerServices = 0;
                    if (!memory.TryRead<std::uintptr_t>(spectatorPawn + offsets::m_pObserverServices, observerServices) ||
                        !observerServices)
                        continue;
                    if (offsets::m_iObserverMode)
                    {
                        int observerMode = 0;
                        if (!memory.TryRead<int>(observerServices + offsets::m_iObserverMode, observerMode) ||
                            (observerMode != 2 && observerMode != 3))
                            continue;
                    }
                    std::uint32_t targetHandle = 0;
                    if (!memory.TryRead<std::uint32_t>(observerServices + offsets::m_hObserverTarget, targetHandle) ||
                        targetHandle == 0 || targetHandle >= 0xfffffff0u)
                        continue;
                    if (EntityAt(memory, targetHandle) != watchedPawn)
                        continue;
                    bool duplicate = false;
                    for (std::size_t k = 0; k < listedCount; ++k)
                        if (listed[k] == controller)
                            duplicate = true;
                    if (duplicate)
                        continue;
                    listed[listedCount++] = controller;
                    std::array<char, 64> spectatorName = {};
                    if (offsets::m_iszPlayerName)
                        memory.copy(controller + offsets::m_iszPlayerName, spectatorName.data(), spectatorName.size() - 1);
                    if (spectatorName[0])
                        frame.spectators[frame.spectatorCount++] = spectatorName;
                }
            }
        }

        
        if (frame.localPawn && frame.entityList)
        {
            const ULONGLONG now = GetTickCount64();
            if (now >= scanCache.nextScan)
            {
                scanCache.nextScan = now + 350;
                ScanWorld(memory);
            }
            for (std::size_t i = 0; i < scanCache.count && frame.worldCount < frame.world.size(); ++i)
            {
                std::uintptr_t scene = 0;
                Vector3 position{};
                if (!ReadField(memory, scanCache.items[i].entity, offsets::m_pGameSceneNode, scene) || !scene)
                    continue;
                if (!ReadField(memory, scene, offsets::m_vecAbsOrigin, position) || !Finite(position))
                    continue;
                WorldSample sample = scanCache.items[i];
                sample.origin = position;
                sample.valid = true;
                frame.world[frame.worldCount++] = sample;
            }
        }

        
        if (frame.localPawn && offsets::dwPlantedC4 && offsets::m_bBombTicking && offsets::m_flC4Blow)
        {
            std::uintptr_t c4 = 0;
            if (memory.TryRead(globals::client + offsets::dwPlantedC4, c4) && c4 >= LowestUserAddress)
            {
                std::uint8_t ticking = 0, defused = 0, exploded = 0, defusing = 0;
                ReadField(memory, c4, offsets::m_bBombTicking, ticking);
                ReadField(memory, c4, offsets::m_bBombDefused, defused);
                ReadField(memory, c4, offsets::m_bHasExploded, exploded);
                ReadField(memory, c4, offsets::m_bBeingDefused, defusing);
                if (ticking && !exploded)
                {
                    float blow = 0.0f;
                    ReadField(memory, c4, offsets::m_flC4Blow, blow);
                    float curtime = 0.0f;
                    if (globalVars)
                        memory.TryRead(globalVars + 0x30, curtime);
                    float left = blow - curtime;
                    if (blow <= 0.0f || curtime <= 0.0f || !std::isfinite(left) || left > 65.0f)
                    {
                        if (offsets::m_flTimerLength)
                        {
                            float timerLength = 0.0f;
                            if (ReadField(memory, c4, offsets::m_flTimerLength, timerLength) && timerLength > 0.0f && timerLength <= 60.0f)
                                left = timerLength;
                        }
                    }
                    frame.bombValid = true;
                    frame.bombTicking = ticking != 0;
                    frame.bombDefused = defused != 0;
                    frame.bombDefusing = defusing != 0;
                    frame.bombTimeLeft = (std::max)(0.0f, left);
                    int site = 0;
                    if (ReadField(memory, c4, offsets::m_nBombSite, site))
                        frame.bombSite = site;
                    float defuseCountdown = 0.0f;
                    if (defusing && ReadField(memory, c4, offsets::m_flDefuseCountDown, defuseCountdown) && curtime > 0.0f)
                        frame.bombDefuseLeft = (std::max)(0.0f, defuseCountdown - curtime);
                    std::uintptr_t scene = 0;
                    Vector3 bombOrigin{};
                    if (ReadField(memory, c4, offsets::m_pGameSceneNode, scene) && scene &&
                        ReadField(memory, scene, offsets::m_vecAbsOrigin, bombOrigin) && Finite(bombOrigin))
                        frame.bombOrigin = bombOrigin;
                    if (frame.localAlive)
                    {
                        const Vector3 d = frame.bombOrigin - frame.localOrigin;
                        const float distanceUnits = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
                        const float raw = 500.0f * (1.0f - distanceUnits / 1750.0f);
                        frame.bombDamage = std::clamp(raw, 0.0f, 255.0f);
                    }
                }
            }
        }

        std::uintptr_t afterPawn = 0;
        if (offsets::dwLocalPlayerPawn && frame.localPawn &&
            memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, afterPawn) && afterPawn != frame.localPawn)
            frame = {};
    }

    void DrawPlayers()
    {
        if (!frame.valid)
            return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        const ImVec2 center(display.x * 0.5f, display.y * 0.5f);

        if (g_Options.All.showfov && g_Options.All.EnableAimbot)
        {
            const float radiusY = static_cast<float>(std::clamp(g_Options.All.fov, 10, 500));
            draw->AddEllipse(center, radiusY * FovHorizontalStretch, radiusY,
                ImGui::ColorConvertFloat4ToU32(g_Options.All.fovcolor), 0.0f, 128, 1.0f);
        }
        if (g_Options.All.triggerShowFov && g_Options.All.enableautofire)
        {
            const float radiusY = static_cast<float>(std::clamp(g_Options.All.triggerFov, 10, 500));
            draw->AddEllipse(center, radiusY * FovHorizontalStretch, radiusY,
                ImGui::ColorConvertFloat4ToU32(g_Options.All.triggerFovColor), 0.0f, 128, 1.0f);
        }

        
        
        DrawScopeCrosshair(draw, display);
    }

    namespace
    {


        ImVec4& ProjectileColor(std::uint16_t item) noexcept
        {
            auto& o = g_Options.All;
            switch (item)
            {
            case 44: return o.projectileHeColor;
            case 43: return o.projectileFlashColor;
            case 45: return o.projectileSmokeColor;
            case 46: case 48: return o.projectileMolotovColor;
            case 47: return o.projectileDecoyColor;
            default: return o.projectileDefaultColor;
            }
        }

        const char* ProjectileLabel(std::uint16_t item) noexcept
        {
            switch (item)
            {
            case 44: return "he";
            case 43: return "flash";
            case 45: return "smoke";
            case 46: return "molotov";
            case 48: return "fire";
            case 47: return "decoy";
            default: return "grenade";
            }
        }

        bool ProjectileCountdown(const WorldSample& sample, float& remaining, float& completion) noexcept
        {
            const auto& o = g_Options.All;
            float duration = 0.0f;
            if (sample.inferno)
            {
                if (sample.expireTime <= 0.0f)
                    return false;
                duration = 7.0f;
                remaining = sample.expireTime - frame.gameTime;
            }
            else if (sample.item == 44 || sample.item == 43)
            {
                if (sample.spawnTime <= 0.0f)
                    return false;
                const float fuse = sample.detonateTime > sample.spawnTime ? sample.detonateTime : sample.spawnTime + 1.640625f;
                duration = (std::max)(0.1f, fuse - sample.spawnTime);
                remaining = fuse - frame.gameTime;
            }
            else if (sample.item == 45)
            {
                if (!sample.smokeActive || sample.effectTickBegin <= 0)
                    return false;
                duration = 18.0f;
                remaining = duration - (frame.gameTime - static_cast<float>(sample.effectTickBegin) / 64.0f);
            }
            else if (sample.item == 47)
            {
                if (sample.effectTickBegin <= 0)
                    return false;
                duration = 15.0f;
                remaining = duration - (frame.gameTime - static_cast<float>(sample.effectTickBegin) / 64.0f);
            }
            else if (sample.item == 46 || sample.item == 48)
            {
                if (sample.detonateTime <= 0.0f)
                    return false;
                const float start = sample.effectTickBegin > 0 ? static_cast<float>(sample.effectTickBegin) / 64.0f
                                                               : (sample.detonateTime - 7.0f);
                duration = 7.0f;
                remaining = start + duration - frame.gameTime;
            }
            else
            {
                return false;
            }
            remaining = (std::max)(0.0f, remaining);
            completion = std::clamp(remaining / duration, 0.0f, 1.0f);
            (void)o;
            return true;
        }

        ImU32 MixColor(const ImVec4& low, const ImVec4& high, float t) noexcept
        {
            const float f = std::clamp(t, 0.0f, 1.0f);
            const ImVec4 value(low.x + (high.x - low.x) * f, low.y + (high.y - low.y) * f,
                low.z + (high.z - low.z) * f, low.w + (high.w - low.w) * f);
            return ImGui::ColorConvertFloat4ToU32(value);
        }
    }

    void DrawWorld()
    {
        if (!frame.valid || !g_Options.All.enableESPWorld)
            return;
        ImDrawList* draw = ImGui::GetBackgroundDrawList();
        for (std::size_t index = 0; index < frame.worldCount; ++index)
        {
            const auto& item = frame.world[index];
            const bool chicken = item.kind == WorldKind::Chicken && g_Options.All.worldChicken;
            const bool hostage = item.kind == WorldKind::Hostage && g_Options.All.worldHostage;
            if (!chicken && !hostage)
                continue;
            ImVec2 screen;
            if (!Project(item.origin, screen))
                continue;
            const auto& color = chicken ? g_Options.All.chickenColor : g_Options.All.hostageColor;
            CenteredText(draw, screen.x, screen.y - 12.0f, chicken ? "Chicken" : "Hostage",
                ImGui::ColorConvertFloat4ToU32(color), StratumEsp);
        }
    }

    void DrawScreenOverlays()
    {
        if (!frame.valid || SkyMenu::SplashActive())
            return;
        ImDrawList* draw = ImGui::GetForegroundDrawList();
        DrawWatermark(draw);
        DrawFeaturesList(draw);
        DrawSpectatorList(draw);
        DrawBombPanel(draw);
    }

    PanelPositions GetPanelPositions() noexcept
    {
        PanelPositions out;
        const auto capture = [](const PanelState& state, PanelPosition& position)
        {
            position.valid = state.initialized;
            position.x = state.pos.x;
            position.y = state.pos.y;
        };
        capture(panels.watermark, out.watermark);
        capture(panels.features, out.featuresList);
        capture(panels.spectators, out.spectatorList);
        capture(panels.bomb, out.bomb);
        return out;
    }

    void SetPanelPositions(const PanelPositions& positions) noexcept
    {
        const auto apply = [](PanelState& state, const PanelPosition& position)
        {
            if (!position.valid)
                return;
            state.pos = ImVec2(position.x, position.y);
            state.initialized = true;
            state.dragging = false;
        };
        apply(panels.watermark, positions.watermark);
        apply(panels.features, positions.featuresList);
        apply(panels.spectators, positions.spectatorList);
        apply(panels.bomb, positions.bomb);
    }

    namespace
    {
        struct GlowBackup
        {
            bool hasColor = false, hasType = false, hasRange = false, hasRangeMin = false;
            bool hasOverride = false, hasEligible = false, hasGlowing = false;
            float fGlowColor[3] = {};
            std::int32_t glowType = 0;
            std::int32_t glowRange = 0;
            std::int32_t glowRangeMin = 0;
            std::uint32_t colorOverride = 0;
            std::uint8_t eligible = 0;
            std::uint8_t glowing = 0;
        };

        std::unordered_map<std::uintptr_t, GlowBackup> glowBackups;

        void RestoreGlowPawn(const Memory& memory, std::uintptr_t pawn, const GlowBackup& backup) noexcept
        {
            if (!pawn || !offsets::m_Glow)
                return;
            const std::uintptr_t glow = pawn + offsets::m_Glow;
            if (backup.hasColor && offsets::m_fGlowColor)
            {
                memory.Write<float>(glow + offsets::m_fGlowColor + 0, backup.fGlowColor[0]);
                memory.Write<float>(glow + offsets::m_fGlowColor + 4, backup.fGlowColor[1]);
                memory.Write<float>(glow + offsets::m_fGlowColor + 8, backup.fGlowColor[2]);
            }
            if (backup.hasType && offsets::m_iGlowType)
                memory.Write<std::int32_t>(glow + offsets::m_iGlowType, backup.glowType);
            if (backup.hasRange && offsets::m_nGlowRange)
                memory.Write<std::int32_t>(glow + offsets::m_nGlowRange, backup.glowRange);
            if (backup.hasRangeMin && offsets::m_nGlowRangeMin)
                memory.Write<std::int32_t>(glow + offsets::m_nGlowRangeMin, backup.glowRangeMin);
            if (backup.hasOverride && offsets::m_glowColorOverride)
                memory.Write<std::uint32_t>(glow + offsets::m_glowColorOverride, backup.colorOverride);
            if (backup.hasEligible && offsets::m_bEligibleForScreenHighlight)
                memory.Write<std::uint8_t>(glow + offsets::m_bEligibleForScreenHighlight, backup.eligible);
            if (backup.hasGlowing && offsets::m_bGlowing)
                memory.Write<std::uint8_t>(glow + offsets::m_bGlowing, backup.glowing);
        }

        void RestoreAllChams(const Memory& memory) noexcept
        {
            for (const auto& entry : glowBackups)
                RestoreGlowPawn(memory, entry.first, entry.second);
            glowBackups.clear();
        }

        struct RadarBackup
        {
            bool hasSpotted = false;
            std::uint8_t spotted = 0;
        };

        std::unordered_map<std::uintptr_t, RadarBackup> radarBackups;

        void RestoreRadar(const Memory& memory) noexcept
        {
            if (offsets::m_entitySpottedState && offsets::m_bSpotted)
            {
                for (const auto& entry : radarBackups)
                    if (entry.second.hasSpotted)
                        memory.Write<std::uint8_t>(entry.first + offsets::m_entitySpottedState + offsets::m_bSpotted, 0);
            }
            radarBackups.clear();
        }

        bool fovResetPending = false;
        bool fovWasActive = false;
        ULONGLONG fovRestoreUntil = 0;

        bool WriteCameraFov(const Memory& memory, std::uintptr_t services, std::uint32_t value) noexcept
        {
            if (!services || !offsets::m_iFOV || !offsets::m_iFOVStart)
                return false;
            const bool fovWritten = memory.Write<std::uint32_t>(services + offsets::m_iFOV, value);
            const bool startWritten = memory.Write<std::uint32_t>(services + offsets::m_iFOVStart, value);
            return fovWritten && startWritten;
        }

        void RestoreFovChanger(const Memory& memory) noexcept
        {
            if (!fovResetPending || !globals::client || !offsets::dwLocalPlayerPawn || !offsets::m_pCameraServices)
                return;
            std::uintptr_t pawn = 0;
            std::uintptr_t services = 0;
            if (!memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, pawn) || !pawn ||
                !memory.TryRead(pawn + offsets::m_pCameraServices, services) || !services)
                return;
            if (WriteCameraFov(memory, services, 90))
                fovResetPending = false;
        }

        void WriteLocalFov(const Memory& memory, const std::uint32_t value) noexcept
        {
            if (!globals::client || !offsets::dwLocalPlayerPawn || !offsets::m_pCameraServices ||
                !offsets::m_iFOV || !offsets::m_iFOVStart)
                return;
            std::uintptr_t pawn = 0;
            std::uintptr_t services = 0;
            if (!memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, pawn) || !pawn ||
                !memory.TryRead(pawn + offsets::m_pCameraServices, services) || !services)
                return;
            WriteCameraFov(memory, services, value);
        }

        struct AspectSlot
        {
            std::ptrdiff_t offset = 0;
            float original = 0.0f;
            std::ptrdiff_t flagsOffset = 0;
            std::uint8_t flagsOriginal = 0;
        };

        struct AspectBackup
        {
            std::uintptr_t viewRender = 0;
            std::vector<AspectSlot> slots;
        };

        AspectBackup aspectBackup;

        std::atomic<bool> g_aspectSpinRunning{ false };
        std::atomic<bool> g_aspectSpinEnabled{ false };
        std::atomic<std::uintptr_t> g_aspectSpinViewRender{ 0 };
        std::atomic<int> g_aspectSpinCount{ 0 };
        std::atomic<float> g_aspectSpinValue{ 1.777778f };
        std::array<std::ptrdiff_t, 4> g_aspectSpinOffsets = { 0, 0, 0, 0 };
        std::array<std::ptrdiff_t, 4> g_aspectSpinFlagsOffsets = { 0, 0, 0, 0 };
        const Memory* g_aspectSpinMemory = nullptr;
        std::thread g_aspectSpinThread;

        void AspectWriterLoop() noexcept
        {
            while (g_aspectSpinRunning.load(std::memory_order_acquire))
            {
                if (g_aspectSpinEnabled.load(std::memory_order_acquire) && g_aspectSpinMemory)
                {
                    const std::uintptr_t viewRender = g_aspectSpinViewRender.load(std::memory_order_acquire);
                    const float desired = g_aspectSpinValue.load(std::memory_order_acquire);
                    const int count = std::clamp(g_aspectSpinCount.load(std::memory_order_acquire), 0, 4);
                    if (viewRender)
                    {
                        for (int i = 0; i < count; ++i)
                        {
                            const std::ptrdiff_t offset = g_aspectSpinOffsets[i];
                            if (offset)
                            {
                                float current = 0.0f;
                                if (!g_aspectSpinMemory->TryRead<float>(viewRender + offset, current) ||
                                    std::abs(current - desired) > 0.0001f)
                                    g_aspectSpinMemory->Write<float>(viewRender + offset, desired);
                            }
                            const std::ptrdiff_t flagsOffset = g_aspectSpinFlagsOffsets[i];
                            if (flagsOffset)
                            {
                                std::uint8_t flags = 0;
                                if (!g_aspectSpinMemory->TryRead<std::uint8_t>(viewRender + flagsOffset, flags) ||
                                    (flags & 2) == 0)
                                    g_aspectSpinMemory->Write<std::uint8_t>(viewRender + flagsOffset,
                                        static_cast<std::uint8_t>(flags | 2));
                            }
                        }
                    }
                }
                Sleep(4);
            }
        }

        void RestoreAspectRatio(const Memory& memory) noexcept
        {
            if (!aspectBackup.viewRender && !g_aspectSpinEnabled.load(std::memory_order_acquire))
                return;
            g_aspectSpinEnabled.store(false, std::memory_order_release);
            if (aspectBackup.viewRender)
            {
                
                Sleep(2);
                for (const auto& slot : aspectBackup.slots)
                {
                    memory.Write<float>(aspectBackup.viewRender + slot.offset, slot.original);
                    if (slot.flagsOffset)
                        memory.Write<std::uint8_t>(aspectBackup.viewRender + slot.flagsOffset, slot.flagsOriginal);
                }
            }
            aspectBackup = {};
            g_aspectSpinViewRender.store(0, std::memory_order_release);
            g_aspectSpinCount.store(0, std::memory_order_release);
            g_aspectSpinOffsets = { 0, 0, 0, 0 };
            g_aspectSpinFlagsOffsets = { 0, 0, 0, 0 };
        }

        void FindAspectSlots(const Memory& memory, std::uintptr_t viewRender, std::vector<AspectSlot>& slots) noexcept
        {
            slots.clear();
            if (!viewRender || !viewRender)
                return;
            static constexpr std::size_t sizes[] = { 0x800, 0x600, 0x500 };
            std::vector<std::uint8_t> bytes;
            for (const std::size_t size : sizes)
            {
                bytes.resize(size);
                if (memory.copy(viewRender, bytes.data(), size))
                    break;
                bytes.clear();
            }
            if (bytes.size() < 0x40)
                return;

            auto f32 = [&](std::ptrdiff_t offset) -> float
            {
                if (offset < 0 || static_cast<std::size_t>(offset) + 4 > bytes.size())
                    return 0.0f;
                float value = 0.0f;
                std::memcpy(&value, bytes.data() + offset, sizeof(value));
                return value;
            };
            const bool haveEye = Finite(frame.eye) && (frame.eye.x != 0.0f || frame.eye.y != 0.0f || frame.eye.z != 0.0f);
            const bool haveAngles = Finite(frame.angles);
            auto matchesEye = [&](float x, float y, float z) -> bool
            {
                if (!haveEye)
                    return true;
                const float dx = x - frame.eye.x, dy = y - frame.eye.y, dz = z - frame.eye.z;
                return dx * dx + dy * dy + dz * dz < 100.0f * 100.0f;
            };
            auto matchesAngles = [&](float pitch, float yaw) -> bool
            {
                if (!haveAngles)
                    return true;
                const float dp = std::abs(std::remainder(pitch - frame.angles.x, 360.0f));
                const float dy = std::abs(std::remainder(yaw - frame.angles.y, 360.0f));
                return dp < 6.0f && dy < 6.0f;
            };
            auto addSlot = [&](std::ptrdiff_t offset, std::ptrdiff_t flagsOffset)
            {
                for (const auto& slot : slots)
                    if (slot.offset == offset)
                        return;
                AspectSlot slot{};
                slot.offset = offset;
                slot.original = f32(offset);
                if (flagsOffset > 0 && static_cast<std::size_t>(flagsOffset) < bytes.size())
                {
                    slot.flagsOffset = flagsOffset;
                    slot.flagsOriginal = bytes[static_cast<std::size_t>(flagsOffset)];
                }
                slots.push_back(slot);
            };
            std::vector<std::pair<std::ptrdiff_t, std::ptrdiff_t>> strict;
            std::vector<std::pair<std::ptrdiff_t, std::ptrdiff_t>> loose;
            for (std::ptrdiff_t a = 8; static_cast<std::size_t>(a) + 12 <= bytes.size(); a += 4)
            {
                const float aspect = f32(a);
                if (!std::isfinite(aspect) || aspect < 0.40f || aspect > 4.50f)
                    continue;

                
                const float fov = f32(a - 4);
                const float nearPlane = f32(a + 4);
                const float farPlane = f32(a + 8);
                if (fov >= 20.0f && fov <= 179.0f && nearPlane >= 0.1f && nearPlane < 1000.0f && farPlane > nearPlane)
                {
                    const float ox = f32(a - 0x1C), oy = f32(a - 0x18), oz = f32(a - 0x14);
                    const float pitch = f32(a - 0x10), yaw = f32(a - 0x0C);
                    if (matchesEye(ox, oy, oz) && matchesAngles(pitch, yaw))
                        strict.push_back({ a, 0 });
                    else
                        loose.push_back({ a, 0 });
                    continue;
                }

                
                const float fov2 = f32(a - 0x3C);
                const float viewmodelFov = f32(a - 0x38);
                if (fov2 >= 20.0f && fov2 <= 179.0f && viewmodelFov >= 20.0f && viewmodelFov <= 179.0f)
                {
                    const float ox = f32(a - 0x34), oy = f32(a - 0x30), oz = f32(a - 0x2C);
                    const float pitch = f32(a - 0x1C), yaw = f32(a - 0x18);
                    if (matchesEye(ox, oy, oz) && matchesAngles(pitch, yaw))
                        strict.push_back({ a, a + 0x7D });
                    else
                        loose.push_back({ a, a + 0x7D });
                }
            }
            const auto& chosen = !strict.empty() ? strict : loose;
            for (const auto& candidate : chosen)
            {
                addSlot(candidate.first, candidate.second);
                if (slots.size() >= 4)
                    break;
            }
        }

        void ApplyRevealRadar(const Memory& memory) noexcept
        {
            const auto& o = g_Options.All;
            if (!o.RevealRadar || !offsets::m_entitySpottedState || !offsets::m_bSpotted)
            {
                RestoreRadar(memory);
                return;
            }
            std::vector<std::uintptr_t> desired;
            for (std::size_t i = 0; i < frame.count; ++i)
            {
                const auto& player = frame.players[i];
                if (player.teammate || !player.pawn)
                    continue;
                const std::uintptr_t address = player.pawn + offsets::m_entitySpottedState + offsets::m_bSpotted;
                if (radarBackups.find(player.pawn) == radarBackups.end())
                {
                    RadarBackup backup;
                    backup.hasSpotted = memory.TryRead<std::uint8_t>(address, backup.spotted);
                    radarBackups[player.pawn] = backup;
                }
                memory.Write<std::uint8_t>(address, 1);
                desired.push_back(player.pawn);
            }
            for (auto it = radarBackups.begin(); it != radarBackups.end();)
            {
                bool keep = false;
                for (const std::uintptr_t pawn : desired)
                    if (pawn == it->first) { keep = true; break; }
                if (!keep)
                {
                    if (it->second.hasSpotted)
                        memory.Write<std::uint8_t>(it->first + offsets::m_entitySpottedState + offsets::m_bSpotted,
                            it->second.spotted);
                    it = radarBackups.erase(it);
                }
                else
                {
                    ++it;
                }
            }
        }

        void ApplyFovChanger(const Memory& memory) noexcept
        {
            const auto& options = g_Options.All;
            if (!options.FovChanger)
            {
                const ULONGLONG now = GetTickCount64();
                if (fovWasActive)
                {
                    fovWasActive = false;
                    fovRestoreUntil = now + 1800;
                    fovResetPending = true;
                }
                if (fovRestoreUntil != 0)
                {
                    if (now < fovRestoreUntil)
                    {
                        
                        
                        WriteLocalFov(memory, 90);
                        fovResetPending = false;
                        return;
                    }
                    fovRestoreUntil = 0;
                }
                RestoreFovChanger(memory);
                return;
            }
            fovWasActive = true;
            fovRestoreUntil = 0;
            if (!frame.localAlive || !frame.localPawn || !offsets::m_pCameraServices ||
                !offsets::m_iFOV || !offsets::m_iFOVStart)
                return;
            std::uintptr_t pawn = 0;
            std::uintptr_t services = 0;
            if (!globals::client || !offsets::dwLocalPlayerPawn ||
                !memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, pawn) || pawn != frame.localPawn ||
                !memory.TryRead(pawn + offsets::m_pCameraServices, services) || !services)
                return;
            std::uint8_t scoped = 0;
            if (!offsets::m_bIsScoped || !memory.TryRead(frame.localPawn + offsets::m_bIsScoped, scoped) || scoped)
                return;
            fovResetPending = true;
            WriteCameraFov(memory, services, static_cast<std::uint32_t>(std::clamp(options.FovValue, 60, 140)));
        }

        void ApplyAspectRatio(const Memory& memory) noexcept
        {
            const auto& o = g_Options.All;
            if (!o.AspectRatio || !offsets::dwViewRender || !globals::client)
            {
                RestoreAspectRatio(memory);
                return;
            }
            std::uintptr_t viewRender = 0;
            if (!memory.TryRead(globals::client + offsets::dwViewRender, viewRender) || !viewRender)
            {
                RestoreAspectRatio(memory);
                return;
            }
            if (aspectBackup.viewRender != viewRender)
            {
                RestoreAspectRatio(memory);
                aspectBackup.viewRender = viewRender;
                FindAspectSlots(memory, viewRender, aspectBackup.slots);
            }
            const float desired = std::clamp(o.AspectRatioValue, 0.50f, 4.00f);
            for (const auto& slot : aspectBackup.slots)
            {
                float current = 0.0f;
                if (!memory.TryRead<float>(viewRender + slot.offset, current) ||
                    std::abs(current - desired) > 0.0001f)
                    memory.Write<float>(viewRender + slot.offset, desired);
                if (slot.flagsOffset)
                {
                    std::uint8_t flags = 0;
                    if (!memory.TryRead<std::uint8_t>(viewRender + slot.flagsOffset, flags) || (flags & 2) == 0)
                        memory.Write<std::uint8_t>(viewRender + slot.flagsOffset,
                            static_cast<std::uint8_t>(flags | 2));
                }
            }
            for (int i = 0; i < 4; ++i)
            {
                const bool valid = i < static_cast<int>(aspectBackup.slots.size());
                g_aspectSpinOffsets[i] = valid ? aspectBackup.slots[i].offset : 0;
                g_aspectSpinFlagsOffsets[i] = valid ? aspectBackup.slots[i].flagsOffset : 0;
            }
            g_aspectSpinViewRender.store(viewRender, std::memory_order_release);
            g_aspectSpinCount.store(static_cast<int>(aspectBackup.slots.size()), std::memory_order_release);
            g_aspectSpinValue.store(desired, std::memory_order_release);
            g_aspectSpinEnabled.store(true, std::memory_order_release);
        }
    }

    void ApplyChams(const Memory& memory) noexcept
    {
        RestoreAllChams(memory);
    }

    namespace
    {
        bool IsAcceptButtonGreen(int r, int g, int b) noexcept
        {
            return g >= 105 && g <= 248 && g > r + 50 && g > b + 35 && r <= 155 && b <= 175;
        }

        void RunAutoAccept(HWND gameWindow) noexcept
        {
            static ULONGLONG nextScan = 0;
            if (!g_Options.All.AutoAccept)
            {
                nextScan = 0;
                return;
            }
            const ULONGLONG now = GetTickCount64();
            if (now < nextScan)
                return;
            nextScan = now + 650;
            if (!gameWindow || !IsWindow(gameWindow) || !IsWindowVisible(gameWindow) || IsIconic(gameWindow))
                return;
            
            if (frame.count > 0)
                return;
            const HWND foreground = GetForegroundWindow();
            DWORD foregroundPid = 0, gamePid = 0;
            if (!foreground || !GetWindowThreadProcessId(foreground, &foregroundPid) ||
                !GetWindowThreadProcessId(gameWindow, &gamePid) || foregroundPid != gamePid)
                return;
            RECT client = {};
            POINT origin = {};
            if (!GetClientRect(gameWindow, &client) || !ClientToScreen(gameWindow, &origin))
                return;
            const int width = client.right - client.left;
            const int height = client.bottom - client.top;
            if (width < 640 || height < 360)
                return;
            
            
            const int x0 = origin.x + width * 20 / 100;
            const int y0 = origin.y + height * 18 / 100;
            const int x1 = origin.x + width * 82 / 100;
            const int y1 = origin.y + height * 68 / 100;
            const int scanWidth = x1 - x0;
            const int scanHeight = y1 - y0;
            if (scanWidth < 120 || scanHeight < 80)
                return;

            HDC screen = GetDC(nullptr);
            if (!screen)
                return;
            HDC memoryDc = CreateCompatibleDC(screen);
            HBITMAP bitmap = memoryDc ? CreateCompatibleBitmap(screen, scanWidth, scanHeight) : nullptr;
            if (!memoryDc || !bitmap)
            {
                if (bitmap) DeleteObject(bitmap);
                if (memoryDc) DeleteDC(memoryDc);
                ReleaseDC(nullptr, screen);
                return;
            }
            const HGDIOBJ previous = SelectObject(memoryDc, bitmap);
            if (BitBlt(memoryDc, 0, 0, scanWidth, scanHeight, screen, x0, y0, SRCCOPY | CAPTUREBLT))
            {
                BITMAPINFO info = {};
                info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                info.bmiHeader.biWidth = scanWidth;
                info.bmiHeader.biHeight = -scanHeight;
                info.bmiHeader.biPlanes = 1;
                info.bmiHeader.biBitCount = 32;
                info.bmiHeader.biCompression = BI_RGB;
                std::vector<std::uint8_t> pixels(static_cast<std::size_t>(scanWidth) * scanHeight * 4);
                if (GetDIBits(memoryDc, bitmap, 0, scanHeight, pixels.data(), &info, DIB_RGB_COLORS))
                {
                    const std::size_t total = static_cast<std::size_t>(scanWidth) * scanHeight;
                    std::vector<std::uint8_t> green(total, 0);
                    for (std::size_t i = 0; i < total; ++i)
                    {
                        const int b = pixels[i * 4 + 0];
                        const int g = pixels[i * 4 + 1];
                        const int r = pixels[i * 4 + 2];
                        if (IsAcceptButtonGreen(r, g, b))
                            green[i] = 1;
                    }
                    const std::size_t minPixels = (std::max)(static_cast<std::size_t>(700),
                        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) / 1700);
                    const int minButtonWidth = (std::max)(54, width / 22);
                    const int minButtonHeight = (std::max)(16, height / 48);
                    const int maxButtonWidth = width * 42 / 100;
                    const int maxButtonHeight = height * 22 / 100;
                    int bestCount = 0;
                    int bestMinX = 0, bestMaxX = 0, bestMinY = 0, bestMaxY = 0;
                    std::vector<std::int32_t> stack;
                    for (int sy = 0; sy < scanHeight; ++sy)
                    {
                        for (int sx = 0; sx < scanWidth; ++sx)
                        {
                            const std::int32_t start = sy * scanWidth + sx;
                            if (!green[static_cast<std::size_t>(start)])
                                continue;
                            stack.clear();
                            stack.push_back(start);
                            green[static_cast<std::size_t>(start)] = 0;
                            int count = 0;
                            int minX = sx, maxX = sx, minY = sy, maxY = sy;
                            while (!stack.empty())
                            {
                                const std::int32_t current = stack.back();
                                stack.pop_back();
                                ++count;
                                const int px = current % scanWidth;
                                const int py = current / scanWidth;
                                minX = (std::min)(minX, px);
                                maxX = (std::max)(maxX, px);
                                minY = (std::min)(minY, py);
                                maxY = (std::max)(maxY, py);
                                const auto push = [&](int nx, int ny)
                                {
                                    if (nx < 0 || ny < 0 || nx >= scanWidth || ny >= scanHeight)
                                        return;
                                    const std::int32_t index = ny * scanWidth + nx;
                                    if (green[static_cast<std::size_t>(index)])
                                    {
                                        green[static_cast<std::size_t>(index)] = 0;
                                        stack.push_back(index);
                                    }
                                };
                                push(px - 1, py);
                                push(px + 1, py);
                                push(px, py - 1);
                                push(px, py + 1);
                            }
                            const int bw = maxX - minX + 1;
                            const int bh = maxY - minY + 1;
                            const float ratio = static_cast<float>(bw) / static_cast<float>((std::max)(1, bh));
                            const float density = static_cast<float>(count) / static_cast<float>((std::max)(1, bw * bh));
                            if (static_cast<std::size_t>(count) < minPixels || bw < minButtonWidth || bh < minButtonHeight ||
                                bw > maxButtonWidth || bh > maxButtonHeight || ratio < 1.6f || ratio > 8.0f ||
                                density < 0.18f)
                                continue;
                            if (count > bestCount)
                            {
                                bestCount = count;
                                bestMinX = minX;
                                bestMaxX = maxX;
                                bestMinY = minY;
                                bestMaxY = maxY;
                            }
                        }
                    }
                    if (bestCount > 0)
                    {
                        POINT saved = {};
                        GetCursorPos(&saved);
                        const int clickX = x0 + (bestMinX + bestMaxX) / 2;
                        const int clickY = y0 + (bestMinY + bestMaxY) / 2;
                        SetCursorPos(clickX, clickY);
                        Sleep(35);
                        INPUT input[2] = {};
                        input[0].type = input[1].type = INPUT_MOUSE;
                        input[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
                        input[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
                        SendInput(1, &input[0], sizeof(INPUT));
                        Sleep(55);
                        SendInput(1, &input[1], sizeof(INPUT));
                        Sleep(55);
                        SetCursorPos(saved.x, saved.y);
                        nextScan = now + 3200;
                    }
                }
            }
            SelectObject(memoryDc, previous);
            DeleteObject(bitmap);
            DeleteDC(memoryDc);
            ReleaseDC(nullptr, screen);
        }
    }

    void ApplyMisc(const Memory& memory, HWND gameWindow) noexcept
    {
        RunAutoAccept(gameWindow);
        if (g_Options.All.CrosshairOnScope && frame.valid && frame.localAlive)
            RefreshCrosshairSettings(memory);
        if (!frame.valid)
        {
            RestoreRadar(memory);
            RestoreFovChanger(memory);
            RestoreAspectRatio(memory);
            return;
        }

        ApplyRevealRadar(memory);
        ApplyFovChanger(memory);
        ApplyAspectRatio(memory);
    }

    void RestoreMemoryEdits(const Memory& memory) noexcept
    {
        RestoreAllChams(memory);
        RestoreRadar(memory);
        RestoreFovChanger(memory);
        RestoreAspectRatio(memory);
        NoFlash::Restore(memory);
        ResetRemoteHelpers();
    }

    void StartAspectWriter(const Memory& memory) noexcept
    {
        if (g_aspectSpinRunning.exchange(true, std::memory_order_acq_rel))
            return;
        g_aspectSpinMemory = &memory;
        g_aspectSpinThread = std::thread(AspectWriterLoop);
    }

    void StopAspectWriter() noexcept
    {
        if (!g_aspectSpinRunning.exchange(false, std::memory_order_acq_rel))
            return;
        if (g_aspectSpinThread.joinable())
            g_aspectSpinThread.join();
        g_aspectSpinMemory = nullptr;
    }

    void ResetInputState() noexcept
    {
        Bhop::Shutdown();
        JumpBug::Shutdown();
        EdgeJump::Shutdown();
        NadeHelper::Shutdown();
        TriggerBot::Reset();
    }

    void StopInput() noexcept
    {
        frame = {};
        ResetInputState();
    }
}
