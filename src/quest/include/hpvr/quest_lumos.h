#pragma once

// Lumos (retail class HPBase.spelllumas, sic) for the late campaign maps.
// No actor reacts to Lumos except spellTrigger (eVulnerableToSpell=4); the gargoyle reveal is an
// ordinary event fan-out (see quest_lumos_reveal.h).

#include "hpvr/quest_maps.h"
#include "hpvr/quest_gesture.h"
#include "hpvr/quest_maps.h"  // kLev3IntroMapId, HasLumosSpellProfile
#include "hpvr/quest_original_spell.h"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace hpvr::quest::lumos {

// ---- Retail identity -------------------------------------------------------
inline constexpr std::string_view kSpellClass = "spelllumas";  // folded; never "spelllumos"
inline constexpr std::string_view kGesturePattern = "LumosPattern";
inline constexpr std::string_view kProfileSpellClass = "spelllumas";
inline constexpr std::string_view kLessonMap = "Lev3_Intro.unr";  // under Maps/
// Engine.Actor.ESpellType: None 0, Alohomora 1, Incendio 2, Wibbly 3, Lumos 4.
inline constexpr std::uint8_t kVulnerability = 4;
inline constexpr GestureSpell kGestureSpell = GestureSpell::Lumos;

// Campaign ids come from the table in quest_maps.h.
inline constexpr unsigned kLev3IntroMapId = ::hpvr::quest::kLev3IntroMapId;
inline constexpr unsigned kLev3LumosMapId = ::hpvr::quest::kLev3LumosMapId;
inline constexpr unsigned kLev3DungeonBMapId = ::hpvr::quest::kLev3DungeonBMapId;
inline constexpr unsigned kLev4SneakMapId = ::hpvr::quest::kLev4SneakMapId;
inline constexpr unsigned kLev4Sneak2MapId = ::hpvr::quest::kLev4Sneak2MapId;
inline constexpr unsigned kLastCampaignMapId = ::hpvr::quest::kLastCampaignMapId;

// The lesson map and every later map load the LumosPattern profile.
// Rows 14-29 always load it; the flag can only add maps.
[[nodiscard]] constexpr bool HasLumosProfile(unsigned map_id) {
    return HasLumosSpellProfile(map_id) || (map_id >= kLev3IntroMapId && map_id <= kLastCampaignMapId);
}
// The lesson map (Lev3_Intro) by its package stem, not by id.
[[nodiscard]] inline bool IsLumosLessonMap(unsigned map_id) {
    const auto* map = FindQuestMap(map_id);
    return map && QuestLevelStem(map->package_path) == QuestLevelStem(kLessonMap);
}
// Level-select seed: entering a Lumos map after the lesson implies it.
[[nodiscard]] inline bool SeedsLumos(unsigned entry_map_id) {
    return HasLumosProfile(entry_map_id) && !IsLumosLessonMap(entry_map_id);
}
// Harry under the invisibility cloak whispers QSpells13_q.
[[nodiscard]] constexpr bool IsSneakMap(unsigned map_id) {
    return IsSneakQuestMap(map_id);
}
[[nodiscard]] constexpr bool IsLumosVulnerability(std::uint32_t value) {
    return value == kVulnerability;
}
// spellTrigger.BeginPlay overwrites any serialized spellName from the enum,
// so a matching zone is recognised only by this folded class name.
[[nodiscard]] constexpr bool IsLumosSpellName(std::string_view folded) {
    return folded == kSpellClass;
}

// ---- Projectile (HPBase.baseSpell flight with spelllumas defaults) --------
struct FlightConfig {
    float speed_uu = 170;          // baseSpell.Speed
    float lifespan_s = 3.3F;       // spelllumas.LifeSpan
    float launch_accel_uu = 1000;  // Flying.BeginState: Acceleration = dir*1000
    float homing_accel_uu = 25;    // Timer: Acceleration = 25*SeekingDir
    float max_speed_uu = 2000;     // Projectile.MaxSpeed
    float timer_s = .1F;           // homing re-aim period
};
struct FlightState {
    float age_s = 0, distance_uu = 0, speed_uu = 0;
    bool expired = false;
};
[[nodiscard]] FlightState BeginFlight(const FlightConfig& config = {});
// locked: a Target exists and the seek direction stays in front (homing).
void AdvanceFlight(FlightState& state, float seconds, bool locked, const FlightConfig& config = {});
// Distance covered over the whole LifeSpan: about 1,000 uu locked, 4,900 free.
[[nodiscard]] float FlightRangeUnreal(bool locked, const FlightConfig& config = {});
// Seconds to reach distance_uu, or a negative value when LifeSpan ends first.
[[nodiscard]] float FlightSecondsToDistance(float distance_uu, bool locked, const FlightConfig& config = {});

