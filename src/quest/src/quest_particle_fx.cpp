#include "hpvr/quest_particle_fx.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <system_error>

namespace hpvr::quest::particle_fx {
namespace {
constexpr float kPi = 3.14159265358979F;

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
bool Finite(float value) { return std::isfinite(value); }
float Clamp(float value, float minimum, float maximum, float fallback) {
    return Finite(value) ? std::clamp(value, minimum, maximum) : fallback;
}
float ReadFloat(const std::uint8_t* bytes) {
    float value = 0;
    std::memcpy(&value, bytes, 4);
    return value;
}
std::array<float, 3> Add(std::array<float, 3> a, const std::array<float, 3>& b) {
    for (unsigned i = 0; i < 3; ++i) a[i] += b[i];
    return a;
}
std::array<float, 3> Scale(std::array<float, 3> a, float s) {
    for (auto& v : a) v *= s;
    return a;
}
std::array<float, 3> RotateYaw(const std::array<float, 3>& v, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {c * v[0] + s * v[2], v[1], -s * v[0] + c * v[2]};
}

// x'' = -k (x - 0) - c x' + g, x(0)=x0, x'(0)=v0. Closed form for every regime.
float AxisMotion(float x0, float v0, float k, float c, float g, float t) {
    if (std::fabs(k) < 1.0e-6F) {
        if (std::fabs(c) < 1.0e-6F) return x0 + v0 * t + 0.5F * g * t * t;
        const float terminal = g / c;
        return x0 + (v0 - terminal) * (1.0F - std::exp(-c * t)) / c + terminal * t;
    }
    const float equilibrium = g / k;
    const float offset = x0 - equilibrium;
    const float disc = c * c - 4.0F * k;
    if (disc > 1.0e-5F) {
        const float root = std::sqrt(disc);
        const float r1 = (-c + root) * 0.5F, r2 = (-c - root) * 0.5F;
        const float b = (v0 - r1 * offset) / (r2 - r1);
        const float a = offset - b;
        return equilibrium + a * std::exp(r1 * t) + b * std::exp(r2 * t);
    }
    if (disc < -1.0e-5F) {
        const float alpha = -c * 0.5F, omega = std::sqrt(-disc) * 0.5F;
        const float d = (v0 - alpha * offset) / omega;
        return equilibrium + std::exp(alpha * t) * (offset * std::cos(omega * t) + d * std::sin(omega * t));
    }
    const float r = -c * 0.5F;
    return equilibrium + (offset + (v0 - r * offset) * t) * std::exp(r * t);
}

// d/dt of AxisMotion (same regimes).
float AxisVelocity(float x0, float v0, float k, float c, float g, float t) {
    if (std::fabs(k) < 1.0e-6F) {
        if (std::fabs(c) < 1.0e-6F) return v0 + g * t;
        const float terminal = g / c;
        return (v0 - terminal) * std::exp(-c * t) + terminal;
    }
    const float offset = x0 - g / k;
    const float disc = c * c - 4.0F * k;
    if (disc > 1.0e-5F) {
        const float root = std::sqrt(disc);
        const float r1 = (-c + root) * 0.5F, r2 = (-c - root) * 0.5F;
        const float b = (v0 - r1 * offset) / (r2 - r1);
        const float a = offset - b;
        return a * r1 * std::exp(r1 * t) + b * r2 * std::exp(r2 * t);
    }
    if (disc < -1.0e-5F) {
        const float alpha = -c * 0.5F, omega = std::sqrt(-disc) * 0.5F;
        const float d = (v0 - alpha * offset) / omega;
        return std::exp(alpha * t) * ((alpha * offset + omega * d) * std::cos(omega * t) +
                                      (alpha * d - omega * offset) * std::sin(omega * t));
    }
    const float r = -c * 0.5F;
    const float slope = v0 - r * offset;
    return std::exp(r * t) * (slope + r * (offset + slope * t));
}

struct Layered {
    std::map<std::string, const wand::Hp1ClassDefaultProperty*, std::less<>> last;
    void Add(const std::vector<wand::Hp1ClassDefaultProperty>& layer) {
        for (const auto& p : layer) {
            // Only element 0 of static arrays (Textures[0]) matters here.
            if (p.array_index > 0) continue;
            last[Fold(p.name)] = &p;
        }
    }
    const wand::Hp1ClassDefaultProperty* Find(std::string_view name) const {
        const auto found = last.find(name);
        return found == last.end() ? nullptr : found->second;
    }
    void RangeValue(std::string_view name, Range& out) const {
        const auto* p = Find(name);
        if (!p || p->value.size() != 8) return;
        const float b = ReadFloat(p->value.data()), r = ReadFloat(p->value.data() + 4);
        if (Finite(b) && Finite(r)) out = {b, r};
    }
    void ColorValue(std::string_view name, ColorRange& out, bool* serialized = nullptr) const {
        const auto* p = Find(name);
        if (!p || p->value.size() != 8) return;
        for (unsigned i = 0; i < 4; ++i) {
            out.base[i] = static_cast<float>(p->value[i]) / 255.0F;
            out.rand[i] = static_cast<float>(p->value[4 + i]) / 255.0F;
        }
        if (serialized) *serialized = true;
    }
    void FloatValue(std::string_view name, float& out) const {
        const auto* p = Find(name);
        if (!p || p->value.size() != 4) return;
        const float v = ReadFloat(p->value.data());
        if (Finite(v)) out = v;
    }
    void IntValue(std::string_view name, std::int32_t& out) const {
        const auto* p = Find(name);
        if (!p || p->value.size() != 4) return;
        std::memcpy(&out, p->value.data(), 4);
    }
    void ByteValue(std::string_view name, std::uint8_t& out) const {
        const auto* p = Find(name);
        if (p && p->value.size() == 1) out = p->value[0];
    }
    void VectorValue(std::string_view name, std::array<float, 3>& out) const {
        const auto* p = Find(name);
        if (!p || p->value.size() != 12) return;
        std::array<float, 3> v{ReadFloat(p->value.data()), ReadFloat(p->value.data() + 4), ReadFloat(p->value.data() + 8)};
        if (std::ranges::all_of(v, Finite)) out = v;
    }
    void BoolValue(std::string_view name, bool& out) const {
        const auto* p = Find(name);
        if (p && p->boolean_value_serialized) out = p->boolean_value;
    }
};
}  // namespace

bool IsParticleFxClass(std::string_view qualified_class_name) {
    const auto name = Fold(qualified_class_name);
    if (name == "engine.particlefx") return true;
    if (!name.starts_with("hpparticle.")) return false;
    // HPParticle classes that do not derive from Engine.ParticleFX.
    static const std::set<std::string, std::less<>> kNotParticles{
        "hpparticle.halo", "hpparticle.snitch_halo", "hpparticle.spelllearnfx"};
    return !kNotParticles.contains(name);
}

Params EngineParticleParams() {
    Params p;
    p.particles_per_sec = {15, 0};
    p.source_width = {10, 0};
    p.source_height = {10, 0};
    p.source_depth = {};
    p.angular_spread_width = {5, 0};
    p.angular_spread_height = {5, 0};
    p.speed = {50, 0};
    p.lifetime = {1, 0};
    p.color_start.base = {1.0F, 128.0F / 255.0F, 64.0F / 255.0F, 0};
    p.color_start.rand = {};
    p.color_end.base = {1, 0, 0, 0};
    p.color_end.rand = {};
    p.alpha_start = {1, 0};
    p.alpha_end = {};  // not in defaultproperties: zero
    p.size_width = {8, 0};
    p.size_length = {8, 0};
    p.size_end_scale = {1, 0};
    p.render_primitive = 1;
    p.emit = true;
    p.rotation = {16464, 0, 0};
    return p;
}

Params ResolveParams(std::span<const std::vector<wand::Hp1ClassDefaultProperty>* const> layers) {
    Layered merged;
    for (const auto* layer : layers) if (layer) merged.Add(*layer);
    Params p = EngineParticleParams();
    merged.RangeValue("particlespersec", p.particles_per_sec);
    merged.RangeValue("sourcewidth", p.source_width);
    merged.RangeValue("sourceheight", p.source_height);
    merged.RangeValue("sourcedepth", p.source_depth);
    merged.RangeValue("angularspreadwidth", p.angular_spread_width);
    merged.RangeValue("angularspreadheight", p.angular_spread_height);
    merged.RangeValue("speed", p.speed);
    merged.RangeValue("lifetime", p.lifetime);
    // A missing ColorEnd/AlphaEnd inherits the Engine.ParticleFX default, not the start value.
    merged.ColorValue("colorstart", p.color_start);
    merged.ColorValue("colorend", p.color_end, &p.color_end_serialized);
    merged.RangeValue("alphastart", p.alpha_start);
    merged.RangeValue("alphaend", p.alpha_end);
    merged.RangeValue("sizewidth", p.size_width);
    merged.RangeValue("sizelength", p.size_length);
    merged.RangeValue("sizeendscale", p.size_end_scale);
    merged.RangeValue("spinrate", p.spin_rate);
    merged.FloatValue("alphadelay", p.alpha_delay);
    merged.FloatValue("colordelay", p.color_delay);
    merged.FloatValue("sizedelay", p.size_delay);
    merged.FloatValue("alphagrowperiod", p.alpha_grow_period);
    merged.FloatValue("sizegrowperiod", p.size_grow_period);
    merged.FloatValue("chaos", p.chaos);
    merged.FloatValue("damping", p.damping);
    merged.FloatValue("gravitymodifier", p.gravity_modifier);
    merged.VectorValue("attraction", p.attraction);
    merged.VectorValue("gravity", p.gravity);
    merged.IntValue("particlesalive", p.particles_alive);
    merged.IntValue("particlesmax", p.particles_max);
    merged.ByteValue("renderprimitive", p.render_primitive);
    // blend style for the Quest particle renderer.
    if (const auto* style = merged.Find("style"); style && style->value.size() == 1) {
        p.style = style->value[0];
        p.style_serialized = true;
    }
    merged.BoolValue("bemit", p.emit);
    merged.BoolValue("bsteadystate", p.steady_state);
    merged.BoolValue("bsystemrelative", p.system_relative);
    if (const auto* r = merged.Find("rotation"); r && r->value.size() == 12) {
        for (unsigned i = 0; i < 3; ++i) std::memcpy(&p.rotation[i], r->value.data() + 4 * i, 4);
    }
    if (const auto* t = merged.Find("textures"); t && t->object_reference_serialized) {
        std::string path;
        for (const auto& part : t->object_path) {
            if (!path.empty()) path += '.';
            path += Fold(part);
        }
        p.texture = path;
    }
    return p;
}

Params ResolveParams(const std::vector<wand::Hp1ClassDefaultProperty>& instance) {
    const std::array<const std::vector<wand::Hp1ClassDefaultProperty>*, 1> layers{&instance};
    return ResolveParams(layers);
}

std::array<float, 3> ToLocalVector(const Frame& frame, const std::array<float, 3>& u) {
    const float m = frame.meters_per_unit;
    return RotateYaw({u[1] * m, u[2] * m, -u[0] * m}, frame.yaw);
}

std::array<float, 3> ToLocalPosition(const Frame& frame, const std::array<float, 3>& u) {
    const float m = frame.meters_per_unit;
    return RotateYaw({u[1] * m - frame.origin_m[0], u[2] * m - frame.origin_m[1], -u[0] * m - frame.origin_m[2]},
                     frame.yaw);
}

Axes UnrealAxes(const Frame& frame) {
    Frame unit = frame;
    unit.meters_per_unit = 1;
    return {ToLocalVector(unit, {1, 0, 0}), ToLocalVector(unit, {0, 1, 0}), ToLocalVector(unit, {0, 0, 1})};
}

Emitter MakeEmitter(const Params& params, const Frame& frame, const std::array<float, 3>& location,
                    const std::array<std::int32_t, 3>& rotation, std::int32_t actor_reference) {
    Emitter e;
    e.actor_reference = actor_reference;
    e.params = params;
    e.meters_per_unit = frame.meters_per_unit;
    e.position = ToLocalPosition(frame, location);
    const float tau = 2.0F * kPi;
    const float pitch = static_cast<float>(rotation[0]) * tau / 65536.0F;
    const float heading = static_cast<float>(rotation[1]) * tau / 65536.0F;
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(heading), sy = std::sin(heading);
    Frame axes = frame;
    axes.meters_per_unit = 1;
    e.forward = ToLocalVector(axes, {cp * cy, cp * sy, sp});
    e.right = ToLocalVector(axes, {-sy, cy, 0});
    e.up = ToLocalVector(axes, {-sp * cy, -sp * sy, cp});
    e.unreal_axes = UnrealAxes(frame);
    e.emitting = e.emitting_before_toggle = params.emit;
    return e;
}

void SetEmission(Emitter& emitter, bool emitting, double time) {
    if (!std::isfinite(time)) return;
    if (emitter.emitting == emitting) return;
    emitter.emitting_before_toggle = emitter.emitting;
    emitter.emitting = emitting;
    emitter.toggled_at = time;
}

void MoveEmitter(Emitter& e, const std::array<float, 3>& position, double time) {
    if (!std::ranges::all_of(position, Finite) || !std::isfinite(time)) return;
    if (position == e.position) return;
    if (e.params.system_relative) { e.position = position; return; }
    float squared = 0;
    for (unsigned axis = 0; axis < 3; ++axis) squared += (position[axis] - e.position[axis]) * (position[axis] - e.position[axis]);
    const double interval = static_cast<double>(MaximumLifetime(e.params)) / static_cast<double>(kEmitterPathSamples - 4);
    auto& path = e.path;
    if (squared > kEmitterTeleportMeters * kEmitterTeleportMeters || (!path.empty() && path.back().time > time)) {
        path.clear();
        path.push_back({time, position});
    } else {
        // The source stood still until about a frame ago.
        if (path.empty()) path.push_back({-1.0e9, e.position});
        if (time - path.back().time > 0.1) path.push_back({time - 0.03, e.position});
        // The newest sample slides with the source until it is one interval old.
        if (path.size() >= 2 && path.back().time - path[path.size() - 2].time < interval && path[path.size() - 2].time > -1.0e8)
            path.back() = {time, position};
        else
            path.push_back({time, position});
        if (path.size() > kEmitterPathSamples) path.erase(path.begin(), path.end() - static_cast<std::ptrdiff_t>(kEmitterPathSamples));
    }
    e.position = position;
}

bool EmitterSourceAt(const Emitter& e, double birth, std::array<float, 3>* source) {
    if (e.path.empty()) { *source = e.position; return true; }
    if (birth < e.path.front().time) return false;
    for (std::size_t i = e.path.size(); i-- > 0;) {
        if (birth < e.path[i].time) continue;
        if (i + 1 == e.path.size()) { *source = e.path[i].position; return true; }
        const auto& a = e.path[i];
        const auto& b = e.path[i + 1];
        const float t = static_cast<float>(std::clamp((birth - a.time) / std::max(1.0e-6, b.time - a.time), 0.0, 1.0));
        for (unsigned axis = 0; axis < 3; ++axis) (*source)[axis] = a.position[axis] + (b.position[axis] - a.position[axis]) * t;
        return true;
    }
    return false;
}

bool EmittingAt(const Emitter& emitter, double time) {
    return time >= emitter.toggled_at ? emitter.emitting : emitter.emitting_before_toggle;
}

float EmissionRate(const Params& p) {
    return std::clamp(Clamp(p.particles_per_sec.base, 0.0F, 5000.0F, 0.0F) +
                          0.5F * Clamp(p.particles_per_sec.rand, 0.0F, 5000.0F, 0.0F), 0.0F, 5000.0F);
}

float MaximumLifetime(const Params& p) {
    return std::clamp(Clamp(p.lifetime.base, 0.05F, 10.0F, 1.0F) + Clamp(p.lifetime.rand, 0.0F, 10.0F, 0.0F), 0.05F, 10.0F);
}

Emitter MakeBurst(const Params& params, const std::array<float, 3>& position, double time, std::int32_t seed,
                  float fallback_duration) {
    Emitter e;
    e.actor_reference = seed;
    e.params = params;
    e.position = position;
    e.forward = {0, 1, 0};
    e.right = {1, 0, 0};
    e.up = {0, 0, 1};
    e.start_time = time;
    e.emitting = e.emitting_before_toggle = true;
    if (e.params.particles_max <= 0) {
        const float rate = std::min(EmissionRate(params), 2000.0F);
        e.params.particles_max = std::max(1, static_cast<std::int32_t>(std::ceil(rate * std::max(0.01F, fallback_duration))));
    }
    // ParticlesPerSec 0 with a ParticlesMax (HPParticle.ChessExplo: 0 / 100) releases the
    // whole budget at once; spread it over 0.1 s so the closed-form emitter draws it.
    if (EmissionRate(e.params) <= 0) e.params.particles_per_sec = {static_cast<float>(e.params.particles_max) * 10.0F, 0};
    const float rate = std::max(1.0F, EmissionRate(e.params));
    e.expires_at = time + static_cast<double>(e.params.particles_max) / rate + MaximumLifetime(params) + 0.05;
    return e;
}

void PruneExpired(std::vector<Emitter>& emitters, double time) {
    std::erase_if(emitters, [time](const Emitter& e) { return e.expires_at >= 0 && time > e.expires_at; });
}

std::size_t BuildParticles(std::span<const Emitter> emitters, double time, const std::array<float, 3>& head,
                           ambient::Particle* output, std::size_t capacity, std::size_t per_emitter,
                           ParticleShape* shapes) {
    if (!output || !capacity || !std::isfinite(time)) return 0;
    if (!std::ranges::all_of(head, Finite)) return 0;
    per_emitter = std::clamp<std::size_t>(per_emitter, 1, kMaximumFxParticlesPerEmitter);
    std::size_t count = 0;
    const std::size_t limit = std::min(emitters.size(), kMaximumFxEmitters);
    for (std::size_t index = 0; index < limit && count < capacity; ++index) {
        const auto& e = emitters[index];
        const auto& p = e.params;
        if (e.hidden) continue;
        if (!std::ranges::all_of(e.position, Finite)) continue;
        float distance_squared = 0;
        for (unsigned axis = 0; axis < 3; ++axis) {
            const float d = e.position[axis] - head[axis];
            distance_squared += d * d;
        }
        if (!Finite(distance_squared) || distance_squared > kFxCullDistanceMeters * kFxCullDistanceMeters) continue;
        if (p.sprite) {
            if (!EmittingAt(e, time)) continue;
            const float size = Clamp(p.size_width.base, 0.0F, 400.0F, 4.0F) * e.meters_per_unit;
            ambient::Particle out;
            out.position = e.position;
            out.size_m = size;
            for (unsigned c = 0; c < 3; ++c) out.color[c] = std::clamp(p.color_start.base[c], 0.0F, 1.0F);
            out.color[3] = std::clamp(p.alpha_start.base, 0.0F, 1.0F);
            if (size <= 0 || !(out.color[3] > 0.001F)) continue;
            if (shapes) { shapes[count] = {}; shapes[count].length_m = Clamp(p.size_length.base, 0.0F, 400.0F, 4.0F) * e.meters_per_unit; }
            output[count++] = out;
            continue;
        }
        const float rate = EmissionRate(p);
        if (rate <= 0) continue;
        const float m = e.meters_per_unit;
        const float life_base = Clamp(p.lifetime.base, 0.05F, 10.0F, 1.0F);
        const float life_rand = Clamp(p.lifetime.rand, 0.0F, 10.0F, 0.0F);
        const bool burst = p.particles_max > 0;
        std::size_t slots = 0;
        if (burst) {
            slots = static_cast<std::size_t>(p.particles_max);
        } else {
            slots = static_cast<std::size_t>(std::ceil(rate * (life_base + life_rand * 0.5F)));
            if (p.particles_alive > 0) slots = std::min<std::size_t>(slots, static_cast<std::size_t>(p.particles_alive));
        }
        slots = std::clamp<std::size_t>(slots, 1, per_emitter);
        // An emitter slower than one particle per lifetime (SleepFX "Z", dripping
        // smoke) keeps its slot empty in some cycles instead of always showing one.
        const float expected = rate * (life_base + life_rand * 0.5F);
        // Thinned slots keep the authored density impression without the cost.
        const float emitted_interval = burst ? 1.0F / rate : 0.0F;
        const float spread_w = Clamp(p.angular_spread_width.base, 0.0F, 360.0F, 0.0F) * kPi / 180.0F;
        const float spread_h = Clamp(p.angular_spread_height.base, 0.0F, 360.0F, 0.0F) * kPi / 180.0F;
        // Full UE acceleration: the Gravity vector plus ZoneGravity (UE -Z) x GravityModifier.
        // The motion is integrated per UE axis (the anisotropic Attraction spring is
        // diagonal there) and mapped back through the emitter's yawed UE axes.
        const std::array<float, 3> acceleration{
            Clamp(p.gravity[0], -5000.0F, 5000.0F, 0.0F) * m,
            Clamp(p.gravity[1], -5000.0F, 5000.0F, 0.0F) * m,
            (Clamp(p.gravity[2], -5000.0F, 5000.0F, 0.0F) +
             kDefaultZoneGravity * Clamp(p.gravity_modifier, -10.0F, 10.0F, 0.0F)) * m};
        const float damping = Clamp(p.damping, 0.0F, 100.0F, 0.0F);
        const std::array<float, 3> spring{Clamp(p.attraction[0], -50.0F, 50.0F, 0.0F),
                                          Clamp(p.attraction[1], -50.0F, 50.0F, 0.0F),
                                          Clamp(p.attraction[2], -50.0F, 50.0F, 0.0F)};
        const auto& ue = e.unreal_axes;
        const auto dot = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        };
        for (std::size_t slot = 0; slot < slots && count < capacity; ++slot) {
            const auto seed = ambient::ParticleHash(static_cast<std::uint32_t>(e.actor_reference) ^
                                                    static_cast<std::uint32_t>(slot * 65537U + 0x9e37U));
            const float life = std::clamp(life_base + life_rand * ambient::ParticleUnit(seed + 1), 0.05F, 10.0F);
            double birth = 0, age = 0;
            std::uint32_t cycle = 0;
            if (burst) {
                birth = e.start_time + static_cast<double>(emitted_interval) * static_cast<double>(slot) *
                    (static_cast<double>(p.particles_max) / static_cast<double>(slots));
                age = time - birth;
                if (age < 0 || age >= life) continue;
            } else {
                const double shifted = time + static_cast<double>(ambient::ParticleUnit(seed + 2) * life);
                const double whole = std::floor(shifted / life);
                birth = whole * life - static_cast<double>(ambient::ParticleUnit(seed + 2) * life);
                age = time - birth;
                cycle = static_cast<std::uint32_t>(static_cast<std::int64_t>(whole));
            }
            if (!EmittingAt(e, birth)) continue;
            std::array<float, 3> source{};  // where the emitter was at this birth
            if (!EmitterSourceAt(e, birth, &source)) continue;
            const float a = static_cast<float>(age), t = std::clamp(a / life, 0.0F, 1.0F);
            const auto born = seed ^ ambient::ParticleHash(cycle);
            const auto unit = [&](std::uint32_t salt) { return ambient::ParticleUnit(born + salt); };
            if (!burst && expected < 1.0F && unit(40) > expected) continue;
            const auto span = [&](const Range& r) {
                return (Clamp(r.base, 0.0F, 4000.0F, 0.0F) + Clamp(r.rand, 0.0F, 4000.0F, 0.0F) * unit(31)) * m;
            };
            const float w = span(p.source_width), h = span(p.source_height), d = span(p.source_depth);
            std::array<float, 3> start = source;
            start = Add(start, Scale(e.right, (unit(3) - 0.5F) * w));
            start = Add(start, Scale(e.up, (unit(4) - 0.5F) * h));
            start = Add(start, Scale(e.forward, (unit(5) - 0.5F) * d));
            const float yaw = (unit(6) - 0.5F) * spread_w, pitch = (unit(7) - 0.5F) * spread_h;
            std::array<float, 3> direction{};
            for (unsigned axis = 0; axis < 3; ++axis)
                direction[axis] = std::cos(pitch) * (std::cos(yaw) * e.forward[axis] + std::sin(yaw) * e.right[axis]) +
                    std::sin(pitch) * e.up[axis];
            const float speed = Clamp(p.speed.base + p.speed.rand * unit(8), -4000.0F, 4000.0F, 0.0F) * m;
            ambient::Particle out;
            out.position = source;
            const std::array<float, 3> offset0{start[0] - source[0], start[1] - source[1], start[2] - source[2]};
            const auto velocity0 = Scale(direction, speed);
            std::array<float, 3> velocity{};
            for (unsigned axis = 0; axis < 3; ++axis) {
                const float x0 = dot(offset0, ue[axis]), v0 = dot(velocity0, ue[axis]);
                const float x = AxisMotion(x0, v0, spring[axis], damping, acceleration[axis], a);
                out.position = Add(out.position, Scale(ue[axis], x));
                if (shapes)
                    velocity = Add(velocity, Scale(ue[axis], AxisVelocity(x0, v0, spring[axis], damping, acceleration[axis], a)));
            }
            bool valid = true;
            for (unsigned axis = 0; axis < 3; ++axis)
                valid = valid && Finite(out.position[axis]) && std::fabs(out.position[axis] - source[axis]) < 64.0F;
            // Particles that fall far below their source (no floor collision) fade out.
            const float drop = source[1] - out.position[1];
            if (!valid || drop > 8.0F) continue;
            const auto lerp_delay = [&](float delay, float from, float to) {
                const float span_life = std::max(0.01F, life - std::max(0.0F, delay));
                const float k = std::clamp((a - std::max(0.0F, delay)) / span_life, 0.0F, 1.0F);
                return from + (to - from) * k;
            };
            for (unsigned c = 0; c < 3; ++c) {
                const float from = p.color_start.base[c] + p.color_start.rand[c] * unit(11 + c);
                const float to = p.color_end.base[c] + p.color_end.rand[c] * unit(14 + c);
                out.color[c] = std::clamp(lerp_delay(p.color_delay, from, to), 0.0F, 1.0F);
            }
            const float alpha0 = p.alpha_start.base + p.alpha_start.rand * unit(17);
            const float alpha1 = p.alpha_end.base + p.alpha_end.rand * unit(18);
            float alpha = lerp_delay(p.alpha_delay, alpha0, alpha1);
            const float grow = Clamp(p.alpha_grow_period, 0.0F, 1.0F, 0.0F);
            if (grow > 0) alpha *= std::min(1.0F, t / grow);
            alpha *= std::min({1.0F, t / 0.06F + (grow > 0 ? 1.0F : 0.0F), (1.0F - t) / 0.2F});
            if (drop > 6.0F) alpha *= (8.0F - drop) * 0.5F;
            out.color[3] = std::clamp(alpha, 0.0F, 1.0F);
            const float size0 = Clamp(p.size_width.base + p.size_width.rand * unit(19), 0.0F, 400.0F, 4.0F) * m;
            const float end = Clamp(p.size_end_scale.base + p.size_end_scale.rand * unit(20), 0.0F, 200.0F, 1.0F);
            float factor = lerp_delay(p.size_delay, 1.0F, end);
            const float size_grow = Clamp(p.size_grow_period, 0.0F, 1.0F, 0.0F);
            if (size_grow > 0) factor *= std::min(1.0F, t / size_grow);
            out.size_m = std::clamp(size0 * factor, 0.001F, 4.0F);
            if (out.color[3] <= 0.001F || !Finite(out.size_m)) continue;
            if (shapes) {
                const float length0 = Clamp(p.size_length.base + p.size_length.rand * unit(21), 0.0F, 400.0F, 4.0F) * m;
                const float length = std::clamp(length0 * factor, 0.001F, 4.0F);
                ParticleShape shape;
                shape.length_m = Finite(length) ? length : out.size_m;
                if (std::ranges::all_of(velocity, Finite)) shape.velocity = velocity;
                shape.rotation = Clamp(p.spin_rate.base + p.spin_rate.rand * unit(41), -60.0F, 60.0F, 0.0F) * a;
                shapes[count] = shape;
            }
            output[count++] = out;
        }
    }
    return count;
}

