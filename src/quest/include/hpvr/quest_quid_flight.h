#pragma once

// BroomHarry Quidditch flight (behaviour summary of HarryPotter.BroomHarry
// PlayerWalking/Pursue), plus the VR adaptation.
//
// Retail model: Harry always flies forward along his rotation. Yaw turns at
// fRotationRateYaw (20000 rotation units/s) times the yaw control; pitch
// turns at RotationRate.Pitch (24000 u/s), is clamped to PitchLimitUp/Down
// (60 deg) and returns to level when there is no pitch input. Boost (or the
// referee's aux boost) selects AirSpeedBoost (800 uu/s) unless braking. A hard
// turn (|yaw control| > 0.2) or the brake ramps Deceleration up to half of
// AirSpeedNormal over 2.5 s; otherwise it decays (fast above 40 %). Wall hits
// cost int(WallDamage * speed / AirSpeedNormal) and are ignored for flat
// ceilings. Damage only applies in free flight.
//
// VR adaptation: ControlsFromAim maps a pointing direction (dominant wand
// controller, or the head as a comfort option) to the same yaw/pitch controls,
// so turning feels like the original but steering follows the hand. The
// retail yaw wall-slide (camera yank) is replaced by pushing out of blockers
// along the contact normal (ResolveBlockers); the caller adds a haptic bump.

#include "hpvr/quest_quid_types.h"

#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace hpvr::quest::quidditch {

struct BroomConfig {
    float air_speed_normal = 400;   // uu/s (baseHarry/BroomHarry)
    float air_speed_boost = 800;    // uu/s
    float pitch_limit_up_degrees = 60;
    float pitch_limit_down_degrees = 60;
    float pitch_rate_units = 24000; // RotationRate.Pitch
    float yaw_rate_units = 20000;   // fRotationRateYaw
    float pursue_yaw_rate_units = 50000; // RotationRate.Yaw while auto-steering
    float wall_damage = 1;
    float max_delta_seconds = .05F;
};

struct BroomInput {
    float yaw_control = 0;   // +1 turns right (Unreal yaw increases clockwise seen from above)
    float pitch_control = 0; // +1 climbs
    bool boost = false;
    bool brake = false;
    bool aux_boost = false;  // referee-forced boost (PM_Hoops only in retail)
};

struct BroomState {
    float yaw = 0;   // radians
    float pitch = 0; // radians
    float deceleration = 0;
    float air_speed = 0;
    Vec3 velocity{};
};

[[nodiscard]] inline Vec3 BroomForward(const BroomState& state) { return DirectionFromYawPitch(state.yaw, state.pitch); }

// GameIntro3 hand-off: AirSpeed 10 and Deceleration = normal - 10 so Harry
// eases into free flight after the scripted lift-off.
inline void BeginFreeFlight(BroomState& state, const BroomConfig& config, float start_speed = 10) {
    state.air_speed = start_speed;
    state.deceleration = std::max(0.0F, config.air_speed_normal - start_speed);
    state.velocity = Scale(BroomForward(state), start_speed);
}

// Advances rotation and speed; returns the displacement in uu.
inline Vec3 AdvanceBroom(BroomState& state, const BroomInput& input, const BroomConfig& config, float delta_seconds) {
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0) return {};
    const float dt = std::min(delta_seconds, config.max_delta_seconds);
    const float yaw_control = std::isfinite(input.yaw_control) ? std::clamp(input.yaw_control, -1.0F, 1.0F) : 0.0F;
    float pitch_control = std::isfinite(input.pitch_control) ? std::clamp(input.pitch_control, -1.0F, 1.0F) : 0.0F;
    const float pitch_rate = RotationUnitsToRadians(config.pitch_rate_units);
    const float limit_up = config.pitch_limit_up_degrees * kPi / 180.0F;
    const float limit_down = config.pitch_limit_down_degrees * kPi / 180.0F;
    if (std::abs(pitch_control) < .0005F && pitch_rate > 0) {
        // Return to level no faster than the commanded rate.
        pitch_control = std::clamp(-state.pitch / (pitch_rate * dt), -1.0F, 1.0F);
    }
    state.pitch = std::clamp(state.pitch + pitch_rate * dt * pitch_control, -limit_down, limit_up);
    state.yaw = WrapAngle(state.yaw + RotationUnitsToRadians(config.yaw_rate_units) * dt * yaw_control);

    const float normal = config.air_speed_normal;
    if ((input.boost || input.aux_boost) && !input.brake) {
        state.air_speed = config.air_speed_boost;
    } else {
        constexpr float kDecelRate = 2.5F, kHighDecelRate = .2F;
        if (std::abs(yaw_control) > .2F || input.brake) {
            if (state.deceleration < normal / 2) state.deceleration += (normal / 2) / kDecelRate * dt;
        } else if (state.deceleration > 0) {
            state.deceleration -= (normal / 2) / (state.deceleration > .4F * normal ? kHighDecelRate : kDecelRate) * dt;
            state.deceleration = std::max(0.0F, state.deceleration);
        }
        state.air_speed = normal - state.deceleration;
    }
    state.velocity = Scale(BroomForward(state), state.air_speed);
    return Scale(state.velocity, dt);
}

