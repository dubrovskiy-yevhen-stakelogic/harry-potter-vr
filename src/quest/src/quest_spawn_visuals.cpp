#include "hpvr/quest_spawn_visuals.h"

#include "hpvr/quest_census_props.h"
#include "hpvr/quest_inc_b.h"

#include <algorithm>
#include <cmath>

namespace hpvr::quest::spawn_visuals {
namespace {
bool Finite(const Vec3& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }
float Hash(std::uint32_t serial, unsigned index, unsigned salt) {
    std::uint32_t n = index * 747796405U + salt * 2891336453U + serial * 2654435761U;
    n = ((n >> ((n >> 28U) + 4U)) ^ n) * 277803737U;
    n = (n >> 22U) ^ n;
    return static_cast<float>(n & 0xffffffU) / 16777216.0F;
}
}  // namespace

SpawnKind ClassifySpawnClass(std::string_view c) {
    if (c.starts_with("hpparticle.")) return SpawnKind::particle;
    if (c.starts_with("hprops.") && c.ends_with("bean")) return SpawnKind::bean;
    if (c.starts_with("hprops.wc") || c == "hprops.wizardcard" || c.starts_with("hprops.wizardcard")) return SpawnKind::card;
    return SpawnKind::other;
}

std::vector<Spawner> LoadSpawners(const wand::Hp1ActorVisualCensus& source) {
    std::vector<Spawner> out;
    if (source.status != wand::Hp1ProfileStatus::ok) return out;
    for (const auto& a : source.actors) {
        const auto cls = census::Fold(a.qualified_class_name);
        if (cls == "hprops.padlock") {
            // Instance `flash` overrides the class default Spawn_flash_4.
            auto flash = census::ObjectPath(census::Property(a, "flash"));
            Spawner s;
            s.actor = a.actor_reference;
            s.tag = census::Tag(a);
            s.spawn_class = flash.empty() ? std::string(kPadLockFlash) : flash;
            s.kind = SpawnKind::particle;
            s.location = census::Location(a);
            s.rotation = a.rotation_units;
            out.push_back(std::move(s));
            continue;
        }
        if (cls != "hpbase.spawnthingy") continue;
        Spawner s;
        s.actor = a.actor_reference;
        s.tag = census::Tag(a);
        s.spawn_class = census::ObjectPath(census::Property(a, "SpawnClass"));
        s.spawn_tag = census::Name(a, "SpawnTag");
        s.kind = ClassifySpawnClass(s.spawn_class);
        s.location = census::Location(a);
        s.rotation = a.rotation_units;
        // HPBase.SpawnThingy class default fVelocityModifier = 1.0.
        s.velocity_modifier = census::Float(a, "fVelocityModifier", 1.0F);
        s.directional = census::Bool(a, "bDirectional", false);
        if (s.spawn_class.empty()) continue;
        out.push_back(std::move(s));
    }
    return out;
}

Vec3 SpawnArc::At(float seconds) const {
    if (!(duration > 0) || !std::isfinite(seconds)) return path.back();
    const float sample = std::clamp(seconds / duration, 0.0F, 1.0F) * static_cast<float>(kArcPoints - 1);
    const auto i = std::min<std::size_t>(kArcPoints - 2, static_cast<std::size_t>(sample));
    const float f = sample - static_cast<float>(i);
    return {path[i][0] + (path[i + 1][0] - path[i][0]) * f, path[i][1] + (path[i + 1][1] - path[i][1]) * f,
            path[i][2] + (path[i + 1][2] - path[i][2]) * f};
}
std::int32_t SpawnArc::SpinYaw(std::int32_t start_yaw, float seconds, float rate) {
    if (!std::isfinite(seconds) || seconds < 0) seconds = 0;
    if (!std::isfinite(rate)) rate = 0;
    const double turns = std::fmod(static_cast<double>(rate) * seconds, 65536.0);
    return (start_yaw + static_cast<std::int32_t>(turns)) & 0xffff;
}

SpawnArc BuildSpawnArc(const Spawner& spawner, unsigned random64, const FloorProbe& floor, float gravity,
                       float max_seconds, float rest_speed, const WallProbe* wall) {
    SpawnArc arc;
    arc.path.fill(spawner.location);
    const bool card = spawner.kind == SpawnKind::card;
    if ((spawner.kind != SpawnKind::bean && !card) || !Finite(spawner.location)) return arc;
    if (card) {
        // WizzardCardIcon.Spawned: falls from rest, bounces, spins, two sounds.
        arc.spin_units_per_second = kCardSpinUnitsPerSecond;
        arc.spawn_sounds.assign(kCardSpawnSounds.begin(), kCardSpawnSounds.end());
    } else {
        arc.spin_units_per_second = kBeanSpinUnitsPerSecond;
        // Only a bDirectional bean gets a launch velocity; every bean falls.
        if (spawner.directional)
            arc.launch_velocity = inc_b::SpawnThingyBeanVelocity(spawner.rotation, random64 % 64U, spawner.velocity_modifier);
    }
    const float radius = card ? kCardCollisionRadius : kBeanCollisionRadius;
    if (!Finite(arc.launch_velocity) || !std::isfinite(gravity)) return arc;
    if (!std::isfinite(max_seconds) || max_seconds <= 0) max_seconds = 3.0F;
    max_seconds = std::min(max_seconds, 10.0F);
    constexpr float kStep = 1.0F / 120.0F;
    std::vector<Vec3> samples{spawner.location};
    Vec3 p = spawner.location, v = arc.launch_velocity;
    float t = 0, first_hit = -1;
    bool resting = false;
    while (t < max_seconds && !resting) {
        v[2] += gravity * kStep;
        const Vec3 before = p;
        for (unsigned axis = 0; axis < 3; ++axis) p[axis] += v[axis] * kStep;
        t += kStep;
        // A wall stops the centre one radius short of its plane, then HitWall.
        if (wall && *wall) {
            const Vec3 move{p[0] - before[0], p[1] - before[1], p[2] - before[2]};
            // Reach one radius past the new centre: along the horizontal flight (walls are mostly upright),
            // else along the move.
            Vec3 ahead{v[0], v[1], 0};
            float ahead_length = std::sqrt(ahead[0] * ahead[0] + ahead[1] * ahead[1]);
            if (ahead_length < 1e-3F) { ahead = move; ahead_length = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]); }
            if (ahead_length > 1e-6F) {
                const Vec3 probe_end{p[0] + ahead[0] / ahead_length * radius, p[1] + ahead[1] / ahead_length * radius,
                                     p[2] + ahead[2] / ahead_length * radius};
                if (const auto hit = (*wall)(before, probe_end); hit && std::isfinite(hit->fraction) && Finite(hit->normal)) {
                    const auto& n = hit->normal;
                    const Vec3 at{before[0] + (probe_end[0] - before[0]) * hit->fraction, before[1] + (probe_end[1] - before[1]) * hit->fraction,
                                  before[2] + (probe_end[2] - before[2]) * hit->fraction};
                    const auto distance = [&](const Vec3& q) { return (q[0] - at[0]) * n[0] + (q[1] - at[1]) * n[1] + (q[2] - at[2]) * n[2]; };
                    const float d0 = distance(before), d1 = distance(p);
                    const float into = v[0] * n[0] + v[1] * n[1] + v[2] * n[2];
                    if (d1 < radius && into < 0) {
                        const float t_hit = d0 > d1 ? std::clamp((d0 - radius) / (d0 - d1), 0.0F, 1.0F) : 0.0F;
                        for (unsigned axis = 0; axis < 3; ++axis) p[axis] = before[axis] + move[axis] * t_hit;
                        const float left = radius - distance(p);  // already closer than a radius: step out
                        if (left > 0) for (unsigned axis = 0; axis < 3; ++axis) p[axis] += n[axis] * left;
                        for (unsigned axis = 0; axis < 3; ++axis) v[axis] = (v[axis] - 2 * into * n[axis]) * 0.5F;
                        if (first_hit < 0) first_hit = t;
                        ArcBounce b;
                        b.time = t;
                        b.position = p;
                        b.vertical_speed = std::abs(v[2]);
                        b.sound = !card && std::abs(v[2]) > kBeanBounceSoundSpeed && t - first_hit <= kBeanBounceSoundWindow;
                        if (arc.bounces.size() < 16) arc.bounces.push_back(b);
                    }
                }
            }
        }
        if (floor && v[2] <= 0) {
            const Vec3 probe{p[0], p[1], p[2] + radius};
            if (const auto z = floor(probe); z && std::isfinite(*z) && p[2] - radius <= *z) {
                const float incoming = std::abs(v[2]);
                p[2] = *z + radius;
                // HitWall: Velocity *= 0.5, mirrored by the floor normal.
                for (auto& c : v) c *= 0.5F;
                v[2] = -v[2];
                if (first_hit < 0) first_hit = t;
                ArcBounce b;
                b.time = t;
                b.position = p;
                b.vertical_speed = incoming;
                // bean_bounce is Jellybean-only; the card's HitWall plays nothing.
                b.sound = !card && std::abs(v[2]) > kBeanBounceSoundSpeed && t - first_hit <= kBeanBounceSoundWindow;
                if (arc.bounces.size() < 16) arc.bounces.push_back(b);
                if (std::abs(v[2]) < rest_speed) resting = true;
            }
        }
        samples.push_back(p);
    }
    arc.duration = t;
    for (std::size_t i = 0; i < kArcPoints; ++i) {
        const float sample = static_cast<float>(i) / static_cast<float>(kArcPoints - 1) * static_cast<float>(samples.size() - 1);
        const auto j = std::min(samples.size() - 1, static_cast<std::size_t>(sample));
        const auto k = std::min(samples.size() - 1, j + 1);
        const float f = sample - static_cast<float>(j);
        for (unsigned axis = 0; axis < 3; ++axis)
            arc.path[i][axis] = samples[j][axis] + (samples[k][axis] - samples[j][axis]) * f;
    }
    return arc;
}

