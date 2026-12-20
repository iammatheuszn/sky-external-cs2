#include "radar_web.hpp"

#include <Windows.h>
#include <json.hpp>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace sky_radar
{
namespace
{
    namespace fs = std::filesystem;
    using Clock = std::chrono::steady_clock;
    using json = nlohmann::json;

    constexpr UINT kRadarAssetsResourceId = 301;
    constexpr std::uint32_t kStateWriteIntervalMs = 50;
    constexpr std::uint32_t kStatusPollIntervalMs = 150;
    constexpr auto kStalePublishThreshold = std::chrono::milliseconds(2000);

    struct PackAsset
    {
        const std::uint8_t* data{};
        std::size_t size{};
    };

    struct MapAsset
    {
        std::string name{};
        std::uint32_t width{};
        std::uint32_t height{};
        float posX{};
        float posY{};
        float scale{};
        float lowerAltitudeMax{};
        bool hasLower{};
        PackAsset primary{};
        PackAsset lower{};
    };

    struct Pack
    {
        bool ok{};
        std::string error{"Radar assets unavailable"};
        std::vector<MapAsset> maps{};
        PackAsset html{};
        PackAsset font{};
        PackAsset helper{};
    };

    Pack g_pack{};
    std::once_flag g_packOnce{};

    class PackReader
    {
    public:
        PackReader(const std::uint8_t* data, const std::size_t size)
            : data_(data)
            , size_(size)
        {
        }

        bool bytes(void* destination, const std::size_t count)
        {
            if (count > remaining())
                return false;
            if (count)
                std::copy_n(data_ + offset_, count, static_cast<std::uint8_t*>(destination));
            offset_ += count;
            return true;
        }

        bool skip(const std::size_t count)
        {
            if (count > remaining())
                return false;
            offset_ += count;
            return true;
        }

        bool u8(std::uint8_t& value) { return bytes(&value, sizeof(value)); }

        bool u16(std::uint16_t& value)
        {
            std::uint8_t raw[2]{};
            if (!bytes(raw, sizeof(raw)))
                return false;
            value = static_cast<std::uint16_t>(raw[0] | (static_cast<std::uint16_t>(raw[1]) << 8));
            return true;
        }

        bool u32(std::uint32_t& value)
        {
            std::uint8_t raw[4]{};
            if (!bytes(raw, sizeof(raw)))
                return false;
            value = static_cast<std::uint32_t>(raw[0]) | (static_cast<std::uint32_t>(raw[1]) << 8) |
                (static_cast<std::uint32_t>(raw[2]) << 16) | (static_cast<std::uint32_t>(raw[3]) << 24);
            return true;
        }

        bool f32(float& value)
        {
            std::uint32_t raw{};
            if (!u32(raw))
                return false;
            std::memcpy(&value, &raw, sizeof(value));
            return true;
        }

        bool string(std::string& value)
        {
            std::uint16_t length{};
            if (!u16(length) || length > 256 || length > remaining())
                return false;
            value.resize(length);
            return length == 0 || bytes(value.data(), length);
        }

        bool asset(PackAsset& value)
        {
            std::uint32_t length{};
            if (!u32(length) || length > remaining())
                return false;
            value.data = length ? data_ + offset_ : nullptr;
            value.size = length;
            offset_ += length;
            return true;
        }

        [[nodiscard]] std::size_t remaining() const { return size_ - offset_; }

    private:
        const std::uint8_t* data_{};
        std::size_t size_{};
        std::size_t offset_{};
    };

    void LoadPackOnce()
    {
        Pack pack{};
        const HMODULE module = GetModuleHandleW(nullptr);
        const HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(kRadarAssetsResourceId), MAKEINTRESOURCEW(10));
        const HGLOBAL loaded = resource ? LoadResource(module, resource) : nullptr;
        const auto* base = loaded ? static_cast<const std::uint8_t*>(LockResource(loaded)) : nullptr;
        const DWORD size = resource ? SizeofResource(module, resource) : 0;
        if (!base || size < 12)
        {
            pack.error = "Radar asset pack is missing";
            g_pack = std::move(pack);
            return;
        }
        PackReader reader(base, size);
        char magic[8]{};
        if (!reader.bytes(magic, sizeof(magic)) || std::string_view(magic, 8) != "SKYRDR01")
        {
            pack.error = "Radar asset pack is invalid";
            g_pack = std::move(pack);
            return;
        }
        std::uint32_t mapCount{};
        if (!reader.u32(mapCount) || mapCount == 0 || mapCount > 128)
        {
            pack.error = "Radar map pack is invalid";
            g_pack = std::move(pack);
            return;
        }
        pack.maps.reserve(mapCount);
        for (std::uint32_t index = 0; index < mapCount; ++index)
        {
            MapAsset map{};
            std::uint8_t hasLower{};
            if (!reader.string(map.name) || !reader.u32(map.width) || !reader.u32(map.height) ||
                !reader.f32(map.posX) || !reader.f32(map.posY) || !reader.f32(map.scale) ||
                !reader.f32(map.lowerAltitudeMax) || !reader.u8(hasLower) || !reader.asset(map.primary) ||
                !reader.asset(map.lower))
            {
                pack.error = "Radar map pack is truncated";
                g_pack = std::move(pack);
                return;
            }
            map.hasLower = hasLower != 0;
            pack.maps.push_back(std::move(map));
        }
        if (!reader.asset(pack.html) || !reader.asset(pack.font) || !reader.asset(pack.helper) || pack.html.size == 0 ||
            pack.font.size == 0 || pack.helper.size == 0)
        {
            pack.error = "Radar web assets are missing";
            g_pack = std::move(pack);
            return;
        }
        pack.ok = true;
        pack.error.clear();
        g_pack = std::move(pack);
    }

    void EnsurePack()
    {
        std::call_once(g_packOnce, LoadPackOnce);
    }

    const MapAsset* FindMap(const std::string& normalized)
    {
        if (!g_pack.ok || normalized.empty())
            return nullptr;
        for (const auto& map : g_pack.maps)
        {
            if (map.name == normalized)
                return &map;
        }
        return nullptr;
    }

    std::string NormalizeMapName(std::string raw)
    {
        std::replace(raw.begin(), raw.end(), '\\', '/');
        const auto slash = raw.find_last_of('/');
        if (slash != std::string::npos)
            raw.erase(0, slash + 1);
        if (const auto dot = raw.find('.'); dot != std::string::npos)
            raw.resize(dot);
        std::string result{};
        result.reserve(raw.size());
        for (unsigned char value : raw)
        {
            if (value > 0x20 && value < 0x7f)
                result.push_back(static_cast<char>(std::tolower(value)));
        }
        return result;
    }

    fs::path RuntimeDirectory()
    {
        std::wstring base{};
        wchar_t buffer[MAX_PATH * 4]{};
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer,
            static_cast<DWORD>(std::size(buffer)));
        if (length > 0 && length < std::size(buffer))
            base.assign(buffer, length);
        else
        {
            const DWORD tempLength = GetTempPathW(static_cast<DWORD>(std::size(buffer)), buffer);
            if (tempLength > 0 && tempLength < std::size(buffer))
                base.assign(buffer, tempLength);
        }
        return fs::path(base) / L"SkyExternal" / L"radar";
    }

    std::string ReadTextFile(const fs::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        if (!stream)
            return {};
        return std::string(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    }

    bool WriteFileAtomic(const fs::path& path, const std::string_view data)
    {
        std::error_code error{};
        if (!path.parent_path().empty())
            fs::create_directories(path.parent_path(), error);
        fs::path temporary = path;
        temporary += L".tmp";
        const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
            FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return false;
        bool ok = true;
        std::size_t offset = 0;
        while (offset < data.size())
        {
            const DWORD chunk = static_cast<DWORD>((std::min)(data.size() - offset, static_cast<std::size_t>(1 << 20)));
            DWORD written = 0;
            if (!WriteFile(file, data.data() + offset, chunk, &written, nullptr) || written == 0)
            {
                ok = false;
                break;
            }
            offset += written;
        }
        if (ok && !FlushFileBuffers(file))
            ok = false;
        CloseHandle(file);
        if (!ok)
        {
            DeleteFileW(temporary.c_str());
            return false;
        }
        if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(temporary.c_str());
            return false;
        }
        return true;
    }

    bool EnsureFileMatches(const fs::path& path, const PackAsset& asset)
    {
        std::error_code error{};
        const auto size = fs::file_size(path, error);
        if (!error && size == asset.size)
            return true;
        return WriteFileAtomic(path, std::string_view(reinterpret_cast<const char*>(asset.data), asset.size));
    }

    bool EnsureMapFiles(const fs::path& runtime, const MapAsset& map)
    {
        const auto primary = runtime / ("overview-" + map.name + "-primary.png");
        if (!EnsureFileMatches(primary, map.primary))
            return false;
        if (map.hasLower && map.lower.size)
        {
            const auto lower = runtime / ("overview-" + map.name + "-lower.png");
            if (!EnsureFileMatches(lower, map.lower))
                return false;
        }
        return true;
    }

    const char* StatusText(const std::string& phase)
    {
        if (phase == "disabled")
            return "Disabled";
        if (phase == "waiting")
            return "Waiting for match";
        if (phase == "unsupported")
            return "Unsupported map";
        if (phase == "offline")
            return "Offline";
        if (phase == "starting")
            return "Starting...";
        if (phase == "online")
            return "Online";
        if (phase == "reconnecting")
            return "Reconnecting...";
        if (phase == "tunnel_error")
            return "Tunnel error";
        if (phase == "error")
            return "Error";
        if (phase == "stopped")
            return "Stopped";
        return "Offline";
    }

    float SafeFloat(const float value)
    {
        return std::isfinite(value) ? value : 0.0f;
    }

    json JsonVec(const Vec3& value)
    {
        return json::array({SafeFloat(value.x), SafeFloat(value.y), SafeFloat(value.z)});
    }

    std::string EncodeState(const Frame& frame, const MapAsset& map, const std::uint64_t sequence)
    {
        const bool lower = map.hasLower && SafeFloat(frame.cameraOrigin.z) <= map.lowerAltitudeMax;
        const auto timestamp = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        json document;
        document["version"] = 2;
        document["sequence"] = sequence;
        document["timestamp_us"] = timestamp;
        document["connected"] = true;
        document["map"] = map.name;
        document["layer"] = lower ? "lower" : "primary";
        document["camera"] = {
            {"origin", JsonVec(frame.cameraOrigin)},
            {"angles", JsonVec(frame.cameraAngles)},
            {"fov", SafeFloat(frame.cameraFov)},
        };
        document["game_time"] = SafeFloat(frame.gameTime);
        document["local"] = {
            {"name", frame.localName},
            {"team", frame.localTeam},
            {"alive", frame.localAlive},
            {"hp", frame.localHealth},
            {"origin", JsonVec(frame.cameraOrigin)},
            {"angles", JsonVec(frame.cameraAngles)},
        };

        json players = json::array();
        for (const auto& player : frame.players)
        {
            json entry;
            entry["id"] = player.id;
            entry["name"] = player.name;
            entry["team"] = player.team;
            entry["hp"] = player.hp;
            entry["armor"] = player.armor;
            entry["origin"] = JsonVec(player.origin);
            entry["velocity"] = JsonVec(player.velocity);
            entry["angles"] = JsonVec(player.angles);
            entry["weapon"] = player.weapon;
            entry["ammo"] = player.ammo;
            entry["max_ammo"] = player.maxAmmo;
            entry["money"] = player.money;
            entry["helmet"] = player.helmet;
            entry["kit"] = player.kit;
            entry["scoped"] = player.scoped;
            entry["loadout"] = player.loadout;
            entry["visible"] = player.visible;
            entry["spotted"] = player.spotted;
            entry["immune"] = player.immune;
            players.push_back(std::move(entry));
        }
        document["players"] = std::move(players);

        json projectiles = json::array();
        for (const auto& projectile : frame.projectiles)
        {
            json fires = json::array();
            for (const auto& point : projectile.firePoints)
                fires.push_back(JsonVec(point));
            json entry;
            entry["id"] = projectile.id;
            entry["kind"] = projectile.kind;
            entry["origin"] = JsonVec(projectile.origin);
            entry["velocity"] = JsonVec(projectile.velocity);
            entry["remaining"] = SafeFloat(projectile.remaining);
            entry["effect_remaining"] = SafeFloat(projectile.effectRemaining);
            entry["detonated"] = projectile.detonated;
            entry["smoke"] = projectile.smoke;
            entry["bounces"] = projectile.bounces;
            entry["spawn"] = SafeFloat(projectile.spawn);
            entry["detonate"] = SafeFloat(projectile.detonate);
            entry["expire"] = SafeFloat(projectile.expire);
            entry["fire_points"] = std::move(fires);
            entry["trajectory"] = json::array();
            projectiles.push_back(std::move(entry));
        }
        document["projectiles"] = std::move(projectiles);

        document["bomb"] = {
            {"active", frame.bombActive || frame.bombPlanted},
            {"planted", frame.bombPlanted},
            {"origin", JsonVec(frame.bombOrigin)},
            {"time", SafeFloat(frame.bombTime)},
            {"defusing", frame.bombDefusing},
            {"defuse", SafeFloat(frame.bombDefuse)},
            {"site", frame.bombSite},
            {"damage", frame.bombDamage},
        };
        return document.dump(-1, ' ', false, json::error_handler_t::replace);
    }

    struct Session
    {
        bool active{};
        std::wstring id{};
        fs::path statusPath{};
        fs::path stopPath{};
        fs::path stateAPath{};
        fs::path stateBPath{};
        fs::path mapMetaPath{};
        fs::path fontPath{};
        fs::path htmlPath{};
        fs::path helperPath{};
        fs::path tunnelOutPath{};
        fs::path tunnelErrPath{};
        HANDLE process{};
        HANDLE job{};
        DWORD pid{};
        bool useSecondState{};
        std::uint64_t sequence{};
        Clock::time_point lastStateWrite{};
        Clock::time_point nextStatusPoll{};
        std::string helperStatus{};
        std::string helperError{};
        std::string publicUrl{};
        std::string localUrl{};
    };

    void DeleteSessionFiles(const Session& session)
    {
        std::error_code error{};
        for (const auto* path : {&session.statusPath, &session.stopPath, &session.stateAPath, &session.stateBPath,
                 &session.mapMetaPath, &session.fontPath, &session.tunnelOutPath, &session.tunnelErrPath})
        {
            if (!path->empty())
                fs::remove(*path, error);
        }
        const fs::path statusTemp = session.statusPath.wstring() + L".tmp";
        if (!session.statusPath.empty())
            fs::remove(statusTemp, error);
    }

    void CloseSessionHandles(Session& session)
    {
        if (session.process)
        {
            CloseHandle(session.process);
            session.process = nullptr;
        }
        if (session.job)
        {
            CloseHandle(session.job);
            session.job = nullptr;
        }
        session.active = false;
    }

    void StopSession(Session& session)
    {
        if (!session.active && !session.process && !session.job)
            return;
        if (!session.stopPath.empty())
            WriteFileAtomic(session.stopPath, "stop");
        if (session.process)
        {
            if (WaitForSingleObject(session.process, 350) != WAIT_OBJECT_0)
            {
                if (session.job)
                    TerminateJobObject(session.job, 0);
                else
                    TerminateProcess(session.process, 0);
                WaitForSingleObject(session.process, 500);
            }
        }
        if (session.job)
            TerminateJobObject(session.job, 0);
        CloseSessionHandles(session);
        DeleteSessionFiles(session);
        session.publicUrl.clear();
        session.localUrl.clear();
        session.helperStatus.clear();
        session.helperError.clear();
    }

    bool LaunchHelper(Session& session, const fs::path& runtime)
    {
        fs::path powershell{};
        wchar_t systemRoot[MAX_PATH]{};
        const DWORD rootLength = GetEnvironmentVariableW(L"SystemRoot", systemRoot, MAX_PATH);
        if (rootLength > 0 && rootLength < MAX_PATH)
        {
            const fs::path candidate = fs::path(systemRoot) / L"System32" / L"WindowsPowerShell" / L"v1.0" /
                L"powershell.exe";
            std::error_code error{};
            if (fs::exists(candidate, error))
                powershell = candidate;
        }
        const std::wstring executable = powershell.empty() ? L"powershell.exe" : powershell.wstring();
        std::wstring command = L"\"" + executable + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass "
            L"-WindowStyle Hidden -File \"" + session.helperPath.wstring() + L"\" -Root \"" + runtime.wstring() +
            L"\" -Runtime \"" + runtime.wstring() + L"\" -Session \"" + session.id + L"\" -HtmlFile \"" +
            session.htmlPath.wstring() + L"\"";

        HANDLE job = CreateJobObjectW(nullptr, nullptr);
        if (job)
        {
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION information{};
            information.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
            SetInformationJobObject(job, JobObjectExtendedLimitInformation, &information, sizeof(information));
        }

        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION process{};
        std::wstring mutableCommand = command;
        const DWORD flags = CREATE_SUSPENDED | CREATE_NO_WINDOW;
        const wchar_t* application = powershell.empty() ? nullptr : executable.c_str();
        if (!CreateProcessW(application, mutableCommand.data(), nullptr, nullptr, FALSE, flags, nullptr,
                runtime.c_str(), &startup, &process))
        {
            const DWORD error = GetLastError();
            if (job)
                CloseHandle(job);
            session.helperError = "PowerShell launch failed (" + std::to_string(error) + ")";
            return false;
        }
        if (job && !AssignProcessToJobObject(job, process.hProcess))
        {
            
            
        }
        ResumeThread(process.hThread);
        CloseHandle(process.hThread);
        session.process = process.hProcess;
        session.pid = process.dwProcessId;
        session.job = job;
        return true;
    }

    bool StartSession(Session& session, const MapAsset& map, const fs::path& runtime)
    {
        session = Session{};
        if (!g_pack.ok)
        {
            session.helperError = g_pack.error;
            return false;
        }
        std::error_code error{};
        fs::create_directories(runtime, error);
        if (error)
        {
            session.helperError = "Radar runtime folder unavailable";
            return false;
        }
        const fs::path helperFile = runtime / L"helper.ps1";
        const fs::path htmlFile = runtime / L"index.html";
        if (!EnsureFileMatches(helperFile, g_pack.helper) || !EnsureFileMatches(htmlFile, g_pack.html))
        {
            session.helperError = "Could not write web assets";
            return false;
        }
        if (!EnsureMapFiles(runtime, map))
        {
            session.helperError = "Could not write map assets";
            return false;
        }

        static std::atomic<std::uint64_t> sessionCounter{};
        session.id = L"sky-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) +
            L"-" + std::to_wstring(++sessionCounter);
        session.helperPath = helperFile;
        session.htmlPath = htmlFile;
        session.statusPath = runtime / (session.id + L"-status.json");
        session.stopPath = runtime / (session.id + L"-stop.flag");
        session.stateAPath = runtime / (session.id + L"-state-a.json");
        session.stateBPath = runtime / (session.id + L"-state-b.json");
        session.mapMetaPath = runtime / (session.id + L"-map-meta.json");
        session.fontPath = runtime / (session.id + L"-weapon-icons.ttf");
        session.tunnelOutPath = runtime / (session.id + L"-tunnel.out.log");
        session.tunnelErrPath = runtime / (session.id + L"-tunnel.err.log");

        if (!EnsureFileMatches(session.fontPath, g_pack.font))
        {
            session.helperError = "Could not write weapon font";
            DeleteSessionFiles(session);
            return false;
        }
        const json meta = {
            {"map", map.name},
            {"pos_x", map.posX},
            {"pos_y", map.posY},
            {"scale", map.scale},
            {"width", map.width},
            {"height", map.height},
            {"has_lower", map.hasLower},
            {"lower_altitude_max", map.lowerAltitudeMax},
        };
        if (!WriteFileAtomic(session.mapMetaPath, meta.dump()))
        {
            session.helperError = "Could not write map metadata";
            DeleteSessionFiles(session);
            return false;
        }

        if (!LaunchHelper(session, runtime))
        {
            CloseSessionHandles(session);
            DeleteSessionFiles(session);
            return false;
        }
        session.active = true;
        session.helperStatus = "starting";
        session.lastStateWrite = Clock::time_point{};
        session.nextStatusPoll = Clock::now() + std::chrono::milliseconds(120);
        return true;
    }

    void PollStatus(Session& session)
    {
        if (session.statusPath.empty())
            return;
        const std::string text = ReadTextFile(session.statusPath);
        if (text.empty())
            return;
        const json status = json::parse(text, nullptr, false);
        if (status.is_discarded() || !status.is_object())
            return;
        const auto stringField = [&status](const char* key) -> std::string
        {
            const auto found = status.find(key);
            if (found != status.end() && found->is_string())
                return found->get<std::string>();
            return {};
        };
        std::string helperStatus = stringField("status");
        if (helperStatus.empty())
            return;
        session.helperStatus = std::move(helperStatus);
        session.helperError = stringField("error");
        session.localUrl = stringField("local_url");
        session.publicUrl = stringField("public_url");
    }

    class RadarWeb
    {
    public:
        void SetEnabled(const bool enabled)
        {
            const bool previous = enabled_.exchange(enabled, std::memory_order_acq_rel);
            if (enabled)
                EnsureThread();
            if (previous != enabled)
                cv_.notify_all();
        }

        void Publish(const std::string& map, const bool inMatch, Frame frame)
        {
            if (!started_.load(std::memory_order_acquire))
                return;
            auto next = std::make_shared<Frame>(std::move(frame));
            {
                std::scoped_lock lock(mutex_);
                rawMap_ = map;
                inMatch_ = inMatch;
                latestFrame_ = std::move(next);
                lastPublish_ = Clock::now();
                ++serial_;
            }
            cv_.notify_all();
        }

        void RequestOnline()
        {
            if (!enabled_.load(std::memory_order_acquire))
                return;
            EnsureThread();
            {
                std::scoped_lock lock(mutex_);
                pendingOnline_ = true;
            }
            cv_.notify_all();
        }

        Status GetStatus()
        {
            std::scoped_lock lock(mutex_);
            Status result = status_;
            result.enabled = enabled_.load(std::memory_order_acquire);
            if (!result.enabled)
            {
                result.online = false;
                result.sessionActive = false;
                result.phase = "disabled";
                result.statusText = "Disabled";
                result.publicUrl.clear();
                result.localUrl.clear();
            }
            return result;
        }

        bool CopyLink()
        {
            std::string url{};
            {
                std::scoped_lock lock(mutex_);
                if (status_.online && !status_.publicUrl.empty())
                    url = status_.publicUrl;
            }
            return !url.empty() && CopyToClipboard(url);
        }

        void Shutdown()
        {
            std::thread worker{};
            {
                std::scoped_lock lock(lifecycleMutex_);
                if (shutdownDone_)
                    return;
                stop_.store(true, std::memory_order_release);
                cv_.notify_all();
                if (thread_.joinable())
                    worker = std::move(thread_);
                else
                {
                    shutdownDone_ = true;
                    started_.store(false, std::memory_order_release);
                    return;
                }
            }
            if (worker.joinable())
                worker.join();
            {
                std::scoped_lock lock(lifecycleMutex_);
                shutdownDone_ = true;
                started_.store(false, std::memory_order_release);
            }
        }

    private:
        void EnsureThread()
        {
            std::scoped_lock lock(lifecycleMutex_);
            if (started_ || shutdownDone_)
                return;
            stop_.store(false, std::memory_order_release);
            started_.store(true, std::memory_order_release);
            thread_ = std::thread([this] { ThreadMain(); });
        }

        void PublishStatus(Status status)
        {
            status.statusText = StatusText(status.phase);
            std::scoped_lock lock(mutex_);
            status_ = std::move(status);
        }

        void UpdateSession(Session& session, const MapAsset& map, const std::shared_ptr<const Frame>& frame,
            std::string& phase, std::string& detail)
        {
            const auto now = Clock::now();
            if (now >= session.nextStatusPoll)
            {
                session.nextStatusPoll = now + std::chrono::milliseconds(kStatusPollIntervalMs);
                PollStatus(session);
                if (!session.helperStatus.empty())
                {
                    if (session.helperStatus == "public-ready" && !session.publicUrl.empty())
                    {
                        phase = "online";
                        detail.clear();
                    }
                    else if (session.helperStatus == "reconnecting-tunnel")
                    {
                        phase = "reconnecting";
                        detail = session.helperError;
                    }
                    else if (session.helperStatus == "local-only")
                    {
                        phase = "tunnel_error";
                        detail = session.helperError.empty() ? "Public tunnel unavailable" : session.helperError;
                    }
                    else if (session.helperStatus == "error")
                    {
                        phase = "error";
                        detail = session.helperError.empty() ? "Server error" : session.helperError;
                    }
                    else if (session.helperStatus == "stopped")
                    {
                        phase = "stopped";
                        detail.clear();
                    }
                    else
                    {
                        phase = "starting";
                        detail.clear();
                    }
                }
            }

            if (session.process && WaitForSingleObject(session.process, 0) == WAIT_OBJECT_0)
            {
                PollStatus(session);
                if (session.helperStatus == "error")
                {
                    phase = "error";
                    detail = session.helperError.empty() ? "Server error" : session.helperError;
                }
                else if (session.helperStatus == "stopped")
                {
                    phase = "stopped";
                    detail.clear();
                }
                else if (session.helperStatus == "local-only")
                {
                    phase = "tunnel_error";
                    detail = session.helperError.empty() ? "Public tunnel unavailable" : session.helperError;
                }
                else
                {
                    phase = "error";
                    detail = "Server stopped unexpectedly";
                }
                CloseSessionHandles(session);
                DeleteSessionFiles(session);
                return;
            }

            if (frame && (session.lastStateWrite == Clock::time_point{} ||
                             now - session.lastStateWrite >= std::chrono::milliseconds(kStateWriteIntervalMs)))
            {
                session.lastStateWrite = now;
                const std::string payload = EncodeState(*frame, map, ++session.sequence);
                const fs::path& target = session.useSecondState ? session.stateBPath : session.stateAPath;
                session.useSecondState = !session.useSecondState;
                if (!WriteFileAtomic(target, payload))
                {
                    phase = "error";
                    detail = "State write failed";
                    StopSession(session);
                    return;
                }
            }

            if (phase == "error" && session.active)
            {
                StopSession(session);
            }
        }

        void ThreadMain() noexcept
        {
            EnsurePack();
            Session session{};
            bool matchActive{};
            bool siteCreated{};
            std::string matchMap{};
            std::string phase = enabled_.load(std::memory_order_acquire) ? "waiting" : "disabled";
            std::string detail{};
            std::uint64_t seenSerial{};

            while (!stop_.load(std::memory_order_acquire))
            {
                bool enabled{};
                bool inMatch{};
                bool onlineRequested{};
                std::string rawMap{};
                std::shared_ptr<const Frame> frame{};
                Clock::time_point lastPublish{};
                {
                    std::unique_lock lock(mutex_);
                    cv_.wait_for(lock, std::chrono::milliseconds(8), [this, seenSerial]
                    {
                        return stop_.load(std::memory_order_acquire) || pendingOnline_ || serial_ != seenSerial;
                    });
                    if (stop_.load(std::memory_order_acquire))
                        break;
                    seenSerial = serial_;
                    enabled = enabled_.load(std::memory_order_acquire);
                    inMatch = inMatch_;
                    rawMap = rawMap_;
                    frame = latestFrame_;
                    lastPublish = lastPublish_;
                    onlineRequested = pendingOnline_;
                    pendingOnline_ = false;
                }

                const std::string normalized = NormalizeMapName(rawMap);
                const MapAsset* map = FindMap(normalized);
                const auto now = Clock::now();
                const bool stale = inMatch && lastPublish != Clock::time_point{} &&
                    now - lastPublish > kStalePublishThreshold;
                if (stale)
                    inMatch = false;

                try
                {
                    if (!inMatch)
                    {
                        if (matchActive)
                        {
                            StopSession(session);
                            matchActive = false;
                            siteCreated = false;
                            matchMap.clear();
                        }
                        phase = enabled ? "waiting" : "disabled";
                        detail.clear();
                    }
                    else if (!matchActive || normalized != matchMap)
                    {
                        StopSession(session);
                        matchActive = true;
                        matchMap = normalized;
                        siteCreated = false;
                        phase = "offline";
                        detail.clear();
                    }

                    if (inMatch && matchActive)
                    {
                        if (!enabled)
                        {
                            if (session.active || phase == "starting" || phase == "online" ||
                                phase == "reconnecting" || phase == "tunnel_error")
                                StopSession(session);
                            phase = "disabled";
                            detail.clear();
                        }
                        else if (!map)
                        {
                            if (session.active)
                                StopSession(session);
                            phase = "unsupported";
                            detail.clear();
                        }
                        else
                        {
                            if (onlineRequested && !siteCreated && !session.active)
                            {
                                siteCreated = true;
                                phase = "starting";
                                detail.clear();
                                const fs::path runtime = RuntimeDirectory();
                                if (!StartSession(session, *map, runtime))
                                {
                                    phase = "error";
                                    detail = session.helperError.empty() ? "Server launch failed" : session.helperError;
                                }
                            }
                            if (session.active)
                            {
                                UpdateSession(session, *map, frame, phase, detail);
                            }
                            else if (!siteCreated)
                            {
                                phase = "offline";
                                detail.clear();
                            }
                            else if (phase != "error" && phase != "stopped" && phase != "tunnel_error")
                            {
                                phase = "stopped";
                            }
                        }
                    }
                }
                catch (const std::exception& exception)
                {
                    StopSession(session);
                    phase = "error";
                    detail = exception.what();
                }
                catch (...)
                {
                    StopSession(session);
                    phase = "error";
                    detail = "Radar runtime error";
                }

                Status next{};
                next.enabled = enabled;
                next.inMatch = inMatch;
                next.supportedMap = map != nullptr;
                next.siteCreated = siteCreated;
                next.sessionActive = session.active;
                next.phase = phase;
                next.detail = detail;
                next.map = normalized;
                if (session.active)
                {
                    next.publicUrl = session.publicUrl;
                    next.localUrl = session.localUrl;
                }
                next.online = session.active && phase == "online" && !next.publicUrl.empty();
                PublishStatus(std::move(next));
            }

            StopSession(session);
            Status finalStatus{};
            finalStatus.enabled = enabled_.load(std::memory_order_acquire);
            finalStatus.phase = finalStatus.enabled ? "waiting" : "disabled";
            PublishStatus(std::move(finalStatus));
        }

        static bool CopyToClipboard(const std::string& text)
        {
            if (text.empty())
                return false;
            const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            if (length <= 0)
                return false;
            std::wstring wide(static_cast<std::size_t>(length), L'\0');
            if (MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length) <= 0)
                return false;
            for (int attempt = 0; attempt < 5; ++attempt)
            {
                if (!OpenClipboard(nullptr))
                {
                    Sleep(5);
                    continue;
                }
                EmptyClipboard();
                const std::size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
                HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
                if (!memory)
                {
                    CloseClipboard();
                    return false;
                }
                void* destination = GlobalLock(memory);
                if (!destination)
                {
                    GlobalFree(memory);
                    CloseClipboard();
                    return false;
                }
                std::memcpy(destination, wide.c_str(), bytes);
                GlobalUnlock(memory);
                if (!SetClipboardData(CF_UNICODETEXT, memory))
                {
                    GlobalFree(memory);
                    CloseClipboard();
                    return false;
                }
                CloseClipboard();
                return true;
            }
            return false;
        }

        std::atomic<bool> enabled_{false};
        std::atomic<bool> started_{false};
        std::atomic<bool> stop_{false};
        std::mutex lifecycleMutex_;
        bool shutdownDone_{};
        std::thread thread_{};
        std::mutex mutex_{};
        std::condition_variable cv_{};
        std::string rawMap_{};
        bool inMatch_{};
        std::shared_ptr<const Frame> latestFrame_{};
        Clock::time_point lastPublish_{};
        std::uint64_t serial_{};
        bool pendingOnline_{};
        Status status_{};
    };

    RadarWeb g_radar;
}

void SetEnabled(const bool enabled)
{
    g_radar.SetEnabled(enabled);
}

void Publish(const std::string& map, const bool inMatch, Frame frame)
{
    g_radar.Publish(map, inMatch, std::move(frame));
}

void RequestOnline()
{
    g_radar.RequestOnline();
}

Status GetStatus()
{
    return g_radar.GetStatus();
}

bool CopyLink()
{
    return g_radar.CopyLink();
}

void Shutdown()
{
    g_radar.Shutdown();
}
}
