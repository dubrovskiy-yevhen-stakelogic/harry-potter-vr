#pragma once
// Static reachability of HPBase.CutScene tracks.
//
// Retail HPBase.CutScene.handleCast finishes a cast slot whose actor is None
// before it runs a single command, and WAITFOR blocks until some running
// track has executed the matching CUE. A track that waits for a cue that only
// dead tracks would send therefore never reaches the lines after that WAITFOR.
// Lev2_HogFront_3 CutScene2 is such a scene: Harry and PotCam1 are unbound, so
// Crabbe waits for Actor0Start forever and his literal-English TALK lines are
// never delivered. Dialogue preparation uses this analysis to skip those
// unreachable lines instead of rejecting the map.
#include <cstddef>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hpvr/hp1_gesture.h"

namespace hpvr::quest::cutscene {

inline constexpr std::size_t kMaximumCastTracks=10;

struct TrackScript {
    bool bound=false;                  // cast[i] names a placed actor
    std::vector<std::string> commands; // CastNScript[] by array index; gaps stay empty
};

struct Reachability {
    // Per track: index of the first command that never runs. Commands before it
    // run; an unbound track has 0, a track that runs to the end has its size.
    std::vector<std::size_t> live_until;
    std::set<std::string> cues; // folded cue names some live track sends
    [[nodiscard]] bool Live(std::size_t track,std::size_t command) const{
        return track<live_until.size()&&command<live_until[track];
    }
    [[nodiscard]] bool AllLive(const std::vector<TrackScript>& tracks) const;
};

// Fixed point over the cue graph. Conservative in the "live" direction: a
// CHANGELEVEL also counts as sending CutEnd (as the port's interpreter does),
// so only lines that cannot run under either model are reported dead.
[[nodiscard]] Reachability Analyze(const std::vector<TrackScript>& tracks);

// Builds the track table from a placed HPBase.CutScene actor's serialized
// cast[] and CastNScript[] properties. Returns an empty table for any other
// class.
[[nodiscard]] std::vector<TrackScript> TracksFromActor(const wand::Hp1ActorVisual& actor);

// True when the serialized property is a CastNScript[] line of a cutscene that
// can never execute. Non-script properties and non-cutscene actors are live.
[[nodiscard]] bool IsDeadScriptLine(const std::vector<TrackScript>& tracks,
    const Reachability& reachability,const wand::Hp1ClassDefaultProperty& property);

// Script property name -> track index ("Cast2Script" -> 2); -1 if not a script.
[[nodiscard]] int ScriptTrackIndex(std::string_view property_name);

} // namespace hpvr::quest::cutscene
