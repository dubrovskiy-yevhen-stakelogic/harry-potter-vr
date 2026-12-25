#pragma once

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

// Portable PatrolPoint walker. It works in Unreal units on the owned census and never touches
// collision: the Potions dungeon and the PreDungeon hall have no PathNodes, so baseChar walks
// point to point.
namespace hpvr::quest::patrol {

using Vec3 = std::array<float, 3>;
inline constexpr float kTau = 6.28318530717958647692F;
inline constexpr std::size_t kMaximumPoints = 512;

inline std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
inline const wand::Hp1ClassDefaultProperty* FindProperty(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto folded = Fold(name);
    for (const auto& p : actor.serialized_properties)
        if (Fold(p.name) == folded && p.array_index <= 0) return &p;
    return nullptr;
}
inline float FloatProperty(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    const auto* p = FindProperty(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    std::uint32_t bits = std::uint32_t(p->value[0]) | (std::uint32_t(p->value[1]) << 8U) |
        (std::uint32_t(p->value[2]) << 16U) | (std::uint32_t(p->value[3]) << 24U);
    float value = 0;
    static_assert(sizeof(float) == sizeof(std::uint32_t));
    std::memcpy(&value, &bits, sizeof value);
    return std::isfinite(value) ? value : fallback;
}
inline std::string NameProperty(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = FindProperty(actor, name);
    if (!p || !p->text_value_serialized) return {};
    const auto folded = Fold(p->text_value);
    return folded == "none" ? std::string{} : folded;
}
inline bool BoolProperty(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = FindProperty(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
inline Vec3 Location(const wand::Hp1ActorVisual& actor) {
    return {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
}
inline float YawRadians(std::int32_t units) { return static_cast<float>(units) * kTau / 65536.0F; }

struct Point {
    std::int32_t reference{}, next{};
    std::string name, pause_anim, event;
    Vec3 position{};
    float pause{}, yaw{};
    bool use_look_dir{};
};

struct Graph {
    std::map<std::int32_t, Point> points;
    std::map<std::string, std::int32_t, std::less<>> by_name;

    // Engine.PatrolPoint chains link by NextPatrol_ObjectName. A dangling name
    // fails the load: a walker must never head for an unknown point.
    bool Load(const wand::Hp1ActorVisualCensus& census) {
        if (census.status != wand::Hp1ProfileStatus::ok) return false;
        Graph result;
        std::map<std::int32_t, std::string> next_names;
        for (const auto& a : census.actors) {
            if (Fold(a.qualified_class_name) != "engine.patrolpoint") continue;
            if (a.actor_reference <= 0 || result.points.size() >= kMaximumPoints) return false;
            Point p;
            p.reference = a.actor_reference;
            p.name = Fold(a.object_name);
            p.position = Location(a);
            p.pause = FloatProperty(a, "pausetime", 0);
            p.pause_anim = NameProperty(a, "PauseAnim");
            p.event = NameProperty(a, "EventToSend");
            p.use_look_dir = BoolProperty(a, "bUseLookDir", false);
            p.yaw = YawRadians(a.rotation_units[1]);
            if (p.pause < 0 || p.pause > 600) return false;
            if (!result.by_name.emplace(p.name, p.reference).second) return false;
            next_names[p.reference] = NameProperty(a, "NextPatrol_ObjectName");
            result.points.emplace(p.reference, std::move(p));
        }
        for (auto& [reference, point] : result.points) {
            const auto& next = next_names[reference];
            if (next.empty()) continue;
            const auto found = result.by_name.find(next);
            if (found == result.by_name.end()) return false;
            point.next = found->second;
        }
        *this = std::move(result);
        return true;
    }
    [[nodiscard]] std::int32_t Find(std::string_view name) const {
        const auto found = by_name.find(Fold(name));
        return found == by_name.end() ? 0 : found->second;
    }
    [[nodiscard]] const Point* At(std::int32_t reference) const {
        const auto found = points.find(reference);
        return found == points.end() ? nullptr : &found->second;
    }
    // Points visited from first until the chain ends or repeats.
    [[nodiscard]] std::vector<std::int32_t> Chain(std::int32_t first) const {
        std::vector<std::int32_t> result;
        std::set<std::int32_t> seen;
        for (auto at = first; at && points.contains(at) && seen.insert(at).second; at = points.at(at).next)
            result.push_back(at);
        return result;
    }
    [[nodiscard]] bool Loops(std::int32_t first) const {
        const auto chain = Chain(first);
        return !chain.empty() && points.at(chain.back()).next == first;
    }
};

struct Walker {
    std::int32_t actor{}, target{};
    Vec3 position{}, home{};
    float yaw{}, speed{146}, pause_left{};
    std::string walk_anim{"walk"}, idle_anim{"breathe"}, anim{"breathe"};
    bool active{}, paused{};
};

struct Step {
    std::string event;
    bool arrived{};
};

inline void Start(Walker& walker, std::int32_t first) {
    walker.target = first;
    walker.active = first != 0;
    walker.paused = false;
    walker.pause_left = 0;
    walker.anim = walker.active ? walker.walk_anim : walker.idle_anim;
}

// Straight-line baseChar patrol: walk, then hold PauseAnim for pausetime and
// face the point's Rotation when bUseLookDir. A chain without a next point
// ends in idle; the walker is never teleported.
inline Step Advance(Walker& walker, const Graph& graph, float seconds) {
    Step step;
    if (!walker.active || !std::isfinite(seconds) || seconds <= 0) return step;
    seconds = std::min(seconds, 1.0F);
    for (unsigned guard = 0; guard < 4 && seconds > 0 && walker.active; ++guard) {
        const auto* point = graph.At(walker.target);
        if (!point) { walker.active = false; walker.anim = walker.idle_anim; break; }
        if (walker.paused) {
            const float used = std::min(seconds, walker.pause_left);
            walker.pause_left -= used;
            seconds -= used;
            if (walker.pause_left > 0) break;
            walker.paused = false;
            walker.target = point->next;
            if (!walker.target) { walker.active = false; walker.anim = walker.idle_anim; break; }
            walker.anim = walker.walk_anim;
            continue;
        }
        const Vec3 d{point->position[0] - walker.position[0], point->position[1] - walker.position[1],
            point->position[2] - walker.position[2]};
        const float distance = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const float travel = walker.speed * seconds;
        if (std::hypot(d[0], d[1]) > 0.01F) walker.yaw = std::atan2(d[1], d[0]);
        if (distance > travel && distance > 0.01F) {
            for (unsigned i = 0; i < 3; ++i) walker.position[i] += d[i] * (travel / distance);
            walker.anim = walker.walk_anim;
            break;
        }
        walker.position = point->position;
        seconds -= walker.speed > 0 ? distance / walker.speed : seconds;
        step.arrived = true;
        if (!point->event.empty()) step.event = point->event;
        if (point->use_look_dir) walker.yaw = point->yaw;
        walker.paused = true;
        walker.pause_left = point->pause;
        walker.anim = point->pause_anim.empty() ? walker.idle_anim : point->pause_anim;
    }
    return step;
}

inline std::string Save(const Walker& walker) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << walker.actor << ' ' << walker.target << ' ' << walker.position[0] << ' '
        << walker.position[1] << ' ' << walker.position[2] << ' ' << walker.yaw << ' ' << walker.pause_left << ' '
        << (walker.active ? 1 : 0) << (walker.paused ? 1 : 0) << ' ' << std::quoted(walker.anim);
    return out.str();
}

// Transactional. The actor must match and the target must be a known point.
inline bool Restore(Walker& walker, std::string_view text, const Graph& graph) {
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    Walker w = walker;
    std::string flags;
    std::int32_t actor = 0;
    if (!(in >> actor >> w.target >> w.position[0] >> w.position[1] >> w.position[2] >> w.yaw >> w.pause_left >>
          flags >> std::quoted(w.anim)) || actor != walker.actor || flags.size() != 2) return false;
    for (const auto c : flags) if (c != '0' && c != '1') return false;
    w.active = flags[0] == '1';
    w.paused = flags[1] == '1';
    for (const auto v : w.position) if (!std::isfinite(v) || std::abs(v) > 1.0e6F) return false;
    if (!std::isfinite(w.yaw) || !std::isfinite(w.pause_left) || w.pause_left < 0 || w.pause_left > 600) return false;
    if (w.target && !graph.At(w.target)) return false;
    if (w.active && !w.target) return false;
    in >> std::ws;
    if (!in.eof()) return false;
    walker = std::move(w);
    return true;
}

}  // namespace hpvr::quest::patrol
