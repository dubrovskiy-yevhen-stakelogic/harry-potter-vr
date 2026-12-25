// Map 28 Lev5_Final: retail critical path for the headless playthrough sim.
//
// Sources: owned-data dump (`hpvr_quest_playthrough_sim <HP> --dump 28`),
// and the finale controllers (quest_final_runtime.h and its potion / flip / boss / arena / ending
// headers).
//
//   level load  CutScene2: Hermione walks to the potion room (Trigger1 opens `door`)
//   touch       CutScene3: fire walls up, `Trigger PotionPuzzleControler`
//   runtime     potion: PotionPuzzleControler reveal + 5 shuffles; Harry Flipendos the
//               magic bottle each round -> PotionShuffeStart1..5 (CutScene4/8/7/9/5), PotionWin
//   graph       CutScene6 (PotionWin): purple fire off, both fire-wall damage triggers off
//   touch       CutScene11 (Quirrell enters), Trigger4 (opens blockroomdoor), CutScene12
//               (MeetQuirrell): `Trigger BossQuirrelFlip` activates the corridor
//   runtime     corridor: BossQuirrelFlip shoots / flips blocks back; Harry pushes a
//               VoldGridMover past the ClosestBlockPos nav point and walks to CutScene13
//   touch       CutScene13 (`Trigger BossQuirrelFlip` off), CutScene16 -> RevealVoldeCutscene
//               (CutScene15) -> blocksVoldemortCut3 (CutScene1) -> `Trigger FinalQuirrelTrig`
//   runtime     boss: BossEncounterTrigger -> BossQuirrel; reflected bolts until 8 hits,
//               TrigEventWhenDefeated GotoStoryBook -> CutScene17 -> `trigger ReallyGotoStoryBook`
//   controller  TriggerGotoStoryBook1 (StoryBook 6) -> TriggerToSendWhenDone ChangeLevel
//   exit        TriggerChangeLevel1 NewMapName snapes_office.unr
#include "hpvr/quest_playthrough_lev5_final.h"
#include "hpvr/quest_playthrough_bank.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace hpvr::quest::playthrough {
namespace fin = hpvr::quest::finale;
namespace {

std::string Fold(std::string_view text) {
    std::string out(text);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}
std::string Num(float value) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f", static_cast<double>(value));
    return b;
}
fin::Vec3 Loc(const wand::Hp1ActorVisual& a) { return {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z}; }
const wand::Hp1ActorVisual* ByName(const wand::Hp1ActorVisualCensus& census, std::string_view name) {
    for (const auto& a : census.actors) if (Fold(a.object_name) == name) return &a;
    return nullptr;
}
// Moves `from` toward `to` by at most `step` in the plane; returns true on arrival.
bool WalkTo(fin::Vec3& from, const fin::Vec3& to, float step) {
    fin::Vec3 d = fin::Sub(to, from);
    d[2] = 0;
    const float l = fin::Length2d(d);
    if (l <= step) { from[0] = to[0]; from[1] = to[1]; return true; }
    from = fin::Add(from, fin::Scale(d, step / l));
    return false;
}

bool LoadStoryBooks(const std::filesystem::path& root, fin::StoryBooks& books, std::string* error) {
    const auto package = root / "System/HPMenu.u";
    const auto table = wand::inspect_hp1_package_link_table(package);
    if (table.status != wand::Hp1ProfileStatus::ok) { if (error) *error = "HPMenu.u link table"; return false; }
    for (const auto& e : table.exports)
        if (e.qualified_class_name == "Core.Class" && e.object_path.size() == 1 && Fold(e.object_path[0]) == "festorybookpage") {
            const auto defaults = wand::inspect_hp1_class_visual_defaults(package, e.reference);
            if (defaults.status != wand::Hp1ProfileStatus::ok) { if (error) *error = defaults.error; return false; }
            return fin::LoadStoryBooks(defaults.serialized_properties, books, error);
        }
    if (error) *error = "FEStoryBookPage class missing";
    return false;
}

