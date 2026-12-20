#include <stdafx.hpp>
#include "vesta_bridge.h"
#include "vesta_options.hpp"
#include "inter_font.hpp"
#include <features/aimbot/aimbot.hpp>
#include <features/chams/renderer.hpp>
#include <features/chams/mesh_cache.hpp>
#include <features/misc/auto_stop.hpp>
#include <features/misc/misc.hpp>
#include <features/visuals/visuals.hpp>
#include <game/state/services.hpp>
#include <game/state/level.hpp>
#include <game/state/constants.hpp>
#include <game/memory/bound_services.hpp>
#include <game/memory/remote_pointer.hpp>
#include <foundation/identity.hpp>
#include "Options.hpp"
#include "radar/radar_web.hpp"
#include <platform/windows/input.hpp>
#include <platform/windows/storage.hpp>
#include <render/presentation.hpp>
#include <render/text/esp_text.hpp>
#include <resources/fonts/notosans_medium.hpp>
#include <resources/fonts/weapons.hpp>
#include <simulation/collision.hpp>
#include <condition_variable>
#include <cstdio>
#include <stop_token>
#include <wrl/client.h>
#include <imgui_internal.h>
#include <misc/freetype/imgui_freetype.h>

namespace sky_vesta
{
namespace
{
    using Clock = std::chrono::steady_clock;
    thread_local bool teammatePass = false;
    std::atomic<bool> shutdownComplete{};

    struct Scene
    {
        HWND gameWindow{};
        bool visible{};
        bool inputReady{};
        bool menuOpen{true};
        std::string map;
        Clock::time_point sampled{};
    };

    std::string ReadLocalPlayerName(const std::uintptr_t controller)
    {
        if (!controller)
            return {};
        static std::uintptr_t cachedController{};
        static std::string cachedName{};
        static Clock::time_point nextRefresh{};
        const auto now = Clock::now();
        if (controller == cachedController && now < nextRefresh)
            return cachedName;
        cachedController = controller;
        nextRefresh = now + std::chrono::seconds(1);
        const auto offset = SCHEMA("CCSPlayerController", "m_sSanitizedPlayerName"_id);
        if (!offset)
            return cachedName;
        const auto& process = game::bound_memory().process;
        const auto pointer = process.load<std::uintptr_t>(controller + offset);
        if (!pointer)
            return cachedName;
        auto name = process.load_text(pointer, 128);
        if (!name.empty())
            cachedName = std::move(name);
        return cachedName;
    }

    bool MatchEndedByGameRules()
    {
        static Clock::time_point nextCheck{};
        static std::uintptr_t proxy{};
        static bool ended{};
        const auto now = Clock::now();
        if (now < nextCheck)
            return ended;
        nextCheck = now + std::chrono::milliseconds(200);
        ended = false;
        const auto proxyOffset = SCHEMA("C_CSGameRulesProxy", "m_pGameRules"_id);
        const auto phaseOffset = SCHEMA("C_CSGameRules", "m_gamePhase"_id);
        if (!proxyOffset || !phaseOffset)
            return false;
        const auto& process = game::bound_memory().process;
        std::uintptr_t rules = proxy ? process.load<std::uintptr_t>(proxy + proxyOffset) : 0;
        if (!game::is_user_pointer(rules) || !process.load<std::uintptr_t>(rules))
        {
            proxy = 0;
            if (const auto entities = game::entity_index().all())
            {
                for (const auto& entity : *entities)
                {
                    if (entity.schema_id != "C_CSGameRulesProxy"_id)
                        continue;
                    const auto candidate = process.load<std::uintptr_t>(entity.ptr + proxyOffset);
                    if (game::is_user_pointer(candidate) && process.load<std::uintptr_t>(candidate))
                    {
                        proxy = entity.ptr;
                        rules = candidate;
                        break;
                    }
                }
            }
        }
        if (game::is_user_pointer(rules))
            ended = process.load<std::int32_t>(rules + phaseOffset) == 5;
        return ended;
    }

