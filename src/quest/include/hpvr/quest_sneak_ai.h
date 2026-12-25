#pragma once

// Sneak guards for the cloak chapter (Lev4_Sneak = campaign id 22, Lev4_Sneak2 = id 23): Filch
// and Mrs Norris patrols, sight and hearing, lures through SneakBaseStation /
// SneakToStationNavPoint routing, the caught sequence and the request to restart from the last
// save.
//
// No retail script text is reproduced. Geometry stays with the caller: line of sight and guard
// movement clipping come in through callbacks, so this module is pure and host-testable.
// Coordinates are Unreal units with Z up.

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_cloak.h"
#include "hpvr/quest_maps.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::sneak {

using Vec3=std::array<float,3>;

// Map ids and the sneak capability come from the campaign table (quest_maps.h).
inline constexpr unsigned kSneakUpMapId=::hpvr::quest::kLev4SneakMapId;     // Maps/Lev4_Sneak.unr
inline constexpr unsigned kSneakDownMapId=::hpvr::quest::kLev4Sneak2MapId;  // Maps/Lev4_Sneak2.unr
constexpr bool IsSneakMap(unsigned id){return ::hpvr::quest::IsSneakQuestMap(id);}

// Texture.FootstepSound. Order taken from the Engine.u enum name list
// (Stone, Rug, Wood, cave, cloud, wet, grass, metal); only Stone, Rug and
// Wood are audible to guards. Unknown means "not cooked yet" and is silent.
enum class Surface : std::uint8_t { Stone=0, Rug=1, Wood=2, Cave=3, Cloud=4, Wet=5, Grass=6, Metal=7, Unknown=255 };

enum class Kind : std::uint8_t { Filch, Norris };
enum class Mode : std::uint8_t {
    Dormant, Patrol, PatrolPause, Idle, RunToStation, RunLocation, LookAround, Jump, Caught
};

struct PatrolPoint {
    std::int32_t actor_reference{};
    std::string name, tag, link_tag;
    Vec3 location{};
    std::int32_t yaw{};
    std::string next_tag, next_object, patrol_anim, pause_anim, event_to_send;
    float pause_seconds{}, jump_horizontal{}, jump_vertical{};
    int next=-1;  // resolved NextPatrolPoint, -1 = use closest-point fallback
};

struct NavRoute { std::string station, next; };  // next names a nav point or the station
struct NavPoint {
    std::int32_t actor_reference{};
    std::string name;
    Vec3 location{};
    std::vector<NavRoute> routes;  // up to 6 in retail
};

struct Station {
    std::int32_t actor_reference{};
    std::string name, tag, actor_name, next_patrol;
    Vec3 location{};
    std::int32_t yaw{};
    int guard=-1, next_point=-1;
};

struct Guard {
    std::int32_t actor_reference{};
    std::string name, tag;
    Kind kind{Kind::Filch};
    Vec3 location{}, spawn{};
    float yaw{}, spawn_yaw{};  // radians, 0 = +X, CCW toward +Y
    float walk_speed{50}, run_speed{150};
    float hear_stone{192}, hear_wood{192}, hear_rug{64};
    float sight_radius{1000}, peripheral{.85F};
    float radius{40}, height{51}, eye_height{38};  // eye above the collision centre
    float jump_horizontal{400}, jump_vertical{700};  // SneakNorris class defaults
    float cat_gravity{750};                          // SneakNorris fCatGravity
    bool calc_trajectory{true};                      // SneakNorris bCalcTrajectory
    bool active{true}, follow_patrol{true}, spawn_active{true};
    std::string first_patrol_tag, first_patrol_object;
    // runtime
    Mode mode{Mode::Dormant};
    float timer{}, phase_seconds{};
    int point=-1, last_point=-1, station=-1, route=-1, pending_station=-1;
    Vec3 target{};
    bool target_is_station{};
    Vec3 jump_velocity{};
    float jump_shortest{};
    int jump_point=-1;
    std::string clip{"breathe"};
};