// Brush bounds of each corridor GridMover (same rule as LoadFinaleBlockBoxes in
// quest_final_scene.inl: node-referenced points of the mover's Brush).
bool LoadBlockBoxes(const std::filesystem::path& map_package, const wand::Hp1ActorVisualCensus& census,
                    const std::vector<fin::Vec3>& blocks, std::vector<fin::BlockBox>& out, std::string* error) {
    out.assign(blocks.size(), fin::BlockBox{});
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const wand::Hp1ActorVisual* mover = nullptr;
        for (const auto& a : census.actors)
            if (Fold(a.qualified_class_name) == "engine.gridmover" && fin::Length(fin::Sub(Loc(a), blocks[i])) < .5F) { mover = &a; break; }
        if (!mover) { if (error) *error = "corridor GridMover missing"; return false; }
        std::int32_t brush = 0;
        for (const auto& p : mover->serialized_properties)
            if (Fold(p.name) == "brush" && p.object_reference_serialized) brush = p.object_reference;
        const auto topology = brush > 0 ? wand::load_hp1_brush_topology(map_package, brush) : wand::Hp1BspTopology{};
        if (topology.status != wand::Hp1ProfileStatus::ok || topology.vertices.empty()) { if (error) *error = "corridor GridMover brush"; return false; }
        fin::Vec3 lo{1e9F, 1e9F, 1e9F}, hi{-1e9F, -1e9F, -1e9F};
        for (const auto& v : topology.vertices) {
            if (v.point_index < 0 || static_cast<std::size_t>(v.point_index) >= topology.points.size()) continue;
            const auto& q = topology.points[static_cast<std::size_t>(v.point_index)];
            const fin::Vec3 p{q.x, q.y, q.z};
            for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], p[k]); hi[k] = std::max(hi[k], p[k]); }
        }
        if (lo[0] > hi[0]) { if (error) *error = "corridor GridMover brush empty"; return false; }
        out[i] = {lo, hi};
    }
    return true;
}

}  // namespace

Lev5FinalRuntime::Lev5FinalRuntime(fin::FinaleLevel level, fin::StoryBooks books, Lev5FinalAnchors anchors,
                                   Lev5FinalTuning tuning, std::uint32_t seed)
    : anchors_(std::move(anchors)), tuning_(tuning) {
    (void)fin::InitializeFinale(rt_, std::move(level), std::move(books), seed);
    if (anchors_.block_boxes.size() != rt_.level.flip_blocks.size()) anchors_.block_boxes.assign(rt_.level.flip_blocks.size(), {});
}

void Lev5FinalRuntime::Collect(fin::FinaleFrame& f, std::vector<std::string>& broadcasts) {
    for (const auto& t : f.triggers) {
        const auto tag = Fold(t);
        stats_.triggers.push_back(tag);
        if (tag.starts_with("potionshuffestart")) ++stats_.potion_rounds;
        broadcasts.push_back(tag);
    }
    stats_.house_points += f.house_points;
    stats_.mesh_swaps += static_cast<unsigned>(f.mesh_swaps.size());
    stats_.view_flashes += f.view_flashes;
    stats_.destroy_tags += static_cast<unsigned>(f.destroy_tags.size());
    stats_.encounter_started |= f.encounter_started;
    stats_.phase_two |= f.phase_two;
    stats_.boss_defeated |= f.boss_defeated;
    stats_.potion_won |= f.potion_won;
    stats_.potion_lost |= f.potion_lost;
    if (f.exit) stats_.controller_exit = f.exit->end_game ? std::string("(end game)") : f.exit->next_stem;
    if (f.interlude) {
        // The scene's storybook player shows every page; when the last one
        // closes, TriggerGotoStoryBook sends TriggerToSendWhenDone (book 16
        // drops it: FEBook.EndGame).
        stats_.interlude_book = f.interlude->book;
        stats_.interlude_pages = f.interlude->pages.size();
        stats_.interlude_event = Fold(f.interlude->event_when_done);
        if (!stats_.interlude_event.empty()) broadcasts.push_back(stats_.interlude_event);
    }
    f = fin::FinaleFrame{};
}

std::vector<std::string> Lev5FinalRuntime::OnTag(std::string_view tag) {
    std::vector<std::string> out;
    fin::FinaleFrame f;
    if (fin::FinaleEvent(rt_, tag, f)) stats_.consumed_tags.push_back(Fold(tag));
    if (rt_.flip.active) stats_.corridor_active_seen = true;
    Collect(f, out);
    return out;
}

