#include "hpvr/quest_fire1_level.h"

#include <algorithm>
#include <iomanip>
#include <locale>
#include <sstream>

namespace hpvr::quest::fire1 {
namespace {
using namespace census;

template <class T>
void AppendSounds(std::vector<Sound>& out, const std::vector<T>& in) {
    for (const auto& sound : in) out.push_back({Fold(sound.name), sound.position});
}
std::string Trim(std::string_view text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first, last - first + 1));
}
}  // namespace

std::vector<LevelExit> FindLevelExits(const wand::Hp1ActorVisualCensus& census) {
    std::vector<LevelExit> exits;
    if (census.status != wand::Hp1ProfileStatus::ok) return exits;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hpbase.cutscene") continue;
        for (const auto& p : actor.serialized_properties) {
            const auto name = Fold(p.name);
            if (!p.text_value_serialized || !name.starts_with("cast") || !name.ends_with("script")) continue;
            const auto line = Fold(Trim(p.text_value));
            if (!line.starts_with("changelevel") || line.size() <= 11 || (line[11] != ' ' && line[11] != '\t')) continue;
            auto stem = Trim(std::string_view(line).substr(11));
            if (const auto option = stem.find_first_of("?# \t"); option != std::string::npos) stem.resize(option);
            if (stem.ends_with(".unr")) stem.resize(stem.size() - 4);
            if (const auto slash = stem.find_last_of("/\\"); slash != std::string::npos) stem.erase(0, slash + 1);
            if (stem.empty() || stem.size() > 64) continue;
            exits.push_back({actor.actor_reference, ActorTag(actor), stem});
        }
    }
    return exits;
}

bool Level::Load(const wand::Hp1ActorVisualCensus& census, const std::vector<std::int32_t>& zone_actor_references) {
    Level level;
    if (!level.seeds.Load(census) || !level.boulders.Load(census) || !level.crabs.Load(census) ||
        !level.meshes.Load(census) || !level.pain_zones.Load(zone_actor_references, census)) return false;
    level.loaded_ = true;
    *this = std::move(level);
    return true;
}

bool Level::Targetable(std::int32_t actor) const {
    return seeds.Targetable(actor) || boulders.Targetable(actor) || crabs.Targetable(actor);
}

SpellTarget Level::Flipendo(std::int32_t actor, const census::Vec3& player, Frame* frame) {
    if (!loaded_) return SpellTarget::none;
    std::vector<std::string> events;
    std::vector<fireseed::WorldSound> seed_sounds;
    if (seeds.Flipendo(actor, &events, &seed_sounds)) {
        if (frame) {
            frame->dispatch.insert(frame->dispatch.end(), events.begin(), events.end());
            AppendSounds(frame->sounds, seed_sounds);
        }
        return SpellTarget::plant;
    }
    std::vector<boulder::WorldSound> boulder_sounds;
    if (boulders.Flipendo(actor, &boulder_sounds)) {
        if (frame) AppendSounds(frame->sounds, boulder_sounds);
        return SpellTarget::boulder;
    }
    std::vector<firecrab::WorldSound> crab_sounds;
    if (crabs.Flipendo(actor, player, &crab_sounds)) {
        if (frame) AppendSounds(frame->sounds, crab_sounds);
        return SpellTarget::crab;
    }
    return SpellTarget::none;
}

Frame Level::Step(float seconds, const census::Vec3& player, const Probes& probes, bool cinematic) {
    Frame frame;
    if (!loaded_) return frame;
    const auto seed_step = seeds.Step(seconds, player, probes.ground, cinematic);
    frame.damage += seed_step.damage;
    frame.seeds_collected = seed_step.collected;
    frame.dispatch.insert(frame.dispatch.end(), seed_step.events.begin(), seed_step.events.end());
    AppendSounds(frame.sounds, seed_step.sounds);

    auto boulder_step = boulders.Step(seconds, report_boulder_triggers);
    frame.touch = std::move(boulder_step.touched);
    frame.removed.insert(frame.removed.end(), boulder_step.destroyed.begin(), boulder_step.destroyed.end());
    AppendSounds(frame.sounds, boulder_step.sounds);

    firecrab::Probes crab_probes;
    crab_probes.ground = probes.ground;
    crab_probes.line_of_sight = probes.line_of_sight;
    if (probes.zone_at) crab_probes.pain_zone = [&](const census::Vec3& p) { return pain_zones.IsPain(probes.zone_at(p)); };
    const auto crab_step = crabs.Step(seconds, player, crab_probes, cinematic);
    frame.damage += crab_step.damage;
    frame.removed.insert(frame.removed.end(), crab_step.destroyed.begin(), crab_step.destroyed.end());
    AppendSounds(frame.sounds, crab_step.sounds);
    frame.bolt_touches = crab_step.touches;

    // Cutscenes capture Harry; zone pain is held while he is captured.
    // PainTimer runs on the foot zone (Pawn.uc); body and head add depth.
    float rate = 0, depth = 0.4F;
    bool pit = false;
    if (!cinematic && probes.zone_at) {
        const auto foot = probes.zone_at({player[0], player[1], player[2] - harry_collision_height});
        rate = pain_zones.DamagePerSecond(foot);
        if (rate > 0) {
            pit = pain_zones.IsPit(foot);
            depth = pain::Depth(true, pain_zones.IsPain(probes.zone_at(player)),
                                pain_zones.IsPain(probes.zone_at({player[0], player[1], player[2] + harry_eye_height})));
        }
    }
    const auto tick = harry_pain.Step(rate, seconds, depth);
    frame.damage += tick.damage;
    frame.pit_death = tick.ticks > 0 && pit;
    return frame;
}

bool Level::HandleEffect(const MapEventEffect& effect, Frame* frame) {
    if (!loaded_ || effect.kind != MapEventKind::actor_trigger || !meshes.IsSwap(effect.actor_reference)) return false;
    if (const auto target = meshes.Trigger(effect.actor_reference); target && frame) frame->mesh_changed.push_back(*target);
    return true;
}

bool Level::Apply(MapEventGraph& graph, const Frame& frame) {
    bool ok = true;
    for (const auto& tag : frame.dispatch) ok = graph.Dispatch(tag) && ok;
    for (const auto actor : frame.touch) ok = graph.Touch(actor) && ok;
    return ok && graph.healthy();
}

std::string Level::Save() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "F1L1 " << std::quoted(seeds.Save()) << ' ' << std::quoted(boulders.Save()) << ' '
        << std::quoted(crabs.Save()) << ' ' << std::quoted(meshes.Save()) << ' ' << harry_pain.elapsed();
    return out.str();
}

bool Level::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > 262144) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string magic, seed_state, boulder_state, crab_state, mesh_state;
    float pain_elapsed = 0;
    if (!(in >> magic >> std::quoted(seed_state) >> std::quoted(boulder_state) >> std::quoted(crab_state) >>
          std::quoted(mesh_state) >> pain_elapsed) || magic != "F1L1") return false;
    in >> std::ws;
    if (!in.eof()) return false;
    Level next = *this;
    if (!next.seeds.Restore(seed_state) || !next.boulders.Restore(boulder_state) || !next.crabs.Restore(crab_state) ||
        !next.meshes.Restore(mesh_state)) return false;
    next.harry_pain.set_elapsed(pain_elapsed);
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::fire1
