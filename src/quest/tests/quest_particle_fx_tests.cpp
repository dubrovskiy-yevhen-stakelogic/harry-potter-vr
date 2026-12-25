// Unit tests for the generic ParticleFX / ParticleTrigger / TriggerLight /
// TriggeredViewFlash / zone texture-pan systems (no game data). With one
// argument (the owned US PC install root) the owned-map checks also run.
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_particle_fx.h"
#include "hpvr/quest_texture_pan.h"
#include "hpvr/quest_trigger_light.h"
#include "hpvr/quest_view_flash.h"
#include "hpvr/quest_world_fx.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace wand = hpvr::wand;
namespace q = hpvr::quest;
namespace fx = hpvr::quest::particle_fx;

namespace {
int checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Near(float a, float b, float tolerance = 1.0e-3F) { return std::fabs(a - b) <= tolerance; }

wand::Hp1ClassDefaultProperty Range(const std::string& name, float base, float rand) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.structure_name = "FloatParams";
    p.value.resize(8);
    std::memcpy(p.value.data(), &base, 4);
    std::memcpy(p.value.data() + 4, &rand, 4);
    return p;
}
wand::Hp1ClassDefaultProperty Float(const std::string& name, float value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4);
    return p;
}
wand::Hp1ClassDefaultProperty Int(const std::string& name, std::int32_t value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4);
    return p;
}
wand::Hp1ClassDefaultProperty Bool(const std::string& name, bool value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.boolean_value = value;
    p.boolean_value_serialized = true;
    return p;
}
wand::Hp1ClassDefaultProperty Text(const std::string& name, const std::string& value, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.array_index = index;
    p.text_value = value;
    p.text_value_serialized = true;
    return p;
}
wand::Hp1ClassDefaultProperty Color(const std::string& name, std::array<std::uint8_t, 4> base) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.structure_name = "ColorParams";
    p.value = {base[0], base[1], base[2], base[3], 0, 0, 0, 0};
    return p;
}
wand::Hp1ClassDefaultProperty Object(const std::string& name, std::vector<std::string> path) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.object_reference_serialized = true;
    p.object_reference = -7;
    p.object_path = std::move(path);
    return p;
}
wand::Hp1ActorVisual Actor(std::int32_t reference, std::string cls, std::string tag = {}) {
    wand::Hp1ActorVisual a;
    a.actor_reference = reference;
    a.qualified_class_name = std::move(cls);
    a.tag = std::move(tag);
    a.location_serialized = true;
    return a;
}

void ClassificationAndParams() {
    Check(fx::IsParticleFxClass("Engine.ParticleFX"), "engine particlefx");
    Check(fx::IsParticleFxClass("HPParticle.LumosPlatform"), "hpparticle subclass");
    Check(!fx::IsParticleFxClass("HPParticle.Halo") && !fx::IsParticleFxClass("HPParticle.SpellLearnFX"), "non-particle hpparticle");
    Check(!fx::IsParticleFxClass("Engine.ParticleTrigger"), "trigger is not an emitter");

    // Class layer then instance layer: the instance overrides only what it sets.
    std::vector<wand::Hp1ClassDefaultProperty> klass{Range("ParticlesPerSec", 25, 5), Range("SourceWidth", 96, 0),
        Range("SourceHeight", 16, 0), Range("SourceDepth", 96, 0), Color("ColorStart", {250, 206, 1, 0}),
        Color("ColorEnd", {185, 151, 255, 0}), Object("Textures", {"hp_fx", "General", "CandleF"})};
    std::vector<wand::Hp1ClassDefaultProperty> instance{Range("ParticlesPerSec", 30, 0), Bool("bEmit", false),
        Range("SourceDepth", 20, 0)};
    const std::array<const std::vector<wand::Hp1ClassDefaultProperty>*, 2> layers{&klass, &instance};
    const auto p = fx::ResolveParams(layers);
    Check(p.particles_per_sec.base == 30 && p.particles_per_sec.rand == 0, "instance rate override");
    Check(p.source_width.base == 96 && p.source_height.base == 16 && p.source_depth.base == 20, "source box merge");
    Check(!p.emit, "bEmit=False instance");
    Check(Near(p.color_start.base[0], 250.0F / 255) && Near(p.color_start.base[2], 1.0F / 255), "colour R,G,B order");
    Check(p.color_end_serialized && Near(p.color_end.base[2], 1.0F), "colour end");
    Check(p.texture == "hp_fx.general.candlef", "texture path folded");

    const auto defaults = fx::ResolveParams(std::vector<wand::Hp1ClassDefaultProperty>{});
    Check(defaults.emit && defaults.lifetime.base == 1 && defaults.particles_max == 0, "engine defaults");
    // Missing ColorEnd/AlphaEnd inherit the Engine.ParticleFX defaults, not the start values.
    Check(Near(defaults.color_start.base[0], 1) && Near(defaults.color_start.base[1], 128.0F / 255) &&
              Near(defaults.color_start.base[2], 64.0F / 255), "engine ColorStart (255,128,64)");
    Check(Near(defaults.color_end.base[0], 1) && defaults.color_end.base[1] == 0 && defaults.color_end.base[2] == 0 &&
              !defaults.color_end_serialized, "missing ColorEnd inherits engine (255,0,0)");
    Check(defaults.alpha_start.base == 1 && defaults.alpha_end.base == 0, "missing AlphaEnd inherits engine 0");
    Check(defaults.particles_per_sec.base == 15 && defaults.speed.base == 50 && defaults.size_width.base == 8 &&
              defaults.size_length.base == 8 &&
              defaults.rotation[0] == 16464, "engine rate, speed, size, rotation");
    const std::vector<wand::Hp1ClassDefaultProperty> start_only{Color("ColorStart", {0, 0, 255, 0})};
    const auto blue = fx::ResolveParams(start_only);
    Check(blue.color_start.base[2] == 1 && Near(blue.color_end.base[0], 1) && blue.color_end.base[2] == 0,
          "ColorStart-only instance still ends at the engine ColorEnd");
}

