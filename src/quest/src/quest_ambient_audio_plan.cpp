// see hpvr/quest_ambient_audio_plan.h.
#include "hpvr/quest_ambient_audio_plan.h"

#include "hpvr/hp1_package_linker.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_world_audio.h"

#include <algorithm>
#include <cstdint>

namespace hpvr::quest {
namespace {
std::string Fold(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return text;
}
}  // namespace

std::vector<wand::Hp1MpegSound> AuthoredAmbientMpegLoops(
    const std::filesystem::path& data_root, unsigned map_id, std::string* error) {
    std::vector<wand::Hp1MpegSound> result;
    const auto fail = [&](std::string message) {
        if (error != nullptr) *error = std::move(message);
        return std::vector<wand::Hp1MpegSound>{};
    };
    const auto* map = FindQuestMap(map_id);
    if (map == nullptr || !PlaysAuthoredAmbientLoops(map_id)) return result;
    const auto map_package = data_root / std::filesystem::path(std::string(map->package_path));
    const auto census = wand::inspect_hp1_actor_visuals(map_package);
    if (census.status != wand::Hp1ProfileStatus::ok) return fail("actor census: " + census.error);
    std::vector<std::int32_t> references;
    for (const auto& actor : census.actors) {
        if (!actor.location_serialized || !actor.ambient_sound_serialized || actor.ambient_sound_reference >= 0) continue;
        const auto cls = Fold(actor.qualified_class_name);
        // Hub2.QuidditchCrowd extends AmbientSound (Lev2_Quid1 crowds).
        if (cls != "engine.ambientsound" && cls != "engine.particlefx" && cls != "hub2.quidditchcrowd") continue;
        if (std::ranges::find(references, actor.ambient_sound_reference) == references.end())
            references.push_back(actor.ambient_sound_reference);
    }
    if (references.empty()) return result;
    const auto linked = wand::link_hp1_package_graph(data_root, map_package);
    if (linked.status != wand::Hp1PackageLinkStatus::ok) return fail("package link: " + linked.error);
    const auto source = Fold(map_package.stem().string());
    for (const auto reference : references) {
        const auto resolved = std::ranges::find_if(linked.imports, [&](const auto& import) {
            return Fold(import.source_package) == source && import.source_reference == reference &&
                   import.target_kind == wand::Hp1ImportTargetKind::export_object && import.target_reference > 0;
        });
        if (resolved == linked.imports.end()) continue;
        const auto package = std::ranges::find_if(linked.graph.packages, [&](const auto& item) {
            return item.kind == wand::Hp1ResolvedPackageKind::data_package &&
                   Fold(item.package_name) == Fold(resolved->target_package);
        });
        if (package == linked.graph.packages.end()) continue;
        if (wand::load_hp1_pcm_sound(package->path, resolved->target_reference).status == wand::Hp1ProfileStatus::ok) continue;
        auto mpeg = wand::load_hp1_mpeg_sound(package->path, resolved->target_reference);
        if (mpeg.status != wand::Hp1ProfileStatus::ok) continue;
        if (std::ranges::any_of(result, [&](const auto& s) { return s.object_name == mpeg.object_name &&
                                                                    s.encoded_bytes == mpeg.encoded_bytes; })) continue;
        result.push_back(std::move(mpeg));
    }
    return result;
}

// The collector is WorldAudioMpegClips below
bool PlansWorldAudioCache(unsigned map_id) {
    return FindQuestMap(map_id) != nullptr && !UsesChapterOneRules(map_id);  // broom rows run world audio too
}
std::vector<wand::Hp1MpegSound> WorldAudioMpegSounds(
    const std::filesystem::path& data_root, unsigned map_id, std::string* error) {
    if (!PlansWorldAudioCache(map_id)) return {};
    return WorldAudioMpegClips(data_root, map_id, error);
}

std::vector<wand::Hp1MpegSound> WorldAudioMpegClips(
    const std::filesystem::path& data_root, unsigned map_id, std::string* error) {
    std::vector<wand::Hp1MpegSound> result;
    const auto* map = FindQuestMap(map_id);
    if (map == nullptr) return result;
    const auto map_package = data_root / std::filesystem::path(std::string(map->package_path));
    const auto census = wand::inspect_hp1_actor_visuals(map_package);
    if (census.status != wand::Hp1ProfileStatus::ok) {
        if (error != nullptr) *error = "actor census: " + census.error;
        return result;
    }
    auto sounds = world_audio::CollectWorldSounds(census);
    for (const auto& source :
         world_audio::CollectAmbientSources(census, wand::inspect_hp1_package_link_table(map_package)))
        sounds.push_back(source.sound);
    for (const auto& spec : world_audio::LoadMoverAudio(census))
        if (!spec.move_ambient.empty()) sounds.push_back(spec.move_ambient);
    // Creature PostBeginPlay loops (Doxie1 doxy_wing_loop) are banked by LoadWorldAudio too.
    for (const auto& actor : census.actors)
        if (const auto* entry = world_audio::FindActorLoopSound(actor.qualified_class_name))
            sounds.push_back(world_audio::ActorLoopSoundRef(*entry));
    for (auto& sound : world_audio::RuntimeLoopSounds(map_id)) sounds.push_back(std::move(sound));
    for (auto& sound : world_audio::RuntimeEffectSounds(map_id)) sounds.push_back(std::move(sound));
    for (auto& clip : world_audio::LoadWorldSoundClips(data_root, sounds)) {
        if (clip.pcm.status == wand::Hp1ProfileStatus::ok || clip.mpeg.status != wand::Hp1ProfileStatus::ok) continue;
        if (std::ranges::any_of(result, [&](const auto& s) { return s.object_name == clip.mpeg.object_name &&
                                                                    s.encoded_bytes == clip.mpeg.encoded_bytes; })) continue;
        result.push_back(std::move(clip.mpeg));
    }
    return result;
}

}  // namespace hpvr::quest
