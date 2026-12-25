#pragma once

// Hog2.DevilsSnareNew (+ its DevilsSnareHead target) and Hog2.SausageRollKidOnAStick (+
// DevilKidHead), the Lev5_Snare creatures. These are different classes from the Lev2_Inc_A
// Hog2.DevilsSnare handled by quest_devils_snare.h. Unreal units and axes (see
// quest_creature_common.h).
//
// Behaviour is an independent re-implementation; no original script text is shipped.
//
// DevilsSnareNew:
//   stateIdle      'grow' frozen at frame 0 (AnimRate 0).
//   Trigger()      toggle: off -> bActive, stateGrowing; on -> bActive off,
//                  bFreezeWhenDoneReceding, stateReceding.
//   stateGrowing   GrowFast() picks fFastGrowSpeed or fSlowGrowSpeed (the first
//                  grow is always slow; when another snare with the same Tag
//                  grows fast this one does so only 10 % of the time, else it
//                  does), rate * RandRange(0.8,1.2) * fOverAllSnareSpeed; the
//                  head is a spell target from AnimFrame 0.25; yaw tracks Harry
//                  within OriginalYaw +-DegreeRotateRange. Incendio: random hit
//                  sound (DS_Hit_01..04/06/07) and stateReceding. FinishAnim ->
//                  stateReceding.
//   stateReceding  muffled DS_grows1/2, untargetable, 'retract' at fRecedeSpeed
//                  starting at 1 - (current AnimFrame), then stateGrowing (or
//                  stateIdle when frozen). Incendio only plays DS_Hit_01..04
//                  (never the same twice in a row).
//   Timer (0.19-0.21 s) while growing past 0.4 / receding before 0.6 and no
//                  cooldown: for TENT_Bone17/21/25/27, |dz| < 200 and 2D
//                  distance < Harry radius + 20 -> TakeDamage(fDamageHarryAmount),
//                  1.75 s cooldown, DS_Hit_06/07 + DS_Hit_05_Long, recede.
//   Ambient        DS_grows1/2 every RandRange(4,12) s (first after 1-8 s).
//   CheckForGameWin is commented out in the original: snares never win.
//
// SausageRollKidOnAStick: _iCurrentIdleAnim 1 -> 6 on Incendio hits to the
//   DevilKidHead (5 hits, LoopAnim Idle2..Idle6 with a 1.5 s tween, DS_pod_hit1/2;
//   the 5th hit plays DS_Hit_05_Long and destroys the head). AnimEnd: an active
//   kid at 6 whose same-Tag partner is also at 6 fires Event (EndCutScene) and
//   deactivates both. Its TriggerSnares() calls Trigger on itself, a no-op that
//   is deliberately not reproduced.

#include "hpvr/quest_creature_common.h"

#include <optional>

