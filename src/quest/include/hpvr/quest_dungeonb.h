#pragma once

// Lev3_DungeonB ("Potions Challenge", campaign id 18): census layout and the
// gameplay state that is specific to this map family (Hub3.BloodyBaron
// patrols, Baron class-proximity triggers with UnTouch, TriggerControl
// receivers, ingredient pickups, DestroyTrigger, signed GiveHousePoints,
// pain-zone pits, gargoyle/Lumos-platform reveal state, the self re-arming
// floor loops and the Snape exit cutscene).
//
// The MapEventGraph stays the only owner of trigger/dispatcher timing. This
// module consumes its effects, owns the receiver state, and asks the scene for
// graph calls (Touch/Signal) and world changes through DirectorRequests. It
// never moves geometry, plays audio or renders. All positions are Unreal units
// (X forward, Y right, Z up) so authored values stay literal.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"

#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hpvr::quest::dungeonb {

// Campaign row 18. The names below are views of that row so the tests and the cook agree with it.
inline constexpr unsigned kLev3DungeonBMapId = 18;
inline constexpr const QuestMapDescriptor& kLev3DungeonBRow = *FindQuestMap(kLev3DungeonBMapId);
inline constexpr std::string_view kLev3DungeonBPackage = kLev3DungeonBRow.package_path;
inline constexpr std::string_view kLev3DungeonBMenuTitle = kLev3DungeonBRow.menu_title;
inline constexpr std::string_view kLev3DungeonBObjectiveKey = kLev3DungeonBRow.objective_key;
inline constexpr std::string_view kLev3DungeonBNextStem = kLev3DungeonBRow.next_stem;
inline constexpr unsigned kLev3DungeonBDobbyIndex = kLev3DungeonBRow.dobby_index;
static_assert(kLev3DungeonBPackage == "Maps/Lev3_DungeonB.unr" && kLev3DungeonBNextStem == "lev3_pretroll" &&
              kLev3DungeonBDobbyIndex == 23, "campaign row 18 is Lev3_DungeonB");

// HProps.WCWoodcroft ("Hengist of Woodcroft"), behind the dragon-statue door.
inline constexpr unsigned kWoodcroftCardId = 96;

inline constexpr std::string_view kSquishSound = "HPSounds.Hub3_sfx.troll_booger_squish";
inline constexpr std::string_view kGrowlSound = "HPSounds.critters2_sfx.gargoyle_eyes_growl";

using Vec3 = std::array<float, 3>;

// Engine.Actor ESpellType. spellTrigger.BeginPlay derives spellName from
// eVulnerableToSpell on every map, so the enum is authoritative.
enum class SpellType : std::uint8_t {
    none = 0, alohomora = 1, incendio = 2, locomotor_wibbly = 3, lumos = 4, nox = 5,
    wingardium = 7, flipendo = 13, unknown = 255
};
[[nodiscard]] SpellType DecodeSpellType(std::uint8_t value);
[[nodiscard]] std::string_view SpellClassName(SpellType spell);