std::vector<wand::Hp1ClassDefaultProperty> LoadEngineParticleDefaults(const std::filesystem::path& engine_package,
                                                                     bool* loaded) {
    if (loaded) *loaded = false;
    std::error_code error;
    if (engine_package.empty() || !std::filesystem::exists(engine_package, error)) return {};
    const auto table = wand::inspect_hp1_package_link_table(engine_package);
    if (table.status != wand::Hp1ProfileStatus::ok) return {};
    for (const auto& e : table.exports) {
        if (e.qualified_class_name != "Core.Class" || e.object_path.empty() || Fold(e.object_path.back()) != "particlefx")
            continue;
        auto defaults = wand::inspect_hp1_class_visual_defaults(engine_package, e.reference);
        if (defaults.status != wand::Hp1ProfileStatus::ok) return {};
        if (loaded) *loaded = true;
        return std::move(defaults.serialized_properties);
    }
    return {};
}

ClassDefaults LoadClassDefaults(const std::filesystem::path& package, std::span<const std::string> wanted,
                                const std::filesystem::path& engine_package) {
    ClassDefaults result;
    if (!engine_package.empty()) {
        result.engine = LoadEngineParticleDefaults(engine_package, &result.engine_loaded);
    } else if (!package.empty()) {
        for (const char* name : {"Engine.u", "engine.u"}) {
            result.engine = LoadEngineParticleDefaults(package.parent_path() / name, &result.engine_loaded);
            if (result.engine_loaded) break;
        }
    }
    const auto table = wand::inspect_hp1_package_link_table(package);
    if (table.status != wand::Hp1ProfileStatus::ok) return result;
    std::map<std::int32_t, std::string> names;
    for (const auto& e : table.exports)
        if (e.qualified_class_name == "Core.Class" && !e.object_path.empty()) names[e.reference] = Fold(e.object_path.back());
    const std::string package_name = Fold(package.stem().string());
    // Lazily decoded: a scene asks only for the classes its map places.
    std::map<std::int32_t, wand::Hp1ClassVisualDefaults> loaded;
    const auto load = [&](std::int32_t reference) -> const wand::Hp1ClassVisualDefaults* {
        if (const auto found = loaded.find(reference); found != loaded.end())
            return found->second.status == wand::Hp1ProfileStatus::ok ? &found->second : nullptr;
        auto defaults = wand::inspect_hp1_class_visual_defaults(package, reference);
        const auto& stored = loaded.emplace(reference, std::move(defaults)).first->second;
        return stored.status == wand::Hp1ProfileStatus::ok ? &stored : nullptr;
    };
    for (const auto& [reference, name] : names) {
        const auto qualified = package_name + "." + name;
        // A class asked for by name may live in a level package (Hub5.FluteNoteFX).
        if (!IsParticleFxClass(qualified) && (wanted.empty() || qualified.starts_with("hpparticle."))) continue;
        if (!wanted.empty() && std::ranges::find(wanted, qualified) == wanted.end()) continue;
        std::vector<const wand::Hp1ClassVisualDefaults*> chain;
        for (auto current = reference; current > 0 && chain.size() < 8;) {
            const auto* defaults = load(current);
            if (!defaults) break;
            chain.push_back(defaults);
            current = defaults->super_reference;
        }
        if (chain.empty()) { ++result.rejected; continue; }
        // The chain stops at the imported Engine.ParticleFX: its defaults go first.
        std::vector<wand::Hp1ClassDefaultProperty> merged = result.engine;
        for (auto it = chain.rbegin(); it != chain.rend(); ++it)
            merged.insert(merged.end(), (*it)->serialized_properties.begin(), (*it)->serialized_properties.end());
        result.classes.emplace(qualified, std::move(merged));
    }
    return result;
}

