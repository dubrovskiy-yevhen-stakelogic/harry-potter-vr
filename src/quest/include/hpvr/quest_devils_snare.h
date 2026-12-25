#pragma once

// Hog2.DevilsSnare plants plus Hog2.DevilsSnareEncounter (timer vine and the
// defeat relay). Unreal units (see quest_creature_common.h).
//
// Plant cycle: Growing ('extend' at fGrowSpeedMultiplier*fOverAllSnareSpeed,
// the very first grow starts at a random 10-90 % frame) -> Incendio ->
// Receding (random DS_Hit_01..07, 'retract' from the current growth at
// fRecedeSpeedMultiplier*fOverAllSnareSpeed, then 'hold') -> win check ->
// Wilted (fWiltedTime/fOverAllSnareSpeed, Incendio restarts the timer) ->
// Growing. When a plant finishes receding while every other plant is
// already Wilted, all plants become WiltedForGood and every encounter sends
// TrigEventWhenDefeated (VinesDown on Lev2_Inc_A).
//
// The encounter's kill timer only runs after its own Trigger(); Lev2_Inc_A
// never emits that event. The original calls StopBossEncounter on defeat
// even when no encounter was started; this port only stops one it started.

#include "hpvr/quest_creature_common.h"

namespace hpvr::quest::creature_sys {

struct DevilsSnareConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    float overall_speed = 0.75F, grow_speed = 0.2F, recede_speed = 0.4F, wilted_time = 15;
    bool target_only_when_fully_grown = false;
    // Lev2_Inc_A instances serialize 50.1 / 193.1 (a ~386 uu tall vine);
    // the fallback is used only when the map leaves them unset.
    float collision_radius = 48, collision_height = 64;
};

struct DevilsSnareEncounterConfig {
    std::int32_t actor = 0;
    Vec3 position{};
    std::string tag, defeated_event;  // TrigEventWhenDefeated
    float time_limit = 30;
    bool slave = false, randomize_plants = true;
};

enum class SnarePhase : std::uint8_t { Growing, Grown, Receding, Wilted, WiltedForGood };

struct DevilsSnarePlant {
    DevilsSnareConfig config;
    SnarePhase phase = SnarePhase::Growing;
    float growth = 0;        // 0 = retracted, 1 = fully extended
    float wilted_timer = 0, tick = 0;
    bool did_first_grow = false, targetable = true;
};

struct DevilsSnareEncounter {
    DevilsSnareEncounterConfig config;
    bool growing = false, defeated = false, started_boss = false;
    float clock = 0, timer = 0;
};

class DevilsSnareField {
public:
    void Clear() { plants_.clear(); encounters_.clear(); defeated_ = false; }
    // Plant (extend/retract) and encounter ('grow' timer) clips are separate.
    void SetClips(ClipTable clips) { plant_clips_ = clips; encounter_clips_ = std::move(clips); }
    void SetPlantClips(ClipTable clips) { plant_clips_ = std::move(clips); }
    void SetEncounterClips(ClipTable clips) { encounter_clips_ = std::move(clips); }
    void AddPlant(const DevilsSnareConfig& config) {
        DevilsSnarePlant plant;
        plant.config = config;
        plants_.push_back(plant);
    }
    void AddEncounter(const DevilsSnareEncounterConfig& config) {
        DevilsSnareEncounter encounter;
        encounter.config = config;
        encounters_.push_back(encounter);
    }
    // DevilsSnareEncounter.PostBeginPlay: optionally shuffle the tuning of the
    // first five plants among themselves. Call once after all Add* calls.
    void Begin(std::uint32_t seed) {
        rng_ = Rng(seed);
        for (const auto& e : encounters_) {
            if (e.config.slave || !e.config.randomize_plants) continue;
            const std::size_t count = std::min<std::size_t>(5, plants_.size());
            std::vector<DevilsSnareConfig> tuning;
            for (std::size_t i = 0; i < count; ++i) tuning.push_back(plants_[i].config);
            std::vector<std::size_t> slots(count, count);
            for (std::size_t i = 0; i < count; ++i) {
                std::size_t slot = 0;
                do { slot = static_cast<std::size_t>(rng_.Rand(static_cast<int>(count))); } while (slots[slot] != count);
                slots[slot] = i;
            }
            for (std::size_t slot = 0; slot < count; ++slot) {
                auto& target = plants_[slots[slot]].config;
                const auto& source = tuning[slot];
                target.grow_speed = source.grow_speed;
                target.recede_speed = source.recede_speed;
                target.wilted_time = source.wilted_time;
                target.overall_speed = source.overall_speed;
            }
        }
    }