namespace hpvr::quest::creature_sys {

// Every sound these controllers emit. Hog2.u imports all DS_* sounds from
// HPSounds.Hub5_sfx (it has no critters_sfx DS_* import, although one script
// state names that group), so Hub5_sfx is used throughout; the owned test
// checks each path against the Hog2.u import table.
inline constexpr std::array<std::string_view, 11> kSnareRoomSounds{
    "HPSounds.Hub5_sfx.DS_Hit_01", "HPSounds.Hub5_sfx.DS_Hit_02", "HPSounds.Hub5_sfx.DS_Hit_03", "HPSounds.Hub5_sfx.DS_Hit_04",
    "HPSounds.Hub5_sfx.DS_Hit_05_Long", "HPSounds.Hub5_sfx.DS_Hit_06", "HPSounds.Hub5_sfx.DS_Hit_07",
    "HPSounds.Hub5_sfx.DS_grows1", "HPSounds.Hub5_sfx.DS_grows2", "HPSounds.Hub5_sfx.DS_pod_hit1", "HPSounds.Hub5_sfx.DS_pod_hit2"};

inline constexpr std::array<std::string_view, 4> kSnareBoneNames{"tent_bone17", "tent_bone21", "tent_bone25", "tent_bone27"};
inline constexpr std::size_t kSnareHeadBone = 2;   // TENT_Bone25 carries the DevilsSnareHead

// PlaySound(snd, SLOT_None, RandRange(v0,v1), , , RandRange(p0,p1)): volume is
// drawn before pitch, as UnrealScript evaluates the arguments left to right.
// The Incendio hits while growing and the kid's final DS_Hit_05_Long use a
// bare playsound() (volume 1, pitch 1) and stay on the plain PushSound.
inline void PushSoundRanged(std::vector<Effect>& out, std::int32_t actor, std::string_view sound, const Vec3& at, Rng& rng,
                            float v0, float v1, float p0, float p1) {
    const float volume = v0 + rng.FRand() * (v1 - v0);
    const float pitch = p0 + rng.FRand() * (p1 - p0);
    PushSound(out, actor, sound, at, volume, pitch);
}

// Bone keys sampled over one clip: frame in [0,1] -> the four tentacle bones,
// in actor space before DrawScale and actor yaw (Unreal axes, +X = facing).
struct SnareBoneKeys {
    std::vector<float> frame;
    std::vector<std::array<Vec3, 4>> bones;
    [[nodiscard]] bool valid() const {
        if (frame.size() < 2 || frame.size() != bones.size()) return false;
        for (std::size_t i = 1; i < frame.size(); ++i) if (!(frame[i] > frame[i - 1])) return false;
        return true;
    }
    [[nodiscard]] std::array<Vec3, 4> Sample(float f) const {
        std::array<Vec3, 4> out{};
        if (!valid()) return out;
        f = std::clamp(std::isfinite(f) ? f : 0.0F, frame.front(), frame.back());
        std::size_t i = 1;
        while (i + 1 < frame.size() && frame[i] < f) ++i;
        const float t = (f - frame[i - 1]) / std::max(1e-6F, frame[i] - frame[i - 1]);
        for (std::size_t b = 0; b < 4; ++b) out[b] = Plus(bones[i - 1][b], Scale(Sub(bones[i][b], bones[i - 1][b]), t));
        return out;
    }
};

// Tentacle rig for BonePos(). `owned` is true when it was sampled from the
// owned skdevilplant2Mesh (quest_snare_room.h BuildSnareRig); otherwise the
// analytic fallback below stands in (an assumption).
struct SnareRig {
    SnareBoneKeys grow, retract;
    bool owned = false;
    [[nodiscard]] std::array<Vec3, 4> Sample(bool retracting, float frame) const {
        if (retracting) {
            if (retract.valid()) return retract.Sample(frame);
            return grow.Sample(1.0F - frame);
        }
        return grow.Sample(frame);
    }
};

// Fallback rig when the owned mesh cannot be sampled: a coarse fit of the
// owned skdevilplant2Mesh 'grow' (13 s, 390 frames): the bones lie at 52/71/
// 90/100 % of the reach along +X, the tip reaches ~516 uu (x DrawScale) as
// f^1.5 and the tentacle arcs up to ~150 uu mid-grow. With the authored
// DrawScales (0.55 at y~304, 0.84 at y~157) the tip just reaches Harry's pen
// (y 528-592).
inline SnareRig DefaultSnareRig() {
    SnareRig rig;
    constexpr std::array<float, 4> along{0.52F, 0.71F, 0.90F, 1.0F};
    for (int k = 0; k <= 16; ++k) {
        const float f = static_cast<float>(k) / 16.0F;
        const float reach = 516.0F * f * std::sqrt(f);
        std::array<Vec3, 4> bones{};
        for (std::size_t b = 0; b < 4; ++b) bones[b] = {reach * along[b], 0.0F, 45.0F + 100.0F * std::sin(f * kTau * 0.5F)};
        rig.grow.frame.push_back(f);
        rig.grow.bones.push_back(bones);
    }
    return rig;
}

// Fallback clip lengths when the owned meshes cannot be sampled, measured on the owned HPModels.u
// (390-frame grow / retract at 30 fps on skdevilplant2Mesh; 90-frame idle1..Idle5 and the 5-frame
// idle6 loop on skdevilron/hermioneMesh). ClipTable::Get's own fallback of 2 s would be far too
// fast for the snares and wrong for the kids' loops (3 s / 0.17 s).
inline ClipTable DefaultSnareClips() {
    ClipTable t;
    t.seconds["grow"] = 390.0F / 30.0F;
    t.seconds["retract"] = 390.0F / 30.0F;
    return t;
}
inline ClipTable DefaultKidClips() {
    ClipTable t;
    for (int i = 1; i <= 5; ++i) t.seconds["idle" + std::to_string(i)] = 90.0F / 30.0F;
    t.seconds["idle6"] = 5.0F / 30.0F;
    return t;
}

inline Vec3 RotateYawUnreal(const Vec3& v, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2]};
}

