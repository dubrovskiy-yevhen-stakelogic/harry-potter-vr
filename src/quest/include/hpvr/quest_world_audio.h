#pragma once

// Map-generic authored world audio: Mover sounds and DelayTime, plain-Mover
// AttachTag, multiple positional AmbientSound loops, MusicEvent boost and
// play-once, and SpecialEvent sounds. Everything here is portable and owns no
// audio samples; the Android runtime turns the requests into mixer calls.
//
// Semantics follow the retail Engine.u scripts (Mover, LoopMover, MusicEvent,
// SpecialEvent).

#include "hpvr/hp1_gesture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::world_audio {

// Unreal units to metres used by the scene (kMetersPerUnrealUnit).
inline constexpr float kMetersPerUnrealUnit = 0.02F;
// Engine.Actor defaults read from the owned System/Engine.u (see the owned
// test). Only used when an actor does not serialize its own value.
inline constexpr float kDefaultTransientSoundVolume = 1.0F;
inline constexpr float kDefaultTransientSoundRadiusUnreal = 1600.0F;
// UE1 ambient radius is SoundRadius * 25 unreal units.
inline constexpr float kAmbientRadiusScale = 25.0F;
// Engine.AmbientSound defaults measured from the owned Engine.u. Other actor
// classes fall back to the Engine.Actor values (32 / 128), which the owned
// class-default reader cannot decode (assumed from UE1, not measured).
inline constexpr std::uint8_t kAmbientSoundDefaultRadius = 64, kAmbientSoundDefaultVolume = 190;
inline constexpr std::uint8_t kActorDefaultSoundRadius = 32, kActorDefaultSoundVolume = 128;
// MusicEvent.PercentMusicVolume class default (owned Engine.u).
inline constexpr std::uint8_t kMusicEventDefaultPercent = 100;
// MusicEvent.Transition and .EndTransition class defaults: MTRAN_Fade (owned Engine.u).
inline constexpr std::uint8_t kMusicEventDefaultTransition = 3;
// Hub2.QuidditchCrowd (an AmbientSound) lowers SoundRadius to 24; Actor.SoundPitch 64 is the normal rate.
inline constexpr std::uint8_t kQuidditchCrowdDefaultRadius = 24, kDefaultSoundPitch = 64;

// One authored Engine.Sound reference, e.g. HPSounds.Hub2_sfx.bushes_rustle.
struct SoundRef {
    std::vector<std::string> path;
    [[nodiscard]] bool empty() const { return path.empty(); }
    [[nodiscard]] std::string name() const { return path.empty() ? std::string{} : path.back(); }
    // Case-folded object name; GameplayDialogueIndex matches by object name.
    [[nodiscard]] std::string key() const;
};
// Owned package file that holds the sound, relative to the game root:
// HPSounds -> system/HPSounds.u, anything else -> Sounds/<package>.uax.
[[nodiscard]] std::string SoundPackageFile(const SoundRef& sound);

// Effective ambient SoundRadius / SoundVolume of an actor (serialized value
// or its class default). Radius in metres, volume in [0,1].
[[nodiscard]] float AmbientRadiusMeters(const wand::Hp1ActorVisual& actor);
[[nodiscard]] float AmbientVolume(const wand::Hp1ActorVisual& actor);

// One decoded-on-demand owned sound for the runtime event bank. Exactly one
// of pcm / mpeg is ok; retail HPSounds mixes both formats.
struct WorldSoundClip {
    std::string key;  // SoundRef::key()
    wand::Hp1PcmSound pcm;
    wand::Hp1MpegSound mpeg;
    [[nodiscard]] bool ok() const {
        return pcm.status == wand::Hp1ProfileStatus::ok || mpeg.status == wand::Hp1ProfileStatus::ok;
    }
};
// Loads every sound from the player's own install; missing ones are skipped (reported through
// *missing when given). Never writes anything.
[[nodiscard]] std::vector<WorldSoundClip> LoadWorldSoundClips(const std::filesystem::path& root,
    const std::vector<SoundRef>& sounds, std::vector<std::string>* missing = nullptr);

// ---------------------------------------------------------------- Movers ---