struct SpellTriggerInfo {
    std::int32_t reference{};
    std::string name, tag, event;
    SpellType spell{SpellType::unknown};
    std::string spell_class;
    Vec3 location{};
};
struct PatrolPointInfo {
    std::int32_t reference{};
    std::string name, next_name;  // folded object names
    Vec3 location{};
};
// Hub3.BloodyBaron. Class defaults: nGhostDamage 5, CollisionRadius 32,
// walkAnimName Float, Opacity 0.3, no player blocking (so bump() never
// fires: contact damage comes only from the patrol Tick distance test).
struct BaronInfo {
    std::int32_t reference{};
    std::string name, tag;
    Vec3 location{};
    float damage{5.0F}, air_speed{90.0F}, radius{32.0F}, height{100.0F};
    bool wait_for_trigger{};
    float yaw_units{};                 // authored Rotation.Yaw
    std::string first_point;           // folded firstPatrolPointObjectName
    std::vector<std::int32_t> route;   // patrol point refs in visiting order
    std::vector<Vec3> route_points;
    bool route_closed{};               // last NextPatrol returns to the first
};
enum class ReceiverKind : std::uint8_t { mover, light, wind, sound, baron, other };
struct ControlReceiver {
    std::int32_t reference{};
    ReceiverKind kind{ReceiverKind::other};
    std::string state;  // folded InitialState
};
// Engine.Trigger with TriggerType=TT_ClassProximity (2).
struct ProximityTriggerInfo {
    std::int32_t reference{};
    std::string name, event, proximity_class;  // proximity_class folded, e.g. "bloodybaron"
    Vec3 location{};
    float radius{40.0F}, height{40.0F};
    std::vector<ControlReceiver> receivers;  // actors tagged Event
};
struct TriggerLightInfo {
    std::int32_t reference{};
    std::string name, tag, state;
    float change_time{};
    bool initially_on{};
    std::uint8_t brightness{}, hue{}, saturation{255}, radius{};
    Vec3 location{};
};
struct WindInfo {
    std::int32_t reference{};
    std::string name, tag, state;
    float speed{}, change_time{};
    unsigned radius{};
    Vec3 location{};
};
enum class Ingredient : std::uint8_t { dittany, flobberworm_mucus };
struct PickupInfo {
    std::int32_t reference{};
    std::string name, event;
    Ingredient kind{Ingredient::dittany};
    Vec3 location{};
    float radius{22.0F}, height{22.0F};
};
struct DestroyTriggerInfo {
    std::int32_t reference{};
    std::string name, tag;
    std::vector<std::string> events;  // folded Events[0..7]
    Vec3 location{};
    float radius{40.0F}, height{40.0F};
    std::vector<std::int32_t> victims;  // actors tagged by any of the events
};
struct HousePointsInfo {
    std::int32_t reference{};
    std::string name, tag;
    int points{};
};
struct PainZoneInfo {
    std::int32_t reference{};
    std::string name;
    float damage_per_second{};
    bool destructive{};
};
struct MoverInfo {
    std::int32_t reference{};
    std::string name, class_name, tag, event, state, attach_tag;
    Vec3 location{};
    float move_time{1.0F}, stay_open_time{4.0F}, delay_time{};
    bool once{};
};
struct EmitterInfo {
    std::int32_t reference{};
    std::string name, tag;
    bool initially_emitting{true};
    std::int32_t carrier{};      // mover whose AttachTag == tag
    Vec3 offset_from_carrier{};  // rider location minus carrier location
    Vec3 location{};
};
struct GargoyleInfo { std::int32_t reference{}; std::string name, tag; Vec3 location{}; };
struct ViewFlashInfo { std::int32_t reference{}; std::string name, tag; };
struct CutsceneInfo {
    std::int32_t reference{};
    std::string name, tag;
    bool touch_starts{true}, level_load_starts{};
    std::vector<std::string> trigger_lines;  // folded tags of `Trigger X` lines
    std::string change_level_stem;           // folded, no ".unr"; empty if none
    std::vector<std::string> unknown_ops;    // retail typos such as "noen"
};
// A Dispatcher whose outputs reach a mover that re-triggers the dispatcher
// from its own Event (Mover.FinishedOpening; DoClose only UnTriggers).
struct FloorLoop {
    std::int32_t dispatcher{};
    std::string tag;
    std::vector<std::pair<std::int32_t, float>> tiles;  // mover, cumulative delay
    std::int32_t rearm_mover{};
};
struct CardInfo { std::int32_t reference{}; std::string name; unsigned id{}; Vec3 location{}; };
struct ExitInfo {
    std::int32_t cutscene{};
    std::string cutscene_tag, next_stem;
    std::int32_t house_points_actor{};
    int house_points{};
};

struct Layout {
    bool ok{};
    std::string error;
    std::vector<SpellTriggerInfo> spell_triggers;
    std::vector<PatrolPointInfo> patrol_points;
    std::vector<BaronInfo> barons;
    std::vector<ProximityTriggerInfo> proximity_triggers;
    std::vector<TriggerLightInfo> lights;
    std::vector<WindInfo> winds;
    std::vector<PickupInfo> pickups;
    std::vector<DestroyTriggerInfo> destroy_triggers;
    std::vector<HousePointsInfo> house_points;
    std::vector<PainZoneInfo> pain_zones;
    std::vector<MoverInfo> movers;
    std::vector<EmitterInfo> emitters;
    std::vector<GargoyleInfo> gargoyles;
    std::vector<ViewFlashInfo> flashes;
    std::vector<CutsceneInfo> cutscenes;
    std::vector<FloorLoop> floor_loops;
    std::vector<CardInfo> cards;
    std::vector<std::int32_t> savepoints, block_alls;
    // Event/OutEvents tags that no actor carries (floorloop3), sorted.
    std::vector<std::string> dangling_tags;
    ExitInfo exit;
    std::uint64_t fingerprint{};

