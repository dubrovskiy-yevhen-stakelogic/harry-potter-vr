#include "hpvr/quest_world_audio.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <set>

namespace hpvr::quest::world_audio {
namespace {

std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto folded = Fold(name);
    for (const auto& p : actor.serialized_properties)
        if (p.array_index <= 0 && Fold(p.name) == folded) return &p;
    return nullptr;
}
bool Boolean(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    const auto* p = Property(actor, name);
    return p && p->boolean_value_serialized ? p->boolean_value : fallback;
}
float Number(const wand::Hp1ActorVisual& actor, std::string_view name, float fallback) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 4) return fallback;
    std::uint32_t bits = 0;
    std::memcpy(&bits, p->value.data(), 4);
    const float value = std::bit_cast<float>(bits);
    return std::isfinite(value) ? value : fallback;
}
std::optional<std::uint8_t> Byte(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    if (!p || p->value.size() != 1) return std::nullopt;
    return p->value.front();
}
std::string Name(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    if (!p || !p->text_value_serialized) return {};
    auto text = Fold(p->text_value);
    return text == "none" ? std::string{} : text;
}
SoundRef Sound(const wand::Hp1ActorVisual& actor, std::string_view name) {
    const auto* p = Property(actor, name);
    SoundRef result;
    if (p && p->object_reference_serialized && p->object_reference != 0) result.path = p->object_path;
    return result;
}
float TransientVolume(const wand::Hp1ActorVisual& actor) {
    return std::clamp(Number(actor, "TransientSoundVolume", kDefaultTransientSoundVolume), 0.0F, 16.0F);
}
float TransientRadius(const wand::Hp1ActorVisual& actor) {
    // A zero radius means "use the engine default" in Actor.PlaySound.
    const float radius = Number(actor, "TransientSoundRadius", 0);
    return (radius > 0 ? radius : kDefaultTransientSoundRadiusUnreal) * kMetersPerUnrealUnit;
}
float Distance(const std::array<float, 3>& a, const std::array<float, 3>& b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}

}  // namespace

std::string SoundRef::key() const { return Fold(name()); }

float AmbientRadiusMeters(const wand::Hp1ActorVisual& actor) {
    const auto cls = Fold(actor.qualified_class_name);
    const auto radius = actor.sound_radius_serialized ? actor.sound_radius :
        cls == "hub2.quidditchcrowd" ? kQuidditchCrowdDefaultRadius :
        cls == "engine.ambientsound" ? kAmbientSoundDefaultRadius : kActorDefaultSoundRadius;
    return static_cast<float>(radius) * kAmbientRadiusScale * kMetersPerUnrealUnit;
}
float AmbientVolume(const wand::Hp1ActorVisual& actor) {
    const auto cls = Fold(actor.qualified_class_name);
    const bool ambient = cls == "engine.ambientsound" || cls == "hub2.quidditchcrowd";
    const auto volume = actor.sound_volume_serialized ? actor.sound_volume :
        ambient ? kAmbientSoundDefaultVolume : kActorDefaultSoundVolume;
    return static_cast<float>(volume) / 255.0F;
}
float AmbientPitch(const wand::Hp1ActorVisual& actor) {
    const auto pitch = Byte(actor, "SoundPitch").value_or(kDefaultSoundPitch);
    return static_cast<float>(pitch ? pitch : 1) / static_cast<float>(kDefaultSoundPitch);
}

