#include <stdafx.hpp>
#include "vesta_options.hpp"
#include "Options.hpp"
#include <game/state/services.hpp>

namespace sky_vesta
{
namespace
{
    foundation::rgba Color(const ImVec4& value)
    {
        return foundation::rgba(ImGui::ColorConvertFloat4ToU32(value));
    }
}

config::visual_profile::player PlayerOptions(bool teammates)
{
    const auto& options = g_Options.All;
    config::visual_profile::player profile{};
    profile.enabled = teammates ? options.enableESPTeam : options.enableESP;
    profile.m_box.enabled = teammates ? options.teamBox || options.teamBoxCorner : options.box || options.boxCorner;
    profile.m_box.style = (teammates ? options.teamBoxCorner : options.boxCorner)
        ? config::visual_profile::player::box::style_type::cornered
        : config::visual_profile::player::box::style_type::full;
    profile.m_box.corner_length = static_cast<float>(std::clamp(teammates ? options.teamCornerSize : options.cornerSize, 1, 100));
    profile.m_box.fill = teammates ? options.teamBoxFill : options.boxFill;
    profile.m_box.outline = teammates ? options.teamBoxOutline : options.boxOutline;
    profile.m_box.visible_color = Color(teammates
        ? (options.teamBoxCorner ? options.teamCornerColor : options.teamBoxColor)
        : (options.boxCorner ? options.cornercolor : options.boxcolor));
    profile.m_box.occluded_color = Color(teammates ? options.teamBoxOccludedColor : options.boxOccludedColor);
    profile.m_box.fill_visible_color = Color(teammates ? options.teamBoxFillColor : options.boxFillColor);
    profile.m_box.fill_occluded_color = Color(teammates ? options.teamBoxFillOccludedColor : options.boxFillOccludedColor);
    profile.m_skeleton.enabled = teammates ? options.teamSkeleton : options.skeleton;
    profile.m_skeleton.thickness = static_cast<float>(std::clamp(teammates ? options.teamSkeletonThickness : options.SkeletonThickness, 1, 8));
    profile.m_skeleton.visible_color = Color(teammates ? options.teamSkeletonColor : options.skeletoncolor);
    profile.m_skeleton.occluded_color = Color(teammates ? options.teamSkeletonOccludedColor : options.skeletonOccludedColor);
    profile.m_head_circle.enabled = teammates ? options.teamHeadCircle : options.headCircle;
    profile.m_head_circle.color = Color(teammates ? options.teamHeadCircleColor : options.headCircleColor);
    profile.m_view_line.enabled = teammates ? options.teamViewLine : options.viewLine;
    profile.m_view_line.color = Color(teammates ? options.teamViewLineColor : options.viewLineColor);
    profile.m_view_line.length = static_cast<float>(std::clamp(teammates ? options.teamViewLineLength : options.viewLineLength, 1, 500));
    profile.m_offscreen_arrows.enabled = !teammates && options.offscreenArrows;
    profile.m_offscreen_arrows.color = Color(options.offscreenArrowColor);
    profile.m_offscreen_arrows.size = static_cast<float>(std::clamp(options.offscreenArrowSize, 6, 100));
    profile.m_offscreen_arrows.radius = static_cast<float>(std::clamp(options.offscreenArrowRadius, 20, 2000));
    profile.m_health_bar.enabled = teammates ? options.teamHealthBar || options.teamHealthText : options.lifebar || options.healthText;
    profile.m_health_bar.show_value = teammates ? options.teamHealthText : options.healthText;
    const auto barPosition = [](const int value)
    {
        switch (std::clamp(value, 0, 3))
        {
        case 0: return 0; 
        case 1: return 3; 
        case 2: return 1; 
        default: return 2; 
        }
    };
    const auto placeBar = [](auto& layout, const int position)
    {
        constexpr float side_offset = 0.017735176f;
        constexpr float vertical_offset = 0.012f;
        switch (position)
        {
        case 0: layout.x = -side_offset; layout.y = 0.50f; break; 
        case 3: layout.x = 1.0f + side_offset; layout.y = 0.50f; break; 
        case 1: layout.x = 0.50f; layout.y = -vertical_offset; break; 
        default: layout.x = 0.50f; layout.y = 1.0f + vertical_offset; break; 
        }
    };
    const int health_position = barPosition(teammates ? options.teamHealthBarPos : options.lifebarpos);
    profile.m_health_bar.position = static_cast<config::visual_profile::player::health_bar::position_type>(health_position);
    placeBar(profile.m_layout.health, health_position);
    profile.m_health_bar.full_color = Color(options.healthColor);
    profile.m_armor_bar.enabled = teammates ? options.teamArmorBar || options.teamArmorText : options.armorbar || options.armorText;
    profile.m_armor_bar.show_value = teammates ? options.teamArmorText : options.armorText;
    const int armor_position = barPosition(teammates ? options.teamArmorBarPos : options.armorbarpos);
    profile.m_armor_bar.position = static_cast<config::visual_profile::player::armor_bar::position_type>(armor_position);
    placeBar(profile.m_layout.armor, armor_position);
    profile.m_armor_bar.full_color = Color(options.armorColor);
    profile.m_name.enabled = teammates ? options.teamName : options.playerName;
    profile.m_name.color = Color(teammates ? options.teamNameColor : options.PNcolor);
    if ((teammates ? options.teamNamePos : options.playerNamePos) == 1)
        profile.m_layout.name.y = 1.10f;
    profile.m_weapon.enabled = teammates ? options.teamWeapon : options.weaponIcon;
    const int display = std::clamp(teammates ? options.teamWeaponDisplay : options.weaponDisplay, 0, 2);
    profile.m_weapon.display = display == 0 ? config::visual_profile::player::weapon::display_type::icon
        : display == 1 ? config::visual_profile::player::weapon::display_type::text
        : config::visual_profile::player::weapon::display_type::text_and_icon;
    profile.m_weapon.icon_color = Color(teammates ? options.teamWeaponColor : options.WIcolor);
    profile.m_weapon.text_color = profile.m_weapon.icon_color;
    profile.m_weapon.ammo.enabled = teammates ? options.teamWeaponAmmo : options.weaponAmmo;
    if ((teammates ? options.teamWeaponPos : options.weaponIconPos) == 0)
        profile.m_layout.weapon.y = -0.06f;
    using info_flags = config::visual_profile::player::info_flags;
    std::uint16_t active_info_flags = 0;
    if (teammates ? options.teamDistance : options.playerDistance)
        active_info_flags |= info_flags::distance;
    if (teammates ? options.teamMoney : options.playerMoney)
        active_info_flags |= info_flags::money;
    profile.m_info_flags.enabled = active_info_flags != 0;
    profile.m_info_flags.flags = active_info_flags;
    profile.m_info_flags.distance_style.color = Color(teammates ? options.teamDistanceColor : options.distancecolor);
    profile.m_info_flags.money_style.color = Color(teammates ? options.teamMoneyColor : options.moneycolor);
    profile.m_hitboxes.enabled = false;
    profile.m_threat_module.enabled = false;
    return profile;
}

config::visual_profile::chams ChamsOptions(bool teammates)
{
    const auto& options = g_Options.All;
    config::visual_profile::chams profile{};
    profile.enabled = teammates ? options.teamChams && options.enableESPTeam : options.chams && options.enableESP;
    const auto color = Color(teammates ? options.teamChamsColor : options.chamsColor);
    config::visual_profile::chams::material material{};
    material.enabled = true;
    material.type = config::visual_profile::chams::solid;
    material.wireframe = false;
    material.color = color;
    material.tint = color;
    material.roughness = 0.35f;
    material.metalness = 0.0f;
    material.exponent = 2.0f;
    material.falloff = 0.5f;
    material.fresnel_fill = 0.25f;
    material.strength = 1.0f;
    material.speed = 1.0f;
    profile.visible = material;
    profile.invisible = material;
    profile.glow_effect.enabled = false;
    profile.kill_effect.enabled = false;
    profile.on_shot.enabled = false;
    return profile;
}

void SyncOptions()
{
    const auto& options = g_Options.All;
    game::world().set_script_demand(options.RadarWeb
        ? (game::script_data_demand::players | game::script_data_demand::items |
            game::script_data_demand::projectiles | game::script_data_demand::bomb)
        : game::script_data_demand::none);
    config::combat_settings = {};
    auto& combat = config::combat_settings.global;
    combat.aimbot_enabled = false;
    combat.aimbot_draw_fov = false;
    combat.aimbot_rcs.enabled = false;
    combat.grenade_aim.enabled = false;
    combat.triggerbot_enabled = options.enableautofire;
    combat.triggerbot_key = std::clamp(options.autofireBind, 0, 255);
    combat.triggerbot_activation_mode = combat.triggerbot_key == 0 ? config::combat_profile::activation::always
        : options.autofiremode == 1 ? config::combat_profile::activation::toggle : config::combat_profile::activation::hold;
    combat.triggerbot_mode = std::clamp(options.triggerType, 0, 1);
    combat.triggerbot_fov = static_cast<float>(std::clamp(options.triggerFov, 5, 1000));
    combat.triggerbot_hitbox_parts = config::combat_profile::aim_part::head;
    combat.triggerbot_hitchance = static_cast<float>(std::clamp(options.triggerHitChance, 0, 100));
    combat.triggerbot_delay = std::clamp(options.triggerMinDelay, 0, 2000);
    combat.triggerbot_randomize_ms = std::clamp(options.triggerRandomize, 0, 1000);
    combat.triggerbot_delay_after_ms = std::clamp(options.triggerDelayAfter, 0, 2000);
    combat.triggerbot_reaction_time = std::clamp(options.triggerReaction, 0, 2000);
    combat.triggerbot_min_damage = static_cast<float>(std::clamp(options.triggerMinDamage, 0, 500));
    combat.triggerbot_lethal_only = options.triggerLethalOnly;
    combat.triggerbot_autostop = options.triggerAutoStop;
    combat.triggerbot_predictive = options.triggerPredictive;
    combat.triggerbot_autowall = options.triggerAutowall;
    combat.triggerbot_checks.walls = options.triggerAutowall ? config::combat_profile::wall_policy::penetration
        : config::combat_profile::wall_policy::block;
    combat.triggerbot_seed_type = config::combat_profile::seed_mode::none;

    config::visual_settings = {};
    auto& visual = config::visual_settings;
    visual.m_player = PlayerOptions(false);
    visual.m_player.enabled = options.enableESP || options.enableESPTeam;
    visual.m_chams = ChamsOptions(false);
    visual.m_chams.enabled = (options.enableESP && options.chams) || (options.enableESPTeam && options.teamChams);
    visual.m_item.enabled = options.enableESPWorld && options.worldWeaponDropped;
    visual.m_item.max_distance = static_cast<float>(std::clamp(options.worldMaxDistance, 1, 2000));
    visual.m_item.m_filters = {};
    visual.m_item.m_filters.rifles = true;
    visual.m_item.m_filters.smgs = true;
    visual.m_item.m_filters.shotguns = true;
    visual.m_item.m_filters.snipers = true;
    visual.m_item.m_filters.pistols = true;
    visual.m_item.m_filters.heavy = true;
    visual.m_item.m_filters.grenades = true;
    visual.m_item.m_filters.utility = true;
    visual.m_item.m_icon.enabled = options.weaponStyle == 0;
    visual.m_item.m_icon.color = Color(options.droppedWeaponColor);
    visual.m_item.m_name.enabled = options.weaponStyle != 0 || options.worldItemName;
    visual.m_item.m_name.color = Color(options.droppedWeaponColor);
    visual.m_item.m_ammo.enabled = options.worldItemAmmo;
    visual.m_projectile.enabled = options.enableESPWorld && options.worldGrenades;
    visual.m_projectile.display_mode = options.worldProjectileMode;
    visual.m_projectile.show_icon = options.worldProjectileIcon;
    visual.m_projectile.show_timer_ring = options.worldProjectileTimer;
    visual.m_projectile.show_inferno_bounds = options.worldProjectileInferno;
    visual.m_projectile.default_color = Color(options.grenadeColor);
    visual.m_projectile.color_he = Color(options.projectileHeColor);
    visual.m_projectile.color_flash = Color(options.projectileFlashColor);
    visual.m_projectile.color_smoke = Color(options.projectileSmokeColor);
    visual.m_projectile.color_molotov = Color(options.projectileMolotovColor);
    visual.m_projectile.color_decoy = Color(options.projectileDecoyColor);
    visual.m_bomb.enabled = options.enableESPWorld && (options.worldC4Dropped || options.worldC4Player);
    visual.m_bomb.display_mode = options.worldBombIndicator ? config::visual_profile::bomb::indicator : config::visual_profile::bomb::text_only;
    visual.m_bomb.show_active_bomb = options.enableESPWorld && options.worldC4Dropped;
    visual.m_bomb.show_planted_bomb = options.enableESPWorld && options.worldC4Player;
    visual.m_bomb.show_timer = options.worldBombTimer;
    visual.m_bomb.show_info_panel = options.worldBombInfo;
    visual.m_bomb.show_safe_zone = options.worldBombSafeZone;
    visual.m_bomb.active_bomb_color = Color(options.droppedC4Color);
    visual.m_bomb.bomb_color_t = Color(options.playerC4Color);
    visual.m_bomb.bomb_color_ct = Color(options.playerC4Color);
    visual.m_bomb.timer_text_color = Color(options.worldBombTimerColor);
    visual.m_radar.enabled = false;
    visual.m_sound.enabled = false;
    visual.m_no_flash.enabled = false;
    visual.m_no_smoke.enabled = false;
    visual.m_crosshair.enabled = false;

    config::general_settings = {};
    auto& general = config::general_settings;
    general.auto_accept = false;
    general.m_hitmarker.enabled = false;
    general.m_hitsound.enabled = false;
    general.m_hitsound.show_damage = false;
    general.m_grenades.enabled = false;
    general.m_watermark.enabled = false;
    general.m_event_log.enabled = false;
    general.m_walk_bot.enabled = false;
    general.m_auto_stop.enabled = options.triggerAutoStop;
    auto& helper = general.m_nade_helper;
    helper.enabled = options.NadeHelper;
    helper.aim_key = std::clamp(options.nadeAimKey, 0, 255);
    helper.draw_distance = std::clamp(options.nadeDrawDistance, 1.0f, 10000.0f);
    helper.stand_distance = std::clamp(options.nadeStandDistance, 1.0f, 1000.0f);
    helper.stand_radius = std::clamp(options.nadeStandRadius, 1.0f, 100.0f);
    helper.release_radius = std::clamp(options.nadeReleaseRadius, 0.1f, helper.stand_radius);
    helper.height_tolerance = std::clamp(options.nadeHeightTolerance, 0.1f, 100.0f);
    helper.show_action = options.nadeShowAction;
    helper.show_distance = options.nadeShowDistance;
    helper.aim_assist = options.nadeAimAssist;
    helper.auto_release = options.nadeAutoRelease;
    helper.aim_smoothing = std::clamp(options.nadeAimSmoothing, 1, 100);
    helper.aim_threshold = std::clamp(options.nadeAimThreshold, 0.01f, 10.0f);
    helper.lock_time_ms = std::clamp(options.nadeLockTimeMs, 0, 2000);
    helper.plaque_background = Color(options.nadePlaqueBackground);
    helper.plaque_text = Color(options.nadePlaqueText);
    helper.plaque_accent = Color(options.nadePlaqueAccent);
    helper.stand_marker = Color(options.nadeStandMarker);
    helper.stand_marker_active = Color(options.nadeStandMarkerActive);
    helper.aim_marker = Color(options.nadeAimMarker);
    config::publish_runtime_snapshot();
}
}
