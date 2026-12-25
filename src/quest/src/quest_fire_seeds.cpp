#include "hpvr/quest_fire_seeds.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace hpvr::quest::fireseed {
namespace {
using namespace fire1::census;
constexpr std::size_t kMaximumPlants = 64;
constexpr std::size_t kMaximumTriggers = 32;
constexpr std::size_t kMaximumSeeds = 256;
constexpr float kPi = 3.14159265358979323846F;
constexpr float kSafetyFloor = -65536.0F;
constexpr float kRestSpeed = 40.0F;
constexpr float kMaximumStep = 0.1F;
constexpr std::uint32_t kMaximumSeedCount = 100000;

// FireSeedPlant.GenerateSeeds spawns three seeds at these offsets and uses
// the same vector as launch direction.
constexpr std::array<Vec3, 3> kSpawnOffsets{{{20, 20, 60}, {-20, -20, 60}, {-20, 20, 60}}};

bool InsideCylinder(const Vec3& point, const Vec3& centre, float radius, float half_height) {
    return DistanceXY(point, centre) <= radius && std::abs(point[2] - centre[2]) <= half_height;
}
}  // namespace

bool Field::Load(const wand::Hp1ActorVisualCensus& census, const Tuning& tuning) {
    if (census.status != wand::Hp1ProfileStatus::ok || tuning.min_speed > tuning.max_speed ||
        tuning.safe_to_touch > tuning.temperature || tuning.seeds_per_hit == 0 || tuning.seeds_per_hit > kSpawnOffsets.size())
        return false;
    Field field;
    field.tuning_ = tuning;
    for (const auto& actor : census.actors) {
        const auto cls = Fold(actor.qualified_class_name);
        const auto location = Location(actor);
        if (cls != "hpbase.fireseedplant" && cls != "hpbase.fireseedtrigger") continue;
        if (actor.actor_reference <= 0 || !Finite(location)) return false;
        if (cls == "hpbase.fireseedplant") {
            if (field.plants_.size() >= kMaximumPlants) return false;
            Plant plant;
            plant.actor = actor.actor_reference;
            plant.location = location;
            plant.event = Fold(actor.event) == "none" ? std::string{} : Fold(actor.event);
            plant.radius = actor.collision_radius_serialized && actor.collision_radius > 0 && actor.collision_radius < 2048
                ? actor.collision_radius : tuning.plant_radius;
            plant.hits_remaining = Integer(actor, "iNumberHitsToWilt", tuning.hits_to_wilt, 64);
            field.plants_.push_back(std::move(plant));
        } else {
            if (field.triggers_.size() >= kMaximumTriggers) return false;
            CountTrigger trigger;
            trigger.actor = actor.actor_reference;
            trigger.location = location;
            trigger.radius = actor.collision_radius_serialized && actor.collision_radius > 0 && actor.collision_radius < 8192
                ? actor.collision_radius : tuning.trigger_radius;
            trigger.height = actor.collision_height_serialized && actor.collision_height > 0 && actor.collision_height < 8192
                ? actor.collision_height : tuning.trigger_height;
            trigger.required = Integer(actor, "iNumSeedsToCollect", 0, 4096);
            trigger.event = Fold(actor.event) == "none" ? std::string{} : Fold(actor.event);
            trigger.once = Boolean(actor, "bTriggerOnceOnly", false);
            field.triggers_.push_back(std::move(trigger));
        }
    }
    field.random_.state ^= static_cast<std::uint32_t>(field.plants_.size() * 2654435761U);
    if (field.random_.state == 0) field.random_.state = 1;
    field.loaded_ = true;
    *this = std::move(field);
    return true;
}

Plant* Field::FindPlant(std::int32_t actor) {
    const auto found = std::ranges::find(plants_, actor, &Plant::actor);
    return found == plants_.end() ? nullptr : &*found;
}
bool Field::IsPlant(std::int32_t actor) const { return std::ranges::find(plants_, actor, &Plant::actor) != plants_.end(); }
bool Field::Targetable(std::int32_t actor) const {
    const auto found = std::ranges::find(plants_, actor, &Plant::actor);
    return found != plants_.end() && !found->wilted();
}
bool Field::IsTrigger(std::int32_t actor) const {
    return std::ranges::find(triggers_, actor, &CountTrigger::actor) != triggers_.end();
}
std::uint32_t Field::available_seeds() const {
    std::uint32_t total = static_cast<std::uint32_t>(seeds_.size());
    for (const auto& plant : plants_) total += plant.hits_remaining * tuning_.seeds_per_hit;
    return total;
}