void SpawnFlashBoard::Load(std::vector<Spawner> spawners) {
    spawners_ = std::move(spawners);
    Clear();
}
const Spawner* SpawnFlashBoard::Find(std::int32_t actor) const {
    for (const auto& s : spawners_)
        if (s.actor == actor) return &s;
    return nullptr;
}
std::vector<Burst> SpawnFlashBoard::Trigger(std::int32_t actor, double time) {
    std::vector<Burst> out;
    const auto* s = Find(actor);
    if (!s || !std::isfinite(time)) return out;
    const auto start = [&](std::string_view particle_class) {
        Burst b{next_serial_++, actor, std::string(particle_class), s->location, time};
        if (next_serial_ == 0) next_serial_ = 1;
        if (active_.size() >= 64) active_.erase(active_.begin());
        active_.push_back(b);
        pending_.push_back(b);
        out.push_back(std::move(b));
    };
    if (s->kind == SpawnKind::particle) start(s->spawn_class);
    // WizzardCardIcon.Spawned spawns its own bursts at the spawn location.
    if (s->kind == SpawnKind::card)
        for (const auto c : kCardSpawnParticles) start(c);
    return out;
}
std::vector<Burst> SpawnFlashBoard::Drain() {
    std::vector<Burst> out;
    out.swap(pending_);
    return out;
}
void SpawnFlashBoard::Prune(double time, float lifetime) {
    std::erase_if(active_, [&](const Burst& b) { return !(time - b.start <= lifetime); });
}

