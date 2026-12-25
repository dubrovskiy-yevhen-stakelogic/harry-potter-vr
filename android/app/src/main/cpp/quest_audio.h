#pragma once

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_effect_mixer.h"
#include "hpvr/quest_music_pump.h"
#include "hpvr/quest_reverb.h"
#include "hpvr/quest_pickup_audio.h"
#include "hpvr/quest_world_audio.h"

#include <aaudio/AAudio.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace hpvr::quest {

class QuestAudio final {
public:
    QuestAudio() = default;
    ~QuestAudio();
    QuestAudio(const QuestAudio&) = delete;
    QuestAudio& operator=(const QuestAudio&) = delete;

    bool Configure(const wand::Hp1PcmSound& ambient,
                   const wand::Hp1MpegSound& wand_trace,
                   const wand::Hp1MpegSound& wand_start,
                   const wand::Hp1MpegSound& spell_cast,
                   const wand::Hp1MpegSound& incantation,
                   const wand::Hp1PcmSound& spell_hit,
                   const wand::Hp1MpegSound& basic_cast,
                   const std::vector<wand::Hp1MpegSound>& dialogue,
                   const std::filesystem::path& cache_directory);
    bool Start();
    bool ConfigureTutorialFrog(const wand::Hp1PcmSound& source);
    bool ConfigureScrollPickup(const wand::Hp1PcmSound& source);
    void PlayScrollPickup();
    bool ConfigureBeanPickup(std::size_t index);
    bool ConfigureMusic(const std::vector<wand::Hp1MpegSound>& sources,
                        const std::filesystem::path& cache);
    // loop=false plays the track once (MusicEvent bPlayOnceOnly); see MusicFinished.
    // transition: how the playing track leaves (quest_music_pump.h); ~0U is silence.
    void SelectMusic(unsigned index,bool loop=true,world_audio::MusicTransition transition=world_audio::MusicTransition::instant);
    void SetPresentationAudio(bool ambient, bool paused);
    void SetAmbientLoopGain(float gain);
    // Extra positional ambient loops (1..kMaximumAmbientLoops), set before Start().
    static constexpr std::size_t kMaximumAmbientLoops = 3;
    // Loop i uses pcm[i] when it loaded, otherwise mpeg[i] (PCM cache first).
    // Returns true when at least one loop is playable; check AmbientLoopReady.
    bool ConfigureAmbientLoops(const std::vector<wand::Hp1PcmSound>& pcm,
                               const std::vector<wand::Hp1MpegSound>& mpeg,
                               const std::filesystem::path& cache_directory);
    [[nodiscard]] bool AmbientLoopReady(std::size_t loop) const noexcept;
    void SetAmbientLoopGain(std::size_t loop, float gain);
    void StopDialogue();
    bool DialogueBusy() const { return dialogue_cursor_.load()!=kIdleCursor || under_dialogue_cursor_.load()!=kIdleCursor; }
    // PlayDialogue start count and index, so the overlay can caption the line.
    std::uint64_t DialogueStarts() const { return dialogue_starts_.load(std::memory_order_acquire); }
    std::size_t CurrentDialogue() const { return dialogue_index_.load(std::memory_order_acquire); }
    bool SpeechBusy() const { return DialogueBusy() || incantation_cursor_.load()!=kIdleCursor; }
    void Stop();
    void SetWandDrawing(bool drawing);
    void PlaySpellCast(bool speak_flipendo=true);
    // The cast whoosh plus Harry's incantation from a dialogue clip (the
    // Incendio Spells5 variants) on the incantation channel.
    [[nodiscard]] bool PlaySpellCastWithIncantation(std::size_t dialogue_index);
    void PlayBasicCast();
    void PlaySpellHit();
    // over: a second cutscene speaker starts while a line still plays; the
    // earlier line keeps sounding to its end (retail plays each on its own actor).
    [[nodiscard]] bool PlayDialogue(std::size_t index, bool over = false);
    // Gameplay clips (dialogue_ indices) go through the pooled
    // effect mixer. The two-argument form uses the clip's registered priority
    // (SetEffectPriority, default gameplay). The return value only says the
    // request was queued; the mixer may still merge or drop it.
    bool PlayWorldEffect(std::size_t index,float gain);
    bool PlayWorldEffect(std::size_t index,float gain,effect_mix::Priority priority,effect_mix::EffectSource source={});
    bool PlayWorldEffectPitched(std::size_t index,float gain,float pitch,effect_mix::EffectSource source={}); // PlaySound Pitch and source
    // Registered priority, from a known actor and UE1 sound slot (a non-None
    // slot replaces that actor's playing sound on the same slot).
    bool PlayWorldEffectFrom(std::size_t index,float gain,effect_mix::EffectSource source);
    // Positional: volume * (1 - d / radius) against SetEffectListener, kept up
    // to date while the clip plays.
    bool PlayWorldEffectAt(std::size_t index,float volume,const std::array<float,3>& position,float radius_m,
                           effect_mix::Priority priority,effect_mix::EffectSource source={},float pitch=1);
    // UE1 StopSound(Slot) on (source.actor, source.slot): fades out that channel.
    bool StopWorldEffect(effect_mix::EffectSource source);
    void SetEffectPriority(std::size_t index,effect_mix::Priority priority);
    void SetEffectListener(const std::array<float,3>& listener);
    void ClearEffects();
    [[nodiscard]] effect_mix::MixerStats EffectStats() const { return effects_.Stats(); }
    [[nodiscard]] std::size_t ActiveEffectVoices() const { return effects_.ActiveVoices(); }
    void PlayBeanPickup();
    bool ConfigureCardPickup(std::size_t index);
    void PlayCardPickup();
    bool ConfigureCardAppearance(std::size_t index);
    void PlayCardAppearance();
    [[nodiscard]] float DialogueDurationSeconds(std::size_t index) const;
    [[nodiscard]] bool DialogueFinished(std::size_t index) const;
    [[nodiscard]] std::size_t DialogueClipCount() const noexcept;
    [[nodiscard]] bool IsConfigured() const noexcept;
    [[nodiscard]] bool IsRunning() const noexcept;
    // Authored world one-shots (mover / SpecialEvent) on a
    // small voice pool, positional ambient loop voices, music boost gain.
    bool ConfigureWorldAudio(const std::vector<world_audio::WorldSoundClip>& events,
                             const std::vector<world_audio::WorldSoundClip>& loops);
    bool PlayWorldEvent(std::uint32_t clip,float gain,effect_mix::Priority priority=effect_mix::Priority::mover,
                        effect_mix::EffectSource source={});
    // Positional world clip, clamp(volume*(1-d/r))*scale.
    bool PlayWorldEventAt(std::uint32_t clip,float volume,const std::array<float,3>& position,float radius_m,
                          float scale,effect_mix::Priority priority,effect_mix::EffectSource source={});
    // pitch: Actor.SoundPitch/64, the loop's playback rate.
    void SetAmbientVoice(std::size_t voice,std::uint32_t loop,float gain,float pitch=1);
    void SetMusicGain(float gain);
    [[nodiscard]] bool MusicFinished() const;
    // The level's ZoneInfo reverbs (before Start) and the listener's zone; -1 is dry.
    void ConfigureReverb(std::vector<reverb::Preset> presets){if(!stream_)reverb_.Configure(std::move(presets));}
    void SelectReverb(int preset);

private:
    static aaudio_data_callback_result_t DataCallback(
        AAudioStream* stream,
        void* user_data,
        void* audio_data,
        std::int32_t frame_count);
    aaudio_data_callback_result_t Render(
        std::int16_t* output,
        std::int32_t frame_count);
    static std::vector<std::int16_t> ResampleMono48k(
        const wand::Hp1PcmSound& source);
    static wand::Hp1PcmSound DecodeMpeg(
        const wand::Hp1MpegSound& source);
    // Owned-data PCM cache first (name.<fnv1a>.s16), then the runtime decoder.
    // shared by dialogue and world clips, so PCVR (no runtime
    // MPEG decoder, installer-prepared cache) hears world MPEG cues too.
    static std::vector<std::int16_t> DecodeCachedMpeg(
        const wand::Hp1MpegSound& source,
        const std::filesystem::path& cache_directory);
    std::filesystem::path cache_directory_;

