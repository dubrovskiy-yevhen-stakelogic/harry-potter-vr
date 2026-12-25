#pragma once

#include "hpvr/hp1_gesture.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace hpvr::quest {

using QuestMusicTracks = std::vector<std::vector<std::int16_t>>;

// Load every requested 48 kHz stereo PCM track, preserving authored indices.
// Empty/malformed libraries fail without leaving a partially loaded output.
bool LoadQuestMusicCache(const std::vector<wand::Hp1MpegSound>& sources,
                        const std::filesystem::path& cache,
                        QuestMusicTracks* out, std::string* error,
                        std::vector<std::string>* missing = nullptr);
// With `missing`, a bad track after the frontend ones (menu, story) stays empty, keeps
// its index and is reported there instead of failing the whole library: that level song is silent.
inline constexpr std::size_t kRequiredMusicTracks = 4;

}  // namespace hpvr::quest