    sky_radar::Frame BuildRadarFrame(const std::string& map)
    {
        sky_radar::Frame frame{};
        frame.map = map;
        frame.localAlive = game::local_player().alive();
        frame.localTeam = game::local_player().team();
        frame.localHealth = game::local_player().health();
        frame.gameTime = game::local_player().game_time();
        frame.localName = ReadLocalPlayerName(game::local_player().controller());

        foundation::vec3 cameraOrigin{};
        foundation::vec3 cameraAngles{};
        if (!game::camera().sample(cameraOrigin, cameraAngles))
        {
            cameraOrigin = game::camera().origin();
            cameraAngles = game::camera().angles();
        }
        float fov = game::camera().fov();
        if (!std::isfinite(fov) || fov <= 0.0f || fov >= 180.0f)
            fov = 90.0f;
        frame.cameraOrigin = {cameraOrigin.x, cameraOrigin.y, cameraOrigin.z};
        frame.cameraAngles = {cameraAngles.x, cameraAngles.y, cameraAngles.z};
        frame.cameraFov = fov;

        if (const auto players = game::world().players())
        {
            frame.players.reserve(players->size());
            for (const auto& player : *players)
            {
                sky_radar::Player entry{};
                entry.id = player.pawn_handle;
                entry.name = player.display_name;
                entry.team = player.team;
                entry.hp = player.health;
                entry.armor = player.armor;
                entry.money = player.money;
                entry.origin = {player.origin.x, player.origin.y, player.origin.z};
                entry.velocity = {player.velocity.x, player.velocity.y, player.velocity.z};
                entry.angles = {player.eye_angles.x, player.eye_angles.y, player.eye_angles.z};
                entry.weapon = player.weapon.name;
                entry.ammo = player.weapon.ammo;
                entry.maxAmmo = player.weapon.max_ammo;
                entry.helmet = player.has_helmet;
                entry.kit = player.has_defuser;
                entry.scoped = player.is_scoped;
                entry.visible = player.is_visible;
                entry.spotted = player.is_spotted;
                entry.immune = player.invulnerable;
                entry.loadout = player.loadout;
                frame.players.push_back(std::move(entry));
            }
        }

        if (const auto projectiles = game::world().projectiles())
        {
            frame.projectiles.reserve(projectiles->size());
            for (const auto& projectile : *projectiles)
            {
                sky_radar::Projectile entry{};
                entry.id = static_cast<std::uint64_t>(projectile.entity);
                entry.kind = static_cast<int>(projectile.subtype);
                entry.origin = {projectile.origin.x, projectile.origin.y, projectile.origin.z};
                entry.velocity = {projectile.velocity.x, projectile.velocity.y, projectile.velocity.z};
                entry.remaining = projectile.remaining_lifetime;
                entry.effectRemaining = projectile.expire_time > frame.gameTime && frame.gameTime > 0.0f
                    ? projectile.expire_time - frame.gameTime
                    : -1.0f;
                entry.detonated = projectile.detonated;
                entry.smoke = projectile.smoke_active;
                entry.bounces = projectile.bounces;
                entry.spawn = projectile.spawn_time;
                entry.detonate = projectile.detonate_time;
                entry.expire = projectile.expire_time;
                entry.firePoints.reserve(projectile.fire_points.size());
                for (const auto& point : projectile.fire_points)
                    entry.firePoints.push_back({point.x, point.y, point.z});
                frame.projectiles.push_back(std::move(entry));
            }
        }

        const auto bomb = features::visuals::bomb().info_snapshot();
        frame.bombPlanted = bomb.planted;
        frame.bombActive = bomb.active || bomb.planted;
        const auto bombPosition = bomb.planted ? bomb.position : bomb.active_position;
        frame.bombOrigin = {bombPosition.x, bombPosition.y, bombPosition.z};
        frame.bombTime = bomb.time_remaining;
        frame.bombDefusing = bomb.being_defused;
        frame.bombDefuse = bomb.defuse_remaining;
        frame.bombSite = bomb.bomb_site;
        frame.bombDamage = bomb.predicted_damage;
        if (!frame.bombPlanted && !frame.bombActive)
        {
            for (const auto& player : frame.players)
            {
                const auto carried = std::ranges::any_of(player.loadout, [](const std::string& item)
                {
                    return item == "c4" || item == "weapon_c4";
                });
                if (carried)
                {
                    frame.bombActive = true;
                    frame.bombOrigin = player.origin;
                    break;
                }
            }
        }
        return frame;
    }