struct SnareNewConfig {
    std::int32_t actor = 0;
    std::string tag = "devilssnarenew";
    Vec3 position{};
    float yaw = 0;                    // authored Rotation.Yaw, radians
    float draw_scale = 1;
    float overall_speed = 1.0F, slow_grow_speed = 0.5F, fast_grow_speed = 1.4F, recede_speed = 0.6F;
    float damage = 5;
    float rotate_range = 30.0F * kTau / 360.0F;
    float yaw_rate = 3000.0F * kRotationUnitsToRadians;   // RotationRate.Yaw (PHYS_Rotating)
    bool use_head_target = true;
    float head_radius = 60, head_height = 40;             // DevilsSnareHead defaults
    float collision_radius = 80, collision_height = 20;   // class default; Lev5_Snare serializes 50 / 30
};

enum class SnareNewState : std::uint8_t { Idle, Growing, Receding };

struct SnareNew {
    SnareNewConfig config;
    SnareNewState state = SnareNewState::Idle;
    float frame = 0;           // AnimFrame of the current clip ('grow' or 'retract')
    float rate = 0;            // play rate (clip-relative)
    float yaw = 0;
    float no_damage = 0, timer = 0, timer_period = 0.2F, ambient = 1;
    bool active = false, freeze_when_done = false, growing_fast = false, ignored_first_fast = false;
    bool targetable = true;    // DevilsSnareHead.bProjTarget (default True until the first grow tick)
    int hit_sfx = 0;           // iCurrentHitSfx
    [[nodiscard]] float growth() const {
        switch (state) {
            case SnareNewState::Growing: return frame;
            case SnareNewState::Receding: return 1.0F - frame;
            case SnareNewState::Idle: return 0.0F;
        }
        return 0.0F;
    }
};

class SnareNewField {
public:
    void Clear() { snares_.clear(); }
    // Owned clips overlay the retail defaults (a sequence the owned table lacks keeps its default).
    void SetClips(const ClipTable& clips) {
        clips_ = DefaultSnareClips();
        for (const auto& [name, seconds] : clips.seconds) clips_.seconds[name] = seconds;
    }
    // Seconds of a clip at rate 1 (owned, else the retail default).
    [[nodiscard]] float ClipLength(std::string_view clip) const { return ClipSeconds(clip); }
    void SetRig(SnareRig rig) { if (rig.grow.valid()) rig_ = std::move(rig); }
    [[nodiscard]] const SnareRig& rig() const { return rig_; }
    void Add(const SnareNewConfig& config, Rng& rng) {
        SnareNew s;
        s.config = config;
        s.yaw = config.yaw;
        s.timer_period = 0.19F + rng.FRand() * 0.02F;
        s.timer = s.timer_period;
        s.ambient = 1.0F + rng.FRand() * 7.0F;
        snares_.push_back(std::move(s));
    }
    [[nodiscard]] bool Owns(std::int32_t actor) const { return Find(actor) != nullptr; }

    // DevilsSnareNew.Trigger (CutScene0 and CutScene2 'Trigger DevilsSnareNew').
    bool TriggerActor(std::int32_t actor, Rng& rng, std::vector<Effect>& out) {
        auto* s = Find(actor);
        if (!s) return false;
        if (!s->active) { s->active = true; EnterGrowing(*s, rng); }
        else { s->active = false; s->freeze_when_done = true; EnterReceding(*s, rng, out); }
        return true;
    }
    bool Trigger(std::string_view tag, Rng& rng, std::vector<Effect>& out) {
        bool any = false;
        for (auto& s : snares_) if (!tag.empty() && s.config.tag == tag) { any = true; (void)TriggerActor(s.config.actor, rng, out); }
        return any;
    }

