#pragma once

// Headless playthrough simulator. Loads a map's authored event graph
// (MapEventGraph), its CutScene scripts and its triggers from the owned
// census, drives a critical path (touch triggers, cast spells on targets,
// collect stars, complete runtime-owned actions) and proves that the retail
// exit (CutScene ChangeLevel or TriggerChangeLevel) is reachable. It never
// moves actors, renders or plays audio: geometry and AI stay assumptions that
// each step names in its reason.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_playthrough_campaign.h"  // campaign rows (kQuestMaps aliases) for every plug-in

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::playthrough {

// HPBase.CutScene CastNScript[] lines, one vector per present cast slot.
struct CutsceneScript {
    std::int32_t actor_reference{};
    std::string object_name, tag;  // folded
    bool play_on_load{};
    std::vector<std::vector<std::string>> tracks;
    std::vector<std::int32_t> track_actors;  // Cast[i] actor of each entry in `tracks`.
};
std::vector<CutsceneScript> LoadCutsceneScripts(const wand::Hp1ActorVisualCensus& census);

struct CutsceneRun {
    bool completed{};                     // Every track ran to its end or to ChangeLevel.
    std::vector<std::string> triggers;    // Folded Trigger arguments, in execution order.
    std::string change_level;             // QuestLevelStem of the first ChangeLevel line.
    std::vector<std::string> stuck_waits; // WAITFOR cues nothing in the scene sends.
};
// Parallel cue/WAITFOR interpreter over the authored lines (the same op subset
// the Quest runtime uses for progression: none, cue, waitfor, trigger,
// changelevel). on_trigger runs for each Trigger line as it executes.
// on_line runs for every executed line (track index into `tracks`, folded op, argument).
CutsceneRun RunCutscene(const CutsceneScript& scene,
                        const std::function<void(std::string_view)>& on_trigger = {},
                        const std::function<void(std::size_t, std::string_view, std::string_view)>& on_line = {});

enum class StepKind : std::uint8_t {
    touch,        // Harry enters the target's collision (Trigger, CutScene, SavePoint, StarsTrigger).
    spell,        // Cast `spell` on the target (SpellTrigger, actor or GridMover).
    collect_star, // Pick up one HProps.Star (target) or, with an empty target, every active star.
    signal,       // A runtime system completes the target's action (lesson passed, gnome beaten).
    dispatch,     // A runtime system (referee, scripted AI) broadcasts the tag in `target`.
    learn,        // Harry learns `spell` outside a lesson node (a lesson's signal teaches its own Spell).
    wait,         // Advance the clock by `seconds`.
    place,        // Bring the class a TT_ClassProximity Trigger waits for onto it: levitate a
                  // WingardiumBlock (needs spelllev), push a boulder (needs spellflip), or let
                  // the runtime walk an NPC in. `spell`, when given, must be that spell.
    pickup,       // walk over the pickups a map runtime spawned from `target` (FireSeeds of a plant).
    runtime,      // the plug-in's TagRuntime plays `target` (a boss fight, a match,
                  // a puzzle) with its real controller; the tags it broadcasts reach the graph.
    drive,        // run the plug-in's MapRuntime action `target` (a boss
                  // chase, a fight) to its end; the runtime's broadcasts reach the graph.
    walk,         // Harry walks onto an actor the tick controller owns (ingredient pickup,
                  // DestroyTrigger); the controller sees him there and reacts. Needs a tick controller.
    watch,        // Harry waits at `target` for `seconds` while the tick controller runs (a
                  // patrolling ghost opens a class-proximity door). Needs a tick controller.
};

struct Step {
    StepKind kind{};
    std::string target;  // Folded object name ("trigger17"), "#<actor ref>", or a tag for dispatch.
    std::string spell;   // spellflip, spellaloho, spelllev, spellincendio, spelllumas.
    float seconds{};
    std::string why;     // What the player or runtime does here (shown in reports).
    std::string carrier; // place: folded object the runtime moves onto the plate (empty: the controller picks one).
};

// --- Map runtime extension points: how a map's shipped controller is driven inside the simulator.

// a map's shipped runtime controllers (creatures, referees, bosses)
// driven headlessly by the route. Steps the controller claims (Handles) never
// reach the event graph directly: the controller applies them to its own state
// on owned data and grants progress keys ("runtime:<what>") that gates can
// name, so a door or switch behind a hazard opens to the route only once the
// shipped controller proved the hazard is beaten. Tags it returns are
// broadcast into the graph.
class RuntimeController {
public:
    virtual ~RuntimeController() = default;
    virtual bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) = 0;
    [[nodiscard]] virtual bool Handles(const Step& step) const = 0;
    struct Outcome {
        bool ok{};
        std::string effects, problem;
        std::vector<std::string> keys;   // progress keys granted
        std::vector<std::string> tags;   // tags to broadcast into the graph
        std::vector<std::string> log;    // report lines (proof details)
    };
    virtual Outcome Apply(const Step& step, const std::set<std::string>& known_spells) = 0;
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};

class Session;