void Lev5FinalRuntime::Step(const fin::FinaleInput& in, std::vector<std::string>& broadcasts, float& damage) {
    fin::FinaleFrame f;
    fin::AdvanceFinale(rt_, tuning_.dt, in, f);
    damage += static_cast<float>(f.harry_damage);
    Collect(f, broadcasts);
}

std::optional<std::string> Lev5FinalRuntime::SaveState() const {
    if (!rt_.ready) return std::nullopt;
    return (bank::Writer("FINSIM1") << (rt_.potion.phase == fin::PotionPhase::Won) << rt_.encounter
                                    << (rt_.boss.state == fin::BossState::Dead)).str();
}
bool Lev5FinalRuntime::RestoreState(std::string_view state) {
    bool potion_won = false, encounter = false, boss_dead = false;
    bank::Reader in(state, "FINSIM1");
    in >> potion_won >> encounter >> boss_dead;
    if (!in.done() || !rt_.ready) return false;
    // QuestScene RestoreFinaleMilestones on the freshly built controllers.
    if (potion_won) { rt_.potion.phase = fin::PotionPhase::Won; rt_.potion.collisions = false; }
    if (boss_dead) { rt_.boss.health = 0; rt_.boss.state = fin::BossState::Dead; rt_.encounter = true; }
    else if (encounter && !rt_.level.encounters.empty()) {
        fin::FinaleFrame ignored;
        (void)fin::FinaleEvent(rt_, rt_.level.encounters.front().tag, ignored);
    }
    return true;
}

bool Lev5FinalRuntime::Run(std::string_view action, std::vector<std::string>& broadcasts, std::string& summary,
                           std::string& problem) {
    if (!rt_.ready) { problem = "finale controllers are not initialised"; return false; }
    const auto a = Fold(action);
    if (a == "potion") return RunPotion(broadcasts, summary, problem);
    if (a == "corridor") return RunCorridor(broadcasts, summary, problem);
    if (a == "boss") return RunBoss(broadcasts, summary, problem);
    problem = "unknown Lev5_Final runtime action " + a;
    return false;
}

// PotionPuzzleControler: Harry watches the shuffle and, once the bottles stand
// still, Flipendos the bottle standing where the magic one was seen to land.
bool Lev5FinalRuntime::RunPotion(std::vector<std::string>& out, std::string& summary, std::string& problem) {
    auto& p = rt_.potion;
    if (p.phase == fin::PotionPhase::Idle && p.level == 1) { problem = "the potion controller was never triggered"; return false; }
    fin::FinaleInput in;
    in.harry = rt_.level.potion.bottle_start[fin::BottleIndex(fin::Bottle::Magic)];
    in.harry[1] += 300;  // Harry stands in front of the table (south of the bottles).
    in.harry_radius = tuning_.harry_radius;
    in.harry_half_height = tuning_.harry_half_height;
    float idle = 0, damage = 0;
    for (float t = 0; t < tuning_.max_seconds; t += tuning_.dt) {
        Step(in, out, damage);
        if (p.phase == fin::PotionPhase::Won || p.phase == fin::PotionPhase::Lost) break;
        if (p.phase != fin::PotionPhase::Idle || p.level < 2) { idle = 0; continue; }
        idle += tuning_.dt;
        if (idle < tuning_.choice_delay) continue;
        idle = 0;
        // The player saw the magic bottle's rendered position, not the slot table.
        const auto magic = p.position[fin::BottleIndex(fin::Bottle::Magic)];
        unsigned slot = 0;
        float best = 1e9F;
        for (unsigned s = 0; s < fin::kBottleCount; ++s) {
            const float d = fin::Length(fin::Sub(p.slot_location[s], magic));
            if (d < best) { best = d; slot = s; }
        }
        auto bottle = fin::BottleAtSlot(p, slot);
        if (tuning_.wrong_bottle_round == p.level) bottle = bottle == fin::Bottle::Dummy0 ? fin::Bottle::Dummy1 : fin::Bottle::Dummy0;
        if (fin::Length(fin::Sub(p.position[fin::BottleIndex(bottle)], p.slot_location[slot])) > 1 &&
            tuning_.wrong_bottle_round != p.level) {
            problem = "bottle positions disagree with the slot table in round " + std::to_string(p.level);
            return false;
        }
        ++stats_.potion_choices;
        fin::FinaleFrame f;
        fin::FinaleHarryHit(rt_, fin::HarryTarget::Bottle, fin::BottleIndex(bottle), true, f);
        Collect(f, out);
    }
    summary += " potion: " + std::to_string(stats_.potion_rounds) + " shuffles, " + std::to_string(stats_.potion_choices) +
        " Flipendo choices, " + (stats_.potion_won ? "PotionWin" : stats_.potion_lost ? "PotionLose" : "unfinished");
    if (!stats_.potion_won && !stats_.potion_lost) { problem = "the potion puzzle never finished"; return false; }
    return true;  // A loss is a game result: PotionLose -> CutScene10 -> KillHarry.
}