    // Incendio reached the DevilsSnareHead (or the body when !bUseHeadTarget).
    bool ApplySpell(std::int32_t actor, Spell spell, Rng& rng, std::vector<Effect>& out) {
        auto* s = Find(actor);
        if (!s) return false;
        if (spell != Spell::Incendio || !s->targetable) return true;
        if (s->state == SnareNewState::Growing) {
            static constexpr std::array<std::string_view, 6> hits{
                "HPSounds.Hub5_sfx.DS_Hit_01", "HPSounds.Hub5_sfx.DS_Hit_02", "HPSounds.Hub5_sfx.DS_Hit_03",
                "HPSounds.Hub5_sfx.DS_Hit_04", "HPSounds.Hub5_sfx.DS_Hit_06", "HPSounds.Hub5_sfx.DS_Hit_07"};
            PushSound(out, s->config.actor, hits[static_cast<std::size_t>(rng.Rand(6))], HeadPosition(*s));
            EnterReceding(*s, rng, out);
        } else if (s->state == SnareNewState::Receding) {
            PlayHitSfx(*s, rng, out);
        }
        return true;
    }

    void Advance(float seconds, const Context& context, Rng& rng, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        // Fixed sub-steps keep the 0.2 s damage timer frame-rate independent.
        while (seconds > 1e-6F) {
            const float step = std::min(seconds, 1.0F / 60.0F);
            seconds -= step;
            for (auto& s : snares_) Step(s, step, context, rng, out);
        }
    }

    // BonePos() of the four tentacle bones, world Unreal units.
    [[nodiscard]] std::array<Vec3, 4> Bones(const SnareNew& s) const {
        auto local = rig_.Sample(s.state == SnareNewState::Receding, s.state == SnareNewState::Idle ? 0.0F : s.frame);
        for (auto& b : local) b = Plus(s.config.position, RotateYawUnreal(Scale(b, s.config.draw_scale), s.yaw));
        return local;
    }
    [[nodiscard]] Vec3 HeadPosition(const SnareNew& s) const { return Bones(s)[kSnareHeadBone]; }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& s : snares_) {
            Pose pose;
            pose.actor = s.config.actor;
            pose.position = s.config.position;
            pose.yaw = s.yaw;
            pose.collides = false;   // bBlockPlayers False on every Lev5_Snare instance
            pose.targetable = s.targetable;
            pose.loop = false;
            switch (s.state) {
                case SnareNewState::Idle: pose.clip = "grow"; pose.clip_rate = 0; break;
                case SnareNewState::Growing: pose.clip = "grow"; pose.clip_rate = s.rate; break;
                case SnareNewState::Receding: pose.clip = "retract"; pose.clip_rate = s.rate; break;
            }
            out.push_back(std::move(pose));
        }
    }

    // Checkpoint restore of one snare (SnareRoom SN2 bank). The play rate is
    // re-rolled like the state's own entry; no sound is emitted. A snare saved
    // active but Idle (never observed) resumes growing, as Trigger() would.
    bool RestoreSnare(std::int32_t actor, bool active, bool freeze_when_done, SnareNewState state, float frame, Rng& rng) {
        auto* s = Find(actor);
        if (!s || !std::isfinite(frame)) return false;
        frame = std::clamp(frame, 0.0F, 1.0F);
        s->active = active;
        s->freeze_when_done = freeze_when_done;
        s->no_damage = 0;
        if (state == SnareNewState::Idle && active) state = SnareNewState::Growing, frame = 0;
        switch (state) {
            case SnareNewState::Idle:
                s->state = SnareNewState::Idle; s->frame = 0; s->rate = 0; s->growing_fast = false; s->targetable = true;
                break;
            case SnareNewState::Growing:
                EnterGrowing(*s, rng);
                s->frame = frame;
                s->targetable = frame >= 0.25F;
                break;
            case SnareNewState::Receding:
                s->state = SnareNewState::Receding;
                s->growing_fast = false;
                s->targetable = false;
                s->rate = std::max(1e-3F, s->config.recede_speed * Rand08_12(rng) * s->config.overall_speed);
                s->frame = frame;
                break;
        }
        return true;
    }

    [[nodiscard]] const std::vector<SnareNew>& snares() const { return snares_; }
    [[nodiscard]] std::vector<SnareNew>& mutable_snares() { return snares_; }

