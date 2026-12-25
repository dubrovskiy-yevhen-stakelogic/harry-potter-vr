#pragma once

// Tut1.Tut1Gnome full behaviour with the hide and bean-steal phases that the
// map-3/5 controller (quest_gnome.h) leaves out. Unreal units (see
// quest_creature_common.h); motion is planar (X/Y), the caller grounds Z.
//
// waitforTrigger (breath, faces Harry) -> Trigger -> hide: run to the
// `safespot` HPoint, 'look' toward where Harry stood, 1 s -> waitforAttack:
// sidestep jitter, watch `lookSpot` (or its start position); on sight
// spoth, wait fAttackDelayTime, still seen -> (1 in 3 'tauntjump') pant ->
// attackHarry: 'runattack' then 'runattackbite', chases Harry at GroundSpeed
// while recording its path every 1/8 s (160 samples max), chases the last
// seen spot when Harry hides. Bump: iDamageCaused damage, steals up to 3 of
// Harry's beans (dropped as pickups) -> PickupBeans: taunt-faces Harry 1 s,
// chases beans within 150 uu for 3 s or 'tauntass' once -> findhide: walks its
// recorded path backwards (1 s per sample timeout resumes the attack) ->
// hide -> waitforAttack ...
// Flipendo in any state but knockback/stunned: 'knockback'. At 0 strength
// (one hit with the class default startstrength 1) stunned: no collision,
// Event fires immediately, 'downdizzy', dazed again whenever Harry comes
// within 200 uu, 'downbreath'. With more strength it gets up, runs scared
// for 1 s, runs back home and waits again.
//
// Deviation: a missing safespot hides in place; the original runs to the world origin
// (uninitialised hidespot).

#include "hpvr/quest_creature_common.h"

namespace hpvr::quest::creature_sys {

struct GnomeHideConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    std::string tag, event;
    bool has_safespot = false, has_lookspot = false;
    Vec3 safespot{}, lookspot{};
    float ground_speed = 150, start_strength = 1, attack_delay = 0, serpentine = 1;
    unsigned damage = 2;
    float collision_radius = 20, collision_height = 20;
};

enum class GnomeHidePhase : std::uint8_t {
    WaitForTrigger, Hide, HideLook, WaitIntro, Watch, SpotDelay, TauntJump, AttackIntro, Attack,
    PickupBeans, Taunt, FindHide, Knockback, GetUp, RunScared, RunBack, Stunned, StunnedDizzy
};

struct GnomeHide {
    GnomeHideConfig config;
    GnomeHidePhase phase = GnomeHidePhase::WaitForTrigger;
    Vec3 position{}, home{}, look_at{}, harry_at{}, jitter{};
    float yaw = 0, phase_time = 0, aux_time = 0, follow_time = 0, strength = 1;
    float taunt_time = 0, pickup_time = 0, point_time = 0, watch_time = 0;
    std::vector<Vec3> trace;
    int trace_index = 0;
    bool can_taunt = false, bump_enabled = false, saw_harry = false, event_sent = false;
    Rng rng;
};

class GnomeHideField {
public:
    void Clear() { gnomes_.clear(); }
    void SetClips(ClipTable clips) { clips_ = std::move(clips); }
    void Add(const GnomeHideConfig& config) {
        GnomeHide g;
        g.config = config;
        g.position = g.home = config.position;
        g.look_at = config.has_lookspot ? config.lookspot : config.position;
        g.strength = config.start_strength;
        g.rng = Rng(0x6A0E5U ^ static_cast<std::uint32_t>(config.actor) * 2246822519U);
        gnomes_.push_back(std::move(g));
    }
    [[nodiscard]] bool Owns(std::int32_t actor) const {
        return std::ranges::any_of(gnomes_, [actor](const auto& g) { return g.config.actor == actor; });
    }

    bool Trigger(std::string_view tag, const Context& context) {
        bool any = false;
        for (auto& g : gnomes_)
            if (!tag.empty() && g.config.tag == tag) { TriggerOne(g, context); any = true; }
        return any;
    }
    bool TriggerActor(std::int32_t actor, const Context& context) {
        for (auto& g : gnomes_)
            if (g.config.actor == actor) { TriggerOne(g, context); return true; }
        return false;
    }