    struct Runtime final : render::presentation
    {
        diagnostics::logger logger;
        platform::windows::process_session process;
        game::module_catalog modules;
        game::address_catalog addresses;
        game::memory_services memory{process, modules, logger};
        platform::windows::input_gateway input;
        render::font_set fontSet{};
        std::unique_ptr<ImFontAtlas> fontAtlas;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> fontTexture;
        ID3D11Device* renderDevice{};
        ID3D11DeviceContext* renderContext{};
        HWND overlay{};
        features::chams::renderer teamRenderer;
        features::visuals::player_t teamPlayers;
        std::shared_ptr<const game::player_pose_frame> pose;
        std::atomic<std::shared_ptr<const Scene>> scene{std::make_shared<const Scene>()};
        std::atomic<bool> ready{};
        std::atomic<bool> cancel{};
        std::shared_ptr<const Scene> inactiveScene{std::make_shared<const Scene>()};
        bool storageReady{};
        std::mutex helperMutex;
        std::mutex errorMutex;
        std::array<char, 512> error{};
        std::mutex mapMutex;
        std::condition_variable_any mapChanged;
        std::optional<std::string> pendingMap;
        std::stop_source mapCancellation;
        std::uint64_t mapRevision{};
        std::mutex sleepMutex;
        std::condition_variable_any wake;
        std::jthread mapWorker;
        std::jthread worker;

        const render::font_set& fonts() const noexcept override { return fontSet; }
        HWND window() const noexcept override { return overlay; }
        ID3D11Device* device() const noexcept override { return renderDevice; }
        bool menu_open() const noexcept override { return scene.load()->menuOpen; }
        bool combat_input_ready() const noexcept override
        {
            const auto current = scene.load();
            return current->inputReady && !current->menuOpen && current->visible &&
                Clock::now() - current->sampled < std::chrono::milliseconds(250) &&
                GetForegroundWindow() == current->gameWindow;
        }

        void Fail(std::string_view operation) noexcept
        {
            std::scoped_lock lock(errorMutex);
            std::snprintf(error.data(), error.size(), "%.*s (Win32 %lu)",
                static_cast<int>(std::min(operation.size(), error.size() - 40)), operation.data(), GetLastError());
            OutputDebugStringA(error.data());
        }