// BossQuirrelFlip: Harry keeps one VoldGridMover between himself and
// Quirrell, Flipendos it one 96 u step at a time, follows it and walks to the
// corridor's end cutscene once it is past ClosestBlockPos (PickBlock then
// ignores it). LineOfSightTo is the eye-to-Harry segment against the four
// GridMover brushes; the corridor walls do not occlude the straight hall.
bool Lev5FinalRuntime::RunCorridor(std::vector<std::string>& out, std::string& summary, std::string& problem) {
    auto& q = rt_.flip;
    if (!q.active) { problem = "BossQuirrelFlip is not active (MeetQuirrell did not toggle it on)"; return false; }
    auto blocks = rt_.level.flip_blocks;
    const auto& boxes = anchors_.block_boxes;
    if (blocks.empty()) { problem = "no corridor blocks"; return false; }
    // Cover: the tallest block, nearest Quirrell's axis.
    std::size_t lane = 0;
    for (std::size_t i = 1; i < blocks.size(); ++i) {
        const float hi = boxes[i].max[2] - boxes[i].min[2], best = boxes[lane].max[2] - boxes[lane].min[2];
        if (hi > best + 1 || (std::abs(hi - best) <= 1 &&
            std::abs(blocks[i][0] - q.config.position[0]) < std::abs(blocks[lane][0] - q.config.position[0]))) lane = i;
    }
    const float floor = blocks[lane][2] + boxes[lane].min[2];
    stats_.corridor_lane_x = blocks[lane][0];
    fin::Vec3 harry = anchors_.corridor_start;
    harry[2] = floor + tuning_.harry_half_height;
    std::vector<float> glide_to(blocks.size());
    for (std::size_t i = 0; i < blocks.size(); ++i) glide_to[i] = blocks[i][1];
    const float end_y = q.config.block_end_y;
    float cooldown = 0, damage = 0, t = 0;
    bool parked = false, arrived = false;
    const float step_speed = 96.0F / std::max(.05F, tuning_.grid_move_seconds);
    for (; t < tuning_.max_seconds && !arrived; t += tuning_.dt) {
        const fin::Vec3 before = harry;
        // Blocks glide toward their target row.
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            const float d = glide_to[i] - blocks[i][1], s = step_speed * tuning_.dt;
            blocks[i][1] = std::abs(d) <= s ? glide_to[i] : blocks[i][1] + (d > 0 ? s : -s);
        }
        const bool still = blocks[lane][1] == glide_to[lane];
        const fin::Vec3 cover{blocks[lane][0], blocks[lane][1] + boxes[lane].max[1] + tuning_.harry_radius + 8, harry[2]};
        parked = still && blocks[lane][1] < end_y;
        if (tuning_.corridor_no_cover) {
            // Straight down the gap between the inner blocks, on Quirrell's axis.
            const float reach = anchors_.corridor_goal_radius + tuning_.harry_radius;
            const fin::Vec3 aisle{q.config.position[0], anchors_.corridor_goal[1], harry[2]};
            arrived = WalkTo(harry, aisle, tuning_.harry_speed * tuning_.dt) ||
                fin::Length2d(fin::Sub(harry, anchors_.corridor_goal)) < reach;
        } else if (!parked) {
            const bool there = WalkTo(harry, cover, tuning_.harry_speed * tuning_.dt);
            // A block flipped back onto Harry shoves him.
            harry[1] = std::max(harry[1], blocks[lane][1] + boxes[lane].max[1] + tuning_.harry_radius);
            cooldown -= tuning_.dt;
            if (there && still && cooldown <= 0) {
                glide_to[lane] -= 96;  // Harry's Flipendo pushes it away from him.
                ++stats_.corridor_pushes;
                cooldown = tuning_.push_cooldown;
            }
        } else {
            const float reach = anchors_.corridor_goal_radius + tuning_.harry_radius;
            arrived = WalkTo(harry, anchors_.corridor_goal, tuning_.harry_speed * tuning_.dt) ||
                fin::Length2d(fin::Sub(harry, anchors_.corridor_goal)) < reach;
        }
        fin::FinaleInput in;
        in.harry = harry;
        in.harry_velocity = fin::Scale(fin::Sub(harry, before), 1 / tuning_.dt);
        in.harry_radius = tuning_.harry_radius;
        in.harry_half_height = tuning_.harry_half_height;
        in.blocks = blocks;
        in.block_boxes = boxes;
        const fin::Vec3 eye = q.config.position;
        in.flip_line_of_sight = std::none_of(blocks.begin(), blocks.end(), [&](const fin::Vec3& b) {
            const auto i = static_cast<std::size_t>(&b - blocks.data());
            return fin::SegmentHitsBox(eye, harry, 0, fin::Add(b, boxes[i].min), fin::Add(b, boxes[i].max));
        });
        fin::FinaleFrame f;
        fin::AdvanceFinale(rt_, tuning_.dt, in, f);
        damage += static_cast<float>(f.harry_damage);
        for (const auto& anim : f.anims) if (anim.actor_tag == rt_.level.flip_tag) ++stats_.corridor_casts;
        for (const int i : f.flip_blocks)
            if (i >= 0 && static_cast<std::size_t>(i) < blocks.size()) { glide_to[static_cast<std::size_t>(i)] += 96; ++stats_.corridor_flips_back; }
        Collect(f, out);
        if (damage >= tuning_.harry_health) break;
    }
    stats_.corridor_damage = damage;
    stats_.corridor_seconds = t;
    summary += " corridor: " + std::to_string(stats_.corridor_pushes) + " pushes, " + std::to_string(stats_.corridor_flips_back) +
        " flipped back, " +
        std::to_string(stats_.corridor_casts) + " Quirrell casts, cover lane X " + Num(stats_.corridor_lane_x) + ", Harry took " +
        Num(damage) + " in " + Num(t) + " s";
    if (damage >= tuning_.harry_health) { problem = "Harry dies in the block corridor (" + Num(damage) + " damage)"; return false; }
    if (!arrived) { problem = "Harry never reached the corridor's end cutscene"; return false; }
    return true;
}