void FrameMapping() {
    fx::Frame frame;
    frame.origin_m = {1, 2, 3};
    frame.yaw = 0;
    const auto local = fx::ToLocalPosition(frame, {100, 50, 25});
    Check(Near(local[0], 50 * .02F - 1) && Near(local[1], 25 * .02F - 2) && Near(local[2], -100 * .02F - 3), "UE to local axes");
    // A ParticleFX pitched up 90 degrees emits along local +Y.
    const auto e = fx::MakeEmitter({}, frame, {0, 0, 0}, {16384, 0, 0}, 9);
    Check(Near(e.forward[1], 1) && Near(e.forward[0], 0) && Near(e.forward[2], 0), "pitch 16384 points up");
    Check(Near(e.right[0], 1), "right axis");
}

void SteadyEmission() {
    fx::Params p;
    p.particles_per_sec = {20, 0};
    p.lifetime = {1, 0};
    p.speed = {100, 0};
    p.size_width = {10, 0};
    fx::Frame frame;
    auto e = fx::MakeEmitter(p, frame, {0, 0, 0}, {16384, 0, 0}, 42);
    std::vector<fx::Emitter> emitters{e};
    std::array<q::ambient::Particle, 128> out{};
    const std::array<float, 3> head{0, 0, 0};
    const auto n = fx::BuildParticles(emitters, 5.0, head, out.data(), out.size());
    Check(n > 10 && n <= 20, "steady rate x lifetime slots");
    for (std::size_t i = 0; i < n; ++i) {
        Check(out[i].position[1] >= -1.0e-3F && out[i].position[1] <= 2.0F + 1.0e-3F, "rises at 2 m/s for <=1 s");
        Check(Near(out[i].size_m, 10 * .02F, 1e-4F), "size width metres");
    }
    // Deterministic: the same time gives the same particles.
    std::array<q::ambient::Particle, 128> again{};
    Check(fx::BuildParticles(emitters, 5.0, head, again.data(), again.size()) == n &&
              std::memcmp(out.data(), again.data(), sizeof(q::ambient::Particle) * n) == 0, "deterministic");
    // Distance culling.
    Check(fx::BuildParticles(emitters, 5.0, {100, 0, 0}, out.data(), out.size()) == 0, "culled far away");
    // Capacity respected.
    Check(fx::BuildParticles(emitters, 5.0, head, out.data(), 3) == 3, "capacity");

    // Toggle off: particles born before the toggle finish; none after a lifetime.
    fx::SetEmission(emitters[0], false, 5.0);
    const auto during = fx::BuildParticles(emitters, 5.5, head, out.data(), out.size());
    Check(during > 0 && during < n, "toggle keeps already-born particles");
    Check(fx::BuildParticles(emitters, 6.2, head, out.data(), out.size()) == 0, "toggle off empties after lifetime");
    fx::SetEmission(emitters[0], true, 7.0);
    Check(fx::BuildParticles(emitters, 9.0, head, out.data(), out.size()) == n, "toggle back on restores density");
    emitters[0].hidden = true;
    Check(fx::BuildParticles(emitters, 9.0, head, out.data(), out.size()) == 0, "bHidden removes at once");
}

// ParticleShape carries SizeLength and the closed-form
// velocity; the velocity matches the finite difference of the position in every
// motion regime (free fall, drag, over/under/critically damped springs).
void ShapesAndVelocity() {
    fx::Frame frame;
    struct Case { float damping; std::array<float, 3> attraction; float gravity_modifier; const char* name; };
    const std::array<Case, 5> cases{{{0, {0, 0, 0}, 0.9F, "free fall"},
                                     {2, {0, 0, 0}, 0.5F, "drag"},
                                     {10, {4, 4, 4}, 0.0F, "overdamped spring"},
                                     {2, {25, 0, 25}, 0.2F, "underdamped spring"},
                                     {10, {25, 25, 25}, 0.0F, "critically damped spring"}}};
    for (const auto& c : cases) {
        fx::Params p;
        p.particles_per_sec = {20, 0};
        p.lifetime = {2, 0};
        p.speed = {150, 30};
        p.angular_spread_width = {40, 0};
        p.angular_spread_height = {40, 0};
        p.damping = c.damping;
        p.attraction = c.attraction;
        p.gravity_modifier = c.gravity_modifier;
        p.size_width = {10, 0};
        p.size_length = {2, 1};
        std::vector<fx::Emitter> emitters{fx::MakeEmitter(p, frame, {0, 0, 0}, {16384, 0, 0}, 21)};
        constexpr double h = 1.0e-3;
        bool compared = false;
        for (double t = 3.0; t < 4.0 && !compared; t += 0.037) {
            std::array<q::ambient::Particle, 64> before{}, now{}, after{};
            std::array<fx::ParticleShape, 64> shapes{};
            const auto n = fx::BuildParticles(emitters, t, {0, 0, 0}, now.data(), now.size(), fx::kMaximumFxParticlesPerEmitter,
                                              shapes.data());
            if (n == 0 || fx::BuildParticles(emitters, t - h, {0, 0, 0}, before.data(), before.size()) != n ||
                fx::BuildParticles(emitters, t + h, {0, 0, 0}, after.data(), after.size()) != n)
                continue;
            for (std::size_t i = 0; i < n; ++i) {
                Check(shapes[i].length_m >= 2 * .02F - 1e-5F && shapes[i].length_m <= 3 * .02F + 1e-5F,
                      (std::string(c.name) + ": SizeLength 2+1 uu").c_str());
                Check(Near(now[i].size_m, 10 * .02F), (std::string(c.name) + ": SizeWidth stays the size").c_str());
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const float fd = static_cast<float>((after[i].position[axis] - before[i].position[axis]) / (2 * h));
                    // Slots that wrapped to a new cycle inside the window jump; skip them.
                    if (std::fabs(fd) > 30) continue;
                    Check(std::fabs(fd - shapes[i].velocity[axis]) <= 0.02F + 0.02F * std::fabs(fd),
                          (std::string(c.name) + ": velocity is d/dt of position").c_str());
                }
            }
            compared = true;
        }
        Check(compared, (std::string(c.name) + ": stable window found").c_str());
    }
}

