#pragma once

// World hazard primitives used by maps 6-13: ZoneInfo pain volumes
// (bPainZone / DamagePerSec), SpecialEvent DamageInstigator / KillInstigator,
// and the invisible Engine.BlockPlayer / Engine.BlockAll keypoints (aligned
// cylinder, CT_OrientedCylinder, CT_Box). Unreal units (see
// quest_creature_common.h).
//
// Pain timing follows Engine.Pawn's PainTimer: the first tick lands 0.01 s
// after Harry's feet enter a pain zone, then once per second while they stay;
// damage = DamagePerSec * depth, depth 0.4 for the feet plus 0.4 when the
// body and 0.2 when the head are in a pain zone. bNeutralZone suppresses it,
// and ZoneInfo.Trigger turns pain on when DamagePerSec != 0. PainTimer
// substitutes DamageType 'ZonePain' when the zone has none, and
// HarryPotter.Harry.TakeDamage (Harry.uc:170-191) sends 'ZonePain' / 'pit'
// to hit_InstantPitDeath: Harry is hidden and frozen until he dies. Those
// types therefore emit one PitDeath per zone entry instead of damage.

#include "hpvr/quest_creature_common.h"

#include <optional>

namespace hpvr::quest::creature_sys {

struct PainZoneConfig {
    std::int32_t actor = 0;
    std::uint8_t zone = 0;      // BSP zone index (zones::Query::ZoneAt)
    std::string tag;
    bool pain = false, neutral = false;
    int damage_per_second = 0;
    std::string damage_type;
};

struct ZoneSample {
    std::optional<std::uint8_t> foot, body, head;
};

class PainZones {
public:
    void Clear() { zones_.clear(); timer_ = -1; pit_latched_ = false; }
    void Add(const PainZoneConfig& config) { zones_.push_back(config); }
    [[nodiscard]] const PainZoneConfig* Zone(std::optional<std::uint8_t> index) const {
        if (!index) return nullptr;
        for (const auto& z : zones_) if (z.zone == *index) return &z;
        return nullptr;
    }
    [[nodiscard]] bool IsPain(std::optional<std::uint8_t> index) const {
        const auto* z = Zone(index);
        return z && z->pain && z->damage_per_second != 0;
    }
    // ZoneInfo.Trigger: `if (DamagePerSec != 0) bPainZone = true`.
    bool Trigger(std::string_view tag) {
        bool any = false;
        for (auto& z : zones_)
            if (!tag.empty() && z.tag == tag) { any = true; if (z.damage_per_second != 0) z.pain = true; }
        return any;
    }
    bool TriggerActor(std::int32_t actor) {
        for (auto& z : zones_)
            if (z.actor == actor) { if (z.damage_per_second != 0) z.pain = true; return true; }
        return false;
    }
    // Harry's foot/body/head zones this tick. Emits DamageHarry effects.
    void Advance(float seconds, const ZoneSample& harry, bool cutscene, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        const auto* foot = Zone(harry.foot);
        const bool in_pain = IsPain(harry.foot) && !(foot && foot->neutral);
        if (!in_pain) { timer_ = -1; pit_latched_ = false; return; }
        if (timer_ < 0) timer_ = 0.01F;   // zone entry schedules the first tick
        timer_ -= seconds;
        while (timer_ <= 0) {
            float depth = 0.4F;
            if (IsPain(harry.body)) depth += 0.4F;
            if (IsPain(harry.head)) depth += 0.2F;
            const int damage = static_cast<int>(static_cast<float>(foot->damage_per_second) * depth);
            const std::string type = foot->damage_type.empty() ? std::string("ZonePain") : foot->damage_type;
            if (foot->damage_per_second > 0 && !cutscene && IsPitDamageType(type)) {
                if (!pit_latched_) out.push_back({EffectKind::PitDeath, foot->actor, static_cast<float>(damage), type, {}});
                pit_latched_ = true;
            } else if (damage > 0 && !cutscene) {
                out.push_back({EffectKind::DamageHarry, foot->actor, static_cast<float>(damage), type, {}});
            }
            timer_ += 1.0F;
        }
    }
    [[nodiscard]] const std::vector<PainZoneConfig>& zones() const { return zones_; }
    [[nodiscard]] std::vector<PainZoneConfig>& mutable_zones() { return zones_; }

private:
    std::vector<PainZoneConfig> zones_;
    float timer_ = -1;
    bool pit_latched_ = false;   // one PitDeath per zone entry
};

// Engine.SpecialEvent in its DamageInstigator or KillInstigator state.
struct SpecialDamageConfig {
    std::int32_t actor = 0;
    std::string tag, damage_type;
    int damage = 0;
    bool kill = false;   // KillInstigator
};

class SpecialDamage {
public:
    void Clear() { events_.clear(); }
    void Add(const SpecialDamageConfig& config) { events_.push_back(config); }
    [[nodiscard]] bool Owns(std::int32_t actor) const {
        return std::ranges::any_of(events_, [actor](const auto& e) { return e.actor == actor; });
    }
    // The event reached the SpecialEvent (MapEventGraph emits its `sound`
    // effect with this actor reference). Harry is the instigator here.
    bool TriggerActor(std::int32_t actor, bool cutscene, std::vector<Effect>& out) const {
        for (const auto& e : events_) {
            if (e.actor != actor) continue;
            if (e.kill) out.push_back({EffectKind::KillHarry, actor, 0, e.damage_type, {}});
            else if (e.damage > 0 && !cutscene)
                out.push_back({IsPitDamageType(e.damage_type) ? EffectKind::PitDeath : EffectKind::DamageHarry, actor,
                               static_cast<float>(e.damage), e.damage_type, {}});
            return true;
        }
        return false;
    }
    bool Trigger(std::string_view tag, bool cutscene, std::vector<Effect>& out) const {
        bool any = false;
        for (const auto& e : events_) if (!tag.empty() && e.tag == tag) any |= TriggerActor(e.actor, cutscene, out);
        return any;
    }
    [[nodiscard]] const std::vector<SpecialDamageConfig>& events() const { return events_; }

private:
    std::vector<SpecialDamageConfig> events_;
};

enum class BlockerShape : std::uint8_t { AlignedCylinder = 0, OrientedCylinder = 1, Box = 2 };

struct BlockerConfig {
    std::int32_t actor = 0;
    std::string tag;
    Vec3 position{};
    std::array<float, 3> rotation{};   // pitch, yaw, roll in radians (Unreal order)
    BlockerShape shape = BlockerShape::AlignedCylinder;
    float radius = 22, height = 22, width = 22;   // Engine.Actor collision defaults
    bool blocks_players = true, blocks_actors = false, collide = true;
};

struct Blocker {
    BlockerConfig config;
    Vec3 offset{};   // e.g. carried by MoveTheBlockPlayer's mover
    bool enabled = true;
    [[nodiscard]] Vec3 Centre() const { return Plus(config.position, offset); }
};

class Blockers {
public:
    void Clear() { blockers_.clear(); }
    void Add(const BlockerConfig& config) { blockers_.push_back({config, {}, config.collide}); }
    [[nodiscard]] const std::vector<Blocker>& blockers() const { return blockers_; }
    bool SetOffset(std::int32_t actor, const Vec3& offset) {
        for (auto& b : blockers_) if (b.config.actor == actor) { b.offset = offset; return true; }
        return false;
    }
    bool SetEnabled(std::int32_t actor, bool enabled) {
        for (auto& b : blockers_) if (b.config.actor == actor) { b.enabled = enabled; return true; }
        return false;
    }