// fail: Mover.FailSound, played by FinishedOpening instead of OpenedSound
// when the last segment did not translate (Location == OldPos).
enum class MoverCue : std::uint8_t { opening, opened, closing, closed, fail };

struct MoverAudioSpec {
    std::int32_t actor_reference{};
    std::string class_name, initial_state, tag, attach_tag;
    SoundRef opening, opened, closing, closed, fail, move_ambient;
    float delay_seconds{};
    float transient_volume{kDefaultTransientSoundVolume};
    float transient_radius_m{kDefaultTransientSoundRadiusUnreal * kMetersPerUnrealUnit};
    float ambient_volume{1};     // SoundVolume / 255
    float ambient_radius_m{};    // SoundRadius * 25 uu
    bool looping{};              // Engine.LoopMover: every key is an open step.
    [[nodiscard]] const SoundRef& Sound(MoverCue cue) const;
    [[nodiscard]] bool HasSound() const;
};

// Engine.Mover and its Engine subclasses: "engine.<name>mover" optionally
// followed by digits (GridMover2).
[[nodiscard]] bool IsMoverClass(std::string_view folded_class);
// Every Engine.*Mover in census order (including movers without sounds, so
// DelayTime and AttachTag are always available).
[[nodiscard]] std::vector<MoverAudioSpec> LoadMoverAudio(const wand::Hp1ActorVisualCensus& census);

// Mover.BeginPlay: every actor whose Tag equals a mover's AttachTag is based
// on that mover, regardless of distance. Child movers attach only when
// bSlave. The last mover to run BeginPlay (census order) wins. Result maps
// child actor reference -> parent mover reference.
[[nodiscard]] std::map<std::int32_t, std::int32_t> ResolveMoverAttachments(
    const wand::Hp1ActorVisualCensus& census);

// Observed mover state after one runtime step.
struct MoverSnapshot {
    bool moving{};
    int direction{1};          // +1 opening, -1 closing
    bool finished{};           // the whole key chain ended during this step
    int finished_direction{1}; // direction of the move that finished
    std::uint32_t arrivals{};  // key arrivals during this step (loop movers)
    // Bit i: arrival i of this step ended a segment that did not translate
    // (retail FinishedOpening compares Location with OldPos, which
    // InterpolateTo sets at the start of every segment). A finished opening
    // uses the bit of its last arrival. Rotation-only and blocked moves set it
    // and play FailSound instead of OpenedSound.
    std::uint32_t still_mask{};
};
struct MoverCueRequest {
    std::int32_t mover{};
    MoverCue cue{};
    std::string sound; // object name, empty when the mover authored none
    float volume{1}, radius_m{32};
};

// Diffs mover motion state into authored one-shot cues and the MoveAmbient
// loop flag. The first observation of a mover (and the first after Reset, e.g.
// after a checkpoint restore) only records state, so loading never replays.
class MoverAudioTracker {
public:
    void Load(std::vector<MoverAudioSpec> specs);
    void Reset();
    std::vector<MoverCueRequest> Observe(std::int32_t mover, const MoverSnapshot& snapshot);
    [[nodiscard]] bool AmbientActive(std::int32_t mover) const;
    [[nodiscard]] const MoverAudioSpec* Find(std::int32_t mover) const;
    [[nodiscard]] const std::vector<MoverAudioSpec>& specs() const { return specs_; }

private:
    struct Track { bool known{}, moving{}; int direction{1}; };
    void Push(std::vector<MoverCueRequest>& out, const MoverAudioSpec& spec, MoverCue cue) const;
    std::vector<MoverAudioSpec> specs_;
    std::map<std::int32_t, std::size_t> index_;
    std::map<std::int32_t, Track> tracks_;
};

