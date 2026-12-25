#pragma once

// Lev3_Lumos ("Lumos Challenge", campaign id 15): census layout and the
// presentation state of its Lumos reveal receivers. The MapEventGraph stays
// the only owner of trigger/dispatcher timing; this module turns its effects
// into gargoyle, TriggerLight, TriggeredViewFlash, LumosPlatform emitter,
// Mover DelayTime, Peeves-arena, pain-zone and StarsTrigger-award state.
// It never moves geometry, plays audio or renders: the scene runtime reads it.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_peeves.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::lumos_challenge {

// Campaign row 15 of quest_maps.h.
inline constexpr unsigned kLev3LumosMapId = 15;
inline constexpr const QuestMapDescriptor& kLev3LumosRow = kQuestMaps[kLev3LumosMapId];
inline constexpr std::string_view kLev3LumosPackage = kLev3LumosRow.package_path;
inline constexpr std::string_view kLev3LumosMenuTitle = kLev3LumosRow.menu_title;
inline constexpr std::string_view kLev3LumosObjectiveKey = kLev3LumosRow.objective_key;
inline constexpr std::string_view kLev3LumosNextStem = kLev3LumosRow.next_stem;
inline constexpr unsigned kLev3LumosDobbyIndex = kLev3LumosRow.dobby_index;
static_assert(kLev3LumosRow.id == kLev3LumosMapId && kLev3LumosRow.package_path == "Maps/Lev3_Lumos.unr");

using Vec3 = std::array<float, 3>;  // Unreal units (X, Y, Z).

// Engine.Actor ESpellType. spellTrigger.BeginPlay always derives spellName
// from eVulnerableToSpell, so the enum (not a serialized spellName) is the
// authority on every map.
enum class SpellType : std::uint8_t {
    none = 0, alohomora = 1, incendio = 2, locomotor_wibbly = 3, lumos = 4, nox = 5,
    wingardium = 7, flipendo = 13, unknown = 255
};
[[nodiscard]] SpellType DecodeSpellType(std::uint8_t value);
// Lower-case retail class names ("spelllumas" keeps the retail spelling).
// Empty for none/unknown and for enum values that have no player spell here.
[[nodiscard]] std::string_view SpellClassName(SpellType spell);

struct SpellTriggerInfo {
    std::int32_t reference{};
    std::string name, event;
    SpellType spell{SpellType::unknown};
    std::string spell_class;           // derived from the enum
    std::string serialized_spell_name; // informative; never authoritative
    Vec3 location{};
    bool directional{}, once{};
};
struct TriggerLightInfo {
    std::int32_t reference{};
    std::string name, tag, state;
    float change_time{2.0F};
    std::uint8_t brightness{}, hue{}, saturation{255}, radius{};
    bool initially_on{};
    Vec3 location{};
};
struct GargoyleInfo {
    std::int32_t reference{};
    std::string name, tag;
    Vec3 location{};
};
struct ViewFlashInfo {
    std::int32_t reference{};
    std::string name, tag;
    Vec3 location{};
};
// A ParticleFX emitter (LumosPlatform glow, TorchFire01 candles) and the mover
// that carries it through Mover.AttachTag, if any.
struct EmitterInfo {
    std::int32_t reference{};
    std::string name, class_name, tag;
    Vec3 location{};
    bool initially_emitting{true};
    float particles_per_second{};  // FloatParams base; 0 when not serialized
    std::int32_t carrier{};        // mover reference, 0 when free-standing
    Vec3 offset_from_carrier{};    // rider location minus mover location
};
struct MoverInfo {
    std::int32_t reference{};
    std::string name, class_name, tag, attach_tag, state;
    Vec3 location{};
    float move_time{1.0F}, delay_time{}, stay_open_time{4.0F};
    unsigned num_keys{2};
    std::vector<Vec3> key_offsets;  // KeyPos[0..num_keys-1]
    bool once{}, looping{};
    std::int32_t brush_model{};
    std::vector<std::int32_t> riders;  // actors whose Tag == AttachTag
};
struct ParticleTriggerInfo {
    std::int32_t reference{};
    std::string name, tag;
    std::vector<std::pair<std::string, float>> outputs;  // cumulative delays
};
struct PainZoneInfo {
    std::int32_t reference{};
    std::string name;
    Vec3 location{};
    float damage_per_second{};
};
struct SavepointInfo {
    std::int32_t reference{};
    std::string name;
    Vec3 location{};
};
struct StarsTriggerInfo {
    std::int32_t reference{};
    std::string low_event, average_event, all_event;
    unsigned average_stars{6}, all_stars{8};
    Vec3 location{};
};
struct ExitInfo {
    std::int32_t report_card{}, change_level{};
    std::string report_card_tag, report_card_done_event, change_level_tag;
    std::string next_stem;  // lower case, no ".unr"
};
struct PeevesInfo {
    std::int32_t reference{};
    std::string name, tag, event, state;
    std::string orbit_point, first_path, exit_first_path;
    std::uint8_t vulnerable_to{};
    Vec3 location{};
    std::vector<std::int32_t> arena_doors;  // movers sealed by the encounter dispatcher
};

