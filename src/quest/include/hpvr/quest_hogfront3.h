#pragma once
// Lev2_HogFront_3 ("Hogwarts Front II") story-walk profile.
//
// Everything here is read from the player's own Maps/Lev2_HogFront_3.unr
// census; the constants below only name what the profile must find.
//
// Story walk:
//   CutScene1 (bLevelLoadStarts)  Remembrall handover to Neville, then
//                                 McGonagall (EMOTE (TalkNEG) via Emotes[]).
//   CutScene2 (touch, dead)       HF2's Crabbe guard copy with Harry/Cam
//                                 unbound: never progresses, Crabbe is silent.
//   CutSlytherin2                 prefect patrol PP4 -> PP6 -> PP7 -> PP4.
//   CutScene3 (touch)             Changelevel lev2_fire2.unr (map 11).
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hpvr/quest_maps.h"
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_cutscene_reachability.h"
#include "hpvr/quest_emotes.h"
#include "hpvr/quest_maps.h"

namespace hpvr::quest::hogfront3 {

// Campaign row 10 (quest_maps.h).
inline constexpr unsigned kMapId=kHogwartsFront3MapId;
inline constexpr std::string_view kPackagePath="Maps/Lev2_HogFront_3.unr";
inline constexpr std::string_view kStem="lev2_hogfront_3";
inline constexpr std::string_view kNextStem="lev2_fire2";
// Spawn beyond this XY distance from PlayerStart (Unreal units) comes from the
// placed HarryPotter.Harry pawn instead. HF1/HF2 are within ~174 uu, HF3 ~2264.
inline constexpr float kStalePlayerStartUnits=500.0F;

struct PatrolStop {
    std::int32_t point=0;
    std::string name,next;   // folded object names
    float pause_seconds=0;
    std::string pause_anim;  // folded PauseAnim (falls back to PatrolAnim)
    bool use_look_dir=false; // turn to the point's Rotation while paused
    std::int32_t look_yaw_units=0;
};

struct GateMover {
    std::int32_t actor=0;
    std::string tag;
    float move_seconds=0;
    std::int32_t open_yaw_units=0; // KeyRot[1].Yaw
    bool opening_sound=false,opened_sound=false,closing_sound=false,closed_sound=false;
    // Trigger0 is bTriggerOnceOnly, so the only toggle is the key 0 -> 1 open,
    // which plays OpeningSound/OpenedSound: None on both gates, so retail is silent.
    [[nodiscard]] bool SilentFirstOpen() const{return !opening_sound&&!opened_sound;}
};

struct SceneRef {
    std::int32_t actor=0;
    std::string name; // folded object name
    bool play_on_load=false,touch=false;
    float radius=0;
    std::vector<cutscene::TrackScript> tracks;
    cutscene::Reachability reachability;
};

struct Profile {
    bool valid=false;
    std::string error;
    std::int32_t harry=0,player_start=0,neville=0,mcgonagall=0,prefect=0,guard=0;
    std::array<float,3> harry_location{},player_start_location{}; // Unreal units
    std::int32_t harry_yaw_units=0;
    bool spawn_from_placed_harry=false;
    SceneRef opening,dead_guard,exit;
    std::string exit_stem; // normalized Changelevel argument
    std::vector<PatrolStop> prefect_loop; // starting at firstPatrolPointObjectName
    std::vector<emotes::Emote> mcgonagall_emotes,prefect_emotes;
    std::vector<GateMover> chasegate;
    std::string music_event_tag; // Trigger near the spawn ("mu1")
};

// "Changelevel lev2_fire2.unr" argument -> "lev2_fire2"; also strips a
// leading "Maps/" and any "?options" / "#portal" suffix.
[[nodiscard]] std::string NormalizeTravelStem(std::string_view argument);

// True when the placed Harry is far enough from PlayerStart that the map's
// scripts assume the pawn, not the stale start (HF3).
[[nodiscard]] bool UsePlacedHarrySpawn(const std::array<float,3>& harry,const std::array<float,3>& player_start);

// The prefect loop by NextPatrol from the first point; stops at a repeat.
[[nodiscard]] std::vector<PatrolStop> FollowPatrol(const std::vector<PatrolStop>& points,std::string_view first);

// Reads a PatrolPoint's pause behaviour (also usable for other maps' points).
[[nodiscard]] PatrolStop ReadPatrolStop(const wand::Hp1ActorVisual& point);

// Builds and validates the profile; valid=false with a reason on mismatch.
[[nodiscard]] Profile Inspect(const wand::Hp1ActorVisualCensus& census);

// Player-proximity Engine.Triggers that retail's captured Harry touches while
// the opening cutscene walks him (Capture, then Moveto HPpath1 -> HPLOC ...).
// Retail moves the real pawn, so Trigger29 (MU1, a 10x200 tripwire yawed -8576
// across the arena, crossed on harry0 -> HPpath1) and Trigger0 (chasegate, on the
// HPpath1 -> HPLOC leg) fire mid-scene. (Harry does not spawn inside Trigger29: with its yaw,
// harry0 is ~75 uu off its thin axis.) The port gates player triggers while a cutscene holds
// control, so without this list neither fires on HF3. Swept from the placed Harry along every
// live Moveto of his track (Teleport jumps without a sweep), in path order; each trigger is
// listed once. Trigger shape: CollideType 2 is a yaw-rotated box (CollisionRadius local X,
// CollisionWidth local Y), otherwise a cylinder.
struct WalkTouch {
    std::int32_t trigger=0;
    std::string name,event; // folded
    std::size_t command=0;  // Harry-track command index whose leg enters it
    bool at_spawn=false;    // the placed Harry already stands inside it
};
[[nodiscard]] std::vector<WalkTouch> OpeningWalkTouches(const wand::Hp1ActorVisualCensus& census,const Profile& profile);

} // namespace hpvr::quest::hogfront3
