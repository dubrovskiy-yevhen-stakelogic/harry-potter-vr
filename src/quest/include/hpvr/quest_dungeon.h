#pragma once

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_patrol.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// Lev3_Dungeon (Potions lesson, part 1). Portable gameplay layer in Unreal
// units, loaded from the owned map census. It owns the systems the generic
// event graph does not model: Snape's lesson and house-point deduction, the ingredient errand and
// its travel flags, NPC patrols, the bridge-collapse teleport, the Bloody Baron, class-proximity
// plates driving TriggerControl movers (open on Touch, close on UnTouch),
// GridMover-touches-trigger, GridResetTrigger, the pain zone, TriggerWind, TriggerLight and the
// exit ChangeLevel.
//
// Renderer, collision and audio stay in the Android scene; this layer only
// returns requests (mover effects, event tags, damage, poses, fades).
namespace hpvr::quest::dungeon {

// Campaign id of Lev3_Dungeon. The table row owns it; this constant only names it for tests and
// the cook verify block.
inline constexpr unsigned kLev3DungeonMapId = 17;
static_assert(FindQuestMap(kLev3DungeonMapId) && HasDungeonRuntime(kLev3DungeonMapId) &&
              FindQuestMap(kLev3DungeonMapId)->package_path == "Maps/Lev3_Dungeon.unr" &&
              FindQuestMap(kLev3DungeonMapId)->next_stem == "lev3_dungeonb", "campaign row 17 is Lev3_Dungeon");
inline constexpr std::string_view kPackagePath = "Maps/Lev3_Dungeon.unr";
inline constexpr std::string_view kStem = "lev3_dungeon";
inline constexpr std::string_view kNextStem = "lev3_dungeonb";

using Vec3 = patrol::Vec3;

// ChangeLevel names -> campaign stems: the shared QuestLevelStem (quest_maps.h).
using ::hpvr::quest::QuestLevelStem;

enum class Ingredient : std::uint8_t { moly, wiggentree_bark, dittany, flobberworm_mucus };
inline constexpr std::size_t kIngredientCount = 4;
std::optional<Ingredient> IngredientForClass(std::string_view qualified_class_name);
// The baseHarry travel bool the pickup sets.
std::string_view TravelFlagName(Ingredient ingredient);
// Pickup sound named by HProps.Molly/WiggentreeBark/Dittany (hub3_sfx).
inline constexpr std::string_view kIngredientPickupSound = "troll_booger_squish";

// Wizard card in Lev3_Dungeon (WizardCardIcon subclass, ID 49). quest_chest.h
// RewardCardId is a hard-coded list; until that becomes a generated table the dungeon layer
// resolves its own card here.
constexpr unsigned DungeonCardId(std::string_view folded_class_name) {
    return folded_class_name == "hprops.wcketteridge" ? 49U : 0U;
}
struct CardPickup {
    std::int32_t actor{};
    unsigned card_id{};
};

// baseHarry bHasMoly/bHasBark/bHasDittany/bHasMucus. The persistent copy is
// the travel inventory (ProgressSave::item_flags, campaign::kHas*); the
// runtime keeps this view and the scene converts with the two helpers below.
struct TravelFlags {
    std::array<bool, kIngredientCount> has{};
    [[nodiscard]] bool Has(Ingredient i) const { return has[static_cast<std::size_t>(i)]; }
};
constexpr std::uint32_t ItemFlagFor(Ingredient i) {
    switch (i) {
    case Ingredient::moly: return campaign::kHasMoly;
    case Ingredient::wiggentree_bark: return campaign::kHasBark;
    case Ingredient::dittany: return campaign::kHasDittany;
    case Ingredient::flobberworm_mucus: return campaign::kHasMucus;
    }
    return 0;
}
inline TravelFlags TravelFlagsFromItems(std::uint32_t item_flags) {
    TravelFlags flags;
    for (std::size_t i = 0; i < kIngredientCount; ++i)
        flags.has[i] = (item_flags & ItemFlagFor(static_cast<Ingredient>(i))) != 0;
    return flags;
}
// Sets the ingredient bits from `flags`; every other travel bit is kept.
inline std::uint32_t MergeTravelFlags(std::uint32_t item_flags, const TravelFlags& flags) {
    for (std::size_t i = 0; i < kIngredientCount; ++i) {
        const auto bit = ItemFlagFor(static_cast<Ingredient>(i));
        item_flags = flags.has[i] ? (item_flags | bit) : (item_flags & ~bit);
    }
    return item_flags;
}

struct Cylinder {
    Vec3 center{};
    float radius{}, height{};
};
// UE1 cylinder contact: radii and half heights overlap.
bool Touching(const Cylinder& a, const Cylinder& b);

struct IngredientPickup {
    std::int32_t actor{};
    Ingredient kind{};
    std::string event;
    Cylinder shape;
    bool collectable{};
};
struct HousePointGrant {
    std::int32_t actor{};
    std::string tag;
    int points{};
};
struct PatrolAssign {
    std::int32_t actor{}, destination{};
    std::string tag, character_tag;
};
struct Character {
    std::int32_t actor{}, first_point{};
    std::string class_name, object_name, tag, walk_anim, idle_anim;
    std::vector<std::string> bump_lines;
    Vec3 position{};
    float yaw{}, speed{146}, radius{22}, height{45}, ghost_damage{};
    bool follow_patrol{}, wait_for_trigger{}, ghost{};
};
struct ProximityTrigger {
    std::int32_t actor{};
    std::string tag, event, proximity_class;
    Cylinder shape;
    float retrigger_delay{};
    bool must_match_tag{}, once{};
    // Event reaches receivers other than TriggerControl movers, so a Touch
    // must also be dispatched through the MapEventGraph.
    bool dispatch_event{};
};
struct GridBlock {
    std::int32_t actor{};
    std::string class_name, event;
    Cylinder shape;
};
struct LevitationBlock {
    std::int32_t actor{};
    Cylinder shape;
};
struct GridReset {
    std::int32_t actor{};
    Cylinder shape;
    float retrigger_delay{};
};
// Engine.ZoneInfo bPainZone. Retail (Pawn.FootZoneChange/PainTimer): entering
// with the foot sets PainTime 0.01, then every 1 s TakeDamage(DamagePerSec *
// depth) with depth 0.4 foot + 0.4 body + 0.2 head. An empty DamageType becomes
// 'ZonePain', and Harry.TakeDamage sends 'ZonePain'/'pit' straight to
// hit_InstantPitDeath: such a zone is lethal on entry.
struct PainZone {
    std::int32_t zone_actor{};
    int damage_per_second{};
    bool kill{};
    std::string damage_type;  // folded; empty = retail default 'ZonePain'
    bool lethal{};            // DamagePerSec > 0 and DamageType ZonePain/pit: pit death on entry
};
inline constexpr float kPainTimerSeconds = 1.0F, kPainTimerFirstTick = 0.01F;
// Engine.TriggerWind. Retail wind only reaches particles (ParticleFX
// WindModifier, Fluffy's flute notes) through the native GetWind(); no pawn
// or baseHarry code reads it, so the gust never moves the player. The scene
// uses WindStrength() to bend WindModifier>0 emitters and play WindSound.
struct WindGust {
    std::int32_t actor{};
    std::string tag, state;
    Vec3 center{};
    // Radius is the world radius, WindRadius squared (Wind.uc). change_time 0
    // (unserialized) turns the gust on instantly, as retail DeltaTime/0 does.
    float radius{}, speed{}, yaw{}, change_time{};
    bool initially_on{};
};
struct FlickerLight {
    std::int32_t actor{};
    std::string tag, state;
    float change_time{};
    bool initially_on{true};
};
struct CutsceneCommand {
    std::string op, argument;
};
struct CutsceneScript {
    std::int32_t actor{};
    std::string object_name, tag;
    std::map<std::string, std::int32_t> casts, locs;  // alias -> actor
    std::array<std::int32_t, 10> cast_slots{};        // CastNScript track -> actor
    std::array<std::vector<CutsceneCommand>, 10> tracks;
    [[nodiscard]] std::int32_t Resolve(std::string_view alias) const;  // cast before locs, as lookupTarget
};
struct BridgeCollapse {
    std::int32_t cutscene{};
    std::string bridge_tag;
    std::vector<std::int32_t> bridge_movers;
    Vec3 landing{};
    float landing_yaw{}, fade_out{1.5F}, fade_in{3.5F};
};
struct LessonScene {
    std::int32_t cutscene{};
    std::string house_tag, patrol_tag;
};
struct ExitScene {
    std::int32_t cutscene{};
    std::string next_stem;
};

struct Layout {
    std::int32_t harry{}, snape{}, baron{};
    std::vector<IngredientPickup> ingredients;
    std::vector<CardPickup> cards;
    std::vector<HousePointGrant> grants;
    std::vector<PatrolAssign> assigns;
    std::vector<Character> characters;
    std::vector<ProximityTrigger> proximity;
    std::multimap<std::string, std::int32_t, std::less<>> control_movers;  // tag -> TriggerControl mover
    std::vector<GridBlock> grid_blocks;
    std::vector<LevitationBlock> levitation_blocks;
    std::vector<GridReset> grid_resets;
    std::vector<PainZone> pain_zones;
    std::vector<WindGust> winds;
    std::vector<FlickerLight> lights;
    std::vector<CutsceneScript> cutscenes;
    BridgeCollapse bridge;
    LessonScene lesson;
    ExitScene exit;
    patrol::Graph patrols;
    std::uint64_t fingerprint{};
    [[nodiscard]] const CutsceneScript* Cutscene(std::int32_t actor) const;
    [[nodiscard]] const Character* FindCharacter(std::int32_t actor) const;
};

// Fails on missing or inconsistent required data (no Harry, dangling patrol
// names, a bridge scene whose landing does not resolve). Optional systems a
// map lacks are left empty, so the same loader serves Lev3_DungeonB.
bool LoadLayout(const wand::Hp1ActorVisualCensus& census, Layout& output);

struct Inputs {
    Cylinder harry;
    std::map<std::int32_t, Vec3> levitation_positions;  // current block centres
    std::map<std::int32_t, Vec3> grid_positions;        // current GridMover centres
    std::int32_t harry_zone{};                          // ZoneInfo actor at the body centre, 0 = unknown
    std::int32_t harry_foot_zone{};                     // at the feet (FootRegion); 0 = use harry_zone
    std::int32_t harry_head_zone{};                     // at the eyes (HeadRegion); 0 = use harry_zone
    // Harry is captured by a cutscene: no damage, pain or grid reset.
    bool cinematic{};
    // Walkers the active cutscene has captured (its cast). Only these stop;
    // every other walker, the Baron included, keeps patrolling.
    std::set<std::int32_t> captured;
};
struct Output {
    std::vector<MapEventEffect> mover_effects;  // TriggerControl requests; enabled = open
    std::vector<std::string> dispatch;          // tags to send through MapEventGraph::Dispatch
    unsigned damage{};       // contact damage (Baron), subject to the scene's hurt window
    unsigned zone_damage{};  // PainTimer ticks of a typed pain zone; never dropped
    bool pit_death{};        // the feet entered a lethal ('ZonePain') pain zone
    bool grid_reset{};
};
struct ActorPose {
    std::int32_t actor{};
    Vec3 position{};
    float yaw{};
    std::string anim;
    bool moving{};
};
struct CollectResult {
    Ingredient kind{};
    std::string event;
};

inline constexpr float kBaronStunSeconds = 2.0F;
// GridMover blocks never drop in script, yet the 3blockroom triggers sit 232 uu below them. The
// port treats the pit triggers as columns: XY contact with the block above, up to this reach.
inline constexpr float kGridTriggerColumnReach = 400.0F;

class Runtime {
public:
    bool Load(const Layout& layout);
    [[nodiscard]] const Layout& layout() const { return layout_; }

