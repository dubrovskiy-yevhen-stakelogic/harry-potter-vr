#include "hpvr/quest_remchase.h"
#include "hpvr/quest_remchase_scene.h"

#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {
using namespace hpvr;
using namespace hpvr::quest;
using Property = wand::Hp1ClassDefaultProperty;
using Point = interp::Point;
std::size_t checks = 0;

void Check(bool ok, const char* message) {
    ++checks;
    if (!ok) throw std::runtime_error(message);
}
bool Near(float a, float b, float tolerance) { return std::abs(a - b) <= tolerance; }
float Dist(const Point& a, const Point& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

Property Bits(std::string name, std::uint8_t kind, std::uint32_t bits) {
    Property p;
    p.name = std::move(name);
    p.kind = kind;
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    return p;
}
Property Float(std::string name, float v) { return Bits(std::move(name), 4, std::bit_cast<std::uint32_t>(v)); }
Property Int(std::string name, std::int32_t v) { return Bits(std::move(name), 2, std::bit_cast<std::uint32_t>(v)); }
Property Name(std::string name, std::string v) {
    Property p;
    p.name = std::move(name); p.kind = 6; p.text_value = std::move(v); p.text_value_serialized = true;
    return p;
}
Property Vec(std::string name, Point v) {
    Property p;
    p.name = std::move(name); p.kind = 10; p.structure_name = "Vector";
    for (float f : v) {
        const auto bits = std::bit_cast<std::uint32_t>(f);
        for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    }
    return p;
}
Property Bool(std::string name, bool v) {
    Property p;
    p.name = std::move(name); p.kind = 3; p.boolean_value = v; p.boolean_value_serialized = true;
    return p;
}
Property Byte(std::string name, std::uint8_t v) {
    Property p;
    p.name = std::move(name); p.kind = 1; p.value = {v};
    return p;
}

struct CensusBuilder {
    wand::Hp1ActorVisualCensus census;
    std::int32_t next = 1;
    CensusBuilder() { census.status = wand::Hp1ProfileStatus::ok; }
    wand::Hp1ActorVisual& Add(const char* cls, Point at = {}, const char* tag = "") {
        wand::Hp1ActorVisual a;
        a.actor_reference = next++;
        a.object_name = std::string(cls) + std::to_string(a.actor_reference);
        a.qualified_class_name = cls;
        a.location_serialized = true;
        a.location_unreal = {at[0], at[1], at[2]};
        a.tag = tag;
        a.tag_serialized = *tag != '\0';
        census.actors.push_back(std::move(a));
        return census.actors.back();
    }
    void Ip(const char* tag, float position, Point at, Point control, bool end = false, float speed = 400) {
        auto& a = Add("Engine.InterpolationPoint", at, tag);
        if (position != 0) a.serialized_properties.push_back(Int("Position", static_cast<std::int32_t>(position)));
        a.serialized_properties.push_back(Vec("StartControlPoint", control));
        a.serialized_properties.push_back(Vec("EndControlPoint", {-control[0], -control[1], -control[2]}));
        a.serialized_properties.push_back(Float("DesiredSpeed", speed));
        if (end) a.serialized_properties.push_back(Bool("bEndOfPath", true));
    }
};

// A 4000x4000 UU square course, counter-clockwise, with a short intro and a
// two-point Remembrall throw.
wand::Hp1ActorVisualCensus SyntheticMap() {
    CensusBuilder b;
    b.Add("HarryPotter.BroomHarry", {-200, 0, 0}).serialized_properties = {Float("AirSpeed", 800)};
    auto& draco = b.Add("Hub2.BroomDraco", {-100, -300, 0});
    draco.serialized_properties = {Float("fNearSpeed", 720), Name("Path", "IPDraco"), Name("Path_Intro", "IPDraco_Intro")};
    b.Add("Hub2.RemembrallReferee", {}, "GameReferee");
    b.Add("Hub2.ThrownRemembrall", {0, 0, 100}, "Remembrall").serialized_properties = {Name("Path", "IPRemembrall")};
    b.Add("HPBase.CutScene", {}, "Intro");
    b.Add("HPBase.CutScene", {}, "Win");
    b.Add("HPBase.CutScene", {});  // untagged scenes are ignored
    b.Add("Engine.LevelInfo");
    b.Add("Engine.LevelInfo");
    // Shuffled positions: the parser must order by Position, not export order.
    b.Ip("IPDraco", 20, {4000, 4000, 0}, {-300, 0, 0});
    b.Ip("IPDraco", 0, {0, 0, 0}, {300, 0, 0});
    b.Ip("IPDraco", 30, {0, 4000, 0}, {0, -300, 0});
    b.Ip("IPDraco", 10, {4000, 0, 0}, {0, 300, 0});
    b.Ip("IPDraco_Intro", 0, {-100, -300, 0}, {50, 50, 0}, false, 5);
    b.Ip("IPDraco_Intro", 5, {-50, -150, 0}, {50, 50, 0}, false, 100);
    b.Ip("IPDraco_Intro", 10, {-1, -1, -1}, {0, 0, 0}, true, 400);
    b.Ip("IPRemembrall", 0, {0, 0, 100}, {0, 10, 0});
    b.Ip("IPRemembrall", 1, {0, 400, 100}, {0, -10, 0}, true, 0);
    auto& box = b.Add("Engine.BlockAll", {2000, -600, 0});
    box.collision_radius = 300; box.collision_radius_serialized = true;
    box.collision_height = 200; box.collision_height_serialized = true;
    box.rotation_units[1] = 16384;
    box.serialized_properties = {Byte("CollideType", 2), Float("CollisionWidth", 50)};
    auto& pillar = b.Add("Engine.BlockAll", {2000, 2000, 0});
    pillar.collision_radius = 1500; pillar.collision_radius_serialized = true;
    b.Add("HProps.RememberallChaseArrow", {100, 100, 0});
    return b.census;
}

void PathFollower() {
    std::vector<interp::PathPoint> square;
    const std::array<Point, 4> corners{{{0, 0, 0}, {1000, 0, 0}, {1000, 1000, 0}, {0, 1000, 0}}};
    for (unsigned i = 0; i < 4; ++i) {
        interp::PathPoint p;
        p.position = float(30 - i * 10);  // reversed on purpose
        p.location = corners[3 - i];
        p.desired_speed = 400;
        square.push_back(p);
    }
    auto loop = interp::BuildPath("square", square);
    Check(loop.valid && loop.loop && loop.segments.size() == 4, "a path without bEndOfPath wraps to Position 0");
    Check(Near(loop.length, 4000, 1), "straight Bezier segments measure their chord length");
    auto f = interp::StartAt(loop, 0);
    Check(!interp::Advance(loop, f, 1500), "looping paths never report FinishedInterpolation");
    auto s = interp::Evaluate(loop, f);
    Check(Near(s.location[0], 1000, 1) && Near(s.location[1], 500, 1), "arc-length follower lands half way up side two");
    Check(Near(s.forward[1], 1, .01F), "follower forward follows the segment tangent");
    (void)interp::Advance(loop, f, 3000);
    Check(f.laps == 1 && f.segment == 0, "the closing segment wraps onto the first segment");
    s = interp::Evaluate(loop, f);
    Check(Near(s.location[0], 500, 1) && Near(s.location[1], 0, 1), "lap distance is preserved across the wrap");

    square.back().end_of_path = true;  // Position 0 is not the last one
    Check(!interp::BuildPath("bad", square).valid, "bEndOfPath on a non-final point is rejected");
    square.back().end_of_path = false;
    square.front().end_of_path = true;  // Position 30 is last
    auto open = interp::BuildPath("open", square);
    Check(open.valid && !open.loop && open.segments.size() == 3, "bEndOfPath closes the path");
    f = interp::StartAt(open, 0);
    Check(interp::Advance(open, f, 5000) && f.finished, "the end of an open path reports FinishedInterpolation once");
    Check(!interp::Advance(open, f, 10), "a finished follower does not move again");
    s = interp::Evaluate(open, f);
    Check(Near(s.location[0], 0, .5F) && Near(s.location[1], 1000, .5F), "a finished follower rests on the last point");

    // Curved segment with control points stays within the control hull.
    std::vector<interp::PathPoint> curve(2);
    curve[0].location = {0, 0, 0}; curve[0].start_control = {0, 500, 0};
    curve[1].position = 1; curve[1].location = {1000, 0, 0}; curve[1].end_control = {0, 500, 0};
    curve[1].end_of_path = true;
    auto arc = interp::BuildPath("arc", curve);
    Check(arc.valid && arc.length > 1000 && arc.length < 2000, "Bezier control points bend the segment");
    f = interp::StartAt(arc, 0);
    (void)interp::Advance(arc, f, arc.length * .5F);
    s = interp::Evaluate(arc, f);
    Check(Near(s.location[0], 500, 5) && Near(s.location[1], 375, 5), "the arc midpoint is the cubic Bezier midpoint");

    Check(!interp::GoingWrongWay(loop, {500, 10, 0}, {1, 0, 0}), "flying with the course is not wrong-way");
    Check(interp::GoingWrongWay(loop, {500, 10, 0}, {-1, 0, 0}), "flying against the course is wrong-way");
    Check(!interp::GoingWrongWay(loop, {10, 10, 0}, {1, 1, 0}), "cutting a corner diagonally is tolerated");
}

void Blockers() {
    blockers::Blocker box;
    box.box = true; box.center = {0, 0, 0}; box.radius = 300; box.width = 50; box.half_height = 200;
    box.yaw_radians = 1.5707964F;  // local x now points along world y
    Check(blockers::Blocked(std::span(&box, 1), {0, 250, 0}, 10), "a yawed box blocks along its rotated long axis");
    Check(!blockers::Blocked(std::span(&box, 1), {250, 0, 0}, 10), "a yawed box is thin along its rotated width");
    Point p{40, 0, 0};
    Check(blockers::ResolveSphere(std::span(&box, 1), p, 20) && p[0] >= 70, "a sphere is pushed out through the nearest face");
    Check(!blockers::Blocked(std::span(&box, 1), {0, 0, 260}, 20), "spheres above a box top are clear");
    // A heightless BlockAll is an Actor-default 22-UU slab, not a column.
    blockers::Blocker slab;
    slab.center = {0, 0, 0}; slab.radius = 1500; slab.half_height = blockers::kActorDefaultCollisionHeight;
    Check(!blockers::Blocked(std::span(&slab, 1), {1400, 0, 400}, 50), "a 22-UU slab does not block far below it");
    Check(blockers::Blocked(std::span(&slab, 1), {1400, 0, -60}, 50), "a 22-UU slab blocks a sphere touching it");
    // Rising into the underside is a ceiling contact: resolved, but no wall hit.
    p = {200, 0, -60};
    Point n{};
    bool wall = false;
    Check(blockers::ResolveSphere(std::span(&slab, 1), p, 50, &n, &wall) && p[2] <= -72 && !wall &&
              blockers::IsCeilingContact(n),
          "a capsule rising into a 22-UU slab is pushed down without wall damage");
    // The rim of the same slab is a side contact and does count as a wall hit.
    p = {1540, 0, 0};
    wall = false;
    Check(blockers::ResolveSphere(std::span(&slab, 1), p, 50, &n, &wall) && wall && !blockers::IsCeilingContact(n),
          "side contact with a slab counts as a wall hit");
    // Landing on top (normal +z) is not a ceiling either (retail HitWall only skips Z < -0.9999).
    p = {200, 0, 60};
    wall = false;
    Check(blockers::ResolveSphere(std::span(&slab, 1), p, 50, &n, &wall) && wall && n[2] > .99F,
          "touching a slab's top counts as a wall hit");
}

remchase::Metadata Synthetic() {
    auto m = remchase::ParseMetadata(SyntheticMap());
    if (!m.valid) throw std::runtime_error("synthetic metadata: " + m.error);
    return m;
}

void MetadataParsing() {
    const auto m = Synthetic();
    Check(m.tuning.near_speed == 720 && m.tuning.far_speed == 600 && m.tuning.bumps_to_win == 5,
          "instance fNearSpeed overrides the retail default; other defaults stay");
    Check(m.draco_main.points.size() == 4 && m.draco_main.loop && m.draco_main.points[1].location[0] == 4000,
          "IPDraco is ordered by Position and loops");
    Check(m.draco_route.points.size() == 6 && m.intro_segments == 2 && m.draco_route.loop_segment == 2,
          "the intro splice keeps two intro points and loops onto IPDraco only");
    Check(m.draco_route.points[2].location[0] == 0 && m.draco_route.points[2].desired_speed == 400,
          "SplicePaths overwrites the intro end with IPDraco Position 0");
    Check(!m.remembrall_path.loop && m.remembrall_path.points.size() == 2, "IPRemembrall ends with bEndOfPath");
    Check(m.blockers.blockers.size() == 2 && m.blockers.blockers[0].box && !m.blockers.blockers[1].box &&
          m.blockers.blockers[1].half_height == blockers::kActorDefaultCollisionHeight,
          "BlockAll CT_Box and heightless cylinders (Actor default height 22) are recovered");
    Check(m.tuning.bludger_damage == 4, "bludger mines use the Hub2.Bludger Damage=4 default");
    Check(m.arrows.size() == 1 && m.level_infos == 2, "course arrows and leftover LevelInfos are tolerated");
    auto broken = SyntheticMap();
    std::erase_if(broken.actors, [](const auto& a) { return a.qualified_class_name == "Hub2.BroomDraco"; });
    Check(!remchase::ParseMetadata(broken).valid, "a map without BroomDraco is rejected");
    broken = SyntheticMap();
    broken.actors.push_back(broken.actors.front());
    Check(!remchase::ParseMetadata(broken).valid, "duplicate BroomHarry roles are rejected");
}

struct Tally {
    unsigned bumps = 0, bludgers = 0, explosions = 0, timeouts = 0, final_bumps = 0, wins = 0, restarts = 0,
             wrong_on = 0, wrong_off = 0, hurt = 0, deaths = 0, thrown = 0, arrived = 0, bump_phases = 0;
};
void Count(Tally& t, remchase::Chase& c) {
    using K = remchase::EventKind;
    for (const auto& e : remchase::TakeEvents(c)) switch (e.kind) {
        case K::DracoBumped: ++t.bumps; break;
        case K::BludgerDropped: ++t.bludgers; break;
        case K::BludgerExploded: ++t.explosions; break;
        case K::BumpPhaseTimedOut: ++t.timeouts; break;
        case K::BumpPhaseStarted: ++t.bump_phases; break;
        case K::FinalBump: ++t.final_bumps; break;
        case K::PlayWinScene: ++t.wins; break;
        case K::RestartMap: ++t.restarts; break;
        case K::WrongWayShown: ++t.wrong_on; break;
        case K::WrongWayHidden: ++t.wrong_off; break;
        case K::HarryHurt: ++t.hurt; break;
        case K::HarryDied: ++t.deaths; break;
        case K::RemembrallThrown: ++t.thrown; break;
        case K::RemembrallArrived: ++t.arrived; break;
        default: break;
    }
}

// Autopilot: fly straight at Draco at boost speed, back off after each touch
// until the contact separates, and press Action once the bump window opens.
struct Pilot {
    Point position{};
    Point velocity{};
    bool backing = false;
    bool press_action = true;
    float wait_before_action = 1;
};
remchase::Input Fly(Pilot& p, const remchase::Chase& c, const remchase::Metadata& m, float dt) {
    using namespace interp::path_detail;
    const auto to = Sub(c.draco.location, p.position);
    const float d = Length(to);
    if (c.touching) p.backing = true;
    if (p.backing && d > m.tuning.touch_distance * 1.4F) p.backing = false;
    const float speed = remchase::HarrySpeed(c, m, !p.backing) * (p.backing ? .5F : 1.0F);
    p.velocity = Scale(Normalize(to), speed);
    p.position = Add(p.position, Scale(p.velocity, dt));
    remchase::Input in;
    in.harry_location = p.position;
    in.harry_velocity = p.velocity;
    in.action_pressed = p.press_action && remchase::BumpPromptVisible(c) && c.phase_time >= p.wait_before_action;
    return in;
}

void ChaseWin(const remchase::Metadata& m, float max_seconds, const char* label) {
    auto c = remchase::StartChase(m, 1234);
    Pilot pilot;
    pilot.position = m.player_location;
    Tally tally;
    const float dt = 1.0F / 72;
    Check(remchase::HarrySpeed(c, m, true) == 0 && !remchase::HarryControllable(c), "Harry is held during the intro");
    Check(remchase::OnCutsceneTrigger(c, m, "GameReferee") && c.phase == remchase::Phase::Intro2 &&
          c.draco.phase == remchase::DracoPhase::Fly, "the first referee cue sends Draco flying");
    for (int i = 0; i < 72 * 3; ++i) { remchase::Advance(c, m, {pilot.position}, dt); Count(tally, c); }
    Check(c.phase == remchase::Phase::Intro2 && Dist(c.draco.location, m.draco_location) > 50,
          "Draco pulls away along the intro path while Harry waits");
    Check(remchase::OnCutsceneTrigger(c, m, "gamereferee") && c.phase == remchase::Phase::Play, "the second cue releases Harry");
    float seconds = 0;
    bool ramp_checked = false;
    while (c.phase != remchase::Phase::Won && seconds < max_seconds) {
        const auto in = Fly(pilot, c, m, dt);
        if (!ramp_checked && c.play_time > .1F) {
            Check(remchase::HarrySpeed(c, m, false) < m.tuning.harry_normal_speed * .2F, "Harry's speed ramps up from AirSpeed 10");
            ramp_checked = true;
        }
        remchase::Advance(c, m, in, dt);
        Count(tally, c);
        seconds += dt;
        Check(c.phase != remchase::Phase::Lost && c.phase != remchase::Phase::Dying, label);
    }
    Check(c.phase == remchase::Phase::Won, label);
    Check(tally.bumps == m.tuning.bumps_to_win - 1 && tally.bump_phases == 1 && tally.final_bumps == 1 && tally.wins == 1,
          "four passive bumps open one bump window and Action wins");
    Check(remchase::DracoHealth(c, m) == 0, "Malfoy's health bar is empty after the final bump");
    Check(c.draco.phase == remchase::DracoPhase::Idle, "Draco hovers after Spin_Out");
    Check(remchase::OnCutsceneTrigger(c, m, "Remembrall") && c.remembrall_visible, "the win cutscene throws the Remembrall");
    for (int i = 0; i < 72 * 5 && c.remembrall_visible; ++i) { remchase::Advance(c, m, {}, dt); Count(tally, c); }
    Check(tally.thrown == 1 && tally.arrived == 1 && !c.remembrall_visible, "the Remembrall hides when it reaches Harry's mark");
    const auto& end = m.remembrall_path.points.back().location;
    Check(Dist(c.remembrall_location, end) < 1, "the throw ends on the last IPRemembrall point");
    std::cout << label << " seconds=" << seconds << " bludgers=" << tally.bludgers << " health=" << c.health << '\n';
}

void BumpTimeout(const remchase::Metadata& m) {
    auto c = remchase::StartChase(m, 99);
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    Pilot pilot;
    pilot.position = m.player_location;
    pilot.press_action = false;
    Tally tally;
    const float dt = 1.0F / 60;
    for (int i = 0; i < 60 * 240 && tally.timeouts == 0; ++i) {
        remchase::Advance(c, m, Fly(pilot, c, m, dt), dt);
        Count(tally, c);
        Check(c.phase != remchase::Phase::Lost, "the timeout scenario survives");
    }
    Check(tally.bump_phases == 1 && tally.timeouts == 1 && c.phase == remchase::Phase::Play &&
          c.draco.bumps == m.tuning.bumps_to_win - 2, "an unanswered bump window rolls the bump count back by one");
    pilot.press_action = true;
    for (int i = 0; i < 60 * 240 && c.phase != remchase::Phase::Won; ++i) {
        remchase::Advance(c, m, Fly(pilot, c, m, dt), dt);
        Count(tally, c);
    }
    Check(c.phase == remchase::Phase::Won && tally.bump_phases == 2,
          "one more touch re-arms the bump window and the chase can still be won");
}

// BroomHarry.TakeDamage and HitWall only act in state PlayerWalking; GameBump
// puts Harry in Pursue, so mines still pop but neither they nor walls hurt him.
void BumpInvulnerable(const remchase::Metadata& m) {
    const float dt = 1.0F / 60;
    auto c = remchase::StartChase(m, 11);
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    c.phase = remchase::Phase::Bump;
    c.phase_time = 0;
    c.bump_action_used = false;
    remchase::Input in;
    in.harry_location = m.player_location;
    c.mines.push_back({{in.harry_location[0] + 5, in.harry_location[1], in.harry_location[2]}, m.tuning.mine_life_seconds});
    in.wall_hit = true;
    in.wall_hit_speed = m.tuning.harry_boost_speed * 20;
    Tally tally;
    remchase::Advance(c, m, in, dt);
    Count(tally, c);
    Check(tally.explosions == 1 && c.mines.empty(), "a mine touched during GameBump still explodes");
    Check(c.health == m.tuning.harry_health && tally.hurt == 0 && tally.deaths == 0 && c.phase == remchase::Phase::Bump,
          "mines and walls do not hurt Harry during GameBump");
}

void LoseAndHazards(const remchase::Metadata& m) {
    const float dt = 1.0F / 60;
    auto c = remchase::StartChase(m, 7);
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    Tally tally;
    remchase::Input in;
    in.harry_location = m.player_location;
    // Wall damage scales with speed (WallDamage * speed / AirSpeedNormal) and
    // has a cooldown so a sliding contact does not drain health every frame.
    in.wall_hit = true;
    in.wall_hit_speed = m.tuning.harry_boost_speed;
    remchase::Advance(c, m, in, dt);
    Count(tally, c);
    Check(c.health == m.tuning.harry_health - 2 * m.tuning.wall_damage, "a boost-speed wall hit costs twice WallDamage");
    remchase::Advance(c, m, in, dt);
    Check(c.health == m.tuning.harry_health - 2 * m.tuning.wall_damage, "wall damage has a cooldown");
    in.wall_hit_speed = m.tuning.harry_normal_speed * .5F;
    for (int i = 0; i < 60; ++i) remchase::Advance(c, m, in, dt);
    Check(c.health == m.tuning.harry_health - 2 * m.tuning.wall_damage, "slow scrapes truncate to zero damage");
    in.wall_hit = false;
    // A bludger mine: drop one beside Harry and fly into it.
    c.mines.push_back({{in.harry_location[0] + 30, in.harry_location[1], in.harry_location[2]}, m.tuning.mine_life_seconds});
    remchase::Advance(c, m, in, dt);
    Count(tally, c);
    Check(tally.explosions == 1 && c.mines.empty() &&
          c.health == m.tuning.harry_health - 2 * m.tuning.wall_damage - m.tuning.bludger_damage,
          "touching a mine explodes it and applies the bludger damage");
    c.mines.push_back({{in.harry_location[0] + 5000, 0, 0}, 1});
    for (int i = 0; i < 90; ++i) remchase::Advance(c, m, in, dt);
    Check(c.mines.empty(), "untouched mines expire");
    // Keep taking hits until Harry dies: Dying -> Lost -> one RestartMap.
    in.wall_hit = true;
    in.wall_hit_speed = m.tuning.harry_boost_speed * 20;
    for (int i = 0; i < 60 * 10; ++i) { remchase::Advance(c, m, in, dt); Count(tally, c); }
    Check(tally.deaths == 1 && tally.restarts == 1 && c.phase == remchase::Phase::Lost && c.health == 0,
          "death leads to exactly one map restart request");
    Check(remchase::HarrySpeed(c, m, true) == 0, "a dead Harry cannot fly");

    // Wrong way: fly against the course on the main path.
    c = remchase::StartChase(m, 7);
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    tally = {};
    const auto& a = m.draco_main.points[1].location;
    const auto& b = m.draco_main.points[2].location;
    in = {};
    in.harry_location = {(a[0] + b[0]) / 2, (a[1] + b[1]) / 2, (a[2] + b[2]) / 2};
    in.harry_velocity = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    c.draco.phase = remchase::DracoPhase::Cruise;  // keep Draco away from Harry
    for (int i = 0; i < 90; ++i) { remchase::Advance(c, m, in, dt); Count(tally, c); }
    Check(tally.wrong_on == 1 && c.wrong_way, "the wrong-way popup shows within the 1 s cadence");
    in.harry_velocity = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    for (int i = 0; i < 90; ++i) { remchase::Advance(c, m, in, dt); Count(tally, c); }
    Check(tally.wrong_off == 1 && !c.wrong_way, "the popup hides once Harry turns around");
}

void Taunting(const remchase::Metadata& m) {
    auto c = remchase::StartChase(m, 3);
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    const float dt = 1.0F / 60;
    remchase::Input in;
    in.harry_location = m.player_location;
    for (int i = 0; i < 60 * 12; ++i) remchase::Advance(c, m, in, dt);
    Check(c.draco.phase == remchase::DracoPhase::Taunt && c.draco.speed == m.tuning.taunt_speed &&
          c.draco.clip == "taunt", "Draco stops to taunt when Harry falls more than 2000 UU behind");
    in.harry_location = c.draco.location;
    in.harry_location[0] += 300;
    remchase::Advance(c, m, in, dt);
    Check(c.draco.phase == remchase::DracoPhase::Fly, "Draco resumes once Harry is within 675 UU");
}


void SceneMapping() {
    remchase::SceneFrame frame{{1.5F, -2.0F, 3.25F}, .7F};
    const Point uu{-11434, 1283, -572};
    const auto scene = frame.ToScene(uu);
    const auto back = frame.ToUnreal(scene);
    Check(Dist(uu, back) < .05F, "scene frame round-trips Unreal locations");
    const Point dir{1, 2, 3};
    const auto d = frame.DirectionToUnreal(frame.DirectionToScene(dir));
    Check(Dist(dir, d) < 1.0e-4F, "scene frame round-trips directions");
    remchase::SceneFrame identity;
    const auto up = identity.ToScene({0, 0, 50});
    Check(Near(up[1], 1, 1.0e-5F) && Near(up[0], 0, 1.0e-6F), "Unreal z maps to scene y at 0.02 m/UU");
    Check(Near(identity.ActorYaw({1, 0, 0}), 3.1415927F, 1.0e-5F), "actor yaw follows base_yaw = start + pi - Yaw");
    // HPHud.DrawEnemyHealth: (USize-97)*Health+97, so every bump shortens the bar.
    Check(remchase::DracoBarPixels(1) == 159 && remchase::DracoBarPixels(.8F) == 127 && remchase::DracoBarPixels(.6F) == 95 &&
          remchase::DracoBarPixels(.4F) == 64 && remchase::DracoBarPixels(.2F) == 32 && remchase::DracoBarPixels(0) == 0,
          "Draco health maps continuously onto the MalfoyHead bar");
    {
        remchase::Chase bar;
        bar.phase = remchase::Phase::Play;
        const bool play = remchase::DracoBarVisible(bar);
        bar.phase = remchase::Phase::Bump;
        const bool bump = remchase::DracoBarVisible(bar);
        bar.phase = remchase::Phase::Won;
        const bool won = remchase::DracoBarVisible(bar);
        bar.phase = remchase::Phase::Intro2;
        Check(play && !bump && !won && !remchase::DracoBarVisible(bar), "the Draco bar shows only while BossTarget is set (GamePlay)");
    }
    remchase::Event bump{remchase::EventKind::DracoBumped, 2, {}, "EmotiveDracoMalfoy13"};
    const auto cue = remchase::CueFor(bump);
    Check(cue.sound == "Q_Collision2" && cue.dialogue == "EmotiveDracoMalfoy13", "bumps play a collision sound and an emote");
    Check(remchase::CueFor({remchase::EventKind::WrongWayShown}).popup == remchase::kWrongWayKey &&
          remchase::CueFor({remchase::EventKind::BumpPhaseStarted}).popup == remchase::kBumpPromptKey,
          "popups use the retail Pickup.int keys");
}

// retail-fidelity presentation helpers and the HitWall sound event.
void RetailPresentation(const remchase::Metadata& m) {
    auto c = remchase::StartChase(m, 11);
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    (void)remchase::OnCutsceneTrigger(c, m, "gamereferee");
    bool silent_start = true;
    for (const auto& e : remchase::TakeEvents(c))
        if (e.kind == remchase::EventKind::PlayStarted) silent_start = remchase::CueFor(e).sound.empty();
    Check(silent_start, "GamePlay starts without the map-2 lesson whistle");
    remchase::Input in;
    in.harry_location = m.player_location;
    in.wall_hit = true;
    in.wall_hit_speed = m.tuning.harry_normal_speed * .5F;  // too slow to hurt, still audible
    remchase::Advance(c, m, in, 1.0F / 60);
    auto events = remchase::TakeEvents(c);
    const auto hit = std::ranges::find_if(events, [](const auto& e) { return e.kind == remchase::EventKind::HarryHitWall; });
    Check(hit != events.end() && std::abs(hit->amount - .5F) < 1e-4F && c.health == m.tuning.harry_health,
          "HitWall plays at VSize(Velocity)/AirSpeedNormal even when the hit does no damage");
    const auto cue = remchase::CueFor(*hit);
    Check(cue.sound == "Q_Collision1" && std::abs(cue.gain - .5F) < 1e-4F, "the wall-hit cue is a Q_Collision sound at that volume");
    remchase::Advance(c, m, in, 1.0F / 60);
    Check(std::ranges::none_of(remchase::TakeEvents(c), [](const auto& e) { return e.kind == remchase::EventKind::HarryHitWall; }),
          "a sliding contact does not retrigger the sound every frame");
    Check(remchase::PopupText("WRONG WAY!  ") == "WRONG WAY!" &&
              remchase::PopupText("Press CONTROL key to bump Malfoy!") == "PRESS TRIGGER TO BUMP MALFOY!" &&
              remchase::PopupText("Press JUMP key to bump Malfoy!") == "PRESS TRIGGER TO BUMP MALFOY!",
          "popups keep the retail text with the VR button");
    const auto bob = remchase::MineBob(0.25);
    Check(std::abs(bob[2] - 11.0F * std::sin(2.0F)) < 1e-4F && std::abs(bob[0]) <= 2.5F && std::abs(bob[1]) <= 2.5F,
          "mines bob 11 UU vertically, 2.5 UU sideways (LyingInWait.Tick)");
}

void Owned(const std::filesystem::path& root) {
    const auto census = wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_RemChase.unr");
    Check(census.status == wand::Hp1ProfileStatus::ok, "owned Lev2_RemChase census loads");
    const auto m = remchase::ParseMetadata(census);
    if (!m.valid) throw std::runtime_error("owned metadata: " + m.error);
    Check(m.draco_path_tag == "ipdraco" && m.draco_intro_tag == "ipdraco_intro" && m.remembrall_path_tag == "ipremembrall",
          "owned BroomDraco and ThrownRemembrall name their paths");
    Check(m.draco_main.points.size() == 46 && m.draco_main.loop && m.draco_main.points.back().position == 450,
          "owned IPDraco has 46 points to Position 450 and loops");
    Check(m.draco_intro.points.size() == 3 && !m.draco_intro.loop, "owned IPDraco_Intro has 3 points");
    Check(m.remembrall_path.points.size() == 2 && !m.remembrall_path.loop, "owned IPRemembrall has 2 points");
    float authored = 0;
    for (const auto& p : m.draco_main.points) authored += p.path_dist;
    Check(Near(authored, 67030.5F, 5), "owned PathDist sum matches the verified 67,030.5 UU");
    Check(Near(m.draco_main.length, authored, authored * .02F), "Bezier arc length agrees with PathDist within 2%");
    std::size_t close_segments = 0;
    for (std::size_t i = 0; i < m.draco_main.segments.size(); ++i) {
        // PathDist on a point is the arc length of the segment that arrives at it.
        const auto& q = m.draco_main.points[m.draco_main.segments[i].to];
        const float length = m.draco_main.segments[i].length;
        close_segments += Near(length, q.path_dist, std::max(5.0F, q.path_dist * .01F));
        Check(Near(length, q.path_dist, q.path_dist * .05F), "every owned segment length is within 5% of its PathDist");
    }
    Check(close_segments + 2 >= m.draco_main.segments.size(), "almost every owned segment matches PathDist within 1%");
    Check(m.tuning.near_speed == 720 && m.tuning.bumps_to_win == 5, "owned fNearSpeed override is applied");
    std::size_t boxes = 0, heightless = 0;
    for (const auto& b : m.blockers.blockers) {
        boxes += b.box;
        heightless += b.half_height == blockers::kActorDefaultCollisionHeight;
    }
    Check(m.blockers.blockers.size() == 45 && boxes == 21, "owned BlockAll census: 45 blockers, 21 CT_Box");
    Check(m.arrows.size() == 5 && m.level_infos == 3, "owned arrows and LevelInfos");
    // Draco's whole route (intro splice and loop) and the PlayerStart area must
    // be clear of every player blocker, or Harry is walled off the course.
    std::size_t route_samples = 0;
    for (std::size_t i = 0; i < m.draco_route.segments.size(); ++i) {
        const auto& segment = m.draco_route.segments[i];
        for (unsigned k = 0; k <= 16; ++k) {
            interp::Follower f;
            f.segment = i;
            f.distance = segment.length * float(k) / 16.0F;
            const auto at = interp::Evaluate(m.draco_route, f).location;
            ++route_samples;
            if (blockers::Blocked(m.blockers.blockers, at, 0))
                throw std::runtime_error("owned IPDraco route sample inside a blocker: segment " + std::to_string(i));
        }
    }
    Check(!blockers::Blocked(m.blockers.blockers, m.player_location, 0) &&
              !blockers::Blocked(m.blockers.blockers, m.draco_location, 0),
          "owned BroomHarry and BroomDraco starts are clear of every blocker");
    const auto starts = wand::inspect_hp1_player_starts(root / "Maps/Lev2_RemChase.unr");
    Check(starts.status == wand::Hp1ProfileStatus::ok && starts.player_starts.size() == 1, "owned PlayerStart");
    const auto& ps = starts.player_starts.front().location_unreal;
    Check(!blockers::Blocked(m.blockers.blockers, {ps.x, ps.y, ps.z}, 0), "owned PlayerStart is clear of every blocker");
    Check(Near(m.player_location[0], -12462, 1) && Near(m.draco_location[0], -11833, 1), "owned start locations");
    std::cout << "OWNED_REMCHASE path_uu=" << m.draco_main.length << " authored=" << authored
              << " blockers=" << m.blockers.blockers.size() << " heightless=" << heightless << " route_samples=" << route_samples << '\n';
    ChaseWin(m, 600, "OWNED_CHASE_WIN");
    // Every chase sound and code-loaded Draco line must resolve in the owned packages.
    auto exports = [&](const char* package) {
        const auto table = wand::inspect_hp1_package_link_table(root / package);
        Check(table.status == wand::Hp1ProfileStatus::ok, "owned sound package link table");
        std::vector<std::string> names;
        for (const auto& e : table.exports)
            if (e.qualified_class_name == "Engine.Sound" && !e.object_path.empty())
                names.push_back(remchase::detail::Fold(e.object_path.back()));
        return names;
    };
    const auto sounds = exports("system/HPSounds.u");
    const auto dialogue = exports("Sounds/AllDialog.uax");
    for (const auto name : remchase::kChaseSounds)
        if (std::ranges::find(sounds, remchase::detail::Fold(name)) == sounds.end())
            throw std::runtime_error("missing owned chase sound: " + std::string(name));
    for (const auto name : remchase::kChaseDialogue)
        if (std::ranges::find(dialogue, remchase::detail::Fold(name)) == dialogue.end())
            throw std::runtime_error("missing owned chase line: " + std::string(name));
    std::cout << "OWNED_CHASE_AUDIO=PASS sounds=" << remchase::kChaseSounds.size()
              << " lines=" << remchase::kChaseDialogue.size() << std::endl;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 2) throw std::runtime_error("usage: hpvr_quest_remchase_tests [owned-game-root]");
        PathFollower();
        Blockers();
        MetadataParsing();
        const auto m = Synthetic();
        ChaseWin(m, 300, "SYNTHETIC_CHASE_WIN");
        BumpTimeout(m);
        BumpInvulnerable(m);
        LoseAndHazards(m);
        Taunting(m);
        SceneMapping();
        RetailPresentation(m);
        if (argc == 2) Owned(argv[1]);
        std::cout << "REMCHASE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "REMCHASE_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
