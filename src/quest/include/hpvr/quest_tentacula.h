#pragma once

// Venomous Tentacula (Hog2.VenomousTent1 root/body + Hog2.VenomousTent2 head),
// generalised for any map and any count. Unreal units (see
// quest_creature_common.h).
//
// Covers: timingData lunge cadence, mouth-sphere hit checks, yaw tracking with
// DegreeRotateRange, the Incendio reaction (small type wilts, large type
// stun -> stunned -> wakeup) with timer accumulation and caps, collision off
// while a small head is wilted, VT1 -> VT2 propagation by VT_1_2_LinkName or
// by fAffectVT2sInThisRange, the VT1 bump (5 damage), first-hit Event,
// Trigger -> "bGotoIdleState" (which the original routes to the same
// Incendio reaction), and the ouch / wilt / attack sound choices.
//
// Incendio hook: callers route a landed spell through TentaculaField::ApplySpell
// (or CreatureDirector::ApplySpell). Only Spell::Incendio has an effect; the
// original baseChar.TakeSpellEffect calls HandleIncendioSpell without looking
// at eVulnerableToSpell, so neither does this.

#include "hpvr/quest_creature_common.h"

namespace hpvr::quest::creature_sys {

enum class TentaculaType : std::uint8_t { Small = 0, Large = 1 };

struct TentaculaHeadConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    float yaw = 0;                    // authored yaw, radians
    float draw_scale = 1;
    float collision_radius = 5;       // VT2 class default
    std::string tag, event, link;     // link = VT_1_2_LinkName (folded)
    TentaculaType type = TentaculaType::Small;
    float start_delay = 1, head_extend_time = 1.1F;
    float attack_radius_from_mouth = 20, attack_distance_to_mouth = 110;
    float idle_attack_distance_to_mouth = 15, idle_radius_from_mouth = 30;
    float wilt_time = 3, wilt_time_max = 6, stun_time = 3, stun_time_max = 8;
    unsigned damage = 5;
    float rotate_range = 20.0F * kTau / 360.0F;  // DegreeRotateRange
    std::array<std::array<float, 2>, 6> timing{}; // (fPeriod, fAnimSpeed)
    bool individually_targetable = false;        // VenTent2Head on Bone_Tent11
    std::string idle_clip = "idle";
};

struct TentaculaRootConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    float collision_radius = 70, collision_height = 42;
    std::string tag, link;
    TentaculaType type = TentaculaType::Small;
    float affect_range = 60;          // fAffectVT2sInThisRange
    float wilt_time = 3, wilt_time_max = 6, stun_time = 3, stun_time_max = 8;
    bool bump_damage = true;          // false when the instance does not block players
    std::string idle_clip = "idle";
};

enum class HeadPhase : std::uint8_t { Active, Lunge, WiltStun, WiltLoop, WiltWake, StunRetract, Stunned, StunWake };
enum class RootPhase : std::uint8_t { Patrol, WiltIntro, WiltLoop, WiltOutro, StunRetract, Stunned, StunWake };

struct TentaculaHead {
    TentaculaHeadConfig config;
    HeadPhase phase = HeadPhase::Active;
    float wait = 0;          // fWaitTimer
    float phase_time = 0;    // seconds spent in the current phase
    float stun_timer = 0;    // StunTimer
    float yaw = 0;
    float anim_speed = 1;
    float close_check = 0;
    unsigned timing_index = 0;
    bool lunge_checked = false, goto_idle = false, first_hit = true, collides = true;
    Rng rng;
};

struct TentaculaRoot {
    TentaculaRootConfig config;
    RootPhase phase = RootPhase::Patrol;
    float phase_time = 0, stun_timer = 0, bump_cooldown = 0;
    bool collides = true;
};

class TentaculaField {
public:
    void Clear() { heads_.clear(); roots_.clear(); }
    std::size_t AddHead(const TentaculaHeadConfig& config) {
        TentaculaHead head;
        head.config = config;
        head.wait = -std::max(0.0F, config.start_delay);
        head.yaw = config.yaw;
        head.rng = Rng(0xA511E9B3U ^ static_cast<std::uint32_t>(config.actor) * 2654435761U);
        heads_.push_back(std::move(head));
        return heads_.size() - 1;
    }
    std::size_t AddRoot(const TentaculaRootConfig& config) {
        TentaculaRoot root;
        root.config = config;
        roots_.push_back(std::move(root));
        return roots_.size() - 1;
    }
    // VT2 heads and VT1 bodies are different meshes with their own clips.
    void SetClips(ClipTable clips) { head_clips_ = clips; root_clips_ = std::move(clips); }
    void SetHeadClips(ClipTable clips) { head_clips_ = std::move(clips); }
    void SetRootClips(ClipTable clips) { root_clips_ = std::move(clips); }

