#pragma once

// Portable pieces of the Lumos "gargoyle reveal" fan-out:
// TriggerLight ramps, TriggeredViewFlash, Engine.ParticleTrigger sequences,
// Mover DelayTime and LumosPlatform emitters. Scene code owns rendering and
// the event graph; nothing here touches geometry or audio.

#include "hpvr/quest_ambient_effects.h"
#include "hpvr/quest_lumos.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hpvr::quest::lumos {

// ---- Engine.TriggerLight ---------------------------------------------------
enum class LightMode : std::uint8_t { turns_on, turns_off, toggle, control };

[[nodiscard]] inline LightMode ParseLightMode(std::string_view folded_initial_state) {
    if (folded_initial_state == "triggerturnsoff") return LightMode::turns_off;
    if (folded_initial_state == "triggertoggle") return LightMode::toggle;
    if (folded_initial_state == "triggercontrol") return LightMode::control;
    return LightMode::turns_on;  // Lumos maps author TriggerTurnsOn
}

struct TriggerLight {
    std::int32_t actor_reference = 0;
    LightMode mode = LightMode::turns_on;
    float change_time = 2;    // seconds; 0 switches instantly
    float brightness = 1;     // LightBrightness / 255 (InitialBrightness)
    std::uint8_t hue = 32, saturation = 0;
    float radius_uu = 10;     // LightRadius byte, world radius ~25*(r+1) uu
    bool initially_on = false;
    float alpha = 0, direction = -1;
    std::array<float, 3> position{};
};

inline void BeginLight(TriggerLight& light) {
    light.alpha = light.initially_on ? 1.0F : 0.0F;
    light.direction = light.initially_on ? 1.0F : -1.0F;
}
inline void TriggerLightOn(TriggerLight& light) {
    switch (light.mode) {
    case LightMode::turns_on: light.direction = 1; break;
    case LightMode::turns_off: light.direction = -1; break;
    case LightMode::toggle: light.direction = -light.direction; break;
    case LightMode::control: light.direction = light.initially_on ? -1.0F : 1.0F; break;
    }
}
inline void UnTriggerLight(TriggerLight& light) {
    if (light.mode == LightMode::control) light.direction = light.initially_on ? 1.0F : -1.0F;
}
inline void AdvanceLight(TriggerLight& light, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    if (light.change_time <= 0 || !std::isfinite(light.change_time))
        light.alpha = light.direction > 0 ? 1.0F : 0.0F;
    else light.alpha = std::clamp(light.alpha + light.direction * seconds / light.change_time, 0.0F, 1.0F);
}
[[nodiscard]] inline float LightIntensity(const TriggerLight& light) {
    return std::clamp(light.alpha * light.brightness, 0.0F, 1.0F);
}
// UE1 FGetHSV: hue 0-255 around R->G->B, saturation 0 = pure hue, 255 = white.
[[nodiscard]] inline std::array<float, 3> LightColor(std::uint8_t hue, std::uint8_t saturation) {
    const float h = hue;
    std::array<float, 3> c = h < 86 ? std::array<float, 3>{(85 - h) / 85, h / 85, 0} :
        h < 171 ? std::array<float, 3>{0, (170 - h) / 85, (h - 85) / 85} :
                  std::array<float, 3>{(h - 170) / 85, 0, (255 - h) / 84};
    const float s = saturation / 255.0F;
    for (auto& v : c) v = std::clamp(v + s * (1 - v), 0.0F, 1.0F);
    return c;
}
// VR fallback for the per-vertex lightmap: an additive glow sprite whose
// radius follows the authored light radius, bounded for comfort.
[[nodiscard]] inline float GlowRadiusMeters(const TriggerLight& light) {
    const float world_m = 25.0F * (std::clamp(light.radius_uu, 0.0F, 255.0F) + 1) * .02F;
    return std::clamp(world_m * .12F, .35F, 1.0F);
}

