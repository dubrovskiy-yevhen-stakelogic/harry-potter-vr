#pragma once

// Fire-seed loop for Lev2_fire1 (map 12, "Fireseed Caves"):
//   HPBase.FireSeedPlant  - Flipendo-only; each hit throws 3 seeds, the first
//                           hit sends the plant's Event; wilts after
//                           iNumberHitsToWilt hits (map value 1, default 3).
//   HPBase.FireSeeds      - bounce, cool down, burn Harry while hot, and are
//                           picked up within 70 uu once safe (0.25 s flight).
//   HPBase.FireSeedTrigger- relative counter: the first touch snapshots the
//                           seed count; the Event fires once N more seeds were
//                           collected, then the trigger is gone.
// All positions are Unreal units in the map's own frame. The class does not
// render, play audio or apply damage; Step() reports those for the caller.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_fire1_census.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::fireseed {

using Vec3 = fire1::census::Vec3;

// FireSeeds class defaults from HPBase.u. The unlabelled 10.0 before fTemperatureSafeToTouch is
// fTemperature, the first declared var.
struct Tuning {
    float temperature = 10.0F;          // fTemperature class default (HPBase.u)
    float safe_to_touch = 5.0F;         // fTemperatureSafeToTouch class default (HPBase.u)
    float pickup_radius = 70.0F;        // FireSeeds.landedstate (authored constant)
    float hot_radius = 70.0F;           // same radius burns while hot
    float pickup_flight = 0.25F;        // fPickupFlyTime (authored constant)
    std::uint32_t min_speed = 50;       // iMinInitialVelocity class default (HPBase.u)
    std::uint32_t max_speed = 200;      // iMaxInitialVelocity class default (HPBase.u)
    std::uint32_t seed_damage = 5;      // iDamage class default (HPBase.u)
    std::uint32_t bump_damage = 5;      // FireSeedPlant.iBumpDamage class default
    std::uint32_t hits_to_wilt = 3;     // FireSeedPlant.iNumberHitsToWilt class default
    std::uint32_t seeds_per_hit = 3;    // GenerateSeeds spawns three
    float gravity = -950.0F;            // UE1 default zone gravity
    float hurt_cooldown = 1.0F;         // stands in for Harry's 'hit' state
    float plant_radius = 40.0F;         // used when CollisionRadius is not serialized
    float seed_radius = 8.0F;
    float player_radius = 20.0F;
    float player_half_height = 42.0F;
    float trigger_radius = 40.0F;       // Engine.Trigger default collision
    float trigger_height = 40.0F;
};

struct Plant {
    std::int32_t actor{};
    Vec3 location{};
    std::string event;
    float radius{};
    std::uint32_t hits_remaining{};
    bool first_hit{true};
    [[nodiscard]] bool wilted() const { return hits_remaining == 0; }
};

enum class SeedState : std::uint8_t { flying, landed, pickup };

struct Seed {
    std::int32_t plant{};
    Vec3 position{}, velocity{};
    float temperature{}, age{}, flight{};
    SeedState state{SeedState::flying};
    std::uint32_t serial{};  // stable id for the attached FX; not saved
    [[nodiscard]] bool hot(const Tuning& t) const { return temperature >= t.safe_to_touch; }
};

struct CountTrigger {
    std::int32_t actor{};
    Vec3 location{};
    float radius{}, height{};
    std::uint32_t required{};
    std::uint32_t snapshot{};
    std::string event;
    bool once{true}, armed{}, fired{};
};

struct WorldSound {
    std::string name;  // HPSounds package-relative name
    Vec3 position{};
};

struct StepResult {
    std::uint32_t damage{};
    std::uint32_t collected{};
    std::vector<std::string> events;  // folded tags for MapEventGraph::Dispatch
    std::vector<WorldSound> sounds;
};

// Returns the walkable floor height under a point, or nullopt when there is
// none (the seed then keeps falling until the safety floor).
using GroundProbe = std::function<std::optional<float>(const Vec3&)>;

class Field {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, const Tuning& tuning = {});
    [[nodiscard]] bool IsPlant(std::int32_t actor) const;
    [[nodiscard]] bool Targetable(std::int32_t actor) const;
    [[nodiscard]] bool IsTrigger(std::int32_t actor) const;
    // Flipendo hit. Returns false for unknown or wilted plants. The plant's
    // Event (first hit only) is appended to *events when given.
    bool Flipendo(std::int32_t plant, std::vector<std::string>* events = nullptr,
                  std::vector<WorldSound>* sounds = nullptr);
    // Explicit trigger touch (Step also touches by proximity).
    bool Touch(std::int32_t trigger);
    StepResult Step(float seconds, const Vec3& player, const GroundProbe& ground, bool cinematic = false);

    [[nodiscard]] std::uint32_t seed_count() const { return count_; }
    // Carry-over from the travel inventory (baseHarry.iFireSeedCount).
    void SetSeedCount(std::uint32_t count) { count_ = count; }
    [[nodiscard]] std::uint32_t available_seeds() const;
    [[nodiscard]] const std::vector<Plant>& plants() const { return plants_; }
    [[nodiscard]] const std::vector<Seed>& seeds() const { return seeds_; }
    [[nodiscard]] const std::vector<CountTrigger>& triggers() const { return triggers_; }
    [[nodiscard]] const Tuning& tuning() const { return tuning_; }

    [[nodiscard]] std::string Save() const;
    // Transactional: a malformed or foreign state leaves the field unchanged.
    bool Restore(std::string_view state);

private:
    Plant* FindPlant(std::int32_t actor);
    Tuning tuning_;
    std::vector<Plant> plants_;
    std::vector<Seed> seeds_;
    std::vector<CountTrigger> triggers_;
    fire1::census::Random random_;
    std::uint32_t count_{};
    std::uint32_t serial_{};
    float hurt_{};
    bool loaded_{};
};

}  // namespace hpvr::quest::fireseed