    [[nodiscard]] bool OwnsPlant(std::int32_t actor) const { return Find(actor) != nullptr; }

    bool ApplySpell(std::int32_t actor, Spell spell, std::vector<Effect>& out) {
        auto* plant = Find(actor);
        if (!plant) return false;
        if (spell != Spell::Incendio || !plant->targetable) return true;
        switch (plant->phase) {
            case SnarePhase::Growing: case SnarePhase::Grown: StartReceding(*plant, out); break;
            case SnarePhase::Wilted: plant->wilted_timer = 0; plant->tick = 0; break;
            case SnarePhase::Receding: case SnarePhase::WiltedForGood: break;
        }
        return true;
    }

    // Event reached an encounter's Tag: start the kill-timer vine.
    bool Trigger(std::string_view tag, std::vector<Effect>& out) {
        bool any = false;
        for (auto& e : encounters_) {
            if (tag.empty() || e.config.tag != tag || e.defeated) continue;
            any = true;
            if (!e.config.slave && !e.started_boss) {
                e.started_boss = true;
                out.push_back({EffectKind::BossEncounter, e.config.actor, 1, "", e.config.position});
            }
            e.growing = true;
            e.clock = 0;
        }
        return any;
    }

    void Advance(float seconds, std::vector<Effect>& out) {
        if (!std::isfinite(seconds) || seconds <= 0) return;
        seconds = std::min(seconds, 0.25F);
        for (auto& plant : plants_) AdvancePlant(plant, seconds, out);
        for (auto& e : encounters_) {
            if (!e.growing || e.defeated) continue;
            e.clock += seconds;
            e.timer += seconds;
            // Timer() polls once per second; death at 97.5 % of 'grow'.
            while (e.timer >= 1.0F) {
                e.timer -= 1.0F;
                const float length = encounter_clips_.Get("grow", std::max(1.0F, e.config.time_limit));
                if (!e.config.slave && e.clock / length > 0.975F) {
                    out.push_back({EffectKind::KillHarry, e.config.actor, 0, "", e.config.position});
                    e.growing = false;
                    break;
                }
            }
        }
    }

    void Poses(std::vector<Pose>& out) const {
        for (const auto& plant : plants_) {
            Pose pose;
            pose.actor = plant.config.actor;
            pose.position = plant.config.position;
            pose.targetable = plant.targetable && plant.phase != SnarePhase::WiltedForGood;
            switch (plant.phase) {
                case SnarePhase::Growing: pose.clip = "extend"; pose.loop = false;
                    pose.clip_rate = plant.config.grow_speed * plant.config.overall_speed; break;
                case SnarePhase::Grown: pose.clip = "idle"; break;
                case SnarePhase::Receding: pose.clip = "retract"; pose.loop = false;
                    pose.clip_rate = plant.config.recede_speed * plant.config.overall_speed; break;
                case SnarePhase::Wilted: case SnarePhase::WiltedForGood: pose.clip = "hold"; break;
            }
            out.push_back(std::move(pose));
        }
    }

    [[nodiscard]] bool defeated() const { return defeated_; }
    [[nodiscard]] const std::vector<DevilsSnarePlant>& plants() const { return plants_; }
    [[nodiscard]] std::vector<DevilsSnarePlant>& mutable_plants() { return plants_; }
    [[nodiscard]] const std::vector<DevilsSnareEncounter>& encounters() const { return encounters_; }
    [[nodiscard]] std::vector<DevilsSnareEncounter>& mutable_encounters() { return encounters_; }

