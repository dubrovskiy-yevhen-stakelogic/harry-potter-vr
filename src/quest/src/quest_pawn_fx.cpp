// pawn-carried trails and halos (see header).
#include "hpvr/quest_pawn_fx.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace hpvr::quest::pawn_fx {
namespace {
std::string Fold(std::string_view text) {
    std::string s(text);
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return s;
}
}  // namespace

const Attachment* AttachmentFor(std::string_view folded_pawn_class) {
    const auto found = std::ranges::find(kAttachments, folded_pawn_class, &Attachment::pawn_class);
    return found == kAttachments.end() ? nullptr : &*found;
}

particle_fx::Params SpriteParams(std::string_view folded_texture, float size_uu, const std::array<float, 4>& color) {
    particle_fx::Params p;
    p.sprite = true;
    p.particles_per_sec = {1, 0};
    p.color_start.base = {color[0], color[1], color[2], 0};
    p.color_end = p.color_start;
    p.color_end_serialized = true;
    p.alpha_start = p.alpha_end = {std::clamp(color[3], 0.0F, 1.0F), 0};
    const float size = std::isfinite(size_uu) ? std::clamp(size_uu, 0.5F, 400.0F) : 8.0F;
    p.size_width = p.size_length = {size, 0};
    p.texture = std::string(folded_texture);
    return p;
}

Report Attach(world_fx::World& world, const std::filesystem::path& particle_package,
              const wand::Hp1ActorVisualCensus& census, const particle_fx::Frame& frame) {
    Report report;
    if (census.status != wand::Hp1ProfileStatus::ok) return report;
    std::vector<std::string> wanted;
    for (const auto& actor : census.actors)
        if (const auto* a = AttachmentFor(Fold(actor.qualified_class_name)); a && !a->trail_class.empty() &&
            std::ranges::find(wanted, a->trail_class) == wanted.end()) wanted.emplace_back(a->trail_class);
    particle_fx::ClassDefaults defaults;
    if (!particle_package.empty() && !wanted.empty()) defaults = particle_fx::LoadClassDefaults(particle_package, wanted);
    const auto add = [&](const particle_fx::Params& params, const wand::Hp1ActorVisual& actor, std::int32_t reference,
                         std::string_view name) {
        if (world.emitters.size() >= particle_fx::kMaximumFxEmitters || world.emitter_by_reference.contains(reference)) return false;
        auto e = particle_fx::MakeEmitter(params, frame,
            {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z}, {0, 0, 0}, reference);
        e.class_name = std::string(name);
        e.emitting = e.emitting_before_toggle = false;
        world.emitter_by_reference[reference] = world.emitters.size();
        world.emitters.push_back(std::move(e));
        return true;
    };
    for (const auto& actor : census.actors) {
        if (actor.actor_reference > 0 && actor.location_serialized && HasBroomShadow(Fold(actor.qualified_class_name))) {
            auto shadow = SpriteParams("harrypotter.broomshadowt", kBroomShadowUnits);
            shadow.ground = true;
            shadow.style = 4;  // STY_Modulated
            shadow.style_serialized = true;
            report.shadows += add(shadow, actor, ShadowReference(actor.actor_reference), "broomshadow");
        }
        const auto* a = AttachmentFor(Fold(actor.qualified_class_name));
        if (!a || actor.actor_reference <= 0 || !actor.location_serialized) continue;
        if (!a->trail_class.empty()) {
            if (const auto found = defaults.classes.find(a->trail_class); found == defaults.classes.end()) {
                ++report.rejected;
            } else {
                auto params = particle_fx::ResolveParams(found->second);
                params.particles_max = 0;  // a trailer emits for as long as it is switched on
                if (a->source_uu[0] > 0) {
                    params.source_width.base = a->source_uu[0];
                    params.source_height.base = a->source_uu[1];
                    params.source_depth.base = a->source_uu[2];
                }
                report.trails += add(params, actor, actor.actor_reference, a->trail_class);
            }
        }
        if (!a->halo_texture.empty())
            report.halos += add(SpriteParams(a->halo_texture, a->halo_size_uu), actor, HaloReference(actor.actor_reference), "halo");
    }
    return report;
}

void MoveShadow(world_fx::World& world, std::int32_t actor, const std::array<float, 3>& floor,
                const std::array<float, 3>& heading, bool visible) {
    const auto found = world.emitter_by_reference.find(ShadowReference(actor));
    if (found == world.emitter_by_reference.end()) return;
    auto& e = world.emitters[found->second];
    e.position = {floor[0], floor[1] + 0.03F, floor[2]};
    e.forward = heading;
    e.right = {-heading[2], 0, heading[0]};
    e.emitting = e.emitting_before_toggle = visible;
}

void Move(world_fx::World& world, std::int32_t actor, const std::array<float, 3>& position, bool visible) {
    for (const auto reference : {actor, HaloReference(actor)}) {
        world_fx::SetEmitterPosition(world, reference, position);
        world_fx::SetEmitterEmission(world, reference, visible);
    }
}

}  // namespace hpvr::quest::pawn_fx
