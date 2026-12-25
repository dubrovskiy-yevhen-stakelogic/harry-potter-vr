// Controller runs behind the broadcast steps of maps 2, 4, 6, 14
// and 16 (see quest_playthrough_proofs.h). Sources: the Quest runtime glue
// that drives the same controllers (android/.../quest_broom_runtime.inl,
// quest_broom_scene.inl, quest_return_scene.inl, quest_challenge_runtime.inl,
// quest_lev3_intro_runtime.inl).
#include "hpvr/quest_playthrough_proofs.h"

#include "hpvr/quest_broom_lesson.h"
#include "hpvr/quest_broom_session.h"
#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_firecracker.h"
#include "hpvr/quest_lev3_intro.h"
#include "hpvr/quest_malfoy.h"
#include "hpvr/quest_merchant.h"
#include "hpvr/quest_predungeon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <optional>
#include <span>

namespace hpvr::quest::playthrough {
namespace {

constexpr float kMetersPerUnreal = .02F;
constexpr float kTick = 1.0F / 72.0F;

std::string FoldText(std::string_view text) {
    std::string out(text);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return out;
}

std::string Format(const char* format, double a = 0, double b = 0, double c = 0, double d = 0) {
    char buffer[256];
    std::snprintf(buffer, sizeof buffer, format, a, b, c, d);
    return buffer;
}

std::string Join(const std::vector<std::string>& items) {
    std::string out;
    for (const auto& item : items) out += (out.empty() ? "" : ",") + item;
    return out;
}

const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto folded = FoldText(name);
    for (const auto& p : actor.serialized_properties)
        if (FoldText(p.name) == folded && p.array_index <= 0) return &p;
    return nullptr;
}
std::string NameValue(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    return p && p->text_value_serialized ? FoldText(p->text_value) : std::string{};
}
float FloatValue(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    float value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return std::isfinite(value) ? value : fallback;
}
std::int32_t IntValue(const wand::Hp1ActorVisual& actor, std::string_view name, std::int32_t fallback) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    std::int32_t value = 0;
    std::memcpy(&value, p->value.data(), 4);
    return value;
}

// Per-census cache: necessity re-runs and both proofs of a map replay the
// same controller run (the flykeys / quid2 proofs cache the same way).
template <class Key, class Make>
const ControllerRun& Cached(const wand::Hp1ActorVisualCensus& census, const Key& key, Make make) {
    struct Entry {
        std::uint64_t census{};
        Key key{};
        ControllerRun run;
    };
    static std::vector<Entry> entries;
    const auto fingerprint = CensusFingerprint(census);
    for (const auto& e : entries)
        if (e.census == fingerprint && e.key == key) return e.run;
    if (entries.size() > 32) entries.clear();
    entries.push_back({fingerprint, key, make()});
    return entries.back().run;
}

// ------------------------------------------------------------------ map 2

