// Snapes_Office (campaign map 29): level check, bean barrage, screen fade.
#include "hpvr/quest_snapes_office.h"

#include "hpvr/quest_census_props.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <unordered_map>

namespace hpvr::quest::ending {
namespace {
bool Fail(std::string* error, std::string text) {
    if (error) *error = std::move(text);
    return false;
}
}  // namespace

bool LoadEndingLevel(const wand::Hp1ActorVisualCensus& census, EndingLevel& out, std::string* error) {
    EndingLevel level;
    level.plan = flow::InspectEndingMap(census);
    if (!level.plan.ok) return Fail(error, "ending map: " + level.plan.error);
    for (const auto& a : census.actors) {
        const auto cls = census::Fold(a.qualified_class_name);
        const auto tag = census::Fold(a.tag);
        if (cls == "tut1.cutsnape") level.snape = a.actor_reference;
        else if (cls == "tut1.tut1fred") level.fred = a.actor_reference;
        else if (cls == "harrypotter.george") level.george = a.actor_reference;
        else if (cls == "engine.dispatcher") ++level.dispatchers;
        else if (cls == "engine.musicevent") ++level.music_events;
        else if (cls == "hpbase.cutscene") {
            ++level.cutscenes;
            if (a.actor_reference == level.plan.entry_cutscene) level.delay_level_fade_in = census::Bool(a, "bDelayLevelFadeIn", false);
        } else if (cls == "engine.mover") {
            if (tag == "beaneverest") level.bean_pile = a.actor_reference;
            if (tag.starts_with("cabinetdoors")) ++level.cabinet_doors;
        }
    }
    for (auto& s : spawn_visuals::LoadSpawners(census))
        if (s.kind == spawn_visuals::SpawnKind::bean && s.directional) {
            level.bean_of[s.actor] = level.beans.size();
            level.beans.push_back(std::move(s));
        }
    if (!level.snape || !level.fred || !level.george) return Fail(error, "ending map: CutSnape, Tut1Fred or george is missing");
    if (level.beans.size() != kBeanSpawnerCount)
        return Fail(error, "ending map: expected 40 directional bean spawners, found " + std::to_string(level.beans.size()));
    if (!level.bean_pile) return Fail(error, "ending map: the BeanEverest mover is missing");
    out = std::move(level);
    return true;
}

spawn_visuals::FloorProbe CachedFloorProbe(spawn_visuals::FloorProbe probe) {
    if (!probe) return probe;
    auto cache = std::make_shared<std::unordered_map<std::uint64_t, std::optional<float>>>();
    return [probe = std::move(probe), cache](const spawn_visuals::Vec3& p) -> std::optional<float> {
        if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2])) return std::nullopt;
        const auto cell = [](float v, float size) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(v / size)) & 0x1fffff); };
        const std::uint64_t key = cell(p[0], 8) | cell(p[1], 8) << 21U | cell(p[2], 16) << 42U;
        if (const auto hit = cache->find(key); hit != cache->end()) return hit->second;
        // Probe the cell's top centre so every point inside it sees the same floor.
        const spawn_visuals::Vec3 centre{(std::floor(p[0] / 8) + .5F) * 8, (std::floor(p[1] / 8) + .5F) * 8, (std::floor(p[2] / 16) + 1) * 16};
        auto z = probe(centre);
        if (z && *z > p[2]) z = probe(p);  // a ledge inside the cell above this point: probe exactly
        if (cache->size() < 65536) cache->emplace(key, z);
        return z;
    };
}

void BeanBarrage::Load(const EndingLevel& level, std::uint32_t seed) {
    *this = {};
    spawners_ = level.beans;
    bean_of_ = level.bean_of;
    state_ = seed ? seed : 0x9e3779b9U;
}
bool BeanBarrage::Trigger(std::int32_t spawner, const spawn_visuals::FloorProbe& floor, const spawn_visuals::WallProbe* wall) {
    const auto found = bean_of_.find(spawner);
    if (found == bean_of_.end()) return false;
    state_ ^= state_ << 13U; state_ ^= state_ >> 17U; state_ ^= state_ << 5U;  // Rand(64)
    const auto& s = spawners_[found->second];
    BeanFlight bean;
    bean.serial = ++serial_;
    bean.spawner = spawner;
    bean.arc = spawn_visuals::BuildSpawnArc(s, state_ % 64U, floor, spawn_visuals::kDefaultZoneGravity, kBeanFlightSeconds, 20.0F, wall);
    bean.start_yaw = s.rotation[1];
    if (flights_.size() >= kMaximumBeans) {
        // Recycle the oldest bean that has come to rest (else the oldest one).
        auto oldest = std::ranges::find_if(flights_, [](const BeanFlight& f) { return f.age >= f.arc.duration; });
        flights_.erase(oldest == flights_.end() ? flights_.begin() : oldest);
    }
    flights_.push_back(std::move(bean));
    ++spawned_;
    ++per_spawner_[spawner];
    return true;
}
void BeanBarrage::Advance(float seconds, std::vector<BeanBounce>* bounces) {
    if (!std::isfinite(seconds) || seconds <= 0) return;
    for (auto& f : flights_) {
        f.age = std::min(f.age + seconds, 3600.0F);
        while (f.bounces_played < f.arc.bounces.size() && f.arc.bounces[f.bounces_played].time <= f.age) {
            const auto& b = f.arc.bounces[f.bounces_played++];
            if (bounces && b.sound) bounces->push_back({f.spawner, b.position});
        }
    }
}
unsigned BeanBarrage::spawned_by(std::int32_t spawner) const {
    const auto found = per_spawner_.find(spawner);
    return found == per_spawner_.end() ? 0U : found->second;
}

}  // namespace hpvr::quest::ending