private:
    SnareNew* Find(std::int32_t actor) {
        for (auto& s : snares_) if (s.config.actor == actor) return &s;
        return nullptr;
    }
    const SnareNew* Find(std::int32_t actor) const {
        for (const auto& s : snares_) if (s.config.actor == actor) return &s;
        return nullptr;
    }
    static float Rand08_12(Rng& rng) { return 0.8F + rng.FRand() * 0.4F; }
    [[nodiscard]] float ClipSeconds(std::string_view clip) const { return clips_.Get(clip, 2.0F); }

    bool GrowFast(SnareNew& self, Rng& rng) const {
        if (!self.ignored_first_fast) { self.ignored_first_fast = true; return false; }
        for (const auto& other : snares_)
            if (other.config.tag == self.config.tag && other.growing_fast) return rng.FRand() < 0.1F;
        return true;
    }
    void EnterGrowing(SnareNew& s, Rng& rng) {
        s.state = SnareNewState::Growing;
        s.growing_fast = GrowFast(s, rng);
        const float speed = s.growing_fast ? s.config.fast_grow_speed : s.config.slow_grow_speed;
        s.rate = std::max(1e-3F, speed * Rand08_12(rng) * s.config.overall_speed);
        s.frame = 0;
    }
    void EnterReceding(SnareNew& s, Rng& rng, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 2> grows{"HPSounds.Hub5_sfx.DS_grows1", "HPSounds.Hub5_sfx.DS_grows2"};
        const float t = s.state == SnareNewState::Idle ? 0.0F : s.frame;   // AnimFrame of whatever clip is playing
        // PlayRecedeSfx: "really muffled", volume 0.4-0.5, pitch 0.6-0.7.
        const auto sound = grows[static_cast<std::size_t>(rng.Rand(2))];
        PushSoundRanged(out, s.config.actor, sound, s.config.position, rng, 0.4F, 0.5F, 0.6F, 0.7F);
        s.state = SnareNewState::Receding;
        s.growing_fast = false;
        s.targetable = false;
        s.rate = std::max(1e-3F, s.config.recede_speed * Rand08_12(rng) * s.config.overall_speed);
        s.frame = std::clamp(1.0F - t, 0.0F, 1.0F);
    }
    void PlayHitSfx(SnareNew& s, Rng& rng, std::vector<Effect>& out) const {
        static constexpr std::array<std::string_view, 4> hits{
            "HPSounds.Hub5_sfx.DS_Hit_01", "HPSounds.Hub5_sfx.DS_Hit_02", "HPSounds.Hub5_sfx.DS_Hit_03", "HPSounds.Hub5_sfx.DS_Hit_04"};
        int i = 0;
        do { i = rng.Rand(4); } while (i == s.hit_sfx);
        s.hit_sfx = i;
        PushSoundRanged(out, s.config.actor, hits[static_cast<std::size_t>(i)], HeadPosition(s), rng, 0.7F, 1.0F, 0.75F, 1.1F);
    }

    void Step(SnareNew& s, float dt, const Context& context, Rng& rng, std::vector<Effect>& out) {
        // Tick.
        s.no_damage = std::max(0.0F, s.no_damage - dt);
        if (s.state == SnareNewState::Growing) {
            s.targetable = s.frame >= 0.25F;
            float desired = YawTowards(s.config.position, context.harry);
            float diff = std::remainder(desired - s.config.yaw, kTau);
            diff = std::clamp(diff, -s.config.rotate_range, s.config.rotate_range);
            desired = s.config.yaw + diff;
            const float delta = std::remainder(desired - s.yaw, kTau);
            const float max_step = s.config.yaw_rate * dt;
            s.yaw += std::clamp(delta, -max_step, max_step);
        }
        s.ambient -= dt;
        if (s.ambient <= 0) {
            s.ambient = 4.0F + rng.FRand() * 8.0F;
            static constexpr std::array<std::string_view, 2> grows{"HPSounds.Hub5_sfx.DS_grows1", "HPSounds.Hub5_sfx.DS_grows2"};
            const auto sound = grows[static_cast<std::size_t>(rng.Rand(2))];
            PushSoundRanged(out, s.config.actor, sound, s.config.position, rng, 0.3F, 0.5F, 0.75F, 1.0F);
        }
        // State code (PlayAnim / FinishAnim).
        if (s.state != SnareNewState::Idle) {
            const char* clip = s.state == SnareNewState::Growing ? "grow" : "retract";
            s.frame += dt * s.rate / ClipSeconds(clip);
            if (s.frame >= 1.0F) {
                s.frame = 1.0F;
                if (s.state == SnareNewState::Growing) EnterReceding(s, rng, out);
                else if (s.freeze_when_done) { s.state = SnareNewState::Idle; s.frame = 0; s.rate = 0; s.freeze_when_done = false; }
                else EnterGrowing(s, rng);
            }
        }
        // Timer (damage).
        s.timer -= dt;
        while (s.timer <= 0) {
            s.timer += s.timer_period;
            DamageCheck(s, context, rng, out);
        }
    }
    void DamageCheck(SnareNew& s, const Context& context, Rng& rng, std::vector<Effect>& out) {
        const bool reaching = (s.state == SnareNewState::Growing && s.frame > 0.4F) ||
                              (s.state == SnareNewState::Receding && s.frame < 0.6F);
        if (!reaching || s.no_damage != 0 || context.cutscene) return;
        for (const auto& bone : Bones(s)) {
            if (std::abs(bone[2] - context.harry[2]) >= 200.0F) continue;
            if (Length2d(Sub(bone, context.harry)) >= context.harry_radius + 20.0F) continue;
            out.push_back({EffectKind::DamageHarry, s.config.actor, s.config.damage, "", bone});
            s.no_damage = 1.75F;
            // PlayHitHarrySfx.
            const auto sound = rng.Rand(2) == 0 ? "HPSounds.Hub5_sfx.DS_Hit_06" : "HPSounds.Hub5_sfx.DS_Hit_07";
            PushSoundRanged(out, s.config.actor, sound, bone, rng, 0.8F, 1.0F, 0.9F, 1.1F);
            PushSoundRanged(out, s.config.actor, "HPSounds.Hub5_sfx.DS_Hit_05_Long", bone, rng, 0.4F, 0.5F, 0.8F, 1.0F);
            if (s.state != SnareNewState::Receding) EnterReceding(s, rng, out);
            return;
        }
    }

    std::vector<SnareNew> snares_;
    ClipTable clips_ = DefaultSnareClips();  // retail lengths until owned clips are set
    SnareRig rig_ = DefaultSnareRig();
};

