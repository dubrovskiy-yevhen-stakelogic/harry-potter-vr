#pragma once

// Pooled multi-voice effect mixer for QuestAudio.
//
// One shared pool for every world effect, with
//   - priorities (a pickup or save chime never loses to a door creak),
//   - distance attenuation recomputed every block from the listener position,
//   - voice stealing with a short fade-out instead of a hard cut,
//   - UE1 sound slots: a cue on the same (actor, non-None slot) replaces the
//     playing one (Peeves' SLOT_Talk lines cut each other, as in retail),
//   - same-clip merging: a re-trigger by the same actor inside 30 ms joins
//     the playing voice; different actors (a shutter pair, SLOT_None) get
//     their own voices up to the per-clip instance cap, and a burst beyond the
//     cap (nine spawn_flash SpecialEvents) folds into those voices with the
//     gains summed, so the burst keeps its loudness without nine copies.
//
// Threading: one game-thread producer (Submit / SetListener / Clear) and one
// render-thread consumer (BeginBlock / NextSample). The producer writes into a
// lock-free single-producer/single-consumer ring; only the render thread owns
// voices, so stealing never races a playing cursor. Nothing here depends on
// Android: the PCVR WASAPI shim drives the same QuestAudio::Render callback,
// and the host tests drive the mixer directly.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace hpvr::quest::effect_mix {

// Higher wins. A request may steal a voice of lower priority, or of equal
// priority when that voice is currently quieter than the request.
enum class Priority : std::uint8_t {
    ambient = 0,   // SpecialEvent PlaySoundEffect / spawn_flash, bushes
    mover = 1,     // Mover Opening/Opened/Fail/Closing/Closed
    creature = 2,  // snails, doxies, tentacula, gnomes
    gameplay = 3,  // spell results, beans, owls, Incendio (legacy default)
    interface = 4, // save_game, scroll / star pickups, cue whistles
};

// UE1 ESoundSlot. SLOT_None gives every PlaySound its own channel; any other
// slot is one channel per (actor, slot): a new sound replaces the playing one
// (Galaxy PlaySound, Id = Actor*16 + Slot*2).
enum class Slot : std::uint8_t { none = 0, misc, pain, interact, ambient, talk, interface };

// Who plays the sound. actor < 0 is an anonymous caller (legacy gameplay
// one-shots): those merge by clip only.
struct EffectSource {
    std::int32_t actor{-1};
    Slot slot{Slot::none};
};

inline constexpr std::size_t kVoiceCount = 12;
inline constexpr std::size_t kRequestCapacity = 64;  // power of two
inline constexpr std::size_t kBankCount = 2;
inline constexpr std::uint32_t kGameplayBank = 0;    // QuestAudio dialogue_ clips
inline constexpr std::uint32_t kWorldBank = 1;       // authored world clips (PCM + MPEG)
inline constexpr std::uint32_t kOutputRate = 48000;
// Same clip restarted within this window merges into the playing voice.
inline constexpr std::uint32_t kMergeWindowSamples = kOutputRate * 30 / 1000;
inline constexpr std::size_t kMaxInstancesPerClip = 3;
// Fade applied to a stolen voice before the new clip starts (2.5 ms).
inline constexpr std::uint32_t kStealFadeSamples = kOutputRate / 400;
inline constexpr float kSilentGain = 0.001F;

// Default priority for a gameplay clip by its HPSounds object name, so the
// existing PlayWorldEffect(index, gain) callers need no edits.
[[nodiscard]] Priority ClassifyEffectName(std::string_view name) noexcept;

// UE1 PlaySound radius law (TransientSoundRadius): volume * (1 - d / r).
[[nodiscard]] float RadiusGain(float distance_m, float radius_m, float volume) noexcept;

struct EffectRequest {
    std::uint32_t bank{kGameplayBank};
    std::uint32_t clip{};
    float gain{1};                    // before attenuation, 0..1
    Priority priority{Priority::gameplay};
    bool positional{false};           // attenuate from position against the listener
    std::array<float, 3> position{};  // scene metres
    float radius_m{};                 // > 0 when positional
    float scale{1};                   // applied after the 0..1 clamp (bus trim)
    std::int32_t source{-1};          // actor reference, -1 for none
    Slot slot{Slot::none};
    // UE1 StopSound(Slot): fade out whatever (source, slot) plays or has queued; needs a
    // real actor and a non-None slot, ignores bank/clip/gain (Fluffy.PlayFlute stops SLOT_Talk).
    bool stop{false};
    // PlaySound Pitch: playback rate, 1 = unchanged (bit-identical
    // integer cursor). Other values step a linear-interpolated fractional
    // cursor; Submit drops non-finite values and clamps to [1/4, 4].
    float pitch{1};
};