    [[nodiscard]] bool Owns(std::int32_t actor) const { return FindHead(actor) || FindRoot(actor); }

    // Spell landed on `actor` (a VT1 body or VT2 head). Returns true if the
    // actor is a tentacula (the spell is consumed), whatever the spell.
    bool ApplySpell(std::int32_t actor, Spell spell, std::vector<Effect>& out) {
        if (auto* head = FindHead(actor)) {
            // A wilted head has collision off: the projectile is spent, no effect.
            if (spell == Spell::Incendio && head->collides) HeadIncendio(*head, out);
            return true;
        }
        if (auto* root = FindRoot(actor)) {
            if (spell == Spell::Incendio && root->collides) RootIncendio(*root, out);
            return true;
        }
        return false;
    }
    // Event `tag` reached the field. VT2.Trigger only sets bGotoIdleState; the
    // head consumes it on its next stateActive tick.
    bool Trigger(std::string_view tag) {
        bool any = false;
        for (auto& head : heads_)
            if (!tag.empty() && head.config.tag == tag) { head.goto_idle = true; any = true; }
        return any;
    }

    void Advance(float seconds, const Context& context, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        for (auto& head : heads_) AdvanceHead(head, seconds, context, out);
        for (auto& root : roots_) AdvanceRoot(root, seconds, context, out);
    }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& head : heads_) {
            Pose pose;
            pose.actor = head.config.actor;
            pose.position = head.config.position;
            pose.yaw = head.yaw;
            pose.collides = head.collides;
            // stateWiltAndComeBack: SetCollision(false) leaves nothing for a
            // projectile to touch until wakeup.
            pose.targetable = !head.config.individually_targetable && head.collides;
            switch (head.phase) {
                case HeadPhase::Active: pose.clip = head.config.idle_clip; break;
                case HeadPhase::Lunge: pose.clip = "attack"; pose.clip_rate = head.anim_speed; break;
                case HeadPhase::WiltStun: case HeadPhase::StunRetract: pose.clip = "stun"; pose.loop = false; break;
                case HeadPhase::WiltLoop: case HeadPhase::Stunned: pose.clip = "stunned"; break;
                case HeadPhase::WiltWake: case HeadPhase::StunWake: pose.clip = "wakeup"; pose.loop = false; break;
            }
            out.push_back(std::move(pose));
        }
        for (const auto& root : roots_) {
            Pose pose;
            pose.actor = root.config.actor;
            pose.position = root.config.position;
            // The VT1 script has no wilt animation of its own: every state
            // plays the idle sequence.
            pose.clip = root.config.idle_clip;
            pose.loop = root.phase == RootPhase::Patrol || root.phase == RootPhase::WiltLoop || root.phase == RootPhase::Stunned;
            pose.collides = root.collides;
            pose.targetable = root.collides;
            out.push_back(std::move(pose));
        }
    }

    [[nodiscard]] const std::vector<TentaculaHead>& heads() const { return heads_; }
    [[nodiscard]] const std::vector<TentaculaRoot>& roots() const { return roots_; }
    [[nodiscard]] std::vector<TentaculaHead>& mutable_heads() { return heads_; }
    [[nodiscard]] std::vector<TentaculaRoot>& mutable_roots() { return roots_; }

    // Heads that a body hit reaches (link group, else range).
    [[nodiscard]] std::vector<std::int32_t> LinkedHeads(std::int32_t root_actor) const {
        std::vector<std::int32_t> result;
        const TentaculaRoot* root = nullptr;
        for (const auto& r : roots_) if (r.config.actor == root_actor) root = &r;
        if (!root) return result;
        for (const auto& head : heads_) {
            const bool linked = root->config.link.empty()
                ? Distance(head.config.position, root->config.position) < root->config.affect_range
                : head.config.link == root->config.link;
            if (linked) result.push_back(head.config.actor);
        }
        return result;
    }

    [[nodiscard]] bool HeadLungeAllowed(std::int32_t actor) const {
        const auto* head = FindHead(actor);
        return head && (head->phase == HeadPhase::Active || head->phase == HeadPhase::Lunge);
    }

