#pragma once

// Hog2.FireCrab and the HPBase.spellFire shots it throws. Unreal units (see
// quest_creature_common.h).
//
// Start: baseChar's auto 'patrol' (idle in place) or the editable
// 'stateAsleep' (wakes when Harry is within fWakeupDistance, polled each
// second). In idle/asleep the class Tick fires when Harry is within
// fAttackRange and visible (DelayBetweenAttacks[size] + 1 s cadence).
// After the first attack it wanders (PatrolForHarry: random-walk yaw, 60 uu/s,
// 50 uu tether, re-aims every 4-7 s when it can see Harry).
// Attack: turns its back, throws 1 shot, or 3-4 shots one time in four.
// Flipendo: small 1 / medium 2 / large 3 hits flip it; fewer hits play a
// harmless attack/throw "hit" routine. Flipped: 'flipover', dazed sound,
// 'idleonback' for fTimeSpentOnBack, 'flipback'. Flipendo while flipped
// slides it away from Harry (+400 uu/s, -250 uu/s^2) and restarts the flip.
// Only Flipendo has any effect; ZonePain damage destroys the crab.
//
// spellFire: 2000 uu/s at +12 deg pitch, -250 uu/s^2 gravity, speed decays
// toward a 100 uu/s "terminal velocity", 5 damage on touch, 10 s life.

#include "hpvr/quest_creature_common.h"

namespace hpvr::quest::creature_sys {

enum class CrabSize : std::uint8_t { Small = 0, Medium = 1, Large = 2 };

struct FireCrabConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    std::string tag;
    CrabSize size = CrabSize::Medium;
    std::array<float, 3> ground_speed{60, 80, 100};
    std::array<float, 3> attack_delay{2, 1.5F, 1};
    float attack_range = 400, wakeup_distance = 200, time_on_back = 5, wander_distance = 50;
    bool look_for_harry = true, move_around = true, start_asleep = false;
};

enum class CrabPhase : std::uint8_t {
    Idle, Asleep, Wander, TurnToNewDir, Attack, Throwing, HitBySpell, FlipOver, OnBack, FlipBack, Destroyed
};

struct FireCrab {
    FireCrabConfig config;
    CrabPhase phase = CrabPhase::Idle;
    Vec3 position{}, origin{}, slide_dir{};
    float yaw = 0, move_yaw = 0, rot_vel = 0, phase_time = 0, next_fire = 0, tether_timer = 0, wake_timer = 0;
    float slide_speed = 0;
    int hits_to_flip = 2, shots_left = 0, step = 0;  // step = sub-clip inside a routine
    bool outside_tether = false, shot_released = false;
    Rng rng;
};

struct CrabFire {
    std::int32_t owner = 0;
    Vec3 position{}, velocity{};
    float age = 0;
};

class FireCrabField {
public:
    void Clear() { crabs_.clear(); shots_.clear(); }
    void SetClips(ClipTable clips) { clips_ = std::move(clips); }
    void Add(const FireCrabConfig& config) {
        FireCrab crab;
        crab.config = config;
        crab.position = crab.origin = config.position;
        crab.rng = Rng(0xC4AB5U ^ static_cast<std::uint32_t>(config.actor) * 2654435761U);
        crab.yaw = crab.move_yaw = crab.rng.FRand() * kTau;   // PostBeginPlay random heading
        crab.next_fire = crab.rng.FRand();
        crab.hits_to_flip = HitsToFlip(config.size);
        crab.phase = config.start_asleep ? CrabPhase::Asleep : CrabPhase::Idle;
        crabs_.push_back(crab);
    }
    [[nodiscard]] bool Owns(std::int32_t actor) const {
        return std::ranges::any_of(crabs_, [actor](const auto& c) { return c.config.actor == actor && c.phase != CrabPhase::Destroyed; });
    }
    static int HitsToFlip(CrabSize size) { return static_cast<int>(size) + 1; }