// Read-only views of the clip banks, rebuilt by the owner when a bank changes
// (only while the render callback is not running).
struct ClipBanks {
    std::array<const std::vector<std::vector<std::int16_t>>*, kBankCount> banks{};
    [[nodiscard]] std::span<const std::int16_t> Clip(std::uint32_t bank, std::uint32_t clip) const noexcept;
};

struct VoiceView {
    bool active{false};
    std::uint32_t bank{}, clip{};
    Priority priority{Priority::ambient};
    float gain{};          // current smoothed gain
    std::uint64_t position{};
    bool stealing{false};  // fading out for a queued replacement
    std::int32_t source{-1};
    Slot slot{Slot::none};
    float boost{1};        // > 1 when other actors' cues of the same clip were folded in
};

struct MixerStats {
    std::uint64_t started{}, merged{}, stolen{}, dropped{}, overflowed{};
};

class EffectMixer final {
public:
    EffectMixer() = default;
    EffectMixer(const EffectMixer&) = delete;
    EffectMixer& operator=(const EffectMixer&) = delete;

    // ---- game thread -----------------------------------------------------
    // False when the request is invalid or the ring is full. Acceptance does
    // not mean it will be heard: allocation happens on the render thread.
    bool Submit(const EffectRequest& request) noexcept;
    void SetListener(const std::array<float, 3>& listener) noexcept;
    // Silences every voice at the next block (map change, restore) and drops
    // the requests submitted before this call; later submits still play.
    void Clear() noexcept;
    [[nodiscard]] std::size_t ActiveVoices() const noexcept { return active_.load(std::memory_order_acquire); }
    [[nodiscard]] MixerStats Stats() const noexcept;

    // ---- owner, only while no render thread runs -------------------------
    void Reset() noexcept;

    // ---- Render thread ---------------------------------------------------
    // Drains requests and allocates voices. Call once per output block.
    void BeginBlock(const ClipBanks& banks) noexcept;
    // One mono sample of the whole effect bus (int16 scale), advancing every
    // active voice.
    [[nodiscard]] float NextSample(const ClipBanks& banks) noexcept;
    [[nodiscard]] VoiceView Inspect(std::size_t index) const noexcept;

private:
    struct Voice {
        bool active{false};
        EffectRequest request{};
        std::uint64_t position{};
        float fraction{};           // sub-sample cursor while pitch != 1
        std::uint64_t serial{};     // start order, for oldest-first stealing
        float target{}, current{};
        float boost{1};             // summed gain of folded cross-actor requests, relative to request
        bool stealing{false};
        bool has_next{false};
        EffectRequest next{};
        std::uint32_t fade{};
    };
    [[nodiscard]] float TargetGain(const EffectRequest& request) const noexcept;
    [[nodiscard]] float VoiceTarget(const Voice& voice) const noexcept;
    void Replace(Voice& voice, const EffectRequest& request) noexcept;
    void Fold(Voice& voice, const EffectRequest& request, float gain) noexcept;
    void Allocate(const EffectRequest& request, const ClipBanks& banks) noexcept;
    void Start(Voice& voice, const EffectRequest& request, float gain) noexcept;
    void PublishActive() noexcept;

    std::array<EffectRequest, kRequestCapacity> ring_{};
    std::atomic<std::uint32_t> head_{0};   // producer
    std::atomic<std::uint32_t> tail_{0};   // consumer
    std::atomic<std::uint32_t> clear_requested_{0};
    std::atomic<std::uint32_t> clear_head_{0};  // head_ at the last Clear()
    std::uint32_t clear_seen_{0};
    std::array<std::atomic<float>, 3> listener_{};
    std::array<float, 3> block_listener_{};
    std::array<Voice, kVoiceCount> voices_{};
    std::uint64_t serial_{0};
    std::atomic<std::size_t> active_{0};
    std::atomic<std::uint64_t> started_{0}, merged_{0}, stolen_{0}, dropped_{0}, overflowed_{0};
};

}  // namespace hpvr::quest::effect_mix