// Mover DelayTime: in TriggerOpenTimed/Toggle/Control/Pound and the bump
// states, the mover sleeps DelayTime before DoOpen (never before a close).
// The runtime asks Defer() before starting a mover; a deferred trigger comes
// back from TakeDue() and the next Defer() for it passes straight through.
// How the mover's InitialState treats a trigger that arrives during the
// DelayTime sleep (retail Mover.uc).
enum class MoverTriggerMode : std::uint8_t {
    other,    // TriggerOpenTimed (Disable('Trigger')), bump/stand states: dropped
    toggle,   // TriggerToggle: re-enters Open, the sleep restarts
    control,  // TriggerControl / TriggerPound: Trigger restarts the sleep,
              // UnTrigger goes to Close, which cancels the sleep
};
[[nodiscard]] MoverTriggerMode TriggerModeForState(std::string_view folded_initial_state);
struct DelayedMoverTrigger {
    std::int32_t mover{};
    bool enabled{true};
};
class MoverDelayQueue {
public:
    void SetDelay(std::int32_t mover, float seconds);
    void Load(const std::vector<MoverAudioSpec>& specs);
    [[nodiscard]] float Delay(std::int32_t mover) const;
    // would_open: the trigger would start an opening move.
    // Returns true when the caller must drop this trigger for now. For
    // control movers an UnTrigger during the sleep cancels it and returns
    // false, so the close runs at once.
    bool Defer(std::int32_t mover, bool enabled, bool would_open, MoverTriggerMode mode);
    void Advance(float seconds);
    [[nodiscard]] std::vector<DelayedMoverTrigger> TakeDue();
    [[nodiscard]] bool Pending(std::int32_t mover) const;
    [[nodiscard]] bool empty() const { return pending_.empty() && due_.empty(); }
    void Clear();

private:
    struct Waiting { std::int32_t mover{}; bool enabled{true}; float remaining{}; std::uint64_t order{}; };
    std::map<std::int32_t, float> delays_;
    std::vector<Waiting> pending_;
    std::vector<DelayedMoverTrigger> due_;
    std::map<std::int32_t, unsigned> bypass_;
    std::uint64_t order_{};
};

// ---------------------------------------------------------------- Ambient ---

inline constexpr std::size_t kAmbientVoiceCount = 8;  // 6 + the broom pair
inline constexpr std::uint32_t kNoAmbientSound = std::numeric_limits<std::uint32_t>::max();

struct AmbientEmitter {
    std::int32_t actor_reference{};
    std::uint32_t sound{kNoAmbientSound}; // index into the runtime loop bank
    std::array<float, 3> position{};      // scene metres
    float radius_m{};
    float volume{1};
    bool enabled{true};
    float pitch{1};                       // SoundPitch / 64
    bool live{};                          // own voice, pitch may change while it plays
};
struct AmbientVoice {
    std::uint32_t sound{kNoAmbientSound};
    float gain{};
    float pitch{1};
    std::int32_t actor{};                 // the live emitter that owns this voice, else 0
};
using AmbientVoices = std::array<AmbientVoice, kAmbientVoiceCount>;

// Same law the single-loop path used: volume * (1 - d / r)^2.
[[nodiscard]] float AmbientGain(float distance_m, float radius_m, float volume);
// One-shot (PlaySound) attenuation: volume * (1 - d / r), clamped to [0,1].
[[nodiscard]] float TransientGain(float distance_m, float radius_m, float volume);
// Actor.SoundPitch as a playback rate (64 = 1).
[[nodiscard]] float AmbientPitch(const wand::Hp1ActorVisual& actor);
// Emitters sharing a loop and its pitch are merged (1 - prod(1 - g)), never summed in
// phase. The loudest sounds get voices; a sound keeps its voice while it is
// audible, and a voice changes sound only after it has been faded to zero.
[[nodiscard]] AmbientVoices MixAmbientVoices(const std::vector<AmbientEmitter>& emitters,
    const std::array<float, 3>& listener, const AmbientVoices& previous);

// Positional loops authored as Actor.AmbientSound (AmbientSound, ParticleFX,
// any other non-mover actor). Imports resolve through the map's own link
// table, so the loop can be loaded with LoadWorldSoundClips.
struct AmbientSource {
    std::int32_t actor_reference{};
    SoundRef sound;
    std::array<float, 3> location_unreal{};
    float radius_m{}, volume{1};
    float pitch{1};
    bool moving{};  // a pawn (QuidPlayer broom): its owner moves the emitter
};
[[nodiscard]] std::vector<AmbientSource> CollectAmbientSources(const wand::Hp1ActorVisualCensus& census,
    const wand::Hp1PackageLinkTable& map_links);