bool Field::Flipendo(std::int32_t actor, std::vector<std::string>* events, std::vector<WorldSound>* sounds) {
    auto* plant = FindPlant(actor);
    // bProjTarget is cleared when the plant wilts, so later spells pass by.
    if (!loaded_ || !plant || plant->wilted() || seeds_.size() + tuning_.seeds_per_hit > kMaximumSeeds) return false;
    if (plant->first_hit) {
        plant->first_hit = false;
        if (events && !plant->event.empty()) events->push_back(plant->event);
    }
    for (std::uint32_t i = 0; i < tuning_.seeds_per_hit; ++i) {
        const auto& offset = kSpawnOffsets[i];
        Seed seed;
        seed.plant = actor;
        seed.position = {plant->location[0] + offset[0], plant->location[1] + offset[1], plant->location[2] + offset[2]};
        // Flying.BeginState: yaw of Direction jittered by up to +-2000 units,
        // pitch dropped by normal(vector(yaw-only)), then z = 30 + Rand(100).
        const float yaw = std::atan2(offset[1], offset[0]) +
            (static_cast<float>(random_.Below(4000)) - 2000.0F) * (2 * kPi / 65536.0F);
        const float speed = static_cast<float>(tuning_.min_speed + random_.Below(tuning_.max_speed - tuning_.min_speed));
        // rotator(Direction) keeps the upward pitch, so the horizontal share is cos(pitch).
        const float pitch = std::atan2(offset[2], std::hypot(offset[0], offset[1]));
        seed.velocity = {std::cos(yaw) * std::cos(pitch) * speed, std::sin(yaw) * std::cos(pitch) * speed,
                         30.0F + static_cast<float>(random_.Below(100))};
        seed.temperature = tuning_.temperature;
        seed.serial = ++serial_;
        seeds_.push_back(seed);
    }
    if (plant->hits_remaining > 0) --plant->hits_remaining;
    if (sounds) sounds->push_back({"hub2_sfx.fireseed_seeds_fly", plant->location});
    return true;
}

bool Field::Touch(std::int32_t actor) {
    const auto found = std::ranges::find(triggers_, actor, &CountTrigger::actor);
    if (found == triggers_.end() || found->armed || found->fired) return false;
    // FireSeedTrigger.Activate snapshots iFireSeedCount; bTriggerOnceOnly
    // disables collision afterwards, so the snapshot is never retaken.
    found->armed = true;
    found->snapshot = count_;
    return true;
}

StepResult Field::Step(float seconds, const Vec3& player, const GroundProbe& ground, bool cinematic) {
    StepResult result;
    if (!loaded_ || !std::isfinite(seconds) || seconds <= 0 || !Finite(player)) return result;
    seconds = std::min(seconds, 1.0F);
    hurt_ = std::max(0.0F, hurt_ - seconds);
    const auto hurt = [&](std::uint32_t damage, const Vec3& where, const char* sound) {
        if (cinematic || hurt_ > 0 || damage == 0) return;
        result.damage += damage;
        hurt_ = tuning_.hurt_cooldown;
        if (sound) result.sounds.push_back({sound, where});
    };
    for (auto& trigger : triggers_) {
        if (!trigger.armed && !trigger.fired && !cinematic &&
            InsideCylinder(player, trigger.location, trigger.radius + tuning_.player_radius,
                           trigger.height + tuning_.player_half_height)) (void)Touch(trigger.actor);
    }
    for (const auto& plant : plants_) {
        // FireSeedPlant.Bump: touching the plant (wilted or not) burns Harry.
        if (InsideCylinder(player, plant.location, plant.radius + tuning_.player_radius,
                           tuning_.player_half_height + plant.radius)) hurt(tuning_.bump_damage, plant.location, nullptr);
    }
    // Sub-step so bounce behaviour does not depend on the display refresh rate.
    float remaining = seconds;
    while (remaining > 0.000001F) {
        const float dt = std::min(remaining, kMaximumStep);
        remaining -= dt;
        for (auto& seed : seeds_) {
            seed.age += dt;
            if (seed.state == SeedState::flying) {
                seed.velocity[2] += tuning_.gravity * dt;
                const Vec3 next{seed.position[0] + seed.velocity[0] * dt, seed.position[1] + seed.velocity[1] * dt,
                                seed.position[2] + seed.velocity[2] * dt};
                const auto floor_height = ground ? ground(seed.position) : std::optional<float>{};
                const float floor = floor_height && std::isfinite(*floor_height) ? *floor_height : kSafetyFloor;
                seed.position = next;
                if (seed.position[2] <= floor) {
                    seed.position[2] = floor;
                    if (std::abs(seed.velocity[2]) < kRestSpeed) {
                        seed.velocity = {0, 0, 0};
                    } else {
                        // HitWall halves the speed, then mirrors it on the surface normal.
                        seed.velocity = {seed.velocity[0] * 0.5F, seed.velocity[1] * 0.5F, -seed.velocity[2] * 0.5F};
                        result.sounds.push_back({"hub2_sfx.fireseed_seeds_bounce", seed.position});
                    }
                }
                // Flying: lands once it stops moving (< 0.25 uu per retail tick)
                // and has flown for at least 1 s. Judged only at rest on the
                // floor so a slow apex never counts at high refresh rates.
                const bool resting = seed.position[2] <= floor && seed.velocity == Vec3{0, 0, 0};
                if (seed.age >= 1.0F && resting) {
                    seed.state = SeedState::landed;
                    seed.velocity = {0, 0, 0};
                } else if (!cinematic && Distance(seed.position, player) <= tuning_.seed_radius + tuning_.player_radius + 8) {
                    hurt(tuning_.seed_damage, seed.position, nullptr);
                }
            } else if (seed.state == SeedState::landed) {
                seed.temperature -= dt;
                const bool near = !cinematic && Distance(seed.position, player) < tuning_.pickup_radius;
                if (!seed.hot(tuning_)) {
                    if (near) {
                        seed.state = SeedState::pickup;
                        seed.flight = tuning_.pickup_flight;
                        result.sounds.push_back({"magic_sfx.fireseed_pickup2", seed.position});
                    }
                } else if (near) {
                    hurt(tuning_.seed_damage, seed.position, "magic_sfx.fireseed_hot");
                }
            } else {
                // pickupSeed: flies to the camera in fPickupFlyTime, then AddSeeds(1).
                const float fraction = seed.flight > dt ? dt / seed.flight : 1.0F;
                for (unsigned axis = 0; axis < 3; ++axis)
                    seed.position[axis] += (player[axis] - seed.position[axis]) * fraction;
                seed.flight -= dt;
            }
        }
        const auto before = seeds_.size();
        std::erase_if(seeds_, [](const Seed& seed) { return seed.state == SeedState::pickup && seed.flight <= 0; });
        const auto picked = static_cast<std::uint32_t>(before - seeds_.size());
        count_ = std::min(kMaximumSeedCount, count_ + picked);
        result.collected += picked;
    }
    // FireSeedTrigger.Active.Tick fires once the relative target is met.
    for (auto& trigger : triggers_) {
        if (!trigger.armed || trigger.fired || count_ < trigger.required + trigger.snapshot) continue;
        trigger.fired = true;
        if (!trigger.event.empty()) result.events.push_back(trigger.event);
    }
    return result;
}