std::vector<FlashSprite> BuildFlashSprites(const Burst& burst, double time) {
    std::vector<FlashSprite> out;
    const double age = time - burst.start;
    constexpr float kLife = 1.0F, kSpread = 40.0F, kSize = 24.0F;  // ASSUMED (see header)
    constexpr float kSizeDelay = 2.0F, kChaosDelay = 0.5F, kChaos = 3.0F;
    if (!std::isfinite(age) || age < 0 || age >= kLife || !Finite(burst.position)) return out;
    const float t = static_cast<float>(age);
    const float phase = t / kLife;
    for (unsigned i = 0; i < 5; ++i) {
        const float z = Hash(burst.serial, i, 1) * 2 - 1, angle = Hash(burst.serial, i, 2) * 6.2831853F;
        const float r = std::sqrt(std::max(0.0F, 1 - z * z));
        const float travel = kSpread * (1 - std::exp(-4 * t));
        // Chaos jitter starts after ChaosDelay.
        const float chaos = t > kChaosDelay ? kChaos * std::sin(13.0F * t + static_cast<float>(i)) : 0.0F;
        FlashSprite s;
        s.position = {burst.position[0] + r * std::cos(angle) * travel + chaos,
                      burst.position[1] + r * std::sin(angle) * travel - chaos, burst.position[2] + z * travel};
        // SizeDelay longer than the life: the sprite holds its size, then fades.
        s.size = kSize * (t < kSizeDelay ? 1.0F : 0.0F);
        s.color = {1.0F, 0.9F - 0.3F * phase, 0.6F - 0.4F * phase, 1.0F - phase};
        out.push_back(s);
    }
    return out;
}

}  // namespace hpvr::quest::spawn_visuals
