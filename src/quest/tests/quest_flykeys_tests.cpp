#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_flykeys_scene.h"

#include <filesystem>
#include <iostream>
#include <set>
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
Property Object(std::string name, std::int32_t reference) {
    Property p;
    p.name = std::move(name); p.kind = 5; p.object_reference = reference; p.object_reference_serialized = true;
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
    std::int32_t Ip(const char* tag, float position, Point at, float speed = 0) {
        auto& a = Add("Engine.InterpolationPoint", at, tag);
        if (position != 0) a.serialized_properties.push_back(Int("Position", static_cast<std::int32_t>(position)));
        if (speed > 0) a.serialized_properties.push_back(Float("DesiredSpeed", speed));
        return a.actor_reference;
    }
    void Link(std::int32_t from, std::int32_t to) {
        for (auto& a : census.actors)
            if (a.actor_reference == from) a.serialized_properties.push_back(Object("Next", to));
    }
};

// A 4000x4000 UU tower: the key flies a 3000 UU square at z 600, one angry key
// on a ring of unique Positions and one on an all-Position-0 ring (IPAngryKey2
// style) that only the Next chain orders.
wand::Hp1ActorVisualCensus SyntheticMap(bool with_doors = true, bool with_referee = true) {
    CensusBuilder b;
    auto& harry = b.Add("HarryPotter.BroomHarry", {0, 0, 100});
    harry.serialized_properties.push_back(Int("AirSpeedNormal", 400));
    if (with_referee) b.Add("Hub5.FlyingKeyReferee", {0, 0, 50}, "GameReferee");
    auto& key = b.Add("Hub5.FlyingKey", {-1500, -1500, 600}, "FlyingKey");
    key.serialized_properties.push_back(Name("Path", "IPFlyingKey"));
    key.serialized_properties.push_back(Float("fHoopSpacing", .3F));
    b.Ip("IPFlyingKey", 0, {-1500, -1500, 600}, 550);
    b.Ip("IPFlyingKey", 10, {1500, -1500, 600}, 550);
    b.Ip("IPFlyingKey", 20, {1500, 1500, 600}, 550);
    b.Ip("IPFlyingKey", 30, {-1500, 1500, 600}, 550);
    auto& a0 = b.Add("Hub5.AngryKey", {800, 0, 53}, "AngryKey");
    a0.serialized_properties.push_back(Name("Path", "IPAngryKey0"));
    a0.serialized_properties.push_back(Float("fLaunchProximity", 100));
    a0.serialized_properties.push_back(Float("fLaunchSpeed", 600));
    a0.serialized_properties.push_back(Float("fLaunchVelocityCompensation", .5F));
    b.Ip("IPAngryKey0", 0, {800, -300, 400});
    b.Ip("IPAngryKey0", 10, {1100, 0, 400});
    b.Ip("IPAngryKey0", 20, {800, 300, 400});
    b.Ip("IPAngryKey0", 30, {500, 0, 400});
    auto& a1 = b.Add("Hub5.AngryKey", {-800, 0, 53}, "AngryKey");
    a1.serialized_properties.push_back(Name("Path", "IPAngryKey2"));
    // Census order c, a, b; the Next ring is a -> b -> c -> a. FlyOnPath starts
    // at the first Position-0 point in actor order (c).
    const auto c = b.Ip("IPAngryKey2", 0, {-800, 300, 500});
    const auto a = b.Ip("IPAngryKey2", 0, {-800, -300, 500});
    const auto bb = b.Ip("IPAngryKey2", 0, {-1100, 0, 500});
    b.Link(a, bb); b.Link(bb, c); b.Link(c, a);
    b.Add("HPBase.CutScene", {}, "Intro");
    b.Add("HPBase.CutScene", {}, "Fail");
    b.Add("HPBase.CutScene", {}, "Win");
    if (with_doors) {
        b.Add("Engine.Mover", {3376, 280, 0}, "Exitdoors");
        b.Add("Engine.Mover", {3376, 408, 0}, "Exitdoors");
    }
    b.Add("Engine.Mover", {160, 0, 1256}, "CamMover");
    b.Add("HPBase.CutCameraPos", {488, -2770, 1235}, "rotateIt");
    auto& blocker = b.Add("Engine.BlockAll", {0, 2900, 1174});
    blocker.collision_radius = 90; blocker.collision_radius_serialized = true;
    blocker.collision_height = 150; blocker.collision_height_serialized = true;
    return b.census;
}

flykeys::Metadata Synthetic() {
    const auto m = flykeys::ParseMetadata(SyntheticMap());
    if (!m.valid) throw std::runtime_error("synthetic metadata: " + m.error);
    return m;
}

void RingPaths(const flykeys::Metadata& m) {
    Check(m.key_path.valid && m.key_path.loop && m.key_path.points.size() == 4, "key path loops over 4 points");
    Check(Near(m.key_path.length, 12000, 30), "straight square key path is 12000 UU");
    Check(m.angry_keys.size() == 2, "two angry keys");
    const auto& ring = m.angry_keys[1].path;
    Check(ring.valid && ring.loop && ring.points.size() == 3, "all-Position-0 ring is ordered by the Next chain");
    // c -> a -> b in Next order, starting at c (first in actor order).
    Check(Near(ring.points[0].location[1], 300, .1F) && Near(ring.points[1].location[1], -300, .1F) &&
              Near(ring.points[2].location[0], -1100, .1F),
          "Next chain order c, a, b");
    Check(ring.points[1].position == 10 && ring.points[2].position == 20, "ring points are renumbered");
    // A broken ring is rejected rather than guessed.
    std::vector<flykeys::detail::RawPoint> raw(3);
    for (std::int32_t i = 0; i < 3; ++i) {
        raw[i].point.reference = i + 1;
        raw[i].point.location = {float(i) * 100, float(i * i) * 50, 0};
    }
    raw[0].next = 2; raw[1].next = 1; raw[2].next = 1;
    Check(!flykeys::BuildRingPath("broken", raw).valid, "a Next chain that is not one ring is rejected");
    raw[0].next = 2; raw[1].next = 3; raw[2].next = 1;
    Check(flykeys::BuildRingPath("ring", raw).valid, "a closed Next ring is accepted");
    raw[1].point.position = 10;
    Check(!flykeys::BuildRingPath("mixed", raw).valid, "mixed duplicate/distinct Positions are rejected");
}