std::string Field::Save() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "FS1 " << count_ << ' ' << random_.state << ' ' << hurt_ << ' ' << plants_.size();
    for (const auto& plant : plants_) out << ' ' << plant.actor << ' ' << plant.hits_remaining << ' ' << plant.first_hit;
    out << ' ' << triggers_.size();
    for (const auto& trigger : triggers_)
        out << ' ' << trigger.actor << ' ' << trigger.armed << ' ' << trigger.fired << ' ' << trigger.snapshot;
    out << ' ' << seeds_.size();
    for (const auto& seed : seeds_) {
        out << ' ' << seed.plant << ' ' << static_cast<unsigned>(seed.state);
        for (const auto v : seed.position) out << ' ' << v;
        for (const auto v : seed.velocity) out << ' ' << v;
        out << ' ' << seed.temperature << ' ' << seed.age << ' ' << seed.flight;
    }
    return out.str();
}

bool Field::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > 65536) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string magic;
    Field next = *this;
    std::size_t plants = 0, triggers = 0, seeds = 0;
    if (!(in >> magic >> next.count_ >> next.random_.state >> next.hurt_ >> plants) || magic != "FS1" ||
        plants != plants_.size() || next.count_ > kMaximumSeedCount || next.random_.state == 0 ||
        !std::isfinite(next.hurt_) || next.hurt_ < 0 || next.hurt_ > 60) return false;
    for (auto& plant : next.plants_) {
        std::int32_t actor = 0;
        std::uint32_t hits = 0;
        bool first = false;
        if (!(in >> actor >> hits >> first) || actor != plant.actor || hits > 64) return false;
        plant.hits_remaining = hits;
        plant.first_hit = first;
    }
    if (!(in >> triggers) || triggers != triggers_.size()) return false;
    for (auto& trigger : next.triggers_) {
        std::int32_t actor = 0;
        if (!(in >> actor >> trigger.armed >> trigger.fired >> trigger.snapshot) || actor != trigger.actor ||
            trigger.snapshot > kMaximumSeedCount) return false;
    }
    if (!(in >> seeds) || seeds > kMaximumSeeds) return false;
    next.seeds_.clear();
    for (std::size_t i = 0; i < seeds; ++i) {
        Seed seed;
        unsigned kind = 0;
        if (!(in >> seed.plant >> kind) || kind > 2 || !next.IsPlant(seed.plant)) return false;
        seed.state = static_cast<SeedState>(kind);
        for (auto& v : seed.position) in >> v;
        for (auto& v : seed.velocity) in >> v;
        if (!(in >> seed.temperature >> seed.age >> seed.flight) || !Finite(seed.position) || !Finite(seed.velocity) ||
            !std::isfinite(seed.temperature) || !std::isfinite(seed.age) || !std::isfinite(seed.flight) ||
            seed.flight > 10 || seed.age < 0) return false;
        seed.serial = ++next.serial_;
        next.seeds_.push_back(seed);
    }
    in >> std::ws;
    if (!in.eof()) return false;
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::fireseed
