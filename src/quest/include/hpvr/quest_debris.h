#pragma once

// Short-lived bodies retail scripts spawn when something breaks, and the
// moving ParticleFX actors of the Voldemort fight. Pure simulation in Unreal
// units; the scene draws `mesh` bodies through quest_pawn_fx_scene.inl and feeds the
// particle bodies to gameplay_visuals.
//
//  Hub5.ColumnShard        voldChallengePillarBit1-4, DrawScale 0.5-3, speed 250 in a random
//                          direction + 500 up, gravity 1000, 2-3 bounces, then destroyed; a
//                          bounce leaves SmokeExplo_01 half of the time
//  HProps.TrollThrowBaseFragment  Velocity*0.5 (toilet 0.75) mirrored + random, bounce 0.75,
//                          destroyed when it rests: FireSeedSmoke and a fall sound
//  HPParticle.VoldBigFireBall     400 uu/s, 2 s
//  HPParticle.VoldEffectCircling  widening rising orbit, 10 s
//  HPParticle.VoldEffectLob       450 uu/s lob under 500 uu/s^2, 2 s
//
// The mesh roll of ColumnShard is `4*FRand()` assigned to an int: Bit1..Bit4 are
// equally likely.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <vector>

namespace hpvr::quest::debris {

using Vec3 = std::array<float, 3>;
inline constexpr float kTau = 6.283185307179586F;

enum class Kind : std::uint8_t { column_shard, troll_fragment, fireball, circling, lob };
[[nodiscard]] constexpr bool HasMesh(Kind kind) { return kind <= Kind::troll_fragment; }

struct Body {
    Kind kind{};
    std::uint32_t id{};
    std::string_view mesh;  // folded HProps mesh export, empty = particles only
    Vec3 position{}, velocity{};
    Vec3 rotation{}, spin{};  // UE rotator units (pitch, yaw, roll), units/s
    float scale{1}, age{}, life{6};
    int bounces{};
    // VoldEffectCircling.
    Vec3 origin{};
    float orbit_yaw{}, orbit_speed{}, radius{}, height{}, rise{};
};

struct Events {
    std::vector<Vec3> smoke;                          // SmokeExplo_01 (column shard bounce)
    std::vector<std::pair<std::string_view, Vec3>> rested;  // fragment mesh, where it was destroyed
};

struct Random {
    std::uint32_t state{0x2545F491U};
    std::uint32_t Next() { state ^= state << 13U; state ^= state >> 17U; state ^= state << 5U; return state; }
    float Unit() { return static_cast<float>(Next() >> 8U) * (1.0F / 16777216.0F); }
    float Range(float low, float high) { return low + (high - low) * Unit(); }
};

inline constexpr std::size_t kMaximumBodies = 96;
// Packages searched for a runtime mesh, first match that loads. HPBase first: HPBase.FireSeeds uses
// HPBase.FireSeedMesh; the HProps export of the same name has no local texture and does not load.
inline constexpr std::array<std::string_view, 3> kMeshPackages{"HPBase.u", "HProps.u", "HPModels.u"};
inline constexpr std::array<std::string_view, 4> kColumnShards{
    "voldchallengepillarbit1mesh", "voldchallengepillarbit2mesh", "voldchallengepillarbit3mesh", "voldchallengepillarbit4mesh"};
// BaseToiletObject.explode per thrown object, in troll::ThrowKind order (pipe, toilet, sink, stone, wood).
struct FragmentSet { std::array<std::string_view, 6> meshes; unsigned count; float keep; };
inline constexpr std::array<FragmentSet, 5> kFragmentSets{{
    {{"trollthrowfrag1mesh", "trollthrowfrag2mesh", "trollthrowfrag3mesh", "trollthrowfrag1mesh", "trollthrowfrag2mesh", "trollthrowfrag3mesh"}, 6, 0.5F},
    {{"trollthrowtoiletbroken1mesh", "trollthrowtoiletbroken2mesh"}, 2, 0.75F},
    {{"trollthrowfrag1mesh", "trollthrowfrag2mesh", "trollthrowfrag3mesh", "trollthrowfrag1mesh", "trollthrowfrag2mesh", "trollthrowfrag3mesh"}, 6, 0.5F},
    {{"trollthrowstoneshardmesh", "trollthrowstoneshardmesh", "trollthrowstoneshardmesh", "trollthrowstoneshardmesh", "trollthrowstoneshardmesh", "trollthrowstoneshardmesh"}, 6, 0.5F},
    {{"trollthrowwoodbitmesh", "trollthrowwoodbitmesh", "trollthrowwoodbitmesh", "trollthrowwoodbitmesh", "trollthrowwoodbitmesh", "trollthrowwoodbitmesh"}, 6, 0.5F},
}};
// TrollThrowBaseFragment.tick: the sound of a fragment that came to rest.
[[nodiscard]] constexpr std::string_view FallSound(std::string_view mesh, bool sink) {
    if (mesh.starts_with("trollthrowfrag")) return sink ? "fall_sink_pieces" : "fall_toilet_pieces";
    if (mesh.starts_with("trollthrowtoilet")) return "fall_toilet_pieces";
    if (mesh.starts_with("trollthrowstone")) return "fall_stone_pieces";
    if (mesh.starts_with("trollthrowwood")) return "fall_wood_pieces";
    return "fall_pipe_pieces";
}

[[nodiscard]] inline Vec3 Direction(float pitch_units, float yaw_units) {
    const float p = pitch_units * kTau / 65536.0F, y = yaw_units * kTau / 65536.0F;
    return {std::cos(p) * std::cos(y), std::cos(p) * std::sin(y), std::sin(p)};
}

class Field {
public:
    [[nodiscard]] const std::vector<Body>& bodies() const { return bodies_; }
    void Clear() { bodies_.clear(); }