// A map's own non-graph controller (fire seeds, boulders, ...), driven by the simulator next to
// MapEventGraph. It may claim a step whose target the graph does not own (a FireSeedPlant, a
// boulder, a FireSeedTrigger), runs the map's real controller code for it, and feeds that
// controller's outputs back through Session::RuntimeDispatch / RuntimeTouch. It also sees every
// graph effect (OnEffect) so mesh swaps and similar receivers run.
class SessionRuntime {
public:
    virtual ~SessionRuntime() = default;
    [[nodiscard]] virtual std::unique_ptr<SessionRuntime> Clone() const = 0;
    virtual bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) = 0;
    // True when the runtime owns this step. *ok, *summary and *issue are
    // filled as Session::Apply would; the session settles the graph after.
    virtual bool Apply(Session& session, const Step& step, bool* ok, std::string* summary, std::string* issue) = 0;
    virtual void OnEffect(Session& session, const MapEventEffect& effect) { (void)session; (void)effect; }
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};
using SessionRuntimeFactory = std::function<std::unique_ptr<SessionRuntime>()>;

// A map's own controller (referee, boss AI, puzzle) driven by the simulator instead of an assumed
// broadcast. It hears every cutscene `Trigger` line (and every dispatch step), plays runtime
// steps, and decides what a cutscene `ChangeLevel` line does on its map.
class TagRuntime {
public:
    virtual ~TagRuntime() = default;
    // A cutscene `Trigger <tag>` line or dispatch step (folded). Returns the tags it broadcasts.
    virtual std::vector<std::string> OnTag(std::string_view tag) = 0;
    // StepKind::runtime. Fills the tags to broadcast; false with `problem` when it cannot.
    virtual bool Run(std::string_view action, std::vector<std::string>& broadcasts, std::string& summary,
                     std::string& problem) = 0;
    // The stem the controller travels to for a cutscene ChangeLevel line; empty = ignored.
    virtual std::string OnChangeLevel(std::string_view stem) { return std::string(stem); }
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};
using TagRuntimeFactory = std::function<std::shared_ptr<TagRuntime>(
    const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& game_root, std::string* error)>;

struct SimResult;
// A map controller check replays a passed route through the map's
// own story controller (for example lev3_intro::Flow) and reports what that
// controller does. ok=false fails the run: the graph reaches the exit but the
// controller the runtime uses would not.
struct ControllerCheck {
    bool ok{};
    std::vector<std::string> log;       // Controller commands, in order.
    std::vector<std::string> problems;  // Disagreements with the graph run.
};
using ControllerDriver = std::function<ControllerCheck(const wand::Hp1ActorVisualCensus&, const SimResult&)>;

// A map's runtime director (e.g. lumos_challenge::Director) driven by the simulator the way the
// scene drives it: every graph effect goes to Apply first (true = consumed, the generic handler
// is skipped), cutscene `Trigger` lines go to CutsceneTrigger, Advance runs with the graph clock,
// and Drain hands back what the scene would do next.
struct ControllerRequests {
    std::vector<std::int32_t> start_movers;   // deferred mover_trigger (DelayTime elapsed)
    std::vector<std::int32_t> signal_actors;  // MapEventGraph::Signal (boss defeat, ...)
    std::string travel_stem;                  // level travel the controller requests
    std::vector<std::string> notes;           // house points and other runtime results
};
class DirectorController {
public:
    virtual ~DirectorController() = default;
    [[nodiscard]] virtual std::unique_ptr<DirectorController> Clone() const = 0;
    [[nodiscard]] virtual std::string name() const = 0;
    virtual bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) = 0;
    virtual bool Apply(const MapEventEffect& effect) = 0;
    virtual void CutsceneTrigger(std::string_view tag) { (void)tag; }
    virtual void Advance(float seconds) { (void)seconds; }
    [[nodiscard]] virtual ControllerRequests Drain() = 0;
    // One-line presentation/receiver state for the report ("" when nothing to say).
    [[nodiscard]] virtual std::string Describe() const { return {}; }
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};
using DirectorFactory = std::function<std::unique_ptr<DirectorController>()>;

// What a gameplay controller did in response to a sim input.
struct ControllerOutput {
    bool handled{};                      // The controller owns this input (the graph is not touched for it).
    std::string problem;                 // Non-empty: the controller refused it.
    std::vector<std::int32_t> signals;   // MapEventGraph::Signal (e.g. a destroyed pickup fires its Event).
    std::vector<std::string> dispatch;   // MapEventGraph::Dispatch tags.
    std::vector<std::int32_t> opened, closed;  // Movers the controller opens/closes itself (TriggerControl).
    std::vector<std::string> notes;
};

