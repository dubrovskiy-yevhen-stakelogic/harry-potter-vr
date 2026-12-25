#pragma once

// Hog2.FireCrab for Lev2_fire1 (FireCrab1, FireCrab2) and later maps.
//
// Retail behaviour (Hog2 FireCrab):
//  - stateAsleep checks every second and wakes within fWakeupDistance (200).
//  - attackHarry turns its back to Harry, then 'throwing' fires one shot, or
//    3-4 shots one time in four. Each shot: 'attack' clip, a spellFire bolt
//    aimed at Harry with 12 degrees of pitch, then 'throwobject2'.
//  - spellFire bolts fall at 250 uu/s^2 and drag toward 100 uu/s; touching
//    Harry costs 5 health.
//  - Flipendo: hits to flip are 1/2/3 by eCrabSize. A non-flipping hit plays
//    attack/throw twice without firing. A flip plays flipover, lies on its
//    back for fTimeSpentOnBack (5 s), then flipback. A hit while flipped
//    restarts the flip and slides the crab away (+400 uu/s, -250 uu/s^2).
//  - ZonePain damage destroys the crab (pushed into lava/water).
// Unrecovered class defaults are estimates in Tuning; positions are Unreal units.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_fire1_census.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::firecrab {

using Vec3 = fire1::census::Vec3;

struct Tuning {
    float wake_distance = 200.0F;                       // fWakeupDistance class default
    float attack_range = 400.0F;                        // fAttackRange class default (Hog2.FireCrab)
    float sight_range = 1200.0F;                        // stands in for PlayerCanSeeMe (estimate)
    std::array<float, 3> attack_delay{2.0F, 1.5F, 1.0F};  // DelayBetweenAttacks[size] class default (Hog2.FireCrab)
    float time_on_back = 5.0F;                          // fTimeSpentOnBack class default
    float attack_clip = 0.5F, throw_clip = 0.5F;        // replaced by real clip lengths when known
    float flip_over_clip = 0.6F, flip_back_clip = 0.6F;
    float bolt_speed = 2000.0F;  // spellFire.Speed class default (HPBase.u); the drag leaves ~200 uu reach, the wake range
    float bolt_gravity = -250.0F;                       // spellFire.Flying.BeginState
    float bolt_terminal = 100.0F;                       // spellFire terminal velocity
    std::uint32_t bolt_damage = 5;                      // spellFire.ProcessTouch
    float bolt_radius = 12.0F;
    float bolt_life = 6.0F;
    float bolt_pitch_degrees = 12.0F;                   // FireCrab.AdjustAim
    float muzzle_height = 30.0F;
    float slide_boost = 400.0F, slide_decel = 250.0F;   // DoFlip
    float player_radius = 20.0F, player_half_height = 42.0F;
};

enum class State : std::uint8_t { asleep, patrol, turning, throwing, hit_by_spell, flipped, destroyed };
enum class FlipPhase : std::uint8_t { over, on_back, back };

struct Crab {
    std::int32_t actor{};
    Vec3 home{}, position{};
    float yaw{};  // radians, Unreal yaw convention (atan2(y, x))
    std::uint8_t size{};  // eCrabSize: 0 small, 1 medium, 2 large
    std::uint32_t hits_to_flip{1}, hits_left{1};
    State state{State::asleep};
    FlipPhase flip{FlipPhase::over};
    float timer{}, fire_timer{}, slide_speed{};
    Vec3 slide_direction{};
    std::uint32_t shots_left{};
    bool shot_fired{};  // within the current shot: the bolt has left
    bool look_for_harry{true};
    [[nodiscard]] bool alive() const { return state != State::destroyed; }
    [[nodiscard]] bool on_back() const { return state == State::flipped; }
};

struct Bolt {
    std::int32_t owner{};
    Vec3 position{}, velocity{};
    float age{};
};

struct WorldSound {
    std::string name;
    Vec3 position{};
};

struct StepResult {
    std::uint32_t damage{};
    std::vector<std::int32_t> destroyed;
    std::vector<WorldSound> sounds;
    std::vector<Vec3> touches;  // bolts that hit Harry (spellFire.ProcessTouch: SmokeExplo_01)
};

struct Probes {
    std::function<std::optional<float>(const Vec3&)> ground;  // floor height below a point
    std::function<bool(const Vec3&, const Vec3&)> line_of_sight;  // default: always visible
    std::function<bool(const Vec3&)> pain_zone;  // true inside a bPainZone
};

class Pack {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, const Tuning& tuning = {});
    [[nodiscard]] bool IsCrab(std::int32_t actor) const;
    [[nodiscard]] bool Targetable(std::int32_t actor) const;
    bool Flipendo(std::int32_t actor, const Vec3& player, std::vector<WorldSound>* sounds = nullptr);
    StepResult Step(float seconds, const Vec3& player, const Probes& probes, bool cinematic = false);
    [[nodiscard]] const std::vector<Crab>& crabs() const { return crabs_; }
    [[nodiscard]] const std::vector<Bolt>& bolts() const { return bolts_; }
    [[nodiscard]] const Crab* Find(std::int32_t actor) const;
    // Animation the renderer should loop for this crab (skfirecrab clips).
    [[nodiscard]] static const char* Clip(const Crab& crab);
    [[nodiscard]] std::string Save() const;
    bool Restore(std::string_view state);
    Tuning& tuning() { return tuning_; }

private:
    void Fire(Crab& crab, const Vec3& player, StepResult& result);
    Tuning tuning_;
    std::vector<Crab> crabs_;
    std::vector<Bolt> bolts_;
    fire1::census::Random random_;
    bool loaded_{};
};

}  // namespace hpvr::quest::firecrab
