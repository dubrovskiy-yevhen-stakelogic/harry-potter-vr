#include "hpvr/quest_map_events.h"
#include "hpvr/quest_music_pump.h"
#include "hpvr/quest_reverb.h"
#include "hpvr/quest_world_audio.h"

#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace hpvr;
using namespace hpvr::quest::world_audio;
namespace music = hpvr::quest::music;
namespace reverb = hpvr::quest::reverb;

namespace {
unsigned checks = 0;
void Check(bool value, const std::string& why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
wand::Hp1ClassDefaultProperty Object(const std::string& name, std::vector<std::string> path) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.object_reference = -7;
    p.object_reference_serialized = true;
    p.object_path = std::move(path);
    return p;
}
wand::Hp1ClassDefaultProperty Float(const std::string& name, float value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.value.resize(4);
    const auto bits = std::bit_cast<std::uint32_t>(value);
    std::memcpy(p.value.data(), &bits, 4);
    return p;
}
wand::Hp1ClassDefaultProperty Byte(const std::string& name, std::uint8_t value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.value = {value};
    return p;
}
wand::Hp1ClassDefaultProperty Bool(const std::string& name, bool value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.boolean_value = value;
    p.boolean_value_serialized = true;
    return p;
}
wand::Hp1ClassDefaultProperty NameProperty(const std::string& name, const std::string& value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.text_value = value;
    p.text_value_serialized = true;
    return p;
}
wand::Hp1ActorVisual Actor(std::int32_t reference, const std::string& cls, const std::string& tag,
    std::vector<wand::Hp1ClassDefaultProperty> properties = {}, const std::string& state = {}) {
    wand::Hp1ActorVisual a;
    a.actor_reference = reference;
    a.qualified_class_name = cls;
    a.object_name = cls.substr(cls.find('.') + 1) + std::to_string(reference);
    a.tag = tag;
    a.initial_state = state;
    a.serialized_properties = std::move(properties);
    return a;
}
wand::Hp1ActorVisualCensus Census(std::vector<wand::Hp1ActorVisual> actors) {
    wand::Hp1ActorVisualCensus c;
    c.status = wand::Hp1ProfileStatus::ok;
    c.actors = std::move(actors);
    return c;
}
std::vector<std::string> Names(const std::vector<MoverCueRequest>& cues) {
    std::vector<std::string> result;
    for (const auto& cue : cues) result.push_back(cue.sound);
    return result;
}

void MoverTests() {
    const auto census = Census({
        Actor(10, "Engine.Mover", "SSD", {Object("OpeningSound", {"HPSounds", "Hub2_sfx", "Earth_Door_01"}),
            Object("OpenedSound", {"HPSounds", "Hub2_sfx", "Earth_Door_02"}),
            Object("ClosingSound", {"HPSounds", "Hub1_sfx", "door_closed1"}),
            Object("ClosedSound", {"HPSounds", "Hub1_sfx", "door_closed4"}),
            Object("MoveAmbientSound", {"HPSounds", "Hub1_sfx", "stone_pillar_grows"}),
            Float("DelayTime", 1.5F), NameProperty("AttachTag", "Statue"),
            Float("TransientSoundVolume", 2), Float("TransientSoundRadius", 500)}, "TriggerToggle"),
        Actor(11, "Engine.LoopMover", "Spin", {Object("OpeningSound", {"HPSounds", "Hub1_sfx", "hinge_squeak"}),
            Object("OpenedSound", {"HPSounds", "Hub1_sfx", "knight_wobble"})}, "LoopMove"),
        Actor(12, "Engine.Mover", "Plain", {}, "TriggerOpenTimed"),
        Actor(20, "HProps.DragonStatue", "statue"),
        Actor(21, "HProps.DragonStatue", "STATUE"),
        Actor(22, "Engine.Mover", "statue", {}),                       // not bSlave: stays independent
        Actor(23, "Engine.Mover", "statue", {Bool("bSlave", true)}),   // slave mover follows
        Actor(30, "Engine.AttachMover", "Late", {NameProperty("AttachTag", "statue")}),  // last BeginPlay wins
        Actor(40, "Engine.SpecialEvent", "flash", {Object("Sound", {"HPSounds", "magic_sfx", "spawn_flash"}),
            Float("TransientSoundVolume", 2)}, "PlaySoundEffect"),
        Actor(41, "Engine.SpecialEvent", "quiet", {Object("Sound", {"HPSounds", "magic_sfx", "never_heard"})}),
        Actor(42, "Engine.SpecialEvent", "all", {Object("Sound", {"Ambient", "group", "s_fire_loop"})}, "PlayersPlaySoundEffect"),
        Actor(43, "Engine.SpecialEvent", "dup", {Object("Sound", {"HPSounds", "magic_sfx", "SPAWN_FLASH"})}, "PlaySoundEffect"),
    });
    const auto specs = LoadMoverAudio(census);
    Check(specs.size() == 6, "every Engine.*Mover is described");
    Check(specs[0].delay_seconds == 1.5F && specs[0].attach_tag == "statue" && specs[0].HasSound(), "mover properties parse");
    Check(std::abs(specs[0].transient_radius_m - 10.0F) < 1e-4F && specs[0].transient_volume == 2, "per-actor transient sound settings");
    Check(std::abs(specs[2].transient_radius_m - kDefaultTransientSoundRadiusUnreal * kMetersPerUnrealUnit) < 1e-4F,
        "default transient radius");
    Check(specs[1].looping && !specs[0].looping, "loop mover flagged");
    Check(SoundPackageFile(specs[0].opening) == "system/HPSounds.u", "HPSounds lives in System");
    Check(SoundPackageFile(SoundRef{{"Ambient", "s_fire_loop"}}) == "Sounds/Ambient.uax", "other packages live in Sounds");

    const auto attached = ResolveMoverAttachments(census);
    Check(attached.size() == 3 && attached.at(20) == 30 && attached.at(21) == 30 && attached.at(23) == 30 &&
        !attached.contains(22), "AttachTag: case-insensitive, bSlave movers only, last BeginPlay wins");
    const auto early = ResolveMoverAttachments(Census({census.actors[0], census.actors[3]}));
    Check(early.size() == 1 && early.at(20) == 10, "plain Engine.Mover AttachTag attaches regardless of distance");

    const auto sounds = CollectWorldSounds(census);
    std::vector<std::string> names;
    for (const auto& s : sounds) names.push_back(s.name());
    Check((names == std::vector<std::string>{"Earth_Door_01", "Earth_Door_02", "door_closed1", "door_closed4",
        "stone_pillar_grows", "hinge_squeak", "knight_wobble", "spawn_flash", "s_fire_loop"}),
        "world sounds collected once, stateless SpecialEvents skipped");

    const auto events = LoadSpecialEvents(census);
    Check(events.size() == 4 && events[0].PlaysSound() && events[0].Positional() && !events[1].PlaysSound() &&
        events[2].PlaysSound() && !events[2].Positional(), "SpecialEvent states");

    // Toggle mover: open (start + finish), then close across frames.
    MoverAudioTracker tracker;
    tracker.Load(specs);
    Check(tracker.Observe(10, {false, 1}).empty(), "first observation only primes");
    auto cues = tracker.Observe(10, {true, 1});
    Check(Names(cues) == std::vector<std::string>{"Earth_Door_01"} && tracker.AmbientActive(10), "opening cue and ambient");
    Check(cues[0].volume == 2 && std::abs(cues[0].radius_m - 10) < 1e-4F, "cue carries attenuation");
    Check(tracker.Observe(10, {true, 1}).empty(), "no repeat while moving");
    cues = tracker.Observe(10, {false, 1, true, 1});
    Check(Names(cues) == std::vector<std::string>{"Earth_Door_02"} && !tracker.AmbientActive(10), "opened cue stops ambient");
    cues = tracker.Observe(10, {true, -1});
    Check(Names(cues) == std::vector<std::string>{"door_closed1"}, "closing cue");
    cues = tracker.Observe(10, {true, 1});
    Check(Names(cues) == std::vector<std::string>{"Earth_Door_01"}, "reversal replays DoOpen");
    // Start and finish inside one step, then an OpenTimed auto-close.
    tracker.Reset();
    (void)tracker.Observe(10, {false, -1});
    cues = tracker.Observe(10, {true, -1, true, 1});
    Check((Names(cues) == std::vector<std::string>{"Earth_Door_01", "Earth_Door_02", "door_closed1"}),
        "short open, instant StayOpenTime close");
    cues = tracker.Observe(10, {false, -1, true, -1});
    Check(Names(cues) == std::vector<std::string>{"door_closed4"}, "closed cue");
    // Hold without completion stays silent.
    (void)tracker.Observe(10, {true, 1});
    Check(tracker.Observe(10, {false, 1}).empty(), "interrupted move is silent");
    // Loop mover: each key arrival is FinishedOpening then DoOpen.
    (void)tracker.Observe(11, {false, 1});
    cues = tracker.Observe(11, {true, 1});
    Check(Names(cues) == std::vector<std::string>{"hinge_squeak"}, "loop start");
    cues = tracker.Observe(11, {true, 1, false, 1, 1});
    Check((Names(cues) == std::vector<std::string>{"knight_wobble", "hinge_squeak"}), "loop key arrival");
    Check(tracker.Observe(12, {false, 1}).empty() && tracker.Observe(12, {true, 1}).empty(), "silent mover emits nothing");
    Check(tracker.Observe(999, {true, 1}).empty(), "unknown mover ignored");
    // FinishedOpening: Location == OldPos plays FailSound, not OpenedSound.
    {
        auto fail_specs = specs;
        fail_specs[0].fail.path = {"HPSounds", "Hub1_sfx", "flipendo_no"};
        MoverAudioTracker t;
        t.Load(fail_specs);
        (void)t.Observe(10, {false, 1});
        (void)t.Observe(10, {true, 1});
        cues = t.Observe(10, {false, 1, true, 1, 1, 1});
        Check(Names(cues) == std::vector<std::string>{"flipendo_no"} && cues[0].cue == MoverCue::fail,
            "rotation-only opening plays FailSound");
        (void)t.Observe(10, {true, -1});
        cues = t.Observe(10, {false, -1, true, -1, 1, 1});
        Check(Names(cues) == std::vector<std::string>{"door_closed4"}, "FinishedClosing always plays ClosedSound");
        (void)t.Observe(10, {true, 1});
        cues = t.Observe(10, {false, 1, true, 1, 2, 1});
        Check(Names(cues) == std::vector<std::string>{"Earth_Door_02"}, "only the last segment decides");
        (void)t.Observe(12, {false, 1});
        (void)t.Observe(12, {true, 1});
        Check(t.Observe(12, {false, 1, true, 1, 1, 1}).empty(), "no FailSound authored: silent");
        // Loop mover: per-arrival decision.
        (void)t.Observe(11, {false, 1});
        (void)t.Observe(11, {true, 1});
        cues = t.Observe(11, {true, 1, false, 1, 2, 1});
        Check((Names(cues) == std::vector<std::string>{"hinge_squeak", "knight_wobble", "hinge_squeak"}),
            "loop arrival without translation skips OpenedSound");
    }
    Check(IsMoverClass("engine.gridmover2") && IsMoverClass("engine.rotatingmover") && IsMoverClass("engine.mover") &&
        !IsMoverClass("engine.moverx") && !IsMoverClass("hprops.mover") && !IsMoverClass("engine.2"),
        "Engine mover subclasses, GridMover2 included");
    {
        const auto grid = LoadMoverAudio(Census({Actor(70, "Engine.GridMover2", "g",
            {Object("OpeningSound", {"HPSounds", "Hub1_sfx", "flipendo_block_move"}),
             Object("FailSound", {"HPSounds", "Hub1_sfx", "block_stop2"})}, "BumpMove")}));
        Check(grid.size() == 1 && grid[0].fail.name() == "block_stop2" && grid[0].HasSound(), "GridMover2 FailSound loads");
    }

    MoverDelayQueue delays;
    delays.Load(specs);
    Check(delays.Delay(10) == 1.5F && delays.Delay(12) == 0, "delays loaded");
    Check(!delays.Defer(12, true, true, MoverTriggerMode::other), "no delay passes through");
    Check(!delays.Defer(10, true, false, MoverTriggerMode::toggle), "closing is never delayed");
    Check(delays.Defer(10, true, true, MoverTriggerMode::toggle) && delays.Pending(10), "opening waits DelayTime");
    delays.Advance(1.0F);
    Check(delays.TakeDue().empty(), "not yet due");
    Check(delays.Defer(10, true, true, MoverTriggerMode::toggle), "toggle retrigger restarts the sleep");
    delays.Advance(1.0F);
    Check(delays.TakeDue().empty(), "restarted delay still running");
    delays.Advance(0.6F);
    const auto due = delays.TakeDue();
    Check(due.size() == 1 && due[0].mover == 10 && !delays.Pending(10), "trigger released after the delay");
    Check(!delays.Defer(10, true, true, MoverTriggerMode::toggle), "released trigger bypasses the queue once");
    Check(delays.Defer(10, true, true, MoverTriggerMode::toggle), "the next trigger waits again");
    delays.Clear();
    Check(delays.empty(), "clear drops waiting triggers");
    // TriggerControl / TriggerPound: UnTrigger during the sleep goes to Close
    // and cancels the deferred open; a new Trigger restarts the sleep.
    Check(TriggerModeForState("triggercontrol") == MoverTriggerMode::control &&
        TriggerModeForState("triggerpound") == MoverTriggerMode::control &&
        TriggerModeForState("triggertoggle") == MoverTriggerMode::toggle &&
        TriggerModeForState("triggeropentimed") == MoverTriggerMode::other, "trigger modes per InitialState");
    {
        MoverDelayQueue q;
        q.SetDelay(53, 1.0F);
        Check(q.Defer(53, true, true, MoverTriggerMode::control), "control open sleeps DelayTime");
        q.Advance(.5F);
        Check(!q.Defer(53, false, false, MoverTriggerMode::control) && !q.Pending(53), "UnTrigger cancels the sleep, close runs now");
        q.Advance(2);
        Check(q.TakeDue().empty(), "cancelled open never fires");
        Check(q.Defer(53, true, true, MoverTriggerMode::control), "next Trigger sleeps again");
        q.Advance(.8F);
        Check(q.Defer(53, true, true, MoverTriggerMode::control), "Trigger during the sleep restarts it");
        q.Advance(.5F);
        Check(q.TakeDue().empty(), "restarted control sleep still running");
        q.Advance(.6F);
        const auto fired = q.TakeDue();
        Check(fired.size() == 1 && fired[0].mover == 53 && fired[0].enabled, "control open fires after the restarted delay");
        MoverDelayQueue t;
        t.SetDelay(6, 1.0F);
        Check(t.Defer(6, true, true, MoverTriggerMode::other), "open timed sleeps");
        Check(t.Defer(6, false, false, MoverTriggerMode::other) && t.Pending(6), "TriggerOpenTimed ignores triggers while delaying");
    }
    // Frame-rate independence of the stagger (0.5 / 1.5 / 2.5 s earth doors).
    for (float hz : {72.F, 90.F, 120.F}) {
        MoverDelayQueue q;
        q.SetDelay(1, .5F); q.SetDelay(2, 1.5F); q.SetDelay(3, 2.5F);
        for (std::int32_t m : {1, 2, 3}) (void)q.Defer(m, true, true, MoverTriggerMode::other);
        std::vector<std::pair<std::int32_t, float>> order;
        float t = 0;
        for (unsigned f = 0; f < unsigned(hz * 3); ++f) {
            t += 1 / hz;
            q.Advance(1 / hz);
            for (const auto& d : q.TakeDue()) order.emplace_back(d.mover, t);
        }
        Check(order.size() == 3 && order[0].first == 1 && order[1].first == 2 && order[2].first == 3, "stagger order");
        Check(std::abs(order[2].second - 2.5F) <= 1 / hz + 1e-4F, "stagger timing within one frame");
    }
}

void AmbientTests() {
    Check(AmbientGain(0, 10, 1) == 1 && AmbientGain(10, 10, 1) == 0 && std::abs(AmbientGain(5, 10, 1) - .25F) < 1e-6F,
        "ambient law");
    Check(AmbientGain(1, 0, 1) == 0 && TransientGain(5, 10, 2) == 1 && std::abs(TransientGain(5, 10, .5F) - .25F) < 1e-6F,
        "transient law");
    std::vector<AmbientEmitter> emitters{
        {1, 0, {0, 0, 0}, 100, 1}, {2, 1, {5, 0, 0}, 4, 1}, {3, 1, {-5, 0, 0}, 4, 1},
        {4, 1, {1, 0, 0}, 4, 1}, {5, 2, {50, 0, 0}, 10, 1}, {6, 3, {0, 0, 0}, 10, 1, false}};
    AmbientVoices voices{};
    voices = MixAmbientVoices(emitters, {0, 0, 0}, voices);
    unsigned audible = 0;
    for (const auto& v : voices) if (v.sound != kNoAmbientSound && v.gain > 0) ++audible;
    Check(audible == 2, "two distinct loops audible, far and disabled ones silent");
    const auto fountain = std::ranges::find_if(voices, [](const auto& v) { return v.sound == 1; });
    Check(fountain != voices.end() && std::abs(fountain->gain - (1 - (1 - .5625F))) < 1e-5F,
        "same loop from several emitters merges, not sums");
    const auto slot = std::distance(voices.begin(), fountain);
    auto moved = MixAmbientVoices(emitters, {0.5F, 0, 0}, voices);
    Check(moved[slot].sound == 1, "a continuing loop keeps its voice");
    // Walk away from the fountains: its voice fades to zero before reuse.
    emitters.push_back({7, 4, {30, 0, 0}, 10, 1});
    auto far = MixAmbientVoices(emitters, {30, 0, 0}, moved);
    Check(far[slot].sound == 1 && far[slot].gain == 0, "fading voice keeps its sound for one update");
    auto later = MixAmbientVoices(emitters, {30, 0, 0}, far);
    Check(later[slot].sound != 1, "silent voice is released");
    Check(std::ranges::count_if(later, [](const auto& v) { return v.sound == 4 && v.gain > .9F; }) == 1, "new loop placed");
    // Voice budget.
    std::vector<AmbientEmitter> many;
    for (std::uint32_t s = 0; s < 12; ++s) many.push_back({std::int32_t(s), s, {float(s) * .1F, 0, 0}, 10, 1});
    const auto capped = MixAmbientVoices(many, {0, 0, 0}, {});
    Check(std::ranges::all_of(capped, [](const auto& v) { return v.sound < kAmbientVoiceCount; }), "loudest loops win the voices");
}

void MusicTests() {
    const auto census = Census({
        Actor(1, "Engine.MusicEvent", "MU1", {Object("Song", {"JS_Fireseeds_no_loop_v2_mx", "JS_Fireseeds_no_loop_v2_mx"}),
            Bool("bOnceOnly", true), Bool("bPlayOnceOnly", true)}),
        Actor(2, "Engine.MusicEvent", "MU5", {Object("Song", {"Green_Cauldron_mx", "Green_Cauldron_mx"}), Bool("bDoBoost", true),
            Byte("PercentMusicVolume", 255), Float("BoostTime", 5), Byte("EndTransition", 0)}),
        Actor(3, "Engine.MusicEvent", "MU3", {Bool("bSilence", true)}),
        Actor(4, "Engine.MusicEvent", "sting", {Object("Song", {"S", "S"}), Bool("bPlayOnceOnly", true),
            NameProperty("TriggerToSendWhenDone", "AfterSting"), Bool("bDoBoost", true), Byte("PercentMusicVolume", 150),
            Float("BoostTime", 1), Byte("EndTransition", 3)}),
    });
    const auto specs = LoadMusicEvents(census);
    Check(specs.size() == 4 && specs[0].once_only && specs[0].play_once_only && specs[0].song == "JS_Fireseeds_no_loop_v2_mx",
        "music event parse");
    Check(specs[1].do_boost && specs[1].boost_percent == 255 && specs[1].boost_seconds == 5 && specs[2].silence &&
        specs[3].done_event == "aftersting" && specs[3].end_transition == MusicTransition::fade, "boost and trigger fields");
    MusicDirector director;
    director.Load(specs);
    auto command = director.Trigger(1);
    Check(command && !command->loop && !command->silence && director.Spent(1), "play-once sting");
    Check(!director.Trigger(1), "bOnceOnly fires once");
    command = director.Trigger(2);
    Check(command && command->loop && director.Boosting() && std::abs(director.gain() - 2.55F) < 1e-5F, "boost above 100%");
    for (unsigned f = 0; f < 72 * 5; ++f) (void)director.Advance(1 / 72.F, false);
    Check(director.Boosting(), "boost holds for BoostTime");
    (void)director.Advance(1 / 72.F, false);
    Check(!director.Boosting() && director.percent() == 100, "MTRAN_None ends the boost instantly");
    Check(specs[0].transition == MusicTransition::fade && specs[0].end_transition == MusicTransition::fade &&
        command->transition == MusicTransition::fade, "MusicEvent class defaults: Transition and EndTransition MTRAN_Fade");
    // A new event cancels a running boost and restores the saved volume.
    (void)director.Trigger(2);
    command = director.Trigger(3);
    Check(command && command->silence && director.percent() == 100 && !director.Boosting(), "cancel restores volume");
    // Fade-out boost, then wait for the non-looping song before sending.
    command = director.Trigger(4);
    Check(command && !command->loop && director.percent() == 150, "sting boost");
    std::string sent;
    float t = 0;
    while (t < 1.5F) { t += 1 / 90.F; sent += director.Advance(1 / 90.F, false); }
    Check(director.percent() > 100 && director.percent() < 150, "MTRAN_Fade ramps down");
    while (t < 3) { t += 1 / 90.F; sent += director.Advance(1 / 90.F, false); }
    Check(director.percent() == 100 && director.Waiting() && sent.empty(), "boost done, waiting for the song");
    sent = director.Advance(1 / 90.F, true);
    Check(sent == "aftersting" && !director.Waiting(), "TriggerToSendWhenDone after the song ends");
    Check(director.Advance(1 / 90.F, true).empty(), "done event sent once");
    director.MarkSpent(4);
    Check(director.Spent(4) && director.Trigger(4).has_value(), "spent only blocks bOnceOnly events");
    director.ResetTransient();
    Check(director.percent() == 100 && !director.Waiting(), "restore resets transient state");
    director.ClearSpent();
    Check(!director.Spent(1) && director.Trigger(1).has_value(), "ClearSpent lets a once-only event fire again");
    // A play-once event with no song: the wait ends at once.
    MusicDirector bare;
    MusicEventSpec fanfare;
    fanfare.actor_reference = 9;
    fanfare.play_once_only = true;
    fanfare.done_event = "musicend";
    bare.Load({fanfare});
    Check(bare.Trigger(9).has_value() && bare.Waiting(), "song-less play-once waits");
    bare.SongFinished();
    Check(bare.Advance(1 / 90.F, false) == "musicend", "SongFinished releases TriggerToSendWhenDone");
    Check(LevelSong(Census({Actor(1, "Engine.LevelInfo", "", {Object("Song", {"Hogwarts_mx", "Hogwarts_mx"})})})) == "Hogwarts_mx",
        "LevelInfo.Song");
    Check(LevelSong(Census({Actor(1, "Engine.LevelInfo", "", {Object("Song", {"H", "H"}), Bool("bDisableDefaultSong", true)})})).empty() &&
        LevelSong(Census({Actor(1, "Engine.LevelInfo", "")})).empty(), "no default song");
}

// Galaxy track switching, WarnTriggers, pitch, the saved song.
void AudioHudTests() {
    using music::Pump;
    const std::vector<std::vector<std::int16_t>> songs{std::vector<std::int16_t>(96000, 100), std::vector<std::int16_t>(960, 200),
        std::vector<std::int16_t>(96000, 300)};
    Pump pump;
    float l = 0, r = 0;
    Check(!pump.Frame(songs, l, r) && pump.Song() == music::kNoSong, "nothing requested: silence");
    pump.Request(0, true, MusicTransition::slow_fade);
    Check(pump.Frame(songs, l, r) && l == 100, "no song playing: the first song starts at once at full volume");
    pump.Request(2, true, MusicTransition::fade);
    unsigned frames = 0;
    while (pump.Frame(songs, l, r) && l < 250 && frames < 200000) { if (frames == 24000) Check(std::abs(l - 50) < 1, "fade: half volume after 0.5 s"); ++frames; }
    Check(std::abs(static_cast<int>(frames) - 60288) < 40 && l == 300, "fade 1 s + 0.256 s of silence, then the new song at full volume");
    pump.Request(music::kNoSong, true, MusicTransition::fast_fade);
    frames = 0;
    while (pump.Frame(songs, l, r) && frames < 200000) ++frames;
    Check(std::abs(static_cast<int>(frames) - 28288) < 40 && pump.Finished(), "silence by fast fade (1/3 s + tail)");
    pump.Request(1, false, MusicTransition::instant);
    Check(!pump.Finished(), "a new request is not finished");
    frames = 0;
    while (pump.Frame(songs, l, r) && frames < 200000) ++frames;
    Check(frames < 482 && frames > 470 && pump.Finished() && pump.Song() == music::kNoSong, "bPlayOnceOnly song ends once");
    pump.Request(0, true, MusicTransition::instant);
    for (int i = 0; i < 100; ++i) (void)pump.Frame(songs, l, r);
    pump.Request(1, true, MusicTransition::none);
    Check(pump.Frame(songs, l, r) && l == 100, "MTRAN_None changes nothing");

    // Pitches never share a voice; a live emitter keeps its own.
    std::vector<AmbientEmitter> pitched{{1, 0, {0, 0, 0}, 10, .5F}, {2, 0, {0, 0, 0}, 10, .5F, true, 1.25F}, {-1, 0, {0, 0, 0}, 10, .5F, true, 1.5F, true}};
    auto voices = MixAmbientVoices(pitched, {0, 0, 0}, {});
    Check(std::ranges::count_if(voices, [](const auto& v) { return v.gain > 0; }) == 3, "one voice per pitch and per live emitter");
    const auto live = std::ranges::find_if(voices, [](const auto& v) { return v.actor == -1; }) - voices.begin();
    pitched[2].pitch = 1.6F;
    voices = MixAmbientVoices(pitched, {0, 0, 0}, voices);
    Check(voices[static_cast<std::size_t>(live)].actor == -1 && voices[static_cast<std::size_t>(live)].pitch == 1.6F, "a live loop bends its pitch in place");
    // BroomHarry.UpdateBroomSound.
    Check(UpdateBroomSound(40, 400, 800, 0).volume == 0 && std::abs(UpdateBroomSound(400, 400, 800, 0).volume - .6F) < 1e-5F &&
        std::abs(UpdateBroomSound(800, 400, 800, 0).pitch - 1.85F) < 1e-5F && std::abs(UpdateBroomSound(225, 400, 800, 0).volume - .3F) < 1e-5F,
        "UpdateBroomSound: silent below 50, 0.6 / 1.7 at AirSpeedNormal, 1 / 1.85 at boost");
    Check(RuntimeEffectSounds(2).size() == 9 && RuntimeEffectSounds(28).size() == 9 && RuntimeEffectSounds(13).empty() &&
          RuntimeEffectSounds(5).size() == 4 && RuntimeEffectSounds(4).size() == 1, "named one-shots per row");
    Check(RuntimeLoopSounds(9).size() == 2 && RuntimeLoopSounds(26).size() == 3 && RuntimeLoopSounds(6).empty(), "code-started loops per row");

    auto warn = Actor(7, "HPBase.WarnTrigger", "HelpA", {NameProperty("WarningMessage", "Ingame_Help_02"), Float("durration", 6), Bool("bTriggerOnceOnly", true)});
    const auto warnings = LoadWarnTriggers(Census({warn}));
    Check(warnings.size() == 1 && warnings[0].message == "ingame_help_02" && warnings[0].seconds == 6 && warnings[0].once && warnings[0].touchable &&
        warnings[0].radius_unreal == 40, "WarnTrigger parse");
    warn.tag = "ShowHelp";
    using quest::MapEventGraph, quest::MapEventKind;
    MapEventGraph graph;
    Check(graph.Load(Census({warn})), "a lone WarnTrigger loads");
    (void)graph.DrainEffects();
    (void)graph.Dispatch("ShowHelp");
    const auto shown = graph.DrainEffects();
    Check(shown.size() == 1 && shown[0].kind == MapEventKind::warning && shown[0].actor_reference == 7,
          "an event on a WarnTrigger shows its popup");
    std::vector<std::int32_t> events{5, 70, 0x20000000 + 16};
    RememberLevelMusic(events, 1688);
    RememberLevelMusic(events, 2262);
    Check(RememberedLevelMusic(events) == 2262 && events.size() == 4 && std::ranges::is_sorted(events), "one saved-song marker, still sorted");
    RememberLevelMusic(events, 0);
    Check(RememberedLevelMusic(events) == 0 && events.size() == 3, "silence forgets the song");
    RememberSpentWarning(events, 1912);
    RememberSpentWarning(events, 1912);
    RememberLevelMusic(events, 1688);
    Check(WarningSpent(events, 1912) && !WarningSpent(events, 1918) && RememberedLevelMusic(events) == 1688 && events.size() == 5 &&
        std::ranges::is_sorted(events), "a spent popup and the song keep separate markers");
    RememberLevelMusic(events, 0);
    Check(WarningSpent(events, 1912) && RememberedLevelMusic(events) == 0, "a spent popup is not a song");
}

// ZoneInfo reverb.
void ReverbTests() {
    using namespace reverb;
    const auto defaults = MakePreset();
    Check(std::abs(defaults.volume - 100 / 255.0F) < 1e-6F && defaults.cutoff_hz == 6000 && std::abs(defaults.delay_seconds[0] - 0.040F) < 1e-6F &&
        std::abs(defaults.delay_seconds[1] - 0.068F) < 1e-6F && defaults.delay_seconds[2] == 0.001F && std::abs(defaults.gain[0] - 150 / 255.0F) < 1e-6F &&
        defaults.gain[5] == 0.001F, "ZoneInfo defaults reach the driver's units");
    Check(MakePreset(255, 90000, {255, 0, 0, 0, 0, 0}, {255, 0, 0, 0, 0, 0}).delay_seconds[0] == 0.34F &&
        MakePreset(255, 90000).cutoff_hz == 44100, "the driver's clamps");

    Processor off;
    off.Select(0);
    float left = 5, right = 5;
    off.Process(1000, left, right);
    Check(left == 5 && right == 5, "a level without reverb zones stays dry");

    Processor p;
    p.Configure({defaults, MakePreset(200, 12000)});
    left = right = 0;
    p.Process(1000, left, right);
    Check(left == 0 && right == 0, "outside a reverb zone the mix is dry");
    p.Select(0);
    for (unsigned i = 0; i < 480; ++i) p.Process(0, left, right);
    // One click: the echo of tap 0 arrives on the left after 40 ms, tap 1 on the right after 68 ms.
    std::vector<float> l, r;
    double energy = 0, late = 0;
    for (unsigned i = 0; i < 48000 * 4; ++i) {
        left = right = 0;
        p.Process(i == 0 ? 10000.0F : 0.0F, left, right);
        l.push_back(left); r.push_back(right);
        const double e = double(left) * left + double(right) * right;
        energy += e;
        if (i >= 48000 * 3) late += e;
        Check(std::isfinite(left) && std::isfinite(right) && std::abs(left) < 10000 && std::abs(right) < 10000, "reverb is stable");
    }
    const auto peak = [](const std::vector<float>& v, unsigned from, unsigned to) {
        float best = 0;
        for (unsigned i = from; i < to; ++i) best = std::max(best, std::abs(v[i]));
        return best;
    };
    Check(peak(l, 1900, 1960) > 5 * peak(l, 1000, 1900) && peak(r, 3250, 3310) > 5 * peak(r, 2100, 3200), "taps sit at Delay * 2 ms, left and right apart");
    std::cout << "REVERB_TAIL=" << late / energy << "\n";
    Check(energy > 0 && late < energy * 1e-5, "the tail dies away");
    // Leaving the zone: silent again after the five millisecond ramp, and a new zone starts empty.
    p.Select(-1);
    for (unsigned i = 0; i < 480; ++i) p.Process(0, left, right);
    left = right = 0;
    p.Process(10000, left, right);
    Check(left == 0 && right == 0, "leaving the zone switches the reverb off");
    p.Select(1);
    p.Process(0, left, right);
    Check(std::abs(left) < 1e-3F && std::abs(right) < 1e-3F, "a new zone starts without the old tail");

    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    const auto zone = [&](std::int32_t reference, bool wet) {
        wand::Hp1ActorVisual a;
        a.actor_reference = reference;
        a.qualified_class_name = "Engine.ZoneInfo";
        decltype(a.serialized_properties)::value_type flag, gain;
        flag.name = "bReverbZone"; flag.boolean_value = wet; flag.boolean_value_serialized = true;
        gain.name = "Gain"; gain.array_index = 1; gain.value = {110};
        a.serialized_properties.push_back(flag);
        a.serialized_properties.push_back(gain);
        census.actors.push_back(a);
    };
    zone(7, true); zone(8, false); zone(9, true);
    const auto table = LoadZones({1, 7, 8, 9}, census);
    Check((table.by_zone == std::vector<int>{-1, 0, -1, 0}) && table.presets.size() == 1 &&
        table.presets[0] == MakePreset(100, 6000, {20, 34, 0, 0, 0, 0}, {150, 110, 0, 0, 0, 0}), "zones share equal presets; bReverbZone decides");
}

void OwnedTests(const std::filesystem::path& root) {
    // Engine.Actor / Mover / MusicEvent defaults from the owned Engine.u.
    const auto engine = root / "System/Engine.u";
    const auto table = wand::inspect_hp1_package_link_table(engine);
    Check(table.status == wand::Hp1ProfileStatus::ok, "owned Engine.u link table");
    for (const auto* cls : {"Actor", "Mover", "MusicEvent", "SpecialEvent", "AmbientSound"}) {
        for (const auto& e : table.exports) {
            if (e.qualified_class_name != "Core.Class" || e.object_path.empty() || e.object_path.back() != cls) continue;
            const auto defaults = wand::inspect_hp1_class_visual_defaults(engine, e.reference);
            std::cout << "CLASS_DEFAULTS class=" << cls << " status=" << int(defaults.status);
            for (const auto& p : defaults.serialized_properties) {
                const auto& n = p.name;
                if (n.find("Sound") == std::string::npos && n.find("Music") == std::string::npos &&
                    n != "DelayTime" && n != "MoveTime" && n != "NumKeys") continue;
                std::cout << ' ' << n << '=';
                if (p.value.size() == 4) { float f; std::memcpy(&f, p.value.data(), 4); std::cout << f; }
                else if (p.value.size() == 1) std::cout << unsigned(p.value[0]);
                else if (p.boolean_value_serialized) std::cout << p.boolean_value;
                else std::cout << "<" << p.value.size() << ">";
            }
            std::cout << '\n';
        }
    }
    // Map 5 census.
    const auto census = wand::inspect_hp1_actor_visuals(root / "Maps/Lev2_HogFront.unr");
    Check(census.status == wand::Hp1ProfileStatus::ok, "owned map 5 census");
    const auto movers = LoadMoverAudio(census);
    Check(movers.size() == 65, "62 Movers + 2 GradualMovers + 1 AttachMover");
    unsigned delayed = 0;
    for (const auto& m : movers) if (m.delay_seconds > 0) ++delayed;
    Check(delayed >= 3, "SSD earth doors author DelayTime");
    const auto attached = ResolveMoverAttachments(census);
    std::cout << "MAP5_ATTACHMENTS count=" << attached.size() << '\n';
    Check(attached.size() >= 8, "7 statues on 6 rotating movers + Fountainwater");
    const auto sounds = CollectWorldSounds(census);
    std::cout << "MAP5_WORLD_SOUNDS count=" << sounds.size();
    for (const auto& s : sounds) std::cout << ' ' << s.name();
    std::cout << '\n';
    std::vector<std::string> missing;
    const auto clips = LoadWorldSoundClips(root, sounds, &missing);
    unsigned pcm = 0;
    for (const auto& clip : clips) pcm += clip.pcm.status == wand::Hp1ProfileStatus::ok;
    std::cout << "MAP5_WORLD_CLIPS loaded=" << clips.size() << " pcm=" << pcm << " missing=" << missing.size() << '\n';
    Check(sounds.size() >= 20, "audit: 20 distinct mover/SpecialEvent sounds");
    Check(missing.empty() && clips.size() == sounds.size() && pcm > 0, "world sounds (PCM and MPEG) load from the owned packages");
    const auto ambient = CollectAmbientSources(census, wand::inspect_hp1_package_link_table(root / "Maps/Lev2_HogFront.unr"));
    std::vector<SoundRef> loops;
    for (const auto& a : ambient) loops.push_back(a.sound);
    std::vector<std::string> lost_loops;
    const auto loop_clips = LoadWorldSoundClips(root, loops, &lost_loops);
    std::cout << "MAP5_AMBIENT sources=" << ambient.size() << " clips=" << loop_clips.size() << " lost=" << lost_loops.size() << '\n';
    Check(ambient.size() == 11 && lost_loops.empty(), "4 AmbientSounds + 7 ParticleFX fountains resolve to owned loops");
    Check(std::ranges::count_if(ambient, [](const auto& a) { return a.sound.name() == "AMB_fountain"; }) == 10 &&
        std::ranges::any_of(ambient, [](const auto& a) { return a.sound.name() == "AMB_outside1" && std::abs(a.radius_m - 127.5F) < .01F; }),
        "audit ambient inventory");
    const auto events = LoadSpecialEvents(census);
    Check(std::ranges::count_if(events, [](const auto& e) { return e.PlaysSound() && e.sound.name() == "spawn_flash"; }) == 9,
        "9 spawn_flash SpecialEvents");
    const auto music = LoadMusicEvents(census);
    Check(music.size() == 14, "14 MusicEvents");
    const auto mu5 = std::ranges::find_if(music, [](const auto& m) { return m.tag == "mu5"; });
    Check(mu5 != music.end() && mu5->do_boost && mu5->boost_percent == 255 && mu5->boost_seconds == 5, "MU5 boost");
    // Every story map: world audio parses and its sounds resolve.
    for (const auto& entry : std::filesystem::directory_iterator(root / "Maps")) {
        if (entry.path().extension() != ".unr") continue;
        const auto map = wand::inspect_hp1_actor_visuals(entry.path());
        if (map.status != wand::Hp1ProfileStatus::ok) continue;
        const auto all = LoadMoverAudio(map);
        unsigned ambient = 0, delay = 0, loops = 0;
        for (const auto& m : all) { ambient += !m.move_ambient.empty(); delay += m.delay_seconds > 0; loops += m.looping; }
        unsigned ambients = 0;
        for (const auto& a : map.actors) ambients += a.ambient_sound_serialized && a.ambient_sound_reference != 0;
        std::vector<std::string> lost;
        (void)LoadWorldSoundClips(root, CollectWorldSounds(map), &lost);
        for (const auto& name : lost) std::cout << "LOST " << entry.path().stem().string() << ' ' << name << '\n';
        Check(lost.empty(), "every authored world sound resolves on " + entry.path().stem().string());
        std::cout << "MAP " << entry.path().stem().string() << " movers=" << all.size() << " delayed=" << delay
                  << " move_ambient=" << ambient << " loopmovers=" << loops << " attachments=" << ResolveMoverAttachments(map).size()
                  << " world_sounds=" << CollectWorldSounds(map).size() << " ambient_actors=" << ambients
                  << " music_events=" << LoadMusicEvents(map).size() << '\n';
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        MoverTests();
        AmbientTests();
        MusicTests();
        AudioHudTests();
        ReverbTests();
        std::filesystem::path root;
        if (argc > 1) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = env;
        if (!root.empty()) {
            OwnedTests(root);
            std::cout << "OWNED=PASS\n";
        } else std::cout << "OWNED=SKIPPED (pass the game root or set HPVR_TEST_HP1_DATA_ROOT)\n";
        std::cout << "QUEST_WORLD_AUDIO=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "QUEST_WORLD_AUDIO=FAIL " << e.what() << " after " << checks << " checks\n";
        return 1;
    }
}