void GravityAndDamping() {
    fx::Params p;
    p.particles_per_sec = {50, 0};
    p.lifetime = {2, 0};
    p.speed = {200, 0};
    p.gravity_modifier = 0.9F;
    fx::Frame frame;
    std::vector<fx::Emitter> emitters{fx::MakeEmitter(p, frame, {0, 0, 0}, {16384, 0, 0}, 7)};
    std::array<q::ambient::Particle, 64> out{};
    const auto n = fx::BuildParticles(emitters, 3.0, {0, 0, 0}, out.data(), out.size());
    float highest = -100;
    for (std::size_t i = 0; i < n; ++i) highest = std::max(highest, out[i].position[1]);
    // Peak of a 4 m/s launch under 17.1 m/s^2 is 0.47 m.
    Check(n > 0 && highest <= 0.47F + 0.01F, "fountain arc bounded by ballistic peak");

    // Strong damping limits travel to speed/damping.
    fx::Params d;
    d.particles_per_sec = {50, 0};
    d.lifetime = {1, 0};
    d.speed = {500, 0};
    d.damping = 10;
    std::vector<fx::Emitter> damped{fx::MakeEmitter(d, frame, {0, 0, 0}, {16384, 0, 0}, 8)};
    const auto m = fx::BuildParticles(damped, 3.0, {0, 0, 0}, out.data(), out.size());
    for (std::size_t i = 0; i < m; ++i) Check(out[i].position[1] <= 500 * .02F / 10 + 1e-3F, "damped travel bound");

    // Attraction springs particles back towards the source.
    fx::Params a;
    a.particles_per_sec = {50, 0};
    a.lifetime = {4, 0};
    a.speed = {100, 0};
    a.attraction = {0, 0, 25};
    std::vector<fx::Emitter> spring{fx::MakeEmitter(a, frame, {0, 0, 0}, {16384, 0, 0}, 9)};
    const auto k = fx::BuildParticles(spring, 3.0, {0, 0, 0}, out.data(), out.size());
    for (std::size_t i = 0; i < k; ++i) Check(std::fabs(out[i].position[1]) <= 2.0F * .2F + 1e-3F, "spring amplitude v/omega");
}

void GravityVectorAndYaw() {
    // Map 5 fountain jets: Gravity=(200,0,0) pulls along UE +X, rotated by the start yaw.
    fx::Params p;
    p.particles_per_sec = {30, 0};
    p.lifetime = {2, 0};
    p.gravity = {200, 0, 0};
    fx::Frame frame;
    frame.yaw = 0.7F;
    const auto axes = fx::UnrealAxes(frame);
    fx::Frame unit = frame;
    unit.meters_per_unit = 1;
    const auto x_axis = fx::ToLocalVector(unit, {1, 0, 0});
    Check(Near(axes[0][0], x_axis[0]) && Near(axes[0][1], x_axis[1]) && Near(axes[0][2], x_axis[2]), "UE X axis image");
    std::vector<fx::Emitter> emitters{fx::MakeEmitter(p, frame, {0, 0, 0}, {0, 0, 0}, 11)};
    std::array<q::ambient::Particle, 64> out{};
    const auto n = fx::BuildParticles(emitters, 5.0, {0, 0, 0}, out.data(), out.size());
    Check(n > 0, "horizontal gravity particles");
    float farthest = 0;
    for (std::size_t i = 0; i < n; ++i) {
        std::array<float, 3> d{};
        for (unsigned k = 0; k < 3; ++k) d[k] = out[i].position[k] - emitters[0].position[k];
        const float along = d[0] * axes[0][0] + d[1] * axes[0][1] + d[2] * axes[0][2];
        float off = 0;
        for (unsigned k = 0; k < 3; ++k) off += (d[k] - along * axes[0][k]) * (d[k] - along * axes[0][k]);
        Check(along >= -1.0e-4F && std::sqrt(off) < 1.0e-3F, "pull follows the yawed UE X axis");
        Check(along <= 0.5F * 200 * .02F * 4 + 1.0e-3F, "pull bounded by 0.5 g t^2");
        farthest = std::max(farthest, along);
    }
    Check(farthest > 1.0F, "horizontal pull applied (not only Gravity.Z)");

    // Anisotropic Attraction acts per UE axis, so it turns with the yaw too:
    // a spring on UE X only leaves travel along UE Y untouched.
    fx::Params a;
    a.particles_per_sec = {30, 0};
    a.lifetime = {2, 0};
    a.speed = {100, 0};
    a.attraction = {25, 0, 0};
    // Heading 16384 emits along UE +Y.
    std::vector<fx::Emitter> spring{fx::MakeEmitter(a, frame, {0, 0, 0}, {0, 16384, 0}, 12)};
    const auto k = fx::BuildParticles(spring, 5.0, {0, 0, 0}, out.data(), out.size());
    float along_y = 0;
    for (std::size_t i = 0; i < k; ++i) {
        std::array<float, 3> d{};
        for (unsigned c = 0; c < 3; ++c) d[c] = out[i].position[c] - spring[0].position[c];
        along_y = std::max(along_y, d[0] * axes[1][0] + d[1] * axes[1][1] + d[2] * axes[1][2]);
    }
    Check(k > 0 && along_y > 2.0F * .4F, "spring on UE X does not hold back UE Y travel");
}

void LumosPlatformSize() {
    // LumosPlatform: SizeWidth 1.25, SizeEndScale Base=60 Rand=10 -> 75..87.5 uu at end of life.
    fx::Params p;
    p.particles_per_sec = {40, 0};
    p.lifetime = {1, 0};
    p.size_width = {1.25F, 0};
    p.size_end_scale = {60, 10};
    fx::Frame frame;
    std::vector<fx::Emitter> emitters{fx::MakeEmitter(p, frame, {0, 0, 0}, {0, 0, 0}, 13)};
    std::array<q::ambient::Particle, 64> out{};
    const auto n = fx::BuildParticles(emitters, 5.0, {0, 0, 0}, out.data(), out.size());
    float largest = 0;
    for (std::size_t i = 0; i < n; ++i) largest = std::max(largest, out[i].size_m);
    Check(n > 0 && largest > 1.25F * 50 * .02F + 0.05F, "SizeEndScale 60+ not clamped to 40");
    Check(largest <= 1.25F * 70 * .02F + 1.0e-3F, "end size within 1.25*(60..70) uu");
}