        bool LoadFonts()
        {
            fontAtlas = std::make_unique<ImFontAtlas>();
            fontAtlas->TexGlyphPadding = 2;
            auto& io = ImGui::GetIO();
            struct RestoreAtlas
            {
                ImGuiIO& io;
                ImFontAtlas* original;
                ~RestoreAtlas() { io.Fonts = original; }
            } restore{io, io.Fonts};
            io.Fonts = fontAtlas.get();
            const auto add_esp_font = [&](const float size, const render::draw::font_raster_profile raster_profile)
            {
                ImFontConfig config;
                config.SizePixels = size;
                config.OversampleH = 0;
                config.OversampleV = 0;
                config.PixelSnapH = render::draw::is_esp_profile(raster_profile);
                config.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
                ImFont* im_font = fontAtlas->AddFontFromMemoryCompressedTTF(
                    sky_inter::InterBold_compressed_data,
                    static_cast<int>(sky_inter::InterBold_compressed_size), size, &config,
                    fontAtlas->GetGlyphRangesCyrillic());
                return render::draw::own_font(im_font, size, raster_profile);
            };
            fontSet.notosans_medium_12 = add_esp_font(12.0f, render::draw::font_raster_profile::smooth);
            fontSet.esp_text_11 = add_esp_font(11.0f, render::draw::font_raster_profile::esp_text);
            fontSet.weapons_15 = render::draw::add_font_from_memory(resources::fonts::weapons,
                static_cast<int>(sizeof(resources::fonts::weapons)), 16.0f);
            fontSet.weapons_esp_15 = render::draw::add_font_from_memory(resources::fonts::weapons,
                static_cast<int>(sizeof(resources::fonts::weapons)), 16.0f, render::draw::font_raster_profile::esp_icon);
            if (!fontSet.notosans_medium_12 || !fontSet.esp_text_11 || !fontSet.weapons_15 || !fontSet.weapons_esp_15)
                return false;
            fontSet.weapons_esp_15->plain_im_font = fontSet.weapons_15->im_font;
            fontSet.menu_regular_12 = fontSet.notosans_medium_12;
            fontSet.menu_semibold_13 = fontSet.notosans_medium_12;
            fontSet.menu_brand_30 = fontSet.notosans_medium_12;
            fontAtlas->FontBuilderIO = ImGuiFreeType::GetBuilderForFreeType();
            if (!fontAtlas->Build())
                return false;
            unsigned char* pixels{};
            int width{}, height{};
            fontAtlas->GetTexDataAsRGBA32(&pixels, &width, &height);
            if (!pixels || width <= 0 || height <= 0 || width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
                height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
                return false;
            D3D11_TEXTURE2D_DESC description{};
            description.Width = static_cast<UINT>(width);
            description.Height = static_cast<UINT>(height);
            description.MipLevels = 1;
            description.ArraySize = 1;
            description.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            description.SampleDesc.Count = 1;
            description.Usage = D3D11_USAGE_DEFAULT;
            description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = pixels;
            data.SysMemPitch = static_cast<UINT>(width) * 4;
            Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
            if (FAILED(renderDevice->CreateTexture2D(&description, &data, &texture)) ||
                FAILED(renderDevice->CreateShaderResourceView(texture.Get(), nullptr, &fontTexture)))
                return false;
            fontAtlas->SetTexID(fontTexture.Get());
            return true;
        }

        void RequestMap(std::string name)
        {
            std::scoped_lock lock(mapMutex);
            mapCancellation.request_stop();
            mapCancellation = std::stop_source{};
            ++mapRevision;
            pendingMap = std::move(name);
            simulation::collision().clear();
            simulation::blast_damage().clear();
            mapChanged.notify_one();
        }

        void LoadMaps(std::stop_token stop)
        {
            std::stop_callback cancellation(stop, [this]
            {
                std::scoped_lock lock(mapMutex);
                mapCancellation.request_stop();
            });
            while (!stop.stop_requested())
            {
                std::unique_lock lock(mapMutex);
                if (!mapChanged.wait(lock, stop, [this] { return pendingMap.has_value(); }))
                    break;
                const auto name = std::move(*pendingMap);
                pendingMap.reset();
                const auto revision = mapRevision;
                const auto token = mapCancellation.get_token();
                lock.unlock();
                if (name.empty())
                    continue;
                try
                {
                    simulation::collision_world collision;
                    if (!collision.build_from_map_file(name, token) && !token.stop_requested())
                        collision.parse(token);
                    if (!token.stop_requested())
                        collision.refresh_map_entities(token);
                    simulation::blast_model blast;
                    if (!token.stop_requested())
                        blast.parse(token);
                    lock.lock();
                    if (!stop.stop_requested() && !token.stop_requested() && revision == mapRevision)
                    {
                        simulation::collision().replace_with(collision);
                        simulation::blast_damage().replace_with(blast);
                    }
                }
                catch (const std::exception& exception)
                {
                    Fail(exception.what());
                }
                catch (...)
                {
                    Fail("Vesta map geometry initialization failed");
                }
            }
        }

        void Run(std::stop_token stop)
        {
            auto nextSample = Clock::time_point{};
            std::string currentMap;
            try
            {
                while (!stop.stop_requested() && WaitForSingleObject(process.native_handle(), 0) == WAIT_TIMEOUT)
                {
                    const auto current = scene.load();
                    if (current->map != currentMap)
                    {
                        currentMap = current->map;
                        game::level().publish(currentMap);
                        RequestMap(currentMap);
                    }
                    if (Clock::now() >= nextSample)
                    {
                        game::local_player().update();
                        game::entity_index().refresh();
                        game::world().run(current->menuOpen);
                        features::visuals::bomb().tick();
                        nextSample = Clock::now() + std::chrono::milliseconds(15);
                        const bool radarInMatch = game::local_player().valid() && !currentMap.empty() &&
                            !MatchEndedByGameRules();
                        if (radarInMatch)
                            sky_radar::Publish(currentMap, true, BuildRadarFrame(currentMap));
                        else
                            sky_radar::Publish(currentMap, false, sky_radar::Frame{});
                    }
                    if (cancel.exchange(false))
                    {
                        features::aimbot::aim().reset();
                        features::misc::auto_stop().reset();
                    }
                    {
                        std::scoped_lock lock(helperMutex);
                        features::misc::nade_helper().tick();
                    }
                    if (game::local_player().alive() && combat_input_ready() &&
                        !features::misc::nade_helper().movement_taken())
                    {
                        simulation::ballistics().tick();
                        features::aimbot::aim().tick();
                        features::misc::auto_stop().tick();
                    }
                    else
                    {
                        features::aimbot::aim().reset();
                        features::misc::auto_stop().reset();
                    }
                    std::unique_lock lock(sleepMutex);
                    wake.wait_for(lock, stop, std::chrono::milliseconds(1), [] { return false; });
                }
            }
            catch (const std::exception& exception)
            {
                Fail(exception.what());
            }
            catch (...)
            {
                Fail("Vesta runtime worker failed");
            }
            ready.store(false);
            features::aimbot::aim().reset();
            features::misc::auto_stop().reset();
            input.clear_movement_gates();
        }
    } runtime;