// ---- HPBase.TriggeredViewFlash ---------------------------------------------
// Player.ClientFlash(1, vect(980,808,300)): an instant fog pulse toward
// (0.98,0.81,0.30) that PlayerPawn.ViewFlash decays at 10/s. VR keeps the
// colour and timing but caps the opacity for comfort.
inline constexpr std::array<float, 3> kFlashFog{.980F, .808F, .300F};
inline constexpr float kFlashDecayPerSecond = 10.0F;
inline constexpr float kFlashSeconds = .45F;
inline constexpr float kFlashComfortPeak = .35F;

struct ViewFlash {
    float age = -1;  // < 0 idle
    float peak = 0;
    std::array<float, 3> fog = kFlashFog;
};
inline void TriggerFlash(ViewFlash& flash, float scale = 1, const std::array<float, 3>& fog = kFlashFog) {
    flash.age = 0;
    flash.peak = std::clamp(std::isfinite(scale) ? scale : 0.0F, 0.0F, 1.0F) * kFlashComfortPeak;
    flash.fog = fog;
}
inline void AdvanceFlash(ViewFlash& flash, float seconds) {
    if (flash.age < 0 || !std::isfinite(seconds) || seconds <= 0) return;
    flash.age += seconds;
    if (flash.age >= kFlashSeconds) flash.age = -1;
}
// Premultiplied-free RGBA for a full-view alpha-blended quad.
[[nodiscard]] inline std::array<float, 4> FlashTint(const ViewFlash& flash) {
    if (flash.age < 0) return {flash.fog[0], flash.fog[1], flash.fog[2], 0};
    return {flash.fog[0], flash.fog[1], flash.fog[2],
            std::clamp(flash.peak * std::exp(-kFlashDecayPerSecond * flash.age), 0.0F, 1.0F)};
}

// ---- Engine.ParticleTrigger (extends Dispatcher) ---------------------------
// For each OutEvents[i]: Sleep(OutDelays[i]) (cumulative), then toggle the
// emission (or bHidden when bParticleInstant) of every ParticleFX tagged
// OutEvents[i]. Like a Dispatcher it ignores Trigger while running.
struct ParticleSequence {
    std::int32_t actor_reference = 0;
    std::vector<std::pair<std::string, float>> outputs;  // folded tag, own delay
    bool instant = false;
    bool running = false;
    std::size_t next = 0;
    float wait = 0;
};
inline bool TriggerSequence(ParticleSequence& sequence) {
    if (sequence.running || sequence.outputs.empty()) return false;
    sequence.running = true;
    sequence.next = 0;
    sequence.wait = std::max(0.0F, sequence.outputs.front().second);
    return true;
}
// Appends due tags in authored order; bounded so a zero-delay list cannot spin.
inline void AdvanceSequence(ParticleSequence& sequence, float seconds, std::vector<std::string>* due) {
    if (!sequence.running || !std::isfinite(seconds) || seconds < 0) return;
    float remaining = std::min(seconds, 60.0F);
    for (unsigned budget = 0; budget < 64 && sequence.running; ++budget) {
        if (remaining < sequence.wait) { sequence.wait -= remaining; return; }
        remaining -= sequence.wait;
        if (due) due->push_back(sequence.outputs[sequence.next].first);
        if (++sequence.next >= sequence.outputs.size()) { sequence.running = false; sequence.wait = 0; return; }
        sequence.wait = std::max(0.0F, sequence.outputs[sequence.next].second);
    }
}