void MetadataParsing(const flykeys::Metadata& m) {
    Check(m.player_reference && m.referee_reference && m.key_reference && m.intro_scene && m.fail_scene && m.win_scene,
          "roles parsed");
    Check(m.exit_doors.size() == 2 && m.camera_crane && m.crane_cameras.size() == 1, "doors and crane parsed");
    Check(m.angry_keys[0].launch_proximity == 100 && m.angry_keys[0].launch_speed == 600 &&
              Near(m.angry_keys[0].velocity_compensation, .5F, 1e-6F),
          "AngryKey instance overrides");
    Check(m.angry_keys[1].launch_proximity == 1000 && m.angry_keys[1].launch_speed == 350,
          "AngryKey without overrides keeps the QuidditchPawn defaults");
    Check(m.tuning.neutral_radius0 == 600 && m.tuning.neutral_radius100 == 200 && m.tuning.loss_radius0 == 1500,
          "FlyingKeyReferee radii");
    Check(m.blockers.blockers.size() == 1, "BlockAll torch cylinder");
    Check(!flykeys::ParseMetadata(SyntheticMap(false)).valid, "a map without Exitdoors is rejected");
    Check(!flykeys::ParseMetadata(SyntheticMap(true, false)).valid, "a map without the referee is rejected");
    wand::Hp1ActorVisualCensus bad;
    bad.status = wand::Hp1ProfileStatus::invalid_profile;
    bad.error = "x";
    Check(!flykeys::ParseMetadata(bad).valid, "an invalid census is rejected");
}

void ProximityModel() {
    flykeys::Tuning t;
    const Point heading{1, 0, 0};
    // At 0 % the test point is 150 UU behind the key along Harry's heading.
    Check(Near(flykeys::ProgressRate(t, 0, {-150, 0, 0}, heading, {0, 0, 0}), 20, 1e-3F), "full gain at the test point");
    Check(Near(flykeys::ProgressRate(t, 0, {-150 - 600, 0, 0}, heading, {0, 0, 0}), 0, 1e-3F), "zero at the neutral radius");
    Check(Near(flykeys::ProgressRate(t, 0, {-150 - 1500, 0, 0}, heading, {0, 0, 0}), -10, 1e-3F), "full loss at 1500");
    Check(Near(flykeys::ProgressRate(t, 0, {-150 - 350, 0, 0}, heading, {0, 0, 0}), 10, 1e-3F), "gain is interpolated");
    Check(Near(flykeys::ProgressRate(t, 0, {-150 - 1050, 0, 0}, heading, {0, 0, 0}), -5, 1e-3F), "loss is interpolated");
    // At 100 % the offset is gone and the radii shrink to 1/3: 33 / 200 / 500.
    Check(Near(flykeys::ProgressRate(t, 100, {-30, 0, 0}, heading, {0, 0, 0}), 20, 1e-3F), "gain radius 33 at 100 %");
    Check(Near(flykeys::ProgressRate(t, 100, {-200, 0, 0}, heading, {0, 0, 0}), 0, 1e-2F), "neutral radius 200 at 100 %");
    Check(Near(flykeys::ProgressRate(t, 100, {-500, 0, 0}, heading, {0, 0, 0}), -10, 1e-2F), "loss radius 500 at 100 %");
    Check(flykeys::ProgressRate(t, 50, {0, 0, 0}, heading, {0, 0, 0}, false) == -10, "a hidden key always loses");
    Check(flykeys::TrailStage(0) == 1 && flykeys::TrailStage(50) == 3 && flykeys::TrailStage(100) == 5,
          "hoop trail stage int(5p/105)+1");
}

// An ideal player who rides 60 UU behind the key and grabs it in the zone.
struct Autopilot {
    float behind = 60;
    bool grab = true;
    int grab_hand = 1;
    flykeys::Input Make(const flykeys::Game& g, const flykeys::Metadata& m) const {
        using namespace interp::path_detail;
        flykeys::Input in;
        in.harry_location = Sub(g.key_path_location, Scale(g.key_forward, behind));
        in.harry_velocity = Scale(g.key_forward, flykeys::KeySpeed(g, m));
        in.head_location = Add(in.harry_location, Point{0, 0, 30});
        in.head_forward = g.key_forward;
        if (grab && g.phase == flykeys::Phase::Catch && flykeys::CatchZone(g, m)) {
            auto& hand = in.hands[static_cast<std::size_t>(grab_hand)];
            hand.valid = true;
            hand.location = g.key_location;
            hand.grab_pressed = true;
        }
        return in;
    }
};

struct Run {
    std::vector<flykeys::Event> events;
    float seconds = 0;
    bool Has(flykeys::EventKind kind) const {
        return std::ranges::any_of(events, [&](const auto& e) { return e.kind == kind; });
    }
    std::size_t Count(flykeys::EventKind kind) const {
        return static_cast<std::size_t>(std::ranges::count_if(events, [&](const auto& e) { return e.kind == kind; }));
    }
};

Run Simulate(flykeys::Game& g, const flykeys::Metadata& m, const Autopilot& pilot, float limit,
             bool (*until)(const flykeys::Game&, const std::vector<flykeys::Event>&)) {
    Run run;
    const float dt = 1.0F / 72.0F;
    for (float time = 0; time < limit; time += dt) {
        flykeys::Advance(g, m, pilot.Make(g, m), dt);
        for (auto& e : flykeys::TakeEvents(g)) run.events.push_back(e);
        run.seconds = time;
        if (until(g, run.events)) break;
    }
    return run;
}

