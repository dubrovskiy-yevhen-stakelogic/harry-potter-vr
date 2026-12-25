#pragma once
// Troll chapter presentation helpers for the runtime: retail sound assets for
// chase/boss events (also the cook's sound census), live Flipendo targets for
// QuestSpellTargets, and the BlockPlayer arena fence.
#include "hpvr/quest_spell_targets.h"
#include "hpvr/quest_troll_chapter.h"

#include <span>

namespace hpvr::quest::troll {

// Every retail sound the two troll classes, the club, the throwables and
// their fragments play (BossTrollChase.uc, BathroomTroll.uc, BathroomClub.uc,
// BaseToiletObject.uc, TrollThrowBaseFragment.uc). Paths are package.group.name.
inline constexpr std::array<std::string_view, 35> kTrollChapterSounds{{
    "HPSounds.hub1_sfx.wood_door_close1", "HPSounds.hub1_sfx.wood_door_open1",
    "HPSounds.critters_sfx.troll_attack1", "HPSounds.critters_sfx.troll_attack2", "HPSounds.critters_sfx.troll_attack3",
    "HPSounds.critters_sfx.troll_roar1", "HPSounds.critters_sfx.troll_roar2", "HPSounds.critters_sfx.troll_roar3",
    "HPSounds.critters_sfx.troll_jump", "HPSounds.critters_sfx.troll_landing", "HPSounds.critters_sfx.troll_grabs_object1",
    "HPSounds.magic_sfx.s_spell_oops", "HPSounds.FootSteps.TRO_foot1", "HPSounds.FootSteps.TRO_foot2",
    "HPSounds.Hub3_sfx.troll_club_hit", "HPSounds.hub3_sfx.troll_defeated", "HPSounds.hub3_sfx.levitate_club_loop",
    "HPSounds.Hub5_sfx.whoosh2", "HPSounds.hub5_sfx.Vold_bridge_collapse2",
    "HPSounds.hub3_sfx.hit_pipe", "HPSounds.hub3_sfx.hit_toilet", "HPSounds.hub3_sfx.hit_sink",
    "HPSounds.hub3_sfx.hit_stone", "HPSounds.hub3_sfx.hit_wood",
    "HPSounds.hub3_sfx.fall_sink_pieces", "HPSounds.hub3_sfx.fall_toilet_pieces", "HPSounds.hub3_sfx.fall_stone_pieces",
    "HPSounds.hub3_sfx.fall_wood_pieces", "HPSounds.hub3_sfx.fall_pipe_pieces",
    "HPSounds.critters2_sfx.troll_big_roar", "HPSounds.critters2_sfx.troll_big_roar2",
    "HPSounds.critters2_sfx.troll_destroy_batthroom", "HPSounds.Hub5_sfx.Chess_piece_Explode_4",
    "HPSounds.Hub5_sfx.Vold_Pillar_Thump_06", "HPSounds.hub1_sfx.vase_breaking",
}};
// Dialogue keys spoken by scripts rather than cutscenes (FindDialog / FindEmote).
inline constexpr std::array<std::string_view, 2> kTrollChapterScriptDialogue{{"ron_new_21", "EmotiveRon3"}};

// The sound(s) a chase event plays; empty when silent.
inline std::vector<std::string_view> SoundsFor(const ChaseEvent& e) {
    switch (e.kind) {
    case ChaseEventKind::ambient_door: return {kTrollChapterSounds[e.variant ? 1 : 0]};
    case ChaseEventKind::ambient_attack: return {kTrollChapterSounds[2 + std::min<unsigned>(e.variant, 2)]};
    case ChaseEventKind::jump_takeoff: return {kTrollChapterSounds[8]};
    case ChaseEventKind::jump_landing: return {kTrollChapterSounds[9]};
    case ChaseEventKind::swing_whoosh: return {kTrollChapterSounds[11]};
    case ChaseEventKind::club_kill: return {kTrollChapterSounds[14]};
    default: return {};
    }
}
inline std::vector<std::string_view> SoundsFor(const BossEvent& e) {
    switch (e.kind) {
    case BossEventKind::troll_roar: return {kTrollChapterSounds[5 + std::min<unsigned>(e.variant, 2)]};
    case BossEventKind::grab_sound: return {kTrollChapterSounds[10]};
    case BossEventKind::whoosh: return {kTrollChapterSounds[17]};
    case BossEventKind::attack_sound: return {kTrollChapterSounds[2 + std::min<unsigned>(e.variant, 2)]};
    case BossEventKind::object_exploded:
    case BossEventKind::sink_broken: return {kTrollChapterSounds[19 + static_cast<unsigned>(e.object)]};
    case BossEventKind::club_levitate_loop: return {kTrollChapterSounds[16]};
    case BossEventKind::troll_concussed: return {kTrollChapterSounds[14], kTrollChapterSounds[15]};
    case BossEventKind::victory: return {kTrollChapterSounds[18]};
    default: return {};
    }
}
// Speech the runtime routes through the dialogue system.
inline std::string_view DialogueFor(const BossEvent& e) {
    if (e.kind == BossEventKind::ron_cast_line) return kTrollChapterScriptDialogue[0];
    if (e.kind == BossEventKind::ron_hurt) return kTrollChapterScriptDialogue[1];
    return {};
}

// Live spell targets in package meters (A/quest_scene.cpp still applies the
// player-start offset and yaw). QuestSpellTargets::SetTargets rejects any
// actor_reference <= 0, so the synthetic references live in reserved positive
// ranges far above census actor references (export indices, < 2^20 in every
// retail map): throwables kThrowableTargetBase + id, intact sinks
// kSinkTargetBase + sink index.
inline constexpr std::int32_t kThrowableTargetBase = 0x40000000;
inline constexpr std::int32_t kSinkTargetBase = 0x50000000;
inline constexpr std::int32_t kTargetRangeSize = 0x10000000;
inline std::vector<SpellTargetDescriptor> SpellTargets(const BossFight& f) {
    std::vector<SpellTargetDescriptor> targets;
    const auto box = [&](const Vec& center, float radius, float height, std::int32_t reference) {
        const Vec lo = PackageMeters({center[0] + radius, center[1] - radius, center[2] - height});
        const Vec hi = PackageMeters({center[0] - radius, center[1] + radius, center[2] + height});
        SpellTargetDescriptor d;
        d.actor_reference = reference;
        for (unsigned i = 0; i < 3; ++i) { d.bounds_min[i] = std::min(lo[i], hi[i]); d.bounds_max[i] = std::max(lo[i], hi[i]); }
        targets.push_back(d);
    };
    for (const auto& o : f.objects)
        if (o.id < static_cast<std::uint32_t>(kTargetRangeSize))
            box(o.position, kThrowableRadius, kThrowableHeight, kThrowableTargetBase + static_cast<std::int32_t>(o.id));
    for (std::size_t i = 0; i < f.layout.sinks.size(); ++i)
        if (i < f.sinks_broken.size() && !f.sinks_broken[i])
            box(f.layout.sinks[i], 17, 38, kSinkTargetBase + static_cast<std::int32_t>(i));
    return targets;
}
// Installs SpellTargets(f) into `targets` (call each frame while the fight
// runs). SetTargets refuses an empty list and would keep the previous, stale
// targets once every object is gone and every sink is broken, so an empty
// list resets `targets` to an empty QuestSpellTargets instead. Returns true
// when at least one target is live.
inline bool InstallSpellTargets(QuestSpellTargets& targets, const BossFight& f) {
    const auto live = SpellTargets(f);
    if (!live.empty() && targets.SetTargets(live)) return true;
    targets = QuestSpellTargets{};
    return false;
}
// Resolves a QuestSpellTargets hit on one of the targets above.
inline std::vector<BossEvent> ApplySpellTarget(BossFight& f, std::int32_t reference) {
    if (reference >= kSinkTargetBase && reference - kSinkTargetBase < kTargetRangeSize) {
        const auto index = static_cast<std::size_t>(reference - kSinkTargetBase);
        if (index < f.layout.sinks.size()) return FlipendoAt(f, f.layout.sinks[index], 0);
        return {};
    }
    if (reference >= kThrowableTargetBase && reference - kThrowableTargetBase < kTargetRangeSize) {
        const auto id = static_cast<std::uint32_t>(reference - kThrowableTargetBase);
        for (const auto& o : f.objects)
            if (o.id == id) { const auto at = o.position; return FlipendoAt(f, at, 0); }
    }
    return {};
}

// CT_Box BlockPlayer/BlockAll: CollisionRadius/Width/Height are half extents
// along the actor's local X/Y/Z; CT_AlignedCylinder fences are vertical
// cylinders. Pushes a player cylinder (radius, half_height) out of every
// blocking fence.
inline Vec ConstrainToFences(std::span<const Fence> fences, Vec player, float radius, float half_height = 0) {
    for (const auto& f : fences) {
        if (!f.blocking) continue;
        if (std::abs(player[2] - f.center[2]) > f.height + half_height) continue;
        if (f.cylinder) {
            const float dx = player[0] - f.center[0], dy = player[1] - f.center[1];
            const float d = std::hypot(dx, dy), reach = f.radius + radius;
            if (d >= reach) continue;
            if (d < 1e-3F) { player[0] = f.center[0] + reach; continue; }
            player[0] = f.center[0] + dx * reach / d;
            player[1] = f.center[1] + dy * reach / d;
            continue;
        }
        const float a = f.yaw_units * 6.28318530718F / 65536.F;
        const float c = std::cos(a), s = std::sin(a);
        const float dx = player[0] - f.center[0], dy = player[1] - f.center[1];
        const float lx = dx * c + dy * s, ly = -dx * s + dy * c;
        const float px = f.radius + radius - std::abs(lx), py = f.width + radius - std::abs(ly);
        if (px <= 0 || py <= 0) continue;
        float nx = lx, ny = ly;
        if (px < py) nx = std::copysign(f.radius + radius, lx); else ny = std::copysign(f.width + radius, ly);
        player[0] = f.center[0] + nx * c - ny * s;
        player[1] = f.center[1] + nx * s + ny * c;
    }
    return player;
}

}  // namespace hpvr::quest::troll
