#pragma once

// Hog2.Doxie1 flying pest. Unreal units (see quest_creature_common.h).
//
// startstate -> patrol (bMoveAround, default) or idlehover. Without
// bFollowPatrolPoints the patrol state just hovers in place; a
// TriggerSetBaseCharOnPatrolPath (CreatureDirector::SetOnPatrolPath) puts it on
// a PatrolPoint chain. bAttackOnSight + line of sight, or Trigger(), starts the
// attack: PreMovePrep (optional nAttackDelay hover, 'hover_to_fly') ->
// MoveToScowl (homes on Harry at AirSpeed, swoops inside 128 uu) ->
// SwoopAttacking (dives to Harry's snapshot; bump = nDoxieDamage, doxy_attack3
// on arrival) -> Backoff (returns home) -> MoveToScowl ...
// Flipendo in patrol / PreMovePrep / MoveToScowl / SwoopAttacking costs one
// strength: KnockBack (reverse velocity + 160 uu/s up, 'hover_to_spin',
// ouch or defeated + stunned sounds, 1 s spin), then Backoff, or at 0
// strength KillDoxie (0.25 s flight into the camera, doxy_run_away, removed).
// The idlehover state has no spell handler, so a bMoveAround=False doxie
// ignores Flipendo until it starts attacking. bLookForHarry is declared but
// never read by the original class.

#include "hpvr/quest_creature_common.h"

namespace hpvr::quest::creature_sys {

inline constexpr float kDoxieSwoopRange = 128.0F;

struct DoxieConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    float yaw = 0;
    std::string tag;
    float air_speed = 200, start_strength = 1, damage = 5, attack_delay = 0;
    float collision_radius = 22, collision_height = 22;   // Actor defaults (class sets none)
    float nav_point_radius = 50;                         // fNavPointColRadius (heuristic default)
    float sight_radius = 1000;                           // baseChar SightRadius (CanSee range)
    bool attack_on_sight = false, move_around = true, follow_patrol_points = false;
    std::int32_t first_patrol_point = 0;
    std::string walk_clip = "fly", idle_clip = "hover";
};

enum class DoxiePhase : std::uint8_t {
    Hover, PatrolMove, PatrolPause, PreMoveDelay, PreMoveTakeoff, MoveToScowl,
    SwoopTakeoff, SwoopDive, Backoff, KnockbackSpin, KnockbackHold, Kill, Gone
};

struct Doxie {
    DoxieConfig config;
    DoxiePhase phase = DoxiePhase::Hover;
    Vec3 position{}, velocity{}, home{}, harry_at{};
    float yaw = 0, phase_time = 0, strength = 1, kill_time = 0;
    std::int32_t nav = 0, last_nav = 0;
    float blocked = 0;                     // seconds a wall has refused the flight
    bool bump_enabled = false, defeated_sent = false;
    Rng rng;
};

class DoxieField {
public:
    void Clear() { doxies_.clear(); }
    void SetClips(ClipTable clips) { clips_ = std::move(clips); }
    void SetPatrolPoints(std::vector<PatrolPoint> points) { points_ = std::move(points); }
    void Add(const DoxieConfig& config) {
        Doxie d;
        d.config = config;
        d.position = d.home = config.position;
        d.yaw = config.yaw;
        d.strength = config.start_strength;
        d.rng = Rng(0xD0C1EU ^ static_cast<std::uint32_t>(config.actor) * 3266489917U);
        if (config.move_around && config.follow_patrol_points && config.first_patrol_point) StartPatrol(d, config.first_patrol_point);
        doxies_.push_back(d);
    }
    [[nodiscard]] bool Owns(std::int32_t actor) const {
        return std::ranges::any_of(doxies_, [actor](const auto& d) { return d.config.actor == actor; });
    }

    // Doxie1.Trigger: attack from any live state.
    bool Trigger(std::string_view tag) {
        bool any = false;
        for (auto& d : doxies_) {
            if (tag.empty() || d.config.tag != tag || Dead(d)) continue;
            EnterPreMove(d);
            any = true;
        }
        return any;
    }
    bool TriggerActor(std::int32_t actor) {
        for (auto& d : doxies_) {
            if (d.config.actor != actor) continue;
            if (!Dead(d)) EnterPreMove(d);
            return true;
        }
        return false;
    }
    // TriggerSetBaseCharOnPatrolPath for every doxie whose Tag == `tag`.
    bool SetOnPatrolPath(std::string_view tag, std::int32_t point) {
        bool any = false;
        for (auto& d : doxies_) {
            if (tag.empty() || d.config.tag != tag || Dead(d) || !FindPatrolPoint(points_, point)) continue;
            d.config.follow_patrol_points = true;
            StartPatrol(d, point);
            any = true;
        }
        return any;
    }