using broom::Point;
Point Add3(const Point& a, const Point& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point Sub3(const Point& a, const Point& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Point Scale3(const Point& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
float Dot3(const Point& a, const Point& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float Length3(const Point& a) { return std::sqrt(Dot3(a, a)); }
Point Unit3(const Point& a) { const float l = Length3(a); return l > 1e-6F ? Scale3(a, 1 / l) : Point{0, 0, 0}; }

struct BroomTrial {
    broom::SessionResult result;
    std::size_t hits{}, total{};
    float seconds{};
    bool finished{}, invalid{};
};

// One trial of the BroomPracticeReferee port (AdvanceBroom): hoop centres in
// metres on Unreal axes (Z up; bobbing hoops move fBobAmount*sin(2t) on Z),
// the 0.18 m hoop assist of BroomSessionConfig, a pilot at AirSpeedBoost.
BroomTrial FlyTrial(const broom::LessonMetadata& lesson, unsigned path, const Point& start, BroomPilot pilot) {
    std::array<std::vector<broom::Hoop>, 5> routes;
    std::array<std::vector<const broom::LessonHoop*>, 5> authored;  // by route position, for bobbing
    for (const auto& hoop : lesson.hoops) {
        if (hoop.path != path + 1) continue;
        const auto& p = hoop.center_unreal;
        routes[hoop.stage - 1].push_back({hoop.id, Scale3({p[0], p[1], p[2]}, kMetersPerUnreal), hoop.normal_unreal,
                                          std::min(hoop.collision_radius_unreal, hoop.collision_height_unreal) * kMetersPerUnreal});
        authored[hoop.stage - 1].push_back(&hoop);
    }
    broom::SessionConfig config;
    for (unsigned i = 0; i < 5; ++i) config.stages[i] = std::span<const broom::Hoop>(routes[i]);
    config.stage_time_bonuses = lesson.stage_seconds[path];
    config.minimum_hits = lesson.minimum_hits;
    config.hoop_assist_radius = .18F;
    BroomTrial trial;
    broom::SessionState session;
    if (!broom::BeginSession(session, config)) { trial.invalid = true; return trial; }
    trial.total = session.total_hoops;
    const float speed = lesson.boost_speed_unreal * kMetersPerUnreal;
    Point position = start;
    std::size_t aimed_stage = 99, aimed_index = 99;
    bool through = false;
    float side = 1;
    float limit = 0;
    for (const float s : config.stage_time_bonuses) limit += s;
    for (float t = 0; t < limit + 30; t += kTick) {
        for (unsigned stage = 0; stage < 5; ++stage)
            for (std::size_t i = 0; i < routes[stage].size(); ++i) {
                const auto& source = *authored[stage][i];
                auto center = Scale3({source.center_unreal[0], source.center_unreal[1], source.center_unreal[2]}, kMetersPerUnreal);
                if (source.bobbing) center[2] += source.bob_amount_unreal * kMetersPerUnreal * std::sin(t * 2.0F);
                routes[stage][i].center = center;
            }
        const bool hover = pilot == BroomPilot::minimum_pass && session.hits >= lesson.minimum_hits;
        if (!hover && session.stage < 5 && session.route.next_index < routes[session.stage].size()) {
            const auto& hoop = routes[session.stage][session.route.next_index];
            const auto normal = Unit3(hoop.normal);
            if (session.stage != aimed_stage || session.route.next_index != aimed_index) {
                aimed_stage = session.stage;
                aimed_index = session.route.next_index;
                through = false;
                side = Dot3(Sub3(position, hoop.center), normal) >= 0 ? 1.0F : -1.0F;
            }
            const auto before = Add3(hoop.center, Scale3(normal, side * 1.0F));
            const auto after = Sub3(hoop.center, Scale3(normal, side * 1.5F));
            if (!through && Length3(Sub3(before, position)) < .05F) through = true;
            const auto target = through ? after : before;
            const auto move = Sub3(target, position);
            const float step = std::min(Length3(move), speed * kTick);
            position = Add3(position, Scale3(Unit3(move), step));
        }
        const auto update = broom::AdvanceSession(session, config, position, kTick);
        if (session.status == broom::SessionStatus::Invalid) { trial.invalid = true; break; }
        if (update.finished) {
            trial.finished = true;
            trial.seconds = t;
            break;
        }
    }
    trial.hits = session.hits;
    trial.result = session.result;
    return trial;
}

ControllerRun BroomLessonRun(const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& root, BroomPilot pilot) {
    ControllerRun run;
    if (root.empty()) { run.detail = "no owned install: BroomPracticeReferee defaults live in system/Tut2.u"; return run; }
    const auto lesson = broom::LoadLessonMetadata(root, census);
    if (!lesson.valid) { run.detail = "broom::LoadLessonMetadata rejected the map: " + lesson.error; return run; }
    const wand::Hp1ActorVisual* harry = nullptr;
    for (const auto& a : census.actors)
        if (a.actor_reference == lesson.player_reference) harry = &a;
    if (!harry || !harry->location_serialized) { run.detail = "BroomHarry has no placed location"; return run; }
    const Point start = Scale3({harry->location_unreal.x, harry->location_unreal.y, harry->location_unreal.z}, kMetersPerUnreal);
    const unsigned path = lesson.first_path - 1;
    // StartBroomScene("intro", 0) at load: the referee's GameIntro scene.
    run.broadcasts.push_back("intro");
    std::string log = "BroomPracticeReferee path " + std::to_string(path + 1) + ", MinHoopsToPass " +
                      std::to_string(lesson.minimum_hits) + ", " + std::to_string(lesson.hoops.size()) + " hoops";
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        const auto trial = FlyTrial(lesson, path, start, pilot);
        if (trial.invalid) { run.detail = log + "; broom::BeginSession / AdvanceSession reported an invalid route"; return run; }
        if (!trial.finished) { run.detail = log + "; the trial never finished"; return run; }
        const std::string grade = broom::SessionResultTag(trial.result.grade);
        if (grade.empty()) { run.detail = log + "; EvaluateSession gave no grade"; return run; }
        if (!lesson.scenes_by_tag.contains(grade)) { run.detail = log + "; no CutScene is tagged " + grade; return run; }
        log += Format("; trial %.0f: %.0f/%.0f hoops in %.1f s", attempt + 1.0, double(trial.hits), double(trial.total), trial.seconds) +
               " -> " + grade + " (" + std::to_string(trial.result.house_points) + " points)";
        run.broadcasts.push_back(grade);  // StartBroomScene(SessionResultTag(grade))
        if (trial.result.passed) {
            run.broadcasts.push_back("exit");  // phase 2 scene ends: StartBroomScene("exit", 4)
            run.won = true;
            break;
        }
    }
    run.detail = "broom::Session (" + std::string(pilot == BroomPilot::minimum_pass ? "MinHoopsToPass pilot" : "every-hoop pilot") +
                 "): " + log + "; referee sent [" + Join(run.broadcasts) + "]";
    return run;
}

// ------------------------------------------------------------------ map 4

using grid_motion::Vec;
struct FloorTriangle {
    std::array<Vec, 3> vertices{};
    Vec minimum{}, maximum{}, normal{};
};
std::vector<FloorTriangle> Floor(const Vec& center, float y) {
    std::vector<FloorTriangle> floor(2);
    const float r = 60;
    floor[0].vertices = {{{center[0] - r, y, center[2] - r}, {center[0] + r, y, center[2] + r}, {center[0] + r, y, center[2] - r}}};
    floor[1].vertices = {{{center[0] - r, y, center[2] - r}, {center[0] - r, y, center[2] + r}, {center[0] + r, y, center[2] + r}}};
    for (auto& t : floor) {
        t.minimum = t.maximum = t.vertices[0];
        for (const auto& v : t.vertices)
            for (unsigned a = 0; a < 3; ++a) { t.minimum[a] = std::min(t.minimum[a], v[a]); t.maximum[a] = std::max(t.maximum[a], v[a]); }
        t.normal = {0, 1, 0};
    }
    return floor;
}
// Unreal (X forward, Y right, Z up) -> the scene frame (Y up) the duel runs in.
Vec SceneOf(const wand::Hp1BspVector& p) { return {p.y * kMetersPerUnreal, p.z * kMetersPerUnreal, -p.x * kMetersPerUnreal}; }
float Horizontal(const Vec& a, const Vec& b) { return std::hypot(a[0] - b[0], a[2] - b[2]); }

ControllerRun MalfoyDuelRun(const wand::Hp1ActorVisualCensus& census) {
    ControllerRun run;
    const wand::Hp1ActorVisual* boss = nullptr;
    for (const auto& a : census.actors)
        if (FoldText(a.qualified_class_name) == "harrypotter.bossrailmove") {
            if (boss) { run.detail = "two BossRailMove actors"; return run; }
            boss = &a;
        }
    if (!boss || !boss->location_serialized) { run.detail = "no placed BossRailMove (Malfoy)"; return run; }
    const auto move_tag = NameValue(*boss, "NavPoint_MoveTagName"), player_tag = NameValue(*boss, "NavPoint_HarryDistanceTagName");
    const auto first_throw = NameValue(*boss, "TriggerToSendOnFirstThrow"), defeated = NameValue(*boss, "TrigEventWhenDefeated");
    if (move_tag.empty() || player_tag.empty() || first_throw.empty() || defeated.empty()) {
        run.detail = "BossRailMove is missing a NavPoint tag, TriggerToSendOnFirstThrow or TrigEventWhenDefeated";
        return run;
    }
    malfoy::Config config;
    unsigned rails = 0, boundaries = 0;
    Vec boundary{};
    for (const auto& a : census.actors) {
        const auto tag = FoldText(a.tag);
        if (tag != move_tag && tag != player_tag) continue;
        if (!a.location_serialized || FoldText(a.qualified_class_name) != "engine.navigationpoint") continue;
        if (tag == move_tag) (rails++ == 0 ? config.rail_start : config.rail_end) = SceneOf(a.location_unreal);
        else { ++boundaries; boundary = SceneOf(a.location_unreal); }
    }
    if (rails != 2 || boundaries != 1) { run.detail = "BossRailMove needs two rail NavigationPoints and one Harry boundary"; return run; }
    config.start_speed = FloatValue(*boss, "GroundSpeed", 200) * kMetersPerUnreal;
    config.end_speed = FloatValue(*boss, "GroundSpeedEnd", 275) * kMetersPerUnreal;
    const auto hits = IntValue(*boss, "iNumHitsToBeat", 3);
    if (hits <= 0) { run.detail = "iNumHitsToBeat is not positive"; return run; }
    config.maximum_hits = static_cast<unsigned>(hits);
    if (!malfoy::Valid(config)) { run.detail = "malfoy::Valid rejects the rails or speeds"; return run; }
    // Animation lengths come from the cooked mesh in the runtime; 1 s each here.
    const malfoy::Timings timings;
    // Malfoy and Harry stand on one flat floor (BSP is not simulated): Malfoy's
    // origin is at his feet; his hit box is centred 0.7 m up, as the runtime's.
    auto spawn = SceneOf(boss->location_unreal);
    const float floor_y = spawn[1] - 42 * kMetersPerUnreal;
    spawn[1] = floor_y;
    const auto floor = Floor(spawn, floor_y);
    constexpr float kRadius = .3F, kHalf = .84F, kWalk = 3.0F;
    malfoy::State duel;
    if (!malfoy::Activate(duel, config, spawn)) { run.detail = "malfoy::Activate refused the spawn"; return run; }
    Vec harry = boundary;
    harry[1] = floor_y + kHalf;
    const Vec home = harry;
    // Step sideways along the rail direction (parallel to Malfoy's line).
    const auto rail = grid_motion::Sub(config.rail_end, config.rail_start);
    const float rail_length = std::hypot(rail[0], rail[2]);
    const Vec across{rail[0] / rail_length, 0, rail[2] / rail_length};
    std::array<cracker::Cracker, cracker::kCapacity> crackers{};
    std::array<Vec, cracker::kCapacity> aimed_at{};
    int health = 100;
    unsigned thrown = 0, returned = 0, blasts_on_harry = 0;
    bool carrying = false;
    Vec goal = harry;
    float seconds = 0;
    const float dt = .01F;
    for (; seconds < 600 && duel.phase != malfoy::Phase::Complete; seconds += dt) {
        const auto step = malfoy::Advance(duel, config, timings, dt);
        if (step.first_throw) run.broadcasts.push_back(first_throw);
        if (step.defeated) run.broadcasts.push_back(defeated);
        auto boss_center = duel.position;
        boss_center[1] = floor_y + .7F;
        if (step.throw_projectile)
            for (std::size_t i = 0; i < crackers.size(); ++i)
                if (!cracker::Active(crackers[i])) {
                    if (cracker::Spawn(crackers[i], boss_center, harry, step.projectile_fuse)) { ++thrown; aimed_at[i] = harry; }
                    break;
                }
        // Pilot: carry -> throw back at once; a landed cracker with fuse to
        // spare -> walk onto it; otherwise keep 2 m from every aim point and
        // every lying cracker.
        if (carrying) {
            for (auto& c : crackers)
                if (c.phase == cracker::Phase::Carried) {
                    auto hand = harry;
                    hand[1] += .15F;
                    const auto target = grid_motion::Add(duel.position, Vec{0, .7F, 0});
                    if (cracker::Release(c, hand, grid_motion::Sub(target, hand))) {
                        c.velocity = peeves::BallisticVelocity(hand, target, 11.F, cracker::kGravity);
                        ++returned;
                    }
                    carrying = false;
                    break;
                }
        } else {
            const cracker::Cracker* pick = nullptr;
            for (const auto& c : crackers)
                if (c.phase == cracker::Phase::Ground && c.fuse > Horizontal(c.position, harry) / kWalk + .3F &&
                    (!pick || Horizontal(c.position, harry) < Horizontal(pick->position, harry)))
                    pick = &c;
            const auto danger = [&](const Vec& at) {
                for (std::size_t i = 0; i < crackers.size(); ++i) {
                    const auto& c = crackers[i];
                    if (c.phase == cracker::Phase::Flying && !c.returned && Horizontal(aimed_at[i], at) < 2.0F) return true;
                    if (c.phase == cracker::Phase::Ground && &c != pick && Horizontal(c.position, at) < 2.0F) return true;
                }
                return false;
            };
            if (pick) {
                goal = pick->position;
                goal[1] = harry[1];
            } else if (danger(goal)) {
                for (const float offset : {2.5F, -2.5F, 5.0F, -5.0F, 7.5F, -7.5F}) {
                    const auto candidate = grid_motion::Add(home, grid_motion::Scale(across, offset));
                    if (!danger(candidate)) { goal = candidate; break; }
                }
            }
            const auto to = grid_motion::Sub(goal, harry);
            const float d = std::hypot(to[0], to[2]);
            if (d > 1e-4F) {
                const float move = std::min(d, kWalk * dt);
                harry[0] += to[0] / d * move;
                harry[2] += to[2] / d * move;
            }
        }
        for (auto& c : crackers) {
            if (c.phase == cracker::Phase::Ground && !carrying) {
                const auto d = grid_motion::Sub(c.position, harry);
                if (std::hypot(d[0], d[2]) < kRadius + .15F && std::abs(d[1]) < kHalf + .15F) carrying = cracker::PickUp(c);
            }
            if (c.phase == cracker::Phase::Carried) { c.position = harry; c.position[1] += .3F; }
            const auto impact = cracker::Advance(c, dt, floor, harry, boss_center, kRadius, kHalf);
            if (impact.player_damage) { health -= static_cast<int>(impact.player_damage); ++blasts_on_harry; }
            if (impact.boss_hit) (void)malfoy::Hit(duel, config);
        }
        if (health <= 0) {
            (void)malfoy::Lose(duel);
            run.detail = Format("malfoy duel lost: Harry's health ran out after %.1f s (%.0f of %.0f hits on Malfoy)", seconds,
                                double(duel.hits), double(config.maximum_hits));
            return run;
        }
    }
    run.won = duel.phase == malfoy::Phase::Complete && duel.hits == config.maximum_hits;
    run.detail = Format("malfoy::State (GroundSpeed %.2f-%.2f m/s, iNumHitsToBeat %.0f): ", config.start_speed, config.end_speed,
                        double(config.maximum_hits)) +
                 Format("%.0f crackers thrown, %.0f returned, %.0f blasts on Harry (health %.0f)", thrown, returned, blasts_on_harry, health) +
                 (run.won ? ", defeated" : ", not defeated") + Format(" after %.1f s", seconds) +
                 "; BossRailMove sent [" + Join(run.broadcasts) + "]";
    return run;
}

// ------------------------------------------------------------------ map 6

ControllerRun DevilsSnareRun(const wand::Hp1ActorVisualCensus& census) {
    using namespace creature_sys;
    ControllerRun run;
    CreatureCensus parsed;
    std::string error;
    if (!LoadCreatureCensus(census, parsed, nullptr, &error)) { run.detail = "LoadCreatureCensus rejected the map: " + error; return run; }
    if (parsed.snares.empty() || parsed.encounters.empty()) { run.detail = "no DevilsSnare plants or encounter"; return run; }
    CreatureDirector director;
    if (!director.Load(parsed)) { run.detail = "CreatureDirector::Load failed"; return run; }
    // Harry stands 3 m from the room's centre: inside Incendio range of every plant.
    Vec3 center{};
    for (const auto& s : parsed.snares) for (unsigned a = 0; a < 3; ++a) center[a] += s.position[a] / static_cast<float>(parsed.snares.size());
    Context ctx;
    ctx.harry = center;
    ctx.harry[0] += 150;
    unsigned casts = 0;
    float next_cast = 0, seconds = 0;
    bool killed = false;
    const float dt = 1.0F / 90.0F;
    std::vector<std::string> events;
    for (; seconds < 600 && !director.snares().defeated(); seconds += dt) {
        director.Advance(dt, ctx);
        if (seconds >= next_cast) {
            for (const auto& target : director.SpellTargets()) {
                const auto& plants = director.snares().plants();
                const auto plant = std::ranges::find_if(plants, [&](const auto& p) { return p.config.actor == target.actor; });
                if (plant == plants.end() || !target.targetable) continue;
                if (plant->phase != SnarePhase::Growing && plant->phase != SnarePhase::Grown) continue;
                if (plant->config.target_only_when_fully_grown && plant->phase != SnarePhase::Grown) continue;
                if (director.ApplySpell(target.actor, Spell::Incendio, ctx)) ++casts;
                next_cast = seconds + 1.0F;  // one Incendio a second
                break;
            }
        }
        for (const auto& e : director.DrainEffects()) {
            if (e.kind == EffectKind::KillHarry) killed = true;
            if (e.kind == EffectKind::TriggerEvent) run.broadcasts.push_back(FoldText(e.name));
        }
        if (killed) break;
    }
    for (int i = 0; i < 90 && !killed; ++i) {  // the relay is sent from the last plant's retract
        director.Advance(dt, ctx);
        for (const auto& e : director.DrainEffects()) {
            if (e.kind == EffectKind::KillHarry) killed = true;
            if (e.kind == EffectKind::TriggerEvent) run.broadcasts.push_back(FoldText(e.name));
        }
    }
    run.won = director.snares().defeated() && !killed;
    run.detail = Format("creature_sys::DevilsSnareField (%.0f plants, %.0f encounter): %.0f Incendio casts", double(parsed.snares.size()),
                        double(parsed.encounters.size()), casts) +
                 (killed ? ", Harry killed" : "") + (run.won ? ", wilted for good" : ", not defeated") + Format(" after %.1f s", seconds) +
                 "; the encounter sent [" + Join(run.broadcasts) + "]";
    return run;
}

// ------------------------------------------------------------ Maps 14, 16

// The shipped sale path. The Quest runtime loads the sale like this:
// map 14 LoadLev3IntroRuntime (lev3_intro::LoadCensus, Fred0 = merchants.front(),
// the Tag of the card scene); map 16 LoadPreDungeonRuntime
// (predungeon::LoadMetadata().sale). Every frame it gates the bump with
// merchant::DecideBumpSale (AdvanceLev3Intro on map 14, the Return-style bump
// loop of quest_challenge_runtime.inl on map 16), dispatches the scene tag on
// `sell`, then spends the beans, remembers the merchant and disarms. This
// proof walks Harry through that gate frame by frame. The card is census
// data: merchant::FindSaleReward follows the scene's Trigger line to the
// wizard-card SpawnThingy; the cutscene itself is not run here.
struct SaleData {
    std::int32_t merchant = 0;
    unsigned price = 0;
    std::string scene_tag;
    std::string source;
};

std::optional<SaleData> ShippedSaleData(const wand::Hp1ActorVisualCensus& census, unsigned map_id, std::string& why) {
    SaleData data;
    if (map_id == kLev3IntroMapId) {
        const auto roles = lev3_intro::LoadCensus(census);
        if (!roles.valid || roles.merchants.empty()) { why = "lev3_intro::LoadCensus: " + roles.error; return std::nullopt; }
        const auto* scene = roles.Scene(roles.card_sale);
        data.merchant = roles.merchants.front().actor_reference;
        data.price = roles.merchants.front().price;
        data.scene_tag = scene ? scene->tag : std::string{};
        data.source = "lev3_intro::LoadCensus (" + roles.card_sale + ")";
    } else if (map_id == kLev3PreDungeonMapId) {
        std::string error;
        const auto meta = predungeon::LoadMetadata(census, &error);
        if (!meta) { why = "predungeon::LoadMetadata rejected the map: " + error; return std::nullopt; }
        if (meta->sale_reward.card_id != predungeon::kWildsmithCard) { why = "predungeon metadata does not sell WCWildsmith"; return std::nullopt; }
        data.merchant = meta->sale.merchant;
        data.price = meta->sale.price;
        data.scene_tag = meta->sale.scene_tag;
        data.source = "predungeon::LoadMetadata";
    } else {
        why = "no wizard-card sale proof for map " + std::to_string(map_id);
        return std::nullopt;
    }
    if (!data.merchant || !data.price || data.scene_tag.empty()) {
        why = data.source + " has no sale (the runtime rejects the map)";
        return std::nullopt;
    }
    return data;
}

ControllerRun WizardCardSaleRun(const wand::Hp1ActorVisualCensus& census, unsigned map_id) {
    ControllerRun run;
    const auto sales = merchant::LoadSales(census);
    if (!sales || sales->empty()) { run.detail = "merchant::LoadSales finds no merchant"; return run; }
    std::string why;
    const auto data = ShippedSaleData(census, map_id, why);
    if (!data) { run.detail = why; return run; }
    const auto scanned = std::ranges::find_if(*sales, [&](const auto& s) { return s.merchant == data->merchant; });
    if (scanned == sales->end() || scanned->price != data->price || FoldText(scanned->scene_tag) != FoldText(data->scene_tag)) {
        run.detail = data->source + " and merchant::LoadSales disagree on the sale";
        return run;
    }
    const auto reward = merchant::FindSaleReward(census, *scanned);
    if (!reward) { run.detail = "the sale scene spawns no wizard card (FindSaleReward)"; return run; }

    // Runtime state: the bump arming, the per-save sold flag and the purse.
    bool armed = false, sold = false;
    unsigned beans = 0;
    int sales_made = 0;
    float sold_at = 0;
    merchant::BumpSale last = merchant::BumpSale::out_of_reach;
    struct Frame { bool controlled = false, busy = false, clear = true; };
    const auto tick = [&](float distance, const Frame& f) {
        last = merchant::DecideBumpSale(armed, data->price, data->scene_tag,
                                        merchant::BumpFrame{f.controlled, distance, beans, sold, f.busy}, [&] { return f.clear; });
        if (last != merchant::BumpSale::sell) return false;
        run.broadcasts.push_back(FoldText(data->scene_tag));  // c.graph.Dispatch(sale_tag)
        armed = false; sold = true; beans -= data->price; ++sales_made; sold_at = distance;
        return true;
    };
    const auto walk = [&](float from, float to, const Frame& f) {  // 1.4 m/s, one decision per 72 Hz frame
        const float step = 1.4F * kTick;
        const int frames = std::max(1, static_cast<int>(std::ceil(std::abs(to - from) / step)));
        for (int i = 1; i <= frames; ++i)
            if (tick(from + (to - from) * static_cast<float>(i) / static_cast<float>(frames), f)) return true;
        return false;
    };
    const auto hold = [&](float distance, const Frame& f) {
        for (int i = 0; i < 72; ++i) if (tick(distance, f)) return true;
        return false;
    };
    const auto fail = [&](const std::string& what) {
        run.detail = what + " (last decision " + merchant::BumpSaleName(last) + ")";
        run.broadcasts.clear();
        run.won = false;
        return run;
    };
    constexpr float kNear = 1.5F, kFar = 3.0F, kAfterScene = 2.25F;  // CutScene7 leaves Harry ~2.25 m from Fred
    const Frame plain{}, cutscene{true, false, true}, busy{false, true, true}, wall{false, false, false};

    beans = data->price;
    if (hold(kAfterScene, cutscene)) return fail("sold while a cutscene controls the world");
    if (walk(kAfterScene, kNear, plain) || last != merchant::BumpSale::out_of_reach)
        return fail("sold without a fresh approach after the scene");
    beans = data->price - 1;
    if (walk(kNear, kFar, plain) || walk(kFar, kNear, plain) || last != merchant::BumpSale::closed)
        return fail("sold with salePrice-1 beans");
    beans = data->price;
    if (hold(kNear, busy) || last != merchant::BumpSale::busy) return fail("sold over dialogue or a lesson");
    if (hold(kNear, wall) || last != merchant::BumpSale::blocked) return fail("sold through a wall");
    if (hold(kNear, cutscene) || hold(kNear, plain) || last != merchant::BumpSale::out_of_reach)
        return fail("sold after a cutscene without walking out past 2.3 m");
    if (walk(kNear, kFar, plain) || !walk(kFar, kNear, plain)) return fail("refused salePrice beans on a fresh approach");
    const float first_sale = sold_at;
    beans = 999;
    if (walk(kNear, kFar, plain) || walk(kFar, kNear, plain) || last != merchant::BumpSale::closed || sales_made != 1)
        return fail("sold twice");
    run.won = true;
    run.detail = data->source + ": merchant #" + std::to_string(data->merchant) + " salePrice " + std::to_string(data->price) +
                 "; merchant::DecideBumpSale (the shipped gate) refuses a cutscene, a stale approach, salePrice-1, dialogue, "
                 "a wall and a second sale, and sells on a fresh approach" + Format(" at %.2f m", first_sale) + " -> [" +
                 Join(run.broadcasts) + "]; census: scene #" + std::to_string(reward->scene) + " Trigger " + reward->spawn_tag +
                 " spawns card " + std::to_string(reward->card_id) + " (the cutscene runtime is not run)";
    return run;
}

}  // namespace

std::uint64_t CensusFingerprint(const wand::Hp1ActorVisualCensus& census) {
    std::uint64_t hash = 1469598103934665603ULL;
    const auto mix = [&](std::string_view bytes) {
        for (const char c : bytes) { hash ^= static_cast<unsigned char>(c); hash *= 1099511628211ULL; }
        hash ^= 0xff; hash *= 1099511628211ULL;
    };
    for (const auto& a : census.actors) {
        mix(std::to_string(a.actor_reference));
        mix(a.qualified_class_name);
        mix(a.object_name);
        mix(a.tag);
        mix(a.event);
        mix(std::string_view(reinterpret_cast<const char*>(&a.location_unreal), sizeof a.location_unreal));
        for (const auto& p : a.serialized_properties) {
            mix(p.name);
            mix(std::to_string(p.array_index) + (p.boolean_value ? "1" : "0"));
            mix(p.text_value);
            mix(std::string_view(reinterpret_cast<const char*>(p.value.data()), p.value.size()));
        }
    }
    return hash;
}

bool ControllerSent(const ControllerRun& run, std::string_view tag, std::string& detail) {
    detail = run.detail;
    return run.won && std::ranges::find(run.broadcasts, FoldText(tag)) != run.broadcasts.end();
}

ControllerRun PlayBroomLesson(const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& game_root, BroomPilot pilot) {
    return Cached(census, std::pair{game_root.string(), static_cast<int>(pilot)},
                  [&] { return BroomLessonRun(census, game_root, pilot); });
}
ControllerRun PlayMalfoyDuel(const wand::Hp1ActorVisualCensus& census) {
    return Cached(census, 0, [&] { return MalfoyDuelRun(census); });
}
ControllerRun PlayDevilsSnare(const wand::Hp1ActorVisualCensus& census) {
    return Cached(census, 0, [&] { return DevilsSnareRun(census); });
}
ControllerRun PlayWizardCardSale(const wand::Hp1ActorVisualCensus& census, unsigned map_id) {
    return Cached(census, map_id, [&] { return WizardCardSaleRun(census, map_id); });
}

}  // namespace hpvr::quest::playthrough
