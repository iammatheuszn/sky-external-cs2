#include "aimbot.h"
#include "frame.h"
#include "../globals/globals.h"
#include "../offsets/offsets.h"
#include "Options.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace features
{
    namespace
    {
        bool IsDown(int vk) noexcept
        {
            return vk > 0 && vk < 256 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        }
    }

    void Aimbot::Run(const Memory& memory) noexcept
    {
        auto& options = g_Options.All;
        const bool bindValid = options.AimBind > 0 && options.AimBind < 256;
        static bool previousDown = false;
        const bool down = bindValid && IsDown(options.AimBind);
        if (!options.EnableAimbot)
        {
            options.aimToggled = false;
            previousDown = down;
            return;
        }
        if (options.aimType == 1 && bindValid && down && !previousDown)
            options.aimToggled = !options.aimToggled;
        if (options.aimType != 1)
            options.aimToggled = false;
        previousDown = down;

        const bool active = options.aimType == 1 ? (!bindValid || options.aimToggled) : (!bindValid || down);
        if (!active || !frame.valid || !frame.inputAllowed)
            return;

        const ImVec2 display = ImGui::GetIO().DisplaySize;
        const ImVec2 center(display.x * 0.5f, display.y * 0.5f);
        constexpr int jointHead = 7;
        constexpr int jointNeck = 6;
        constexpr int jointSpine3 = 5;
        const int bone = options.hitboxtarget == 0 ? jointHead :
            (options.hitboxtarget == 1 ? jointNeck : jointSpine3);
        const float maxDistance = static_cast<float>(std::clamp(options.aimMaxDistance, 10, 1000));
        float bestDistance = static_cast<float>(std::clamp(options.fov, 5, 500));
        const PlayerSample* target = nullptr;
        Vector3 targetPoint;
        for (std::size_t index = 0; index < frame.count; ++index)
        {
            const auto& player = frame.players[index];
            if (player.teammate && !options.aimTeamTarget)
                continue;
            if (player.distance > maxDistance)
                continue;
            Vector3 point = player.origin;
            if (player.bonesValid)
                point = player.bones[bone].position;
            else
                point.z += options.hitboxtarget == 0 ? 64.0f : (options.hitboxtarget == 1 ? 56.0f : 48.0f);
            ImVec2 screen;
            if (!Project(point, screen))
                continue;
            if (options.aimVisibleOnly && !IsPlayerVisible(memory, player.pawn, point))
                continue;
            const float dx = (screen.x - center.x) / FovHorizontalStretch;
            const float dy = screen.y - center.y;
            const float distance = std::hypot(dx, dy);
            if (distance < bestDistance)
            {
                bestDistance = distance;
                target = &player;
                targetPoint = point;
            }
        }
        if (!target)
            return;
        const Vector3 direction = targetPoint - frame.eye;
        const float horizontal = std::hypot(direction.x, direction.y);
        if (horizontal < 0.001f)
            return;
        constexpr float degrees = 180.0f / std::numbers::pi_v<float>;
        Vector3 desired(-std::atan2(direction.z, horizontal) * degrees, std::atan2(direction.y, direction.x) * degrees, 0);
        const float smoothX = static_cast<float>(std::clamp(options.smoothingX, 1, 20));
        const float smoothY = static_cast<float>(std::clamp(options.smoothingY, 1, 20));
        const float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
        const float responseYaw = 1.0f - std::exp(-60.0f * dt / smoothX);
        const float responsePitch = 1.0f - std::exp(-60.0f * dt / smoothY);
        Vector3 result = frame.angles;
        result.x = std::clamp(result.x + (desired.x - result.x) * responsePitch, -89.0f, 89.0f);
        result.y = std::remainder(result.y + std::remainder(desired.y - result.y, 360.0f) * responseYaw, 360.0f);
        result.z = 0;
        std::uintptr_t currentPawn = 0;
        if (Finite(result) && memory.TryRead(globals::client + offsets::dwLocalPlayerPawn, currentPawn) &&
            currentPawn == frame.localPawn && memory.Write(globals::client + offsets::dwViewAngles, result))
            frame.angles = result;
    }
}