// A map's own gameplay controller (the code the Quest scene runs beside the MapEventGraph, e.g.
// dungeon::Runtime). When a plug-in supplies one, the session routes graph effects, cutscene
// lines, pickups and class-proximity plates through it exactly as the scene hooks do, so the run
// proves the controller's reactions, not only the authored graph.
class GameplayController {
public:
    virtual ~GameplayController() = default;
    [[nodiscard]] virtual std::unique_ptr<GameplayController> Clone() const = 0;
    virtual bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) = 0;
    virtual void OnEffect(const MapEventEffect& effect) { (void)effect; }
    virtual void OnCutsceneLine(std::int32_t scene, bool harry_track, std::string_view op, std::string_view argument) {
        (void)scene; (void)harry_track; (void)op; (void)argument;
    }
    virtual void OnCutsceneFinished(std::int32_t scene) { (void)scene; }
    // Harry touches a non-trigger actor (a pickup). Unhandled: the sim reports it.
    virtual ControllerOutput Pickup(std::int32_t actor) { (void)actor; return {}; }
    // A runtime-moved carrier enters a class-proximity plate the controller owns.
    virtual ControllerOutput Place(std::int32_t plate, std::string_view carrier) { (void)plate; (void)carrier; return {}; }
    [[nodiscard]] virtual bool OwnsTrigger(std::int32_t actor) const { (void)actor; return false; }
    // Progress keys the controller reached since the last call ("ctl:landed").
    virtual std::vector<std::string> DrainKeys() { return {}; }
    // Level travel the controller requested (scene RequestLevelTravel).
    [[nodiscard]] virtual std::optional<std::string> Travel() const { return std::nullopt; }
    // End-of-run summary lines for the report.
    [[nodiscard]] virtual std::vector<std::string> Summary() const { return {}; }
    // Controller failures (e.g. a save bank that does not restore); any entry fails the run.
    [[nodiscard]] virtual std::vector<std::string> Problems() const { return {}; }
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};
using GameplayFactory = std::function<std::unique_ptr<GameplayController>()>;

// What a tick controller may touch while the simulator drives it.
struct ControllerContext {
    MapEventGraph& graph;
    std::vector<std::string>& progress;  // Progress keys ("pickup:dittany1", "points:-3") the gates and report see.
    std::vector<std::string>& notes;     // Report lines (assumptions, runtime facts).
};
// A map's own runtime module (its Director/Session), driven by the simulator the way the Quest
// scene drives it: every graph effect goes to OnEffect first, and Advance runs each simulated
// tick with Harry's position. The controller routes its graph requests (Touch, Signal) itself.
class TickController {
public:
    virtual ~TickController() = default;
    [[nodiscard]] virtual std::unique_ptr<TickController> Clone() const = 0;
    virtual bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) = 0;
    virtual void OnEffect(const MapEventEffect& effect, ControllerContext& context) = 0;
    // A cutscene `Trigger <tag>` line (already dispatched to the graph).
    virtual void OnCutsceneTrigger(std::string_view /*tag*/, ControllerContext& /*context*/) {}
    virtual void Advance(float seconds, const std::array<float, 3>& harry_unreal, ControllerContext& context) = 0;
    // True when a walk step onto this actor means something to the controller.
    [[nodiscard]] virtual bool OwnsWalkTarget(std::int32_t reference) const = 0;
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};
using TickFactory = std::function<std::unique_ptr<TickController>()>;

// A map's own runtime controller (chase AI, boss
// fight, room director, referee) run inside the simulator instead of hand-written broadcasts,
// wired as in the Quest runtime. Every hook a map does not need has a no-op default.
class MapRuntime {
public:
    virtual ~MapRuntime() = default;
    // Every tag a cutscene `trigger` line or a dispatch step fires, before the
    // graph sees it. Returns tags to dispatch after it.
    virtual std::vector<std::string> OnTag(std::string_view tag) { (void)tag; return {}; }
    // An actor_trigger effect the graph raised for a receiver that has no
    // Event of its own (sneak guards, SneakBaseStation lures, TriggerToggleHasCloak,
    // TakeAllBeansTrigger), as the scene runtime's actor_trigger hook sees it.
    virtual std::vector<std::string> OnActorTrigger(std::int32_t reference, std::string_view object_name) {
        (void)reference; (void)object_name;
        return {};
    }
    // Every graph effect (actor_trigger, mover_trigger, ...), as the
    // runtime effect reducer sees it. Returns tags to dispatch.
    virtual std::vector<std::string> OnEffect(const MapEventEffect& effect) { (void)effect; return {}; }
    // A spell step on `reference`, before the graph (the projectile-impact
    // hook). True when the runtime consumed the projectile: the graph never
    // sees the hit. `problem` set means the cast cannot land (out of range).
    virtual bool OnSpell(std::int32_t reference, std::string_view spell, std::vector<std::string>& dispatch,
                         std::string& summary, std::string& problem) {
        (void)reference; (void)spell; (void)dispatch; (void)summary; (void)problem;
        return false;
    }
    // The session clock advanced; appends the tags the runtime broadcasts.
    virtual void Advance(float seconds, std::vector<std::string>& dispatch) { (void)seconds; (void)dispatch; }
    // A drive step. Appends the tags the runtime broadcasts, in order, and
    // returns false with `problem` when the action cannot finish (player killed,
    // fight never won, action not available in the current phase).
    virtual bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary,
                       std::string& problem) {
        (void)action; (void)dispatch; (void)summary;
        problem = "this map runtime has no drive actions";
        return false;
    }
    [[nodiscard]] virtual std::unique_ptr<MapRuntime> Clone() const = 0;
    // The front-end stem the runtime's end game returned to (FEBook.EndGame ->
    // credits -> MAIN), checked after every story_book effect; it ends the run there.
    [[nodiscard]] virtual std::optional<std::string> FrontEndExit() const { return std::nullopt; }
    // Checkpoint bank: the controller state the scene's CHALLENGE_WORLD
    // record keeps for it (QuestScene::SaveCheckpoint). nullopt = no bank, so a
    // checkpoint run fails while the hook is attached; "" = nothing to keep.
    [[nodiscard]] virtual std::optional<std::string> SaveState() const { return std::nullopt; }
    // Restores a bank into a freshly loaded controller (RestoreTransferredProgress).
    virtual bool RestoreState(std::string_view state) { return state.empty(); }

};
using MapRuntimeFactory =
    std::function<std::unique_ptr<MapRuntime>(const wand::Hp1ActorVisualCensus& census, std::string* error)>;

