#pragma once

// One entry point for the map 6-12 creature and hazard controllers:
// census -> configs (LoadCreatureCensus), then a CreatureDirector that owns
// every field, routes spells / events / ticks and returns Effects and Poses.
// Unreal units (see quest_creature_common.h).
//
// Use on the scene side:
//   load:    LoadCreatureCensus(census, zone_of_actor) -> director.Load()
//   spells:  director.ApplySpell(actor, Spell, ctx)        <- Incendio hook
//   events:  director.TriggerActor(ref, ctx) for MapEventGraph actor_trigger
//            and sound effects; director.Trigger(tag, ctx) for direct tags
//   tick:    director.Advance(dt, ctx, zones) ; DrainEffects() ; Poses()
//   collide: director.blockers().ResolvePlayer(...)

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_creature_classes.h"
#include "hpvr/quest_creature_common.h"
#include "hpvr/quest_devils_snare.h"
#include "hpvr/quest_doxie.h"
#include "hpvr/quest_creature_fire_crab.h"
#include "hpvr/quest_gnome_hide.h"
#include "hpvr/quest_hazards.h"
#include "hpvr/quest_spiky_bush.h"
#include "hpvr/quest_tentacula.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::creature_sys {

struct PatrolTrigger {
    std::int32_t actor = 0;
    std::string tag;            // the trigger's own Tag
    std::string event;          // baseChar Tag to retarget
    std::int32_t destination = 0;
};
struct PatrolReroute {
    std::int32_t actor = 0, source = 0, destination = 0;
};

struct SpellTargetInfo {
    std::int32_t actor = 0;
    Vec3 position{};
    float radius = 0, height = 0;
    Spell vulnerable = Spell::None;  // eVulnerableToSpell (auto-aim hint only)
    bool targetable = true;
};

struct CreatureCensus {
    std::vector<TentaculaHeadConfig> heads;
    std::vector<TentaculaRootConfig> roots;
    std::vector<DevilsSnareConfig> snares;
    std::vector<DevilsSnareEncounterConfig> encounters;
    std::vector<SpikyBushConfig> bushes;
    std::vector<DoxieConfig> doxies;
    std::vector<FireCrabConfig> crabs;
    std::vector<GnomeHideConfig> gnomes;
    std::vector<PatrolPoint> patrol_points;
    std::vector<PatrolTrigger> patrol_triggers;
    std::vector<PatrolReroute> reroutes;
    std::vector<PainZoneConfig> pain_zones;
    std::vector<SpecialDamageConfig> special_damage;
    std::vector<BlockerConfig> blockers;
    std::map<std::int32_t, std::string> class_of;   // actor -> folded class
    [[nodiscard]] std::size_t creature_count() const {
        return heads.size() + roots.size() + snares.size() + bushes.size() + doxies.size() + crabs.size() + gnomes.size();
    }
};

// Reads every supported class from the owned map census. `zone_of_actor`
// maps a ZoneInfo actor reference to its BSP zone index (from the topology's
// zone_actor_references); without it pain zones are skipped. Returns false
// (and leaves `output` untouched) on malformed data.
bool LoadCreatureCensus(const wand::Hp1ActorVisualCensus& census, CreatureCensus& output,
                        const std::map<std::int32_t, std::uint8_t>* zone_of_actor = nullptr,
                        std::string* error = nullptr);

class CreatureDirector {
public:
    bool Load(const CreatureCensus& census, std::uint32_t seed = 1);
    void Clear();
    // Per-class owned clip durations (class name folded, e.g. "hog2.doxie1").
    void SetClips(std::string_view folded_class_name, const ClipTable& clips);

    [[nodiscard]] bool Owns(std::int32_t actor) const;
    [[nodiscard]] std::vector<SpellTargetInfo> SpellTargets() const;

    // Incendio-hit hook (and every other spell): returns true when `actor`
    // is a creature this director owns; the projectile is then consumed.
    bool ApplySpell(std::int32_t actor, Spell spell, const Context& context);
    // MapEventGraph actor_trigger / sound effect for `actor`.
    bool TriggerActor(std::int32_t actor, const Context& context);
    // A Tag dispatched outside the graph (cutscene ops, tests).
    bool Trigger(std::string_view tag, const Context& context);
    // ZoneInfo pain reached a creature (fire crabs die in ZonePain).
    bool ActorZonePain(std::int32_t actor);

    void Advance(float seconds, const Context& context, const ZoneSample& harry_zones = {});
    [[nodiscard]] std::vector<Effect> DrainEffects();
    [[nodiscard]] std::vector<Pose> Poses() const;

    [[nodiscard]] Blockers& blockers() { return blockers_; }
    [[nodiscard]] const Blockers& blockers() const { return blockers_; }
    [[nodiscard]] TentaculaField& tentacula() { return tentacula_; }
    [[nodiscard]] DevilsSnareField& snares() { return snares_; }
    [[nodiscard]] SpikyBushField& bushes() { return bushes_; }
    [[nodiscard]] DoxieField& doxies() { return doxies_; }
    [[nodiscard]] FireCrabField& crabs() { return crabs_; }
    [[nodiscard]] GnomeHideField& gnomes() { return gnomes_; }
    [[nodiscard]] PainZones& pain_zones() { return pain_; }
    [[nodiscard]] const SpecialDamage& special_damage() const { return special_; }

    // Checkpoint: defeated / burnt / destroyed actors only (the original
    // saves no AI mid-state either). Transactional restore.
    [[nodiscard]] std::string Serialize() const;
    bool Restore(std::string_view state);

private:
    TentaculaField tentacula_;
    DevilsSnareField snares_;
    SpikyBushField bushes_;
    DoxieField doxies_;
    FireCrabField crabs_;
    GnomeHideField gnomes_;
    PainZones pain_;
    SpecialDamage special_;
    Blockers blockers_;
    std::vector<PatrolTrigger> patrol_triggers_;
    std::vector<PatrolReroute> reroutes_;
    std::vector<PatrolPoint> points_;
    std::map<std::int32_t, std::string> class_of_;
    std::vector<Effect> effects_;
    std::uint64_t fingerprint_ = 0;
};

}  // namespace hpvr::quest::creature_sys