std::vector<WorldSoundClip> LoadWorldSoundClips(const std::filesystem::path& root,
    const std::vector<SoundRef>& sounds, std::vector<std::string>* missing) {
    std::vector<WorldSoundClip> result;
    std::map<std::string, wand::Hp1PackageLinkTable> tables;
    for (const auto& sound : sounds) {
        const auto package = SoundPackageFile(sound);
        if (package.empty()) { if (missing) missing->push_back(sound.name()); continue; }
        if (!tables.contains(package)) tables[package] = wand::inspect_hp1_package_link_table(root / package);
        const auto& table = tables[package];
        std::int32_t reference = 0;
        if (table.status == wand::Hp1ProfileStatus::ok)
            for (const auto& e : table.exports)
                if (e.qualified_class_name == "Engine.Sound" && !e.object_path.empty() &&
                    Fold(e.object_path.back()) == sound.key()) { reference = e.reference; break; }
        WorldSoundClip clip;
        clip.key = sound.key();
        if (reference != 0) {
            clip.mpeg = wand::load_hp1_mpeg_sound(root / package, reference);
            if (clip.mpeg.status != wand::Hp1ProfileStatus::ok) {
                clip.mpeg = {};
                clip.pcm = wand::load_hp1_pcm_sound(root / package, reference);
            }
        }
        if (clip.ok()) result.push_back(std::move(clip));
        else if (missing) missing->push_back(sound.name());
    }
    return result;
}

std::string SoundPackageFile(const SoundRef& sound) {
    if (sound.path.size() < 2) return {};
    const auto package = sound.path.front();
    if (Fold(package) == "hpsounds") return "system/HPSounds.u";
    return "Sounds/" + package + ".uax";
}

// ---------------------------------------------------------------- Movers ---

const SoundRef& MoverAudioSpec::Sound(MoverCue cue) const {
    switch (cue) {
    case MoverCue::opening: return opening;
    case MoverCue::opened: return opened;
    case MoverCue::closing: return closing;
    case MoverCue::fail: return fail;
    case MoverCue::closed: break;
    }
    return closed;
}
bool MoverAudioSpec::HasSound() const {
    return !opening.empty() || !opened.empty() || !closing.empty() || !closed.empty() || !fail.empty() ||
        !move_ambient.empty();
}

bool IsMoverClass(std::string_view folded_class) {
    if (!folded_class.starts_with("engine.")) return false;
    auto name = folded_class.substr(7);
    while (!name.empty() && name.back() >= '0' && name.back() <= '9') name.remove_suffix(1);
    return name.ends_with("mover");
}

std::vector<MoverAudioSpec> LoadMoverAudio(const wand::Hp1ActorVisualCensus& census) {
    std::vector<MoverAudioSpec> result;
    if (census.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& actor : census.actors) {
        const auto cls = Fold(actor.qualified_class_name);
        if (!IsMoverClass(cls) || actor.actor_reference <= 0) continue;
        MoverAudioSpec spec;
        spec.actor_reference = actor.actor_reference;
        spec.class_name = cls;
        spec.initial_state = Fold(actor.initial_state);
        spec.tag = Fold(actor.tag);
        spec.attach_tag = Name(actor, "AttachTag");
        spec.opening = world_audio::Sound(actor, "OpeningSound");
        spec.opened = world_audio::Sound(actor, "OpenedSound");
        spec.closing = world_audio::Sound(actor, "ClosingSound");
        spec.closed = world_audio::Sound(actor, "ClosedSound");
        spec.fail = world_audio::Sound(actor, "FailSound");
        spec.move_ambient = world_audio::Sound(actor, "MoveAmbientSound");
        spec.delay_seconds = std::clamp(Number(actor, "DelayTime", 0), 0.0F, 600.0F);
        spec.transient_volume = TransientVolume(actor);
        spec.transient_radius_m = TransientRadius(actor);
        spec.ambient_volume = AmbientVolume(actor);
        spec.ambient_radius_m = AmbientRadiusMeters(actor);
        spec.looping = cls == "engine.loopmover";
        result.push_back(std::move(spec));
    }
    return result;
}

std::map<std::int32_t, std::int32_t> ResolveMoverAttachments(const wand::Hp1ActorVisualCensus& census) {
    std::map<std::int32_t, std::int32_t> result;
    if (census.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& mover : census.actors) {
        if (!IsMoverClass(Fold(mover.qualified_class_name)) || mover.actor_reference <= 0) continue;
        const auto attach = Name(mover, "AttachTag");
        if (attach.empty()) continue;
        for (const auto& child : census.actors) {
            if (child.actor_reference <= 0 || child.actor_reference == mover.actor_reference ||
                Fold(child.tag) != attach) continue;
            if (IsMoverClass(Fold(child.qualified_class_name)) && !Boolean(child, "bSlave", false)) continue;
            result[child.actor_reference] = mover.actor_reference;
        }
    }
    return result;
}