    bool ApplySpell(std::int32_t actor, Spell spell, std::vector<Effect>& out) {
        for (auto& g : gnomes_) {
            if (g.config.actor != actor) continue;
            if (spell != Spell::Flipendo || Down(g.phase)) return true;
            g.strength -= 1;
            g.bump_enabled = false;
            static constexpr std::array<std::string_view, 5> fall{
                "HPSounds.gnome_sfx.fall1", "HPSounds.gnome_sfx.fall2", "HPSounds.gnome_sfx.fall3",
                "HPSounds.gnome_sfx.fall4", "HPSounds.gnome_sfx.fall5"};
            PushSound(out, actor, fall[static_cast<std::size_t>(g.rng.Rand(5))], g.position);
            Enter(g, GnomeHidePhase::Knockback);
            return true;
        }
        return false;
    }

    void Advance(float seconds, const Context& context, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        for (auto& g : gnomes_) AdvanceOne(g, seconds, context, out);
    }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& g : gnomes_) {
            Pose pose;
            pose.actor = g.config.actor;
            pose.position = g.position;
            pose.yaw = g.yaw;
            pose.collides = pose.targetable = !Stunned(g.phase);
            pose.clip = Clip(g.phase);
            pose.loop = !(g.phase == GnomeHidePhase::AttackIntro || g.phase == GnomeHidePhase::TauntJump ||
                          g.phase == GnomeHidePhase::Taunt || g.phase == GnomeHidePhase::Knockback ||
                          g.phase == GnomeHidePhase::GetUp || g.phase == GnomeHidePhase::StunnedDizzy);
            out.push_back(std::move(pose));
        }
    }

    // Checkpoint restore of a defeated gnome: seated, no repeated Event.
    bool RestoreDefeated(std::int32_t actor) {
        for (auto& g : gnomes_)
            if (g.config.actor == actor) { g.event_sent = true; g.strength = 0; Enter(g, GnomeHidePhase::Stunned); return true; }
        return false;
    }

    [[nodiscard]] const std::vector<GnomeHide>& gnomes() const { return gnomes_; }
    [[nodiscard]] std::vector<GnomeHide>& mutable_gnomes() { return gnomes_; }
    [[nodiscard]] static const char* Clip(GnomeHidePhase phase) {
        switch (phase) {
            case GnomeHidePhase::WaitForTrigger: return "breath";
            case GnomeHidePhase::Hide: case GnomeHidePhase::PickupBeans: case GnomeHidePhase::FindHide:
            case GnomeHidePhase::RunBack: return "runnormal";
            case GnomeHidePhase::HideLook: return "look";
            case GnomeHidePhase::WaitIntro: case GnomeHidePhase::Watch: case GnomeHidePhase::SpotDelay: return "sidestep";
            case GnomeHidePhase::TauntJump: return "tauntjump";
            case GnomeHidePhase::AttackIntro: return "runattack";
            case GnomeHidePhase::Attack: return "runattackbite";
            case GnomeHidePhase::Taunt: return "tauntass";
            case GnomeHidePhase::Knockback: return "knockback";
            case GnomeHidePhase::GetUp: return "getup";
            case GnomeHidePhase::RunScared: return "runscared";
            case GnomeHidePhase::Stunned: return "downbreath";
            case GnomeHidePhase::StunnedDizzy: return "downdizzy";
        }
        return "breath";
    }