    void ColumnShard(const Vec3& at) {
        Body b;
        b.kind = Kind::column_shard;
        b.position = at;
        b.mesh = kColumnShards[std::min(3U, static_cast<unsigned>(4 * random_.Unit()))];
        b.scale = 0.5F + 2.5F * random_.Unit();
        // rotRand()/4 per second, times 3; velocityMult 200 * 1.25.
        for (auto& s : b.spin) s = random_.Range(0, 65536) / 4 * 3;
        const auto d = Direction(random_.Range(0, 65536), random_.Range(0, 65536));
        b.velocity = {d[0] * 250, d[1] * 250, d[2] * 250 + 500};
        b.bounces = 1 + static_cast<int>(random_.Next() % 2U);
        Add(b);
    }
    // explode(HitNormal): `velocity` is the thrown object's, RandRange +-xy / +-z on every piece.
    void TrollFragments(unsigned throw_kind, const Vec3& at, const Vec3& velocity, const Vec3& normal, float range_xy, float range_z) {
        const auto& set = kFragmentSets[throw_kind % kFragmentSets.size()];
        const Vec3 kept{velocity[0] * set.keep, velocity[1] * set.keep, velocity[2] * set.keep};
        for (unsigned i = 0; i < set.count; ++i) {
            Body b;
            b.kind = Kind::troll_fragment;
            b.position = at;
            b.mesh = set.meshes[i];
            b.velocity = Mirror(kept, normal);
            b.velocity[0] += random_.Range(-range_xy, range_xy);
            b.velocity[1] += random_.Range(-range_xy, range_xy);
            b.velocity[2] += random_.Range(-range_z, range_z);
            // FragSpin is added every tick (+-1000 units): 60 ticks a second.
            for (auto& s : b.spin) s = random_.Range(-1000, 1000) * 60;
            Add(b);
        }
    }
    void Fireball(const Vec3& at, const Vec3& direction) {
        Body b;
        b.kind = Kind::fireball;
        b.position = at;
        b.velocity = {direction[0] * 400, direction[1] * 400, direction[2] * 400};
        b.life = 2;
        Add(b);
    }
    void Circling(const Vec3& at) {
        Body b;
        b.kind = Kind::circling;
        b.origin = b.position = at;
        b.height = random_.Range(-20, 20);
        b.orbit_yaw = random_.Range(0, 65536);
        b.orbit_speed = 90000 * random_.Range(0.8F, 1.2F) * (random_.Next() % 2U ? 1.0F : -1.0F);
        b.radius = 30;
        b.rise = 30;
        b.life = 10;
        Add(b);
    }
    void Lob(const Vec3& at) {
        Body b;
        b.kind = Kind::lob;
        b.position = at;
        const auto d = Direction(random_.Range(6000, 12000), random_.Range(0, 65536));
        b.velocity = {d[0] * 450, d[1] * 450, d[2] * 450};
        b.life = 2;
        Add(b);
    }