void MoverAudioTracker::Load(std::vector<MoverAudioSpec> specs) {
    specs_ = std::move(specs);
    index_.clear();
    for (std::size_t i = 0; i < specs_.size(); ++i) index_[specs_[i].actor_reference] = i;
    tracks_.clear();
}
void MoverAudioTracker::Reset() { tracks_.clear(); }
const MoverAudioSpec* MoverAudioTracker::Find(std::int32_t mover) const {
    const auto found = index_.find(mover);
    return found == index_.end() ? nullptr : &specs_[found->second];
}
bool MoverAudioTracker::AmbientActive(std::int32_t mover) const {
    const auto found = tracks_.find(mover);
    const auto* spec = Find(mover);
    return spec && !spec->move_ambient.empty() && found != tracks_.end() && found->second.moving;
}
void MoverAudioTracker::Push(std::vector<MoverCueRequest>& out, const MoverAudioSpec& spec, MoverCue cue) const {
    const auto& sound = spec.Sound(cue);
    if (sound.empty()) return;
    out.push_back({spec.actor_reference, cue, sound.name(), spec.transient_volume, spec.transient_radius_m});
}
std::vector<MoverCueRequest> MoverAudioTracker::Observe(std::int32_t mover, const MoverSnapshot& now) {
    std::vector<MoverCueRequest> out;
    const auto* spec = Find(mover);
    if (!spec) return out;
    auto& track = tracks_[mover];
    const auto start = [&](int direction) {
        Push(out, *spec, direction > 0 || spec->looping ? MoverCue::opening : MoverCue::closing);
    };
    // FinishedOpening: FailSound when the segment did not translate;
    // FinishedClosing always plays ClosedSound.
    const auto finish = [&](int direction, std::uint32_t arrival) {
        const bool still = arrival < 32 && ((now.still_mask >> arrival) & 1U) != 0;
        Push(out, *spec, direction > 0 || spec->looping ? (still ? MoverCue::fail : MoverCue::opened) : MoverCue::closed);
    };
    if (!track.known) {
        track = {true, now.moving, now.direction};
        return out;
    }
    if (spec->looping) {
        // LoopMover.LoopMove: DoOpen (OpeningSound) every key, FinishedOpening
        // (OpenedSound) at each arrival, forever until UnTriggered.
        if (!track.moving && (now.moving || now.arrivals)) start(1);
        for (std::uint32_t i = 0; i < std::min<std::uint32_t>(now.arrivals, 4); ++i) {
            finish(1, i);
            if (now.moving || i + 1 < now.arrivals) start(1);
        }
    } else if (now.finished) {
        if (!track.moving) start(now.finished_direction);
        else if (track.direction != now.finished_direction) start(now.finished_direction);
        finish(now.finished_direction, now.arrivals > 0 ? now.arrivals - 1 : 0);
        if (now.moving) start(now.direction);
    } else if (now.moving && (!track.moving || track.direction != now.direction)) {
        start(now.direction);
    } else if (!now.moving && track.moving) {
        // Stopped without completing (e.g. a cutscene hold): no Opened/Closed.
    }
    track.moving = now.moving;
    track.direction = now.direction;
    return out;
}