    static constexpr std::uint64_t kIdleCursor = ~std::uint64_t{0};
    std::vector<std::int16_t> ambient_;
    std::vector<std::int16_t> wand_trace_;
    std::vector<std::int16_t> wand_start_;
    std::vector<std::int16_t> spell_cast_;
    std::vector<std::int16_t> basic_cast_;
    std::vector<std::int16_t> incantation_;
    std::vector<std::int16_t> spell_hit_;
    std::vector<std::vector<std::int16_t>> dialogue_;
    std::vector<std::vector<std::int16_t>> music_;
    music::Pump music_pump_; // retail MTRAN_* hand-off between tracks
    std::atomic<bool> ambient_enabled_{false}, narrative_paused_{false};
    std::atomic<float> ambient_loop_gain_{1};
    std::array<std::vector<std::int16_t>, kMaximumAmbientLoops> extra_ambient_{};
    std::array<std::uint64_t, kMaximumAmbientLoops> extra_ambient_cursor_{};
    std::array<std::atomic<float>, kMaximumAmbientLoops> extra_ambient_gain_{};
    std::size_t extra_ambient_count_ = 0;
    std::uint64_t ambient_cursor_ = 0;
    std::uint64_t wand_trace_cursor_ = 0;
    std::atomic<std::uint64_t> wand_start_cursor_{kIdleCursor};
    std::atomic<std::uint64_t> spell_cast_cursor_{kIdleCursor};
    std::atomic<std::uint64_t> basic_cast_cursor_{kIdleCursor};
    std::atomic<std::uint64_t> incantation_cursor_{kIdleCursor};
    // Dialogue clip spoken on the incantation channel; max = incantation_.
    std::atomic<std::uint32_t> incantation_clip_{std::numeric_limits<std::uint32_t>::max()};
    std::atomic<std::uint64_t> spell_hit_cursor_{kIdleCursor};
    std::atomic<std::uint64_t> dialogue_cursor_{kIdleCursor};
    std::atomic<std::uint64_t> dialogue_starts_{0};
    // The line a simultaneous speaker started over.
    std::atomic<std::uint64_t> under_dialogue_cursor_{kIdleCursor};
    std::atomic<std::uint32_t> under_dialogue_index_{std::numeric_limits<std::uint32_t>::max()};
    // One pooled mixer for gameplay clips and world clips.
    [[nodiscard]] effect_mix::ClipBanks EffectBanks() const { return {{&dialogue_,&world_events_}}; }
    effect_mix::EffectMixer effects_;
    std::vector<effect_mix::Priority> effect_priorities_;
    PickupAudioCue bean_cue_;
    PickupAudioCue card_cue_;
    PickupAudioCue card_appearance_cue_;
    std::size_t card_appearance_index_=std::numeric_limits<std::size_t>::max();
    std::size_t card_sound_index_=std::numeric_limits<std::size_t>::max();
    std::size_t bean_sound_index_ = std::numeric_limits<std::size_t>::max();
    std::size_t scroll_sound_index_ = std::numeric_limits<std::size_t>::max();
    std::atomic<std::uint32_t> dialogue_index_{
        std::numeric_limits<std::uint32_t>::max()};
    std::atomic<bool> wand_drawing_{false};
    AAudioStream* stream_ = nullptr;
    // World audio state.
    struct AmbientSlot {
        std::atomic<std::uint32_t> loop{world_audio::kNoAmbientSound};
        std::atomic<float> gain{0}, pitch{1};
        std::uint32_t playing=world_audio::kNoAmbientSound; // render thread only
        float current=0;
        double cursor=0;
    };
    std::vector<std::vector<std::int16_t>> world_events_, world_loops_;
    std::array<AmbientSlot,world_audio::kAmbientVoiceCount> ambient_slots_{};
    std::atomic<float> music_gain_{1};
    reverb::Processor reverb_;
};

}  // namespace hpvr::quest
