#pragma once

// Hub2.SpikyBush, its SpikeyPlantSpike volley and the SpikyBushNoThorns
// replacement. Unreal units (see quest_creature_common.h).
//
// ReadyAndWaiting loop: wait Rand(2) s, play 'idle' once, then if no
// cutscene is running and Harry is within 200 uu, ShootSpikes. A proximity
// volley never wilts the bush. Any spell routed to the bush, or Harry bumping
// it, fires one last volley and KillMaimDestroy swaps in the thornless bush:
// no collision, 'wither', and spiky_bush_wilt one second later.
//
// Spikes: 8 per volley at world yaw i*45 deg, pitched at Harry's head
// (location + CollisionHeight/2), spawned DrawScale*3 above the bush, 300 uu/s,
// PHYS_Falling with Lift 400 against zone gravity, 1 'Spiked' damage on touch
// outside cutscenes, gone on any wall/floor hit.

#include "hpvr/quest_creature_common.h"

namespace hpvr::quest::creature_sys {

inline constexpr float kSpikyBushRange = 200.0F;
inline constexpr unsigned kSpikesPerVolley = 8;
inline constexpr float kSpikeSpeed = 300.0F;
inline constexpr float kSpikeLift = 400.0F;
// Engine.ZoneInfo default ZoneGravity Z. Not re-measured for HP zones.
inline constexpr float kDefaultZoneGravity = -950.0F;
inline constexpr float kSpikeMaxLifetime = 6.0F;

struct SpikyBushConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    float yaw = 0;
    float draw_scale = 2.4F;
    float collision_radius = 48, collision_height = 48;
};

enum class SpikyPhase : std::uint8_t { Waiting, Idle, Withering, Withered };

struct SpikyBush {
    SpikyBushConfig config;
    SpikyPhase phase = SpikyPhase::Waiting;
    float phase_time = 0, wait = 0;
    bool wilt_sound_sent = false;
    Rng rng;
};

struct Spike {
    std::int32_t owner = 0;
    Vec3 position{}, velocity{};
    float age = 0;
};

class SpikyBushField {
public:
    void Clear() { bushes_.clear(); spikes_.clear(); }
    void SetClips(ClipTable clips) { clips_ = std::move(clips); }
    void SetGravity(float z) { gravity_ = std::isfinite(z) ? z : kDefaultZoneGravity; }
    void Add(const SpikyBushConfig& config) {
        SpikyBush bush;
        bush.config = config;
        bush.rng = Rng(0x5B1CE5U ^ static_cast<std::uint32_t>(config.actor) * 2246822519U);
        bush.wait = static_cast<float>(bush.rng.Rand(2));
        bushes_.push_back(bush);
    }
    [[nodiscard]] bool Owns(std::int32_t actor) const {
        return std::ranges::any_of(bushes_, [actor](const auto& b) { return b.config.actor == actor; });
    }

    // Any spell kills an armed bush (TakeSpellEffect ignores the spell class).
    bool ApplySpell(std::int32_t actor, Spell, const Context& context, std::vector<Effect>& out) {
        for (auto& bush : bushes_) {
            if (bush.config.actor != actor) continue;
            if (Armed(bush)) { Shoot(bush, context, out); Kill(bush); }
            return true;
        }
        return false;
    }

