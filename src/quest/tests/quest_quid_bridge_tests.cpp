#include "quest_quid_test_support.h"
#include "hpvr/quest_quid_bridge.h"

#include <iostream>

using namespace hpvr::quest::quidditch;
using quid_test::Check;

namespace {
bool Near(const Vec3& a, const Vec3& b, float eps = 1.0e-3F) { return Distance(a, b) <= eps; }

struct Recorder final : QuidSceneServices {
    std::vector<std::string> sounds, lines, events;
    int progress = -1, life = -1, haptics = 0, prompts = 0, restarts = 0, animations = 0;
    bool bar = false, caught = false, unlocked = false;
    std::optional<Vec3> last_sound_position;
    void PlaySound(std::string_view name, const std::optional<Vec3>& at) override { sounds.emplace_back(name); last_sound_position = at; }
    void PlayCommentary(std::string_view dialogue) override { lines.emplace_back(dialogue); }
    void DispatchMapEvent(std::string_view tag) override { events.emplace_back(tag); }
    void SetProgress(int percent, bool visible) override { progress = percent; bar = visible; }
    void SetHealth(int value) override { life = value; }
    void ShowCatchPrompt(bool, int) override { ++prompts; }
    void Haptic(int) override { ++haptics; }
    void SetActorAnimation(std::int32_t, std::string_view) override { ++animations; }
    void SnitchCaught() override { caught = true; }
    void UnlockQuidditchLeague() override { unlocked = true; }
    void RestartMap() override { ++restarts; }
    void FinishLeagueGame(int, int) override {}
};
} // namespace