    // Is `point` inside blocker `b` grown by `inflate` (radius) and
    // `inflate_height` (half height)?
    [[nodiscard]] static bool Contains(const Blocker& b, const Vec3& point, float inflate = 0, float inflate_height = 0) {
        const Vec3 local = ToLocal(b, point);
        const auto& c = b.config;
        switch (c.shape) {
            case BlockerShape::AlignedCylinder: case BlockerShape::OrientedCylinder:
                return Length2d(local) <= c.radius + inflate && std::abs(local[2]) <= c.height + inflate_height;
            case BlockerShape::Box:
                return std::abs(local[0]) <= c.radius + inflate && std::abs(local[1]) <= c.width + inflate &&
                       std::abs(local[2]) <= c.height + inflate_height;
        }
        return false;
    }

    // Pushes Harry's vertical cylinder out of every enabled player blocker.
    // Horizontal push for walls; a Harry whose feet are already above the
    // top within `step` stands on it instead. Returns true when moved.
    bool ResolvePlayer(Vec3& centre, float radius, float half_height, float step = 8.0F) const {
        bool moved = false;
        for (const auto& b : blockers_) {
            if (!b.enabled || !b.config.blocks_players) continue;
            if (!Contains(b, centre, radius, half_height)) continue;
            const auto& c = b.config;
            Vec3 local = ToLocal(b, centre);
            const float top = c.height + half_height;
            if (c.shape != BlockerShape::OrientedCylinder && local[2] > top - step) {
                local[2] = top;
            } else if (c.shape == BlockerShape::Box) {
                const float px = c.radius + radius - std::abs(local[0]);
                const float py = c.width + radius - std::abs(local[1]);
                if (px < py) local[0] = std::copysign(c.radius + radius, local[0] == 0 ? 1.0F : local[0]);
                else local[1] = std::copysign(c.width + radius, local[1] == 0 ? 1.0F : local[1]);
            } else {
                const float d = Length2d(local);
                const float target = c.radius + radius;
                if (d < 1e-4F) { local[0] = target; local[1] = 0; }
                else { local[0] *= target / d; local[1] *= target / d; }
            }
            centre = ToWorld(b, local);
            moved = true;
        }
        return moved;
    }
    // Segment test for projectiles / broom flight (BlockAll only blocks
    // non-player actors; BlockPlayer lets them through).
    [[nodiscard]] bool BlocksActorSegment(const Vec3& from, const Vec3& to, float radius = 0) const {
        for (const auto& b : blockers_) {
            if (!b.enabled || !b.config.blocks_actors) continue;
            for (int i = 0; i <= 8; ++i) {
                const float t = static_cast<float>(i) / 8.0F;
                if (Contains(b, Plus(from, Scale(Sub(to, from), t)), radius, radius)) return true;
            }
        }
        return false;
    }

private:
    // Rotator -> basis per Unreal (pitch about Y, yaw about Z, roll about X).
    static std::array<Vec3, 3> Axes(const Blocker& b) {
        const auto& c = b.config;
        if (c.shape == BlockerShape::AlignedCylinder) return {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}};
        const float cp = std::cos(c.rotation[0]), sp = std::sin(c.rotation[0]);
        const float cy = std::cos(c.rotation[1]), sy = std::sin(c.rotation[1]);
        const float cr = std::cos(c.rotation[2]), sr = std::sin(c.rotation[2]);
        if (c.shape == BlockerShape::Box) {
            // CT_Box is yaw-oriented in the existing trigger code; keep that.
            return {Vec3{cy, sy, 0}, Vec3{-sy, cy, 0}, Vec3{0, 0, 1}};
        }
        const Vec3 x{cp * cy, cp * sy, sp};
        const Vec3 y{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
        const Vec3 z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
        return {x, y, z};
    }
    static float Dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static Vec3 ToLocal(const Blocker& b, const Vec3& point) {
        const auto axes = Axes(b);
        const Vec3 d = Sub(point, b.Centre());
        return {Dot(d, axes[0]), Dot(d, axes[1]), Dot(d, axes[2])};
    }
    static Vec3 ToWorld(const Blocker& b, const Vec3& local) {
        const auto axes = Axes(b);
        return Plus(b.Centre(), Plus(Plus(Scale(axes[0], local[0]), Scale(axes[1], local[1])), Scale(axes[2], local[2])));
    }

    std::vector<Blocker> blockers_;
};

}  // namespace hpvr::quest::creature_sys
