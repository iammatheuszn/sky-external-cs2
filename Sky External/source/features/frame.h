#pragma once
#include "../memory/memory.h"
#include "imgui.h"
#include <array>
#include <cstdint>
#include <optional>

namespace features
{
    struct Vector3
    {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;

        Vector3 operator+(const Vector3& other) const noexcept { return { x + other.x, y + other.y, z + other.z }; }
        Vector3 operator-(const Vector3& other) const noexcept { return { x - other.x, y - other.y, z - other.z }; }
        Vector3 operator*(float scalar) const noexcept { return { x * scalar, y * scalar, z * scalar }; }
        Vector3& operator+=(const Vector3& other) noexcept
        {
            x += other.x;
            y += other.y;
            z += other.z;
            return *this;
        }
    };

    struct BoneTransform
    {
        Vector3 position;
        float scale;
        std::array<float, 4> rotation;
    };
    static_assert(sizeof(BoneTransform) == 32);

    enum class WorldKind : int
    {
        PlantedC4 = 0,
        DroppedC4,
        Weapon,
        Chicken,
        Hostage,
        Grenade
    };

    struct PlayerSample
    {
        std::uintptr_t pawn = 0;
        std::uintptr_t controller = 0;
        int health = 0;
        int armor = 0;
        int money = 0;
        std::uint8_t team = 0;
        Vector3 origin;
        std::array<BoneTransform, 128> bones = {};
        bool bonesValid = false;
        std::array<char, 128> name = {};
        std::uint16_t weapon = 0;
        float distance = 0.0f;
        bool teammate = false;
        bool spotted = true;
        bool spottedKnown = false;
        bool visible = true;
        bool helmet = false;
        bool defuser = false;
        bool scoped = false;
        bool defusing = false;
        bool flashed = false;
        bool invulnerable = false;
        int ping = 0;
        Vector3 eyeAngles;
        bool eyeAnglesValid = false;
        int ammo = -1;
        int maxAmmo = 0;
        bool pinPulled = false;
        Vector3 velocity;
        bool velocityValid = false;
    };

    struct WorldSample
    {
        std::uintptr_t entity = 0;
        WorldKind kind = WorldKind::Weapon;
        std::uint16_t item = 0;
        std::array<char, 48> tag = {};
        Vector3 origin;
        bool valid = false;
        int ammo = -1;
        int maxAmmo = 0;
        float spawnTime = 0.0f;
        float detonateTime = 0.0f;
        float expireTime = 0.0f;
        int effectTickBegin = 0;
        bool smokeActive = false;
        bool detonated = false;
        bool inferno = false;
    };

    struct GameFrame
    {
        bool valid = false;
        bool inputAllowed = false;
        DWORD processId = 0;
        std::uintptr_t localPawn = 0;
        std::uintptr_t localController = 0;
        std::uintptr_t entityList = 0;
        std::uint8_t team = 0;
        Vector3 eye;
        Vector3 localOrigin;
        Vector3 angles;
        std::optional<Vector3> punch;
        std::array<std::array<float, 4>, 4> matrix = {};
        std::array<PlayerSample, 64> players = {};
        std::size_t count = 0;
        int shots = 0;
        int crosshairIndex = -1;
        int gameFps = 0;
        std::uint16_t localWeapon = 0;
        float flash = 0;
        bool flashKnown = false;
        float simulationTime = 0;
        std::uint32_t flags = 0;
        Vector3 velocity;
        bool velocityValid = false;
        bool motionValid = false;
        int localHealth = 0;
        int localArmor = 0;
        int localMoney = 0;
        bool localAlive = false;
        bool scoped = false;
        int localAmmo = -1;
        int localMaxAmmo = 0;
        std::uintptr_t localWeaponEntity = 0;
        std::uintptr_t localWeaponVData = 0;
        float gameTime = 0.0f;
        char mapName[64] = {};
        bool throwAllowed = true;
        bool buying = false;

        
        bool bombValid = false;
        bool bombTicking = false;
        float bombTimeLeft = 0.0f;
        int bombSite = 0;
        bool bombDefused = false;
        bool bombDefusing = false;
        float bombDefuseLeft = 0.0f;
        float bombDamage = 0.0f;
        Vector3 bombOrigin;

        
        std::array<WorldSample, 256> world = {};
        std::size_t worldCount = 0;

        
        std::array<std::array<char, 64>, 16> spectators = {};
        std::size_t spectatorCount = 0;
    };

    inline GameFrame frame;
    inline constexpr std::ptrdiff_t BoneCacheOffset = 0x80;
    inline constexpr float FovHorizontalStretch = 1.15f;

    struct PanelPosition
    {
        float x = 0.0f;
        float y = 0.0f;
        bool valid = false;
    };

    struct PanelPositions
    {
        PanelPosition watermark;
        PanelPosition featuresList;
        PanelPosition spectatorList;
        PanelPosition bomb;
    };

    PanelPositions GetPanelPositions() noexcept;
    void SetPanelPositions(const PanelPositions& positions) noexcept;

    bool Finite(const Vector3& value) noexcept;
    bool Project(const Vector3& world, ImVec2& screen) noexcept;
    std::uintptr_t EntityAt(const Memory& memory, std::uint32_t handle, bool serial = true) noexcept;
    void SampleFrame(const Memory& memory, bool visible, bool inputAllowed) noexcept;
    void DrawPlayers();
    void DrawWorld();
    void DrawScreenOverlays();
    bool IsPlayerVisible(const Memory& memory, std::uintptr_t targetPawn, const Vector3& point) noexcept;
    bool TraceWorldRay(const Memory& memory, const Vector3& from, const Vector3& to, bool& hit) noexcept;
    void ApplyChams(const Memory& memory) noexcept;
    void ApplyMisc(const Memory& memory, HWND gameWindow) noexcept;
    void RestoreMemoryEdits(const Memory& memory) noexcept;
    void StartAspectWriter(const Memory& memory) noexcept;
    void StopAspectWriter() noexcept;
    void ResetInputState() noexcept;
    void StopInput() noexcept;

    float EstimateWeaponDamage(std::uint16_t item, float distanceMeters, bool throughWall) noexcept;
    const char* WeaponShortLabel(std::uint16_t item) noexcept;
    const char* WeaponFullName(std::uint16_t item) noexcept;
    const char* KeyName(int vk) noexcept;
}