// result of a plug-in's runtime-controller proof (see MapPlugin::runtime_proof).
struct RuntimeProof {
    bool passed{};
    std::string error;              // Why the controller could not be won.
    std::vector<std::string> keys;  // Progress keys granted on success ("runtime:remchase_won").
    std::vector<std::string> log;   // Milestones, shown in the report.
};

// Spells a map offers from its campaign row (Incendio still needs a learn
// step or an earlier map's lesson).
std::set<std::string> MapSpells(unsigned map_id);

// A map plug-in: an authored critical path, or none to use the explorer.
// Maps 7+ register their own plug-ins (see RegisterPlugin).
struct MapPlugin {
    unsigned map_id{};
    std::string name;
    std::vector<Step> route;           // Empty: explore.
    bool auto_signal_actors{false};    // Scripted routes complete actor triggers only by explicit signal steps.
    // Spatial gates: a touch, spell or star pickup on `target` (folded object
    // name) is refused until every listed progress key has fired. Keys:
    // "mover:<object>" (mover opened), "scene:<object>" (cutscene played),
    // "actor:<object>", "spellhit:<object>", "tag:<tag>" (broadcast by a
    // cutscene or runtime), "learn:<spell>", "star:<object>". Gates encode the
    // doors and walls the event graph cannot see (BSP is not simulated).
    std::map<std::string, std::vector<std::string>> gates;
    bool use_previous_stars{true};     // CarriesStarsIn rows take the previous map's star total.
    // Explorer only: tags a non-graph runtime system (GameReferee, boss AI)
    // broadcasts once the player wins it. Tried when the graph saturates and
    // recorded as assumptions.
    std::vector<std::string> runtime_events;
    std::vector<std::string> notes;    // Assumptions shown in the report.
    // builds a fresh RuntimeController for each run.
    std::function<std::shared_ptr<RuntimeController>()> runtime_controller;
    // Runs the map's shipped runtime controller (referee chase, boss,
    // minigame) headlessly on the census before the route. On success its keys
    // are granted as progress keys, so a gate such as {"win", {"runtime:x"}}
    // lets the route broadcast the controller's result only once the controller
    // was actually won from owned data. A failed proof grants nothing and is
    // reported as a warning and a blocker.
    std::function<RuntimeProof(const wand::Hp1ActorVisualCensus&)> runtime_proof;
    SessionRuntimeFactory session_runtime;  // optional map controller (see SessionRuntime).
    TagRuntimeFactory tag_runtime;          // StepKind::runtime and cutscene triggers.
    ControllerDriver controller_check;      // replay a passed route through the map controller.
    DirectorFactory director;               // optional map director (see DirectorController).
    GameplayFactory gameplay;               // optional gameplay controller (see GameplayController).
    TickFactory tick;                       // optional tick controller (walk / watch steps).
    MapRuntimeFactory runtime;              // the map's controller for drive steps and tag hooks.
    bool story_book_interludes{false};      // the graph emits story_book and holds the relay (scene rule on map 29).
    // a dispatch step whose folded tag has a proof is accepted only
    // when the proof plays the map's own runtime controller from the owned
    // census (a minigame or boss won from the authored layout) and that
    // controller broadcasts exactly this tag. `detail` is recorded as an
    // assumption on success and as the rejection reason on failure.
    using TagProof = std::function<bool(const wand::Hp1ActorVisualCensus& census, std::string_view tag,
                                        std::string& detail)>;
    std::map<std::string, TagProof> runtime_proofs;
    // The same, for controllers that read class defaults from the
    // owned install (RunOptions::game_root; the broom lesson's Tut2.u). RunMap
    // binds the root and merges these into the session's proofs.
    using RootedTagProof = std::function<bool(const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& game_root,
                                              std::string_view tag, std::string& detail)>;
    std::map<std::string, RootedTagProof> rooted_runtime_proofs;
    // true when a dispatch of `tag` is proved by a controller
    // (runtime_proofs, rooted_runtime_proofs, or a runtime:<key> gate behind runtime_proof) rather
    // than only broadcast.
    [[nodiscard]] bool ProvesDispatch(std::string_view tag) const;
};

