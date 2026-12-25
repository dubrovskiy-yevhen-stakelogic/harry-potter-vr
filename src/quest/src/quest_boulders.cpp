#include "hpvr/quest_boulders.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace hpvr::quest::boulder {
namespace {
using namespace fire1::census;
constexpr std::size_t kMaximumActors = 128;
constexpr std::size_t kMaximumRows = 16;
// Boulders are placed above their rails and settle under PHYS_Walking; the
// trigger overlap is therefore horizontal with a generous vertical window.
constexpr float kVerticalSlack = 320.0F;

std::string Trim(std::string text) {
    const auto first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    return text.substr(first, text.find_last_not_of(" \t") - first + 1);
}
Behavior ToBehavior(std::uint8_t value) {
    return value <= static_cast<std::uint8_t>(Behavior::die) ? static_cast<Behavior>(value) : Behavior::none;
}
}  // namespace

bool Set::Load(const wand::Hp1ActorVisualCensus& census, const Tuning& tuning) {
    if (census.status != wand::Hp1ProfileStatus::ok || !(tuning.speed > 0) || !(tuning.arrive_distance > 0)) return false;
    Set set;
    set.tuning_ = tuning;
    for (const auto& actor : census.actors) {
        const auto cls = Fold(actor.qualified_class_name);
        const auto location = Location(actor);
        const bool path = cls.starts_with("harrypotter.hpath_");
        if (cls != "harrypotter.boulder" && cls != "hpbase.basestation" && !path && cls != "engine.trigger") continue;
        if (actor.actor_reference <= 0 || !Finite(location)) return false;
        if (path) {
            if (set.paths_.size() >= kMaximumActors) return false;
            set.paths_.emplace_back(Fold(actor.object_name), location);
        } else if (cls == "hpbase.basestation") {
            if (set.stations_.size() >= kMaximumActors) return false;
            Station station;
            station.name = Fold(actor.object_name);
            station.location = location;
            for (const auto& p : actor.serialized_properties) {
                if (!Same(p.name, "aiData") || !p.station_route) continue;
                const auto index = static_cast<std::size_t>(std::max<std::int64_t>(0, p.array_index));
                if (index >= kMaximumRows) return false;
                if (station.rows.size() <= index) station.rows.resize(index + 1);
                const auto& route = *p.station_route;
                auto& row = station.rows[index];
                row.destination = Trim(Fold(route.destination));
                row.first_path = Trim(Fold(route.first_path));
                if (row.destination == "none") row.destination.clear();
                if (row.first_path == "none") row.first_path.clear();
                row.pause = std::isfinite(route.pause_seconds) ? std::clamp(route.pause_seconds, 0.0F, 3600.0F) : 0.0F;
                row.next_group = route.next_group < 0 ? 0U : static_cast<std::uint32_t>(route.next_group);
                row.behavior = ToBehavior(route.behavior);
            }
            set.stations_.push_back(std::move(station));
        } else if (cls == "harrypotter.boulder") {
            if (set.boulders_.size() >= kMaximumActors) return false;
            Boulder boulder;
            boulder.actor = actor.actor_reference;
            boulder.origin = boulder.position = location;
            boulder.radius = actor.collision_radius_serialized && actor.collision_radius > 0 && actor.collision_radius < 2048
                ? actor.collision_radius : tuning.radius;
            boulder.destination = Text(actor, "stationDestination");
            boulder.first_path = Text(actor, "firstPath");
            set.boulders_.push_back(std::move(boulder));
        } else {
            // Engine.Trigger with TriggerType=TT_ClassProximity (2) and
            // ClassProximityType=HarryPotter.boulder.
            if (Integer(actor, "TriggerType", 0, 255) != 2) continue;
            const auto type = Object(actor, "ClassProximityType");
            if (type != "harrypotter.boulder" && !type.ends_with(".boulder") && type != "boulder") continue;
            if (set.triggers_.size() >= kMaximumActors) return false;
            ProximityTrigger trigger;
            trigger.actor = actor.actor_reference;
            trigger.location = location;
            trigger.radius = actor.collision_radius_serialized && actor.collision_radius > 0 ? actor.collision_radius : tuning.trigger_radius;
            trigger.height = actor.collision_height_serialized && actor.collision_height > 0 ? actor.collision_height : tuning.trigger_height;
            trigger.once = Boolean(actor, "bTriggerOnceOnly", false);
            trigger.initially_active = Boolean(actor, "bInitiallyActive", true);
            set.triggers_.push_back(trigger);
        }
    }
    set.loaded_ = true;
    *this = std::move(set);
    return true;
}

const Station* Set::FindStation(std::string_view name) const {
    const auto found = std::ranges::find_if(stations_, [&](const Station& s) { return s.name == name; });
    return found == stations_.end() ? nullptr : &*found;
}
const Boulder* Set::Find(std::int32_t actor) const {
    const auto found = std::ranges::find(boulders_, actor, &Boulder::actor);
    return found == boulders_.end() ? nullptr : &*found;
}
bool Set::IsBoulder(std::int32_t actor) const { return Find(actor) != nullptr; }
bool Set::Targetable(std::int32_t actor) const {
    const auto* boulder = Find(actor);
    return boulder && boulder->targetable();
}

bool Set::Plan(Boulder& boulder) const {
    const auto* station = FindStation(boulder.destination);
    if (!station) return false;
    boulder.legs.clear();
    if (!boulder.first_path.empty()) {
        const auto path = std::ranges::find_if(paths_, [&](const auto& p) { return p.first == boulder.first_path; });
        if (path != paths_.end()) boulder.legs.push_back(path->second);
    }
    boulder.legs.push_back(station->location);
    boulder.leg = 0;
    return true;
}