struct Tuning {
    float arrive_radius=20;        // baseChar fNavPointColRadius (default not decoded)
    float route_arrive_radius=12;
    float filch_look_seconds=5.5F; // lantern raise + talk loop (3 s) + transitions
    float norris_look_seconds=3.5F;
    float filch_caught_seconds=4.8F;  // talk 1 s + curse 2 s + transitions
    float norris_caught_seconds=2.5F;
    // Retail scolds in third person; in first person Filch steps back
    // to arm's length so the player sees him instead of the inside of his lantern arm.
    float filch_scold_distance=64,filch_step_back_speed=130;
    float dead_seconds=.5F;           // InvisibleHarry.stateDead sleep before reload
    float jump_windup=.5F;
    float max_jump_seconds=3;
};

struct PlayerView {
    Vec3 position{};          // feet/collision centre, uu
    float radius=17, height=39;
    float opacity=1;          // cloak::State.opacity
    bool aiming=false;        // retail playeraiming
    bool moving=false;        // cloak::Frame.moving
    Surface surface=Surface::Unknown;  // last floor texture under a footstep
    bool in_cutscene=false;   // catch waits while Harry is scripted
};

enum class EventKind : std::uint8_t {
    Bark,          // dialogue key (Filch 142Filch*, may be a key that does not exist)
    Sound,         // sound asset path
    PatrolEvent,   // PatrolPoint.EventToSend -> MapEventGraph::Dispatch
    Detected,      // guard switched to RunLocation (HUD/haptic "Filch heard you" cue)
    Caught,        // freeze player, reveal (cloak::Reveal), face the guard
    Restart        // reload the last save (once)
};
struct Event {
    EventKind kind{};
    int guard=-1;
    std::string key;
};

// Clear line of sight from -> to (BSP trace). Missing callback = always clear.
using SightFn=std::function<bool(const Vec3& from,const Vec3& to)>;
// Returns where a guard ends after trying to move from -> to (wall clip).
// Missing callback = unobstructed straight line.
using MoveFn=std::function<Vec3(const Vec3& from,const Vec3& to)>;
// Deterministic random source in [0, n). Missing = fixed sequence.
using RandomFn=std::function<unsigned(unsigned n)>;

enum class TriggerResult : std::uint8_t { None, GuardToggled, StationLured, CloakToggle, TakeAllBeans };

class World {
public:
    // Loads hub4 sneak actors, patrol points, stations and nav points from a
    // map census. Returns false (and leaves this World empty) on malformed data.
    bool Load(const wand::Hp1ActorVisualCensus& census,std::string* error=nullptr);
    void Reset();

    // MapEventGraph actor_trigger effects (actor reference of the Tag owner).
    TriggerResult Trigger(std::int32_t actor_reference);
    // Direct lure by station object name (tests, cutscene tools).
    bool Lure(std::string_view station_name);

    void Advance(float seconds,const PlayerView& player,std::vector<Event>* events,
                 const SightFn& sight={},const MoveFn& move={},const RandomFn& random={});

    // Cutscene capture keeps a guard's mode but stops simulation.
    void SetCaptured(std::int32_t actor_reference,bool captured);
    // Cutscene Teleport/Moveto of a real guard: keep the AI in sync.
    bool Place(std::int32_t actor_reference,const Vec3& location,float yaw);

    [[nodiscard]] bool CanSee(const Guard& g,const PlayerView& p,const SightFn& sight) const;
    [[nodiscard]] bool Hears(const Guard& g,const PlayerView& p) const;
    [[nodiscard]] bool Touches(const Guard& g,const PlayerView& p) const;