// ---- Mover DelayTime -------------------------------------------------------
// Engine.Mover Open label: Disable('Trigger'); Sleep(DelayTime); DoOpen().
// Platforms wait 3.5-5 s so the reveal camera is already looking.
struct MoverDelay {
    std::int32_t actor_reference = 0;
    float delay = 0;
    float remaining = -1;  // < 0: not waiting
};
// True when an opening must wait (or is already waiting: retrigger ignored).
inline bool DeferOpen(MoverDelay& mover, bool opening) {
    if (!opening || !(mover.delay > 0)) return false;
    if (mover.remaining < 0) mover.remaining = std::min(mover.delay, 3600.0F);
    return true;
}
// True exactly once, when the wait ends and the caller should start opening.
inline bool ElapseDelay(MoverDelay& mover, float seconds) {
    if (mover.remaining < 0 || !std::isfinite(seconds) || seconds < 0) return false;
    mover.remaining -= seconds;
    if (mover.remaining > 0) return false;
    mover.remaining = -1;
    return true;
}

// ---- Platform brushes ------------------------------------------------------
// Retail: every platform brush is PF_Invisible (solid, never drawn; the
// shimmer is the only visible part). The wand brush loader currently reports
// PF_Invisible on only 6 of the 15 Lev3_Lumos platform brushes (see
// quest_lumos_tests), so movers whose AttachTag names a LumosPlatform are
// forced invisible. Player collision ignores bit 0; only kPolyNotSolid (8)
// removes a triangle, and that bit is left untouched.
inline constexpr std::uint32_t kPolyInvisible = 1;
[[nodiscard]] constexpr std::uint32_t PlatformPolygonFlags(std::uint32_t flags) {
    return flags | kPolyInvisible;
}

// ---- HPParticle.LumosPlatform ----------------------------------------------
struct PlatformParticles {
    std::int32_t actor_reference = 0;
    std::string tag;                 // folded; target of ParticleTrigger and AttachTag
    std::array<float, 3> origin{};   // scene metres, authored placement
    std::array<float, 3> source_uu = kLumosPlatform.source_uu;
    float rate = kLumosPlatform.rate, rate_range = kLumosPlatform.rate_range;
    std::array<float, 3> color_start = Rgb(kLumosPlatform.color_start);
    std::array<float, 3> color_end = Rgb(kLumosPlatform.color_end);
    bool emitting = true;  // bEmit
    bool hidden = false;   // bHidden (bParticleInstant toggles this)
};
inline void ToggleParticles(PlatformParticles& particles, bool instant) {
    if (instant) particles.hidden = !particles.hidden;
    else particles.emitting = !particles.emitting;
}
// A flat shimmering slab: SourceWidth along X, SourceDepth along Z and the
// (thin) SourceHeight vertical. offset follows the AttachTag mover.
[[nodiscard]] inline ambient::Emitter PlatformEmitter(const PlatformParticles& particles,
                                                       const std::array<float, 3>& offset) {
    ambient::Emitter e;
    e.enabled = particles.emitting && !particles.hidden;
    e.actor_reference = particles.actor_reference;
    for (unsigned axis = 0; axis < 3; ++axis) e.position[axis] = particles.origin[axis] + offset[axis];
    e.source_right = {1, 0, 0};
    e.source_up = {0, 0, 1};
    e.direction = {0, 1, 0};
    e.source_width_m = particles.source_uu[0] * .02F;
    e.source_depth_m = particles.source_uu[1] * .02F;
    e.source_height_m = particles.source_uu[2] * .02F;
    e.speed_mps = kLumosPlatform.speed_uu * .02F;
    e.lifetime = kLumosPlatform.lifetime_s;
    e.lifetime_range = kLumosPlatform.lifetime_range_s;
    e.size_m = kLumosPlatform.size_uu * .02F * 4;  // CandleF sprite core is a quarter of its frame
    e.size_end_scale = std::min(8.0F, kLumosPlatform.end_scale * .1F);
    e.size_end_range = std::min(2.0F, kLumosPlatform.end_scale_range * .1F);
    e.rate = particles.rate;
    e.rate_range = particles.rate_range;
    e.alpha_start = .85F;
    e.color_start = particles.color_start;
    e.color_end = particles.color_end;
    e.phase = float(particles.actor_reference & 255) * .057F;
    return e;
}

}  // namespace hpvr::quest::lumos