// BossQuirrel: Harry stays on the far side of the Mirror of Erised from
// Voldemort (or from a homing spell), Flipendos the mirror whenever it does
// not face Voldemort, and lets the reflected straight bolts hit him.
bool Lev5FinalRuntime::RunBoss(std::vector<std::string>& out, std::string& summary, std::string& problem) {
    if (!rt_.encounter) { problem = "the boss encounter was never started (FinalQuirrelTrig)"; return false; }
    auto& b = rt_.boss;
    const auto mirror = rt_.mirror.position;
    const float z = b.config.start[2] - 70;  // BossQuirrel CollisionHeight 112 above the floor; Harry 42.
    int harry_yaw = fin::YawOf(fin::Sub(mirror, b.position));
    float radius = tuning_.arena_radius, cooldown = 0, damage = 0, t = 0, after = -1;
    const int health_before = b.health;
    for (; t < tuning_.max_seconds; t += tuning_.dt) {
        fin::Vec3 threat = b.position;
        float nearest = 1e9F;
        for (const auto& s : rt_.spells)
            if (s.alive && s.kind == fin::VoldSpellKind::Tracking && fin::Length2d(fin::Sub(s.position, mirror)) < nearest) {
                nearest = fin::Length2d(fin::Sub(s.position, mirror));
                threat = s.position;
            }
        const int want = fin::YawOf(fin::Sub(mirror, threat));
        const int max_step = static_cast<int>(tuning_.harry_speed * tuning_.dt / radius * fin::kFullTurn / (2 * fin::kPi));
        const fin::Vec3 before = fin::Add(mirror, fin::Scale(fin::YawVector(harry_yaw), radius));
        harry_yaw = fin::WrapYaw(harry_yaw + std::clamp(fin::NormalizeDelta(want - harry_yaw), -max_step, max_step));
        fin::Vec3 harry = fin::Add(mirror, fin::Scale(fin::YawVector(harry_yaw), radius));
        harry[2] = z;
        cooldown -= tuning_.dt;
        const int facing = fin::YawOf(fin::Sub(b.position, mirror));
        if (!tuning_.never_turn_mirror && !rt_.mirror.rotating && cooldown <= 0 && b.state != fin::BossState::Dead &&
            std::abs(fin::NormalizeDelta(facing - rt_.mirror.yaw)) > 1200) {
            fin::FinaleFrame f;
            fin::FinaleHarryHit(rt_, fin::HarryTarget::Mirror, 0, true, f);
            if (rt_.mirror.rotating) ++stats_.mirror_turns;
            Collect(f, out);
            cooldown = tuning_.mirror_cooldown;
        }
        fin::FinaleInput in;
        in.harry = harry;
        in.harry_velocity = fin::Scale(fin::Flat(fin::Sub(harry, before)), 1 / tuning_.dt);
        in.harry_radius = tuning_.harry_radius;
        in.harry_half_height = tuning_.harry_half_height;
        const int hp = b.health;
        Step(in, out, damage);
        if (b.health < hp) ++stats_.boss_hits;
        if (damage >= tuning_.harry_health) break;
        if (stats_.boss_defeated && after < 0) after = 0;
        if (after >= 0 && (after += tuning_.dt) > 9) break;  // Let the scripted death burst finish.
    }
    stats_.boss_damage = damage;
    stats_.boss_seconds = t;
    summary += " boss: " + std::to_string(stats_.boss_hits) + " hits (" + std::to_string(health_before) + " -> " +
        std::to_string(b.health) + " HP), " + std::to_string(stats_.mirror_turns) + " mirror turns, Harry took " + Num(damage) +
        " in " + Num(t) + " s" + (stats_.phase_two ? ", phase two" : "");
    if (damage >= tuning_.harry_health) { problem = "Harry dies in the boss fight (" + Num(damage) + " damage)"; return false; }
    if (!stats_.boss_defeated) { problem = "Voldemort was not defeated"; return false; }
    return true;
}