void Bursts() {
    fx::Params p;
    p.particles_per_sec = {500, 0};
    p.lifetime = {1, 0};
    p.particles_max = 40;
    auto burst = fx::MakeBurst(p, {0, 0, 0}, 10.0, 77);
    Check(burst.expires_at > 11.0 && burst.expires_at < 11.2, "burst expiry");
    std::vector<fx::Emitter> list{burst};
    std::array<q::ambient::Particle, 64> out{};
    Check(fx::BuildParticles(list, 9.9, {0, 0, 0}, out.data(), out.size()) == 0, "nothing before burst");
    const auto mid = fx::BuildParticles(list, 10.2, {0, 0, 0}, out.data(), out.size());
    Check(mid > 0 && mid <= fx::kMaximumFxParticlesPerEmitter, "burst visible");
    Check(fx::BuildParticles(list, 11.2, {0, 0, 0}, out.data(), out.size()) == 0, "burst finished");
    fx::PruneExpired(list, 11.5);
    Check(list.empty(), "expired burst pruned");
    fx::Params rate_only;
    rate_only.particles_per_sec = {40, 0};
    const auto fallback = fx::MakeBurst(rate_only, {0, 0, 0}, 0, 1, 0.25F);
    Check(fallback.params.particles_max == 10, "fallback burst count");
}

void TriggerLights() {
    namespace tl = q::trigger_light;
    auto actor = Actor(5, "Engine.TriggerLight");
    actor.initial_state = "TriggerTurnsOn";
    actor.serialized_properties = {Float("ChangeTime", 2.0F)};
    auto light = tl::FromActor(actor);
    Check(light.mode == tl::Mode::turns_on && tl::Brightness(light) == 0, "starts off (bInitiallyOn unserialized)");
    tl::Trigger(light);
    tl::Advance(light, 1.0F);
    Check(Near(tl::Brightness(light), 0.5F), "half way after 1 of 2 s");
    tl::Advance(light, 5.0F);
    Check(tl::Brightness(light) == 1 && !light.ticking, "full and stopped");
    tl::Trigger(light);
    Check(tl::Brightness(light) == 1, "turns-on stays on");

    auto toggle = actor;
    toggle.initial_state = "TriggerToggle";
    auto t = tl::FromActor(toggle);
    tl::Trigger(t);
    tl::Advance(t, 0.5F);
    tl::Trigger(t);
    tl::Advance(t, 0.25F);
    Check(Near(tl::Brightness(t), 0.125F), "toggle reverses mid ramp");

    auto pound = actor;
    pound.initial_state = "TriggerPound";
    pound.serialized_properties = {Float("ChangeTime", 1.0F), Float("RemainOnTime", 1.0F)};
    auto pl = tl::FromActor(pound);
    tl::Trigger(pl);
    tl::Advance(pl, 0.5F);
    Check(Near(tl::Brightness(pl), 0.5F), "pound ramps up");
    tl::Advance(pl, 3.0F);
    Check(!pl.timer_enabled, "pound timer stops after RemainOnTime");

    auto delayed = actor;
    delayed.serialized_properties = {Float("ChangeTime", 2.0F), Bool("bDelayFullOn", true)};
    auto dl = tl::FromActor(delayed);
    tl::Trigger(dl);
    tl::Advance(dl, 1.0F);
    Check(tl::Brightness(dl) == 0, "delay full on waits");
    tl::Advance(dl, 1.5F);
    Check(tl::Brightness(dl) == 1, "delay full on then full");

    auto restored = tl::FromActor(toggle);
    tl::RestoreSettled(restored, true, true);
    Check(tl::Brightness(restored) == 1, "restore toggle odd parity on");
    tl::RestoreSettled(restored, true, false);
    Check(tl::Brightness(restored) == 0, "restore toggle even parity off");
}

void ViewFlash() {
    namespace vf = q::view_flash;
    vf::State s;
    Check(!vf::Active(s), "idle");
    vf::TriggerViewFlash(s);
    Check(vf::Active(s), "flash requested");
    vf::Advance(s, 0.1F);
    const auto early = vf::OverlayTint(s);
    Check(early[0] > early[2] && early[0] > 0.2F && early[0] <= 0.55F, "warm tint, capped");
    float peak = 0;
    for (int i = 0; i < 30; ++i) {
        vf::Advance(s, 1.0F / 60);
        peak = std::max(peak, s.flash[0]);
    }
    Check(peak < 0.98F, "approach never reaches the full requested fog");
    vf::Advance(s, 4.0F);
    Check(!vf::Active(s) && vf::OverlayTint(s)[3] == 0, "flash fully decays");
    vf::Comfort off;
    off.strength = 0;
    vf::TriggerViewFlash(s);
    vf::Advance(s, 0.1F);
    Check(vf::OverlayTint(s, off)[3] == 0, "comfort strength 0 disables");
}

void TexturePan() {
    namespace tp = q::texture_pan;
    auto zone = Actor(30, "Engine.ZoneInfo");
    zone.serialized_properties = {Float("TexUPanSpeed", 0.5F)};
    auto river = Actor(31, "Engine.ZoneInfo");
    river.serialized_properties = {Float("TexVPanSpeed", 4.0F)};
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    census.actors = {zone, river, Actor(32, "Engine.Light")};
    const auto zones = tp::ZonesFromCensus(census);
    Check(zones.size() == 2, "two zones");
    const auto z7 = tp::FindZone(zones, 30), z6 = tp::FindZone(zones, 31);
    Check(z7 && z7->u_speed == 0.5F && z7->v_speed == 1.0F, "U override, V default");
    Check(z6 && z6->v_speed == 4.0F, "V speed");
    const auto o = tp::Offset(tp::kPolyFlagAutoUPan, *z7, 2.0, 128, 128);
    Check(Near(o[0], 35.0F / 128) && o[1] == 0, "35 texels/s per speed unit on U only");
    const auto v = tp::Offset(tp::kPolyFlagAutoVPan, *z6, 1.0, 64, 64);
    Check(Near(v[1], std::fmod(140.0F, 64.0F) / 64), "V wraps to texture size");
    Check(tp::Offset(0, *z6, 1.0, 64, 64) == std::array<float, 2>{0, 0}, "unflagged surface static");
    Check(!tp::AutoPanned(0x1) && tp::AutoPanned(tp::kPolyFlagAutoVPan), "flag test");
}