    // MapEventGraph actor receivers handled here: GiveHousePoints,
    // TriggerSetBaseCharOnPatrolPath, BloodyBaron, TriggerWind, TriggerLight.
    bool OnEffect(const MapEventEffect& effect);
    // Class-proximity triggers this layer owns. The scene must not also
    // Touch them through its generic character-proximity loop.
    [[nodiscard]] bool OwnsTrigger(std::int32_t actor) const;

    // Ingredient pickups the Harry cylinder touches and that are still present.
    [[nodiscard]] std::vector<std::int32_t> TouchedIngredients(const Cylinder& harry) const;
    // Sets the travel flag. The caller then calls MapEventGraph::Signal(actor)
    // (Engine.Decoration.Destroyed fires Event) and plays kIngredientPickupSound.
    std::optional<CollectResult> Collect(std::int32_t actor);
    [[nodiscard]] bool Collected(std::int32_t actor) const { return collected_.contains(actor); }

    void OnCutsceneStarted(std::int32_t cutscene);
    // Every interpreted command. harry_track is the cast slot of the player.
    void OnCutsceneCommand(std::int32_t cutscene, bool harry_track, std::string_view op, std::string_view argument);
    void OnCutsceneFinished(std::int32_t cutscene);

    Output Advance(float seconds, const Inputs& inputs);