private:
    static bool Disabled(HeadPhase phase) {
        return phase != HeadPhase::Active && phase != HeadPhase::Lunge;
    }
    TentaculaHead* FindHead(std::int32_t actor) {
        for (auto& head : heads_) if (head.config.actor == actor) return &head;
        return nullptr;
    }
    const TentaculaHead* FindHead(std::int32_t actor) const {
        for (const auto& head : heads_) if (head.config.actor == actor) return &head;
        return nullptr;
    }
    TentaculaRoot* FindRoot(std::int32_t actor) {
        for (auto& root : roots_) if (root.config.actor == actor) return &root;
        return nullptr;
    }
    const TentaculaRoot* FindRoot(std::int32_t actor) const {
        for (const auto& root : roots_) if (root.config.actor == actor) return &root;
        return nullptr;
    }
    void Enter(TentaculaHead& head, HeadPhase phase) { head.phase = phase; head.phase_time = 0; head.lunge_checked = false; }
    void Enter(TentaculaRoot& root, RootPhase phase) { root.phase = phase; root.phase_time = 0; }

    void HeadIncendio(TentaculaHead& head, std::vector<Effect>& out) {
        const auto& c = head.config;
        if (head.first_hit) {
            head.first_hit = false;
            if (!c.event.empty()) out.push_back({EffectKind::TriggerEvent, c.actor, 0, c.event, c.position});
        }
        if (c.type == TentaculaType::Small) {
            static constexpr std::array<std::string_view, 2> ouch{
                "HPSounds.Critters_sfx.vt_small_ouch1", "HPSounds.Critters_sfx.vt_small_ouch2"};
            PushSound(out, c.actor, ouch[static_cast<std::size_t>(head.rng.Rand(2))], c.position);
            head.stun_timer = std::min(head.stun_timer + c.wilt_time, c.wilt_time_max);
            const bool wilting = head.phase == HeadPhase::WiltStun || head.phase == HeadPhase::WiltLoop || head.phase == HeadPhase::WiltWake;
            if (!wilting) {
                PushSound(out, c.actor, "HPSounds.Critters_sfx.vt_small_wilt", c.position);
                Enter(head, HeadPhase::WiltStun);
            }
        } else {
            static constexpr std::array<std::string_view, 3> ouch{
                "HPSounds.Critters_sfx.vt_big_ouch1", "HPSounds.Critters_sfx.vt_big_ouch2",
                "HPSounds.Critters_sfx.vt_big_ouch3"};
            PushSound(out, c.actor, ouch[static_cast<std::size_t>(head.rng.Rand(3))], c.position);
            if (head.phase == HeadPhase::Stunned) {
                head.stun_timer = std::min(head.stun_timer + c.stun_time, c.stun_time_max);
            } else if (head.phase != HeadPhase::StunRetract) {
                // Retail plays the small wilt cue for the large type too.
                PushSound(out, c.actor, "HPSounds.Critters_sfx.vt_small_wilt", c.position);
                Enter(head, HeadPhase::StunRetract);
            }
        }
    }

    void RootIncendio(TentaculaRoot& root, std::vector<Effect>& out) {
        const auto& c = root.config;
        for (auto& head : heads_) {
            const bool linked = c.link.empty()
                ? Distance(head.config.position, c.position) < c.affect_range
                : head.config.link == c.link;
            if (linked) HeadIncendio(head, out);
        }
        if (c.type == TentaculaType::Small) {
            root.stun_timer = std::min(root.stun_timer + c.wilt_time, c.wilt_time_max);
            const bool wilting = root.phase == RootPhase::WiltIntro || root.phase == RootPhase::WiltLoop || root.phase == RootPhase::WiltOutro;
            if (!wilting) Enter(root, RootPhase::WiltIntro);
        } else {
            if (root.phase == RootPhase::Stunned)
                root.stun_timer = std::min(root.stun_timer + c.stun_time, c.stun_time_max);
            else if (root.phase != RootPhase::StunRetract)
                Enter(root, RootPhase::StunRetract);
        }
    }

    // Mouth sphere tests of VenomousTent2.CheckForHarryHit.
    static bool FullLungeHits(const TentaculaHead& head, const Context& context) {
        const auto& c = head.config;
        const Vec3 facing{std::cos(head.yaw), std::sin(head.yaw), 0};
        const Vec3 mouth = Plus(Scale(facing, c.attack_distance_to_mouth * c.draw_scale), Vec3{0, 0, 25 * c.draw_scale});
        const float radius = c.attack_radius_from_mouth * c.draw_scale;
        return Distance(Plus(c.position, mouth), context.harry) < radius ||
               Distance(Plus(c.position, Scale(mouth, 0.6F)), context.harry) < radius;
    }
    static bool CloseRangeHits(const TentaculaHead& head, const Context& context) {
        const auto& c = head.config;
        const Vec3 facing{std::cos(head.yaw), std::sin(head.yaw), 0};
        const float reach = c.collision_radius + (c.idle_radius_from_mouth + c.idle_attack_distance_to_mouth) * c.draw_scale;
        const Vec3 mouth = Plus(Scale(facing, reach), Vec3{0, 0, 20 * c.draw_scale});
        return Distance(Plus(c.position, mouth), context.harry) < c.idle_radius_from_mouth * c.draw_scale;
    }
    void Damage(const TentaculaHead& head, const Context& context, std::vector<Effect>& out) {
        if (context.harry_hit_state || context.cutscene || head.config.damage == 0) return;
        out.push_back({EffectKind::DamageHarry, head.config.actor, static_cast<float>(head.config.damage), "", head.config.position});
    }

    void TrackYaw(TentaculaHead& head, float seconds, const Context& context) {
        const auto& c = head.config;
        float desired = YawTowards(c.position, context.harry);
        float diff = std::remainder(desired - c.yaw, kTau);
        diff = std::clamp(diff, -c.rotate_range, c.rotate_range);
        desired = c.yaw + diff;
        // RotationRate.Yaw 15000 units/s from the VT2 class defaults.
        const float max_step = 15000.0F * kRotationUnitsToRadians * seconds;
        const float delta = std::remainder(desired - head.yaw, kTau);
        head.yaw += std::clamp(delta, -max_step, max_step);
    }

    void AdvanceHead(TentaculaHead& head, float seconds, const Context& context, std::vector<Effect>& out) {
        const auto& c = head.config;
        head.phase_time += seconds;
        head.close_check += seconds;
        if (head.close_check >= 0.07F) {
            head.close_check = 0;
            if (!Disabled(head.phase) && CloseRangeHits(head, context)) Damage(head, context, out);
        }
        if (!Disabled(head.phase)) TrackYaw(head, seconds, context);
        switch (head.phase) {
            case HeadPhase::Active: {
                head.wait += seconds;
                if (head.goto_idle) {
                    head.goto_idle = false;
                    HeadIncendio(head, out);
                    break;
                }
                const float period = std::max(0.0F, c.timing[head.timing_index][0]);
                if (head.wait > period) {
                    head.wait -= period;
                    if (head.wait >= period) head.wait = 0;
                    const float speed = c.timing[head.timing_index][1];
                    head.anim_speed = speed > 0 ? speed : 1.0F;
                    Enter(head, HeadPhase::Lunge);
                    if (c.type == TentaculaType::Small) {
                        static constexpr std::array<std::string_view, 5> attack{
                            "HPSounds.Critters_sfx.vt_small_attack1", "HPSounds.Critters_sfx.vt_small_attack2",
                            "HPSounds.Critters_sfx.vt_small_attack3", "HPSounds.Critters_sfx.vt_small_attack4",
                            "HPSounds.Critters_sfx.vt_small_attack5"};
                        PushSound(out, c.actor, attack[static_cast<std::size_t>(head.rng.Rand(5))], c.position);
                    } else {
                        static constexpr std::array<std::string_view, 3> attack{
                            "HPSounds.Critters_sfx.vt_big_attack1", "HPSounds.Critters_sfx.vt_big_attack2",
                            "HPSounds.Critters_sfx.vt_big_attack3"};
                        PushSound(out, c.actor, attack[static_cast<std::size_t>(head.rng.Rand(3))], c.position);
                    }
                }
                break;
            }
            case HeadPhase::Lunge: {
                head.wait += seconds;
                const float extend = std::max(0.0F, c.head_extend_time) / head.anim_speed;
                if (!head.lunge_checked && head.phase_time >= extend) {
                    head.lunge_checked = true;
                    if (FullLungeHits(head, context)) Damage(head, context, out);
                }
                const float total = std::max(extend, head_clips_.Get("attack", 1.0F, head.anim_speed));
                if (head.lunge_checked && head.phase_time >= total) {
                    head.timing_index = (head.timing_index + 1) % 6;
                    if (c.timing[head.timing_index][1] == 0 && head.timing_index > 0) head.timing_index = 0;
                    Enter(head, HeadPhase::Active);
                }
                break;
            }
            case HeadPhase::WiltStun:
                if (head.phase_time >= head_clips_.Get("stun")) { head.collides = false; Enter(head, HeadPhase::WiltLoop); }
                break;
            case HeadPhase::WiltLoop:
                while (head.phase_time >= 0.5F && head.phase == HeadPhase::WiltLoop) {
                    head.phase_time -= 0.5F;
                    head.stun_timer -= 0.5F;
                    if (head.stun_timer <= 0) Enter(head, HeadPhase::WiltWake);
                }
                break;
            case HeadPhase::WiltWake:
                if (head.phase_time >= head_clips_.Get("wakeup")) { head.collides = true; Enter(head, HeadPhase::Active); }
                break;
            case HeadPhase::StunRetract:
                if (head.phase_time >= head_clips_.Get("stun")) { head.stun_timer = c.stun_time; Enter(head, HeadPhase::Stunned); }
                break;
            case HeadPhase::Stunned:
                while (head.phase_time >= 0.5F && head.phase == HeadPhase::Stunned) {
                    head.phase_time -= 0.5F;
                    head.stun_timer -= 0.5F;
                    if (head.stun_timer <= 0) Enter(head, HeadPhase::StunWake);
                }
                break;
            case HeadPhase::StunWake:
                if (head.phase_time >= head_clips_.Get("wakeup")) Enter(head, HeadPhase::Active);
                break;
        }
    }

    void AdvanceRoot(TentaculaRoot& root, float seconds, const Context& context, std::vector<Effect>& out) {
        const auto& c = root.config;
        root.phase_time += seconds;
        root.bump_cooldown = std::max(0.0F, root.bump_cooldown - seconds);
        const float idle = root_clips_.Get(c.idle_clip);
        switch (root.phase) {
            case RootPhase::Patrol: {
                const bool touching = CylindersTouch(c.position, c.collision_radius, c.collision_height,
                    context.harry, context.harry_radius, context.harry_height);
                if (touching && c.bump_damage && root.collides && root.bump_cooldown <= 0 && !context.harry_hit_state && !context.cutscene) {
                    out.push_back({EffectKind::DamageHarry, c.actor, 5, "", c.position});
                    out.push_back({EffectKind::StopHarry, c.actor, 0, "", c.position});
                    // The original relies on Harry's 'hit' state; this guard
                    // keeps one contact from costing health every frame.
                    root.bump_cooldown = 1.0F;
                }
                break;
            }
            case RootPhase::WiltIntro:
                if (root.phase_time >= idle) { root.collides = false; Enter(root, RootPhase::WiltLoop); }
                break;
            case RootPhase::WiltLoop:
                while (root.phase_time >= 0.5F && root.phase == RootPhase::WiltLoop) {
                    root.phase_time -= 0.5F;
                    root.stun_timer -= 0.5F;
                    if (root.stun_timer <= 0) Enter(root, RootPhase::WiltOutro);
                }
                break;
            case RootPhase::WiltOutro:
                if (root.phase_time >= idle) { root.collides = true; Enter(root, RootPhase::Patrol); }
                break;
            case RootPhase::StunRetract:
                if (root.phase_time >= idle) { root.stun_timer = c.stun_time; Enter(root, RootPhase::Stunned); }
                break;
            case RootPhase::Stunned:
                while (root.phase_time >= 0.5F && root.phase == RootPhase::Stunned) {
                    root.phase_time -= 0.5F;
                    root.stun_timer -= 0.5F;
                    if (root.stun_timer <= 0) Enter(root, RootPhase::StunWake);
                }
                break;
            case RootPhase::StunWake:
                if (root.phase_time >= idle) Enter(root, RootPhase::Patrol);
                break;
        }
    }

    std::vector<TentaculaHead> heads_;
    std::vector<TentaculaRoot> roots_;
    ClipTable head_clips_, root_clips_;
};

}  // namespace hpvr::quest::creature_sys