    // `floor`: highest walkable Z at or below a point (nullopt = none).
    Events Step(float seconds, const std::function<std::optional<float>(const Vec3&)>& floor) {
        Events events;
        if (!std::isfinite(seconds) || seconds <= 0) return events;
        float left = std::min(seconds, 0.25F);
        while (left > 1e-6F) {
            const float dt = std::min(left, 1.0F / 60);
            left -= dt;
            for (auto& b : bodies_) StepBody(b, dt, floor, events);
            std::erase_if(bodies_, [](const Body& b) { return b.age > b.life; });
        }
        return events;
    }

private:
    static Vec3 Mirror(const Vec3& v, const Vec3& n) {
        const float d = 2 * (v[0] * n[0] + v[1] * n[1] + v[2] * n[2]);
        return {v[0] - n[0] * d, v[1] - n[1] * d, v[2] - n[2] * d};
    }
    void Add(Body b) {
        if (bodies_.size() >= kMaximumBodies) bodies_.erase(bodies_.begin());
        b.id = ++serial_;
        bodies_.push_back(b);
    }
    void StepBody(Body& b, float dt, const std::function<std::optional<float>(const Vec3&)>& floor, Events& events) {
        b.age += dt;
        if (b.kind == Kind::circling) {
            b.orbit_yaw += b.orbit_speed * dt;
            b.radius += 20 * dt;
            b.rise += 20 * dt;
            b.height += b.rise * dt;
            const auto d = Direction(0, b.orbit_yaw);
            b.position = {b.origin[0] + d[0] * b.radius, b.origin[1] + d[1] * b.radius, b.origin[2] + b.height};
            return;
        }
        for (unsigned a = 0; a < 3; ++a) b.rotation[a] = std::fmod(b.rotation[a] + b.spin[a] * dt, 65536.0F);
        b.velocity[2] -= (b.kind == Kind::column_shard ? 1000.0F : b.kind == Kind::troll_fragment ? 950.0F :
                          b.kind == Kind::lob ? 500.0F : 0.0F) * dt;
        const Vec3 before = b.position;
        for (unsigned a = 0; a < 3; ++a) b.position[a] += b.velocity[a] * dt;
        if (!HasMesh(b.kind) || b.velocity[2] >= 0 || !floor) return;
        const auto ground = floor({b.position[0], b.position[1], before[2] + 1});
        if (!ground || b.position[2] > *ground) return;
        b.position[2] = *ground;
        if (b.kind == Kind::column_shard) {
            b.velocity[2] *= -(0.20F + random_.Unit() * 0.3F);
            if (random_.Next() % 2U) events.smoke.push_back(b.position);
            if (b.bounces-- <= 0) b.age = b.life + 1;
            return;
        }
        for (auto& v : b.velocity) v *= 0.75F;
        b.velocity[2] = -b.velocity[2];
        if (b.velocity[2] < 40) {  // no longer leaves the floor: the script destroys it
            events.rested.emplace_back(b.mesh, b.position);
            b.age = b.life + 1;
        }
    }
    std::vector<Body> bodies_;
    Random random_;
    std::uint32_t serial_{};
};

}  // namespace hpvr::quest::debris