void MoverDelayQueue::SetDelay(std::int32_t mover, float seconds) {
    if (!std::isfinite(seconds) || seconds <= 0) delays_.erase(mover);
    else delays_[mover] = std::min(seconds, 600.0F);
}
void MoverDelayQueue::Load(const std::vector<MoverAudioSpec>& specs) {
    Clear();
    delays_.clear();
    for (const auto& spec : specs) SetDelay(spec.actor_reference, spec.delay_seconds);
}
float MoverDelayQueue::Delay(std::int32_t mover) const {
    const auto found = delays_.find(mover);
    return found == delays_.end() ? 0.0F : found->second;
}
bool MoverDelayQueue::Pending(std::int32_t mover) const {
    return std::ranges::any_of(pending_, [&](const Waiting& w) { return w.mover == mover; });
}
MoverTriggerMode TriggerModeForState(std::string_view state) {
    if (state.find("toggle") != std::string_view::npos) return MoverTriggerMode::toggle;
    if (state == "triggercontrol" || state == "triggerpound") return MoverTriggerMode::control;
    return MoverTriggerMode::other;
}
bool MoverDelayQueue::Defer(std::int32_t mover, bool enabled, bool would_open, MoverTriggerMode mode) {
    if (const auto token = bypass_.find(mover); token != bypass_.end()) {
        if (--token->second == 0) bypass_.erase(token);
        return false;
    }
    const auto pending = std::ranges::find_if(pending_, [&](const Waiting& w) { return w.mover == mover; });
    if (pending != pending_.end()) {
        switch (mode) {
        case MoverTriggerMode::toggle:
            // TriggerToggle re-enters its Open label and sleeps again.
            pending->remaining = Delay(mover);
            pending->enabled = enabled;
            return true;
        case MoverTriggerMode::control:
            // Trigger: GotoState(,'Open') restarts the sleep. UnTrigger:
            // GotoState(,'Close') cancels it and the close runs now.
            if (enabled) { pending->remaining = Delay(mover); return true; }
            pending_.erase(pending);
            return false;
        case MoverTriggerMode::other: break;
        }
        // TriggerOpenTimed (and the bump/stand states) disable the trigger
        // while delaying.
        return true;
    }
    const float delay = Delay(mover);
    if (!would_open || delay <= 0) return false;
    pending_.push_back({mover, enabled, delay, order_++});
    return true;
}
void MoverDelayQueue::Advance(float seconds) {
    if (!std::isfinite(seconds) || seconds < 0) return;
    seconds = std::min(seconds, 60.0F);
    std::vector<Waiting> fired;
    for (auto it = pending_.begin(); it != pending_.end();) {
        it->remaining -= seconds;
        if (it->remaining <= 0.000001F) { fired.push_back(*it); it = pending_.erase(it); }
        else ++it;
    }
    std::ranges::sort(fired, [](const Waiting& a, const Waiting& b) {
        return a.remaining < b.remaining || (a.remaining == b.remaining && a.order < b.order);
    });
    for (const auto& w : fired) due_.push_back({w.mover, w.enabled});
}
std::vector<DelayedMoverTrigger> MoverDelayQueue::TakeDue() {
    auto result = std::move(due_);
    due_.clear();
    for (const auto& trigger : result) ++bypass_[trigger.mover];
    return result;
}
void MoverDelayQueue::Clear() {
    pending_.clear();
    due_.clear();
    bypass_.clear();
}

// ---------------------------------------------------------------- Ambient ---

float AmbientGain(float distance_m, float radius_m, float volume) {
    if (!std::isfinite(distance_m) || !std::isfinite(radius_m) || radius_m <= 0 || !std::isfinite(volume)) return 0;
    const float t = std::clamp(1.0F - distance_m / radius_m, 0.0F, 1.0F);
    return std::clamp(t * t * volume, 0.0F, 1.0F);
}
float TransientGain(float distance_m, float radius_m, float volume) {
    if (!std::isfinite(distance_m) || !std::isfinite(radius_m) || radius_m <= 0 || !std::isfinite(volume)) return 0;
    return std::clamp(volume * (1.0F - distance_m / radius_m), 0.0F, 1.0F);
}