int main() {
    try {
        // Coordinate mapping matches ActorLocalPosition (x -> -z, y -> x, z -> y).
        SceneFrame frame;
        frame.start_m = {1, 2, 3};
        frame.start_yaw = .7F;
        const Vec3 uu{2663, 221, -984};
        const Vec3 package{221 * .02F, -984 * .02F, -2663 * .02F};
        const Vec3 expected = SceneFrame::Yaw(Sub(package, frame.start_m), .7F);
        Check(Near(frame.ToScene(uu), expected), "ToScene follows ActorLocalPosition");
        Check(Near(frame.FromScene(frame.ToScene(uu)), uu, .01F), "FromScene inverts ToScene");
        const Vec3 d = Normalize({1, 2, .5F});
        Check(Near(frame.DirectionFromScene(frame.DirectionToScene(d)), d), "direction round trip");
        SceneFrame plain;
        Check(Near(plain.DirectionToScene({1, 0, 0}), {0, 0, -1}) && std::abs(std::abs(plain.SceneYaw({1, 0, 0})) - 3.1415927F) < 1e-5F &&
              std::abs(plain.SceneYaw({0, 1, 0}) - 1.5707963F) < 1e-5F, "Unreal +x is scene -z: a pawn mesh turns by pi - yaw");

        Check(ComfortVignette(200, 0) == 0 && ComfortVignette(1500, 0) == .65F && ComfortVignette(400, 3) == .65F,
              "comfort vignette bands");

        // Drive a mini match through the bridge.
        const auto meta = ParseQuidMetadata(quid_test::MiniPitch());
        Check(meta.valid, meta.error.c_str());
        Match match(meta, [](std::string_view) { return 1.0F; });
        Recorder services;
        BridgeState bridge;
        ApplyMatchEvents(match.Begin(), match, frame, services, bridge);
        Check(!services.sounds.empty() && services.sounds.front() == "big_cheerstream" && services.events.front() == "Intro" &&
              services.life == 50, "begin events reach the scene");
        for (int i = 0; i < 3; ++i) ApplyMatchEvents(match.OnEvent("gamereferee"), match, frame, services, bridge);
        Check(services.bar && services.progress == 0, "progress bar visible in GamePlay");
        MatchInput input;
        input.delta_seconds = 1.0F / 72;
        // Hoop trail draws seen during play (scene meters, stage 1-5, fade).
        std::size_t most_hoops = 0;
        bool saw_target = false, saw_fade = false, hoops_valid = true;
        for (int i = 0; i < 72 * 60 && !services.caught; ++i) {
            const auto hoops = CollectHoopTrailDraws(match, frame, meta.hoop_fade_seconds);
            most_hoops = std::max(most_hoops, hoops.size());
            for (const auto& h : hoops) {
                saw_target = saw_target || h.target;
                saw_fade = saw_fade || (!h.target && h.alpha < 1 && h.alpha > 0);
                hoops_valid = hoops_valid && h.stage >= 1 && h.stage <= 5 && std::abs(Length(h.normal_m) - 1) < 1e-3F &&
                              h.alpha > 0 && h.alpha <= 1 && h.id < match.hoop_trail().size() &&
                              Near(frame.FromScene(h.center_m), match.hoop_trail()[h.id].position, .05F);
            }
            const Vec3 to = Sub(match.snitch().position(), match.harry_position());
            input.head_position = match.harry_position();
            input.head_forward = Normalize(to);
            input.aim_forward = input.head_forward;
            input.boost = Length(to) > 200;
            input.brake = Length(to) < 100;
            input.palm_valid = true;
            input.palm_position = match.snitch_render_position();
            input.grab_pressed = match.referee().state() == RefereeState::Catch && match.catch_bar().target < 40;
            ApplyMatchEvents(match.Tick(input), match, frame, services, bridge);
        }
        Check(services.caught && services.prompts >= 2 && services.haptics >= 1, "catch reaches the scene");
        Check(hoops_valid && saw_target && saw_fade && most_hoops >= 1 && most_hoops <= 2,
              "hoop trail draws: newest hoop full, previous one glowing out, scene positions");
        // Broom capsule sweep against scene geometry: a wall at x >= 1 m
        // and a floor below y = 0 slide the move; a start inside stays free.
        {
            const auto wall = [](const Vec3& p) { return p[0] >= 1.0F || p[1] < 0.0F; };
            const auto hit = SweepBroomCapsule({0, 1, 0}, {2, 1, 2}, wall);
            Check(hit.contact && hit.position_m[0] < 1.0F && hit.position_m[0] > .9F && std::abs(hit.position_m[2] - 2) < 1e-3F &&
                      Near(hit.normal_m, {-1, 0, 0}) && !hit.ceiling_only,
                  "sweep stops at the wall and slides along it");
            const auto dive = SweepBroomCapsule({0, 1, 0}, {.5F, -1, 0}, wall);
            Check(dive.contact && dive.position_m[1] >= 0 && std::abs(dive.position_m[0] - .5F) < 1e-3F && Near(dive.normal_m, {0, 1, 0}),
                  "sweep keeps Harry above the pitch floor");
            const auto ceiling = [](const Vec3& p) { return p[1] > 2.0F; };
            Check(SweepBroomCapsule({0, 1, 0}, {0, 3, 0}, ceiling).ceiling_only, "a flat ceiling is reported as ceiling only");
            const auto open = SweepBroomCapsule({0, 1, 0}, {.5F, 1, .5F}, wall);
            Check(!open.contact && Near(open.position_m, {.5F, 1, .5F}), "open air is not constrained");
            const auto inside = SweepBroomCapsule({1.5F, 1, 0}, {2, 1, 0}, wall);
            Check(!inside.contact && Near(inside.position_m, {2, 1, 0}), "a start inside geometry is not locked");
        }
        // Positional match sounds carry their retail PlaySound Radius and play at the bludger that made
        // them, not at the one nearest Harry.
        Check(QuidPlaySoundRadiusUu("Q_Through_Hoop05") == 1600 && QuidPlaySoundRadiusUu("Q_Bludger_Hit1") == 2000 &&
                  QuidPlaySoundRadiusUu("Q_Bludger_Hit2") == 2000 && QuidPlaySoundRadiusUu("bludger_loop") == 10000 &&
                  QuidPlaySoundRadiusUu("big_cheerstream") == 1600 && QuidPlaySoundRadiusUu("bludger_loopx") == 1600,
              "Snitch chimes 1600 (no Radius), Bludger HitSounds 2000, PursuitSound 10000");
        {
            quid_test::CensusBuilder two;
            two.census = quid_test::MiniPitch();
            two.next = 5000;
            auto& far = two.Add("Hub2.Bludger", "Bludger2", 9000, -9000, -300);
            far.initial_state = "Cruising"; far.initial_state_serialized = true;
            far.serialized_properties = {quid_test::Name("Path", "IPBludger2")};
            two.Ip("IPBludger2", 0, 9000, -9000, -300, 300);
            two.Ip("IPBludger2", 1, 8000, -9000, -300, 300);
            const auto meta2 = ParseQuidMetadata(two.census);
            Check(meta2.valid && meta2.bludgers.size() == 2, "two-bludger pitch");
            Match match2(meta2, [](std::string_view) { return 1.0F; });
            Recorder at;
            BridgeState bridge2;
            const auto& b = match2.bludgers();
            const std::size_t far_index = Distance(b[0].position(), match2.harry_position()) >
                                                  Distance(b[1].position(), match2.harry_position()) ? 0 : 1;
            MatchEvent hit{MatchEventKind::Sound, "Q_Bludger_Hit1", 2, static_cast<int>(far_index)};
            ApplyMatchEvents({hit}, match2, frame, at, bridge2);
            Check(at.last_sound_position && Near(*at.last_sound_position, frame.ToScene(b[far_index].position())),
                  "a bludger sound plays at its own bludger");
            hit.aux = 7;
            ApplyMatchEvents({hit}, match2, frame, at, bridge2);
            Check(at.last_sound_position && Near(*at.last_sound_position, frame.ToScene(b[1 - far_index].position())),
                  "an event without a valid source falls back to the bludger nearest Harry");
        }
        bool hoop_sound = false;
        for (const auto& s : services.sounds) hoop_sound = hoop_sound || s.rfind("Q_Through_Hoop", 0) == 0;
        Check(hoop_sound, "progress chimes");
        const auto poses = CollectActorPoses(match, frame);
        Check(poses.size() == 1 + meta.bludgers.size() + meta.quaffles.size() + meta.players.size(), "pose per actor");
        Check(poses.front().actor_reference == meta.snitch.actor_reference, "snitch first");
        // CutScene1's ChangeLevel is map 13's exit; the glue travels on it.
        Check(QuidditchOneChangeLevel(kQuidditchOneMapId, "lev3_intro") == std::optional<std::string>("lev3_intro") &&
                  QuidditchOneChangeLevel(kQuidditchOneMapId, "Lev3_Intro.unr ") == std::optional<std::string>("lev3_intro"),
              "Lev2_Quid1 CutScene1 ChangeLevel travels to lev3_intro");
        Check(!QuidditchOneChangeLevel(kQuidditchOneMapId, "lev2_quid1") && !QuidditchOneChangeLevel(::hpvr::quest::kLev3Quid2MapId, "lev3_intro"),
              "only map 13's retail exit line travels; Lev3_Quid2 keeps its chapter story");
        std::cout << "QUID_BRIDGE_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_BRIDGE_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