    int DrainHousePointDelta();
    std::optional<Vec3> DrainRelocation();
    std::optional<std::string> DrainTravel();

    [[nodiscard]] float fade_alpha() const { return fade_; }
    [[nodiscard]] std::vector<ActorPose> Poses() const;
    [[nodiscard]] float LightLevel(std::int32_t actor) const;
    [[nodiscard]] bool WindOn(std::int32_t actor) const;
    // TriggerWind Alpha (0..1); WindSpeed = Alpha * InitialWindSpeed.
    [[nodiscard]] float WindStrength(std::int32_t actor) const;
    // A cutscene moved a captured walker (MOVETO): continue its patrol from
    // there. Only X and Y are taken; Z stays the walker's own centre height,
    // because scene draws may be snapped to their feet.
    void SyncPosition(std::int32_t actor, const Vec3& unreal);
    [[nodiscard]] const TravelFlags& travel() const { return travel_; }
    void SetTravel(const TravelFlags& flags) { travel_ = flags; }
    [[nodiscard]] bool errand_assigned() const { return errand_; }
    [[nodiscard]] std::vector<Ingredient> ErrandRemaining() const;
    [[nodiscard]] bool bridge_collapsed() const { return bridge_collapsed_; }
    [[nodiscard]] int house_points_applied() const { return applied_points_; }
    [[nodiscard]] bool baron_active() const;