wand::Hp1ActorVisualCensus FountainCensus() {
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    auto fountain = Actor(100, "Engine.ParticleFX", "TurnFountainOff");
    fountain.rotation_units = {16400, 0, 0};
    fountain.serialized_properties = {Range("ParticlesPerSec", 75, 0), Range("Speed", 200, 200), Range("Lifetime", 2, 0)};
    auto other = Actor(101, "Engine.ParticleFX", "ParticleFX");
    other.serialized_properties = {Range("ParticlesPerSec", 10, 0)};
    auto platform = Actor(102, "HPParticle.LumosPlatform", "LumosPlatform70");
    platform.serialized_properties = {Bool("bEmit", false)};
    auto hidden = Actor(103, "HPParticle.LumosPlatform", "HideMe");
    hidden.hidden = true;
    auto trigger = Actor(110, "Engine.ParticleTrigger", "FountainDis");
    trigger.serialized_properties = {Text("OutEvents", "TurnFountainOff")};
    auto delayed = Actor(111, "Engine.ParticleTrigger", "GargoyleLooper11");
    delayed.serialized_properties = {Text("OutEvents", "LumosPlatform70"), Float("OutDelays", 5.0F)};
    auto instant = Actor(112, "Engine.ParticleTrigger", "Reveal");
    instant.serialized_properties = {Text("OutEvents", "HideMe"), Bool("bParticleInstant", true)};
    auto dispatcher = Actor(120, "Engine.Dispatcher", "Dispatcher4");
    dispatcher.serialized_properties = {Text("OutEvents", "FountainDis")};
    auto light = Actor(130, "Engine.TriggerLight", "GargoylePlatforms1");
    light.initial_state = "TriggerTurnsOn";
    light.serialized_properties = {Float("ChangeTime", 2.0F)};
    auto flash = Actor(131, "HPBase.TriggeredViewFlash", "GargoylePlatforms1");
    auto spawner = Actor(140, "HPBase.SpawnThingy", "Drag2flash");
    spawner.serialized_properties = {Object("SpawnClass", {"HPParticle", "Spawn_flash_3"})};
    auto mover = Actor(150, "Engine.Mover", "TurnFountainOff");  // same tag, must not move
    census.actors = {fountain, other, platform, hidden, trigger, delayed, instant, dispatcher, light, flash, spawner, mover};
    return census;
}

bool HasTrigger(const std::vector<q::MapEventEffect>& effects, std::int32_t reference, bool enabled) {
    return std::ranges::any_of(effects, [&](const auto& e) {
        return e.kind == q::MapEventKind::actor_trigger && e.actor_reference == reference && e.enabled == enabled;
    });
}

void GraphIntegration() {
    const auto census = FountainCensus();
    q::MapEventGraph graph;
    Check(graph.Load(census), "graph loads particle nodes");
    Check(graph.Find(100)->kind == q::MapEventNodeKind::particle && graph.Find(110)->kind == q::MapEventNodeKind::particle_trigger,
          "node kinds");
    Check(!graph.Find(102)->active && graph.Find(100)->active, "bEmit initial state");
    Check(graph.Find(131)->kind == q::MapEventNodeKind::actor, "view flash receiver");

    // Dispatcher -> ParticleTrigger toggles only the ParticleFX with the tag.
    Check(graph.Dispatch("Dispatcher4"), "dispatch");
    auto effects = graph.DrainEffects();
    Check(HasTrigger(effects, 100, false), "fountain switched off");
    Check(!std::ranges::any_of(effects, [](const auto& e) { return e.actor_reference == 150 || e.actor_reference == 101; }),
          "same-tag mover and other emitters untouched");
    Check(!graph.Find(100)->active, "fountain node off");

    // OutDelays and the Dispatch-state retrigger lockout.
    Check(graph.Dispatch("GargoyleLooper11") && graph.DrainEffects().empty(), "delayed toggle waits");
    Check(graph.Dispatch("GargoyleLooper11"), "retrigger during dispatch");
    Check(graph.Advance(4.9F) && graph.DrainEffects().empty(), "not before 5 s");
    Check(graph.Advance(0.2F), "advance past delay");
    effects = graph.DrainEffects();
    Check(HasTrigger(effects, 102, true) && effects.size() == 1, "platform switched on once (lockout)");

    // bParticleInstant toggles bHidden.
    Check(graph.Dispatch("Reveal"), "instant");
    effects = graph.DrainEffects();
    Check(HasTrigger(effects, 103, true) && graph.Find(103)->parity, "hidden platform revealed");

    // TriggerLight + view flash on one tag.
    Check(graph.Dispatch("GargoylePlatforms1"), "gargoyle group");
    effects = graph.DrainEffects();
    Check(HasTrigger(effects, 130, true) && HasTrigger(effects, 131, true), "light and flash effects");
    Check(graph.Find(130)->triggered && graph.Find(130)->parity, "light triggered recorded");

    // Save / restore keeps particle and light state.
    const auto saved = graph.Serialize();
    Check(!saved.empty(), "serialize");
    q::MapEventGraph restored;
    Check(restored.Load(census) && restored.Restore(saved), "restore");
    Check(!restored.Find(100)->active && restored.Find(102)->active && restored.Find(103)->parity &&
              restored.Find(130)->triggered, "restored particle/light flags");

    // A queued delayed toggle survives the save as a pending tag.
    q::MapEventGraph pending;
    Check(pending.Load(census) && pending.Dispatch("GargoyleLooper11"), "pending toggle");
    const auto pending_state = pending.Serialize();
    q::MapEventGraph pending_restored;
    Check(pending_restored.Load(census) && pending_restored.Restore(pending_state), "restore pending");
    Check(pending_restored.Advance(5.1F) && HasTrigger(pending_restored.DrainEffects(), 102, true), "pending toggle fires after restore");

    // A queued particle effect (enabled=false) round-trips.
    q::MapEventGraph queued;
    Check(queued.Load(census) && queued.Dispatch("FountainDis"), "queued effect");
    const auto queued_state = queued.Serialize();
    q::MapEventGraph queued_restored;
    Check(queued_restored.Load(census) && queued_restored.Restore(queued_state) &&
              HasTrigger(queued_restored.DrainEffects(), 100, false), "queued disabled particle effect restores");

    // An old save (no particle receivers) still restores through the legacy fingerprint.
    auto legacy_census = census;
    std::erase_if(legacy_census.actors, [](const auto& a) {
        const auto n = a.qualified_class_name;
        return n == "Engine.ParticleFX" || n == "HPParticle.LumosPlatform" || n == "Engine.ParticleTrigger" ||
            n == "HPBase.TriggeredViewFlash";
    });
    q::MapEventGraph legacy;
    Check(legacy.Load(legacy_census), "legacy graph");
    const auto legacy_state = legacy.Serialize();
    q::MapEventGraph upgraded;
    Check(upgraded.Load(census) && upgraded.Restore(legacy_state), "legacy save restores with particle nodes");
    // ... and so does the oldest format without SpawnThingy receivers.
    std::erase_if(legacy_census.actors, [](const auto& a) { return a.qualified_class_name == "HPBase.SpawnThingy"; });
    q::MapEventGraph oldest;
    Check(oldest.Load(legacy_census), "oldest graph");
    Check(upgraded.Restore(oldest.Serialize()), "oldest save restores with particle nodes");
}