std::vector<std::string> CensusParticleClasses(const wand::Hp1ActorVisualCensus& census) {
    std::vector<std::string> result;
    for (const auto& actor : census.actors) {
        const auto name = Fold(actor.qualified_class_name);
        if (IsParticleFxClass(name) && std::ranges::find(result, name) == result.end()) result.push_back(name);
    }
    return result;
}

std::vector<Emitter> BuildCensusEmitters(const wand::Hp1ActorVisualCensus& census, const ClassDefaults& defaults,
                                         const Frame& frame, const CensusOptions& options) {
    std::vector<Emitter> result;
    if (census.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& actor : census.actors) {
        const auto name = Fold(actor.qualified_class_name);
        if (!IsParticleFxClass(name) || !actor.location_serialized) continue;
        if (std::ranges::find(options.skip_classes, name) != options.skip_classes.end()) continue;
        if (actor.hidden && !options.include_hidden) continue;
        if (result.size() >= kMaximumFxEmitters) break;
        std::vector<const std::vector<wand::Hp1ClassDefaultProperty>*> layers;
        // Merged classes already start with the Engine.ParticleFX layer; plain
        // Engine.ParticleFX (and undecodable classes) take it directly.
        if (const auto found = defaults.classes.find(name); found != defaults.classes.end()) layers.push_back(&found->second);
        else layers.push_back(&defaults.engine);
        layers.push_back(&actor.serialized_properties);
        const auto params = ResolveParams(layers);
        auto e = MakeEmitter(params, frame,
                             {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z},
                             actor.rotation_serialized ? actor.rotation_units : params.rotation, actor.actor_reference);
        const auto suffix = name.substr(name.find_last_of('.') + 1);
        e.tag = Fold(actor.tag.empty() ? suffix : actor.tag);
        e.class_name = name;
        e.hidden = actor.hidden;
        result.push_back(std::move(e));
    }
    // attached emitters (baseProps attachedParticleClass) are built by world_fx::Load from
    // CensusOptions::attached_particle_owners, one mechanism for rows 17 and 18.
    return result;
}

std::string AttachedParticleClass(const wand::Hp1ActorVisual& actor) {
    for (const auto& p : actor.serialized_properties) {
        if (Fold(p.name) != "attachedparticleclass" || !p.object_reference_serialized || p.object_path.empty()) continue;
        std::string result;
        for (const auto& part : p.object_path) {
            if (!result.empty()) result += '.';
            result += Fold(part);
        }
        return IsParticleFxClass(result) ? result : std::string{};
    }
    return {};
}

}  // namespace hpvr::quest::particle_fx