class PluginRegistry {
public:
    void Register(MapPlugin plugin);
    [[nodiscard]] const MapPlugin* Find(unsigned map_id) const;
    [[nodiscard]] std::vector<unsigned> Maps() const;
private:
    std::map<unsigned, MapPlugin> plugins_;
};
// Built-in plug-ins for maps 0-6 plus every per-map plug-in below.
PluginRegistry DefaultPlugins();
// Map 7 Lev2_Inc_B (quest_playthrough_inc_b.cpp): route plus the shipped tentacula/spiky-bush
// controllers as its RuntimeController.
MapPlugin IncendioChallengeTwo();
MapPlugin HogwartsFront2Plugin();  // quest_playthrough_map8.cpp
// Map 9 Lev2_RemChase: RemChasePlugin() in quest_playthrough_remchase.h.
MapPlugin HogwartsFront3Plugin();  // quest_playthrough_map10.cpp
MapPlugin Lev2Fire2Plugin();  // map 11 Lev2_Fire2 (quest_playthrough_fire2.cpp)
// Map 12 Lev2_fire1 (quest_playthrough_fire1.cpp): the retail critical path with the fire1::Level
// controller as session runtime. wizard_card collects all 21 seeds (FireSeedTrigger0 ->
// GiveWizardCardCutscene); otherwise only the three drawbridge seeds (NoWizardCard).
MapPlugin Lev2Fire1Plugin(bool wizard_card = true);
// Map 14 Lev3_Intro: Lev3IntroPlugin() in quest_playthrough_lev3_intro.h.
// Map 15 Lev3_Lumos (quest_playthrough_lev3_lumos.cpp): authored route driven through
// lumos_challenge::Director.
MapPlugin Lev3LumosPlugin();
MapPlugin PreDungeonPlugin();  // map 16 Lev3_PreDungeon (quest_playthrough_map16.cpp)
// Maps 17-19: PotionsDungeon (routes), DungeonBPlugin (quest_playthrough_dungeonb.h), PreTrollPlugin (quest_playthrough_map19.h).
// Map 20 Lev3_Troll: drives troll::TrollChapter (quest_playthrough_troll.cpp).
MapPlugin TrollChasePlugin();
// Map 21 Lev3_Quid2: Lev3Quid2Plugin() in quest_playthrough_lev3_quid2.h.
MapPlugin SneakPlugin();  // map 22 Lev4_Sneak (quest_playthrough_map22.cpp)
// Map 23 Lev4_Sneak2: drives sneak::Session (quest_playthrough_sneak2.cpp).
MapPlugin Sneak2Plugin();
// Map 24 Lev5_fluffy: fluffy_run::Plugin() in quest_playthrough_fluffy.h.
// Map 25 Lev5_Snare: drives snare::SnareRoom (quest_playthrough_map25.cpp).
MapPlugin SnarePlugin();
// Map 26 Lev5_FlyKeys: Lev5FlyKeysPlugin() in quest_playthrough_lev5_flykeys.h.
// map 27 Lev5_Chess. PlayChessBoard runs quest::chess::Session on the
// owned census layout (chess::LoadMapSetup): Harry walks in on `entry_column`
// (3 or 4, the BlockAll gap), then each turn points the wand at the next square
// of chess::ShortestWin (or of `scripted_moves`) and pulls the trigger.
struct ChessRunProof {
    int entry_column{};
    std::string board_object, exit_event, entry_square, error;
    unsigned pieces{}, explosions{}, harry_turns{}, rejected_presses{}, popups{};
    std::vector<int> moves;              // committed directions (0 +X ... 7 +X-Y)
    std::vector<std::string> dispatched; // folded Frame::dispatch tags
    bool won{}, harry_died{}, locked_after{};
    float seconds{};
    [[nodiscard]] std::string Moves() const;
    [[nodiscard]] std::string Summary() const;
};
ChessRunProof PlayChessBoard(const wand::Hp1ActorVisualCensus& census, int entry_column,
                             const std::vector<int>* scripted_moves = nullptr);
MapPlugin Lev5ChessPlugin();
// Map 28 Lev5_Final: Lev5FinalPlugin() in quest_playthrough_lev5_final.h (TagRuntime).
// Map 29 Snapes_Office: SnapesOfficePlugin() in quest_playthrough_snapes_office.h (MapRuntime).

struct ExitInfo {
    bool reached{};
    std::string stem;    // Normalised next map ("lev2_inc_b").
    std::string source;  // "cutscene2 ChangeLevel" or "triggerchangelevel1".
};

struct TraceEntry {
    Step step;
    bool accepted{};       // The graph accepted the input and something changed.
    std::string effects;   // Short summary of what fired.
};

struct Blocker {
    std::string exit;      // The exit candidate (cutscene / TriggerChangeLevel object).
    std::string reason;    // Why it was not reached.
    std::vector<std::string> chain; // Upstream senders and their state.
};

struct SimResult {
    unsigned map_id{};
    std::string map_stem, expected_next, plugin, mode;  // mode: "route" or "explore"
    bool loaded{}, passed{};
    std::string error;
    ExitInfo exit;
    std::vector<TraceEntry> trace;
    std::vector<std::string> assumptions;  // Runtime completions the run assumed (signals, dispatches).
    std::vector<std::string> warnings;     // Rejected steps, stuck cutscene waits, wrong exit.
    std::vector<Blocker> blockers;
    std::vector<std::string> runtime_log;  // Runtime-controller proof lines.
    bool runtime_proof_ran{}, runtime_proof_passed{};
    std::vector<std::int32_t> scene_order;  // cutscene actors in the order they started.
    std::vector<std::string> scenes_played;  // cutscene names in the order the run played them (load scenes first).
    bool controller_checked{}, controller_ok{};
    std::vector<std::string> controller_log, controller_problems;
    std::string controller_state;          // DirectorController::Describe at the end of the run.
    std::vector<std::string> required_steps, optional_steps; // Route necessity (route mode).
    std::uint32_t stars{}, carried_stars{}, cutscenes_run{}, nodes{}, cutscenes{};
};

struct RunOptions {
    std::uint32_t carried_stars{};
    bool necessity{true};          // Re-run the route with each step removed.
    unsigned explore_rounds{48};
    std::filesystem::path game_root;  // owned install for runtimes that read class defaults (may be empty).
};