// VR steering: proportional controls toward an aim direction. Full
// deflection at `full_deflection_degrees` of error.
[[nodiscard]] inline BroomInput ControlsFromAim(const BroomState& state, const Vec3& aim,
                                                float full_deflection_degrees = 30) {
    BroomInput input;
    if (!Finite(aim) || Length(aim) < 1.0e-5F || !(full_deflection_degrees > 0)) return input;
    const float full = full_deflection_degrees * kPi / 180.0F;
    input.yaw_control = std::clamp(WrapAngle(YawOf(aim) - state.yaw) / full, -1.0F, 1.0F);
    const float pitch_error = PitchOf(aim) - state.pitch;
    // Inside 1 deg the retail auto-level takes over.
    input.pitch_control = std::abs(pitch_error) < kPi / 180.0F ? 0.0F : std::clamp(pitch_error / full, -1.0F, 1.0F);
    return input;
}

// The direction to steer at. The stick beyond its dead zone sets the flight angle in place of the hand's,
// as in the flying lessons; steering by look alone stays level.
[[nodiscard]] inline Vec3 SteerDirection(const Vec3& aim, bool level, float climb_stick, float full_stick_degrees) {
    constexpr float kDeadZone = .2F;
    const float stick = std::isfinite(climb_stick) ? std::clamp(climb_stick, -1.0F, 1.0F) : 0.0F;
    if (!Finite(aim) || Length(aim) < 1.0e-5F || (!level && std::abs(stick) <= kDeadZone)) return aim;
    const float push = std::abs(stick) <= kDeadZone ? 0.0F : (std::abs(stick) - kDeadZone) / (1 - kDeadZone);
    return DirectionFromYawPitch(YawOf(aim), std::copysign(push, stick) * full_stick_degrees * kPi / 180.0F);
}

// BroomHarry.Pursue (GameCatch autopilot): steer at the snitch; speed is the
// snitch's speed x1.0 inside 150 uu, x1.25 inside 300 uu, else x1.9.
[[nodiscard]] inline float PursueSpeed(float distance, float target_speed) {
    const float factor = distance < 150 ? 1.0F : distance < 300 ? 1.25F : 1.9F;
    return std::max(0.0F, target_speed) * factor;
}

inline Vec3 AdvancePursue(BroomState& state, const Vec3& position, const Vec3& target, float target_speed,
                          const BroomConfig& config, float delta_seconds) {
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0 || !Finite(target) || !Finite(position)) return {};
    const float dt = std::min(delta_seconds, config.max_delta_seconds);
    const Vec3 to = Sub(target, position);
    const float yaw_step = RotationUnitsToRadians(config.pursue_yaw_rate_units) * dt;
    const float pitch_step = RotationUnitsToRadians(config.pitch_rate_units) * dt;
    state.yaw = WrapAngle(state.yaw + std::clamp(WrapAngle(YawOf(to) - state.yaw), -yaw_step, yaw_step));
    state.pitch += std::clamp(PitchOf(to) - state.pitch, -pitch_step, pitch_step);
    state.air_speed = PursueSpeed(Length(to), target_speed);
    state.deceleration = 0;
    state.velocity = Scale(BroomForward(state), state.air_speed);
    return Scale(state.velocity, dt);
}

[[nodiscard]] inline int WallHitDamage(float speed, const Vec3& hit_normal, const BroomConfig& config) {
    if (hit_normal[2] < -.9999F || !(config.air_speed_normal > 0) || !std::isfinite(speed)) return 0;
    return static_cast<int>(config.wall_damage * speed / config.air_speed_normal);
}

// baseHarry lifePotions health.
struct BroomHealth {
    float life = 50;
    float maximum = 50;
    bool dying = false;
    // Returns true when this hit started the dying sequence (BroomDying).
    bool TakeDamage(float amount, bool in_free_flight) {
        if (dying || !in_free_flight || !(amount > 0) || !std::isfinite(amount)) return false;
        life = std::max(0.0F, life - amount);
        if (life <= 0) { dying = true; return true; }
        return false;
    }
};

// Engine.BlockAll / BlockPlayer cylinders. CollideType 1 (CT_OrientedCylinder)
// makes the cylinder axis follow the actor rotation, which turns the six
// hoop BlockPlayers (pitch 16288) into vertical discs.
struct CylinderBlocker {
    std::int32_t actor_reference = 0;
    Vec3 center{};
    Vec3 axis{0, 0, 1};
    float radius = 0;
    float half_height = 0;
    bool blocks_player = true;
    // CollideType 2 = CT_Box. Half extents are CollisionRadius
    // (local X), CollisionWidth (local Y) and CollisionHeight (local Z),
    // oriented by the actor Rotation. Every quidditch BlockAll is a box: the
    // stand walls (1536 x 16 x 1280), end walls, the ceiling slab and the
    // 18 rolled "banked blockalls" (768 x 384..512 x 32). The rotation is
    // inferred from the authored rolls/yaws, not verified at runtime.
    bool box = false;
    float half_width = 0;
    Vec3 box_x{1, 0, 0}, box_y{0, 1, 0}; // box_z is `axis`
};