    // Actor.SetLocation (CutScene Teleport): only Location changes. The state goes on, and `home`
    // stays at the placement (PostBeginPlay sets it; only KnockBack moves it).
    bool Place(std::int32_t actor, const Vec3& position) {
        for (auto& d : doxies_) {
            if (d.config.actor != actor) continue;
            if (Dead(d)) return false;
            d.position = position;
            d.blocked = 0;
            return true;
        }
        return false;
    }

    bool ApplySpell(std::int32_t actor, Spell spell, std::vector<Effect>& out) {
        for (auto& d : doxies_) {
            if (d.config.actor != actor) continue;
            if (spell == Spell::Flipendo && FlipAccepted(d)) {
                d.strength -= 1;
                d.velocity = Plus(Scale(d.velocity, -1.0F), Vec3{0, 0, 160});
                d.bump_enabled = false;
                Enter(d, DoxiePhase::KnockbackSpin);
                (void)out;
            }
            return true;
        }
        return false;
    }

    void Advance(float seconds, const Context& context, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        for (auto& d : doxies_) AdvanceOne(d, seconds, context, out);
    }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& d : doxies_) {
            Pose pose;
            pose.actor = d.config.actor;
            pose.position = d.position;
            pose.yaw = d.yaw;
            pose.visible = d.phase != DoxiePhase::Gone;
            pose.collides = pose.visible && d.phase != DoxiePhase::Kill;
            pose.targetable = pose.collides;
            switch (d.phase) {
                case DoxiePhase::Hover: case DoxiePhase::PatrolPause: case DoxiePhase::PreMoveDelay:
                case DoxiePhase::Backoff: case DoxiePhase::Gone: pose.clip = d.config.idle_clip; break;
                case DoxiePhase::PatrolMove: pose.clip = d.config.walk_clip; break;
                case DoxiePhase::PreMoveTakeoff: case DoxiePhase::SwoopTakeoff: pose.clip = "hover_to_fly"; pose.loop = false; break;
                case DoxiePhase::MoveToScowl: case DoxiePhase::SwoopDive: case DoxiePhase::Kill: pose.clip = "fly"; break;
                case DoxiePhase::KnockbackSpin: pose.clip = "hover_to_spin"; pose.loop = false; break;
                case DoxiePhase::KnockbackHold: pose.clip = "spin"; break;
            }
            if (d.phase == DoxiePhase::PatrolPause) {
                if (const auto* p = FindPatrolPoint(points_, d.last_nav); p && !p->pause_clip.empty()) pose.clip = p->pause_clip;
            }
            out.push_back(std::move(pose));
        }
    }

    [[nodiscard]] const std::vector<Doxie>& doxies() const { return doxies_; }
    [[nodiscard]] std::vector<Doxie>& mutable_doxies() { return doxies_; }