    void DrawSkyExtras(render::draw::draw_list& target, const bool teammates)
    {
        if (!runtime.pose || !runtime.pose->world)
            return;
        auto* canvas = target.m_im_draw_list;
        if (!canvas)
            return;
        const auto& options = g_Options.All;
        const ImVec2 display = ImGui::GetIO().DisplaySize;
        for (const auto& pose : runtime.pose->players)
        {
            if (pose.source_index >= runtime.pose->world->size())
                continue;
            const auto& player = (*runtime.pose->world)[pose.source_index];
            const bool enemy = game::local_player().is_enemy(player.team);
            if (enemy == teammates)
                continue;
            if (teammates ? !options.enableESPTeam : !options.enableESP)
                continue;
            if (player.health <= 0 || !player.legit_visible || !pose.bones.is_valid())
                continue;
            const auto bounds = game::projection_bounds().get(pose.bones);
            if (!bounds.is_valid())
                continue;
            const float width = bounds.max.x - bounds.min.x;
            const float height = bounds.max.y - bounds.min.y;
            if (width <= 0.0f || height <= 0.0f)
                continue;

            if (teammates ? options.teamLines : options.playerLines)
            {
                const auto color = ImGui::ColorConvertFloat4ToU32(teammates ? options.teamLinesColor : options.linescolor);
                const ImVec2 centerBottom(display.x * 0.5f, display.y);
                const ImVec2 feet(bounds.min.x + width * 0.5f, bounds.max.y);
                canvas->AddLine(centerBottom, feet, IM_COL32(0, 0, 0, 120), 1.6f);
                canvas->AddLine(centerBottom, feet, color, 1.0f);
            }

            if (teammates ? options.teamChinaHat : options.chinaHat)
            {
                const auto color = ImGui::ColorConvertFloat4ToU32(teammates ? options.teamChinaHatColor : options.chinaHatColor);
                const float hatHeight = std::clamp(height * 0.085f, 6.0f, 12.0f);
                const ImVec2 apex(bounds.min.x + width * 0.5f, bounds.min.y - hatHeight);
                const ImVec2 leftBase(bounds.min.x + width * 0.12f, bounds.min.y);
                const ImVec2 rightBase(bounds.max.x - width * 0.12f, bounds.min.y);
                canvas->AddTriangleFilled(apex, leftBase, rightBase, IM_COL32(0, 0, 0, 200));
                canvas->AddTriangleFilled(ImVec2(apex.x, apex.y + 2.0f), ImVec2(leftBase.x + 2.0f, leftBase.y),
                    ImVec2(rightBase.x - 2.0f, rightBase.y), color);
                canvas->AddTriangle(apex, leftBase, rightBase, color, 1.2f);
            }

            if (teammates ? options.teamBoneMarker : options.boneMarker)
            {
                const auto head = pose.bones.get_position(game::rules::joint_id::head);
                const auto headScreen = game::camera().project(head);
                if (game::camera().projection_valid(headScreen))
                {
                    const auto color = ImGui::ColorConvertFloat4ToU32(teammates ? options.teamBoneColor : options.bonecolor);
                    const ImVec2 headPoint(headScreen.x, headScreen.y);
                    canvas->AddCircleFilled(headPoint, 3.6f, IM_COL32(0, 0, 0, 200), 10);
                    canvas->AddCircleFilled(headPoint, 2.1f, color, 10);
                }
            }
        }
    }