void IdealWin(const flykeys::Metadata& m, const char* label) {
    auto g = flykeys::StartGame(m);
    Autopilot pilot;
    auto run = Simulate(g, m, pilot, 1, [](const auto&, const auto&) { return false; });
    Check(run.Count(flykeys::EventKind::PlayIntroScene) == 1, "GameIntro3 raises Intro once");
    Check(g.phase == flykeys::Phase::Intro && flykeys::HarrySpeed(g, m, false) == 0, "Harry waits for the intro");
    Check(flykeys::OnCutsceneTrigger(g, m, "GameReferee"), "GameReferee is consumed");
    Check(g.phase == flykeys::Phase::Play && g.progress == 0, "GameIntro3.OnCutSceneEvent starts GamePlay at 0 %");
    Check(flykeys::HarrySpeed(g, m, false) == 10, "AirSpeed starts at 10");
    for (const auto& a : g.angry) Check(a.state == flykeys::AngryState::Seeking, "GamePlay makes every AngryKey seek");
    run = Simulate(g, m, pilot, 30, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    Check(g.phase == flykeys::Phase::Catch, "100 % hands off to GameCatch");
    const float fill_seconds = run.seconds;
    // 100 % at up to 20 %/s takes at least 5 s.
    Check(run.seconds >= 4.9F && run.seconds < 15, "progress fills in 5..15 s for an ideal rider");
    Check(run.Count(flykeys::EventKind::ProgressChime) == 15, "15 progress chimes");
    for (int tier = 1; tier <= 15; ++tier)
        Check(std::ranges::count_if(run.events, [&](const auto& e) {
                  return e.kind == flykeys::EventKind::ProgressChime && e.value == tier;
              }) == 1,
              "each chime tier once");
    Check(run.Has(flykeys::EventKind::CatchStarted), "catch prompt");
    for (const auto& a : g.angry)
        Check(a.state != flykeys::AngryState::Seeking && a.state != flykeys::AngryState::Pursue,
              "bludgers stop during the catch");
    Check(flykeys::HarrySpeed(g, m, false) > 0, "Harry still flies (Pursue autopilot) during the catch");
    const auto pursue = flykeys::PursueVelocity(g, m, interp::path_detail::Sub(g.key_path_location, Point{2000, 0, 0}));
    Check(Near(interp::path_detail::Length(pursue), flykeys::KeySpeed(g, m) * 1.9F, 1), "far pursuit is 1.9x key speed");
    run = Simulate(g, m, pilot, 12, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Won; });
    Check(g.phase == flykeys::Phase::Won && g.key_in_hand && g.key_hand == 1, "the key is caught in the right hand");
    Check(run.Has(flykeys::EventKind::KeyCaught), "KeyCaught event");
    // The key now follows the hand.
    flykeys::Input in = pilot.Make(g, m);
    in.hands[1].valid = true;
    in.hands[1].location = {1, 2, 3};
    flykeys::Advance(g, m, in, .01F);
    Check(Dist(g.key_location, {1, 2, 3}) < 1e-3F, "the caught key is attached to the hand");
    run = Simulate(g, m, pilot, 5, [](const auto&, const auto& events) {
        return std::ranges::any_of(events, [](const auto& e) { return e.kind == flykeys::EventKind::PlayWinScene; });
    });
    Check(run.Count(flykeys::EventKind::PlayWinScene) == 1 && Near(g.phase_time, 3, .05F),
          "GameWon raises Win after 3 s (FlyingKeyReferee override, no IPHarry_Win wait)");
    run = Simulate(g, m, pilot, 2, [](const auto&, const auto&) { return false; });
    Check(!run.Has(flykeys::EventKind::PlayWinScene), "Win is raised once");
    Check(!flykeys::OnCutsceneTrigger(g, m, "ExitDoors"), "ExitDoors still goes to the mover graph");
    Check(g.doors_unlocked && flykeys::TakeEvents(g).size() == 1, "DoorsUnlocked once");
    Check(!flykeys::EnsureDoorsUnlocked(g, m), "no second unlock");
    std::cout << label << " fill_s=" << fill_seconds << " progress=" << g.progress << '\n';
}

void SkippedWinUnlocksDoors(const flykeys::Metadata& m) {
    auto g = flykeys::StartGame(m);
    Check(!flykeys::EnsureDoorsUnlocked(g, m), "doors stay locked before the win");
    g.phase = flykeys::Phase::Won;
    Check(flykeys::EnsureDoorsUnlocked(g, m) && g.doors_unlocked, "a skipped Win cutscene still unlocks the doors");
}

