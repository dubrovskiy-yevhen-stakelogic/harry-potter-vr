// Authored ambient MPEG loops must be listed for the installer.
#include "hpvr/quest_ambient_audio_plan.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <filesystem>
#include <iostream>

namespace {
int failures = 0;
void Check(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAIL " << what << '\n'; ++failures; }
}
}  // namespace

int main(int argc, char** argv) {
    using namespace hpvr::quest;
    // Maps without authored ambient loops never touch the data.
    Check(AuthoredAmbientMpegLoops("Z:/does-not-exist", kIntroductionMapId).empty(), "map 0 has no authored loops");
    Check(AuthoredAmbientMpegLoops("Z:/does-not-exist", 999).empty(), "unknown map");
    std::string error;
    Check(AuthoredAmbientMpegLoops("Z:/does-not-exist", kHogwartsGroundsMapId, &error).empty() && !error.empty(),
          "missing data reports an error");
    const std::filesystem::path root = argc > 1 ? argv[1] : "";
    if (root.empty() || !std::filesystem::exists(root / "Maps/Lev2_HogFront.unr")) {
        std::cout << "AMBIENT_AUDIO_PLAN_TESTS=PASS owned=SKIPPED\n";
        return failures == 0 ? 0 : 1;
    }
    error.clear();
    const auto loops = AuthoredAmbientMpegLoops(root, kHogwartsGroundsMapId, &error);
    Check(error.empty(), "owned map 5 census");
    const auto has = [&](const char* name) {
        return std::ranges::any_of(loops, [&](const auto& s) { return s.object_name == name; });
    };
    // Retail Lev2_HogFront emitters: 10x AMB_fountain, 1x AMB_outside1 (Hub1_sfx, MPEG-only).
    Check(has("AMB_fountain"), "AMB_fountain listed");
    Check(has("AMB_outside1"), "AMB_outside1 listed");
    for (const auto& loop : loops) {
        Check(loop.status == hpvr::wand::Hp1ProfileStatus::ok && !loop.encoded_bytes.empty(), "loop payload");
        Check(AudioCacheName(loop, false).ends_with(".s16"), "cache key");
        std::cout << "loop " << AudioCacheName(loop, false) << '\n';
    }
    // World-audio MPEG clips for the PCVR installer (--world-audio).
    // Owned Lev_Tut2 (map 1) movers and loops: the PCVR smoke logged these as
    // MISSING_PCM before the plan covered them.
    {
        std::string world_error;
        const auto world = WorldAudioMpegClips(root, 1, &world_error);
        Check(world_error.empty(), "owned map 1 world census");
        const auto has_world = [&](const char* name) {
            return std::ranges::any_of(world, [&](const auto& s) { return s.object_name == name; });
        };
        Check(has_world("stone_door_raise"), "map 1 stone_door_raise (mover one-shot) listed");
        Check(has_world("AMB_busy_school"), "map 1 AMB_busy_school (positional loop) listed");
        for (std::size_t i = 0; i < world.size(); ++i)
            for (std::size_t j = i + 1; j < world.size(); ++j)
                Check(AudioCacheName(world[i], false) != AudioCacheName(world[j], false), "world clips unique");
        Check(WorldAudioMpegClips("Z:/does-not-exist", 1, &world_error).empty() && !world_error.empty(),
              "world census on missing data reports an error");
        std::cout << "world_audio map1 mpeg=" << world.size() << '\n';
    }
    std::cout << "AMBIENT_AUDIO_PLAN_TESTS=" << (failures == 0 ? "PASS" : "FAIL") << " owned=" << loops.size() << '\n';
    return failures == 0 ? 0 : 1;
}
