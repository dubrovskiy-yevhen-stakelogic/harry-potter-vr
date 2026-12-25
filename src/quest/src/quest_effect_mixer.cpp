#include "hpvr/quest_effect_mixer.h"

#include <algorithm>
#include <cmath>

namespace hpvr::quest::effect_mix {
namespace {

static_assert((kRequestCapacity & (kRequestCapacity - 1)) == 0, "ring capacity must be a power of two");
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::atomic<float>::is_always_lock_free);

// Positional gain changes glide over about 10 ms so a walking listener never
// produces zipper noise.
constexpr float kGainSmoothing = 1.0F / 480.0F;

float Clamp01(float value) noexcept {
    return std::isfinite(value) ? std::clamp(value, 0.0F, 1.0F) : 0.0F;
}

bool SameClip(const EffectRequest& a, const EffectRequest& b) noexcept {
    return a.bank == b.bank && a.clip == b.clip;
}

bool SameSource(const EffectRequest& a, const EffectRequest& b) noexcept { return a.source == b.source; }

// Merging and folding keep one voice at one pitch, so requests at a
// different PlaySound pitch are separate instances (the per-clip cap still
// counts them). Everything else plays at pitch 1.
bool Mergeable(const EffectRequest& a, const EffectRequest& b) noexcept { return SameClip(a, b) && a.pitch == b.pitch; }

// Galaxy: a non-None slot on a real actor is one channel per (actor, slot).
bool SameChannel(const EffectRequest& a, const EffectRequest& b) noexcept {
    return b.slot != Slot::none && b.source >= 0 && a.source == b.source && a.slot == b.slot;
}

bool StartsWith(std::string_view text, std::string_view prefix) noexcept {
    if (text.size() < prefix.size()) return false;
    for (std::size_t i = 0; i < prefix.size(); ++i) {
        const auto a = static_cast<char>(text[i] >= 'A' && text[i] <= 'Z' ? text[i] - 'A' + 'a' : text[i]);
        if (a != prefix[i]) return false;
    }
    return true;
}
bool Contains(std::string_view text, std::string_view needle) noexcept {
    for (std::size_t i = 0; i + needle.size() <= text.size(); ++i)
        if (StartsWith(text.substr(i), needle)) return true;
    return false;
}

}  // namespace

Priority ClassifyEffectName(std::string_view name) noexcept {
    // Interface feedback the player must hear.
    for (const auto prefix : {"save_game", "pickup_star", "pickup_wizardcard", "wizardcard", "q_whistle", "scroll", "pickup"})
        if (StartsWith(name, prefix)) return Priority::interface;
    // Creatures.
    for (const auto prefix : {"snail_", "doxy_", "vt_", "spiky_bush", "gnome", "troll", "spider", "fluffy", "peeves",
                              "imp_", "bat_", "rat_", "venomous"})
        if (StartsWith(name, prefix)) return Priority::creature;
    // World ambience one-shots.
    for (const auto prefix : {"spawn_flash", "bushes_rustle", "amb_", "owl_hoot"})
        if (StartsWith(name, prefix)) return Priority::ambient;
    // Movers: doors, gates, shutters, bookcases, pillars, statues.
    for (const auto needle : {"door", "dor_", "gate", "hinge", "bookcase", "pillar", "shutter", "latch", "knight_wobble", "lever"})
        if (Contains(name, needle)) return Priority::mover;
    return Priority::gameplay;
}

float RadiusGain(float distance_m, float radius_m, float volume) noexcept {
    if (!std::isfinite(distance_m) || !std::isfinite(radius_m) || radius_m <= 0 || !std::isfinite(volume)) return 0;
    return std::clamp(volume * (1.0F - distance_m / radius_m), 0.0F, 1.0F);
}

std::span<const std::int16_t> ClipBanks::Clip(std::uint32_t bank, std::uint32_t clip) const noexcept {
    if (bank >= kBankCount || banks[bank] == nullptr || clip >= banks[bank]->size()) return {};
    const auto& samples = (*banks[bank])[clip];
    return {samples.data(), samples.size()};
}