void CatchMisses(const flykeys::Metadata& m) {
    auto g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    g.progress = 99.9F;
    g.chime_tier = 14;
    Autopilot pilot;
    pilot.grab = false;
    (void)Simulate(g, m, pilot, 2, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    Check(g.phase == flykeys::Phase::Catch && g.catch_tries_left == 3, "catch with 3 tries");
    // Grab while the icon is outside the zone: three misses end the catch.
    unsigned misses = 0;
    for (int frame = 0; frame < 2000 && g.phase == flykeys::Phase::Catch; ++frame) {
        auto in = pilot.Make(g, m);
        if (!flykeys::CatchZone(g, m) && g.catch_miss_time <= 0) {
            in.hands[0].valid = true;
            in.hands[0].location = g.key_location;
            in.hands[0].grab_pressed = true;
        }
        flykeys::Advance(g, m, in, 1.0F / 72.0F);
        for (const auto& e : flykeys::TakeEvents(g)) misses += e.kind == flykeys::EventKind::CatchMissed;
    }
    Check(misses == 3, "three missed grabs");
    Check(g.phase == flykeys::Phase::Play && Near(g.progress, 75, 1), "a failed catch returns to GamePlay at 75 %");
    Check(g.chime_tier == 11, "chime tier follows the reset progress");
    // A grip far from the key is not a try.
    g.progress = 100;
    (void)Simulate(g, m, pilot, 1, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    auto in = pilot.Make(g, m);
    in.hands[0] = {interp::path_detail::Add(g.key_location, Point{500, 0, 0}), true, true};
    flykeys::Advance(g, m, in, .01F);
    Check(g.catch_tries_left == 3, "a grip outside the attempt radius does not cost a try");
    // Never grabbing: the 10 s watchdog ends the catch.
    auto run = Simulate(g, m, pilot, 11, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Play; });
    Check(run.Has(flykeys::EventKind::CatchFailed) && Near(run.seconds, 10, .1F), "10 s catch watchdog");
    // The presented key eases back to its path: no teleport.
    float worst = 0;
    Point previous = g.key_location;
    for (int frame = 0; frame < 72; ++frame) {
        flykeys::Advance(g, m, pilot.Make(g, m), 1.0F / 72.0F);
        (void)flykeys::TakeEvents(g);
        worst = std::max(worst, Dist(previous, g.key_location));
        previous = g.key_location;
    }
    Check(worst < 40 && g.present_weight == 0, "the key blends back onto its path without a jump");
}

// BroomHarry.Pursue: a player who just hovers to grab still rides behind the
// real key for the whole catch, so the 75 % hand-off is not a loss.
void PursuitHandOff(const flykeys::Metadata& m) {
    using namespace interp::path_detail;
    auto g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    g.progress = 99.9F;
    g.chime_tier = 14;
    Autopilot pilot;
    pilot.grab = false;
    (void)Simulate(g, m, pilot, 2, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    Check(g.phase == flykeys::Phase::Catch, "pursuit test reaches GameCatch");
    const float dt = 1.0F / 72.0F;
    auto pursued = pilot.Make(g, m).harry_location;
    auto hovered = pursued;
    for (int frame = 0; frame < 72 * 11 && g.phase == flykeys::Phase::Catch; ++frame) {
        auto in = pilot.Make(g, m);
        const auto v = flykeys::PursueVelocity(g, m, pursued);
        pursued = Add(pursued, Scale(v, dt));
        in.harry_location = pursued;
        in.harry_velocity = v;
        in.head_location = Add(pursued, Point{0, 0, 30});
        flykeys::Advance(g, m, in, dt);
        (void)flykeys::TakeEvents(g);
    }
    Check(g.phase == flykeys::Phase::Play && Near(g.progress, 75, 1), "the watchdog hands back at 75 %");
    const auto& t = m.tuning;
    const float scale = 1.0F - .75F * (t.neutral_radius0 - t.neutral_radius100) / t.neutral_radius0;
    Check(Dist(pursued, g.key_path_location) < t.pursue_mid, "Pursue keeps Harry right behind the key");
    Check(flykeys::ProgressRate(t, g.progress, pursued, g.key_forward, g.key_path_location) > -t.loss_rate * .5F,
          "the 75 % hand-off does not start at full drain");
    Check(Dist(hovered, g.key_path_location) > t.loss_radius0 * scale, "without Pursue a hovering Harry is lost");
}

void ButtonCatch(flykeys::Metadata m) {
    m.tuning.hand_grab = false;
    auto g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    g.progress = 100;
    Autopilot pilot;
    pilot.grab = false;
    (void)Simulate(g, m, pilot, 1, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    for (int frame = 0; frame < 2000 && g.phase == flykeys::Phase::Catch; ++frame) {
        auto in = pilot.Make(g, m);
        in.action_pressed = flykeys::CatchZone(g, m);
        flykeys::Advance(g, m, in, 1.0F / 72.0F);
    }
    Check(g.phase == flykeys::Phase::Won && g.key_hand == -1, "button-only catch (retail timing bar)");
}

// baseQHudGame.Tick: aim-point wander at 256 units/s inside 0..255, 1/4 of
// aims inside the zone, and Grab ignores fGrabTime.
void RetailCatchBar(const flykeys::Metadata& m) {
    auto g = flykeys::StartGame(m, 12345U);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    g.progress = 100;
    Autopilot pilot;
    pilot.grab = false;
    (void)Simulate(g, m, pilot, 1, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    Check(g.phase == flykeys::Phase::Catch && g.catch_bar == 128 && g.catch_aim == 128 && !g.catch_more,
          "the HUD game starts at iTargetPos = iAimPoint = 128");
    // Drive the bar directly (no grabs) far beyond the watchdog.
    const float dt = 1.0F / 72.0F;
    unsigned aims = 0, zone_aims = 0, more_flips = 0;
    float zone_time = 0, worst_step = 0, previous = g.catch_bar;
    for (int frame = 0; frame < 72 * 2000; ++frame) {
        const bool was_more = g.catch_more;
        const bool at_aim = g.catch_bar == g.catch_aim;
        flykeys::runtime_detail::AdvanceCatchBar(g, m.tuning, dt);
        Check(g.catch_bar >= 0 && g.catch_bar <= 255 && g.catch_aim >= 0 && g.catch_aim <= 255, "bar clamped to 0..255");
        worst_step = std::max(worst_step, std::abs(g.catch_bar - previous));
        previous = g.catch_bar;
        if (at_aim) {
            ++aims;
            // rand(4)==0 forces bMore true with an aim in the zone; otherwise
            // bMore flips and the aim lies above (bMore was true) or below.
            if (g.catch_more && was_more) {
                ++zone_aims;
                Check(g.catch_aim < 48, "a zone aim is rand(iCatchPos)");
            } else {
                ++more_flips;
                Check(g.catch_more != was_more, "bMore alternates");
                // (A zone aim from bMore=false also lands here: it is < 48.)
                Check(was_more ? g.catch_aim >= g.catch_bar : g.catch_aim <= g.catch_bar || g.catch_aim < 48,
                      "above/below aims");
            }
        }
        zone_time += g.catch_bar < 48 ? dt : 0;
    }
    Check(worst_step <= 256.0F * dt + 1e-3F, "the icon moves at most 256 units/s");
    Check(aims > 1000, "the icon keeps picking aim points");
    Check(zone_aims > 0 && more_flips > zone_aims, "both aim kinds occur");
    const float zone_fraction = zone_time / 2000.0F;
    std::cout << "CATCH_BAR aims=" << aims << " zone_time=" << zone_fraction << '\n';
    Check(zone_fraction > .1F && zone_fraction < .5F, "the icon spends a retail-like share of time in the zone");
    // Grab() counts every press: a second press during the 0.5 s miss feedback
    // costs another try (fGrabTime only changes the icon).
    g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    g.progress = 100;
    (void)Simulate(g, m, pilot, 1, [](const auto& game, const auto&) { return game.phase == flykeys::Phase::Catch; });
    g.catch_bar = g.catch_aim = 200;
    auto press = [&] {
        auto in = pilot.Make(g, m);
        in.hands[0] = {g.key_location, true, true};
        flykeys::Advance(g, m, in, dt);
    };
    press();
    Check(g.catch_tries_left == 2 && g.catch_miss_time > 0, "first miss");
    g.catch_bar = g.catch_aim = 200;
    press();
    Check(g.catch_tries_left == 1, "a press during the miss feedback is another try");
    g.catch_bar = g.catch_aim = 10;
    Check(flykeys::CatchZone(g, m) && g.catch_miss_time > 0, "the zone ignores the miss feedback timer");
}

// QuidditchPawn.Pursue.Tick: aim at Harry's current location (no lead) and
// turn at the RotationRate.
void AngryPursuit(const flykeys::Metadata& m) {
    using namespace interp::path_detail;
    auto g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    (void)flykeys::TakeEvents(g);
    auto& a = g.angry[0];
    const auto& info = m.angry_keys[0];
    // Force a pursuit facing Harry head-on, Harry moving fast sideways.
    a.state = flykeys::AngryState::Pursue;
    a.state_time = 0;
    a.location = {0, 0, 0};
    a.heading = {1, 0, 0};
    flykeys::Input in;
    in.harry_location = {300, 0, 0};
    in.harry_velocity = {0, 2000, 0};
    in.head_location = in.harry_location;
    in.head_forward = {-1, 0, 0};
    flykeys::Advance(g, m, in, .01F);
    Check(Near(a.location[1], 0, 1e-3F) && Near(a.location[0], info.launch_speed * .01F, 1e-2F),
          "Pursue ignores Harry's velocity (fLaunchVelocityCompensation is LaunchAtTarget only)");
    // Harry directly behind: the key turns at most RotationRate per tick.
    a.location = {0, 0, 0};
    a.heading = {1, 0, 0};
    in.harry_location = {-300, 0, 0};
    in.harry_velocity = {};
    flykeys::Advance(g, m, in, .01F);
    const float turned = std::acos(std::clamp(a.heading[0], -1.0F, 1.0F)) * 180.0F / 3.14159265F;
    Check(Near(turned, m.tuning.angry_turn_rate_degrees * .01F, .05F), "turn limited by RotationRate");
    Check(Near(Length(a.velocity), info.launch_speed, 1), "flies at fLaunchSpeed along its Rotation");
    // Turn limit 0 snaps to the target.
    const auto h = flykeys::runtime_detail::TurnToward({1, 0, 0}, {-1, 0, 0}, 0);
    Check(Near(h[0], -1, 1e-5F), "turn rate 0 snaps");
}

void SpeedChanges(const flykeys::Metadata& m) {
    auto g = flykeys::StartGame(m);
    std::vector<float> speeds;
    flykeys::Input idle;
    idle.harry_location = {0, 0, -5000};
    for (float t = 0; t < 400; t += .1F) {
        flykeys::Advance(g, m, idle, .1F);
        for (const auto& e : flykeys::TakeEvents(g))
            if (e.kind == flykeys::EventKind::KeySpeedChanged) speeds.push_back(flykeys::KeySpeed(g, m));
    }
    Check(speeds.size() == 3, "three speed drops");
    Check(Near(speeds[0], 440, .5F) && Near(speeds[1], 352, .5F) && Near(speeds[2], 281.6F, .5F),
          "550 -> 440 -> 352 -> 282 UU/s");
    Check(g.speed_changes == 3, "speed changes stop after MaxSpeedChanges");
}

void AngryKeys(const flykeys::Metadata& m) {
    using namespace interp::path_detail;
    auto g = flykeys::StartGame(m);
    // Before the referee starts play the keys only cruise.
    flykeys::Input in;
    in.harry_location = g.angry[0].location;
    in.head_location = in.harry_location;
    flykeys::Advance(g, m, in, .01F);
    Check(g.angry[0].state == flykeys::AngryState::Cruise && g.health == 50, "no seeking or damage during the intro");
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    (void)flykeys::TakeEvents(g);
    // Harry looks away, 90 UU off: no launch (camera cannot see it), but a
    // cruising key that reaches him deals damage.
    auto& a = g.angry[0];
    const auto& info = m.angry_keys[0];
    in.harry_location = Add(a.location, Point{0, 0, 90});
    in.head_location = in.harry_location;
    in.head_forward = {0, 0, 1};
    flykeys::Advance(g, m, in, .001F);
    Check(a.state == flykeys::AngryState::Seeking, "no launch when Harry cannot see the key");
    // Now face it at 95 UU: launch (fLaunchProximity 100).
    in.harry_location = Add(a.location, Point{0, 95, 0});
    in.head_location = in.harry_location;
    in.head_forward = {0, -1, 0};
    flykeys::Advance(g, m, in, .001F);
    auto events = flykeys::TakeEvents(g);
    Check(a.state == flykeys::AngryState::Pursue &&
              std::ranges::any_of(events, [](const auto& e) { return e.kind == flykeys::EventKind::AngryKeyLaunched; }),
          "Seeking -> Pursue within 100 UU when visible");
    // Contact during Pursue: no damage, the key returns to its path.
    const int before = g.health;
    for (int i = 0; i < 20 && a.state == flykeys::AngryState::Pursue; ++i) flykeys::Advance(g, m, in, .02F);
    events = flykeys::TakeEvents(g);
    Check(g.health == before && a.state == flykeys::AngryState::GetBackOnPath &&
              std::ranges::any_of(events, [](const auto& e) { return e.kind == flykeys::EventKind::AngryKeyBrushed; }),
          "a Pursue touch deals no damage and starts GetBackOnPath");
    // GetBackOnPath rejoins the loop without a jump and seeks again.
    float worst = 0;
    Point previous = a.location;
    in.harry_location = {0, 0, -4000};
    for (int i = 0; i < 2000 && a.state == flykeys::AngryState::GetBackOnPath; ++i) {
        flykeys::Advance(g, m, in, 1.0F / 72.0F);
        worst = std::max(worst, Dist(previous, a.location));
        previous = a.location;
    }
    Check(a.state == flykeys::AngryState::Seeking, "the key rejoins its path and seeks again");
    Check(worst < 20, "the return spline is continuous");
    flykeys::Advance(g, m, in, 1.0F / 72.0F);
    Check(Dist(previous, a.location) < 20, "no jump when the follower resumes");
    // Pursuit abort after 4 s even if Harry stays close and flees.
    in.harry_location = Add(a.location, Point{0, 95, 0});
    in.head_location = in.harry_location;
    in.head_forward = Normalize(Sub(a.location, in.harry_location));
    flykeys::Advance(g, m, in, .001F);
    Check(a.state == flykeys::AngryState::Pursue, "second launch");
    float pursued = 0;
    for (int i = 0; i < 1000 && a.state == flykeys::AngryState::Pursue; ++i) {
        // Harry flees at the key's launch speed so it never touches him.
        in.harry_location = Add(in.harry_location, Scale(Normalize(Sub(in.harry_location, a.location)), info.launch_speed / 72.0F));
        flykeys::Advance(g, m, in, 1.0F / 72.0F);
        pursued += 1.0F / 72.0F;
    }
    Check(Near(pursued, 4, .1F) && a.state == flykeys::AngryState::GetBackOnPath, "pursuit time limit 4 s");
    // A cruising key that flies into Harry: Damage 4, then a cooldown.
    g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    (void)flykeys::TakeEvents(g);
    flykeys::Input touch;
    // 50 UU above the key (proximity 1000), looking straight up: the key is
    // never visible, so it cannot launch, and it touches Harry while cruising.
    touch.harry_location = Add(g.angry[1].location, Point{0, 0, 50});
    touch.head_location = touch.harry_location;
    touch.head_forward = {0, 0, 1};
    flykeys::Advance(g, m, touch, .001F);
    events = flykeys::TakeEvents(g);
    Check(g.health == 46 && std::ranges::any_of(events, [](const auto& e) { return e.kind == flykeys::EventKind::AngryKeyHit; }),
          "a cruising AngryKey touch costs 4 (Bludger damage)");
}

void DeathAndRestart(const flykeys::Metadata& m) {
    auto g = flykeys::StartGame(m);
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    flykeys::Input in;
    in.harry_location = {0, 0, -5000};
    in.wall_hit = true;
    in.wall_hit_speed = 800;
    flykeys::Advance(g, m, in, .1F);
    Check(g.health == 48, "wall damage WallDamage*speed/400 = 2 at boost speed");
    flykeys::Advance(g, m, in, .1F);
    Check(g.health == 48, "wall damage cooldown");
    std::vector<flykeys::Event> events;
    for (int i = 0; i < 400 && g.health > 0; ++i) {
        flykeys::Advance(g, m, in, .1F);
        for (auto& e : flykeys::TakeEvents(g)) events.push_back(e);
    }
    Check(g.health == 0 && g.phase == flykeys::Phase::Dying, "50 lifePotions run out");
    Check(std::ranges::count_if(events, [](const auto& e) { return e.kind == flykeys::EventKind::HarryDied; }) == 1,
          "HarryDied once");
    for (const auto& a : g.angry) Check(a.state != flykeys::AngryState::Seeking, "GameLosing stops the bludgers");
    in.wall_hit = false;
    events.clear();
    for (int i = 0; i < 60; ++i) {
        flykeys::Advance(g, m, in, .1F);
        for (auto& e : flykeys::TakeEvents(g)) events.push_back(e);
    }
    Check(g.phase == flykeys::Phase::FailScene &&
              std::ranges::count_if(events, [](const auto& e) { return e.kind == flykeys::EventKind::PlayFailScene; }) == 1,
          "Dying -> Lost -> Sleep(1.2) -> Fail");
    Check(g.health == 0, "no damage after death");
    Check(flykeys::OnCutsceneTrigger(g, m, "GameReferee"), "Fail cutscene's GameReferee is consumed");
    Check(flykeys::OnCutsceneTrigger(g, m, "GameReferee"), "repeat GameReferee is consumed");
    events = flykeys::TakeEvents(g);
    Check(events.size() == 1 && events[0].kind == flykeys::EventKind::RestartMap, "RestartGame once");
    // The watchdog restarts the map when the Fail cutscene never triggers back.
    auto w = flykeys::StartGame(m);
    w.phase = flykeys::Phase::FailScene;
    bool restarted = false;
    for (int i = 0; i < 100 && !restarted; ++i) {
        flykeys::Advance(w, m, in, .1F);
        for (const auto& e : flykeys::TakeEvents(w)) restarted |= e.kind == flykeys::EventKind::RestartMap;
    }
    Check(restarted, "fail-scene watchdog restarts the map");
    // A stalled intro releases Harry after its watchdog.
    auto intro = flykeys::StartGame(m);
    for (int i = 0; i < 1300 && intro.phase == flykeys::Phase::Intro; ++i) flykeys::Advance(intro, m, in, .1F);
    Check(intro.phase == flykeys::Phase::Play, "intro watchdog");
}

void FlockAndTrail(const flykeys::Metadata& m) {
    auto g = flykeys::StartGame(m, 1234);
    auto h = flykeys::StartGame(m, 1234);
    Autopilot far;
    far.behind = 2000;
    (void)flykeys::OnCutsceneTrigger(g, m, "gamereferee");
    std::size_t max_hoops = 0;
    float worst_spread = 0;
    std::set<unsigned> frames;
    for (int frame = 0; frame < 72 * 20; ++frame) {
        flykeys::Advance(g, m, far.Make(g, m), 1.0F / 72.0F);
        (void)flykeys::TakeEvents(g);
        max_hoops = std::max(max_hoops, g.hoops.size());
        for (const auto& a : g.angry)
            for (const auto& f : a.flock) {
                worst_spread = std::max(worst_spread, Dist(f.location, a.location));
                frames.insert(f.frame);
                Check(std::isfinite(f.location[0]) && std::isfinite(f.location[1]) && std::isfinite(f.location[2]),
                      "flock members stay finite");
            }
    }
    Check(g.trail_on && max_hoops >= 1 && max_hoops <= 2, "hoop trail keeps the 2-hoop window while far");
    Check(worst_spread <= 3 * m.tuning.flock_radius + 1, "flock members stay with their swarm");
    Check(frames.size() == 6 && *frames.rbegin() == 5, "flock sprites cycle AngryKeys_A00..A05");
    Check(g.angry[0].flock.size() == m.tuning.flock_size, "flock size");
    // Members of one swarm do not collapse onto one point.
    float min_pair = 1e9F;
    const auto& flock = g.angry[0].flock;
    for (std::size_t i = 0; i < flock.size(); ++i)
        for (std::size_t j = i + 1; j < flock.size(); ++j) min_pair = std::min(min_pair, Dist(flock[i].location, flock[j].location));
    Check(min_pair > 1, "flock separation keeps members apart");
    // Close behind the key the trail switches off.
    Autopilot near;
    flykeys::Advance(g, m, near.Make(g, m), 1.0F / 72.0F);
    Check(!g.trail_on, "trail off within 480 UU");
    // Deterministic for a seed.
    flykeys::Input idle;
    for (int i = 0; i < 10; ++i) { flykeys::Advance(h, m, idle, .05F); }
    auto h2 = flykeys::StartGame(m, 1234);
    for (int i = 0; i < 10; ++i) { flykeys::Advance(h2, m, idle, .05F); }
    Check(Dist(h.angry[0].flock[3].location, h2.angry[0].flock[3].location) == 0, "flock is deterministic per seed");
}

void SceneMapping(const flykeys::Metadata& m) {
    Check(flykeys::ChimeSound(1) == "Q_Through_Hoop01" && flykeys::ChimeSound(15) == "Q_Through_Hoop15",
          "chime sound names");
    Check(flykeys::GameplaySounds().size() == flykeys::kKeySounds.size() + 15, "gameplay sound list");
    flykeys::Event e{flykeys::EventKind::ProgressChime, 7, {}};
    Check(flykeys::CueFor(e).sound == "Q_Through_Hoop07", "chime cue");
    e.kind = flykeys::EventKind::CatchStarted;
    Check(flykeys::CueFor(e).popup == "flying_key_text_02", "catch prompt key");
    e.kind = flykeys::EventKind::AngryKeyHit;
    Check(flykeys::CueFor(e, 0).sound == "Q_Bludger_Hit1" && flykeys::CueFor(e, 1).sound == "Q_Bludger_Hit2",
          "bludger hit sounds alternate");
    Check(flykeys::KeyBarStep(0) == 0 && flykeys::KeyBarStep(.55F) == 5 && flykeys::KeyBarStep(1) == 10, "key bar steps");
    flykeys::SceneFrame frame;
    frame.yaw = .3F;
    frame.origin_m = {1, 2, 3};
    auto g = flykeys::StartGame(m);
    g.key_location = m.key_location;
    const auto pose = flykeys::KeyPose(g, m, frame);
    Check(Near(pose.position_m[0], 0, 1e-4F) && Near(pose.position_m[2], 0, 1e-4F), "key pose offset is zero at the authored spot");
    Check(flykeys::SwarmSprites(g, frame).size() == m.angry_keys.size() * m.tuning.flock_size, "one sprite per member");
}

// Against retail: PursuitSound, KeyBar hoop bar, trails, fades.
void RetailPresentation(const flykeys::Metadata& m) {
    flykeys::Event e{flykeys::EventKind::AngryKeyLaunched, 0, {}};
    const auto pursuit = flykeys::CueFor(e).sound;
    Check(pursuit.empty(), "PursuitSound is a loop of the Pursue state, not an event one-shot");
    const auto sounds = flykeys::GameplaySounds();
    Check(!sounds.empty() && std::ranges::find(sounds, std::string("bludger_loop")) == sounds.end(),
          "the pursuit loop comes from world_audio::RuntimeLoopSounds, not the one-shot list");
    auto g = flykeys::StartGame(m);
    Check(!flykeys::KeyBarVisible(g), "no hoop bar during GameIntro3");
    (void)flykeys::OnCutsceneTrigger(g, m, "GameReferee");
    Check(flykeys::KeyBarVisible(g) && flykeys::KeyBarPercent(g) == 0, "GamePlay.BeginState enables the bar at 0");
    g.progress = 42.9F;
    Check(flykeys::KeyBarPercent(g) == 42, "SetHoopCounts takes int(fProgressPercent)");
    g.progress = 140;
    Check(flykeys::KeyBarPercent(g) == 100, "the bar clamps at 100");
    g.phase = flykeys::Phase::Catch;
    Check(!flykeys::KeyBarVisible(g), "GamePlay.EndState disables the bar for GameCatch");
    Check(Near(flykeys::KeyBarFillX(0), 97, 1e-4F) && Near(flykeys::KeyBarFillX(100), 256, 1e-4F) &&
              Near(flykeys::KeyBarFillX(50), 176.5F, 1e-4F) && Near(flykeys::KeyBarFillX(300), 256, 1e-4F),
          "DrawHoopBar fill starts after the 97-pixel portrait");
    Check(flykeys::ParticleTrailFor("hub5.angrykey") == "hpparticle.badkeys" &&
              flykeys::ParticleTrailFor("hub5.flyingkey") == "hpparticle.snitch_fx" &&
              flykeys::ParticleTrailFor("hub5.flyingkeyreferee").empty(),
          "ParticleTrail classes of the two pawn classes");
    const auto poses = flykeys::TrailPoses(g, m);
    Check(poses.size() == m.angry_keys.size() + 1 && poses.front().reference == m.key_reference, "one trail per pawn");
    for (std::size_t i = 0; i < m.angry_keys.size(); ++i)
        Check(poses[i + 1].reference == m.angry_keys[i].reference && Dist(poses[i + 1].location, g.angry[i].location) < 1e-3F,
              "each AngryKey trail rides its pawn");
}

void Owned(const std::filesystem::path& root) {
    using namespace interp::path_detail;
    const auto census = wand::inspect_hp1_actor_visuals(root / "Maps/Lev5_FlyKeys.unr");
    Check(census.status == wand::Hp1ProfileStatus::ok, "owned Lev5_FlyKeys census loads");
    const auto m = flykeys::ParseMetadata(census);
    if (!m.valid) throw std::runtime_error("owned metadata: " + m.error);
    Check(m.key_path_tag == "ipflyingkey" && m.key_path.points.size() == 31 && m.key_path.loop,
          "owned IPFlyingKey: 31 points, loops");
    Check(m.key_path.points.front().position == 0 && m.key_path.points.back().position == 320, "owned Positions 0..320");
    float authored = 0;
    for (const auto& p : m.key_path.points) {
        authored += p.path_dist;
        Check(p.desired_speed == 550, "owned key DesiredSpeed 550");
    }
    Check(Near(authored, 30986, 5), "owned IPFlyingKey PathDist sum 30,986");
    Check(Near(m.key_path.length, authored, authored * .03F), "owned key arc length agrees with PathDist within 3%");
    Check(m.angry_keys.size() == 5, "owned 5 AngryKeys");
    const std::map<std::string, std::pair<std::size_t, float>> expected{
        {"ipangrykey0", {6, 5263.0F}}, {"ipangrykey1", {5, 6512.0F}}, {"ipangrykey2", {6, 5398.0F}},
        {"ipangrykey3", {4, 4775.0F}}, {"ipangrykey4", {5, 7595.0F}}};
    for (const auto& a : m.angry_keys) {
        const auto found = expected.find(a.path_tag);
        Check(found != expected.end(), "owned AngryKey path tag");
        Check(a.path.points.size() == found->second.first && a.path.loop, "owned AngryKey ring size");
        float sum = 0;
        for (const auto& p : a.path.points) sum += p.path_dist;
        Check(Near(sum, found->second.second, 2), "owned AngryKey PathDist sum");
        // Ring order is right when the arc length matches the editor's PathDist.
        if (!Near(a.path.length, sum, sum * .05F))
            throw std::runtime_error("owned AngryKey ring length mismatch: " + a.path_tag + " " +
                                     std::to_string(a.path.length) + " vs " + std::to_string(sum));
        Check(a.launch_proximity == 100 && a.launch_speed == 600 && Near(a.velocity_compensation, .5F, 1e-6F),
              "owned AngryKey overrides 100/600/0.5");
    }
    Check(m.exit_doors.size() == 2 && m.camera_crane != 0 && m.crane_cameras.size() == 2, "owned doors and crane");
    Check(m.blockers.blockers.size() == 12, "owned 12 BlockAll torch cylinders");
    for (const auto& b : m.blockers.blockers)
        Check(!b.box && Near(b.radius, 90, .5F) && Near(b.half_height, 150, .5F), "owned blockers r90 h150");
    std::size_t samples = 0;
    for (std::size_t i = 0; i < m.key_path.segments.size(); ++i)
        for (unsigned k = 0; k <= 16; ++k) {
            interp::Follower f;
            f.segment = i;
            f.distance = m.key_path.segments[i].length * float(k) / 16.0F;
            ++samples;
            if (blockers::Blocked(m.blockers.blockers, interp::Evaluate(m.key_path, f).location, 30))
                throw std::runtime_error("owned key path passes through a torch blocker");
        }
    Check(Near(m.key_location[0], -2091, 1) && Near(m.player_location[0], 7082, 1), "owned start locations");
    Check(m.intro_delays_fade_in, "owned CutScene0 (Intro) has bDelayLevelFadeIn True");
    RetailPresentation(m);
    std::cout << "OWNED_FLYKEYS key_uu=" << m.key_path.length << " authored=" << authored << " samples=" << samples;
    for (const auto& a : m.angry_keys) std::cout << ' ' << a.path_tag << '=' << a.path.length;
    std::cout << '\n';
    IdealWin(m, "OWNED_FLYKEYS_WIN");
    // Every code-raised sound must resolve in the owned HPSounds.u.
    const auto table = wand::inspect_hp1_package_link_table(root / "system/HPSounds.u");
    Check(table.status == wand::Hp1ProfileStatus::ok, "owned HPSounds.u link table");
    std::vector<std::string> names;
    for (const auto& e : table.exports)
        if (e.qualified_class_name == "Engine.Sound" && !e.object_path.empty())
            names.push_back(flykeys::detail::Fold(e.object_path.back()));
    for (const auto& name : flykeys::GameplaySounds())
        if (std::ranges::find(names, flykeys::detail::Fold(name)) == names.end())
            throw std::runtime_error("missing owned flying-keys sound: " + name);
    std::cout << "OWNED_FLYKEYS_AUDIO=PASS sounds=" << flykeys::GameplaySounds().size() << std::endl;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc > 2) throw std::runtime_error("usage: hpvr_quest_flykeys_tests [owned-game-root]");
        const auto m = Synthetic();
        RingPaths(m);
        MetadataParsing(m);
        ProximityModel();
        IdealWin(m, "SYNTHETIC_FLYKEYS_WIN");
        SkippedWinUnlocksDoors(m);
        CatchMisses(m);
        PursuitHandOff(m);
        ButtonCatch(m);
        RetailCatchBar(m);
        AngryPursuit(m);
        SpeedChanges(m);
        AngryKeys(m);
        DeathAndRestart(m);
        FlockAndTrail(m);
        SceneMapping(m);
        RetailPresentation(m);
        if (argc == 2) Owned(argv[1]);
        std::cout << "FLYKEYS_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FLYKEYS_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