    void Advance(float seconds, const Context& context, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        for (auto& bush : bushes_) {
            bush.phase_time += seconds;
            const auto& c = bush.config;
            if (Armed(bush) && CylindersTouch(c.position, c.collision_radius, c.collision_height,
                    context.harry, context.harry_radius, context.harry_height)) {
                out.push_back({EffectKind::StopHarry, c.actor, 0, "", c.position});
                Shoot(bush, context, out);
                Kill(bush);
                continue;
            }
            switch (bush.phase) {
                case SpikyPhase::Waiting:
                    if (bush.phase_time >= bush.wait) { bush.phase = SpikyPhase::Idle; bush.phase_time = 0; }
                    break;
                case SpikyPhase::Idle:
                    if (bush.phase_time >= clips_.Get("idle")) {
                        if (!context.cutscene && Distance(c.position, context.harry) < kSpikyBushRange)
                            Shoot(bush, context, out);
                        bush.phase = SpikyPhase::Waiting;
                        bush.phase_time = 0;
                        bush.wait = static_cast<float>(bush.rng.Rand(2));
                    }
                    break;
                case SpikyPhase::Withering:
                    if (!bush.wilt_sound_sent && bush.phase_time >= 1.0F) {
                        bush.wilt_sound_sent = true;
                        PushSound(out, c.actor, "HPSounds.Hub2_sfx.spiky_bush_wilt", c.position);
                    }
                    if (bush.phase_time >= std::max(1.0F, clips_.Get("wither"))) bush.phase = SpikyPhase::Withered;
                    break;
                case SpikyPhase::Withered: break;
            }
        }
        AdvanceSpikes(seconds, context, out);
    }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& bush : bushes_) {
            Pose pose;
            pose.actor = bush.config.actor;
            pose.position = bush.config.position;
            pose.yaw = bush.config.yaw;
            const bool armed = Armed(bush);
            pose.clip = armed ? "idle" : "wither";
            pose.loop = armed && bush.phase == SpikyPhase::Waiting;
            pose.collides = armed;
            pose.targetable = armed;
            out.push_back(std::move(pose));
        }
    }

    // Checkpoint restore: a bush already burnt stays thornless and silent.
    bool RestoreWithered(std::int32_t actor) {
        for (auto& bush : bushes_)
            if (bush.config.actor == actor) { bush.phase = SpikyPhase::Withered; bush.wilt_sound_sent = true; return true; }
        return false;
    }

    [[nodiscard]] const std::vector<SpikyBush>& bushes() const { return bushes_; }
    [[nodiscard]] const std::vector<Spike>& spikes() const { return spikes_; }
    [[nodiscard]] static bool Armed(const SpikyBush& bush) {
        return bush.phase == SpikyPhase::Waiting || bush.phase == SpikyPhase::Idle;
    }

private:
    void Kill(SpikyBush& bush) {
        bush.phase = SpikyPhase::Withering;
        bush.phase_time = 0;
        bush.wilt_sound_sent = false;
    }
    void Shoot(SpikyBush& bush, const Context& context, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 4> sounds{
            "HPSounds.Hub2_sfx.spiky_bush_shootlots1", "HPSounds.Hub2_sfx.spiky_bush_shootlots2",
            "HPSounds.Hub2_sfx.spiky_bush_shootlots3", "HPSounds.Hub2_sfx.spiky_bush_shootlots4"};
        const auto& c = bush.config;
        const Vec3 head = Plus(context.harry, Vec3{0, 0, context.harry_height / 2});
        const Vec3 aim = Sub(head, c.position);
        const float pitch = std::atan2(aim[2], std::max(1e-3F, Length2d(aim)));
        PushSound(out, c.actor, sounds[static_cast<std::size_t>(bush.rng.Rand(4))], c.position);
        const Vec3 origin = Plus(c.position, Vec3{0, 0, c.draw_scale * 3});
        for (unsigned i = 0; i < kSpikesPerVolley; ++i) {
            const float yaw = kTau * static_cast<float>(i) / static_cast<float>(kSpikesPerVolley);
            spikes_.push_back({c.actor, origin, Scale(YawPitchVector(yaw, pitch), kSpikeSpeed), 0});
        }
    }
    void AdvanceSpikes(float seconds, const Context& context, std::vector<Effect>& out) {
        std::vector<Spike> alive;
        alive.reserve(spikes_.size());
        for (auto spike : spikes_) {
            spike.age += seconds;
            spike.velocity[2] += (gravity_ + kSpikeLift) * seconds;
            const Vec3 next = Plus(spike.position, Scale(spike.velocity, seconds));
            if (context.world_blocked && *context.world_blocked && (*context.world_blocked)(spike.position, next)) continue;
            spike.position = next;
            if (CylindersTouch(spike.position, 1, 1, context.harry, context.harry_radius, context.harry_height)) {
                if (!context.cutscene) {
                    out.push_back({EffectKind::DamageHarry, spike.owner, 1, "Spiked", spike.position});
                    continue;
                }
            }
            if (spike.age >= kSpikeMaxLifetime) continue;
            alive.push_back(spike);
        }
        spikes_ = std::move(alive);
    }

    std::vector<SpikyBush> bushes_;
    std::vector<Spike> spikes_;
    ClipTable clips_;
    float gravity_ = kDefaultZoneGravity;
};

}  // namespace hpvr::quest::creature_sys