void WorldGlue() {
    const auto census = FountainCensus();
    q::MapEventGraph graph;
    Check(graph.Load(census), "graph");
    q::world_fx::World world;
    const auto report = q::world_fx::Load(world, census, {}, {});
    Check(report.emitters == 4 && report.spawners == 1 && report.lights == 1, "world inventory");
    q::world_fx::SyncFromGraph(world, graph);
    std::vector<q::ambient::Particle> out(q::world_fx::ParticleCapacity(world));
    q::world_fx::Advance(world, 3.0F);
    // Drawing is opt-in per world; the scene enables it on every map (0-5 as well).
    Check(!world.draw_enabled && q::world_fx::BuildParticles(world, {0, 0, 0}, out.data(), out.size()) == 0,
          "world fx draws nothing until enabled");
    Check(q::world_fx::DrawEnabledForMap(0) && q::world_fx::DrawEnabledForMap(2) && q::world_fx::DrawEnabledForMap(5) &&
              q::world_fx::DrawEnabledForMap(6) && q::world_fx::DrawEnabledForMap(14), "every map draws its placed ParticleFX");
    Check(!q::world_fx::LightGlowsForMap(0) && !q::world_fx::LightGlowsForMap(5) && q::world_fx::LightGlowsForMap(6),
          "TriggerLight glows stay off on maps 0-5");
    world.draw_enabled = true;
    const auto before = q::world_fx::BuildParticles(world, {0, 0, 0}, out.data(), out.size());
    Check(before > 0, "fountain draws");
    Check(graph.Dispatch("FountainDis"), "off");
    for (const auto& effect : graph.DrainEffects()) (void)q::world_fx::HandleEffect(world, graph, effect);
    q::world_fx::Advance(world, 3.0F);
    const auto after = q::world_fx::BuildParticles(world, {0, 0, 0}, out.data(), out.size());
    Check(after < before, "fountain stops after ParticleTrigger");

    Check(graph.Dispatch("GargoylePlatforms1"), "light");
    for (const auto& effect : graph.DrainEffects()) (void)q::world_fx::HandleEffect(world, graph, effect);
    Check(q::view_flash::Active(world.flash), "flash running");
    {
        auto gated = world;
        gated.draw_enabled = false;
        q::world_fx::Advance(gated, 0.05F);
        auto shown = gated;
        shown.draw_enabled = true;
        Check(q::view_flash::OverlayTint(gated.flash, gated.comfort)[3] > 0 && q::world_fx::FlashTint(gated)[3] == 0 &&
                  q::world_fx::FlashTint(shown) == q::view_flash::OverlayTint(shown.flash, shown.comfort),
              "view flash tint gated with drawing");
    }
    q::world_fx::Advance(world, 1.0F);
    Check(Near(q::world_fx::LightScale(world, 130), 0.5F) && q::world_fx::LightScale(world, 999) == 1, "light ramp");
    {
        q::world_fx::World glow_only = world;
        glow_only.emitters.clear();
        glow_only.bursts.clear();
        std::vector<q::ambient::Particle> glow(q::world_fx::ParticleCapacity(glow_only));
        Check(q::world_fx::BuildParticles(glow_only, {0, 0, 0}, glow.data(), glow.size()) == 1 && Near(glow[0].color[3], 0.175F),
              "TriggerLight glow sprite follows the ramp");
    }
    Check(q::world_fx::HueColor(0, 255) == std::array<float, 3>{1, 1, 1} && q::world_fx::HueColor(0, 0)[1] == 0, "hue colour");

    Check(graph.Dispatch("Drag2flash"), "spawn");
    bool handled = false;
    for (const auto& effect : graph.DrainEffects()) handled = q::world_fx::HandleEffect(world, graph, effect) || handled;
    Check(handled && world.bursts.size() == 1, "spawn flash burst");
    q::world_fx::Advance(world, 10.0F);
    Check(world.bursts.empty(), "burst pruned");

    // Restored graph -> settled world state.
    q::world_fx::World fresh;
    (void)q::world_fx::Load(fresh, census, {}, {});
    q::world_fx::SyncFromGraph(fresh, graph);
    Check(!fresh.emitters[fresh.emitter_by_reference.at(100)].emitting && q::world_fx::LightScale(fresh, 130) == 1,
          "sync from graph");
}