    [[nodiscard]] const MoverInfo* FindMover(std::int32_t reference) const;
    [[nodiscard]] const SpellTriggerInfo* FindSpellTrigger(std::int32_t reference) const;
    [[nodiscard]] const BaronInfo* FindBaron(std::int32_t reference) const;
    [[nodiscard]] const PainZoneInfo* FindPainZone(std::int32_t reference) const;
    [[nodiscard]] const CutsceneInfo* FindCutscene(std::int32_t reference) const;
    // Lumos platform movers: every mover carrying a LumosPlatform emitter.
    [[nodiscard]] std::vector<std::int32_t> PlatformMovers() const;
};

// Bounded census reader. ok=false (with error) when the map has no Bloody
// Baron or no ingredient pickup; it never throws.
[[nodiscard]] Layout BuildLayout(const wand::Hp1ActorVisualCensus& census);

// --- Small pure models -------------------------------------------------------

// Signed HPBase.GiveHousePoints. Positive awards keep the existing
// campaign::AddHousePoints law; negative values come off Gryffindor only and
// clamp at zero (baseHarry.AddHousePoints with a negative argument).
void ApplySignedHousePoints(std::array<unsigned, 4>& houses, int delta, std::uint32_t seed);

// Engine.TriggerLight ramp. TurnsOn/TurnsOff go to 1/0; Toggle flips;
// Control goes to the opposite of bInitiallyOn on Trigger and back on
// UnTrigger. Level moves linearly over ChangeTime (instant when 0).
struct LightRamp {
    float level{}, target{}, change_time{};
};
LightRamp MakeLightRamp(const TriggerLightInfo& light);
void TriggerLight(LightRamp& ramp, const TriggerLightInfo& light);
void UnTriggerLight(LightRamp& ramp, const TriggerLightInfo& light);
float Advance(LightRamp& ramp, float seconds);

// Bloody Baron runtime. idle (loop float) until Trigger when bWaitForTrigger;
// patrol flies straight to each point at AirSpeed and advances within
// baseChar.fNavPointColRadius (50); Harry closer than CollisionRadius takes
// nGhostDamage and the Baron goes stunned (stop, Reaction2Harry, then back to
// the same patrol target). DestroyTrigger removes it.
inline constexpr float kNavPointRadius = 50.0F;
// skbloodybaronAnims Reaction2Harry length is not decoded yet; the scene can
// pass the real clip length through Director::SetStunSeconds.
inline constexpr float kDefaultStunSeconds = 1.0F;
inline constexpr float kBaronOpacity = 0.3F;
// HPVR health is a percentage of retail baseHarry MaxLifePotions (50), so a
// raw nGhostDamage of 10 costs 20 percent and five touches kill, as in retail.
inline constexpr float kRetailMaxLifePotions = 50.0F;
[[nodiscard]] unsigned HealthPercentDamage(float retail_damage);
// Subtracts HealthPercentDamage from a 0..100 health; true when it reaches 0.
bool ApplyRetailDamage(unsigned& health, float retail_damage);
enum class BaronPhase : std::uint8_t { idle, patrol, stunned, destroyed };
struct Baron {
    BaronPhase phase{BaronPhase::idle};
    Vec3 location{};
    float yaw_units{};
    std::size_t target{};
    float stun_left{};
};
struct BaronPose {
    std::int32_t reference{};
    Vec3 location{};
    float yaw_units{};
    const char* clip{"Float"};
    bool loop{true}, visible{true};
    float opacity{kBaronOpacity};
};

// Harry as the director needs him. location is the collision centre.
struct HarryState {
    Vec3 location{};
    float radius{15.0F}, height{42.0F};
    std::int32_t zone{};       // ZoneInfo actor reference Harry stands in, 0 = none
    bool in_cutscene{}, alive{true};
};

// Travel flags (baseHarry `var travel`). No retail script reads them; they
// only carry over to later maps.
struct TravelFlags {
    bool has_dittany{}, has_mucus{};
};

