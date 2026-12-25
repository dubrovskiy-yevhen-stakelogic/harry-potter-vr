#pragma once
// Authored ambient-loop sounds that need an installer PCM cache.
#include "hpvr/hp1_gesture.h"

#include <filesystem>
#include <string>
#include <vector>

namespace hpvr::quest {

// For maps with kMapAuthoredAmbientLoops: every distinct sound referenced by an
// Engine.AmbientSound / Engine.ParticleFX emitter (the same census filter as
// LoadWorldMetadata in quest_scene.cpp) whose package payload is MPEG, not PCM.
// PCM emitters play from the package directly and are not listed. The runtime
// keys each one as AudioCacheName(sound) in Cache/Audio (mono, 48 kHz).
// Returns an empty list for maps without authored ambient loops. Sets *error
// and returns empty when the census or link fails.
[[nodiscard]] std::vector<wand::Hp1MpegSound> AuthoredAmbientMpegLoops(
    const std::filesystem::path& data_root, unsigned map_id, std::string* error = nullptr);

// Every distinct world-audio sound of the map (quest_world_audio.inl
// LoadWorldAudio: CollectWorldSounds one-shots, CollectAmbientSources loops and
// Mover MoveAmbientSound loops) whose package payload is MPEG. The Quest runtime
// decodes these with AMediaCodec when no cache exists; PCVR has no decoder, so
// the PCVR installer plans them (hpvr_quest_frontend_probe --world-audio).
// Same AudioCacheName(sound) mono key. Sets *error and returns empty when the
// census fails.
[[nodiscard]] std::vector<wand::Hp1MpegSound> WorldAudioMpegClips(
    const std::filesystem::path& data_root, unsigned map_id, std::string* error = nullptr);

// True for the rows whose world-audio clips (WorldAudioMpegSounds) the frontend probe plans:
// walking rows after chapter one (map 6 on, shipped or a developer preview). Maps 0-5 keep their
// audio plan byte for byte.
[[nodiscard]] bool PlansWorldAudioCache(unsigned map_id);
// The MPEG sounds QuestAudio::ConfigureWorldAudio decodes for this map:
// every Mover / SpecialEvent sound (world_audio::CollectWorldSounds), every
// positional AmbientSound loop (CollectAmbientSources) and every MoveAmbientSound,
// exactly the sets LoadWorldAudio builds in quest_world_audio.inl. PCM sounds play
// from the package and are not listed. The runtime keys each one as
// AudioCacheName(sound) in Cache/Audio; PCVR has no runtime MPEG decoder, so a
// missing entry is a silent cue there. Empty for rows !PlansWorldAudioCache.
[[nodiscard]] std::vector<wand::Hp1MpegSound> WorldAudioMpegSounds(
    const std::filesystem::path& data_root, unsigned map_id, std::string* error = nullptr);

}  // namespace hpvr::quest