enum class RevealReceiver : std::uint8_t {
    light, gargoyle, flash, cutscene, mover, emitter, dispatcher, other
};
struct RevealStep {
    float at_seconds{};
    RevealReceiver receiver{RevealReceiver::other};
    std::int32_t reference{};
    std::string tag;
    // True when the step is reached only through a cutscene script `Trigger`
    // line (CutScene13 GargoyleLooperCut). Its time is the cutscene start.
    bool via_cutscene{};
};
// Everything one Lumos spellTrigger reaches, in dispatch order.
struct GargoyleGroup {
    std::int32_t spell_trigger{};
    std::string event;
    std::vector<RevealStep> steps;
    std::vector<std::int32_t> lights, gargoyles, flashes, cutscenes, platforms, emitters;
};

struct Layout {
    bool ok{};
    std::string error;
    std::vector<SpellTriggerInfo> spell_triggers;
    std::vector<TriggerLightInfo> lights;
    std::vector<GargoyleInfo> gargoyles;
    std::vector<ViewFlashInfo> flashes;
    std::vector<EmitterInfo> emitters;
    std::vector<MoverInfo> movers;
    std::vector<ParticleTriggerInfo> particle_triggers;
    std::vector<PainZoneInfo> pain_zones;
    std::vector<SavepointInfo> savepoints;
    std::vector<GargoyleGroup> groups;
    StarsTriggerInfo stars;
    ExitInfo exit;
    PeevesInfo peeves;

    [[nodiscard]] const MoverInfo* FindMover(std::int32_t reference) const;
    [[nodiscard]] const EmitterInfo* FindEmitter(std::int32_t reference) const;
    [[nodiscard]] const SpellTriggerInfo* FindSpellTrigger(std::int32_t reference) const;
    // Lumos platform movers: every mover carrying a hpparticle.lumosplatform.
    [[nodiscard]] std::vector<std::int32_t> PlatformMovers() const;
};

// Bounded, transactional census reader. ok=false (with error) when the map is
// not the Lumos Challenge shape; it never throws.
[[nodiscard]] Layout BuildLayout(const wand::Hp1ActorVisualCensus& census);

// --- Presentation state machines (pure, frame-stepped) -----------------------

// HarryPotter.gargoyle: auto state lookaround loops `red`; Trigger enters
// state green: change2green once, Sleep(1), gargoyle_eyes_growl, loop green.
enum class GargoylePhase : std::uint8_t { red, changing, waiting, green };
// skgargoyleAnims change2green length is not decoded yet; the scene passes the
// real clip length when it has one.
inline constexpr float kGargoyleChangeSeconds = 1.0F;
inline constexpr float kGargoyleGrowlDelaySeconds = 1.0F;
struct Gargoyle {
    GargoylePhase phase{GargoylePhase::red};
    float elapsed{};
};
struct GargoyleStep {
    const char* clip{"red"};
    float clip_seconds{};
    bool loop{true};
    bool play_growl{};  // true exactly once, on the frame the growl starts
};
bool Trigger(Gargoyle& gargoyle);
GargoyleStep Advance(Gargoyle& gargoyle, float seconds, float change_clip_seconds);
GargoyleStep Presentation(const Gargoyle& gargoyle);

// Engine.TriggerLight: TriggerTurnsOn/TriggerTurnsOff/TriggerToggle ramp the
// brightness linearly over ChangeTime. TriggerControl is treated as TurnsOn
// because the graph has no UnTrigger yet.
struct LightRamp {
    float level{};   // 0..1 of LightBrightness
    float target{};
    float change_time{2.0F};
};
LightRamp MakeLightRamp(const TriggerLightInfo& light);
bool Trigger(LightRamp& ramp, std::string_view state);
float Advance(LightRamp& ramp, float seconds);

// HPBase.TriggeredViewFlash -> PlayerPawn.ClientFlash(1, (980,808,300)).
// VR comfort: a short warm full-FOV tint, never a full white-out.
inline constexpr float kFlashAttackSeconds = .04F;
inline constexpr float kFlashDecaySeconds = .20F;
inline constexpr float kFlashPeakAlpha = .35F;
inline constexpr std::array<float, 3> kFlashColor{.980F, .808F, .300F};
struct ViewFlash {
    float elapsed{-1.0F};  // <0 idle
};
void Trigger(ViewFlash& flash);
float Advance(ViewFlash& flash, float seconds);  // returns tint alpha 0..peak