// ---------------------------------------------------------------------------

struct SnareKidConfig {
    std::int32_t actor = 0;
    std::string tag = "sausagerollkidonastick", event;
    Vec3 position{};
    float yaw = 0;
    bool ron = true;                 // Mesh == skDevilRonMesh -> HeadBoneName 'Ron'
    float initial_frame = 0;         // AnimFrame (Kid1 serializes 0.5)
    Vec3 head_offset{0, 0, 178};     // BonePos(HeadBoneName) - Location; owned meshes measure ~178 uu up
    float head_radius = 110, head_height = 80;   // DevilKidHead defaults
};

struct SnareKid {
    SnareKidConfig config;
    int stage = 1;                   // _iCurrentIdleAnim
    bool active = true, head_alive = true;
    float anim_time = 0, tween = 0;  // seconds into the current loop, tween left
};

class SnareKidField {
public:
    void Clear() { kids_.clear(); }
    void SetClips(const ClipTable& clips) {
        clips_ = DefaultKidClips();
        for (const auto& [name, seconds] : clips.seconds) clips_.seconds[name] = seconds;
    }
    void Add(const SnareKidConfig& config) {
        SnareKid k;
        k.config = config;
        k.anim_time = std::clamp(config.initial_frame, 0.0F, 1.0F) * Loop(k);
        kids_.push_back(std::move(k));
    }
    [[nodiscard]] bool Owns(std::int32_t actor) const {
        return std::ranges::any_of(kids_, [actor](const auto& k) { return k.config.actor == actor; });
    }

