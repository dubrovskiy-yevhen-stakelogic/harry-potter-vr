#pragma once

// Flipendo boulders (HarryPotter.boulder) on HPath/baseStation routes, and the
// TT_ClassProximity triggers keyed to them (Lev2_fire1 Trigger0/Trigger1 open
// CrunchyRockDoor1/2 through Dispatcher1/0).
//
// Retail behaviour (boulder.uc, baseStation aiData):
//  - auto state waitforspell: Flipendo starts rolling toward stationDestination
//    through firstPath (big_boulder_roll + BoulderTrail).
//  - atStation: thump, wait pauseTime, copy the station's aiData row
//    (destination, path, nextStationGroup) and branch on its behaviour:
//    BH_Idle1 (0) waits for another spell, BH_Idle2 (1) waits forever (no
//    longer a spell target), BH_Die (4) destroys the boulder, BH_Idle3/BH_None
//    keep rolling. The behaviour is read from the row of the NEW group.
// The engine's path search between path nodes is replaced by straight legs
// firstPath -> station; the authored rails in this map are straight.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_fire1_census.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::boulder {

using Vec3 = fire1::census::Vec3;

// Raw HPBase.baseStation EBehavior byte (baseStation.uc:19).
enum class Behavior : std::uint8_t { idle1 = 0, idle2 = 1, idle3 = 2, none = 3, die = 4 };
enum class State : std::uint8_t { waiting, rolling, at_station, idle_forever, destroyed };

struct Tuning {
    float speed = 320.0F;          // patrol speed estimate (uu/s); basechar GroundSpeed not decoded
    float radius = 40.0F;          // used when CollisionRadius is not serialized
    float trigger_radius = 40.0F;  // Engine.Trigger default collision
    float trigger_height = 40.0F;
    float arrive_distance = 4.0F;
};

struct StationRow {
    std::string destination, first_path;
    float pause{};
    std::uint32_t next_group{};
    Behavior behavior{Behavior::idle1};  // zero default is BH_Idle1
};

struct Station {
    std::string name;  // folded object name, matched by stationDestination
    Vec3 location{};
    std::vector<StationRow> rows;  // aiData[] indexed by station group
};

struct Boulder {
    std::int32_t actor{};
    Vec3 origin{}, position{};
    float radius{};
    std::string destination, first_path;  // next leg, as copied from aiData
    std::vector<Vec3> legs;
    std::size_t leg{};
    std::uint32_t group{};  // stationNumber
    float timer{};
    std::string station;  // station currently occupied
    State state{State::waiting};
    [[nodiscard]] bool targetable() const { return state == State::waiting; }
};

struct ProximityTrigger {
    std::int32_t actor{};
    Vec3 location{};
    float radius{}, height{};
    bool once{}, fired{}, inside{}, initially_active{true};
};

struct WorldSound {
    std::string name;
    Vec3 position{};
};

struct StepResult {
    std::vector<std::int32_t> touched;    // class-proximity triggers to MapEventGraph::Touch
    std::vector<std::int32_t> destroyed;  // boulders removed (BH_Die)
    std::vector<std::int32_t> arrived;    // boulders that reached a station this step
    std::vector<WorldSound> sounds;
};

class Set {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, const Tuning& tuning = {});
    [[nodiscard]] bool IsBoulder(std::int32_t actor) const;
    [[nodiscard]] bool Targetable(std::int32_t actor) const;
    bool Flipendo(std::int32_t actor, std::vector<WorldSound>* sounds = nullptr);
    // report_triggers=false when the host already runs class-proximity tests
    // on the boulder's character draw (A/quest_challenge_runtime.inl).
    StepResult Step(float seconds, bool report_triggers = true);
    [[nodiscard]] const std::vector<Boulder>& boulders() const { return boulders_; }
    [[nodiscard]] const std::vector<Station>& stations() const { return stations_; }
    [[nodiscard]] const std::vector<ProximityTrigger>& triggers() const { return triggers_; }
    [[nodiscard]] const Boulder* Find(std::int32_t actor) const;
    [[nodiscard]] std::string Save() const;
    bool Restore(std::string_view state);

private:
    bool Plan(Boulder& boulder) const;
    const Station* FindStation(std::string_view name) const;
    Tuning tuning_;
    std::vector<Boulder> boulders_;
    std::vector<Station> stations_;
    std::vector<std::pair<std::string, Vec3>> paths_;
    std::vector<ProximityTrigger> triggers_;
    bool loaded_{};
};

}  // namespace hpvr::quest::boulder