    bool ApplySpell(std::int32_t actor, Spell spell, const Context& context, std::vector<Effect>& out) {
        for (auto& crab : crabs_) {
            if (crab.config.actor != actor || crab.phase == CrabPhase::Destroyed) continue;
            if (spell != Spell::Flipendo) return true;
            static constexpr std::array<std::string_view, 2> hit{
                "HPSounds.firecrab_sfx.Fire_Crab_Hit_01", "HPSounds.firecrab_sfx.Fire_Crab_Hit_02"};
            PushSound(out, crab.config.actor, hit[static_cast<std::size_t>(crab.rng.Rand(2))], crab.position);
            const bool flipped = crab.phase == CrabPhase::FlipOver || crab.phase == CrabPhase::OnBack || crab.phase == CrabPhase::FlipBack;
            if (flipped) {
                Vec3 away = Sub(crab.position, context.harry);
                away[2] = 0;
                crab.slide_dir = Normal(Plus(crab.slide_dir, Normal(away)));
                crab.slide_speed += 400;
                Enter(crab, CrabPhase::FlipOver);
            } else if (--crab.hits_to_flip <= 0) {
                crab.hits_to_flip = HitsToFlip(crab.config.size);
                Enter(crab, CrabPhase::FlipOver);
            } else {
                Enter(crab, CrabPhase::HitBySpell);
            }
            return true;
        }
        return false;
    }
    // ZoneInfo pain damage ('ZonePain') destroys a crab outright.
    bool ZonePain(std::int32_t actor) {
        for (auto& crab : crabs_)
            if (crab.config.actor == actor && crab.phase != CrabPhase::Destroyed) { Enter(crab, CrabPhase::Destroyed); return true; }
        return false;
    }

    void Advance(float seconds, const Context& context, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        for (auto& crab : crabs_) AdvanceOne(crab, seconds, context, out);
        AdvanceShots(seconds, context, out);
    }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& crab : crabs_) {
            Pose pose;
            pose.actor = crab.config.actor;
            pose.position = crab.position;
            pose.yaw = crab.yaw;
            pose.visible = pose.collides = pose.targetable = crab.phase != CrabPhase::Destroyed;
            switch (crab.phase) {
                case CrabPhase::Wander: pose.clip = "Walk"; break;
                case CrabPhase::Throwing: case CrabPhase::HitBySpell:
                    pose.clip = (crab.step % 2) == 0 ? "attack" : "throwobject2"; pose.loop = false; break;
                case CrabPhase::FlipOver: pose.clip = "flipover"; pose.loop = false; break;
                case CrabPhase::OnBack: pose.clip = "idleonback"; break;
                case CrabPhase::FlipBack: pose.clip = "flipback"; pose.loop = false; break;
                default: pose.clip = "breath"; break;
            }
            out.push_back(std::move(pose));
        }
    }

    [[nodiscard]] const std::vector<FireCrab>& crabs() const { return crabs_; }
    [[nodiscard]] std::vector<FireCrab>& mutable_crabs() { return crabs_; }
    [[nodiscard]] const std::vector<CrabFire>& shots() const { return shots_; }

