#include "hpvr/quest_projectile_visuals.h"

#include <algorithm>
#include <cmath>

namespace hpvr::quest::projectile_visuals {
namespace {
constexpr float kUnitsToRadians = kTau / 65536.0F;
std::int32_t Wrap(std::int32_t units) { return units & 0xffff; }
std::int32_t Units(float radians) { return Wrap(static_cast<std::int32_t>(std::lround(radians / kUnitsToRadians))); }
float Length(const Vec3& v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
bool Finite(const Vec3& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }
float Hash(std::uint64_t serial, unsigned index, unsigned salt) {
    std::uint32_t n = index * 747796405U + salt * 2891336453U + static_cast<std::uint32_t>(serial);
    n = ((n >> ((n >> 28U) + 4U)) ^ n) * 277803737U;
    n = (n >> 22U) ^ n;
    return static_cast<float>(n & 0xffffffU) / 16777216.0F;
}
}  // namespace

ProjectileClass SpikeClass(float zone_gravity) {
    if (!std::isfinite(zone_gravity)) zone_gravity = kDefaultZoneGravity;
    return {ProjectileKind::spiky_bush_spike, "hpmodels.skspikybushthornmesh", "hub2.spikybushsmoke", "", true, true, false,
            zone_gravity + kSpikeLift};
}
ProjectileClass CrabFireClass() {
    // spellFire spawns hitParticleEffectClass only in Flying.ProcessTouch.
    return {ProjectileKind::crab_fire, "", "hpparticle.crabfire", "hpparticle.smokeexplo_01", false, false, true, 0};
}

Rotator RotatorFromVector(const Vec3& d) {
    if (!Finite(d) || (d[0] == 0 && d[1] == 0 && d[2] == 0)) return {0, 0, 0};
    return {Units(std::atan2(d[2], std::hypot(d[0], d[1]))), Units(std::atan2(d[1], d[0])), 0};
}

Vec3 Rotate(const Vec3& v, const Rotator& r) {
    const float sp = std::sin(r[0] * kUnitsToRadians), cp = std::cos(r[0] * kUnitsToRadians);
    const float sy = std::sin(r[1] * kUnitsToRadians), cy = std::cos(r[1] * kUnitsToRadians);
    const float sr = std::sin(r[2] * kUnitsToRadians), cr = std::cos(r[2] * kUnitsToRadians);
    const Vec3 x{cp * cy, cp * sy, sp};
    const Vec3 y{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    const Vec3 z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return {x[0] * v[0] + y[0] * v[1] + z[0] * v[2], x[1] * v[0] + y[1] * v[1] + z[1] * v[2],
            x[2] * v[0] + y[2] * v[1] + z[2] * v[2]};
}

Rotator SpikeSpawnRotation(const Vec3& launch) {
    auto r = RotatorFromVector(launch);
    r[0] = Wrap(r[0] + 3 * kQuarterTurn);  // rotate_spike.pitch += 65536*3/4
    r[2] = 0;
    return r;
}
Rotator SpikeFlightRotation(const Vec3& travel, std::int32_t start_pitch) {
    auto r = RotatorFromVector(travel);
    r[0] = Wrap(r[0] + start_pitch);
    return r;
}
Vec3 LaunchVelocity(const ProjectileSample& s, float vertical_acceleration) {
    auto v = s.velocity;
    if (std::isfinite(s.age) && s.age > 0 && std::isfinite(vertical_acceleration)) v[2] -= vertical_acceleration * s.age;
    return v;
}

void ProjectileTracker::Clear() {
    tracked_.clear();
    live_.clear();
    fx_.clear();
}

void ProjectileTracker::Update(double clock, std::span<const ProjectileSample> samples,
                               std::span<const ProjectileTouch> touches) {
    if (!std::isfinite(clock)) return;
    const float dt = static_cast<float>(std::clamp(clock - clock_, 0.0, 1.0));
    clock_ = clock;
    std::vector<bool> used(tracked_.size(), false);
    std::vector<Tracked> next;
    next.reserve(std::min(samples.size(), kMaximumTrackedProjectiles));
    for (const auto& s : samples) {
        if (next.size() >= kMaximumTrackedProjectiles) break;
        if (!Finite(s.position) || !Finite(s.velocity) || !std::isfinite(s.age) || s.age < 0) continue;
        // Same owner, age advanced by about one step, position close to the prediction.
        std::size_t best = tracked_.size();
        float best_error = 1.0e30F;
        for (std::size_t i = 0; i < tracked_.size(); ++i) {
            const auto& t = tracked_[i].instance;
            if (used[i] || t.owner != s.owner || s.age + 1.0e-4F < t.age || s.age - t.age > dt + 0.05F) continue;
            const float step = s.age - t.age;
            const Vec3 predicted{t.position[0] + t.velocity[0] * step, t.position[1] + t.velocity[1] * step,
                                 t.position[2] + t.velocity[2] * step};
            const float error = Length({s.position[0] - predicted[0], s.position[1] - predicted[1], s.position[2] - predicted[2]});
            const float tolerance = 8.0F + 0.5F * Length(s.velocity) * std::max(step, 1.0F / 30.0F);
            if (error <= tolerance && error < best_error) { best = i; best_error = error; }
        }
        Tracked t;
        if (best < tracked_.size()) {
            used[best] = true;
            t = tracked_[best];
        } else {
            t.instance.id = next_id_++;
            if (next_id_ == 0) next_id_ = 1;
            t.instance.owner = s.owner;
            t.instance.kind = class_.kind;
            t.launch = LaunchVelocity(s, class_.vertical_acceleration);
            t.start_pitch = SpikeSpawnRotation(t.launch)[0];
            if (!class_.trail_particle.empty())
                fx_.push_back({FxRequest::Kind::attach_trail, t.instance.id, std::string(class_.trail_particle), s.position, clock});
        }
        auto& in = t.instance;
        in.position = s.position;
        in.velocity = s.velocity;
        in.age = s.age;
        if (class_.retail_spike_pitch) {
            // Spawn frame keeps the ShootSpikes Rotation; later frames use the travel.
            in.rotation = s.age <= 0 ? SpikeSpawnRotation(t.launch) : SpikeFlightRotation(s.velocity, t.start_pitch);
        } else {
            in.rotation = RotatorFromVector(s.velocity);
        }
        in.forward = Rotate({1, 0, 0}, in.rotation);
        in.up = Rotate({0, 0, 1}, in.rotation);
        next.push_back(std::move(t));
    }
    std::vector<bool> touch_used(touches.size(), false);
    for (std::size_t i = 0; i < tracked_.size(); ++i) {
        if (used[i]) continue;
        const auto& gone = tracked_[i].instance;
        if (!class_.trail_particle.empty())
            fx_.push_back({FxRequest::Kind::release_trail, gone.id, std::string(class_.trail_particle), gone.position, clock});
        if (class_.hit_particle.empty()) continue;
        if (!class_.hit_only_on_touch) {
            fx_.push_back({FxRequest::Kind::burst, gone.id, std::string(class_.hit_particle), gone.position, clock});
            continue;
        }
        // Touch death: the reported HitLocation lies near the predicted position.
        const Vec3 predicted{gone.position[0] + gone.velocity[0] * dt, gone.position[1] + gone.velocity[1] * dt,
                             gone.position[2] + gone.velocity[2] * dt};
        const float tolerance = 8.0F + 0.5F * Length(gone.velocity) * std::max(dt, 1.0F / 30.0F);
        std::size_t best = touches.size();
        float best_error = 1.0e30F;
        for (std::size_t k = 0; k < touches.size(); ++k) {
            if (touch_used[k] || touches[k].owner != gone.owner || !Finite(touches[k].position)) continue;
            const auto& tp = touches[k].position;
            const float error = Length({tp[0] - predicted[0], tp[1] - predicted[1], tp[2] - predicted[2]});
            if (error <= tolerance && error < best_error) { best = k; best_error = error; }
        }
        if (best == touches.size()) continue;  // wall hit or LifeSpan: no particle
        touch_used[best] = true;
        fx_.push_back({FxRequest::Kind::burst, gone.id, std::string(class_.hit_particle), touches[best].position, clock});
    }
    tracked_ = std::move(next);
    live_.clear();
    live_.reserve(tracked_.size());
    for (const auto& t : tracked_) live_.push_back(t.instance);
}

std::vector<FxRequest> ProjectileTracker::DrainFx() {
    std::vector<FxRequest> out;
    out.swap(fx_);
    return out;
}

std::vector<Vec3> ProjectileTracker::TrailPoints(const ProjectileInstance& instance, unsigned count, float spacing) const {
    std::vector<Vec3> out;
    if (!std::isfinite(spacing) || spacing <= 0) return out;
    count = std::min(count, 64U);
    const float a = class_.vertical_acceleration;
    for (unsigned i = 0; i < count; ++i) {
        const float back = std::min(instance.age, spacing * static_cast<float>(i));
        // Constant-acceleration back-integration; exact for spikes, a
        // straight-line approximation for the decaying crab fire.
        out.push_back({instance.position[0] - instance.velocity[0] * back,
                       instance.position[1] - instance.velocity[1] * back,
                       instance.position[2] - instance.velocity[2] * back + 0.5F * a * back * back});
        if (back >= instance.age) break;
    }
    return out;
}

std::array<float, 3> UnrealLightColor(std::uint8_t hue, std::uint8_t saturation, std::uint8_t brightness) {
    // UE1: hue around the wheel, LightSaturation 0 = full colour, 255 = white.
    const float h = static_cast<float>(hue) / 256.0F * 6.0F;
    const float s = 1.0F - static_cast<float>(saturation) / 255.0F;
    const float v = static_cast<float>(brightness) / 255.0F;
    const int sector = static_cast<int>(h) % 6;
    const float f = h - std::floor(h);
    const float p = v * (1 - s), q = v * (1 - s * f), t = v * (1 - s * (1 - f));
    switch (sector) {
        case 0: return {v, t, p};
        case 1: return {q, v, p};
        case 2: return {p, v, t};
        case 3: return {p, q, v};
        case 4: return {t, p, v};
        default: return {v, p, q};
    }
}

ProjectileLight SpellProjectileLight(std::string_view spell) {
    // baseSpell defaults: LightType 1, LightEffect 13, Brightness 201, Hue 165,
    // Saturation 72, Radius 10. spellIncendio/spellFlip inherit them; spellFire
    // carries the same light (no override in its defaults).
    if (spell != "spellincendio" && spell != "spellflip" && spell != "spellfire" && spell != "spellaloho" &&
        spell != "spelllev")
        return {};
    return {UnrealLightColor(165, 72, 201), 25.0F * (10 + 1), true};
}

GestureShapeSpawn GestureShapeSpawnFor(GestureShapeMoment moment, bool basechar, bool on_targeting, bool fx_visible) {
    if (moment == GestureShapeMoment::target_lock) {
        // DrawSpellFX sets ParticlesMax = 0 right after spawning the emitter.
        if (!basechar || on_targeting) return {true, 0};
        return {};
    }
    // EndState: a lock-time FX is only stopped; a deferred baseChar FX is drawn with 200.
    if (!fx_visible && basechar && !on_targeting) return {true, 200};
    return {};
}

GestureShapePlacement GestureShapePlacementFor(const Vec3& hit, float width, float depth, const Rotator& rotation) {
    GestureShapePlacement out;
    out.rotation = rotation;
    out.draw_scale = std::isfinite(width) ? std::max(0.0F, width) : 0.0F;
    const float half = std::isfinite(depth) ? depth * 0.5F : 0.0F;
    const auto back = Rotate({half, 0, 0}, rotation);
    out.location = {hit[0] - back[0], hit[1] - back[1], hit[2] - back[2]};
    return out;
}

std::vector<GestureParticle> BuildGestureShapeParticles(std::span<const std::array<float, 2>> pattern,
                                                        const GestureShapePlacement& placement, float elapsed,
                                                        unsigned maximum, std::uint64_t serial,
                                                        const GestureShapeStyle& style) {
    std::vector<GestureParticle> out;
    if (pattern.empty() || maximum == 0 || !std::isfinite(elapsed) || elapsed < 0 || elapsed > 3600 ||
        !Finite(placement.location) || !std::isfinite(placement.draw_scale) || placement.draw_scale <= 0 ||
        style.rate <= 0 || style.life <= 0)
        return out;
    for (const auto& p : pattern)
        if (!std::isfinite(p[0]) || !std::isfinite(p[1])) return out;
    // Cumulative arc length of the template polyline.
    std::vector<float> length(pattern.size(), 0.0F);
    for (std::size_t i = 1; i < pattern.size(); ++i)
        length[i] = length[i - 1] + std::hypot(pattern[i][0] - pattern[i - 1][0], pattern[i][1] - pattern[i - 1][1]);
    const auto at = [&](float u) {
        if (pattern.size() == 1 || length.back() <= 0) return pattern.front();
        const float target = std::clamp(u, 0.0F, 1.0F) * length.back();
        const auto it = std::upper_bound(length.begin(), length.end(), target);
        const auto i = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(it - length.begin(), 1,
                                                                           static_cast<std::ptrdiff_t>(pattern.size() - 1)));
        const float span = std::max(1.0e-6F, length[i] - length[i - 1]);
        const float f = std::clamp((target - length[i - 1]) / span, 0.0F, 1.0F);
        return std::array<float, 2>{pattern[i - 1][0] + (pattern[i][0] - pattern[i - 1][0]) * f,
                                    pattern[i - 1][1] + (pattern[i][1] - pattern[i - 1][1]) * f};
    };
    const auto right = Rotate({0, 1, 0}, placement.rotation);
    const auto up = Rotate({0, 0, 1}, placement.rotation);
    const float scale = placement.draw_scale;
    const unsigned slots = std::min(maximum, 512U);
    out.reserve(slots);
    // ParticlesMax bounds the live count: slot k is first born at
    // EmitDelay + k/rate and respawns as soon as its particle dies.
    for (unsigned k = 0; k < slots; ++k) {
        float born = style.emit_delay + static_cast<float>(k) / style.rate;
        unsigned generation = 0;
        float life = style.life + style.life_range * Hash(serial, k, 1);
        while (born + life <= elapsed && generation < 4096) {
            born += life;
            ++generation;
            life = style.life + style.life_range * Hash(serial, k * 4099U + generation, 1);
        }
        if (elapsed < born) continue;
        const unsigned id = k * 4099U + generation;
        const float phase = std::clamp((elapsed - born) / life, 0.0F, 1.0F);
        const auto q = at(Hash(serial, id, 4));
        const float x = (q[0] - 0.5F) * scale, y = (q[1] - 0.5F) * scale;
        GestureParticle p;
        p.position = {placement.location[0] + right[0] * x + up[0] * y, placement.location[1] + right[1] * x + up[1] * y,
                      placement.location[2] + right[2] * x + up[2] * y};
        const float start = style.size + style.size_range * Hash(serial, id, 2);
        const float end = style.end_scale + style.end_scale_range * Hash(serial, id, 3);
        p.size = start * (1 + (end - 1) * phase);
        const auto& e = style.end_color;
        p.color = {1 + (e[0] - 1) * phase, 1 + (e[1] - 1) * phase, 1 + (e[2] - 1) * phase, 1 - phase};
        out.push_back(p);
    }
    return out;
}

}  // namespace hpvr::quest::projectile_visuals