    [[nodiscard]] const std::vector<Guard>& guards() const { return guards_; }
    [[nodiscard]] const std::vector<PatrolPoint>& points() const { return points_; }
    [[nodiscard]] const std::vector<Station>& stations() const { return stations_; }
    [[nodiscard]] const std::vector<NavPoint>& nav_points() const { return nav_; }
    [[nodiscard]] int FindGuard(std::int32_t actor_reference) const;
    [[nodiscard]] int FindStation(std::string_view object_name) const;
    [[nodiscard]] int FindNav(std::string_view object_name) const;
    [[nodiscard]] int FindPointByName(std::string_view object_name) const;
    [[nodiscard]] int FindPointByTag(std::string_view tag) const;
    [[nodiscard]] bool caught() const { return catcher_>=0; }
    [[nodiscard]] int catcher() const { return catcher_; }
    [[nodiscard]] bool restart_requested() const { return restart_sent_; }
    [[nodiscard]] const std::vector<std::string>& warnings() const { return warnings_; }
    Tuning tuning;

    // Checkpoint state (guard modes, positions, lure targets). Restore is
    // transactional and rejects state from another map layout.
    [[nodiscard]] std::string Serialize() const;
    bool Restore(std::string_view state);

private:
    void Enter(Guard& g,Mode m);
    void StartPatrol(Guard& g);
    bool StartRoute(int guard,int station,const SightFn& sight);
    void NextRouteHop(Guard& g);
    void ArriveAtPoint(int gi,std::vector<Event>* events,const RandomFn& random);
    void Detect(int gi,const PlayerView& p,std::vector<Event>* events);
    void BeginCatch(int gi);
    bool MoveToward(Guard& g,const Vec3& target,float speed,float seconds,float radius,const MoveFn& move,bool* blocked);
    int ClosestPoint(const Guard& g,int exclude_a,int exclude_b) const;

    std::vector<Guard> guards_;
    std::vector<PatrolPoint> points_;
    std::vector<Station> stations_;
    std::vector<NavPoint> nav_;
    std::vector<std::int32_t> cloak_toggles_, bean_takers_;
    std::vector<std::int32_t> captured_;
    std::vector<std::string> warnings_;
    std::uint64_t fingerprint_{};
    int catcher_=-1;
    float catch_timer_=0;
    bool restart_sent_=false;
    unsigned fallback_random_=0;
};

// Filch barks. Retail picks uniformly from 11 LookAround keys, 4 of which
// (B5, B6, B7, C1) exist in no shipped dialogue bank and stay silent.
inline constexpr std::array<std::string_view,11> kFilchLookKeys{
    "142FilchB3","142FilchB4","142FilchB5","142FilchB6","142FilchB7","142FilchB8",
    "142FilchC1","142FilchC2","142FilchC3","142FilchC4","142FilchC5"};
inline constexpr std::array<std::string_view,4> kFilchRunKeys{"142FilchD1","142FilchD2","142FilchD3","142FilchD4"};
inline constexpr std::array<std::string_view,2> kFilchCaughtKeys{"142FilchC6","142FilchB2"};
// Keys present in hpdialog.int / AllDialog.uax (frontend preload list).
inline constexpr std::array<std::string_view,13> kFilchDialogBank{
    "142FilchB2","142FilchB3","142FilchB4","142FilchB8","142FilchC2","142FilchC3","142FilchC4",
    "142FilchC5","142FilchC6","142FilchD1","142FilchD2","142FilchD3","142FilchD4"};
bool FilchKeyExists(std::string_view key);

inline constexpr std::string_view kLanternCreak="Hub4_sfx.lantern_creak";
inline constexpr std::string_view kNorrisHiss="critters2_sfx.msnorris_hiss";
inline constexpr std::string_view kNorrisScreech="critters2_sfx.msnorris_screech";
inline constexpr std::string_view kCloakInvisibleSound="magic_sfx.HAR_invisible";
inline constexpr std::string_view kCloakVisibleSound="magic_sfx.HAR_visible";

std::string_view ModeName(Mode m);

} // namespace hpvr::quest::sneak