// Class -> PostBeginPlay PlaySound(loop,,Volume,,Radius). Volume above 1 plays at full gain. The
// PCVR world-audio plan (WorldAudioMpegClips) caches the same loops the runtime banks.
struct ActorLoopSound { std::string_view class_name; std::array<std::string_view,3> sound; float radius_unreal,volume; };
inline constexpr std::array<ActorLoopSound,1> kActorLoopSounds{{
    {"hog2.doxie1",{"HPSounds","critters2_sfx","doxy_wing_loop"},2000.F,1.F}}};  // Doxie1.PostBeginPlay: 3.2, 2000
// The table entry for a placed actor's class (case-folded match), or nullptr.
[[nodiscard]] inline const ActorLoopSound* FindActorLoopSound(std::string_view qualified_class_name){
    for(const auto& entry:kActorLoopSounds){
        if(entry.class_name.size()!=qualified_class_name.size())continue;
        bool same=true;
        for(std::size_t i=0;i<entry.class_name.size()&&same;++i){
            char c=qualified_class_name[i];if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');same=c==entry.class_name[i];
        }
        if(same)return &entry;
    }
    return nullptr;
}
// Loops started from code that the runtimes drive through live emitters:
// BroomHarry.UpdateBroomSound (Flying_Broom_Loop and the broomlp_nl3 turn hiss) on every
// broom map, QuidditchPawn.Pursue's PursuitSound (bludger_loop) where pawns pursue.
[[nodiscard]] std::vector<SoundRef> RuntimeLoopSounds(unsigned map_id);
// One-shots a runtime plays by name (PCM or MPEG), added to the world event bank.
[[nodiscard]] std::vector<SoundRef> RuntimeEffectSounds(unsigned map_id);
struct BroomSound { float volume{}, pitch{1.5F}, turn_volume{}; };
// Speeds in UU/s; climb = |broom pitch| in Unreal rotation units (8192 = 45 degrees). VR has
// no broom roll, so that half of retail's turn factor stays 0.
[[nodiscard]] BroomSound UpdateBroomSound(float speed, float normal, float boost, float climb_units);
[[nodiscard]] inline SoundRef ActorLoopSoundRef(const ActorLoopSound& entry){
    SoundRef r;for(const auto part:entry.sound)r.path.emplace_back(part);return r;
}

// --------------------------------------------------------------- Music ---

// Engine.Actor EMusicTransition order.
enum class MusicTransition : std::uint8_t { none, instant, segue, fade, fast_fade, slow_fade };

struct MusicEventSpec {
    std::int32_t actor_reference{};
    std::string tag, song;          // song: object name, empty -> LevelSong()
    bool silence{}, once_only{}, do_boost{}, play_once_only{};
    float boost_percent{};          // PercentMusicVolume (byte, 0..255)
    float boost_seconds{};
    MusicTransition end_transition{MusicTransition::none};
    MusicTransition transition{MusicTransition::fade};  // how the playing song leaves
    std::string done_event;         // TriggerToSendWhenDone
};
[[nodiscard]] std::vector<MusicEventSpec> LoadMusicEvents(const wand::Hp1ActorVisualCensus& census);
// MusicEvent.BeginPlay fallback: the map's own LevelInfo.Song object name, or
// empty when the LevelInfo authors none or sets bDisableDefaultSong.
[[nodiscard]] std::string LevelSong(const wand::Hp1ActorVisualCensus& census);

struct MusicCommand {
    std::int32_t event{};
    bool silence{};
    bool loop{true};
    MusicTransition transition{MusicTransition::fade};
};