// One map session over a loaded census. Copyable, so callers can fork it.
class Session {
public:
    bool Load(unsigned map_id, const wand::Hp1ActorVisualCensus& census, std::string* error = nullptr);
    void SetCarriedStars(std::uint32_t stars) { carried_stars_ = stars; graph_.SetCarriedStars(stars); }
    [[nodiscard]] std::uint32_t carried_stars() const { return carried_stars_; }
    void SetRuntimeController(std::shared_ptr<RuntimeController> controller) { runtime_controller_ = std::move(controller); }
    [[nodiscard]] const std::vector<std::string>& runtime_log() const { return runtime_log_; }
    // Marks a progress key as reached (runtime-controller proofs).
    void Grant(std::string key) { seen_.insert(std::move(key)); }
    // Installs the plug-in's session runtime (after Load). False when it rejects the census.
    bool SetSessionRuntime(std::unique_ptr<SessionRuntime> runtime, const wand::Hp1ActorVisualCensus& census,
                           std::string* error = nullptr);
    [[nodiscard]] SessionRuntime* session_runtime() const { return session_runtime_.get(); }
    // The plug-in's TagRuntime (each run builds its own).
    void SetTagRuntime(std::shared_ptr<TagRuntime> runtime) { tag_runtime_ = std::move(runtime); }
    [[nodiscard]] TagRuntime* tag_runtime() const { return tag_runtime_.get(); }
    // Loads the director against the census; false (with error) when it rejects the map.
    bool AttachDirector(std::unique_ptr<DirectorController> director, const wand::Hp1ActorVisualCensus& census,
                        std::string* error = nullptr);
    [[nodiscard]] const DirectorController* director() const { return director_.get(); }
    // Attaches a loaded gameplay controller (after Load, before StartLevel).
    void SetGameplay(std::unique_ptr<GameplayController> controller) { gameplay_.value = std::move(controller); }
    [[nodiscard]] const GameplayController* gameplay() const { return gameplay_.get(); }
    // Installs and loads a tick controller (call after Load, before StartLevel).
    bool SetTickController(std::unique_ptr<TickController> controller, const wand::Hp1ActorVisualCensus& census,
                           std::string* error = nullptr);
    [[nodiscard]] const TickController* tick_controller() const { return tick_.get(); }
    // Harry's simulated position (Unreal units): PlayerStart, then what each step targets.
    [[nodiscard]] const std::array<float, 3>& harry() const { return harry_position_; }
    // dispatch-step proofs (MapPlugin::runtime_proofs).
    void SetRuntimeProofs(std::map<std::string, MapPlugin::TagProof> proofs) { proofs_ = std::move(proofs); }
    // Sees every MapEventGraph effect the session drains, in order, so a
    // map controller (sneak::Session, ...) can be driven in parallel and checked.
    void SetEffectObserver(std::function<void(const MapEventEffect&)> observer) { observer_ = std::move(observer); }
    // the plug-in's MapRuntime.
    void SetRuntime(std::unique_ptr<MapRuntime> runtime) { runtime_.value = std::move(runtime); }
    // TriggerGotoStoryBook holds its relay and emits story_book (MapPlugin::story_book_interludes).
    void EnableStoryBookInterludes() { graph_.SetStoryBookInterludes(true); }
    [[nodiscard]] const MapRuntime* runtime() const { return runtime_.value.get(); }
    // Controller outputs: a broadcast tag (FireSeedTrigger Event) or a touch of
    // a graph trigger by a non-Harry actor (a boulder entering its plate).
    bool RuntimeDispatch(std::string_view tag);
    bool RuntimeTouch(std::int32_t reference);
    void Mark(std::string key) { seen_.insert(std::move(key)); }
    void Note(std::string text) { assumptions_.push_back(std::move(text)); }
    void SetAutoSignalActors(bool enabled) { auto_signal_actors_ = enabled; }
    void SetGates(std::map<std::string, std::vector<std::string>> gates) { gates_ = std::move(gates); }
    // Empty when the target is reachable; otherwise the first missing key.
    [[nodiscard]] std::string GateMissing(std::string_view target) const;
    [[nodiscard]] bool Seen(std::string_view key) const { return seen_.contains(std::string(key)); }
    // Applies one step and settles the graph (delays, cutscenes, movers).
    bool Apply(const Step& step, std::string* effects = nullptr, std::string* problem = nullptr);
    void StartLevel();  // Plays bLevelLoadStarts cutscenes.
    bool Settle(float seconds = 120.0F) { return Settle(seconds, nullptr); }
    // Same, appending what fired (movers, scenes, exits) to summary.
    bool Settle(float seconds, std::string* summary);
    [[nodiscard]] const ExitInfo& exit() const { return exit_; }
    [[nodiscard]] const MapEventGraph& graph() const { return graph_; }
    [[nodiscard]] const std::vector<CutsceneScript>& cutscenes() const { return scenes_; }
    [[nodiscard]] const std::vector<std::string>& assumptions() const { return assumptions_; }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    [[nodiscard]] std::uint32_t cutscenes_run() const { return cutscenes_run_; }
    // Cutscene names in the order they played.
    [[nodiscard]] const std::vector<std::string>& scene_names() const { return scene_names_; }
    // Cutscene actor references in the order they started (repeats included).
    [[nodiscard]] const std::vector<std::int32_t>& scene_order() const { return scene_order_; }
    [[nodiscard]] std::int32_t Resolve(std::string_view target) const;
    [[nodiscard]] std::string NameOf(std::int32_t reference) const;
    // Spell a SpellTrigger accepts, or the spell a SpellLearnTrigger teaches (its Spell class).
    [[nodiscard]] std::string SpellOf(std::int32_t reference) const;
    // Folded ClassProximityType of a TT_ClassProximity Trigger; empty for other triggers.
    [[nodiscard]] std::string ProximityClassOf(std::int32_t reference) const;
    // False for a Trigger only another class fires (TriggerType TT_ClassProximity / TT_Shoot).
    [[nodiscard]] bool HarryCanTouch(std::int32_t reference) const;
    // Spell needed to bring a proximity class onto its plate ("" = runtime-moved NPC).
    [[nodiscard]] static std::string CarrierSpell(std::string_view proximity_class);
    [[nodiscard]] bool Knows(std::string_view spell) const { return known_.contains(std::string(spell)); }
    [[nodiscard]] unsigned map_id() const { return map_id_; }
    // Progress fingerprint: grows when anything new fires, is consumed or signalled.
    [[nodiscard]] std::size_t progress() const { return seen_.size(); }
    [[nodiscard]] std::vector<Blocker> Diagnose() const;
    // Checkpoints (QuestScene::SaveCheckpoint / RestoreTransferredProgress).
    // graph_state is MapEventGraph::Serialize, the scene's ProgressSave::graph_state.
    // world_state holds every attached hook's SaveState bank (the controller banks
    // of the scene's CHALLENGE_WORLD record). sim_state is the simulator's own
    // bookkeeping (gate keys, learned spells, Harry's position), which stands for
    // the scene's door and actor bank and never goes into a ProgressSave.
    struct Checkpoint {
        std::string graph_state, world_state, sim_state;
        std::uint32_t stars{};
    };
    [[nodiscard]] std::optional<Checkpoint> SaveCheckpoint(std::string* error = nullptr) const;
    // Call on a session prepared without StartLevel (PrepareSession): the
    // level-load cutscenes do not replay, as in the scene. False changes nothing
    // the caller may rely on; discard the session.
    bool RestoreCheckpoint(const Checkpoint& checkpoint, std::string* error = nullptr);
    [[nodiscard]] std::size_t checkpoint_keys() const;  // "checkpoint:<SavePoint>" keys reached so far
private:
    bool HandleEffects(std::string* summary);
    bool RunScene(std::int32_t reference, std::string* summary);
    unsigned map_id_{};
    MapEventGraph graph_;
    std::vector<CutsceneScript> scenes_;
    std::map<std::int32_t, std::size_t> scene_by_ref_;
    std::map<std::string, std::int32_t> by_name_;
    std::map<std::int32_t, std::string> names_, spells_, proximity_;
    std::set<std::int32_t> shoot_only_;
    std::set<std::string> known_;
    std::set<std::string> seen_;              // "<kind>:<ref>" progress keys
    std::set<std::string> fired_tags_;        // every tag dispatched by a cutscene
    std::map<std::string, std::vector<std::string>> gates_;
    std::map<std::string, unsigned> mover_triggers_;
    std::vector<std::string> assumptions_, warnings_, scene_names_;
    std::vector<std::int32_t> scene_order_;
    std::function<void(const MapEventEffect&)> observer_;
    std::map<std::string, MapPlugin::TagProof> proofs_;
    const wand::Hp1ActorVisualCensus* census_{};           // set by Load; the caller keeps it alive (runtime proofs).
    ExitInfo exit_;
    std::uint32_t cutscenes_run_{}, carried_stars_{};
    bool auto_signal_actors_{};
    std::shared_ptr<RuntimeController> runtime_controller_;  // (shared by forks)
    std::vector<std::string> runtime_log_;
    // Copyable owner of the session runtime (Session stays copyable).
    struct SessionRuntimeHolder {
        std::unique_ptr<SessionRuntime> value;
        SessionRuntimeHolder() = default;
        SessionRuntimeHolder(const SessionRuntimeHolder& other) : value(other.value ? other.value->Clone() : nullptr) {}
        SessionRuntimeHolder& operator=(const SessionRuntimeHolder& other) {
            if (this != &other) value = other.value ? other.value->Clone() : nullptr;
            return *this;
        }
        SessionRuntimeHolder(SessionRuntimeHolder&&) noexcept = default;
        SessionRuntimeHolder& operator=(SessionRuntimeHolder&&) noexcept = default;
        ~SessionRuntimeHolder() = default;
        [[nodiscard]] SessionRuntime* get() const { return value.get(); }
    } session_runtime_;
    std::shared_ptr<TagRuntime> tag_runtime_;
    std::vector<std::string> runtime_broadcasts_;   // queued while a cutscene runs
    void Broadcast(const std::vector<std::string>& tags, std::string* summary);
    // Copy clones the director, so a forked session forks its state too.
    struct DirectorHolder {
        std::unique_ptr<DirectorController> value;
        DirectorHolder() = default;
        DirectorHolder(const DirectorHolder& other) : value(other.value ? other.value->Clone() : nullptr) {}
        DirectorHolder& operator=(const DirectorHolder& other) {
            if (this != &other) value = other.value ? other.value->Clone() : nullptr;
            return *this;
        }
        DirectorHolder(DirectorHolder&&) noexcept = default;
        DirectorHolder& operator=(DirectorHolder&&) noexcept = default;
        ~DirectorHolder() = default;
        [[nodiscard]] DirectorController* get() const { return value.get(); }
    } director_;
    std::map<std::string, unsigned> consumed_;  // director-consumed effects per key
    bool PumpDirector(std::string* summary);
    // deep-copies the gameplay controller so a copied Session forks its state too.
    struct GameplayHolder {
        std::unique_ptr<GameplayController> value;
        GameplayHolder() = default;
        GameplayHolder(const GameplayHolder& other) : value(other.value ? other.value->Clone() : nullptr) {}
        GameplayHolder& operator=(const GameplayHolder& other) {
            if (this != &other) value = other.value ? other.value->Clone() : nullptr;
            return *this;
        }
        GameplayHolder(GameplayHolder&&) noexcept = default;
        GameplayHolder& operator=(GameplayHolder&&) noexcept = default;
        ~GameplayHolder() = default;
        [[nodiscard]] GameplayController* get() const { return value.get(); }
    } gameplay_;
    bool ApplyGameplay(const ControllerOutput& output, std::string* summary);
    void DrainGameplayKeys();
    std::int32_t harry_{};
    // tick controller slot (clones on copy) and Harry's simulated position.
    struct TickHolder {
        std::unique_ptr<TickController> value;
        TickHolder() = default;
        TickHolder(const TickHolder& other) : value(other.value ? other.value->Clone() : nullptr) {}
        TickHolder& operator=(const TickHolder& other) {
            if (this != &other) value = other.value ? other.value->Clone() : nullptr;
            return *this;
        }
        TickHolder(TickHolder&&) noexcept = default;
        TickHolder& operator=(TickHolder&&) noexcept = default;
        ~TickHolder() = default;
        [[nodiscard]] TickController* get() const { return value.get(); }
    } tick_;
    std::map<std::int32_t, std::array<float, 3>> locations_;
    std::array<float, 3> harry_position_{};
    void AdvanceTick(float seconds, std::string* summary);
    // Copying a session clones its runtime, so forks never share controller state.
    struct RuntimeSlot {
        std::unique_ptr<MapRuntime> value;
        RuntimeSlot() = default;
        RuntimeSlot(const RuntimeSlot& other) : value(other.value ? other.value->Clone() : nullptr) {}
        RuntimeSlot& operator=(const RuntimeSlot& other) {
            if (this != &other) value = other.value ? other.value->Clone() : nullptr;
            return *this;
        }
        RuntimeSlot(RuntimeSlot&&) noexcept = default;
        RuntimeSlot& operator=(RuntimeSlot&&) noexcept = default;
        ~RuntimeSlot() = default;
    } runtime_;
    // The MapRuntime hook for a fired tag, then the graph dispatch.
    bool FireTag(std::string_view tag, std::string_view source, std::string* summary);
    bool DispatchRuntime(const std::vector<std::string>& tags, std::string_view from, std::string* summary);
    std::map<std::int32_t, unsigned> runtime_hits_;  // spells a map runtime consumed, per actor
    void Absorb(std::vector<std::string>& keys, std::vector<std::string>& notes, std::string* summary);
    void StartMover(std::int32_t reference, std::string* summary);
};

