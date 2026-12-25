#pragma once

// Music track switching as UE1's Galaxy driver does it
// (GalaxyAudio.dll Update, disassembled from the owned retail game):
//   * PlayerPawn.Transition none: nothing happens.
//   * instant (and segue): the old song stops and the new one starts at once.
//   * fade / fast_fade / slow_fade: the playing song's volume falls by 1, 3 or
//     0.2 per second, stays silent for a further 0.256 s and only then does the
//     new song start, at full volume. Nothing fades in.
//   * No song playing: the new song starts at once whatever the transition.
//   * The song that already plays is not restarted; the fade only dips it.
//   * A song that ends without looping leaves no current song, so the same song
//     can be requested again.
// Portable and render-thread owned; Request() is the only cross-thread entry.

#include "hpvr/quest_world_audio.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hpvr::quest::music {

using world_audio::MusicTransition;

inline constexpr unsigned kNoSong = ~0U;
inline constexpr float kSampleRate = 48000.0F;
// The driver waits for fade < -0.002 * MusicVolume (128 by default).
inline constexpr float kSilentTail = 0.256F;
// Channel volume = PercentMusicVolume * MusicVolume / 25500, capped at 1: with
// the default MusicVolume 128 a boost cannot exceed 255/128 of the normal level.
inline constexpr float kMaximumBoost = 255.0F / 128.0F;

// Volume lost per second; 0 switches at once.
[[nodiscard]] constexpr float FadeRate(MusicTransition t) {
    return t == MusicTransition::fade ? 1.0F : t == MusicTransition::fast_fade ? 3.0F :
        t == MusicTransition::slow_fade ? 0.2F : 0.0F;
}

class Pump {
public:
    // Game thread. A silence request (kNoSong) fades out and stays silent.
    void Request(unsigned song, bool loop, MusicTransition transition) {
        const auto serial = (requested_.load(std::memory_order_relaxed) >> 32U) + 1U;
        requested_.store((serial << 32U) | (song == kNoSong ? kSongMask : song & kSongMask) |
            (loop ? kLoopBit : 0U) | (static_cast<std::uint64_t>(transition) << kTransitionShift),
            std::memory_order_release);
    }
    // True once the song of the latest request ended (or cannot play).
    [[nodiscard]] bool Finished() const {
        return finished_.load(std::memory_order_acquire) == (requested_.load(std::memory_order_acquire) >> 32U);
    }
    [[nodiscard]] unsigned Song() const { return heard_.load(std::memory_order_relaxed); }

    // Before the stream starts: forget the playing song but keep the request.
    void Reset() { song_ = kNoSong; cursor_ = 0; fade_ = 1; applied_ = 0; pending_ = false; heard_.store(kNoSong); }

    // Render thread, one stereo frame. Returns false when nothing plays.
    bool Frame(const std::vector<std::vector<std::int16_t>>& songs, float& left, float& right) {
        const auto word = requested_.load(std::memory_order_acquire);
        if ((word >> 32U) != applied_) {
            applied_ = word >> 32U;
            next_ = (word & kSongMask) == kSongMask ? kNoSong : static_cast<unsigned>(word & kSongMask);
            next_loop_ = (word & kLoopBit) != 0;
            next_serial_ = applied_;
            const auto transition = static_cast<MusicTransition>((word >> kTransitionShift) & 7U);
            if (transition != MusicTransition::none) { rate_ = FadeRate(transition); pending_ = true; }
        }
        if (pending_) {
            if (song_ != kNoSong && rate_ > 0) {
                fade_ -= rate_ / kSampleRate;
                if (fade_ < -kSilentTail * rate_) Commit(songs);
            } else Commit(songs);
        }
        if (song_ == kNoSong) return false;
        const auto& pcm = songs[song_];
        if (cursor_ + 1 >= pcm.size()) {
            if (loop_) cursor_ = 0;
            else { End(); return false; }
        }
        const float gain = std::max(fade_, 0.0F);
        left = static_cast<float>(pcm[cursor_]) * gain;
        right = static_cast<float>(pcm[cursor_ + 1]) * gain;
        cursor_ += 2;
        return true;
    }

private:
    static constexpr std::uint64_t kSongMask = 0xFFFFU, kLoopBit = 1U << 16U;
    static constexpr unsigned kTransitionShift = 17U;
    void Commit(const std::vector<std::vector<std::int16_t>>& songs) {
        pending_ = false;
        fade_ = 1;
        loop_ = next_loop_;
        serial_ = next_serial_;
        if (song_ != next_) { song_ = next_; cursor_ = 0; }
        if (song_ != kNoSong && (song_ >= songs.size() || songs[song_].size() < 2)) song_ = kNoSong;
        heard_.store(song_, std::memory_order_relaxed);
        if (song_ == kNoSong) finished_.store(serial_, std::memory_order_release);
    }
    void End() {
        song_ = kNoSong;
        cursor_ = 0;
        heard_.store(kNoSong, std::memory_order_relaxed);
        finished_.store(serial_, std::memory_order_release);
    }
    std::atomic<std::uint64_t> requested_{0}, finished_{~std::uint64_t{0}};
    std::atomic<unsigned> heard_{kNoSong};
    // render thread
    std::uint64_t applied_{0}, serial_{0}, next_serial_{0};
    unsigned song_{kNoSong}, next_{kNoSong};
    std::size_t cursor_{0};
    float fade_{1}, rate_{0};
    bool loop_{true}, next_loop_{true}, pending_{false};
};

}  // namespace hpvr::quest::music