    [[nodiscard]] std::string Serialize() const;
    // Transactional: another map's state or a malformed bank changes nothing.
    bool Restore(std::string_view state);

private:
    struct WalkerState {
        patrol::Walker walker;
        bool ghost{};
        float stun{};
    };
    struct TriggerState {
        bool inside{}, consumed{};
        float ready{};
    };
    struct GustState {
        bool on{};
        float strength{};
    };
    struct LightState {
        bool on{true};
        float level{1};
    };
    void Emit(Output& out, std::string_view event, bool open, bool dispatch) const;
    bool CandidateTouches(const ProximityTrigger& trigger, const Inputs& inputs) const;
    WalkerState* Walker(std::int32_t actor);
    const WalkerState* Walker(std::int32_t actor) const;

    Layout layout_;
    std::vector<WalkerState> walkers_;
    std::map<std::int32_t, TriggerState> triggers_, resets_;
    std::map<std::int32_t, GustState> gusts_;
    std::map<std::int32_t, LightState> lights_;
    std::set<std::int32_t> collected_;
    TravelFlags travel_;
    std::optional<Vec3> relocation_;
    std::optional<std::string> travel_request_;
    int pending_points_{}, applied_points_{};
    float fade_{}, fade_target_{}, fade_rate_{};
    float pain_timer_{};  // PainTime: 0 = feet outside every pain zone, else seconds to the next tick
    bool errand_{}, bridge_collapsed_{}, loaded_{};
};

}  // namespace hpvr::quest::dungeon