SimResult RunRoute(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const MapPlugin& plugin,
                   const RunOptions& options = {});
// RunRoute's set-up and grading for drivers outside the simulator
// (quest_playthrough_saves.h). start_level=false skips the level-load cutscenes
// for a session that restores a checkpoint next.
SimResult PrepareSession(unsigned map_id, const wand::Hp1ActorVisualCensus& census, Session& session,
                         const MapPlugin& plugin, const RunOptions& options, bool start_level);
void FinishSession(SimResult& result, const Session& session);
// gates: optional plug-in whose spatial gates the explorer respects.
SimResult Explore(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const RunOptions& options = {},
                  const MapPlugin* gates = nullptr);
// Plug-in route when registered, explorer otherwise.
SimResult RunMap(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const PluginRegistry& plugins,
                 const RunOptions& options = {});

// Greedy one-step-at-a-time removal: the smallest sub-route (of `route`) that
// still reaches the expected exit. Feeds plug-in authoring from an explorer trace.
std::vector<Step> MinimizeRoute(unsigned map_id, const wand::Hp1ActorVisualCensus& census, std::vector<Step> route,
                                const MapPlugin& settings, const RunOptions& options = {});

std::string FormatReport(const std::vector<SimResult>& results, std::string_view header = {});

// SnareRoom state of a Lev5_Snare session (nullopt for other maps).
struct SnareRunStatus {
    bool encounter_active{}, pen_closed{}, complete{}, snares_idle{};
    float target_range{}, face_yaw{}, damage{};
    unsigned casts{};
    std::vector<int> kid_stages;          // _iCurrentIdleAnim per kid (1..6), census order
    std::vector<std::int32_t> kid_actors;
    std::vector<unsigned> snare_triggers; // TriggerActor calls per snare, census order
};
std::optional<SnareRunStatus> SnareStatus(const Session& session);
std::string DescribeGraph(const Session& session);  // --dump text

}  // namespace hpvr::quest::playthrough
