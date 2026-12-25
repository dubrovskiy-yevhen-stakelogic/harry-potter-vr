#pragma once

// Census-derived description of a Quidditch map (Lev2_Quid1 first; Lev3_Quid2
// and the Quid_* league maps use the same classes with other values). The
// parser is pure (actor census + optional class defaults in, metadata out) so
// it runs in host tests; LoadQuidMetadata reads the owned packages.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_quid_commentator.h"
#include "hpvr/quest_quid_flight.h"
#include "hpvr/quest_quid_pawn.h"
#include "hpvr/quest_quid_referee.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>


namespace hpvr::quest::quidditch {

using ClassProperties = std::vector<wand::Hp1ClassDefaultProperty>;

struct QuidClassDefaults {
    ClassProperties referee;   // Hub2.QuidditchReferee
    ClassProperties pawn;      // Hub2.QuidditchPawn
    ClassProperties snitch;    // Hub2.Snitch
    ClassProperties bludger;   // Hub2.Bludger
    ClassProperties broom;     // HarryPotter.BroomHarry
    ClassProperties commentator; // Hub2.QuidCommentator
};

struct QuidCrowd {
    std::int32_t actor_reference = 0;
    Vec3 location{};
    House affiliation = House::Neutral;
    std::int32_t ambient_sound_reference = 0;
    std::uint8_t sound_volume = 255, sound_pitch = 64, sound_radius = 0;
    std::uint8_t cheer_volume = 255, cheer_pitch = 64, cheer_radius = 200;
};

struct QuidGoalPost {
    std::int32_t actor_reference = 0;
    Vec3 location{};
    float draw_scale = 1;
    bool on_pitch = true; // false: backdrop copy near the tunnel (y < -8000)
};

struct QuidMetadata {
    bool valid = false;
    std::string error;
    std::map<std::string, InterpPath> paths;
    RefereeConfig referee;
    std::int32_t referee_reference = 0;
    PawnConfig snitch;
    std::vector<PawnConfig> bludgers;
    std::vector<PawnConfig> quaffles;
    std::vector<PlayerConfig> players;
    std::int32_t seeker_reference = 0; // the QuidPlayer whose InitialState is Seeker
    std::int32_t harry_reference = 0;
    std::int32_t harry_mesh_reference = 0;
    std::string harry_mesh_name;  // e.g. skquidharryMesh (broom avatar selection)
    Vec3 harry_location{};
    float harry_yaw = 0;
    BroomConfig broom;
    std::vector<CylinderBlocker> blockers;
    std::vector<QuidCrowd> crowds;
    std::vector<QuidGoalPost> goals;
    std::map<std::string, std::int32_t> cutscenes_by_tag;
    std::map<std::string, std::int32_t> music_by_tag;
    std::string change_level_map; // TriggerChangeLevel.NewMapName (dead loader in Quid1)
    CommentTable comments;
    // Snitch.PostBeginPlay forces the hoop trail regardless of map values.
    float hoop_spacing_seconds = 1.5F;
    int hoop_trail_length = 2;
    int hoop_initial_trail_end = 0;     // Snitch.InitialHoopTrailEnd
    float hoop_fade_seconds = 0.7F;     // BroomHoop.HoopDisappearing glow-out
    unsigned hoop_pool_size = 20;
};

[[nodiscard]] QuidMetadata ParseQuidMetadata(const wand::Hp1ActorVisualCensus& census,
                                             const QuidClassDefaults& defaults = {});

// Reads the class defaults the parser merges (Hub2.u, HarryPotter.u).
// Throws std::runtime_error when the packages are unavailable.
[[nodiscard]] QuidClassDefaults LoadQuidClassDefaults(const std::filesystem::path& root);

// Reads Hub2.u / HarryPotter.u class defaults from the owned install and
// parses the given map census. `in_hub_flow` resolves PM_Auto.
[[nodiscard]] QuidMetadata LoadQuidMetadata(const std::filesystem::path& root,
                                            const wand::Hp1ActorVisualCensus& census,
                                            bool in_hub_flow = true);

} // namespace hpvr::quest::quidditch