void Owned(const std::filesystem::path& root) {
    const auto hp_particle = root / "System/HPParticle.u";
    {
        // Engine.ParticleFX defaults decoded from System/Engine.u match the built-in table.
        bool loaded = false;
        const auto engine = fx::LoadEngineParticleDefaults(root / "System/Engine.u", &loaded);
        Check(loaded && !engine.empty(), "owned Engine.ParticleFX defaults decode");
        const auto decoded = fx::ResolveParams(engine);
        const auto builtin = fx::EngineParticleParams();
        const auto same = [](const fx::Range& x, const fx::Range& y) { return x.base == y.base && x.rand == y.rand; };
        Check(same(decoded.particles_per_sec, builtin.particles_per_sec) && same(decoded.source_width, builtin.source_width) &&
                  same(decoded.source_height, builtin.source_height) && same(decoded.source_depth, builtin.source_depth) &&
                  same(decoded.angular_spread_width, builtin.angular_spread_width) &&
                  same(decoded.angular_spread_height, builtin.angular_spread_height) && same(decoded.speed, builtin.speed) &&
                  same(decoded.lifetime, builtin.lifetime) && same(decoded.alpha_start, builtin.alpha_start) &&
                  same(decoded.alpha_end, builtin.alpha_end) && same(decoded.size_width, builtin.size_width) &&
                  same(decoded.size_length, builtin.size_length) &&
                  same(decoded.size_end_scale, builtin.size_end_scale) &&
                  decoded.color_start.base == builtin.color_start.base && decoded.color_end.base == builtin.color_end.base &&
                  decoded.rotation == builtin.rotation && decoded.render_primitive == builtin.render_primitive && decoded.emit,
              "owned Engine.ParticleFX defaults equal the built-in retail table");
        Check(decoded.color_end_serialized && Near(decoded.color_end.base[0], 1) && decoded.color_end.base[1] == 0,
              "owned Engine ColorEnd (255,0,0)");
        const auto classes = fx::LoadClassDefaults(hp_particle, std::vector<std::string>{"hpparticle.torchfire01"});
        Check(classes.engine_loaded, "owned engine layer found next to HPParticle.u");
    }
    {
        // PF_AutoUPan (0x200) / PF_AutoVPan (0x400) surfaces lie in the river zones
        // ZoneInfo7 (TexUPanSpeed 0.5) and ZoneInfo6 (TexVPanSpeed 4.0).
        const auto map = root / "Maps/Lev2_HogFront.unr";
        const auto census = wand::inspect_hp1_actor_visuals(map);
        const auto topology = wand::load_hp1_bsp_topology(map);
        Check(topology.status == wand::Hp1ProfileStatus::ok && topology.zone_actor_references.size() == topology.zone_count,
              "owned map5 BSP zones");
        const auto zones = q::texture_pan::ZonesFromCensus(census);
        const auto zone_pan = [&](std::uint8_t index) -> const q::texture_pan::ZonePan* {
            if (index == 0 || index >= topology.zone_actor_references.size()) return nullptr;
            const auto found = std::ranges::find_if(zones, [&](const auto& z) {
                return z.actor_reference == topology.zone_actor_references[index]; });
            return found == zones.end() ? nullptr : &*found;
        };
        std::size_t u_in_river = 0, v_in_river = 0, u_total = 0, v_total = 0;
        for (const auto& node : topology.nodes) {
            if (node.surface_index < 0 || static_cast<std::size_t>(node.surface_index) >= topology.surfaces.size()) continue;
            const auto flags = topology.surfaces[static_cast<std::size_t>(node.surface_index)].polygon_flags;
            const bool u = (flags & q::texture_pan::kPolyFlagAutoUPan) != 0;
            const bool v = (flags & q::texture_pan::kPolyFlagAutoVPan) != 0;
            u_total += u;
            v_total += v;
            bool counted_u = false, counted_v = false;
            for (const auto index : node.zone_indices) {
                const auto* pan = zone_pan(index);
                if (!pan) continue;
                if (u && !counted_u && pan->u_speed == 0.5F) { ++u_in_river; counted_u = true; }
                if (v && !counted_v && pan->v_speed == 4.0F) { ++v_in_river; counted_v = true; }
            }
        }
        std::cout << "owned map5 auto-pan nodes: u=" << u_total << " (river " << u_in_river << ") v=" << v_total
                  << " (river " << v_in_river << ")" << std::endl;
        Check(u_in_river > 0 && v_in_river > 0, "owned map5 river surfaces carry PF_AutoUPan/PF_AutoVPan");
    }
    {
        const auto census = wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_HogFront.unr");
        Check(census.status == wand::Hp1ProfileStatus::ok, "owned map5 census");
        q::MapEventGraph graph;
        Check(graph.Load(census), "owned map5 graph");
        const auto particles = std::ranges::count_if(graph.nodes(), [](const auto& n) { return n.kind == q::MapEventNodeKind::particle; });
        const auto engine_fx = std::ranges::count_if(graph.nodes(), [](const auto& n) { return n.class_name == "engine.particlefx"; });
        Check(engine_fx == 10, "owned map5 ten Engine.ParticleFX");
        Check(particles >= 10, "owned map5 particle nodes");
        Check(std::ranges::count_if(graph.nodes(), [](const auto& n) { return n.kind == q::MapEventNodeKind::particle_trigger; }) == 1,
              "owned map5 one ParticleTrigger");
        Check(graph.Dispatch("FountainDis"), "owned FountainDis");
        const auto effects = graph.DrainEffects();
        Check(effects.size() == 1 && !effects[0].enabled && graph.Find(effects[0].actor_reference)->tag == "turnfountainoff",
              "owned FountainDis turns ParticleFX1 off");
        q::world_fx::World world;
        const auto report = q::world_fx::Load(world, census, hp_particle, {});
        Check(report.emitters >= 10 && report.spawners == 18, "owned map5 emitters and 18 Spawn_flash spawners (5+7+6)");
        Check(report.zones >= 8, "owned map5 zones");
        const auto river_u = std::ranges::any_of(world.zones, [](const auto& z) { return z.u_speed == 0.5F; });
        const auto river_v = std::ranges::any_of(world.zones, [](const auto& z) { return z.v_speed == 4.0F; });
        Check(river_u && river_v, "owned map5 river pan speeds");
        for (const auto& [reference, source] : world.spawners)
            Check(source.params.particles_per_sec.base > 0, "owned spawn flash class defaults resolved");
        // Placed Engine.ParticleFX author SizeLength apart from
        // SizeWidth, and the Dot_C / soft_pfx emitters use PPRIM_Liquid (2).
        std::size_t liquid = 0, non_square = 0;
        for (const auto& e : world.emitters) {
            if (e.class_name != "engine.particlefx") continue;
            liquid += e.params.render_primitive == 2;
            non_square += e.params.size_length.base != e.params.size_width.base;
            // Dot_C: W 10+5 L 1.1+2; soft_pfx: W 10/20, L 2/4 (all Width >= Length).
            if (e.params.render_primitive == 2)
                Check(e.params.size_width.base > e.params.size_length.base, "owned map5 Liquid Width > Length");
        }
        Check(liquid == 8 && non_square == 8, "owned map5 eight Liquid emitters with SizeLength != SizeWidth");
        {
            // Class defaults with SizeLength != SizeWidth (map-5 fountain, Incendio wand).
            const auto classes = fx::LoadClassDefaults(
                hp_particle, std::vector<std::string>{"hpparticle.serpent_fountain", "hpparticle.watershowerfxbase",
                                                      "hpparticle.incend_wand"});
            const auto params = [&](const char* name) {
                const auto found = classes.classes.find(std::string(name));
                Check(found != classes.classes.end(), (std::string("owned class ") + name).c_str());
                return fx::ResolveParams(found->second);
            };
            const auto serpent = params("hpparticle.serpent_fountain");
            Check(serpent.render_primitive == 2 && serpent.size_width.base == 12 && serpent.size_length.base == 3,
                  "owned Serpent_Fountain Liquid W 12 L 3");
            const auto shower = params("hpparticle.watershowerfxbase");
            Check(shower.render_primitive == 2 && shower.size_width.base == 8 && shower.size_width.rand == 4 &&
                      shower.size_length.base == 2 && shower.size_length.rand == 3, "owned WaterShowerFXBase W 8+4 L 2+3");
            const auto wand_fx = params("hpparticle.incend_wand");
            Check(wand_fx.render_primitive == 1 && wand_fx.size_width.base == 3 && wand_fx.size_length.base == 8,
                  "owned Incend_wand billboard W 3 L 8");
        }
        std::cout << "owned map5: emitters=" << report.emitters << " spawners=" << report.spawners
                  << " classes=" << report.classes << " rejected=" << report.rejected_classes << '\n';
    }
    if (std::filesystem::exists(root / "Maps/Lev3_Lumos.unr")) {
        const auto census = wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Lumos.unr");
        Check(census.status == wand::Hp1ProfileStatus::ok, "owned lumos census");
        q::MapEventGraph graph;
        Check(graph.Load(census), "owned lumos graph");
        std::size_t platforms = 0, off = 0, lights = 0, flashes = 0;
        for (const auto& n : graph.nodes()) {
            if (n.class_name == "hpparticle.lumosplatform") { ++platforms; off += n.active ? 0 : 1; }
            lights += n.class_name == "engine.triggerlight";
            flashes += n.class_name == "hpbase.triggeredviewflash";
        }
        Check(platforms == 15 && off == 4, "owned lumos 15 platforms, 4 bEmit=False");
        Check(lights == 10 && flashes == 11, "owned lumos 10 TriggerLights, 11 view flashes");
        q::world_fx::World world;
        const auto report = q::world_fx::Load(world, census, hp_particle, {});
        Check(report.lights == 10, "owned lumos light ramps");
        const auto platform = std::ranges::find_if(world.emitters, [](const auto& e) { return e.class_name == "hpparticle.lumosplatform"; });
        Check(platform != world.emitters.end() && platform->params.texture.ends_with("candlef") &&
                  platform->params.source_width.base == 96, "owned LumosPlatform class defaults (CandleF, 96 uu)");
        Check(platform->params.size_width.base == 1.25F && platform->params.size_end_scale.base == 60 &&
                  platform->params.size_end_scale.rand == 10, "owned LumosPlatform SizeWidth 1.25, SizeEndScale 60/10");
        std::size_t torches = 0;
        for (const auto& e : world.emitters) {
            if (e.class_name != "hpparticle.torchfire01") continue;
            ++torches;
            Check(Near(e.params.color_start.base[0], 1) && Near(e.params.color_start.base[1], 128.0F / 255) &&
                      Near(e.params.color_start.base[2], 64.0F / 255), "owned TorchFire01 inherits engine ColorStart (255,128,64)");
            Check(Near(e.params.color_end.base[0], 1) && e.params.color_end.base[1] == 0 && e.params.color_end.base[2] == 0,
                  "owned TorchFire01 inherits engine ColorEnd (255,0,0)");
        }
        Check(torches == 51, "owned lumos 51 TorchFire01");
        for (const auto& light : world.lights)
            Check(light.mode == q::trigger_light::Mode::turns_on && Near(light.change_time, 2.0F), "owned lumos TriggerTurnsOn 2 s");
        std::cout << "owned lumos: emitters=" << report.emitters << " classes=" << report.classes << '\n';
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        ClassificationAndParams();
        FrameMapping();
        SteadyEmission();
        ShapesAndVelocity();
        GravityAndDamping();
        GravityVectorAndYaw();
        LumosPlatformSize();
        Bursts();
        TriggerLights();
        ViewFlash();
        TexturePan();
        GraphIntegration();
        WorldGlue();
        if (argc == 2) Owned(std::filesystem::path(argv[1]));
    } catch (const std::exception& error) {
        std::cerr << "FAILED after " << checks << " checks: " << error.what() << '\n';
        return 1;
    }
    std::cout << "particle fx tests passed: " << checks << " checks\n";
    return 0;
}
