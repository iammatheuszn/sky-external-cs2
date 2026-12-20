cmake_minimum_required(VERSION 3.24)
list(APPEND CMAKE_VS_GLOBALS "UseStructuredOutput=false")
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES CMAKE_VS_GLOBALS)
project(SkyVesta VERSION 1.2.5 LANGUAGES C CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The Vesta integration requires MSVC x64.")
endif()
if(NOT EXISTS "${VESTA_ROOT}/src/features/aimbot/aimbot_trigger.cpp" OR
   NOT EXISTS "${STOPPED_GUI_ROOT}/imgui.h")
    message(FATAL_ERROR "Set VESTA_ROOT to vesta-main and STOPPED_GUI_ROOT to the original Stopped Gui Cs2 folder.")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
include(FetchContent)
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
set(archives "${CMAKE_CURRENT_SOURCE_DIR}/../../external/archives")
FetchContent_Declare(freetype URL "${archives}/freetype.tar.gz"
    URL_HASH SHA256=5e8318da135b9a79bf211fa467d5a76eacf517be80438dd2d763402910fcea19 DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(meshoptimizer URL "${archives}/meshoptimizer.tar.gz"
    URL_HASH SHA256=cd97d17e8f5f643bfc3cd07998f16ddab2fd0d632209631fab4c13a6db88571a DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
set(LZ4_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LZ4_BUILD_LEGACY_LZ4C OFF CACHE BOOL "" FORCE)
FetchContent_Declare(lz4 URL "${archives}/lz4.tar.gz"
    URL_HASH SHA256=57db6fdd6c90dae7652a4d4d2039451d727f884bc273cfa5ecfe07e3d80ccc50 DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR build/cmake)
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZSTD_LEGACY_SUPPORT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zstd URL "${archives}/zstd.tar.gz"
    URL_HASH SHA256=694d5b788e5df3bb3cfb51f6bcb587e870e93d061343e81e0e2e033025a6945e DOWNLOAD_EXTRACT_TIMESTAMP TRUE SOURCE_SUBDIR build/cmake)
FetchContent_Declare(nlohmann_json URL "${archives}/nlohmann_json.tar.gz"
    URL_HASH SHA256=c3ba90ab818a0bbe91c1e80606b255d47ac189f844d0726b9c1da030f8a91fca DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(freetype meshoptimizer lz4 zstd nlohmann_json)

set(engine "${VESTA_ROOT}/src")
set(generated "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${generated}/render/text" "${generated}/features" "${generated}/diagnostics")
set(VESTA_BUILD_REVISION "sky-integration-local-vesta")
configure_file("${engine}/diagnostics/build_identity.hpp.in" "${generated}/diagnostics/build_identity.hpp" @ONLY)

function(replace_required variable before after)
    string(FIND "${${variable}}" "${before}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "The Vesta/ImGui integration boundary changed: ${before}")
    endif()
    string(REPLACE "${before}" "${after}" result "${${variable}}")
    set(${variable} "${result}" PARENT_SCOPE)
endfunction()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${engine}/render/draw.hpp" "${engine}/render/text/esp_text.cpp"
    "${engine}/features/visuals/player.cpp" "${engine}/features/chams/renderer.cpp" "${engine}/config/settings.cpp"
    "${engine}/game/state/local.cpp")
file(READ "${engine}/config/settings.cpp" config_source)
string(FIND "${config_source}" "combat_profile::resolved_config combat_profile::get(" config_begin)
string(FIND "${config_source}" "json build_config_json(const runtime_snapshot& state)" config_end)
if(config_begin LESS 0 OR config_end LESS config_begin)
    message(FATAL_ERROR "Vesta combat configuration functions could not be located.")
endif()
math(EXPR config_size "${config_end} - ${config_begin}")
string(SUBSTRING "${config_source}" ${config_begin} ${config_size} config_functions)
file(CONFIGURE OUTPUT "${generated}/config_combat.cpp"
    CONTENT "#include <stdafx.hpp>\n#include <config/settings.hpp>\n#include <game/state/constants.hpp>\nnamespace config {\n${config_functions}\n}\n" @ONLY)
file(READ "${engine}/render/draw.hpp" draw_header)
replace_required(draw_header "    cfg.PixelSnapV = is_esp_profile(raster_profile);" "")
replace_required(draw_header "cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;"
    "cfg.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;")
replace_required(draw_header "        if (style == text_style::outlined)\n        {"
    "        m_im_draw_list->PushTextureID(font->im_font->ContainerAtlas->TexID);\n        if (style == text_style::outlined)\n        {")
replace_required(draw_header "                                text.data() + text.size());\n    }\n};"
    "                                text.data() + text.size());\n        m_im_draw_list->PopTextureID();\n    }\n};")
file(CONFIGURE OUTPUT "${generated}/render/draw.hpp" CONTENT "${draw_header}" @ONLY)

file(READ "${engine}/render/text/esp_text.cpp" esp_text)
replace_required(esp_text "const ImTextureData* atlas = font && font->ContainerAtlas ? font->ContainerAtlas->TexData : nullptr;"
    "const ImFontAtlas* atlas = font ? font->ContainerAtlas : nullptr;")
replace_required(esp_text "atlas->Width" "atlas->TexWidth")
replace_required(esp_text "atlas->Height" "atlas->TexHeight")
replace_required(esp_text "            list->AddText(entry.font, entry.size, entry.position, entry.color, begin, begin + entry.text_size);"
    "            list->PushTextureID(entry.font->ContainerAtlas->TexID);\n            list->AddText(entry.font, entry.size, entry.position, entry.color, begin, begin + entry.text_size);\n            list->PopTextureID();")
file(CONFIGURE OUTPUT "${generated}/render/text/esp_text.cpp" CONTENT "${esp_text}" @ONLY)

foreach(module IN ITEMS "visuals/player" "chams/renderer")
    file(READ "${engine}/features/${module}.cpp" adapted)
    replace_required(adapted "game::local_player().is_enemy(player.team)"
        "(game::local_player().is_enemy(player.team) != sky_vesta::RenderingTeammates())")
    if(module STREQUAL "visuals/player")
        replace_required(adapted "canvas->AddConcavePolyFilled(perimeter.data(), static_cast<int>(perimeter.size()), fill);"
            "sky_vesta::FillArrow(canvas, perimeter.data(), fill);")
        replace_required(adapted [=[    const auto anchor_x = config::visual_profile::player::resolve_layout_axis(
        bounds.min.x, bounds.max.x, layout.x, config::visual_profile::player::layout_reference_width);
    const auto anchor_y = config::visual_profile::player::resolve_layout_axis(
        bounds.min.y, bounds.max.y, layout.y, config::visual_profile::player::layout_reference_height);
    const auto text_x = std::floor(anchor_x - text_w * 0.5f);
    const auto text_y = std::floor(anchor_y - text_h * 0.5f);]=]
            [=[    const auto anchor_x = (bounds.min.x + bounds.max.x) * 0.5f;
    const bool below = layout.y > 0.5f;
    const auto anchor_y = below ? bounds.max.y + 3.0f + text_h * 0.5f
                                : bounds.min.y - 3.0f - text_h * 0.5f;
    const auto text_x = std::floor(anchor_x - text_w * 0.5f);
    const auto text_y = std::floor(anchor_y - text_h * 0.5f);]=])
        replace_required(adapted [=[    const auto anchor_x = config::visual_profile::player::resolve_layout_axis(
        bounds.min.x, bounds.max.x, layout.x, config::visual_profile::player::layout_reference_width);
    const auto anchor_y = config::visual_profile::player::resolve_layout_axis(
        bounds.min.y, bounds.max.y, layout.y, config::visual_profile::player::layout_reference_height);
    auto current_y = anchor_y - total_height * 0.5f;]=]
            [=[    const auto anchor_x = (bounds.min.x + bounds.max.x) * 0.5f;
    const bool below = layout.y > 0.5f;
    float stack_height = 0.0f;
    const auto& name_layout = config::visual_settings.m_player.m_layout.name;
    if (config::visual_settings.m_player.m_name.enabled && (name_layout.y > 0.5f) == below)
    {
        auto name_font = *text_font_base;
        name_font.font_size *= name_layout.scale;
        stack_height = render::draw::measure_text("Ag", &name_font).second + 3.0f;
    }
    const auto offset = 3.0f + stack_height;
    const auto anchor_y = below ? bounds.max.y + offset + total_height * 0.5f
                                : bounds.min.y - offset - total_height * 0.5f;
    auto current_y = anchor_y - total_height * 0.5f;]=])
    endif()
    string(REPLACE "/" "_" filename "${module}")
    file(CONFIGURE OUTPUT "${generated}/features/${filename}.cpp"
        CONTENT "#include \"vesta_bridge.h\"\n${adapted}" @ONLY)
endforeach()

file(READ "${engine}/game/state/local.cpp" local_source)
replace_required(local_source "const auto needs_game_time =\n        snapshot->visual.m_player.active() || snapshot->visual.m_projectile.enabled || snapshot->visual.m_bomb.enabled;"
    "const auto needs_game_time =\n        snapshot->visual.m_player.active() || snapshot->visual.m_projectile.enabled || snapshot->visual.m_bomb.enabled ||\n        game::world().script_demand(game::script_data_demand::bomb);")
file(CONFIGURE OUTPUT "${generated}/game_local.cpp"
    CONTENT "#include <stdafx.hpp>\n#include <game/state/snapshot.hpp>\n${local_source}" @ONLY)

set(sources
    assets/kv3.cpp assets/resource.cpp assets/vpk.cpp assets/workshop_maps.cpp
    foundation/math/interpolation.cpp foundation/math/random.cpp foundation/math/vector.cpp
    platform/windows/process.cpp platform/windows/input.cpp platform/windows/user_settings.cpp
    platform/windows/data_paths.cpp platform/windows/data_migration.cpp platform/windows/storage.cpp
    config/hotkeys.cpp game/input/bindings.cpp game/memory/addresses.cpp game/memory/bound_services.cpp
    game/memory/convars.cpp game/memory/compatibility.cpp game/memory/entities.cpp
    game/memory/modules.cpp game/memory/schemas.cpp
    game/state/camera.cpp game/state/pose.cpp game/state/world.cpp game/state/seed_players.cpp
    game/body/bounds.cpp game/body/hitboxes.cpp game/body/skeleton.cpp
    simulation/shot_state.cpp simulation/ballistics.cpp simulation/seed_weapon.cpp simulation/blast.cpp
    simulation/blast_loader.cpp simulation/collision.cpp simulation/grenade.cpp
    simulation/map_collision.cpp simulation/penetration.cpp
    features/aimbot/aimbot.cpp features/aimbot/aimbot_target.cpp features/aimbot/aimbot_recoil.cpp
    features/aimbot/aimbot_trigger.cpp features/aimbot/aimbot_internal.cpp features/aimbot/command_ring.cpp
    features/aimbot/grenade_aim.cpp features/aimbot/seed_state.cpp
    features/misc/auto_stop.cpp features/misc/nade_helper.cpp
    features/visuals/bomb.cpp features/visuals/bullet_impacts.cpp features/visuals/event_log.cpp
    features/visuals/hitsound.cpp features/visuals/item.cpp features/visuals/projectile.cpp
    features/chams/animation.cpp features/chams/material.cpp features/chams/mesh_cache.cpp
    features/chams/mesh_extract.cpp features/chams/mesh_file.cpp features/chams/texture.cpp
    render/presentation.cpp render/text/localization.cpp
    diagnostics/log.cpp diagnostics/performance.cpp diagnostics/journal.cpp
    diagnostics/crash_record.cpp diagnostics/report.cpp diagnostics/log_directory.cpp)
list(TRANSFORM sources PREPEND "${engine}/")
add_library(sky_vesta STATIC ${sources} vesta_bridge.cpp options.cpp "${generated}/config_combat.cpp"
    "${generated}/game_local.cpp"
    "${generated}/features/visuals_player.cpp" "${generated}/features/chams_renderer.cpp"
    "${generated}/render/text/esp_text.cpp" "${STOPPED_GUI_ROOT}/misc/freetype/imgui_freetype.cpp")
target_include_directories(sky_vesta PRIVATE "${generated}" "${engine}" "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/.." "${CMAKE_CURRENT_SOURCE_DIR}/../menu"
    "${STOPPED_GUI_ROOT}" "${STOPPED_GUI_ROOT}/examples/example_win32_directx11"
    "${lz4_SOURCE_DIR}/lib" "${zstd_SOURCE_DIR}/lib")
target_link_libraries(sky_vesta PRIVATE freetype meshoptimizer lz4_static libzstd_static nlohmann_json::nlohmann_json)
target_compile_definitions(sky_vesta PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00
    _CRT_SECURE_NO_WARNINGS VESTA_ENABLE_CONSOLE=0 VESTA_SHOT_TRACE_ENABLED=0 VESTA_JOURNAL_CONFIGURATION="$<CONFIG>")
target_compile_options(sky_vesta PRIVATE /utf-8 /W4 /Gy /bigobj /Zc:preprocessor /MP4)
target_precompile_headers(sky_vesta PRIVATE "<stdafx.hpp>")
set_source_files_properties("${STOPPED_GUI_ROOT}/misc/freetype/imgui_freetype.cpp" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/SkyVesta.lib"
    COMMAND "${CMAKE_AR}" /NOLOGO "/OUT:${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/SkyVesta.lib"
        "$<TARGET_FILE:sky_vesta>" "$<TARGET_FILE:freetype>" "$<TARGET_FILE:meshoptimizer>"
        "$<TARGET_FILE:lz4_static>" "$<TARGET_FILE:libzstd_static>"
    DEPENDS sky_vesta freetype meshoptimizer lz4_static libzstd_static VERBATIM)
add_custom_target(sky_vesta_bundle ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/SkyVesta.lib")