std::shared_ptr<Lev5FinalRuntime> MakeLev5FinalRuntime(const wand::Hp1ActorVisualCensus& census,
                                                       const std::filesystem::path& game_root,
                                                       const Lev5FinalTuning& tuning, std::string* error) {
    fin::FinaleLevel level;
    if (!fin::LoadFinaleLevel(census, fin::kLev5FinalStem, level, error)) return nullptr;
    fin::StoryBooks books;
    Lev5FinalAnchors anchors;
    if (!game_root.empty()) {
        if (!LoadStoryBooks(game_root, books, error)) return nullptr;
        if (!LoadBlockBoxes(game_root / "Maps/Lev5_Final.unr", census, level.flip_blocks, anchors.block_boxes, error)) return nullptr;
    }
    // The corridor runs from the MeetQuirrell CutScene to the touch CutScene
    // whose script switches BossQuirrelFlip off again (CutScene13).
    const auto scripts = LoadCutsceneScripts(census);
    for (const auto& s : scripts) {
        bool toggles = false;
        for (const auto& track : s.tracks)
            for (const auto& line : track) toggles |= Fold(line) == "trigger " + level.flip_tag;
        const auto* actor = ByName(census, s.object_name);
        if (!toggles || !actor) continue;
        if (s.tag == "meetquirrell") anchors.corridor_start = Loc(*actor);
        else if (Fold(s.object_name) == "cutscene13") {
            anchors.corridor_goal = Loc(*actor);
            anchors.corridor_goal_radius = actor->collision_radius_serialized ? actor->collision_radius : 40;
        }
    }
    if (anchors.corridor_goal_radius <= 0) { if (error) *error = "corridor end cutscene (CutScene13) missing"; return nullptr; }
    std::uint32_t seed = tuning.seed;
    if (seed == 0) {
        seed = 2166136261U;
        for (const auto& a : census.actors) seed = (seed ^ static_cast<std::uint32_t>(a.actor_reference)) * 16777619U;
    }
    auto runtime = std::make_shared<Lev5FinalRuntime>(std::move(level), std::move(books), std::move(anchors), tuning, seed);
    if (!runtime->ready()) { if (error) *error = "finale controllers rejected the level"; return nullptr; }
    return runtime;
}