bool Set::Flipendo(std::int32_t actor, std::vector<WorldSound>* sounds) {
    const auto found = std::ranges::find(boulders_, actor, &Boulder::actor);
    if (!loaded_ || found == boulders_.end() || found->state != State::waiting) return false;
    if (!Plan(*found)) return false;
    found->state = State::rolling;
    found->station.clear();
    if (sounds) sounds->push_back({"hub2_sfx.big_boulder_roll", found->position});
    return true;
}

StepResult Set::Step(float seconds, bool report_triggers) {
    StepResult result;
    if (!loaded_ || !std::isfinite(seconds) || seconds <= 0) return result;
    seconds = std::min(seconds, 1.0F);
    for (auto& boulder : boulders_) {
        if (boulder.state == State::rolling) {
            float budget = tuning_.speed * seconds;
            while (budget > 0 && boulder.leg < boulder.legs.size()) {
                const auto& target = boulder.legs[boulder.leg];
                const Vec3 delta{target[0] - boulder.position[0], target[1] - boulder.position[1], target[2] - boulder.position[2]};
                const float flat = std::hypot(delta[0], delta[1]);
                if (flat <= budget || flat <= tuning_.arrive_distance) {
                    boulder.position = target;
                    budget -= flat;
                    ++boulder.leg;
                    continue;
                }
                const float t = budget / flat;
                for (unsigned axis = 0; axis < 3; ++axis) boulder.position[axis] += delta[axis] * t;
                budget = 0;
            }
            if (boulder.leg >= boulder.legs.size()) {
                const auto* station = FindStation(boulder.destination);
                boulder.state = State::at_station;
                boulder.station = boulder.destination;
                boulder.timer = station && boulder.group < station->rows.size() ? station->rows[boulder.group].pause : 0.0F;
                result.arrived.push_back(boulder.actor);
                result.sounds.push_back({"hub2_sfx.big_boulder_thump", boulder.position});
            }
        }
        if (boulder.state == State::at_station) {
            boulder.timer -= seconds;
            if (boulder.timer > 0) continue;
            const auto* station = FindStation(boulder.station);
            StationRow row;
            if (station && boulder.group < station->rows.size()) row = station->rows[boulder.group];
            boulder.destination = row.destination;
            boulder.first_path = row.first_path;
            boulder.group = row.next_group;
            const auto behavior = station && boulder.group < station->rows.size()
                ? station->rows[boulder.group].behavior : Behavior::idle1;
            if (behavior == Behavior::idle1) boulder.state = State::waiting;
            else if (behavior == Behavior::die) {
                boulder.state = State::destroyed;
                result.destroyed.push_back(boulder.actor);
            } else if (behavior == Behavior::idle2) boulder.state = State::idle_forever;
            else if (Plan(boulder)) {
                boulder.state = State::rolling;
                boulder.station.clear();
            } else boulder.state = State::idle_forever;
        }
    }
    for (auto& trigger : triggers_) {
        bool inside = false;
        for (const auto& boulder : boulders_) {
            if (boulder.state == State::destroyed || (boulder.state == State::waiting && boulder.position == boulder.origin)) continue;
            if (DistanceXY(boulder.position, trigger.location) <= trigger.radius + boulder.radius &&
                std::abs(boulder.position[2] - trigger.location[2]) <= trigger.height + boulder.radius + kVerticalSlack) {
                inside = true;
                break;
            }
        }
        if (inside && !trigger.inside && !(trigger.once && trigger.fired) && trigger.initially_active) {
            trigger.fired = true;
            if (report_triggers) result.touched.push_back(trigger.actor);
        }
        trigger.inside = inside;
    }
    return result;
}

std::string Set::Save() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "BD1 " << boulders_.size();
    for (const auto& b : boulders_) {
        out << ' ' << b.actor << ' ' << static_cast<unsigned>(b.state) << ' ' << b.group << ' '
            << (b.state == State::rolling ? b.leg : 0) << ' ' << b.timer;
        for (const auto v : b.position) out << ' ' << v;
        out << ' ' << std::quoted(b.destination) << ' ' << std::quoted(b.first_path) << ' ' << std::quoted(b.station);
    }
    out << ' ' << triggers_.size();
    for (const auto& t : triggers_) out << ' ' << t.actor << ' ' << t.fired << ' ' << t.inside;
    return out.str();
}

bool Set::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > 65536) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string magic;
    std::size_t count = 0;
    Set next = *this;
    if (!(in >> magic >> count) || magic != "BD1" || count != boulders_.size()) return false;
    for (auto& b : next.boulders_) {
        std::int32_t actor = 0;
        unsigned kind = 0;
        std::size_t leg = 0;
        if (!(in >> actor >> kind >> b.group >> leg >> b.timer) || actor != b.actor || kind > 4 ||
            b.group >= kMaximumRows || !std::isfinite(b.timer)) return false;
        for (auto& v : b.position) in >> v;
        if (!(in >> std::quoted(b.destination) >> std::quoted(b.first_path) >> std::quoted(b.station)) || !Finite(b.position) ||
            b.destination.size() > 128 || b.first_path.size() > 128 || b.station.size() > 128) return false;
        b.state = static_cast<State>(kind);
        b.legs.clear();
        b.leg = 0;
        if (b.state == State::rolling) {
            // Re-plan the remaining legs from the restored destination.
            if (!next.Plan(b) || leg > b.legs.size()) return false;
            b.leg = leg;
        }
    }
    if (!(in >> count) || count != triggers_.size()) return false;
    for (auto& t : next.triggers_) {
        std::int32_t actor = 0;
        if (!(in >> actor >> t.fired >> t.inside) || actor != t.actor) return false;
    }
    in >> std::ws;
    if (!in.eof()) return false;
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::boulder