// ---- Sounds (HPSounds.u object names) -------------------------------------
// Rand(4) over lumos6/lumos7/lumos8/Spells12, or QSpells13_q when sneaking.
[[nodiscard]] std::string_view Incantation(bool sneaking, std::uint32_t random);
inline constexpr std::string_view kGargoyleGrowl = "gargoyle_eyes_growl";
inline constexpr std::string_view kCastSound = "spell_cast";
inline constexpr std::string_view kImpactSound = "spell_hit";
// Everything a Lumos map must append to its owned gameplay audio list.
[[nodiscard]] std::span<const std::string_view> GameplaySounds();

// ---- Particle classes (HPParticle defaults, Unreal units, R,G,B order) ----
struct ParticleClass {
    std::string_view name;
    float rate = 0, rate_range = 0;
    unsigned max_particles = 0;  // 0 = unlimited (steady state)
    std::array<float, 3> source_uu{};  // SourceWidth, SourceHeight, SourceDepth
    float source_range_uu = 0;
    float speed_uu = 0, lifetime_s = 1, lifetime_range_s = 0;
    float size_uu = 1, size_range_uu = 0, end_scale = 1, end_scale_range = 0;
    float attraction_z_uu = 0;
    std::array<std::uint8_t, 3> color_start{}, color_end{};
};
inline constexpr ParticleClass kLumosFly{"Lumos_fly", 80, 10, 0, {10, 10, 10}, 10, 30, 1, 1, 1, 2, 20, 5, 5,
    {250, 206, 1}, {185, 151, 255}};
inline constexpr ParticleClass kLumosHit{"Lumos_hit", 500, 0, 80, {20, 20, 20}, 0, 30, 1, 1, 1, 2, 0, 10, 0,
    {255, 255, 1}, {185, 151, 255}};
inline constexpr ParticleClass kSpellShapeLumos{"SpellShape_Lumos", 1000, 0, 180, {1, 1, 1}, 0, 80, 1, 1, 1, 8, 0, 2, 0,
    {255, 255, 255}, {0, 0, 0}};
// Map instances override SourceHeight 20; the class default is 16.
inline constexpr ParticleClass kLumosPlatform{"LumosPlatform", 25, 5, 0, {96, 16, 96}, 0, 0, 1, 1, 1.25F, 0, 60, 10, 0,
    {250, 206, 1}, {185, 151, 255}};
[[nodiscard]] constexpr std::array<float, 3> Rgb(const std::array<std::uint8_t, 3>& c) {
    return {c[0] / 255.0F, c[1] / 255.0F, c[2] / 255.0F};
}

// Same sprite budget as BuildOriginalSpellParticles (128 trail + 50 hit).
inline constexpr std::size_t kMaxSpellParticles = 178;
// Golden-to-lavender Lumos_fly trail and Lumos_hit burst, deterministic per
// serial (both eyes see the same particles). Positions are in metres along
// origin + direction * flight distance; distance_at(t) comes from the flight.
[[nodiscard]] std::vector<OriginalSpellParticle> BuildLumosSpellParticles(
    const std::array<float, 3>& origin, const std::array<float, 3>& direction,
    float elapsed_s, float flight_s, float flight_distance_m, bool impact, std::uint64_t serial);

// ---- Gesture --------------------------------------------------------------
// Gameplay Lumos: one closed crescent (outer arc, inner return arc). Size,
// angle and drawing direction are free; open strokes, convex loops (circle,
// Incendio teardrop), the Alohomora keyhole and zig-zags fail. pattern is the
// owned LumosPattern template; it is used only for the ordered contour fit.
[[nodiscard]] GestureShapeMatch CompareGameplayLumosShape(
    std::span<const std::array<float, 2>> drawn,
    std::span<const std::array<float, 2>> pattern);

// Shape diagnostics shared by the comparer and its tests.
struct ContourShape {
    bool valid = false;
    float closure = 1;   // |start-end| / bounding-box diagonal
    float solidity = 1;  // |area| / convex hull area
    float fit_error = 1; // best ordered RMS fit to the template (unit RMS radius)
};
[[nodiscard]] ContourShape DescribeContour(std::span<const std::array<float, 2>> drawn,
                                           std::span<const std::array<float, 2>> pattern);

}  // namespace hpvr::quest::lumos
