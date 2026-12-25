// The shared cutscene presentation: one FadeIn/FadeOut owner, the
// pawn-eye / authored-camera choice, and the cast's GroundSpeed and Turnto pace.
#include "hpvr/quest_cutscene_camera.h"
#include "hpvr/quest_cutscene_cast.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_mesh_variants.h"
#include "hpvr/quest_cutscene_fade.h"
#include "hpvr/quest_patrol_spline.h"
#include "hpvr/quest_classmates.h"
#include "hpvr/hp1_gesture.h"

#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>

namespace {
using namespace hpvr;
using namespace hpvr::quest;
using cutscene_fade::Fade;
using cutscene_view::Director;
using cutscene_view::Shot;
unsigned checks = 0;
void Check(bool ok, const std::string& what) { ++checks; if (!ok) throw std::runtime_error(what); }
bool Near(float a, float b, float e = 1e-4F) { return std::abs(a - b) <= e; }
std::string Fold(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

void Fades() {
    Fade f;
    Check(f.alpha() == 0 && !f.Apply("moveto", "1") && f.Apply("fadeout", "1.0") && f.alpha() == 0, "only fade ops are taken");
    f.Advance(.5F, true); Check(Near(f.alpha(), .5F), "FadeOut darkens linearly");
    f.Advance(.6F, true); Check(f.alpha() == 1, "FadeOut ends black");
    f.Advance(30, true); Check(f.alpha() == 1, "black holds while a script owns the view");
    Check(f.Apply("fadein", ".5") && f.alpha() == 1, "FadeIn starts from black");
    f.Advance(.25F, true); Check(Near(f.alpha(), .5F), "FadeIn clears linearly");
    f.Advance(.25F, true); Check(f.alpha() == 0, "FadeIn ends clear");
    Check(f.Apply("fadein", "2") && f.alpha() == 1, "FadeIn over a clear view restarts from black (ClientFadeIn)");
    // A second FadeOut over a half-dark view does not flash the set.
    f.Clear(); (void)f.Apply("fadeout", "1"); f.Advance(.5F, true); (void)f.Apply("fadeout", "1"); Check(Near(f.alpha(), .5F), "FadeOut keeps the darkness on screen");
    f.Clear(); (void)f.Apply("fadeout", "junk"); Check(f.alpha() == 1, "float() of junk is 0: at once");
    (void)f.Apply("fadein", ""); Check(f.alpha() == 0, "FadeIn 0 clears at once");
    Check(Near(cutscene_fade::ParseSeconds("1.5 // slow"), 1.5F) && cutscene_fade::ParseSeconds("-3") == 0, "leading number only");

    Fade open; open.OpenLevel();
    Check(open.alpha() == 1 && open.opening(), "a level opens black (PlayerPawn.PreBeginPlay ClientFadeIn 1.0)");
    open.SceneStarted(false); open.Advance(.5F, true); Check(Near(open.alpha(), .5F), "a scene without FadeIn does not stop the level ramp");
    open.Advance(.6F, true); Check(open.alpha() == 0 && !open.opening(), "the level is clear after one second");
    open.SceneStarted(true); Check(open.alpha() == 0, "a later scene with a FadeIn starts lit");
    Fade delayed; delayed.OpenLevel(); delayed.SceneStarted(true);
    for (int i = 0; i < 100; ++i) delayed.Advance(.05F, true);
    Check(delayed.alpha() == 1, "bDelayLevelFadeIn holds black until the scene's FadeIn");
    (void)delayed.Apply("fadein", "1.0"); delayed.Advance(1, true); Check(delayed.alpha() == 0, "and the authored FadeIn clears it");

    Fade blind; (void)blind.Apply("fadeout", "1"); blind.Advance(1, true);
    blind.Advance(1.4F, false); Check(blind.alpha() == 1, "a chained scene has a moment to take over");
    blind.Advance(.2F, false); Check(blind.target() == 0, "a player with control is not left blind");
    for (int i = 0; i < 20; ++i) blind.Advance(.05F, false);
    Check(blind.alpha() == 0, "the release clears the view");
    blind.Release(); Check(blind.alpha() == 0, "nothing to release");
}

Shot Staged(float focus_distance, bool visible, float yaw = 0) {
    Shot s; s.pawn_present = s.camera_ready = s.focus_known = true; s.pawn_yaw = yaw;
    s.focus = {0, 0, focus_distance}; s.camera = {0, 1, focus_distance - 3}; s.focus_visible = visible; return s;
}
void Views() {
    using cutscene_view::StagedAway;
    Check(!StagedAway(Staged(2, false)), "a speaker at conversation range stays first person even behind furniture");
    Check(StagedAway(Staged(12, false)), "a subject behind a wall is staged away");
    Check(!StagedAway(Staged(12, true)), "a subject in sight stays first person");
    Check(!StagedAway(Staged(30, true)) && StagedAway(Staged(30, true, 3)), "a distant subject needs the pawn to face it");
    Check(StagedAway(Staged(41, true)), "a subject 40 m off is never watchable from the pawn");
    auto s = Staged(12, false); s.pawn_moving = true; Check(!StagedAway(s), "a walking pawn is the shot");
    s = Staged(13, true); s.double_on_stage = true; Check(StagedAway(s), "a Harry double on stage makes the pawn a spectator");
    using cutscene_view::PlaysHarry;
    Check(PlaysHarry("Tut1.CutHarry", "FallingHarry") && PlaysHarry("hpbase.cutpotionharry", "harrypotion"), "doubles");
    Check(!PlaysHarry("hpbase.cutharry", "Ron") && !PlaysHarry("hpbase.cutharry", "MirrorHarry") && !PlaysHarry("hpbase.cutharry", "cuer") &&
          !PlaysHarry("hpbase.broomharry", "RealHarry") && !PlaysHarry("harrypotter.harry", "Harry"), "not doubles");
    s = Staged(300, false); s.pawn_moving = true; Check(StagedAway(s), "unless the scene is in another place");
    s = Staged(300, false); s.camera_ready = false; Check(!StagedAway(s), "without a captured camera there is nothing else to show");
    s = Staged(3, true); s.pawn_present = false; Check(StagedAway(s), "a hidden pawn has no eye");
    // Retail figures in metres: map 29 harry0 to the office (38 m, other room), map 13 PlayerStart to the tunnel.
    Check(StagedAway(Staged(38, false)), "Snapes_Office ending");

    // Behind the pawn at conversation range (map 26 intro: Ron at loc1, 2.5 m, the pawn faces the wall).
    const auto near_shot = [](float yaw) {
        Shot n = Staged(3, true, yaw); n.camera = {0, 0, 6}; n.subject = n.focus; n.subject_known = true; return n; };
    using namespace cutscene_view;
    Check(BehindPawn(near_shot(1.6F)) && !BehindPawn(near_shot(.9F)) && BeforePawn(near_shot(.5F)) && !BeforePawn(near_shot(.9F)), "in front of or behind the pawn");
    s = near_shot(3); s.subject = {0, 0, .5F}; Check(!BehindPawn(s) && !BeforePawn(s), "a mark under his own feet is neither");
    s = near_shot(3); s.pawn_moving = true; Check(!BehindPawn(s), "nor while he walks");
    Check(CameraShowsSubject(near_shot(3)), "the authored camera has the subject");
    s = near_shot(3); s.subject = {0, 0, 9}; Check(!CameraShowsSubject(s), "a speaker behind the camera is not helped by it");
    // Lev4_Sneak CutScene2: 11 s of fade-in on Harry, who faces the panelling.
    s = near_shot(0); s.focus = s.subject = {0, 0, .8F}; s.camera = {5.8F, 1, 0}; s.blank_ahead = true;
    Check(FilmsHarryAtAWall(s), "a shot of Harry himself at a wall is the camera's");
    s.blank_ahead = false; Check(!FilmsHarryAtAWall(s), "with a room ahead he keeps his eyes");
    s.blank_ahead = true; s.subject = {0, 0, 2}; Check(!FilmsHarryAtAWall(s), "and while somebody speaks to him");
    {
        Director harry; s.subject = s.focus;
        harry.Update(s, true, .01F, [](const Point& a, const Point& b, float) { return b[2] - a[2] < 3; });
        Check(harry.authored(), "the director asks for the wall itself");
        Director free; free.Update(s, true, .01F, [](const Point&, const Point&, float) { return true; });
        Check(!free.authored(), "open view ahead");
    }

    // Level horizon: lift. Figures from the owned maps (metres).
    Check(WantedLift({0, 0, 0}, {0, 1, 6}) == 0, "a shallow pitch needs nothing");
    float lift = WantedLift({0, 3, 0}, {0, 0, 5.46F});  // Lev2_HogFront_3 FullCam: -28.8 deg
    Check(lift < -2 && Near(std::atan2(0 - (3 + lift), 5.46F), -kLevelPitchRadians, .001F), "a camera looking down comes down until 7 degrees are left");
    lift = WantedLift({0, 0, 0}, {0, 3, 6});  // Lev5_Snare CamPos3: +26.6 deg
    Check(lift > 2 && lift < 3, "a camera looking up goes up");
    Check(WantedLift({0, 40, 0}, {0, 0, 60}) == 0 && WantedLift({0, 9, 0}, {0, 0, .1F}) == 0, "a wide shot stays; straight down has no level view");
    Check(WantedLift({0, 12, 0}, {0, 0, 20}) == -kMaximumLiftMeters, "bounded");
    const auto open = [](const Point&, const Point&, float) { return true; };
    s = Staged(6, true); s.camera = {0, 4, 0}; s.focus = {0, 0, 6}; lift = WantedLift(s.camera, s.focus);
    Check(RoomForLift(s, lift, open) == lift, "room for all of it");
    const auto floor_at = [](float y) { return [y](const Point& a, const Point& b, float) { return (a[1] - y) * (b[1] - y) > 0; }; };
    lift = RoomForLift(s, lift, [&](const Point& a, const Point& b, float slack) { return slack > 0 || floor_at(2)(a, b, slack); });
    Check(lift < 0 && 4 + lift - .35F > 2, "stops above a floor");
    Check(RoomForLift(s, -3, [](const Point& a, const Point&, float slack) { return slack == 0 || a[1] == 4; }) == 0, "never hides a focus the authored place shows");

    Director d;
    // Sight from the pawn follows the staged flag; everything else is open air.
    const auto go = [&d](const Shot& shot, bool cut, float dt) {
        return d.Update(shot, cut, dt, [&](const Point&, const Point&, float slack) { return slack == 0 || shot.focus_visible; }); };
    auto r = go(Staged(12, false), true, .02F);
    Check(r.cut && r.switched && d.authored() && Near(d.veil(), 1), "switching the eye is covered");
    Check(Near(d.heading(), 0), "the shot faces its subject");
    for (int i = 0; i < 12; ++i) (void)go(Staged(12, false), false, .02F);
    Check(d.veil() == 1, "black until the staging settled");
    const auto run = [&](const Shot& shot, float seconds) { unsigned n = 0; for (float t = 0; t < seconds; t += .02F) n += go(shot, false, .02F).switched; return n; };
    for (int i = 0; i < 20; ++i) (void)go(Staged(12, false), false, .02F);
    Check(d.veil() == 0, "then it clears in a quarter second");
    auto moved = Staged(12, false); moved.focus = {1, 0, 12};
    r = go(moved, false, 2); Check(!r.cut && Near(d.heading(), 0), "a drifting subject does not turn the head");
    moved.focus = {12, 0, 9};
    r = go(moved, false, 2); Check(r.cut && d.veil() == 1 && Near(d.heading(), std::numbers::pi_v<float> / 2, .01F), "a subject that left the view is a covered cut, not a pan");
    r = go(Staged(12, true), true, .02F); Check(!r.switched && d.authored(), "a tour of marks does not flip back at every mark in sight");
    r = go(Staged(3, true), true, .02F); Check(r.switched && !d.authored() && d.veil() == 1, "back to the pawn, covered, once the shot is around him");
    Shot none; r = go(none, false, .02F); Check(!r.switched, "no camera while in first person: nothing happens");
    (void)go(Staged(41, false), true, .02F); r = go(none, false, .02F); Check(r.switched && !d.authored(), "Release returns to the pawn");

    // Lev_Tut2 cutscene10: the camera is placed one tick before its subject. One dip, no flash of the other eye.
    d.Reset(); r = go(Staged(56, false), true, .1F); Check(r.switched && d.authored(), "first order");
    r = go(Staged(3, true), true, .1F); Check(r.switched && !d.authored() && d.veil() == 1, "corrected while still black");
    float black = 0; for (; d.veil() == 1 && black < 2; black += .02F) (void)go(Staged(3, true), false, .02F);
    Check(black < .5F && !d.authored(), "and the black does not stretch");
    d.Reset(); black = 0; for (int i = 0; i < 60; ++i) { (void)go(Staged(i % 2 && i < 10 ? 3.0F : 56.0F, false), i < 10, .05F); if (d.veil() == 1) black += .05F; }
    Check(black <= .5F + kSettleSeconds + .11F && d.authored() && d.veil() == 0, "half a second of changing orders ends in one clear view");
    Check(black <= kSettleLimitSeconds + .11F, "an undecided script cannot hold the view black");
    // The staging is judged again when it settled, without a new cut.
    d.Reset(); (void)go(Staged(12, false), true, .02F); Check(d.authored(), "behind a wall at first");
    Check(run(Staged(3, true), .3F) == 1 && !d.authored(), "the late placement counts");

    // Near subjects: authored while the pawn's back is turned, his own eye once he faces them.
    d.Reset(); Check(run(near_shot(3), .5F) == 0 && !d.authored(), "the pawn gets time to turn");
    Check(run(near_shot(0), 3) == 0, "he faces the speaker: first person stays");
    Check(run(near_shot(3), 1) == 1 && d.authored(), "a speaker behind him is shown by the authored camera");
    Check(run(near_shot(3), 5) == 0 && d.authored(), "and stays there");
    r = go(near_shot(3), true, .02F); Check(!r.switched, "also over the next cut");
    Check(run(near_shot(0), .5F) == 0 && run(near_shot(0), 1) == 1 && !d.authored(), "once he faces them the pawn's eye is back");
    // Map 10: Harry walked in to Neville while the authored camera was on.
    d.Reset(); (void)go(Staged(28, false), true, .02F); (void)run(Staged(28, false), 1); Check(d.authored(), "far away first");
    s = near_shot(0); s.pawn_moving = true; Check(run(s, 4) == 0 && d.authored(), "still walking");
    Check(run(near_shot(0), 1.5F) == 1 && !d.authored(), "arrived: his own eye, without waiting for a camera cut");
    // The dolly's pitch is followed slowly.
    d.Reset(); s = Staged(20, false); s.camera = {0, 1, 0}; s.focus = {0, 0, 20}; (void)go(s, true, .02F); (void)run(s, 1); Check(d.lift() == 0, "level enough");
    s.camera = {0, 4, 14}; (void)go(s, false, .02F); (void)run(s, .5F); const float before = d.lift(); (void)run(s, .6F); Check(d.lift() < before && d.lift() > before - .4F, "a slow crane");
    (void)run(s, 10); Check(Near(d.lift(), WantedLift(s.camera, s.focus), .02F), "up to the wanted height");
    // Lev5_FlyKeys: the crane comes down 8 m to the floor; the lowered eye never goes under it.
    d.Reset(); s = Staged(300, false); s.camera = {0, 9, 0}; s.focus = {0, 0, 20}; (void)go(s, true, .02F); (void)run(s, 1); Check(d.lift() < -4, "a lowered crane shot");
    float lowest = 9; for (; s.camera[1] > .5F; s.camera[1] -= .08F) { (void)go(s, false, .02F); lowest = std::min(lowest, s.camera[1] + d.lift()); }
    Check(lowest > .4F, "gives its height back");
    // Lev5_Snare: Harry walks away from the shot's focus while the authored camera shows him.
    d.Reset(); s = Staged(9.5F, true, 2.1F); s.double_on_stage = true; (void)go(s, true, .02F); s.double_on_stage = false; s.pawn_moving = true;
    r = go(s, true, .02F); Check(!r.switched && d.authored(), "a walk away from the shot keeps the authored eye");
    s.pawn_yaw = 0; r = go(s, true, .02F); Check(r.switched && !d.authored(), "a walk towards it is first person");
}
void Cast() {
    using namespace cutscene_cast;
    Check(GroundSpeedFor("tut1.tut1ron") == 230 && GroundSpeedFor("tut1ron") == 230 && GroundSpeedFor("harrypotter.nhnick") == 50, "GroundSpeed rows and baseChar");
    Check(Near(TurnSeconds(0, 3.14159F), 3.14159F / 4.7937F, .01F), "a half turn takes 0.66 s at 50000 units/s");
    Check(Near(TurnSeconds(3, -3), (2 * 3.14159F - 6) / 4.7937F, .02F), "the short way round");
    Check(TurnSeconds(1, 1) == .05F && TurnSeconds(0, NAN) == .05F, "no turn costs one tick");
}

void Classmates() {
    using namespace hpvr::quest::classmates;
    const auto *ron = ScriptForClass("harrypotter.ronclass"), *hermione = ScriptForClass("hermioneclass");
    Check(ron && hermione && ScriptForClass("nevilleclass") && !ScriptForClass("harrypotter.ron"), "three classroom scripts");
    const Lengths length{3, 4, 1.5F};
    const auto clip = [&](const Script* s, float t) { return std::string(PoseAt(*s, length, t).clip); };
    // Hermione: Sleep 8 -> 9 s of 'breath', Sleep 5 -> 8 s of 'write', Sleep 2 -> 3 s of 'look'.
    Check(clip(hermione, 8.9F) == "breathe" && clip(hermione, 9.1F) == "write" && clip(hermione, 16.9F) == "write" &&
          clip(hermione, 17.1F) == "look" && clip(hermione, 20.1F) == "breathe", "a stage ends with its running loop");
    Check(clip(ron, 1) == "look" && PoseAt(*ron, length, .1F).time == PoseAt(*ron, length, 1.9F).time && clip(ron, 2.1F) == "write",
          "Ron has no 'idle': he holds his last pose for two seconds");
}
void Splines() {
    using namespace patrol_spline;
    Check(EaseBetween(.5F) == .5F && EaseBetween(.25F) == .125F && EaseBetween(2) == 1, "baseChar.EaseBetween");
    const Point a{0, 0, 0}, b{4, 0, 0}, c{4, 0, 4}, d{0, 0, 4};
    const auto ta = TangentAt(a, &d, &b, nullptr), tb = TangentAt(b, &a, &c, nullptr);
    Check(ta.valid && Near(ta.out, 4) && Near(ta.direction[0], std::sqrt(.5F)) && Near(ta.direction[2], -std::sqrt(.5F)), "tangent from the neighbours");
    Check(!TangentAt(a, nullptr, nullptr, nullptr).valid && Near(TangentAt(a, nullptr, &b, nullptr).direction[0], 1) && Near(TangentAt(b, &a, nullptr, nullptr).out, 4), "chain ends");
    const Point look{0, 0, 1}; Check(TangentAt(a, &d, &b, &look).direction == look, "bUseOrientationForSplineTan");
    for (int i = 0; i < 3; ++i) Check(Near(OnLeg(a, ta, b, tb, 0)[i], a[i]) && Near(OnLeg(a, ta, b, tb, 1)[i], b[i]), "a leg joins its points");
    Check(OnLeg(a, ta, b, tb, .5F)[2] < -.5F, "a square walk bulges outwards");
    Point at = a; float leg = -1, longest = 0; int ticks = 0;
    for (; std::hypot(at[0] - b[0], at[2] - b[2]) > .035F && ticks < 2000; ++ticks) {
        const auto step = Step(at, a, ta, b, tb, 1.4F, .02F, leg); longest = std::max(longest, std::hypot(step[0], step[2])); at[0] += step[0]; at[2] += step[2]; }
    Check(ticks * .02F > 2.5F && ticks * .02F < 4.5F && longest <= 1.4F * 1.5F * .02F + 1e-5F, "at walking pace, 1.5 times at most");
    leg = -1; (void)Step({3, 0, 0}, a, ta, b, tb, 1.4F, .02F, leg); Check(leg > .7F, "a restored walker goes on from where he is");
}
// Class chain default, as UE1 merges it.
float ClassFloat(const std::filesystem::path& root, std::string qualified, std::string_view key, std::string* chain = nullptr) {
    for (unsigned depth = 0; depth < 8; ++depth) {
        const auto dot = qualified.find('.'); if (dot == std::string::npos) return 0;
        const auto package = root / "System" / (qualified.substr(0, dot) + ".u");
        static std::map<std::string, wand::Hp1PackageLinkTable> tables;
        auto& table = tables[Fold(package.string())];
        if (table.exports.empty()) table = wand::inspect_hp1_package_link_table(package);
        const auto name = Fold(qualified.substr(dot + 1));
        const auto def = std::ranges::find_if(table.exports, [&](const auto& e) {
            return e.qualified_class_name == "Core.Class" && !e.object_path.empty() && Fold(e.object_path.back()) == name; });
        if (def == table.exports.end()) {  // an imported parent: Tut1.Tut1Fred extends HarryPotter.fred
            const auto next = Fold(qualified.substr(0, dot)) == "harrypotter" ? std::string("HPBase") : std::string("HarryPotter");
            if (Fold(qualified.substr(0, dot)) == "hpbase") return 0;
            qualified = next + "." + name; continue;
        }
        const auto d = wand::inspect_hp1_class_visual_defaults(package, def->reference);
        for (const auto& p : d.serialized_properties) if (Fold(p.name) == key && p.value.size() == 4) { float v; std::memcpy(&v, p.value.data(), 4); return v; }
        if (d.super_object_path.empty()) return 0;
        const auto& s = d.super_object_path;
        if (chain) *chain += "/" + Fold(s.back());
        qualified = (s.size() >= 2 ? s[s.size() - 2] : qualified.substr(0, dot)) + "." + s.back();
    }
    return 0;
}
void Owned(const std::filesystem::path& root) {
    unsigned unlifted = 0, maps = 0, scenes = 0, faded = 0, delayed = 0; std::set<std::string> cast_classes;
    for (const auto& file : std::filesystem::directory_iterator(root / "Maps")) {
        if (Fold(file.path().extension().string()) != ".unr") continue;
        const auto stem = Fold(file.path().stem().string());
        if (!stem.starts_with("lev") && stem != "snapes_office") continue;
        const auto census = wand::inspect_hp1_actor_visuals(file.path());
        if (census.status != wand::Hp1ProfileStatus::ok) continue;
        ++maps;
        for (const auto& a : census.actors) {
            if (Fold(a.qualified_class_name) != "hpbase.cutscene") continue;
            ++scenes; bool fade = false, first = false, delay = false, load = false;
            for (const auto& p : a.serialized_properties) {
                const auto key = Fold(p.name);
                if (p.boolean_value_serialized && key == "bdelaylevelfadein") delay = p.boolean_value;
                if (p.boolean_value_serialized && key == "blevelloadstarts") load = p.boolean_value;
                if (p.text_value_serialized && key.starts_with("cast") && Fold(p.text_value).starts_with("fadein")) { fade = true; first |= p.array_index <= 1; }
            }
            faded += fade; delayed += delay;
            // Holding black for a level-load scene with a FadeIn is retail's bDelayLevelFadeIn;
            // the three without the flag (maps 6, 8, 16) fade in on their first written line.
            if (load && fade) Check(delay || first, stem + ": a level-load scene fades in late without bDelayLevelFadeIn");
            // Lev_Tut2's Intro chain sets the flag on scenes that never fade in: the
            // owner only holds black for a scene that will lift it.
            if (delay && load && !fade) ++unlifted;
        }
        for (const auto& a : census.actors) cast_classes.insert(Fold(a.qualified_class_name));
    }
    Check(maps >= 28 && scenes > 150 && faded > 20 && delayed > 8, "owned cutscene census");
    // Every baseChar the maps place, not only the table's rows: the class that
    // declares the speed may be a parent in another package (HarryPotter.fred).
    unsigned rows = 0, cast = 0; std::string wrong;
    for (const auto& cls : cast_classes) {
        std::string chain; const float own = ClassFloat(root, cls, "\x01", &chain);
        if (own != 0 || chain.find("/basechar") == std::string::npos || cls == "hub5.fluffy"/* 0: never moved */) continue;
        ++cast; const float retail = ClassFloat(root, cls, "groundspeed"), table = cutscene_cast::GroundSpeedFor(cls);
        rows += table != cutscene_cast::kBaseCharGroundSpeed;
        if (!Near(retail, table)) wrong += "\n  " + cls + " retail=" + std::to_string(retail) + " table=" + std::to_string(table) + " chain=" + chain;
    }
    Check(wrong.empty(), "GroundSpeed table differs from the retail class chain:" + wrong);
    Check(cast > 60, "baseChar classes placed by the maps");
    Check(rows >= 30, "the table's classes are the ones the maps place");
    std::cout << "OWNED_CUTSCENE_PRESENTATION maps=" << maps << " scenes=" << scenes << " fade_in=" << faded << " delayed=" << delayed << " unlifted=" << unlifted << " speed_rows=" << rows << '\n';
}
void Variants() {
    using mesh_variants::Plan;
    wand::Hp1ActorVisualCensus census; census.status = wand::Hp1ProfileStatus::ok;
    const auto text = [](const char* name, const char* value) { wand::Hp1ClassDefaultProperty p; p.name = name; p.text_value = value; p.text_value_serialized = true; return p; };
    const auto swap = [&](int ref, const char* tag, const char* event, const char* mesh) {
        wand::Hp1ActorVisual a; a.actor_reference = ref; a.qualified_class_name = "HPBase.TriggerChangeActorMesh"; a.tag = tag; a.event = event;
        wand::Hp1ClassDefaultProperty p; p.name = "NewMesh"; p.object_reference_serialized = true; p.object_path = {"HPModels", mesh}; a.serialized_properties.push_back(p);
        census.actors.push_back(a);
    };
    wand::Hp1ActorVisual egg; egg.actor_reference = 10; egg.qualified_class_name = "Hog2.CutNorbertEggShake"; egg.tag = "NorbertEgg"; census.actors.push_back(egg);
    swap(20, "Seeds", "NorbertEgg", "ShakeMesh"); swap(21, "Crack", "NorbertEgg", "CrackMesh"); swap(22, "Never", "NorbertEgg", "OtherMesh");
    wand::Hp1ActorVisual scene; scene.actor_reference = 30; scene.qualified_class_name = "HPBase.CutScene";
    scene.serialized_properties.push_back(text("Cast0Script", "Trigger Seeds")); scene.serialized_properties.push_back(text("Cast0Script", "trigger  Crack"));
    census.actors.push_back(scene);
    meshswap::Table table; Check(table.Load(census), "swap table loads");
    const auto plan = Plan(table, mesh_variants::FiredTags(census));
    Check(plan.size() == 2, "only swaps a script or Event fires are cooked");
    Check(mesh_variants::Wanted(plan, table, 10) == 0, "the authored mesh until a trigger");
    Check(plan.size() == 2 && mesh_variants::IsReference(plan[0].reference) && plan[0].reference != plan[1].reference, "each variant draw has its own reference");
    (void)table.Trigger(20); Check(mesh_variants::Wanted(plan, table, 10) == plan[0].reference, "first swap shown");
    (void)table.Trigger(21); Check(mesh_variants::Wanted(plan, table, 10) == plan[1].reference, "second swap replaces it");
    const auto saved = table.Save(); meshswap::Table restored; Check(restored.Load(census) && restored.Restore(saved) && mesh_variants::Wanted(plan, restored, 10) == plan[1].reference, "a checkpoint restores the look");
    Check(restored.Restore("MS1 0") && mesh_variants::Wanted(plan, restored, 10) == 0, "a restart shows the authored mesh");
    Check(CooksActorMeshSwaps(12) && CooksActorMeshSwaps(28) && !CooksActorMeshSwaps(11), "rows with drawn swaps");
}
void OwnedVariants(const std::filesystem::path& root) {
    for (const auto& [map, count] : {std::pair{"Lev2_fire1.unr", 3U}, std::pair{"Lev5_Final.unr", 1U}}) {
        const auto census = wand::inspect_hp1_actor_visuals(root / "Maps" / map);
        meshswap::Table table; Check(table.Load(census), std::string(map) + " swaps");
        Check(mesh_variants::Plan(table, mesh_variants::FiredTags(census)).size() == count, std::string(map) + " variant count");
    }
}
} // namespace
int main(int argc, char** argv) {
    try {
        Fades(); Views(); Cast(); Splines(); Classmates(); Variants();
        if (argc > 1) { Owned(argv[1]); OwnedVariants(argv[1]); }
        std::cout << "quest_cutscene_presentation_tests: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "quest_cutscene_presentation_tests: " << e.what() << '\n'; return 1; }
}