// PlayerPawn.currentMusicEvent / PercentMusicVolume model.
class MusicDirector {
public:
    MusicDirector() = default;
    explicit MusicDirector(float base_percent) : percent_(base_percent), previous_percent_(base_percent) {}
    void Load(std::vector<MusicEventSpec> specs);
    [[nodiscard]] const MusicEventSpec* Find(std::int32_t event) const;
    [[nodiscard]] std::size_t size() const { return specs_.size(); }
    // nullopt: unknown event, or a bOnceOnly event that already fired.
    std::optional<MusicCommand> Trigger(std::int32_t event);
    // Returns TriggerToSendWhenDone once the non-looping song finished.
    std::string Advance(float seconds, bool song_finished);
    // Percent of the player's music volume; above 100 is a boost.
    [[nodiscard]] float percent() const { return percent_; }
    [[nodiscard]] float gain() const;
    [[nodiscard]] bool Spent(std::int32_t event) const;
    void MarkSpent(std::int32_t event);
    // Forget every bOnceOnly mark (before re-marking from a restored save).
    void ClearSpent() { spent_.clear(); }
    // The current event has no song to play: a play-once wait completes on
    // the next Advance instead of waiting for the mixer.
    void SongFinished() { song_done_ = true; }
    [[nodiscard]] bool Boosting() const { return state_ == State::boost; }
    [[nodiscard]] bool Waiting() const { return state_ == State::wait; }
    void ResetTransient();

private:
    enum class State : std::uint8_t { idle, boost, wait };
    void Settle(bool boost_done);
    std::vector<MusicEventSpec> specs_;
    std::map<std::int32_t, std::size_t> index_;
    std::vector<std::int32_t> spent_;
    State state_{State::idle};
    std::int32_t current_{};
    float percent_{100}, previous_percent_{100}, elapsed_{}, fade_{1};
    bool song_done_{};
};

// -------------------------------------------------------- SpecialEvent ---

struct SpecialEventSpec {
    std::int32_t actor_reference{};
    std::string state;     // folded InitialState
    SoundRef sound;
    std::array<float, 3> location_unreal{};
    float volume{kDefaultTransientSoundVolume};
    float radius_m{kDefaultTransientSoundRadiusUnreal * kMetersPerUnrealUnit};
    [[nodiscard]] bool PlaysSound() const;
    // PlaySoundEffect is a positional Actor.PlaySound; PlayersPlaySoundEffect
    // is ClientPlaySound on every player (heard at full volume).
    [[nodiscard]] bool Positional() const;
};
[[nodiscard]] std::vector<SpecialEventSpec> LoadSpecialEvents(const wand::Hp1ActorVisualCensus& census);

// HPBase.WarnTrigger: a pickup.int popup, by contact or by event.
struct WarnTriggerSpec {
    std::int32_t actor_reference{};
    std::string message;              // folded WarningMessage key (ingame_help_NN)
    float seconds{};                  // `durration`
    bool once{};                      // bTriggerOnceOnly: disable('Touch') only
    bool touchable{true};             // bCollideActors
    std::array<float, 3> location_unreal{};
    float radius_unreal{40}, height_unreal{40};
};
[[nodiscard]] std::vector<WarnTriggerSpec> LoadWarnTriggers(const wand::Hp1ActorVisualCensus& census);

// The MusicEvent whose song is the player's current one, kept in
// ProgressSave::activated_events as one marker above every actor reference (older readers
// accept and ignore it). Retail saves PlayerPawn.Song itself. 0: LevelInfo.Song / silence.
inline constexpr std::int32_t kMusicMemoryBase = 60000, kMusicMemoryEnd = 79999;
void RememberLevelMusic(std::vector<std::int32_t>& events, std::int32_t music_event);
[[nodiscard]] std::int32_t RememberedLevelMusic(const std::vector<std::int32_t>& events);
// The same bank above the song: a bTriggerOnceOnly WarnTrigger that has shown its popup (retail
// saves the actor with its touch disabled).
inline constexpr std::int32_t kWarnMemoryBase = 80000, kWarnMemoryEnd = 100000;
void RememberSpentWarning(std::vector<std::int32_t>& events, std::int32_t warn_trigger);
[[nodiscard]] bool WarningSpent(const std::vector<std::int32_t>& events, std::int32_t warn_trigger);
// Markers of either range: presentation memory, no progress in the level.
[[nodiscard]] constexpr bool IsPresentationMemory(std::int32_t ref) { return ref >= kMusicMemoryBase && ref <= kWarnMemoryEnd; }

// Every distinct mover / SpecialEvent sound the map authors, in first-use
// order. AmbientSound loops are not included; they load as PCM separately.
[[nodiscard]] std::vector<SoundRef> CollectWorldSounds(const wand::Hp1ActorVisualCensus& census);

}  // namespace hpvr::quest::world_audio
