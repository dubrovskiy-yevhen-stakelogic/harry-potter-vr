#include "hpvr/quest_mesh_swap.h"

#include "hpvr/quest_census_props.h"

#include <algorithm>
#include <array>
#include <set>
#include <sstream>

namespace hpvr::quest::mesh_swap {
namespace {
constexpr std::array<const ClassReplacement*, 1> kReplacements{&kSpikyBushNoThorns};
void Hash(std::uint64_t& h, std::string_view text) {
    for (const auto c : text) { h ^= static_cast<unsigned char>(c); h *= 1099511628211ULL; }
    h ^= 0xffU; h *= 1099511628211ULL;
}
bool Token(std::string_view value) {
    return !value.empty() && value.size() <= 256 &&
           std::ranges::all_of(value, [](char c) { return c > ' ' && c < 127; });
}
}  // namespace

const ClassReplacement* FindClassReplacement(std::string_view folded) {
    for (const auto* r : kReplacements)
        if (r->from_class == folded) return r;
    return nullptr;
}

void MeshSwapBoard::Clear() {
    shown_.clear();
    replaced_.clear();
}

bool MeshSwapBoard::Load(const wand::Hp1ActorVisualCensus& source) {
    if (source.status != wand::Hp1ProfileStatus::ok) return false;
    MeshSwapBoard board;
    board.fingerprint_ = 14695981039346656037ULL;
    for (const auto& a : source.actors) {
        const auto cls = census::Fold(a.qualified_class_name);
        if (cls != "hpbase.triggerchangeactormesh") continue;
        MeshSwapRule rule;
        rule.trigger = a.actor_reference;
        rule.trigger_tag = census::Tag(a);
        rule.target_tag = census::Fold(a.event);
        if (rule.target_tag == "none") rule.target_tag.clear();
        rule.mesh = census::ObjectPath(census::Property(a, "NewMesh"));
        rule.skel_anim = census::ObjectPath(census::Property(a, "NewSkelAnim"));
        rule.anim_to_play = census::Name(a, "AnimToPlay");
        if (rule.trigger <= 0 || board.rules_.size() >= 64) return false;
        board.rules_.push_back(std::move(rule));
    }
    // foreach AllActors(class'Actor', a, Event) break: first match in level order.
    for (auto& rule : board.rules_) {
        if (rule.target_tag.empty()) continue;
        for (const auto& a : source.actors)
            if (census::Tag(a) == rule.target_tag) { rule.target = a.actor_reference; break; }
    }
    for (const auto& a : source.actors) {
        const auto cls = census::Fold(a.qualified_class_name);
        const bool target = std::ranges::any_of(board.rules_, [&](const auto& r) { return r.target == a.actor_reference; });
        if (!target && !FindClassReplacement(cls)) continue;
        board.actor_class_[a.actor_reference] = cls;
        board.original_mesh_[a.actor_reference] = a.mesh_serialized ? "#" + std::to_string(a.mesh_reference) : cls;
    }
    for (const auto& r : board.rules_) {
        Hash(board.fingerprint_, std::to_string(r.trigger));
        Hash(board.fingerprint_, std::to_string(r.target));
        Hash(board.fingerprint_, r.mesh);
        Hash(board.fingerprint_, r.skel_anim);
    }
    for (const auto& [actor, cls] : board.actor_class_) {
        Hash(board.fingerprint_, std::to_string(actor));
        Hash(board.fingerprint_, cls);
    }
    *this = std::move(board);
    return true;
}

std::optional<MeshChange> MeshSwapBoard::Trigger(std::int32_t trigger_actor) {
    const auto rule = std::ranges::find(rules_, trigger_actor, &MeshSwapRule::trigger);
    if (rule == rules_.end() || rule->target == 0 || (rule->mesh.empty() && rule->skel_anim.empty())) return std::nullopt;
    auto& shown = shown_[rule->target];
    MeshChange change;
    change.actor = rule->target;
    if (!rule->mesh.empty()) shown.mesh = change.mesh = rule->mesh;
    if (!rule->skel_anim.empty()) shown.skel_anim = change.skel_anim = rule->skel_anim;
    // AnimToPlay is looped on the trigger, not on the target: keep its clip.
    return change;
}

std::optional<MeshChange> MeshSwapBoard::Replace(std::int32_t actor) {
    const auto cls = actor_class_.find(actor);
    if (cls == actor_class_.end() || replaced_.contains(actor)) return std::nullopt;
    const auto* r = FindClassReplacement(cls->second);
    if (!r) return std::nullopt;
    replaced_[actor] = std::string(r->to_class);
    shown_[actor].mesh = std::string(r->mesh);
    MeshChange change;
    change.actor = actor;
    change.mesh = std::string(r->mesh);
    change.clip = std::string(r->clip);
    change.restart_clip = true;
    change.loop = r->loop;
    change.collides = r->collides;
    change.targetable = r->targetable;
    change.replacement_class = std::string(r->to_class);
    return change;
}

std::optional<MeshChange> MeshSwapBoard::ReplaceForClip(std::int32_t actor, std::string_view clip) {
    const auto cls = actor_class_.find(actor);
    if (cls == actor_class_.end()) return std::nullopt;
    const auto* r = FindClassReplacement(cls->second);
    if (!r || census::Fold(clip) != r->clip) return std::nullopt;
    return Replace(actor);
}

std::string MeshSwapBoard::CurrentMesh(std::int32_t actor) const {
    if (const auto s = shown_.find(actor); s != shown_.end() && !s->second.mesh.empty()) return s->second.mesh;
    if (const auto o = original_mesh_.find(actor); o != original_mesh_.end()) return o->second;
    return {};
}

std::vector<std::string> MeshSwapBoard::RequiredMeshes() const {
    std::set<std::string> meshes;
    for (const auto& r : rules_)
        if (r.target && !r.mesh.empty()) meshes.insert(r.mesh);
    for (const auto& [actor, cls] : actor_class_)
        if (const auto* r = FindClassReplacement(cls)) meshes.insert(std::string(r->mesh));
    return {meshes.begin(), meshes.end()};
}

std::vector<MeshChange> MeshSwapBoard::CurrentChanges() const {
    std::vector<MeshChange> out;
    for (const auto& [actor, shown] : shown_) {
        if (const auto rep = replaced_.find(actor); rep != replaced_.end()) {
            const auto* r = FindClassReplacement(actor_class_.at(actor));
            MeshChange c;
            c.actor = actor;
            c.mesh = shown.mesh;
            c.clip = std::string(r->clip);
            c.restart_clip = false;  // restored: the wither already finished
            c.loop = r->loop;
            c.collides = r->collides;
            c.targetable = r->targetable;
            c.replacement_class = rep->second;
            out.push_back(std::move(c));
            continue;
        }
        out.push_back({actor, shown.mesh, shown.skel_anim, {}, false, std::nullopt, std::nullopt, std::nullopt, {}});
    }
    return out;
}

std::string MeshSwapBoard::Serialize() const {
    std::ostringstream out;
    out << "MSW1 " << fingerprint_ << ' ' << shown_.size();
    for (const auto& [actor, shown] : shown_) {
        out << ' ' << actor << ' ' << (shown.mesh.empty() ? "-" : shown.mesh) << ' '
            << (shown.skel_anim.empty() ? "-" : shown.skel_anim) << ' ' << (replaced_.contains(actor) ? 1 : 0);
    }
    return out.str();
}

bool MeshSwapBoard::Restore(std::string_view text) {
    std::istringstream in{std::string(text)};
    std::string magic;
    std::uint64_t fingerprint = 0;
    std::size_t count = 0;
    if (!(in >> magic >> fingerprint >> count) || magic != "MSW1" || fingerprint != fingerprint_ || count > 256) return false;
    std::map<std::int32_t, Shown> shown;
    std::map<std::int32_t, std::string> replaced;
    for (std::size_t i = 0; i < count; ++i) {
        std::int32_t actor = 0;
        std::string mesh, skel;
        int was_replaced = 0;
        if (!(in >> actor >> mesh >> skel >> was_replaced) || !Token(mesh) || !Token(skel) ||
            (was_replaced != 0 && was_replaced != 1) || !actor_class_.contains(actor) || shown.contains(actor))
            return false;
        const bool rule_target = std::ranges::any_of(rules_, [&](const auto& r) { return r.target == actor; });
        if (was_replaced) {
            const auto* r = FindClassReplacement(actor_class_.at(actor));
            if (!r || mesh != r->mesh) return false;
            replaced[actor] = std::string(r->to_class);
        } else if (!rule_target) {
            return false;
        }
        shown[actor] = {mesh == "-" ? std::string{} : mesh, skel == "-" ? std::string{} : skel};
    }
    std::string extra;
    if (in >> extra) return false;
    shown_ = std::move(shown);
    replaced_ = std::move(replaced);
    return true;
}

}  // namespace hpvr::quest::mesh_swap