// House points awarded by HPBase.StarsTrigger.Touch.
[[nodiscard]] constexpr unsigned StarsTriggerPoints(unsigned stars, unsigned average, unsigned all) {
    return stars >= all ? 20U : stars >= average ? 10U : 5U;
}

// ZoneInfo bPainZone: DamagePerSec applies while Harry is inside. Health is
// in percent (100 = full) like the Peeves contact damage. At 0 Harry faints
// and respawns at the last touched savepoint (or the level start).
struct PainState {
    float health{100.0F};
    bool fainted{};
    std::int32_t last_savepoint{};
};
// Returns true on the frame health reaches 0.
bool ApplyPainZone(PainState& state, float damage_per_second, float seconds);
void ReachSavepoint(PainState& state, std::int32_t savepoint);
void Respawn(PainState& state);

// tut3Peeves in InitialState waitforTriggerLumos: Trigger goes straight to
// patrol (no grab intro, no boss camera). Combat reuses peeves::Motion.
struct LumosPeeves {
    peeves::Motion motion;
    bool released{}, defeat_signaled{};
};
bool Release(LumosPeeves& peeves);
// Flipendo hit; returns true when this hit defeats Peeves (signal his Event).
bool Hit(LumosPeeves& peeves);

// --- Director ----------------------------------------------------------------

struct DirectorRequests {
    std::vector<std::int32_t> start_movers;     // mover_trigger whose DelayTime elapsed
    std::vector<std::int32_t> signal_actors;    // MapEventGraph::Signal (Peeves defeat)
    std::vector<std::int32_t> growl_sounds;     // gargoyle_eyes_growl at this actor
    unsigned house_points{};                    // StarsTrigger award (once)
    // Host cross-check of the exit chain. The runtime travels through the graph's
    // TriggerChangeLevel node (MapEventKind::level_travel -> RequestLevelTravel).
    std::string travel_stem;
};

// Consumes MapEventGraph effects for Lev3_Lumos and owns the receiver state.
// Effects of other kinds or for unknown actors are ignored (returns false),
// so the caller can route every effect here before its generic handler.
class Director {
public:
    bool Load(const Layout& layout);
    // Returns true when the effect was consumed here. A deferred
    // mover_trigger returns true and comes back through start_movers. An
    // actor_spell on tut3Peeves is always consumed and counts as HitPeeves().
    bool Apply(const MapEventEffect& effect);
    // Host model of cutscene `trigger <tag>` lines. On device the cutscene
    // runner dispatches them into MapEventGraph, whose TriggerReportCard and TriggerChangeLevel nodes
    // end the map.
    bool ApplyCutsceneTrigger(std::string_view tag);
    void Advance(float seconds);
    bool HitPeeves();
    [[nodiscard]] DirectorRequests Drain();

    [[nodiscard]] GargoyleStep GargoyleAt(std::int32_t reference) const;
    [[nodiscard]] float LightLevel(std::int32_t reference) const;  // 0..1
    [[nodiscard]] bool Emitting(std::int32_t reference) const;
    [[nodiscard]] float FlashAlpha() const { return flash_alpha_; }
    [[nodiscard]] const LumosPeeves& peeves() const { return peeves_; }
    // The scene steps peeves::Advance on this motion with its arena route.
    [[nodiscard]] LumosPeeves& peeves() { return peeves_; }
    [[nodiscard]] const Layout& layout() const { return layout_; }
    [[nodiscard]] bool loaded() const { return loaded_; }

    // Small text state for the save bank. Delayed mover starts in flight are
    // saved as already started (the graph's mover state owns key position).
    [[nodiscard]] std::string Serialize() const;
    bool Restore(std::string_view state);

private:
    struct Delayed { double due{}; std::int32_t mover{}; };
    Layout layout_;
    std::map<std::int32_t, Gargoyle> gargoyles_;
    std::map<std::int32_t, std::pair<LightRamp, std::string>> lights_;
    std::map<std::int32_t, bool> emitting_;
    std::map<std::int32_t, float> mover_delay_;
    std::vector<std::int32_t> flash_refs_;
    std::vector<Delayed> delayed_;
    ViewFlash flash_;
    LumosPeeves peeves_;
    DirectorRequests requests_;
    double clock_{};
    float flash_alpha_{};
    bool awarded_{}, travel_requested_{}, loaded_{};
};

}  // namespace hpvr::quest::lumos_challenge