bool EffectMixer::Submit(const EffectRequest& original) noexcept {
    auto request = original;  // pitch clamp
    if (std::isfinite(request.pitch)) request.pitch = std::clamp(request.pitch, .25F, 4.0F);
    // A stop needs a channel, not a clip.
    if (request.stop && (request.source < 0 || request.slot == Slot::none)) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    if (!request.stop && (request.bank >= kBankCount || !std::isfinite(request.gain) || request.gain <= 0 ||
        !std::isfinite(request.scale) || request.scale <= 0 || !std::isfinite(request.pitch))) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    if (!request.stop && request.positional && (!std::isfinite(request.radius_m) || request.radius_m <= 0 ||
        !std::isfinite(request.position[0]) || !std::isfinite(request.position[1]) || !std::isfinite(request.position[2]))) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    const auto head = head_.load(std::memory_order_relaxed);
    const auto tail = tail_.load(std::memory_order_acquire);
    if (head - tail >= kRequestCapacity) {
        overflowed_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    ring_[head & (kRequestCapacity - 1)] = request;
    head_.store(head + 1, std::memory_order_release);
    return true;
}

void EffectMixer::SetListener(const std::array<float, 3>& listener) noexcept {
    for (std::size_t axis = 0; axis < 3; ++axis)
        if (std::isfinite(listener[axis])) listener_[axis].store(listener[axis], std::memory_order_relaxed);
}

void EffectMixer::Clear() noexcept {
    // Producer side: head_ is ours, so this is exactly the requests submitted
    // so far. The release on clear_requested_ publishes clear_head_.
    clear_head_.store(head_.load(std::memory_order_relaxed), std::memory_order_relaxed);
    clear_requested_.fetch_add(1, std::memory_order_release);
}

MixerStats EffectMixer::Stats() const noexcept {
    return {started_.load(std::memory_order_relaxed), merged_.load(std::memory_order_relaxed),
            stolen_.load(std::memory_order_relaxed), dropped_.load(std::memory_order_relaxed),
            overflowed_.load(std::memory_order_relaxed)};
}

void EffectMixer::Reset() noexcept {
    voices_ = {};
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
    clear_seen_ = clear_requested_.load(std::memory_order_relaxed);
    clear_head_.store(0, std::memory_order_relaxed);
    serial_ = 0;
    active_.store(0, std::memory_order_release);
}

float EffectMixer::TargetGain(const EffectRequest& request) const noexcept {
    if (!request.positional) return Clamp01(request.gain) * request.scale;
    const float dx = request.position[0] - block_listener_[0];
    const float dy = request.position[1] - block_listener_[1];
    const float dz = request.position[2] - block_listener_[2];
    return RadiusGain(std::sqrt(dx * dx + dy * dy + dz * dz), request.radius_m, request.gain) * request.scale;
}

float EffectMixer::VoiceTarget(const Voice& voice) const noexcept {
    // Folded cross-actor cues sum, capped at the clip's full (post-scale) level.
    const float base = TargetGain(voice.request);
    return voice.boost > 1 ? std::min(base * voice.boost, voice.request.scale) : base;
}

void EffectMixer::Replace(Voice& voice, const EffectRequest& request) noexcept {
    voice.stealing = true;
    voice.has_next = true;
    voice.next = request;
    voice.fade = kStealFadeSamples;
    stolen_.fetch_add(1, std::memory_order_relaxed);
}

void EffectMixer::Fold(Voice& voice, const EffectRequest& request, float gain) noexcept {
    const float base = TargetGain(voice.request);
    if (base > kSilentGain) voice.boost += gain / base;
    voice.request.priority = std::max(voice.request.priority, request.priority);
    voice.target = VoiceTarget(voice);
    voice.current = std::max(voice.current, voice.target);
    merged_.fetch_add(1, std::memory_order_relaxed);
}

void EffectMixer::Start(Voice& voice, const EffectRequest& request, float gain) noexcept {
    voice.active = true;
    voice.request = request;
    voice.position = 0;
    voice.fraction = 0;
    voice.serial = ++serial_;
    voice.target = gain;
    voice.current = gain;  // transients start at full level; only changes glide
    voice.boost = 1;
    voice.stealing = false;
    voice.has_next = false;
    voice.fade = 0;
    started_.fetch_add(1, std::memory_order_relaxed);
}

void EffectMixer::Allocate(const EffectRequest& request, const ClipBanks& banks) noexcept {
    if (request.stop) {  // StopSound(Slot): fade the channel out, drop its queued replacement
        for (auto& voice : voices_) {
            if (!voice.active) continue;
            if (voice.stealing && voice.has_next && SameChannel(voice.next, request)) voice.has_next = false;
            else if (!voice.stealing && SameChannel(voice.request, request)) {
                voice.stealing = true;
                voice.has_next = false;
                voice.fade = kStealFadeSamples;
            }
        }
        return;
    }
    if (banks.Clip(request.bank, request.clip).empty()) { dropped_.fetch_add(1, std::memory_order_relaxed); return; }
    const float gain = TargetGain(request);
    if (gain <= kSilentGain) { dropped_.fetch_add(1, std::memory_order_relaxed); return; }

    // 0. Sound slot (Galaxy): the same actor on the same non-None slot
    //    replaces its playing sound, whatever the clip or priority.
    if (request.slot != Slot::none && request.source >= 0) {
        for (auto& voice : voices_) {
            if (!voice.active) continue;
            if (voice.stealing && voice.has_next && SameChannel(voice.next, request)) {
                voice.next = request;
                stolen_.fetch_add(1, std::memory_order_relaxed);
                return;
            }
            if (!voice.stealing && SameChannel(voice.request, request)) { Replace(voice, request); return; }
        }
    }

    // 1. The same actor (or two anonymous callers) restarting the same clip
    //    inside the merge window: one voice, the louder request and the
    //    higher priority.
    Voice* fold = nullptr;  // in-window instance of this clip from another actor
    for (auto& voice : voices_) {
        if (!voice.active) continue;
        if (voice.stealing && voice.has_next && Mergeable(voice.next, request) && SameSource(voice.next, request)) {
            if (gain > TargetGain(voice.next)) { const auto priority = std::max(voice.next.priority, request.priority); voice.next = request; voice.next.priority = priority; }
            else voice.next.priority = std::max(voice.next.priority, request.priority);
            merged_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (voice.stealing || !Mergeable(voice.request, request) || voice.position >= kMergeWindowSamples) continue;
        if (!SameSource(voice.request, request)) {
            if (!fold || voice.boost < fold->boost) fold = &voice;
            continue;
        }
        const auto priority = std::max(voice.request.priority, request.priority);
        if (gain > voice.target) { const float boost = voice.boost; voice.request = request; voice.boost = boost; voice.target = VoiceTarget(voice); voice.current = std::max(voice.current, voice.target); }
        voice.request.priority = priority;
        merged_.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    // 2. Per-clip instance cap: a fourth snail slither replaces the oldest one
    //    instead of crowding out other sounds. A burst from other actors inside
    //    the merge window (spawn_flash) folds into an instance instead, with
    //    the gains summed, so it keeps its loudness.
    std::size_t instances = 0;
    Voice* oldest_instance = nullptr;
    for (auto& voice : voices_) {
        if (!voice.active || voice.stealing || !SameClip(voice.request, request)) continue;
        ++instances;
        if (!oldest_instance || voice.serial < oldest_instance->serial) oldest_instance = &voice;
    }
    if (instances >= kMaxInstancesPerClip && fold) { Fold(*fold, request, gain); return; }
    if (instances >= kMaxInstancesPerClip && oldest_instance) { Replace(*oldest_instance, request); return; }

    // 3. A free voice.
    for (auto& voice : voices_)
        if (!voice.active) { Start(voice, request, gain); return; }

    // 4. Steal: lowest priority, then quietest, then oldest.
    Voice* victim = nullptr;
    for (auto& voice : voices_) {
        if (voice.stealing) continue;
        if (!victim) { victim = &voice; continue; }
        if (voice.request.priority != victim->request.priority) {
            if (voice.request.priority < victim->request.priority) victim = &voice;
            continue;
        }
        if (voice.current != victim->current) {
            if (voice.current < victim->current) victim = &voice;
            continue;
        }
        if (voice.serial < victim->serial) victim = &voice;
    }
    if (!victim || victim->request.priority > request.priority ||
        (victim->request.priority == request.priority && victim->current > gain)) {
        if (fold) { Fold(*fold, request, gain); return; }  // heard inside the burst rather than lost
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    Replace(*victim, request);
}

void EffectMixer::PublishActive() noexcept {
    std::size_t count = 0;
    for (const auto& voice : voices_) count += voice.active ? 1U : 0U;
    active_.store(count, std::memory_order_release);
}

void EffectMixer::BeginBlock(const ClipBanks& banks) noexcept {
    for (std::size_t axis = 0; axis < 3; ++axis) block_listener_[axis] = listener_[axis].load(std::memory_order_relaxed);
    const auto clear = clear_requested_.load(std::memory_order_acquire);
    const auto head = head_.load(std::memory_order_acquire);
    auto tail = tail_.load(std::memory_order_relaxed);
    if (clear != clear_seen_) {
        clear_seen_ = clear;
        for (auto& voice : voices_) voice = Voice{};
        // Requests queued before the clear are stale; later ones still play.
        const auto cut = clear_head_.load(std::memory_order_relaxed);
        // A newer Clear() racing this block may publish a cut past `head`.
        if (static_cast<std::int32_t>(cut - tail) > 0) tail = static_cast<std::int32_t>(head - cut) >= 0 ? cut : head;
    }
    for (; tail != head; ++tail) Allocate(ring_[tail & (kRequestCapacity - 1)], banks);
    tail_.store(tail, std::memory_order_release);
    for (auto& voice : voices_) if (voice.active && voice.request.positional) voice.target = VoiceTarget(voice);
    PublishActive();
}

float EffectMixer::NextSample(const ClipBanks& banks) noexcept {
    float mixed = 0;
    for (auto& voice : voices_) {
        if (!voice.active) continue;
        const auto samples = banks.Clip(voice.request.bank, voice.request.clip);
        const bool ended = voice.position >= samples.size();
        if (voice.stealing && (ended || voice.fade == 0)) {
            const auto next = voice.next;
            const float gain = voice.has_next ? TargetGain(next) : 0.0F;
            if (voice.has_next && gain > kSilentGain && !banks.Clip(next.bank, next.clip).empty()) Start(voice, next, gain);
            else { voice = Voice{}; continue; }
            continue;  // the new clip starts on the next sample, after the fade
        }
        if (ended) { voice = Voice{}; continue; }
        voice.current += (voice.target - voice.current) * kGainSmoothing;
        float gain = voice.current;
        if (voice.stealing) {
            gain *= static_cast<float>(voice.fade) / static_cast<float>(kStealFadeSamples);
            --voice.fade;
        }
        const auto at = static_cast<std::size_t>(voice.position);
        if (voice.request.pitch == 1.0F) {
            mixed += static_cast<float>(samples[at]) * gain;
            ++voice.position;
        } else {  // pitched: linear interpolation between neighbours
            const float next = at + 1 < samples.size() ? static_cast<float>(samples[at + 1]) : 0.0F;
            mixed += (static_cast<float>(samples[at]) + (next - static_cast<float>(samples[at])) * voice.fraction) * gain;
            voice.fraction += voice.request.pitch;
            const auto whole = static_cast<std::uint64_t>(voice.fraction);
            voice.position += whole;
            voice.fraction -= static_cast<float>(whole);
        }
        if (voice.position >= samples.size() && !voice.stealing) voice = Voice{};
    }
    return mixed;
}

VoiceView EffectMixer::Inspect(std::size_t index) const noexcept {
    if (index >= voices_.size()) return {};
    const auto& voice = voices_[index];
    return {voice.active, voice.request.bank, voice.request.clip, voice.request.priority,
            voice.current, voice.position, voice.stealing, voice.request.source, voice.request.slot, voice.boost};
}

}  // namespace hpvr::quest::effect_mix