TagRuntimeFactory Lev5FinalRuntimeFactory(Lev5FinalTuning tuning) {
    return [tuning](const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& root,
                    std::string* error) -> std::shared_ptr<TagRuntime> {
        return MakeLev5FinalRuntime(census, root, tuning, error);
    };
}

MapPlugin Lev5FinalPlugin(Lev5FinalTuning tuning) {
    MapPlugin p;
    p.map_id = kLev5FinalPluginMapId;
    p.name = "Lev5_Final";
    p.tag_runtime = Lev5FinalRuntimeFactory(tuning);
    p.route = {
        {StepKind::touch, "savepoint1", {}, 0, "save before the potion room"},
        {StepKind::touch, "cutscene3", {}, 0, "enter the potion room: fire walls up, Trigger PotionPuzzleControler"},
        {StepKind::runtime, "potion", {}, 0, "five rounds: Flipendo the magic bottle once the shuffle stops"},
        {StepKind::touch, "savepoint2", {}, 0, "save after the potion room"},
        {StepKind::touch, "cutscene11", {}, 0, "through the black fire: Quirrell walks into the block room"},
        {StepKind::touch, "trigger2", {}, 0, "stairs: PostQuirrelSilence"},
        {StepKind::touch, "trigger4", {}, 0, "stairs: opens blockroomdoor (CutScene11 opened and closed it)"},
        {StepKind::touch, "cutscene12", {}, 0, "MeetQuirrell: door slams, Trigger BossQuirrelFlip (on)"},
        {StepKind::runtime, "corridor", {}, 0, "push a VoldGridMover past ClosestBlockPos as cover, then walk to CutScene13"},
        {StepKind::touch, "cutscene13", {}, 0, "corridor end: Trigger BossQuirrelFlip (off), Quirrell leaves"},
        {StepKind::touch, "savepoint3", {}, 0, "save before the Erised chamber"},
        {StepKind::touch, "cutscene16", {}, 0,
         "Mirror of Erised: stone, RevealVoldeCutscene -> blocksVoldemortCut3 -> Trigger FinalQuirrelTrig"},
        {StepKind::runtime, "boss", {}, 0, "Voldemort: turn the mirror at him and stay behind it until 8 hits"},
    };
    // Spatial gates (doors, fire walls, the arena): BSP is not simulated.
    p.gates["cutscene3"] = {"mover:gradualmover0"};                // potion room door open: CutScene2 "trigger potionsroomdoor" is GradualMover0's Tags[0]
    p.gates["potion"] = {"scene:cutscene3"};
    p.gates["savepoint2"] = {"scene:cutscene6"};                   // fire walls cleared by PotionWin
    p.gates["cutscene11"] = {"scene:cutscene6"};
    p.gates["trigger2"] = {"scene:cutscene11"};
    p.gates["trigger4"] = {"scene:cutscene11"};
    p.gates["cutscene12"] = {"mover:gradualmover1@3"};             // blockroomdoor reopened by Trigger4
    p.gates["corridor"] = {"scene:cutscene12"};
    p.gates["cutscene13"] = {"runtime:corridor"};                  // the corridor is crossed
    p.gates["savepoint3"] = {"scene:cutscene13"};
    p.gates["cutscene16"] = {"scene:cutscene13"};
    p.gates["trigger0"] = {"scene:cutscene13"};                    // BensCoolCutscene sits in the chamber
    p.gates["boss"] = {"scene:cutscene1"};
    p.gates["cutscene17"] = {"runtime:boss"};                      // its R100 touch is in the arena
    p.notes = {
        "Runtime steps drive the finale controllers (FinaleRuntime) at 90 Hz with an ideal player; every controller "
        "TriggerEvent is fed back into the event graph, and every cutscene Trigger line reaches FinaleEvent.",
        "The graph has no TriggerGotoStoryBook / TriggerChangeLevel nodes: StoryBook 6 is the controller's interlude, its "
        "TriggerToSendWhenDone (ChangeLevel) is broadcast when the book closes, and the session reduces TriggerChangeLevel1.",
        "Player model: health 100 (baseHarry, assumed), 250 u/s, collision 17/42; corridor LOS = eye-to-Harry segment vs the "
        "four GridMover brushes; arena Harry keeps the mirror between himself and Voldemort at 140 u.",
        "Gates stand for BSP: the potion-room door, the fire walls (off after PotionWin), blockroomdoor, and the arena.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
