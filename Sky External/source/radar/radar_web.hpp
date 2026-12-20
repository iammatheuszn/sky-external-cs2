#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sky_radar
{
    struct Vec3
    {
        float x{};
        float y{};
        float z{};
    };

    struct Player
    {
        std::uint64_t id{};
        std::string name{};
        int team{};
        int hp{};
        int armor{};
        int money{};
        Vec3 origin{};
        Vec3 velocity{};
        Vec3 angles{};
        std::string weapon{};
        int ammo{};
        int maxAmmo{};
        bool helmet{};
        bool kit{};
        bool scoped{};
        bool visible{};
        bool spotted{};
        bool immune{};
        std::vector<std::string> loadout{};
    };

    struct Projectile
    {
        std::uint64_t id{};
        int kind{};
        Vec3 origin{};
        Vec3 velocity{};
        float remaining{};
        float effectRemaining{-1.0f};
        bool detonated{};
        bool smoke{};
        int bounces{};
        float spawn{};
        float detonate{};
        float expire{};
        std::vector<Vec3> firePoints{};
    };

    struct Frame
    {
        std::string map{};
        bool localAlive{};
        std::string localName{};
        int localTeam{};
        int localHealth{};
        Vec3 cameraOrigin{};
        Vec3 cameraAngles{};
        float cameraFov{90.0f};
        float gameTime{};
        std::vector<Player> players{};
        std::vector<Projectile> projectiles{};
        bool bombActive{};
        bool bombPlanted{};
        Vec3 bombOrigin{};
        float bombTime{};
        float bombDefuse{};
        bool bombDefusing{};
        int bombSite{};
        int bombDamage{-1};
    };

    struct Status
    {
        bool enabled{};
        bool inMatch{};
        bool supportedMap{};
        bool siteCreated{};
        bool sessionActive{};
        bool online{};
        std::string phase{"disabled"};
        std::string statusText{"Disabled"};
        std::string detail{};
        std::string map{};
        std::string publicUrl{};
        std::string localUrl{};
    };

    void SetEnabled(bool enabled);
    void Publish(const std::string& map, bool inMatch, Frame frame);
    void RequestOnline();
    Status GetStatus();
    bool CopyLink();
    void Shutdown();
}