    // DevilKidHead.HandleIncendioSpell -> SausageRollKidOnAStick.
    bool ApplySpell(std::int32_t actor, Spell spell, Rng& rng, std::vector<Effect>& out) {
        auto* k = Find(actor);
        if (!k) return false;
        if (spell != Spell::Incendio || !k->head_alive || k->stage == 6) return true;
        const auto sound = rng.Rand(2) == 0 ? "HPSounds.Hub5_sfx.DS_pod_hit1" : "HPSounds.Hub5_sfx.DS_pod_hit2";
        PushSoundRanged(out, actor, sound, HeadPosition(*k), rng, 0.95F, 1.0F, 0.8F, 1.0F);
        ++k->stage;
        k->anim_time = 0;
        k->tween = 1.5F;
        if (k->stage == 6) {
            PushSound(out, actor, "HPSounds.Hub5_sfx.DS_Hit_05_Long", HeadPosition(*k));
            k->head_alive = false;
        }
        return true;
    }

    // Returns true once when the pair is freed (Event already pushed).
    bool Advance(float seconds, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return false;
        bool freed = false;
        seconds = std::min(seconds, 60.0F);
        while (seconds > 1e-6F) {
            const float step = std::min(seconds, 1.0F / 60.0F);
            seconds -= step;
            for (auto& k : kids_) {
                float dt = step;
                if (k.tween > 0) { const float used = std::min(k.tween, dt); k.tween -= used; dt -= used; }
                if (dt <= 0) continue;
                k.anim_time += dt;
                const float loop = Loop(k);
                while (k.anim_time >= loop) {
                    k.anim_time -= loop;
                    freed |= AnimEnd(k, out);
                }
            }
        }
        return freed;
    }

    [[nodiscard]] Vec3 HeadPosition(const SnareKid& k) const {
        return Plus(k.config.position, RotateYawUnreal(k.config.head_offset, k.config.yaw));
    }
    void Poses(std::vector<Pose>& out) const {
        for (const auto& k : kids_) {
            Pose pose;
            pose.actor = k.config.actor;
            pose.position = k.config.position;
            pose.yaw = k.config.yaw;
            pose.clip = "idle" + std::to_string(k.stage);
            pose.loop = true;
            pose.targetable = k.head_alive;
            out.push_back(std::move(pose));
        }
    }
    [[nodiscard]] bool freed() const {
        return !kids_.empty() && std::ranges::all_of(kids_, [](const auto& k) { return k.stage == 6 && !k.active; });
    }
    [[nodiscard]] const std::vector<SnareKid>& kids() const { return kids_; }
    [[nodiscard]] std::vector<SnareKid>& mutable_kids() { return kids_; }

private:
    SnareKid* Find(std::int32_t actor) {
        for (auto& k : kids_) if (k.config.actor == actor) return &k;
        return nullptr;
    }
    [[nodiscard]] float Loop(const SnareKid& k) const { return clips_.Get("idle" + std::to_string(k.stage), 2.0F); }
    bool AnimEnd(SnareKid& self, std::vector<Effect>& out) {
        if (!self.active || self.stage != 6) return false;
        for (auto& other : kids_) {
            if (&other == &self || other.config.tag != self.config.tag || other.stage != 6) continue;
            // The original fires the Event twice in the same tick (a.TriggerEvent
            // and its own); the Dispatcher restart makes that one sequence, so
            // one dispatch is equivalent and avoids a double-queued CutScene2.
            if (!self.config.event.empty())
                out.push_back({EffectKind::TriggerEvent, self.config.actor, 0, self.config.event, self.config.position});
            other.active = false;
            self.active = false;
            out.push_back({EffectKind::Defeated, self.config.actor, 0, "sausagerollkidonastick", self.config.position});
            return true;
        }
        return false;
    }

    std::vector<SnareKid> kids_;
    ClipTable clips_ = DefaultKidClips();    // retail lengths until owned clips are set
};

}  // namespace hpvr::quest::creature_sys