AmbientVoices MixAmbientVoices(const std::vector<AmbientEmitter>& emitters,
    const std::array<float, 3>& listener, const AmbientVoices& previous) {
    constexpr float kSilent = 0.0005F;
    // Two pitches never share a cursor; a live emitter (its pitch moves) keeps a voice of its own.
    struct Key {
        std::uint32_t sound; std::int32_t actor; float pitch;
        auto operator<=>(const Key&) const = default;
    };
    const auto matches = [](const AmbientVoice& v, const Key& k) {
        return v.sound == k.sound && v.actor == k.actor && (k.actor != 0 || v.pitch == k.pitch);
    };
    std::map<Key, float> quiet;  // product of (1 - gain)
    for (const auto& emitter : emitters) {
        if (!emitter.enabled || emitter.sound == kNoAmbientSound) continue;
        const float gain = AmbientGain(Distance(emitter.position, listener), emitter.radius_m, emitter.volume);
        if (gain <= 0) continue;
        const auto it = quiet.try_emplace(
            Key{emitter.sound, emitter.live ? emitter.actor_reference : 0, emitter.pitch}, 1.0F).first;
        it->second *= 1.0F - gain;
    }
    std::vector<std::pair<Key, float>> wanted;
    for (const auto& [sound, product] : quiet) {
        const float gain = std::clamp(1.0F - product, 0.0F, 1.0F);
        if (gain > kSilent) wanted.emplace_back(sound, gain);
    }
    std::ranges::sort(wanted, [](const auto& a, const auto& b) {
        return a.second > b.second || (a.second == b.second && a.first < b.first);
    });
    if (wanted.size() > kAmbientVoiceCount) wanted.resize(kAmbientVoiceCount);
    AmbientVoices next = previous;
    std::array<bool, kAmbientVoiceCount> used{};
    // Keep each still-wanted sound on its current voice.
    for (auto& [key, gain] : wanted) {
        for (std::size_t v = 0; v < next.size(); ++v) {
            if (!used[v] && matches(next[v], key)) {
                next[v].gain = gain; next[v].pitch = key.pitch; used[v] = true; key.sound = kNoAmbientSound; break; }
        }
    }
    // Fade voices whose sound is no longer wanted; free them once silent.
    for (std::size_t v = 0; v < next.size(); ++v) {
        if (used[v]) continue;
        if (next[v].sound != kNoAmbientSound && previous[v].gain > kSilent) { next[v].gain = 0; used[v] = true; }
        else next[v] = {};
    }
    for (const auto& [key, gain] : wanted) {
        if (key.sound == kNoAmbientSound) continue;
        for (std::size_t v = 0; v < next.size(); ++v) {
            if (!used[v]) { next[v] = {key.sound, gain, key.pitch, key.actor}; used[v] = true; break; }
        }
    }
    return next;
}

std::vector<SoundRef> RuntimeLoopSounds(unsigned map_id) {
    std::vector<SoundRef> result;
    const auto add = [&](std::string name) { result.push_back({{"HPSounds", "Quidditch_sfx", std::move(name)}}); };
    if (map_id == 2 || map_id == 9 || map_id == 13 || map_id == 21 || map_id == 26) { add("Flying_Broom_Loop"); add("broomlp_nl3"); }
    if (map_id == 13 || map_id == 21 || map_id == 26) add("bludger_loop");
    return result;
}
std::vector<SoundRef> RuntimeEffectSounds(unsigned map_id) {
    std::vector<SoundRef> result;
    const auto add = [&](std::vector<std::string> path) { path.insert(path.begin(), "HPSounds"); result.push_back({std::move(path)}); };
    if (map_id == 2) {  // baseHUD.DrawCountdown ticks, BroomHarry.HitSounds
        for (int n = 1; n <= 6; ++n) add({"menu_sfx", "timer_" + std::to_string(n)});
        for (int n = 1; n <= 3; ++n) add({"Quidditch_sfx", "Q_Collision" + std::to_string(n)});
    }
    // ChocolateFrog.holdstill (placed, or spawned by a chest), WingardiumBlock.Landed; the flight rows have neither.
    if (map_id != 2 && map_id != 9 && map_id != 13 && map_id != 21 && map_id < 25) add({"critters2_sfx", "frog_ribbit"});
    if (map_id == 3 || map_id == 5 || map_id == 6 || map_id == 15 || map_id == 17 || map_id == 23)
        for (int n = 1; n <= 3; ++n) add({"Hub1_sfx", (n == 1 ? "Block_stop" : "block_stop") + std::to_string(n)});
    if (map_id == 28) {  // BossQuirrel columns, spellVoldemortStraight.CastSound, *PotionBottle.DrinkingPotion
        add({"Hub5_sfx", "rock_breaking"}); add({"Hub5_sfx", "troll_smasher"}); add({"magic_sfx", "Spells", "s_spell_throw5"});
        for (int n = 1; n <= 4; ++n) add({"Har_Emotes", "wipe_mouth" + std::to_string(n)});
        for (int n = 1; n <= 2; ++n) add({"Har_Emotes", "potion_bad" + std::to_string(n)});
    }
    return result;
}
BroomSound UpdateBroomSound(float speed, float normal, float boost, float climb_units) {
    BroomSound out;
    if (!std::isfinite(speed) || speed < 50 || !(normal > 50)) return out;
    if (speed <= normal) {
        const float f = (speed - 50) / (normal - 50);
        out.volume = 0.6F * f;
        out.pitch = 0.2F * f + 1.5F;
    } else {
        const float f = boost > normal ? std::min((speed - normal) / (boost - normal), 1.0F) : 1.0F;
        out.volume = 0.4F * f + 0.6F;
        out.pitch = 0.15F * f + 1.7F;
    }
    const float turn = std::isfinite(climb_units) ? std::clamp(std::abs(climb_units) / 8192.0F * 0.5F, 0.0F, 1.0F) : 0.0F;
    out.volume = std::min(1.0F, out.volume * (1.0F + 2.0F * turn));
    out.pitch *= 1.0F + turn;
    out.turn_volume = turn;
    return out;
}

