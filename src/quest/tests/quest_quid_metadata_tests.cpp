#include "quest_quid_test_support.h"

#include <iostream>

using namespace hpvr::quest::quidditch;
using quid_test::Check;

int main(int argc, char** argv) {
    try {
        const auto census = quid_test::MiniPitch();
        const auto meta = ParseQuidMetadata(census);
        Check(meta.valid, meta.error.c_str());
        Check(meta.referee.opponent == House::Slytherin && meta.referee.gain_rate == 25 && meta.referee.loss_rate == 5 &&
              meta.referee.play_mode == PlayMode::InHubFlow && meta.referee.mechanic == PlayMechanic::ProximityWithHoops,
              "referee map overrides over class defaults");
        Check(meta.snitch.paths[0] == "ipsnitch0" && meta.snitch.paths[1] == "ipsnitchcut" && meta.snitch.switch_paths_on_trigger &&
              meta.snitch.launch_speed == 300 && meta.snitch.speed_change_factor == .8F, "snitch paths and defaults");
        Check(meta.bludgers.size() == 1 && meta.bludgers[0].damage == 4 && meta.bludgers[0].initial_cruising, "bludger");
        Check(meta.players.size() == 2 && meta.seeker_reference == meta.players[0].actor_reference &&
              meta.players[0].intro_path == "ipscenter_intro", "players and seeker");
        Check(meta.harry_mesh_name == "skquidharryMesh", "BroomHarry mesh override for the avatar");
        Check(meta.blockers.size() == 1 && std::abs(meta.blockers[0].axis[0]) > .99F, "oriented hoop disc");
        Check(meta.crowds.size() == 1 && meta.crowds[0].affiliation == House::Neutral && meta.crowds[0].cheer_pitch == 62 &&
              meta.referee.crowd_counts == std::array<int, 3>{0, 0, 1}, "crowd defaults to HA_Neutral");
        Check(meta.cutscenes_by_tag.at("end") > 0 && meta.paths.size() == 9, "cutscenes and paths");
        Check(!meta.comments.decoded_from_class && !meta.comments.variants[3][0].empty(), "fallback commentary table");

        auto broken = census;
        std::erase_if(broken.actors, [](const auto& a) { return a.qualified_class_name == "Hub2.Snitch"; });
        Check(!ParseQuidMetadata(broken).valid, "missing snitch rejected");
        broken = census;
        std::erase_if(broken.actors, [](const auto& a) { return a.tag == "IPHarry_Win"; });
        Check(!ParseQuidMetadata(broken).valid, "missing victory lap rejected");
        broken = census;
        for (auto& a : broken.actors)
            if (a.qualified_class_name == "Hub2.Bludger") a.serialized_properties = {quid_test::Name("Path", "IPNowhere")};
        Check(!ParseQuidMetadata(broken).valid, "missing pawn path rejected");

        if (argc >= 2) {
            const std::filesystem::path root = argv[1];
            const auto owned_census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_Quid1.unr");
            const auto owned = LoadQuidMetadata(root, owned_census);
            Check(owned.valid, owned.error.c_str());
            Check(owned.paths.size() == 25, "owned: 25 interpolation paths");
            std::size_t points = 0;
            for (const auto& [tag, path] : owned.paths) points += path.points.size();
            Check(points >= 100 && points <= 105, "owned: ~105 interpolation points (end-trimmed)");
            Check(owned.paths.at("ipsnitch0").points.size() == 16 && owned.paths.at("ipsnitch0").looping, "owned: snitch loop");
            Check(!owned.paths.at("ipgharry_intro").looping, "owned: intro ends on bEndOfPath");
            Check(owned.players.size() == 8 && owned.bludgers.size() == 2 && owned.quaffles.size() == 1, "owned: actors");
            Check(owned.referee.opponent == House::Slytherin && owned.referee.gain_rate == 25 && owned.referee.loss_rate == 5 &&
                  owned.referee.mechanic == PlayMechanic::ProximityWithHoops && owned.referee.catch_tries == 3,
                  "owned: referee values");
            Check(owned.snitch.speed_change_factor == .8F && owned.snitch.speed_change_first_time == 240 &&
                  owned.snitch.max_speed_changes == 3 && owned.snitch.launch_speed == 300, "owned: snitch values");
            int damaging = 0;
            for (const auto& b : owned.bludgers) damaging += b.damage == 4 ? 1 : 0;
            Check(damaging == 2, "owned: bludger damage 4");
            Check(owned.crowds.size() == 26 && owned.referee.crowd_counts[2] == 26, "owned: 26 neutral crowds");
            int discs = 0;
            for (const auto& blocker : owned.blockers) discs += std::abs(blocker.axis[2]) < .1F ? 1 : 0;
            Check(discs == 6 && owned.blockers.size() == 33, "owned: 27 BlockAll + 6 oriented hoop discs");
            Check(owned.harry_mesh_name == "skquidharryMesh", "owned: Harry quidditch mesh");
            Check(owned.cutscenes_by_tag.contains("end") && owned.goals.size() == 12, "owned: End cutscene and 12 goals");
            Check(owned.broom.air_speed_boost == 800 && owned.broom.pitch_limit_up_degrees == 60, "owned: broom");
            const auto seeker = std::ranges::find_if(owned.players, [&](const auto& p) { return p.actor_reference == owned.seeker_reference; });
            Check(seeker != owned.players.end() && seeker->path == "ipscenter", "owned: Slytherin seeker");
            std::size_t comment_lines = 0;
            for (const auto& comment : owned.comments.variants) for (const auto& house : comment) comment_lines += house.size();
            const auto& slyth = owned.comments.variants[static_cast<std::size_t>(Comment::WinsSlyth)][0];
            Check(owned.comments.decoded_from_class && comment_lines >= 90 && !slyth.empty() && slyth[0] == "127Commentary84",
                  "owned: commentator table decoded from QuidCommentator defaults");
            const auto classes = LoadQuidClassDefaults(root);
            std::size_t comment_structs = 0;
            for (const auto& p : classes.commentator) comment_structs += p.name == "Comments" ? 1 : 0;
            std::cout << "owned class defaults: referee=" << classes.referee.size() << " pawn=" << classes.pawn.size()
                      << " snitch=" << classes.snitch.size() << " bludger=" << classes.bludger.size()
                      << " broom=" << classes.broom.size() << " commentator=" << classes.commentator.size()
                      << " comment_structs=" << comment_structs << std::endl;
            std::string decode_error;
            CommentTable probe;
            if (!DecodeCommentTable(classes.commentator, probe, &decode_error))
                std::cout << "commentator decode: " << decode_error << std::endl;
            if (argc == 3)
                for (const auto& p : classes.commentator)
                    if (p.name == "Comments" && p.array_index == 3) {
                        std::cout << "Comments[3] struct=" << p.structure_name << " bytes=" << p.value.size() << ':';
                        for (std::size_t i = 0; i < std::min<std::size_t>(p.value.size(), 96); ++i)
                            std::cout << ' ' << static_cast<int>(p.value[i]);
                        std::cout << std::endl;
                    }
            std::cout << "OWNED_QUID_METADATA=PASS paths=" << owned.paths.size() << " points=" << points
                      << " blockers=" << owned.blockers.size() << " comments="
                      << (owned.comments.decoded_from_class ? "decoded" : "fallback") << ':' << comment_lines;
            if (owned.comments.decoded_from_class) {
                const auto& wins = owned.comments.variants[static_cast<std::size_t>(Comment::WinsSlyth)];
                std::cout << " winsslyth_h0=" << (wins[0].empty() ? "-" : wins[0][0]);
                const auto& quaffle = owned.comments.variants[static_cast<std::size_t>(Comment::HasQuaffle)];
                std::cout << " hasquaffle=" << quaffle[0].size() << '/' << quaffle[1].size() << '/' << quaffle[2].size() << '/'
                          << quaffle[3].size();
            }
            std::cout << '\n';
        }
        std::cout << "QUID_METADATA_TESTS=PASS\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "QUID_METADATA_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