private:
    static bool Dead(const Doxie& d) { return d.phase == DoxiePhase::Kill || d.phase == DoxiePhase::Gone; }
    bool FlipAccepted(const Doxie& d) const {
        switch (d.phase) {
            case DoxiePhase::Hover: return d.config.move_around;  // patrol yes, idlehover no
            case DoxiePhase::PatrolMove: case DoxiePhase::PatrolPause:
            case DoxiePhase::PreMoveDelay: case DoxiePhase::PreMoveTakeoff:
            case DoxiePhase::MoveToScowl: case DoxiePhase::SwoopTakeoff: case DoxiePhase::SwoopDive: return true;
            default: return false;
        }
    }
    static void Enter(Doxie& d, DoxiePhase phase) { d.phase = phase; d.phase_time = 0; d.blocked = 0; }
    // bCollideWorld: a move that would put the cylinder into a wall slides
    // along the free axes. Returns the share of the asked distance that was flown.
    static float Sweep(Doxie& d, const Vec3& before, const Context& context) {
        const Vec3 move = Sub(d.position, before);
        const float asked = Length(move);
        if (asked < 1e-4F || !context.world_blocked || !*context.world_blocked) return 1;
        const auto open = [&](const Vec3& from, const Vec3& step) {
            const float l = Length(step);
            return l < 1e-4F || !(*context.world_blocked)(from, Plus(from, Scale(step, (l + d.config.collision_radius) / l)));
        };
        if (open(before, move)) return 1;
        d.position = before;
        for (std::size_t a = 0; a < 3; ++a) {
            Vec3 slide{};
            slide[a] = move[a];
            if (open(d.position, slide)) d.position[a] += move[a];
        }
        return Distance(d.position, before) / asked;
    }
    void StartPatrol(Doxie& d, std::int32_t point) {
        d.nav = point;
        d.last_nav = point;
        Enter(d, DoxiePhase::PatrolMove);
    }
    void EnterPreMove(Doxie& d) {
        d.bump_enabled = false;
        Enter(d, d.config.attack_delay > 0 ? DoxiePhase::PreMoveDelay : DoxiePhase::PreMoveTakeoff);
    }
    // MoveTo at AirSpeed; returns true on arrival. Keeps velocity for knockback.
    // MoveTo times out: a flight a wall holds for two seconds ends where it is.
    bool Fly(Doxie& d, const Vec3& target, float seconds, const Context& context, float arrive = 1.0F) {
        const Vec3 before = d.position;
        const Vec3 delta = Sub(target, d.position);
        if (Length(delta) > 1e-3F) d.yaw = YawTowards(d.position, target);
        bool arrived = StepTowards(d.position, target, d.config.air_speed * seconds);
        const float flown = Sweep(d, before, context);
        if (flown < 1) arrived = false;
        d.blocked = flown < 0.25F ? d.blocked + seconds : 0;
        d.velocity = Scale(Sub(d.position, before), 1.0F / seconds);
        if (d.blocked > 2.0F) { d.blocked = 0; return true; }
        if (!arrived && Distance(d.position, target) < arrive) { d.position = target; arrived = true; }
        return arrived;
    }
    bool Bumps(const Doxie& d, const Context& context) const {
        return CylindersTouch(d.position, d.config.collision_radius, d.config.collision_height,
                              context.harry, context.harry_radius, context.harry_height);
    }
    void HitHarry(Doxie& d, const Context& context, std::vector<Effect>& out) {
        d.bump_enabled = false;
        if (!context.cutscene) out.push_back({EffectKind::DamageHarry, d.config.actor, d.config.damage, "exploded", d.position});
        Enter(d, DoxiePhase::Backoff);
    }
    bool SightCheck(Doxie& d, const Context& context) {
        if (!d.config.attack_on_sight || context.cutscene || Distance(d.position, context.harry) > d.config.sight_radius ||
            !SeesHarry(context, d.position, d.config.actor)) return false;
        EnterPreMove(d);
        return true;
    }
    void AdvanceOne(Doxie& d, float seconds, const Context& context, std::vector<Effect>& out) {
        d.phase_time += seconds;
        switch (d.phase) {
            case DoxiePhase::Hover:
                d.velocity = {};
                (void)SightCheck(d, context);
                break;
            case DoxiePhase::PatrolMove: {
                if (SightCheck(d, context)) break;
                const auto* p = FindPatrolPoint(points_, d.nav);
                if (!p) { Enter(d, DoxiePhase::Hover); break; }
                if (Fly(d, p->position, seconds, context, d.config.nav_point_radius)) {
                    if (!p->event_to_send.empty()) out.push_back({EffectKind::TriggerEvent, d.config.actor, 0, p->event_to_send, p->position});
                    const std::int32_t current = d.nav;
                    d.nav = p->next ? p->next : ClosestPatrolPoint(points_, d.position, d.last_nav, current);
                    d.last_nav = current;
                    if (p->pause > 0) Enter(d, DoxiePhase::PatrolPause);
                    else if (!d.nav) Enter(d, DoxiePhase::Hover);
                }
                break;
            }
            case DoxiePhase::PatrolPause: {
                d.velocity = {};
                if (SightCheck(d, context)) break;
                const auto* p = FindPatrolPoint(points_, d.last_nav);
                if (!p || d.phase_time >= p->pause) Enter(d, d.nav ? DoxiePhase::PatrolMove : DoxiePhase::Hover);
                break;
            }
            case DoxiePhase::PreMoveDelay:
                d.velocity = {};
                d.yaw = YawTowards(d.position, context.harry);
                if (d.phase_time >= d.config.attack_delay) Enter(d, DoxiePhase::PreMoveTakeoff);
                break;
            case DoxiePhase::PreMoveTakeoff:
                d.velocity = {};
                if (d.phase_time >= clips_.Get("hover_to_fly")) { d.bump_enabled = true; Enter(d, DoxiePhase::MoveToScowl); }
                break;
            case DoxiePhase::MoveToScowl:
                if (Distance(d.position, context.harry) < kDoxieSwoopRange) {
                    Enter(d, DoxiePhase::SwoopTakeoff);
                    d.harry_at = context.harry;
                    break;
                }
                (void)Fly(d, context.harry, seconds, context);
                // Backoff disables bump and MoveToScowl never re-enables it:
                // only the first approach (from PreMovePrep) can bump.
                if (d.bump_enabled && Bumps(d, context)) HitHarry(d, context, out);
                break;
            case DoxiePhase::SwoopTakeoff:
                d.velocity = {};
                if (d.phase_time >= clips_.Get("hover_to_fly")) { d.bump_enabled = true; Enter(d, DoxiePhase::SwoopDive); }
                break;
            case DoxiePhase::SwoopDive: {
                const bool arrived = Fly(d, d.harry_at, seconds, context);
                if (d.bump_enabled && Bumps(d, context)) { HitHarry(d, context, out); break; }
                if (arrived) {
                    PushSound(out, d.config.actor, "HPSounds.critters2_sfx.doxy_attack3", d.position);
                    d.bump_enabled = false;
                    Enter(d, DoxiePhase::Backoff);
                }
                break;
            }
            case DoxiePhase::Backoff:
                d.bump_enabled = false;
                if (Fly(d, d.home, seconds, context)) Enter(d, DoxiePhase::MoveToScowl);
                break;
            case DoxiePhase::KnockbackSpin:
            case DoxiePhase::KnockbackHold: {
                // PHYS_Flying without acceleration: damp the kick so the doxie
                // drifts instead of flying away forever (approximation).
                const Vec3 before = d.position;
                d.position = Plus(d.position, Scale(d.velocity, seconds));
                (void)Sweep(d, before, context);
                d.velocity = Scale(d.velocity, std::exp(-2.0F * seconds));
                if (d.phase == DoxiePhase::KnockbackSpin && d.phase_time >= clips_.Get("hover_to_spin")) {
                    if (d.strength <= 0) {
                        PushSound(out, d.config.actor, "HPSounds.critters2_sfx.doxy_defeated", d.position);
                    } else {
                        static constexpr std::array<std::string_view, 3> ouch{
                            "HPSounds.critters2_sfx.doxy_ouch3", "HPSounds.critters2_sfx.doxy_ouch1",
                            "HPSounds.critters2_sfx.doxy_ouch2"};
                        PushSound(out, d.config.actor, ouch[static_cast<std::size_t>(d.rng.Rand(3))], d.position);
                    }
                    static constexpr std::array<std::string_view, 3> stunned{
                        "HPSounds.critters2_sfx.doxy_stunned3", "HPSounds.critters2_sfx.doxy_stunned1",
                        "HPSounds.critters2_sfx.doxy_stunned2"};
                    PushSound(out, d.config.actor, stunned[static_cast<std::size_t>(d.rng.Rand(3))], d.position);
                    Enter(d, DoxiePhase::KnockbackHold);
                } else if (d.phase == DoxiePhase::KnockbackHold && d.phase_time >= 1.0F) {
                    d.home = d.position;
                    if (d.strength <= 0) {
                        PushSound(out, d.config.actor, "HPSounds.critters2_sfx.doxy_run_away", d.position);
                        d.kill_time = 0.25F;
                        Enter(d, DoxiePhase::Kill);
                    } else {
                        Enter(d, DoxiePhase::Backoff);
                    }
                }
                break;
            }
            case DoxiePhase::Kill: {
                const float remaining = std::max(seconds, d.kill_time);
                d.position = Plus(d.position, Scale(Sub(context.camera, d.position), std::min(1.0F, seconds / remaining)));
                d.kill_time -= seconds;
                if (d.kill_time <= 0) {
                    Enter(d, DoxiePhase::Gone);
                    if (!d.defeated_sent) {
                        d.defeated_sent = true;
                        out.push_back({EffectKind::Defeated, d.config.actor, 0, "doxie", d.position});
                    }
                }
                break;
            }
            case DoxiePhase::Gone: break;
        }
    }

    std::vector<Doxie> doxies_;
    std::vector<PatrolPoint> points_;
    ClipTable clips_;
};

}  // namespace hpvr::quest::creature_sys