    struct RestoreVisuals
    {
        config::visual_profile::player player{config::visual_settings.m_player};
        config::visual_profile::chams chams{config::visual_settings.m_chams};
        ~RestoreVisuals()
        {
            config::visual_settings.m_player = player;
            config::visual_settings.m_chams = chams;
            teammatePass = false;
        }
    };
}

bool RenderingTeammates() noexcept { return teammatePass; }
bool MovementTaken() noexcept { return runtime.ready.load() && features::misc::nade_helper().movement_taken(); }

void FillArrow(ImDrawList* canvas, const ImVec2* points, unsigned int color)
{
    if (!canvas || !points || (color & IM_COL32_A_MASK) == 0)
        return;
    if (!(canvas->Flags & ImDrawListFlags_AntiAliasedFill))
    {
        canvas->AddTriangleFilled(points[0], points[1], points[2], color);
        canvas->AddTriangleFilled(points[0], points[2], points[3], color);
        return;
    }
    std::array<ImVec2, 4> normals{};
    for (int index = 0; index < 4; ++index)
    {
        const auto& from = points[index];
        const auto& to = points[(index + 1) % 4];
        const float deltaX = to.x - from.x;
        const float deltaY = to.y - from.y;
        const float length = std::sqrt(deltaX * deltaX + deltaY * deltaY);
        if (length < 0.00001f || !std::isfinite(length))
            return;
        normals[index] = ImVec2(deltaY / length, -deltaX / length);
    }
    canvas->PrimReserve(30, 8);
    const auto first = canvas->_VtxCurrentIdx;
    const auto uv = canvas->_Data->TexUvWhitePixel;
    for (int index = 0; index < 4; ++index)
    {
        const auto& previous = normals[(index + 3) % 4];
        const auto& current = normals[index];
        ImVec2 direction((previous.x + current.x) * 0.5f, (previous.y + current.y) * 0.5f);
        const float squared = direction.x * direction.x + direction.y * direction.y;
        const float scale = (squared > 0.000001f ? std::min(1.0f / squared, 100.0f) : 1.0f) * canvas->_FringeScale * 0.5f;
        direction.x *= scale;
        direction.y *= scale;
        canvas->PrimWriteVtx(ImVec2(points[index].x - direction.x, points[index].y - direction.y), uv, color);
        canvas->PrimWriteVtx(ImVec2(points[index].x + direction.x, points[index].y + direction.y), uv, color & ~IM_COL32_A_MASK);
    }
    for (const unsigned int offset : {0u, 2u, 4u, 0u, 4u, 6u})
        canvas->PrimWriteIdx(static_cast<ImDrawIdx>(first + offset));
    for (unsigned int index = 0; index < 4; ++index)
    {
        const unsigned int next = (index + 1) % 4;
        for (const unsigned int offset : {index * 2, next * 2, next * 2 + 1, next * 2 + 1, index * 2 + 1, index * 2})
            canvas->PrimWriteIdx(static_cast<ImDrawIdx>(first + offset));
    }
}

bool Initialize(HWND overlay, ID3D11Device* device, ID3D11DeviceContext* context) noexcept
{
    if (runtime.ready.load())
        return true;
    shutdownComplete.store(false, std::memory_order_release);
    try
    {
        SyncOptions();
        sky_radar::SetEnabled(g_Options.All.RadarWeb);
        runtime.overlay = overlay;
        runtime.renderDevice = device;
        runtime.renderContext = context;
        if (!device || !context || !runtime.process.attach(L"cs2.exe"))
            throw std::runtime_error("Vesta could not attach to cs2.exe");
        if (!runtime.modules.discover(runtime.process))
            throw std::runtime_error("Vesta required game modules are unavailable");
        if (!runtime.addresses.initialize(runtime.memory))
            throw std::runtime_error("Vesta address discovery failed for this game build");
        if (!game::fields().initialize(runtime.memory))
            throw std::runtime_error("Vesta schema discovery failed for this game build");
        game::bind_memory(runtime.memory, runtime.addresses);
        render::bind_presentation(runtime);
        platform::windows::bind_input(runtime.input);
        if (!runtime.input.connect())
            throw std::runtime_error("Vesta input initialization failed");
        runtime.input.set_protected_keys([](std::uint16_t key) { return key == VK_INSERT; });
        if (!runtime.storageReady)
        {
            if (!platform::windows::runtime_storage::initialize())
                throw std::runtime_error("Vesta model-cache storage initialization failed");
            runtime.storageReady = true;
        }
        game::world().set_line_of_sight([](const foundation::vec3& from, const foundation::vec3& to)
        {
            return simulation::collision().valid() && !simulation::collision().trace_ray(from, to).hit;
        });
        if (!runtime.LoadFonts())
            throw std::runtime_error("Vesta ESP font initialization failed");
        if (!features::chams::g_renderer.initialize(device, context) || !runtime.teamRenderer.initialize(device, context))
            throw std::runtime_error("Vesta model renderer initialization failed");
        runtime.ready.store(true);
        runtime.mapWorker = std::jthread([](std::stop_token stop) { runtime.LoadMaps(stop); });
        runtime.worker = std::jthread([](std::stop_token stop) { runtime.Run(stop); });
        return true;
    }
    catch (const std::exception& exception)
    {
        runtime.Fail(exception.what());
    }
    catch (...)
    {
        runtime.Fail("Vesta initialization failed");
    }
    Shutdown();
    return false;
}

void Update(HWND gameWindow, bool visible, bool inputReady, bool menuOpen, const char* mapName) noexcept
{
    try
    {
        if (!runtime.ready.load())
            return;
        SyncOptions();
        sky_radar::SetEnabled(g_Options.All.RadarWeb);
        auto next = std::make_shared<Scene>();
        next->gameWindow = gameWindow;
        next->visible = visible;
        next->inputReady = inputReady;
        next->menuOpen = menuOpen;
        next->sampled = Clock::now();
        static std::string lastMap;
        if (mapName && mapName[0])
            lastMap.assign(mapName, strnlen_s(mapName, 64));
        next->map = lastMap;
        runtime.scene.store(std::move(next));
        game::render_poses().set_presentation_state(visible, 360);
    }
    catch (...)
    {
        runtime.Fail("Vesta frame/configuration publication failed");
        runtime.ready.store(false);
        runtime.worker.request_stop();
    }
}

void Draw() noexcept
{
    if (!runtime.ready.load() || !runtime.scene.load()->visible)
        return;
    try
    {
        runtime.pose = game::render_poses().acquire_for_presentation();
        if (!runtime.pose)
            return;
        const auto size = ImGui::GetIO().DisplaySize;
        game::camera().begin_presentation_frame(runtime.pose->camera, static_cast<UINT>(size.x), static_cast<UINT>(size.y));
        render::draw::draw_list draw{ImGui::GetBackgroundDrawList()};
        RestoreVisuals restore;
        features::chams::g_renderer.begin_2d_bloom_frame();
        teammatePass = false;
        config::visual_settings.m_player = PlayerOptions(false);
        features::visuals::player().render(draw, runtime.pose);
        teammatePass = true;
        config::visual_settings.m_player = PlayerOptions(true);
        runtime.teamPlayers.render(draw, runtime.pose);
        teammatePass = false;
        features::visuals::items().on_render(draw);
        features::visuals::projectiles().on_render(draw);
        features::visuals::bomb().on_render(draw);
        {
            std::unique_lock lock(runtime.helperMutex, std::try_to_lock);
            if (lock.owns_lock())
                features::misc::nade_helper().on_render(draw);
        }
        DrawSkyExtras(draw, false);
        DrawSkyExtras(draw, true);
        render::esp_text::bind(runtime.renderContext);
        render::esp_text::flush(draw.m_im_draw_list);
    }
    catch (...)
    {
        runtime.Fail("Vesta ESP rendering failed");
        CancelInput();
    }
}

void RenderModels(ID3D11RenderTargetView* target) noexcept
{
    if (!runtime.ready.load() || !target || !runtime.scene.load()->visible || !runtime.pose)
        return;
    try
    {
        const auto size = ImGui::GetIO().DisplaySize;
        RestoreVisuals restore;
        teammatePass = false;
        config::visual_settings.m_player = PlayerOptions(false);
        config::visual_settings.m_chams = ChamsOptions(false);
        
        
        
        D3D11_VIEWPORT viewport{0.0f, 0.0f, size.x, size.y, 0.0f, 1.0f};
        runtime.renderContext->RSSetViewports(1, &viewport);
        features::chams::g_renderer.render_frame(target, static_cast<UINT>(size.x), static_cast<UINT>(size.y), runtime.pose);
        teammatePass = true;
        config::visual_settings.m_player = PlayerOptions(true);
        config::visual_settings.m_chams = ChamsOptions(true);
        runtime.teamRenderer.render_frame(target, static_cast<UINT>(size.x), static_cast<UINT>(size.y), runtime.pose);
        teammatePass = false;
        features::chams::g_renderer.render_2d_bloom(target, static_cast<UINT>(size.x), static_cast<UINT>(size.y));
    }
    catch (...)
    {
        runtime.Fail("Vesta Chams rendering failed");
    }
}

void CancelInput() noexcept
{
    runtime.cancel.store(true);
    runtime.wake.notify_all();
}

const char* LastError() noexcept
{
    thread_local std::array<char, 512> copy{};
    std::scoped_lock lock(runtime.errorMutex);
    copy = runtime.error;
    return copy.data();
}

void Shutdown() noexcept
{
    if (shutdownComplete.exchange(true, std::memory_order_acq_rel))
        return;
    runtime.ready.store(false);
    runtime.scene.store(runtime.inactiveScene);
    runtime.worker.request_stop();
    runtime.mapWorker.request_stop();
    runtime.wake.notify_all();
    runtime.mapChanged.notify_all();
    if (runtime.worker.joinable())
        runtime.worker.join();
    if (runtime.mapWorker.joinable())
        runtime.mapWorker.join();
    sky_radar::Shutdown();
    if (runtime.input.connected())
    {
        features::misc::nade_helper().tick();
        runtime.input.disconnect();
    }
    features::visuals::bomb().shutdown_background();
    features::chams::g_renderer.drain_background();
    runtime.teamRenderer.drain_background();
    features::chams::g_mesh_cache.drain_background();
    features::chams::g_renderer.shutdown();
    runtime.teamRenderer.shutdown();
    render::esp_text::flush(nullptr);
    render::esp_text::release();
    render::draw::shutdown_fonts();
    runtime.fontSet = {};
    runtime.fontTexture.Reset();
    runtime.fontAtlas.reset();
    runtime.pose.reset();
    runtime.process.detach();
    runtime.renderDevice = nullptr;
    runtime.renderContext = nullptr;
}
}