    // Checkpoint restore of a finished room: plants stay down, no events.
    void RestoreDefeated() {
        defeated_ = true;
        for (auto& plant : plants_) { plant.phase = SnarePhase::WiltedForGood; plant.growth = 0; }
        for (auto& e : encounters_) { e.defeated = true; e.growing = false; }
    }

private:
    DevilsSnarePlant* Find(std::int32_t actor) {
        for (auto& plant : plants_) if (plant.config.actor == actor) return &plant;
        return nullptr;
    }
    const DevilsSnarePlant* Find(std::int32_t actor) const {
        for (const auto& plant : plants_) if (plant.config.actor == actor) return &plant;
        return nullptr;
    }
    float Rate(float multiplier, const DevilsSnareConfig& c) const {
        const float rate = multiplier * c.overall_speed;
        return std::isfinite(rate) && rate > 1e-4F ? rate : 1.0F;
    }
    void StartReceding(DevilsSnarePlant& plant, std::vector<Effect>& out) {
        static constexpr std::array<std::string_view, 7> hits{
            "HPSounds.critters_sfx.DS_Hit_01", "HPSounds.critters_sfx.DS_Hit_02", "HPSounds.critters_sfx.DS_Hit_03",
            "HPSounds.critters_sfx.DS_Hit_04", "HPSounds.critters_sfx.DS_Hit_05_Long", "HPSounds.critters_sfx.DS_Hit_06",
            "HPSounds.critters_sfx.DS_Hit_07"};
        if (plant.config.target_only_when_fully_grown) plant.targetable = false;
        PushSound(out, plant.config.actor, hits[static_cast<std::size_t>(rng_.Rand(7))], plant.config.position);
        plant.phase = SnarePhase::Receding;
    }
    void AdvancePlant(DevilsSnarePlant& plant, float seconds, std::vector<Effect>& out) {
        const auto& c = plant.config;
        switch (plant.phase) {
            case SnarePhase::Growing: {
                if (!plant.did_first_grow) {
                    plant.did_first_grow = true;
                    plant.growth = std::max(plant.growth, 0.1F + rng_.FRand() * 0.8F);
                }
                const float length = plant_clips_.Get("extend") / Rate(c.grow_speed, c);
                plant.growth += seconds / length;
                if (plant.growth >= 1) { plant.growth = 1; plant.targetable = true; plant.phase = SnarePhase::Grown; }
                break;
            }
            case SnarePhase::Grown: break;
            case SnarePhase::Receding: {
                const float length = plant_clips_.Get("retract") / Rate(c.recede_speed, c);
                plant.growth -= seconds / length;
                if (plant.growth <= 0) {
                    plant.growth = 0;
                    if (CheckForWin(plant, out)) return;
                    plant.phase = SnarePhase::Wilted;
                    plant.wilted_timer = 0;
                    plant.tick = 0;
                }
                break;
            }
            case SnarePhase::Wilted: {
                plant.tick += seconds;
                while (plant.tick >= 0.1F) {
                    plant.tick -= 0.1F;
                    plant.wilted_timer += 0.1F;
                    if (plant.wilted_timer >= c.wilted_time / std::max(1e-3F, c.overall_speed)) {
                        plant.phase = SnarePhase::Growing;
                        break;
                    }
                }
                break;
            }
            case SnarePhase::WiltedForGood: break;
        }
    }
    bool CheckForWin(const DevilsSnarePlant& self, std::vector<Effect>& out) {
        for (const auto& other : plants_)
            if (&other != &self && other.phase != SnarePhase::Wilted) return false;
        defeated_ = true;
        for (auto& plant : plants_) plant.phase = SnarePhase::WiltedForGood;
        for (auto& e : encounters_) {
            if (e.defeated) continue;
            e.defeated = true;
            e.growing = false;
            if (e.started_boss) {
                out.push_back({EffectKind::BossEncounter, e.config.actor, 0, "", e.config.position});
                e.started_boss = false;
            }
            if (!e.config.slave && !e.config.defeated_event.empty())
                out.push_back({EffectKind::TriggerEvent, e.config.actor, 0, e.config.defeated_event, e.config.position});
        }
        out.push_back({EffectKind::Defeated, self.config.actor, 0, "devilssnare", self.config.position});
        return true;
    }

    std::vector<DevilsSnarePlant> plants_;
    std::vector<DevilsSnareEncounter> encounters_;
    ClipTable plant_clips_, encounter_clips_;
    Rng rng_;
    bool defeated_ = false;
};

}  // namespace hpvr::quest::creature_sys