// Unreal FRotator (pitch, yaw, roll) -> local axes (GetAxes).
[[nodiscard]] inline std::array<Vec3, 3> RotatorAxes(const std::array<std::int32_t, 3>& rotation_units) {
    const float p = RotationUnitsToRadians(static_cast<float>(rotation_units[0]));
    const float y = RotationUnitsToRadians(static_cast<float>(rotation_units[1]));
    const float r = RotationUnitsToRadians(static_cast<float>(rotation_units[2]));
    const float sp = std::sin(p), cp = std::cos(p), sy = std::sin(y), cy = std::cos(y), sr = std::sin(r), cr = std::cos(r);
    return {Vec3{cp * cy, cp * sy, sp},
            Vec3{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp},
            Vec3{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp}};
}

[[nodiscard]] inline Vec3 OrientedAxis(const std::array<std::int32_t, 3>& rotation_units) {
    // Unreal rotator (pitch, yaw, roll): the local z axis after pitch then yaw.
    const float pitch = RotationUnitsToRadians(static_cast<float>(rotation_units[0]));
    const float yaw = RotationUnitsToRadians(static_cast<float>(rotation_units[1]));
    return {-std::sin(pitch) * std::cos(yaw), -std::sin(pitch) * std::sin(yaw), std::cos(pitch)};
}

// Pushes a sphere of `radius` out of every blocker it overlaps. Returns true
// on contact and the average contact normal through `normal`.
inline bool ResolveBlockers(Vec3& position, float radius, std::span<const CylinderBlocker> blockers,
                            Vec3* normal = nullptr) {
    bool contact = false;
    Vec3 accumulated{};
    for (const auto& blocker : blockers) {
        if (!blocker.blocks_player || !(blocker.radius > 0) || !(blocker.half_height >= 0)) continue;
        if (blocker.box) { // CT_Box
            const Vec3 axes[3] = {Normalize(blocker.box_x, {1, 0, 0}), Normalize(blocker.box_y, {0, 1, 0}),
                                  Normalize(blocker.axis, {0, 0, 1})};
            const float half[3] = {blocker.radius, std::max(0.0F, blocker.half_width), blocker.half_height};
            const Vec3 local = Sub(position, blocker.center);
            float coordinate[3]{}, clamped[3]{};
            bool inside = true;
            for (unsigned i = 0; i < 3; ++i) {
                coordinate[i] = Dot(local, axes[i]);
                clamped[i] = std::clamp(coordinate[i], -half[i], half[i]);
                inside = inside && clamped[i] == coordinate[i];
            }
            Vec3 push{};
            if (inside) {
                unsigned best = 0;
                float depth = half[0] - std::abs(coordinate[0]);
                for (unsigned i = 1; i < 3; ++i)
                    if (half[i] - std::abs(coordinate[i]) < depth) { depth = half[i] - std::abs(coordinate[i]); best = i; }
                push = Scale(axes[best], (coordinate[best] >= 0 ? 1.0F : -1.0F) * (depth + radius));
            } else {
                Vec3 closest = blocker.center;
                for (unsigned i = 0; i < 3; ++i) closest = Add(closest, Scale(axes[i], clamped[i]));
                const Vec3 away = Sub(position, closest);
                const float distance = Length(away);
                if (distance >= radius || distance < 1.0e-6F) continue;
                push = Scale(away, (radius - distance) / distance);
            }
            position = Add(position, push);
            accumulated = Add(accumulated, Normalize(push));
            contact = true;
            continue;
        }
        const Vec3 axis = Normalize(blocker.axis, {0, 0, 1});
        const Vec3 local = Sub(position, blocker.center);
        const float along = Dot(local, axis);
        const Vec3 radial = Sub(local, Scale(axis, along));
        const float radial_length = Length(radial);
        const float axial_depth = blocker.half_height + radius - std::abs(along);
        const float radial_depth = blocker.radius + radius - radial_length;
        if (axial_depth <= 0 || radial_depth <= 0) continue;
        Vec3 push{};
        if (axial_depth < radial_depth || radial_length < 1.0e-4F) {
            push = Scale(axis, along >= 0 ? axial_depth : -axial_depth);
        } else {
            push = Scale(radial, radial_depth / radial_length);
        }
        position = Add(position, push);
        accumulated = Add(accumulated, Normalize(push));
        contact = true;
    }
    if (normal) *normal = contact ? Normalize(accumulated, {0, 0, 1}) : Vec3{};
    return contact;
}

} // namespace hpvr::quest::quidditch
