#include "hpvr/quest_quid_pawn.h"

#include <iostream>
#include <stdexcept>

namespace {
using namespace hpvr::quest::quidditch;
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }

InterpPoint Point(int position, Vec3 location, float speed = 300, bool end = false) {
    InterpPoint point;
    point.position = position;
    point.location = location;
    point.desired_speed = speed;
    point.speed_serialized = true;
    point.end_of_path = end;
    return point;
}

std::map<std::string, InterpPath> Paths() {
    std::map<std::string, InterpPath> paths;
    paths.emplace("loop", *BuildPath("loop", {Point(0, {0, 0, 0}), Point(1, {2000, 0, 0}), Point(2, {2000, 2000, 0}), Point(3, {0, 2000, 0})}));
    paths.emplace("cut", *BuildPath("cut", {Point(0, {5000, 0, 0}), Point(1, {5100, 0, 0}, 300, true)}));
    paths.emplace("main", *BuildPath("main", {Point(0, {0, 0, 500}), Point(1, {1000, 0, 500})}));
    paths.emplace("intro", *BuildPath("intro", {Point(0, {-1000, 0, 0}), Point(4, {-200, 0, 0}, 300, true)}));
    return paths;
}
} // namespace

int main() {
    try {
        const auto paths = Paths();
        Random random(5);

        // Snitch: Trigger switches through Path[] (loop -> cut -> loop); open path end switches.
        auto snitch_config = SnitchDefaults();
        snitch_config.paths = {"Loop", "cut", "loop"};
        snitch_config.switch_paths_on_trigger = true;
        QuidPawn snitch(snitch_config, &paths);
        snitch.Begin(random);
        Check(snitch.current_path_tag() == "loop" && snitch.position()[0] == 0, "first path, Position 0");
        snitch.Trigger(random);
        Check(snitch.current_path_tag() == "cut" && snitch.position()[0] == 5000, "trigger switches to the cut loop");
        for (int i = 0; i < 100; ++i) (void)snitch.Tick(.01F, 1, {}, random);
        Check(snitch.current_path_tag() == "loop", "open path end switches to the next path");

        // Speed changes: x0.8 at 240, 300, 360 s; never a fourth.
        QuidPawn timed(snitch_config, &paths);
        timed.Begin(random);
        int changes = 0;
        for (double t = 0; t < 600; t += .5) changes += timed.Tick(.5F, t, {}, random).speed_changed ? 1 : 0;
        Check(changes == 3 && std::abs(timed.speed_scale() - .512F) < .001F, "snitch slows to 0.8^3");

        // Hide time hides during switches.
        auto hiding = snitch_config;
        hiding.hide_time = 1;
        QuidPawn hider(hiding, &paths);
        hider.Begin(random);
        Check(hider.hidden(), "hidden at start with fHideTime");
        for (int i = 0; i < 11; ++i) (void)hider.Tick(.1F, 0, {}, random);
        Check(!hider.hidden(), "shown after the hide time");

        // Bludger: seek -> pursue (visible, inside 1000) -> damage -> return to path.
        auto bludger_config = BludgerDefaults();
        bludger_config.paths = {"loop"};
        QuidPawn bludger(bludger_config, &paths);
        bludger.Begin(random);
        PawnTargetView harry;
        harry.valid = true;
        harry.position = {500, 600, 0};
        harry.can_see_pawn = false;
        (void)bludger.Tick(.1F, 0, harry, random);
        Check(bludger.state() == PawnState::Cruising, "no target until the referee asks");
        bludger.SeekTarget(true);
        (void)bludger.Tick(.1F, 0, harry, random);
        Check(bludger.state() == PawnState::Seeking, "not launched while the player cannot see it");
        harry.can_see_pawn = true;
        const auto launch = bludger.Tick(.1F, 0, harry, random);
        Check(launch.started_pursuit && bludger.state() == PawnState::Pursue, "launch when visible and within 1000");
        float damage = 0;
        bool hit = false;
        for (int i = 0; i < 400 && !hit; ++i) {
            const auto events = bludger.Tick(.01F, 0, harry, random);
            damage += events.damage;
            hit = events.hit_target;
        }
        Check(hit && damage == 0 && bludger.state() == PawnState::GetBackOnPath,
              "pursuit contact breaks off without damage (inherited state Touch)");
        // A cruising/returning bludger that flies into Harry does deal 4.
        QuidPawn cruiser(bludger_config, &paths);
        cruiser.Begin(random);
        PawnTargetView in_the_way;
        in_the_way.valid = true;
        in_the_way.position = Add(cruiser.position(), {20, 0, 0});
        Check(cruiser.Tick(.01F, 0, in_the_way, random).damage == 4, "path bludger hit deals 4");
        Check(cruiser.Tick(.01F, 0, in_the_way, random).damage == 0, "one hit per contact");
        for (int i = 0; i < 2000 && bludger.state() == PawnState::GetBackOnPath; ++i) {
            harry.position = {-5000, -5000, 0};
            (void)bludger.Tick(.01F, 0, harry, random);
        }
        Check(bludger.state() == PawnState::Seeking && bludger.current_path_tag() == "loop", "back on the path, seeking");

        // Pursuit time limit and abort distance count as misses.
        QuidPawn chaser(bludger_config, &paths);
        chaser.Begin(random);
        chaser.SeekTarget(true);
        PawnTargetView runner;
        runner.valid = true;
        runner.position = {0, 900, 0};
        (void)chaser.Tick(.01F, 0, runner, random);
        Check(chaser.state() == PawnState::Pursue, "pursuing");
        bool missed = false;
        for (int i = 0; i < 100 && !missed; ++i) {
            runner.position = Add(chaser.position(), {0, 1200, 0});
            missed = chaser.Tick(.01F, 0, runner, random).missed;
        }
        Check(missed && chaser.state() == PawnState::GetBackOnPath, "abort beyond 1100");
        chaser.SeekTarget(false);
        Check(!chaser.has_target(), "SeekTarget(None)");

        // No damage when Harry is not in free flight.
        QuidPawn idle(bludger_config, &paths);
        idle.Begin(random);
        PawnTargetView scripted;
        scripted.valid = true;
        scripted.position = idle.position();
        scripted.accepts_damage = false;
        Check(idle.Tick(.01F, 0, scripted, random).damage == 0, "no damage outside PlayerWalking");

        // QuidPlayer: intro spliced into main; seeker pursues once off the intro.
        PlayerConfig seeker_config;
        seeker_config.role = PlayerRole::Seeker;
        seeker_config.path = "main";
        seeker_config.intro_path = "intro";
        QuidPlayerRuntime seeker(seeker_config, &paths);
        seeker.Begin();
        Check(seeker.on_intro() && seeker.position()[0] == -1000, "starts on its intro");
        seeker.SetLookForTarget(true);
        for (int i = 0; i < 400; ++i) seeker.Tick(.01F, {500, 0, 500}, false, 1, random);
        Check(!seeker.on_intro(), "intro flowed into the main loop");
        Check(seeker.mode() == PlayerMode::SeekerPursue, "seeker pursues the visible snitch");
        seeker.Tick(.01F, {500, 0, 500}, true, 1, random);
        Check(seeker.mode() == PlayerMode::SeekerReturn, "hidden snitch -> back to the path");
        Check(ParsePlayerRole("BEATER") == PlayerRole::Beater && !ParsePlayerRole("Dance"), "role names");

        PlayerConfig chaser_player;
        chaser_player.role = PlayerRole::Chaser;
        chaser_player.path = "main";
        QuidPlayerRuntime player(chaser_player, &paths);
        player.Begin();
        bool caught = false;
        for (int i = 0; i < 400 && !caught; ++i) {
            player.Tick(.01F, {}, true, 0, random);
            caught = player.animation() == "Catch_right";
        }
        Check(caught, "chaser occasionally fakes a catch");

        std::cout << "QUID_PAWN_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_PAWN_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