private:
    static void Enter(FireCrab& crab, CrabPhase phase) {
        crab.phase = phase;
        crab.phase_time = 0;
        crab.step = 0;
        crab.shot_released = false;
    }
    float Delay(const FireCrab& crab) const {
        return crab.config.attack_delay[static_cast<std::size_t>(crab.config.size)] + 1.0F;
    }
    void BackToWander(FireCrab& crab, bool reset_fire = true) {
        if (reset_fire) crab.next_fire = Delay(crab);
        crab.move_yaw = crab.yaw;
        Enter(crab, CrabPhase::Wander);
    }
    void StartAttack(FireCrab& crab, std::vector<Effect>& out) {
        PushSound(out, crab.config.actor, "HPSounds.firecrab_sfx.Fire_Crab_SeeHarry", crab.position);
        Enter(crab, CrabPhase::Attack);
    }
    // FireCrab.Tick outside its state overrides (baseChar patrol, stateAsleep).
    void GlobalFire(FireCrab& crab, float seconds, const Context& context, std::vector<Effect>& out) {
        crab.next_fire -= seconds;
        if (crab.next_fire >= 0) return;
        if (Distance(context.harry, crab.position) < crab.config.attack_range && SeesHarry(context, crab.position, crab.config.actor)) {
            crab.next_fire = Delay(crab);
            if (crab.config.look_for_harry && !context.cutscene) StartAttack(crab, out);
        } else {
            crab.next_fire = 2.0F;
        }
    }
    void FaceAway(FireCrab& crab, const Context& context) {
        crab.yaw = YawTowards(context.harry, crab.position);
    }
    void Throw(FireCrab& crab, const Context& context, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 3> blast{
            "HPSounds.firecrab_sfx.Fire_Crab_Blast_07", "HPSounds.firecrab_sfx.Fire_Crab_Blast_08",
            "HPSounds.firecrab_sfx.Fire_Crab_Blast_09"};
        PushSound(out, crab.config.actor, blast[static_cast<std::size_t>(crab.rng.Rand(3))], crab.position);
        PushSound(out, crab.config.actor, "HPSounds.Critters_sfx.firecrab_attack", crab.position);
        // The crab turns 180 deg for the cast: the shot leaves its back,
        // toward Harry, at AdjustAim's fixed 12 deg pitch.
        const float aim_yaw = YawTowards(crab.position, context.harry);
        const float pitch = 12.0F * kTau / 360.0F;
        shots_.push_back({crab.config.actor, Plus(crab.position, Vec3{0, 0, 10}), Scale(YawPitchVector(aim_yaw, pitch), 2000.0F), 0});
    }
    void AdvanceOne(FireCrab& crab, float seconds, const Context& context, std::vector<Effect>& out) {
        crab.phase_time += seconds;
        const auto& c = crab.config;
        switch (crab.phase) {
            case CrabPhase::Destroyed: return;
            case CrabPhase::Idle:
                GlobalFire(crab, seconds, context, out);
                break;
            case CrabPhase::Asleep:
                crab.wake_timer += seconds;
                if (crab.wake_timer >= 1.0F) {
                    crab.wake_timer = 0;
                    if (Distance(context.harry, crab.position) < c.wakeup_distance) { StartAttack(crab, out); break; }
                }
                GlobalFire(crab, seconds, context, out);
                break;
            case CrabPhase::Wander: {
                // Yaw random walk; the original adds fRotVel per frame, this
                // assumes the 30 Hz tick the class was tuned at.
                crab.rot_vel += seconds * 1000.0F * (crab.rng.FRand() * 1.98F - 1.0F);
                crab.rot_vel = std::clamp(crab.rot_vel, -500.0F, 500.0F);
                crab.move_yaw += crab.rot_vel * seconds * 30.0F * kRotationUnitsToRadians;
                crab.yaw = crab.move_yaw;
                if (c.move_around) {
                    const Vec3 next = Plus(crab.position, Scale(Vec3{std::cos(crab.move_yaw), std::sin(crab.move_yaw), 0}, 60.0F * seconds));
                    if (context.world_blocked && *context.world_blocked && (*context.world_blocked)(crab.position, next)) {
                        crab.move_yaw += kTau / 2 + (crab.rng.FRand() * 2 - 1) * kTau * 0.1F;
                        crab.rot_vel = 0;
                        Enter(crab, CrabPhase::TurnToNewDir);
                        break;
                    }
                    crab.position = next;
                }
                crab.tether_timer += seconds;
                if (crab.tether_timer > 0.5F) {
                    crab.tether_timer = 0;
                    static constexpr std::array<std::string_view, 5> idle{
                        "HPSounds.firecrab_sfx.Fire_Crab_Idle_02", "HPSounds.firecrab_sfx.Fire_Crab_Idle_03",
                        "HPSounds.firecrab_sfx.Fire_Crab_Idle_04", "HPSounds.firecrab_sfx.Fire_Crab_Idle_05",
                        "HPSounds.firecrab_sfx.Fire_Crab_Idle_06"};
                    const int pick = crab.rng.Rand(12);
                    if (pick < 5) PushSound(out, c.actor, idle[static_cast<std::size_t>(pick)], crab.position);
                    if (Length2d(Sub(crab.position, crab.origin)) > c.wander_distance) {
                        if (!crab.outside_tether) {
                            crab.outside_tether = true;
                            crab.move_yaw = YawTowards(crab.position, crab.origin);
                            crab.rot_vel = 0;
                            Enter(crab, CrabPhase::TurnToNewDir);
                            break;
                        }
                    } else {
                        crab.outside_tether = false;
                    }
                }
                crab.next_fire -= seconds;
                if (crab.next_fire < 0) {
                    if (SeesHarry(context, crab.position, c.actor)) {
                        crab.next_fire = 4.0F + crab.rng.FRand() * 3.0F;
                        if (c.look_for_harry && !context.cutscene) StartAttack(crab, out);
                    } else {
                        crab.next_fire = 2.0F + crab.rng.FRand() * 2.0F;
                    }
                }
                break;
            }
            case CrabPhase::TurnToNewDir:
                if (crab.phase_time >= 0.5F) { crab.yaw = crab.move_yaw; Enter(crab, CrabPhase::Wander); }
                break;
            case CrabPhase::Attack:
                FaceAway(crab, context);
                if (crab.phase_time >= 0.05F) {
                    Enter(crab, CrabPhase::Throwing);
                    crab.shots_left = crab.rng.Rand(4) == 0 ? 3 + crab.rng.Rand(2) : 1;
                }
                break;
            case CrabPhase::Throwing: {
                FaceAway(crab, context);
                const bool attack_clip = (crab.step % 2) == 0;
                const float length = clips_.Get(attack_clip ? "attack" : "throwobject2");
                if (crab.phase_time < length) break;
                crab.phase_time -= length;
                if (attack_clip) {
                    Throw(crab, context, out);
                    ++crab.step;
                } else {
                    ++crab.step;
                    if (--crab.shots_left <= 0) {
                        // 'throwing' turns back to its heading and keeps the
                        // fire timer that triggered the attack.
                        crab.yaw = crab.move_yaw;
                        BackToWander(crab, false);
                    }
                }
                break;
            }
            case CrabPhase::HitBySpell: {
                const bool attack_clip = (crab.step % 2) == 0;
                const float length = clips_.Get(attack_clip ? "attack" : "throwobject2");
                if (crab.phase_time < length) break;
                crab.phase_time -= length;
                if (++crab.step >= 4) BackToWander(crab);
                break;
            }
            case CrabPhase::FlipOver: case CrabPhase::OnBack: case CrabPhase::FlipBack: {
                if (crab.slide_speed > 0) {
                    // Retail DoFlip.Tick slides with MoveSmooth, which stops at
                    // BSP and blocking actors: a blocked step ends the slide.
                    const Vec3 next = Plus(crab.position, Scale(crab.slide_dir, crab.slide_speed * seconds));
                    if (context.world_blocked && *context.world_blocked && (*context.world_blocked)(crab.position, next)) {
                        crab.slide_speed = 0;
                    } else {
                        crab.position = next;
                        crab.slide_speed = std::max(0.0F, crab.slide_speed - 250.0F * seconds);
                    }
                }
                if (crab.phase == CrabPhase::FlipOver && crab.phase_time >= clips_.Get("flipover")) {
                    static constexpr std::array<std::string_view, 2> dazed{
                        "HPSounds.firecrab_sfx.Fire_Crab_Dazed_01", "HPSounds.firecrab_sfx.Fire_Crab_Dazed_02"};
                    PushSound(out, c.actor, dazed[static_cast<std::size_t>(crab.rng.Rand(2))], crab.position);
                    crab.phase = CrabPhase::OnBack;
                    crab.phase_time = 0;
                } else if (crab.phase == CrabPhase::OnBack && crab.phase_time >= c.time_on_back) {
                    crab.phase = CrabPhase::FlipBack;
                    crab.phase_time = 0;
                } else if (crab.phase == CrabPhase::FlipBack && crab.phase_time >= clips_.Get("flipback")) {
                    BackToWander(crab);
                }
                break;
            }
        }
    }
    void AdvanceShots(float seconds, const Context& context, std::vector<Effect>& out) {
        std::vector<CrabFire> alive;
        alive.reserve(shots_.size());
        for (auto shot : shots_) {
            shot.age += seconds;
            if (shot.age >= 10.0F) continue;
            // spellFire.Flying.Tick: speed relaxes toward 100 uu/s.
            const float speed = Length(shot.velocity);
            if (speed > 1e-3F) {
                const float relaxed = 100.0F + (speed - 100.0F) / (1.0F + 10.0F * seconds);
                shot.velocity = Scale(shot.velocity, relaxed / speed);
            }
            shot.velocity[2] -= 250.0F * seconds;
            const Vec3 next = Plus(shot.position, Scale(shot.velocity, seconds));
            if (context.world_blocked && *context.world_blocked && (*context.world_blocked)(shot.position, next)) continue;
            shot.position = next;
            if (CylindersTouch(shot.position, 5, 5, context.harry, context.harry_radius, context.harry_height)) {
                if (!context.cutscene) out.push_back({EffectKind::DamageHarry, shot.owner, 5, "", shot.position});
                continue;
            }
            alive.push_back(shot);
        }
        shots_ = std::move(alive);
    }

    std::vector<FireCrab> crabs_;
    std::vector<CrabFire> shots_;
    ClipTable clips_;
};

}  // namespace hpvr::quest::creature_sys