std::vector<AmbientSource> CollectAmbientSources(const wand::Hp1ActorVisualCensus& census,
    const wand::Hp1PackageLinkTable& map_links) {
    std::vector<AmbientSource> result;
    if (census.status != wand::Hp1ProfileStatus::ok || map_links.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& actor : census.actors) {
        if (!actor.location_serialized || !actor.ambient_sound_serialized || actor.ambient_sound_reference == 0 ||
            IsMoverClass(Fold(actor.qualified_class_name))) continue;
        AmbientSource source;
        source.actor_reference = actor.actor_reference;
        if (actor.ambient_sound_reference < 0) {
            for (const auto& import : map_links.imports)
                if (import.reference == actor.ambient_sound_reference) { source.sound.path = import.object_path; break; }
        } else {
            for (const auto& e : map_links.exports)
                if (e.reference == actor.ambient_sound_reference) { source.sound.path = e.object_path; break; }
        }
        if (source.sound.path.size() < 2) continue;
        source.location_unreal = {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
        source.radius_m = AmbientRadiusMeters(actor);
        source.volume = AmbientVolume(actor);
        source.pitch = AmbientPitch(actor);
        source.moving = Fold(actor.qualified_class_name).ends_with(".quidplayer");
        result.push_back(std::move(source));
    }
    return result;
}

// --------------------------------------------------------------- Music ---

std::vector<MusicEventSpec> LoadMusicEvents(const wand::Hp1ActorVisualCensus& census) {
    std::vector<MusicEventSpec> result;
    if (census.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "engine.musicevent" || actor.actor_reference <= 0) continue;
        MusicEventSpec spec;
        spec.actor_reference = actor.actor_reference;
        spec.tag = Fold(actor.tag);
        if (const auto* song = Property(actor, "Song"); song && song->object_reference_serialized && !song->object_path.empty())
            spec.song = song->object_path.back();
        spec.silence = Boolean(actor, "bSilence", false);
        spec.once_only = Boolean(actor, "bOnceOnly", false);
        spec.do_boost = Boolean(actor, "bDoBoost", false);
        spec.play_once_only = Boolean(actor, "bPlayOnceOnly", false);
        spec.boost_percent = static_cast<float>(Byte(actor, "PercentMusicVolume").value_or(kMusicEventDefaultPercent));
        spec.boost_seconds = std::clamp(Number(actor, "BoostTime", 0), 0.0F, 3600.0F);
        spec.end_transition = static_cast<MusicTransition>(std::min<std::uint8_t>(
            Byte(actor, "EndTransition").value_or(kMusicEventDefaultTransition), 5));
        spec.transition = static_cast<MusicTransition>(std::min<std::uint8_t>(
            Byte(actor, "Transition").value_or(kMusicEventDefaultTransition), 5));
        spec.done_event = Name(actor, "TriggerToSendWhenDone");
        result.push_back(std::move(spec));
    }
    return result;
}