struct SoundRequest {
    std::int32_t actor{};
    std::string asset;
};
struct DirectorRequests {
    std::vector<std::int32_t> touch_triggers;  // MapEventGraph::Touch (Baron entered)
    std::vector<std::int32_t> signal_actors;   // MapEventGraph::Signal (ingredient Destroyed -> Event)
    std::vector<std::int32_t> close_movers;    // UnTrigger on a TriggerControl mover
    std::vector<std::int32_t> untrigger_lights;  // UnTrigger on a TriggerLight (world_fx relights TriggerControl torches)
    std::vector<std::int32_t> hide_actors;     // destroyed actors (pickups, Barons, DestroyTrigger victims)
    std::vector<SoundRequest> sounds;          // positional one-shots at an actor
    std::vector<std::int32_t> pickups;         // ingredient actors collected this frame
    int house_points{};                        // signed sum of GiveHousePoints
    float damage{};                            // health damage to Harry this frame
    Vec3 push_direction{};                     // unit XY from the Baron to Harry (comfort push-back)
    unsigned flashes{};                        // TriggeredViewFlash activations
    bool pit_death{};                          // Harry entered a bPainZone (ZonePain -> hit_InstantPitDeath)
    [[nodiscard]] bool empty() const;
};

// Routes the graph-facing requests (touch_triggers, signal_actors) and clears
// them. Effects the graph emits stay in the graph for the caller to drain.
bool ApplyGraphRequests(MapEventGraph& graph, DirectorRequests& requests);

class Director {
public:
    bool Load(const Layout& layout);
    // Returns true when the effect was consumed here. mover_trigger, sound,
    // music and cutscene effects are observed but never consumed.
    bool Apply(const MapEventEffect& effect);
    // Cutscene `Trigger <tag>` lines reach the receivers through
    // MapEventGraph::Dispatch (quest_scene.cpp cutscene op "trigger").
    // The playthrough simulator (quest_playthrough_dungeonb.cpp) passes cutscene
    // `Trigger <tag>` lines here; true when a DungeonB house-points receiver handled it.
    bool ApplyCutsceneTrigger(std::string_view tag);
    void Advance(float seconds, const HarryState& harry);
    void SetStunSeconds(float seconds);
    [[nodiscard]] DirectorRequests Drain();

    [[nodiscard]] std::vector<BaronPose> Poses() const;
    [[nodiscard]] const Baron* FindBaron(std::int32_t reference) const;
    [[nodiscard]] float LightLevel(std::int32_t reference) const;   // 0..1, 1 when unknown
    [[nodiscard]] float WindLevel(std::int32_t reference) const;    // 0..1 of WindSpeed
    [[nodiscard]] bool Emitting(std::int32_t reference) const;
    [[nodiscard]] bool GargoyleGreen(std::int32_t reference) const;
    [[nodiscard]] bool Destroyed(std::int32_t reference) const;
    [[nodiscard]] bool InsideProximity(std::int32_t trigger) const;
    [[nodiscard]] const TravelFlags& travel() const { return travel_; }
    [[nodiscard]] const Layout& layout() const { return layout_; }
    [[nodiscard]] bool loaded() const { return loaded_; }

    // Small text state for the map's save bank (with the graph state).
    [[nodiscard]] std::string Serialize() const;
    // Transactional: a foreign, malformed or out-of-range state changes nothing.
    bool Restore(std::string_view state);

private:
    void UnTouch(const ProximityTriggerInfo& trigger);
    void Destroy(std::int32_t reference);
    Layout layout_;
    std::map<std::int32_t, Baron> barons_;
    std::map<std::int32_t, LightRamp> lights_;
    std::map<std::int32_t, LightRamp> winds_;
    std::map<std::int32_t, bool> emitting_;
    std::map<std::int32_t, float> growl_due_;  // gargoyle -> seconds until growl (<0 done)
    std::set<std::int32_t> green_, destroyed_, given_points_;
    std::set<std::pair<std::int32_t, std::int32_t>> inside_;  // (trigger, baron)
    std::int32_t zone_{};
    TravelFlags travel_;
    DirectorRequests requests_;
    float stun_seconds_{kDefaultStunSeconds};
    bool loaded_{};
};

}  // namespace hpvr::quest::dungeonb
