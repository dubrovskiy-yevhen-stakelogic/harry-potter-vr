#pragma once

// Engine.TriggerLight brightness ramps (Engine.uc TriggerLight): Alpha moves by
// Direction * dt / ChangeTime and stops at 0 or 1. The scene multiplies the
// authored LightBrightness by Brightness(). Header-only and allocation-free.

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace hpvr::quest::trigger_light {

enum class Mode : std::uint8_t { turns_on, turns_off, toggle, control, pound, none };

struct Light {
    std::int32_t actor_reference{};
    Mode mode{Mode::none};
    float change_time{1};
    float remain_on_time{};
    bool initially_on{};
    bool delay_full_on{};
    float alpha{};
    float direction{-1};
    bool ticking{};
    // TriggerPound timer.
    bool timer_enabled{};
    float timer_left{};
    float pound_time{};
};

inline std::string FoldText(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}

inline Mode ParseMode(std::string_view initial_state) {
    const auto state = FoldText(initial_state);
    if (state == "triggerturnson") return Mode::turns_on;
    if (state == "triggerturnsoff") return Mode::turns_off;
    if (state == "triggertoggle") return Mode::toggle;
    if (state == "triggercontrol") return Mode::control;
    if (state == "triggerpound") return Mode::pound;
    return Mode::none;
}

// BeginPlay: Alpha = bInitiallyOn ? 1 : 0, Tick disabled.
inline Light FromActor(const wand::Hp1ActorVisual& actor) {
    Light light;
    light.actor_reference = actor.actor_reference;
    light.mode = ParseMode(actor.initial_state);
    for (const auto& p : actor.serialized_properties) {
        const auto name = FoldText(p.name);
        float number = 0;
        if (p.value.size() == 4) number = std::bit_cast<float>(std::uint32_t(p.value[0]) | (std::uint32_t(p.value[1]) << 8U) |
            (std::uint32_t(p.value[2]) << 16U) | (std::uint32_t(p.value[3]) << 24U));
        if (name == "changetime" && p.value.size() == 4 && std::isfinite(number)) light.change_time = number;
        else if (name == "remainontime" && p.value.size() == 4 && std::isfinite(number)) light.remain_on_time = number;
        else if (name == "binitiallyon" && p.boolean_value_serialized) light.initially_on = p.boolean_value;
        else if (name == "bdelayfullon" && p.boolean_value_serialized) light.delay_full_on = p.boolean_value;
    }
    light.change_time = std::clamp(light.change_time, 0.0F, 3600.0F);
    light.remain_on_time = std::clamp(light.remain_on_time, 0.0F, 3600.0F);
    light.alpha = light.initially_on ? 1.0F : 0.0F;
    light.direction = light.initially_on ? 1.0F : -1.0F;
    return light;
}

inline void Tick(Light& light, float dt) {
    if (!light.ticking || dt <= 0) return;
    // ChangeTime 0 divides by zero in script; treat it as an instant change.
    light.alpha += light.change_time > 0 ? light.direction * dt / light.change_time : light.direction * 1.0e9F;
    if (light.alpha >= 1.0F) { light.alpha = 1.0F; light.ticking = false; }
    else if (light.alpha <= 0.0F) { light.alpha = 0.0F; light.ticking = false; }
}

inline void Trigger(Light& light) {
    switch (light.mode) {
    case Mode::turns_on: light.direction = 1; break;
    case Mode::turns_off: light.direction = -1; break;
    case Mode::toggle: light.direction *= -1; break;
    case Mode::control: light.direction = light.initially_on ? -1.0F : 1.0F; break;
    case Mode::pound:
        light.direction = 1;
        light.pound_time = light.change_time;
        light.timer_left = light.change_time;
        light.timer_enabled = true;
        break;
    case Mode::none: return;
    }
    light.ticking = true;
}

inline void UnTrigger(Light& light) {
    if (light.mode != Mode::control) return;
    light.direction = light.initially_on ? 1.0F : -1.0F;
    light.ticking = true;
}

// Retail order inside one frame: Tick before Timer. Timer reversals do not
// re-enable a Tick that already stopped at a limit.
inline void Advance(Light& light, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    seconds = std::min(seconds, 3600.0F);
    for (int guard = 0; seconds > 0 && guard < 4096; ++guard) {
        const float step = light.timer_enabled ? std::min(seconds, std::max(light.timer_left, 0.0F)) : seconds;
        Tick(light, step);
        seconds -= step;
        if (!light.timer_enabled) { if (step <= 0) break; continue; }
        light.timer_left -= step;
        if (light.timer_left > 0) continue;
        const bool stop = light.pound_time >= light.remain_on_time;
        light.pound_time += light.change_time;
        light.direction *= -1;
        light.timer_left = light.change_time;
        if (stop || light.change_time <= 0) light.timer_enabled = false;
    }
}

[[nodiscard]] inline float Brightness(const Light& light) {
    if (!light.delay_full_on) return std::clamp(light.alpha, 0.0F, 1.0F);
    if ((light.direction > 0 && light.alpha != 1.0F) || light.alpha == 0.0F) return 0;
    return 1;
}

// Settled state after a restored save (see MapEventNode::triggered/parity).
inline void RestoreSettled(Light& light, bool triggered, bool parity) {
    light.ticking = light.timer_enabled = false;
    if (!triggered) return;
    switch (light.mode) {
    case Mode::turns_on: light.alpha = 1; light.direction = 1; break;
    case Mode::turns_off: light.alpha = 0; light.direction = -1; break;
    case Mode::toggle: {
        const bool on = light.initially_on != parity;
        light.alpha = on ? 1.0F : 0.0F;
        light.direction = on ? 1.0F : -1.0F;
        break;
    }
    case Mode::control: light.alpha = light.initially_on ? 0.0F : 1.0F; break;
    case Mode::pound:
    case Mode::none: break;
    }
}

}  // namespace hpvr::quest::trigger_light