std::string LevelSong(const wand::Hp1ActorVisualCensus& census) {
    if (census.status != wand::Hp1ProfileStatus::ok) return {};
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "engine.levelinfo") continue;
        if (Boolean(actor, "bDisableDefaultSong", false)) return {};
        const auto* song = Property(actor, "Song");
        if (song && song->object_reference_serialized && song->object_reference != 0 && !song->object_path.empty())
            return song->object_path.back();
        return {};
    }
    return {};
}

void MusicDirector::Load(std::vector<MusicEventSpec> specs) {
    specs_ = std::move(specs);
    index_.clear();
    for (std::size_t i = 0; i < specs_.size(); ++i) index_[specs_[i].actor_reference] = i;
    spent_.clear();
    ResetTransient();
}
const MusicEventSpec* MusicDirector::Find(std::int32_t event) const {
    const auto found = index_.find(event);
    return found == index_.end() ? nullptr : &specs_[found->second];
}
bool MusicDirector::Spent(std::int32_t event) const { return std::ranges::find(spent_, event) != spent_.end(); }
void MusicDirector::MarkSpent(std::int32_t event) { if (!Spent(event)) spent_.push_back(event); }
float MusicDirector::gain() const { return std::clamp(percent_, 0.0F, 255.0F) / 100.0F; }
void MusicDirector::ResetTransient() {
    if (state_ == State::boost) percent_ = previous_percent_;
    state_ = State::idle;
    current_ = 0;
    elapsed_ = 0;
    fade_ = 1;
    song_done_ = false;
}
std::optional<MusicCommand> MusicDirector::Trigger(std::int32_t event) {
    const auto* spec = Find(event);
    if (!spec || (spec->once_only && Spent(event))) return std::nullopt;
    // SetMusic: CancelEvent on the previous event restores its saved volume.
    if (current_ != 0) {
        percent_ = previous_percent_;
        state_ = State::idle;
        current_ = 0;
    }
    previous_percent_ = percent_;
    current_ = event;
    song_done_ = false;
    if (spec->once_only) MarkSpent(event);
    MusicCommand command{event, spec->silence, !spec->play_once_only, spec->transition};
    if (spec->do_boost) {
        elapsed_ = 0;
        fade_ = 1;
        percent_ = spec->boost_percent;
        state_ = State::boost;
    } else Settle(false);
    return command;
}
void MusicDirector::Settle(bool) {
    const auto* spec = Find(current_);
    if (spec && spec->play_once_only && !spec->done_event.empty()) { state_ = State::wait; return; }
    state_ = State::idle;
    current_ = 0;
}
std::string MusicDirector::Advance(float seconds, bool song_finished) {
    if (!std::isfinite(seconds) || seconds < 0) return {};
    seconds = std::min(seconds, 60.0F);
    const auto* spec = Find(current_);
    if (state_ == State::boost && spec) {
        elapsed_ += seconds;
        if (elapsed_ > spec->boost_seconds) {
            switch (spec->end_transition) {
            case MusicTransition::none:
            case MusicTransition::instant: fade_ = 0; break;
            case MusicTransition::fade: fade_ -= seconds; break;
            case MusicTransition::fast_fade: fade_ -= seconds * 3; break;
            case MusicTransition::slow_fade: fade_ -= seconds * 0.2F; break;
            case MusicTransition::segue: break;  // Retail switch has no case: stays boosted.
            }
            fade_ = std::max(fade_, 0.0F);
            percent_ = previous_percent_ + (spec->boost_percent - previous_percent_) * fade_;
            if (fade_ <= 0) {
                percent_ = previous_percent_;
                Settle(true);
            }
        }
        return {};
    }
    if (state_ == State::wait && spec && (song_finished || song_done_)) {
        auto event = spec->done_event;
        state_ = State::idle;
        current_ = 0;
        return event;
    }
    return {};
}

// -------------------------------------------------------- SpecialEvent ---