private:
    // waitforTrigger.Trigger -> hide; waitforAttack.Trigger -> attackHarry.
    void TriggerOne(GnomeHide& g, const Context& context) {
        if (g.phase == GnomeHidePhase::WaitForTrigger) StartHide(g, context);
        else if (Watching(g.phase)) StartAttack(g, true);
    }
    static bool Watching(GnomeHidePhase p) {
        return p == GnomeHidePhase::WaitIntro || p == GnomeHidePhase::Watch || p == GnomeHidePhase::SpotDelay ||
               p == GnomeHidePhase::TauntJump;
    }
    static bool Stunned(GnomeHidePhase p) { return p == GnomeHidePhase::Stunned || p == GnomeHidePhase::StunnedDizzy; }
    static bool Down(GnomeHidePhase p) { return p == GnomeHidePhase::Knockback || p == GnomeHidePhase::GetUp ||
                                                p == GnomeHidePhase::RunScared || Stunned(p); }
    static void Enter(GnomeHide& g, GnomeHidePhase phase) { g.phase = phase; g.phase_time = 0; g.aux_time = 0; }
    bool Move(GnomeHide& g, const Vec3& target, float seconds) {
        Vec3 flat = target;
        flat[2] = g.position[2];
        if (Length2d(Sub(flat, g.position)) > 1e-3F) g.yaw = YawTowards(g.position, flat);
        return StepTowards(g.position, flat, g.config.ground_speed * seconds);
    }
    void StartHide(GnomeHide& g, const Context& context) {
        g.trace_index = 0;
        g.trace.clear();
        g.follow_time = 0;
        g.home = context.harry;   // hide stores where Harry stood
        g.bump_enabled = false;
        Enter(g, GnomeHidePhase::Hide);
    }
    void StartAttack(GnomeHide& g, bool reset_trace) {
        if (reset_trace) { g.trace_index = 0; g.trace.clear(); }
        g.follow_time = 0;
        g.bump_enabled = true;
        g.saw_harry = false;
        Enter(g, GnomeHidePhase::AttackIntro);
    }
    void HideOrFind(GnomeHide& g, const Context& context) {
        if (g.trace_index < 0 || g.trace.empty()) { StartHide(g, context); return; }
        g.point_time = 0;
        g.trace_index = std::min<int>(g.trace_index, static_cast<int>(g.trace.size())) - 1;
        if (g.trace_index < 0) { StartHide(g, context); return; }
        Enter(g, GnomeHidePhase::FindHide);
    }
    void Chase(GnomeHide& g, float seconds, const Context& context, std::vector<Effect>& out) {
        g.follow_time += seconds;
        if (g.follow_time - static_cast<float>(g.trace_index) / 8.0F > 0.125F) {
            if (g.trace_index < 160) {
                g.trace.resize(static_cast<std::size_t>(g.trace_index) + 1);
                g.trace[static_cast<std::size_t>(g.trace_index)] = g.position;
                ++g.trace_index;
            } else {
                HideOrFind(g, context);
                return;
            }
        }
        const bool sees = SeesHarry(context, g.position, g.config.actor);
        if (sees) {
            if (!g.saw_harry) {
                static constexpr std::array<std::string_view, 4> spot{
                    "HPSounds.gnome_sfx.spoth1", "HPSounds.gnome_sfx.spoth2", "HPSounds.gnome_sfx.spoth3",
                    "HPSounds.gnome_sfx.spoth4"};
                PushSound(out, g.config.actor, spot[static_cast<std::size_t>(g.rng.Rand(4))], g.position);
            }
            g.harry_at = context.harry;
        }
        g.saw_harry = sees;
        (void)Move(g, g.harry_at, seconds);
        if (g.bump_enabled && CylindersTouch(g.position, g.config.collision_radius, g.config.collision_height,
                                             context.harry, context.harry_radius, context.harry_height)) {
            Bump(g, context, out);
            return;
        }
        if (g.phase == GnomeHidePhase::Attack && !sees && Length2d(Sub(g.position, g.harry_at)) < 1.0F)
            HideOrFind(g, context);
    }
    void Bump(GnomeHide& g, const Context& context, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 6> hit{
            "HPSounds.gnome_sfx.hit1", "HPSounds.gnome_sfx.hit2", "", "HPSounds.gnome_sfx.hit4",
            "HPSounds.gnome_sfx.hit5", "HPSounds.gnome_sfx.hit6"};
        const auto& h = hit[static_cast<std::size_t>(g.rng.Rand(6))];
        if (!h.empty()) PushSound(out, g.config.actor, h, g.position);
        if (!context.cutscene) out.push_back({EffectKind::DamageHarry, g.config.actor, static_cast<float>(g.config.damage), "exploded", g.position});
        const unsigned stolen = std::min(3U, context.harry_beans);
        if (stolen > 0) {
            out.push_back({EffectKind::StealBeans, g.config.actor, static_cast<float>(stolen), "", context.harry});
            out.push_back({EffectKind::SpawnBeans, g.config.actor, static_cast<float>(stolen), "", context.harry});
        }
        g.bump_enabled = false;
        static constexpr std::array<std::string_view, 4> laugh{
            "HPSounds.gnome_sfx.laugh1", "HPSounds.gnome_sfx.laugh2", "HPSounds.gnome_sfx.laugh3",
            "HPSounds.gnome_sfx.laugh5"};
        PushSound(out, g.config.actor, laugh[static_cast<std::size_t>(g.rng.Rand(4))], g.position);
        g.taunt_time = 1;
        g.pickup_time = 3;
        g.can_taunt = false;
        Enter(g, GnomeHidePhase::PickupBeans);
    }
    void AdvanceOne(GnomeHide& g, float seconds, const Context& context, std::vector<Effect>& out) {
        const auto& c = g.config;
        g.phase_time += seconds;
        switch (g.phase) {
            case GnomeHidePhase::WaitForTrigger:
                g.aux_time += seconds;
                if (g.aux_time >= 0.4F) { g.aux_time = 0; g.yaw = YawTowards(g.position, context.harry); }
                break;
            case GnomeHidePhase::Hide: {
                const Vec3 spot = c.has_safespot ? c.safespot : c.position;
                if (Move(g, spot, seconds) || Length2d(Sub(g.position, spot)) < 100.0F) {
                    if (Length2d(Sub(g.position, spot)) < 100.0F) {
                        g.yaw = YawTowards(g.position, g.home);
                        Enter(g, GnomeHidePhase::HideLook);
                    }
                }
                break;
            }
            case GnomeHidePhase::HideLook:
                if (g.phase_time >= 1.0F) {
                    g.yaw = YawTowards(g.position, g.home);
                    Enter(g, GnomeHidePhase::WaitIntro);
                }
                break;
            case GnomeHidePhase::WaitIntro: case GnomeHidePhase::Watch: case GnomeHidePhase::SpotDelay: {
                // waitforAttack.Tick: drift along a fresh random vector each second.
                g.aux_time += seconds;
                if (g.aux_time > 1.0F) {
                    g.aux_time = 0;
                    const float a = g.rng.FRand() * kTau;
                    g.jitter = {4.0F * std::cos(a), 4.0F * std::sin(a), 0};
                }
                g.position = Plus(g.position, Scale(g.jitter, seconds));
                if (g.phase == GnomeHidePhase::WaitIntro) {
                    if (g.phase_time >= 0.5F) { Enter(g, GnomeHidePhase::Watch); g.watch_time = 0; }
                    break;
                }
                g.yaw = YawTowards(g.position, g.look_at);
                if (g.phase == GnomeHidePhase::Watch) {
                    g.watch_time -= seconds;
                    if (g.watch_time <= 0) {
                        g.watch_time = 0.8F;   // look, then sleep(0.8)
                        if (SeesHarry(context, g.position, c.actor) && !context.cutscene) {
                            static constexpr std::array<std::string_view, 4> spot{
                                "HPSounds.gnome_sfx.spoth1", "HPSounds.gnome_sfx.spoth2", "HPSounds.gnome_sfx.spoth3",
                                "HPSounds.gnome_sfx.spoth4"};
                            // waitforAttack plays spoth on SLOT_Misc (the chase uses SLOT_Talk).
                            PushSlotSound(out, c.actor, spot[static_cast<std::size_t>(g.rng.Rand(4))], g.position, 1);
                            Enter(g, GnomeHidePhase::SpotDelay);
                        }
                    }
                } else if (g.phase_time >= c.attack_delay) {
                    if (!SeesHarry(context, g.position, c.actor)) { Enter(g, GnomeHidePhase::Watch); g.watch_time = 0.8F; break; }
                    if (g.rng.Rand(3) == 0) {
                        static constexpr std::array<std::string_view, 3> jump{
                            "HPSounds.gnome_sfx.jump1", "HPSounds.gnome_sfx.jump2", "HPSounds.gnome_sfx.jump3"};
                        PushSound(out, c.actor, jump[static_cast<std::size_t>(g.rng.Rand(3))], g.position);
                        Enter(g, GnomeHidePhase::TauntJump);
                    } else {
                        Pant(g, out);
                        StartAttack(g, true);
                    }
                }
                break;
            }
            case GnomeHidePhase::TauntJump:
                if (g.phase_time >= clips_.Get("tauntjump")) { Pant(g, out); StartAttack(g, true); }
                break;
            case GnomeHidePhase::AttackIntro:
                Chase(g, seconds, context, out);
                if (g.phase == GnomeHidePhase::AttackIntro && g.phase_time >= clips_.Get("runattack")) g.phase = GnomeHidePhase::Attack;
                break;
            case GnomeHidePhase::Attack:
                Chase(g, seconds, context, out);
                break;
            case GnomeHidePhase::PickupBeans: case GnomeHidePhase::Taunt: {
                if (g.taunt_time > 0) {
                    g.taunt_time -= seconds;
                    g.yaw = YawTowards(context.harry, g.position);
                    break;
                }
                if (g.phase == GnomeHidePhase::Taunt) {
                    if (g.phase_time >= clips_.Get("tauntass")) Enter(g, GnomeHidePhase::PickupBeans);
                    else break;
                }
                g.pickup_time -= seconds;
                if (g.pickup_time < 0) { HideOrFind(g, context); break; }
                const Vec3* closest = nullptr;
                float best = 150.0F;
                for (const auto& bean : context.beans) {
                    const float d = Distance(bean, g.position);
                    if (d < best) { best = d; closest = &bean; }
                }
                if (!closest) {
                    if (g.can_taunt) {
                        g.yaw = YawTowards(context.harry, g.position);
                        static constexpr std::array<std::string_view, 4> taunt{
                            "HPSounds.gnome_sfx.taunt1", "HPSounds.gnome_sfx.taunt2", "HPSounds.gnome_sfx.taunt3",
                            "HPSounds.gnome_sfx.taunt4"};
                        PushSound(out, c.actor, taunt[static_cast<std::size_t>(g.rng.Rand(4))], g.position);
                        g.can_taunt = false;
                        const float keep = g.pickup_time;
                        Enter(g, GnomeHidePhase::Taunt);
                        g.pickup_time = keep;
                        break;
                    }
                    HideOrFind(g, context);
                    break;
                }
                g.can_taunt = true;
                (void)Move(g, *closest, seconds);
                break;
            }
            case GnomeHidePhase::FindHide: {
                g.point_time += seconds;
                if (g.point_time > 1.0F) {
                    // gotostate('attackharry','TimeoutAttack') keeps the trace.
                    g.bump_enabled = true;
                    g.follow_time = static_cast<float>(g.trace_index) / 8.0F;
                    Enter(g, GnomeHidePhase::AttackIntro);
                    break;
                }
                float budget = c.ground_speed * seconds;
                while (budget > 0 && g.trace_index >= 0) {
                    const Vec3 target = g.trace[static_cast<std::size_t>(g.trace_index)];
                    const float d = Length2d(Sub(target, g.position));
                    if (d <= budget) {
                        g.position[0] = target[0];
                        g.position[1] = target[1];
                        budget -= d;
                        g.point_time = 0;
                        --g.trace_index;
                    } else {
                        (void)Move(g, target, budget / c.ground_speed);
                        budget = 0;
                    }
                }
                if (g.trace_index < 0) StartHide(g, context);
                break;
            }
            case GnomeHidePhase::Knockback:
                if (g.phase_time >= clips_.Get("knockback")) {
                    if (g.strength <= 0) {
                        Stun(g, out);
                    } else if (g.phase_time >= clips_.Get("knockback") + 1.0F) {
                        Enter(g, GnomeHidePhase::GetUp);
                    }
                }
                break;
            case GnomeHidePhase::GetUp:
                if (g.phase_time >= clips_.Get("getup")) Enter(g, GnomeHidePhase::RunScared);
                break;
            case GnomeHidePhase::RunScared: {
                const Vec3 away = Plus(g.position, Scale(Normal(Sub(g.position, context.harry)), 1000.0F));
                (void)Move(g, away, seconds);
                if (g.phase_time >= 1.0F) Enter(g, GnomeHidePhase::RunBack);
                break;
            }
            case GnomeHidePhase::RunBack:
                (void)Move(g, g.home, seconds);
                if (Length2d(Sub(g.position, g.home)) < 100.0F) Enter(g, GnomeHidePhase::WaitIntro);
                break;
            case GnomeHidePhase::StunnedDizzy:
                if (g.phase_time >= clips_.Get("downdizzy")) Enter(g, GnomeHidePhase::Stunned);
                break;
            case GnomeHidePhase::Stunned:
                if (g.phase_time >= 2.0F) {
                    g.phase_time = 0;
                    if (Distance(g.position, context.harry) < 200.0F) { Dazed(g, out); Enter(g, GnomeHidePhase::StunnedDizzy); }
                }
                break;
        }
    }
    void Pant(GnomeHide& g, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 4> pant{
            "HPSounds.gnome_sfx.pant2", "HPSounds.gnome_sfx.pant4", "HPSounds.gnome_sfx.pant5",
            "HPSounds.gnome_sfx.pant6"};
        PushSound(out, g.config.actor, pant[static_cast<std::size_t>(g.rng.Rand(4))], g.position);
    }
    void Dazed(GnomeHide& g, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 6> dazed{
            "HPSounds.gnome_sfx.dazed1", "HPSounds.gnome_sfx.dazed2", "HPSounds.gnome_sfx.dazed3", "", "", ""};
        const auto& d = dazed[static_cast<std::size_t>(g.rng.Rand(6))];
        if (!d.empty()) PushSound(out, g.config.actor, d, g.position);
    }
    void Stun(GnomeHide& g, std::vector<Effect>& out) {
        if (!g.event_sent) {
            g.event_sent = true;
            if (!g.config.event.empty()) out.push_back({EffectKind::TriggerEvent, g.config.actor, 0, g.config.event, g.position});
            out.push_back({EffectKind::Defeated, g.config.actor, 0, "gnome", g.position});
        }
        Dazed(g, out);
        Enter(g, GnomeHidePhase::StunnedDizzy);
    }

    std::vector<GnomeHide> gnomes_;
    ClipTable clips_;
};

}  // namespace hpvr::quest::creature_sys