bool SpecialEventSpec::PlaysSound() const {
    return !sound.empty() && (state == "playsoundeffect" || state == "playersplaysoundeffect");
}
bool SpecialEventSpec::Positional() const { return state == "playsoundeffect"; }

std::vector<SpecialEventSpec> LoadSpecialEvents(const wand::Hp1ActorVisualCensus& census) {
    std::vector<SpecialEventSpec> result;
    if (census.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "engine.specialevent" || actor.actor_reference <= 0) continue;
        SpecialEventSpec spec;
        spec.actor_reference = actor.actor_reference;
        spec.state = Fold(actor.initial_state);
        spec.sound = Sound(actor, "Sound");
        spec.location_unreal = {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
        spec.volume = TransientVolume(actor);
        spec.radius_m = TransientRadius(actor);
        result.push_back(std::move(spec));
    }
    return result;
}

std::vector<WarnTriggerSpec> LoadWarnTriggers(const wand::Hp1ActorVisualCensus& census) {
    std::vector<WarnTriggerSpec> result;
    if (census.status != wand::Hp1ProfileStatus::ok) return result;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hpbase.warntrigger" || actor.actor_reference <= 0) continue;
        WarnTriggerSpec spec;
        spec.actor_reference = actor.actor_reference;
        spec.message = Name(actor, "WarningMessage");
        spec.seconds = std::clamp(Number(actor, "durration", 0), 0.0F, 120.0F);
        spec.once = Boolean(actor, "bTriggerOnceOnly", false);
        spec.touchable = Boolean(actor, "bCollideActors", true);
        spec.location_unreal = {actor.location_unreal.x, actor.location_unreal.y, actor.location_unreal.z};
        if (actor.collision_radius_serialized) spec.radius_unreal = actor.collision_radius;
        if (actor.collision_height_serialized) spec.height_unreal = actor.collision_height;
        if (!spec.message.empty() && spec.seconds > 0) result.push_back(std::move(spec));
    }
    return result;
}

void RememberLevelMusic(std::vector<std::int32_t>& events, std::int32_t music_event) {
    std::erase_if(events, [](std::int32_t ref) { return ref >= kMusicMemoryBase && ref <= kMusicMemoryEnd; });
    if (music_event <= 0 || music_event > kMusicMemoryEnd - kMusicMemoryBase) return;
    const auto marker = kMusicMemoryBase + music_event;
    events.insert(std::lower_bound(events.begin(), events.end(), marker), marker);
}
std::int32_t RememberedLevelMusic(const std::vector<std::int32_t>& events) {
    const auto it = std::lower_bound(events.begin(), events.end(), kMusicMemoryBase + 1);
    return it != events.end() && *it <= kMusicMemoryEnd ? *it - kMusicMemoryBase : 0;
}
void RememberSpentWarning(std::vector<std::int32_t>& events, std::int32_t warn_trigger) {
    if (warn_trigger <= 0 || warn_trigger > kWarnMemoryEnd - kWarnMemoryBase || WarningSpent(events, warn_trigger)) return;
    const auto marker = kWarnMemoryBase + warn_trigger;
    events.insert(std::lower_bound(events.begin(), events.end(), marker), marker);
}
bool WarningSpent(const std::vector<std::int32_t>& events, std::int32_t warn_trigger) {
    return std::binary_search(events.begin(), events.end(), kWarnMemoryBase + warn_trigger);
}

std::vector<SoundRef> CollectWorldSounds(const wand::Hp1ActorVisualCensus& census) {
    std::vector<SoundRef> result;
    std::set<std::string> seen;
    const auto add = [&](const SoundRef& sound) {
        if (sound.path.size() < 2 || sound.key().empty() || !seen.insert(sound.key()).second) return;
        result.push_back(sound);
    };
    for (const auto& mover : LoadMoverAudio(census))
        for (const auto* sound : {&mover.opening, &mover.opened, &mover.closing, &mover.closed, &mover.fail,
                 &mover.move_ambient})
            add(*sound);
    for (const auto& event : LoadSpecialEvents(census))
        if (event.PlaysSound()) add(event.sound);
    return result;
}

}  // namespace hpvr::quest::world_audio
