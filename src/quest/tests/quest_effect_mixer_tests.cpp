// Pooled effect mixer (priorities, distance attenuation,
// voice stealing, merging, instance cap, clear, ring overflow).
#include "hpvr/quest_effect_mixer.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace hpvr::quest::effect_mix;

namespace {

int failures = 0;
int checks = 0;
void Check(bool ok, const std::string& what) {
    ++checks;
    if (!ok) { ++failures; std::cerr << "FAIL: " << what << "\n"; }
}

struct Fixture {
    std::vector<std::vector<std::int16_t>> gameplay, world;
    ClipBanks banks;
    Fixture() {
        // Clip i is a constant 1000*(i+1) so the bus sum identifies voices.
        for (int i = 0; i < 20; ++i) gameplay.emplace_back(48000, static_cast<std::int16_t>(1000 * (i + 1) / 10));
        for (int i = 0; i < 6; ++i) world.emplace_back(4800, static_cast<std::int16_t>(100));
        world.push_back({});  // clip 6 failed to decode
        banks.banks = {&gameplay, &world};
    }
};

EffectRequest Gameplay(std::uint32_t clip, float gain, Priority priority = Priority::gameplay) {
    EffectRequest r; r.bank = kGameplayBank; r.clip = clip; r.gain = gain; r.priority = priority; return r;
}

std::size_t Active(const EffectMixer& m) {
    std::size_t n = 0;
    for (std::size_t i = 0; i < kVoiceCount; ++i) n += m.Inspect(i).active ? 1U : 0U;
    return n;
}
void Run(EffectMixer& m, const ClipBanks& banks, std::size_t samples, float* last = nullptr) {
    float value = 0;
    for (std::size_t i = 0; i < samples; ++i) value = m.NextSample(banks);
    if (last) *last = value;
}

void TestBasics() {
    Fixture f; EffectMixer m;
    Check(std::abs(RadiusGain(5, 10, 1) - .5F) < 1e-6F, "radius law half way");
    Check(RadiusGain(12, 10, 1) == 0, "beyond radius is silent");
    Check(RadiusGain(0, 10, 2) == 1, "volume clamps to 1");
    Check(RadiusGain(1, 0, 1) == 0, "zero radius is silent");
    Check(!m.Submit(Gameplay(0, 0)), "zero gain rejected");
    Check(!m.Submit(Gameplay(0, NAN)), "nan gain rejected");
    EffectRequest bad = Gameplay(0, 1); bad.bank = 7;
    Check(!m.Submit(bad), "unknown bank rejected");
    bad = Gameplay(0, 1); bad.positional = true; bad.radius_m = 0;
    Check(!m.Submit(bad), "positional without radius rejected");
    // Two different clips in one frame both play: the old single channel
    // rejected the second one.
    Check(m.Submit(Gameplay(0, 1)) && m.Submit(Gameplay(1, 1)), "two submits accepted");
    m.BeginBlock(f.banks);
    Check(Active(m) == 2 && m.ActiveVoices() == 2, "two voices play together");
    float sample = 0; Run(m, f.banks, 1, &sample);
    Check(std::abs(sample - (100 + 200)) < 1e-3F, "bus is the sum of both clips");
    // Missing / empty clips are dropped at allocation.
    m.Submit(Gameplay(99, 1)); m.Submit({kWorldBank, 6, 1});
    m.BeginBlock(f.banks);
    Check(Active(m) == 2 && m.Stats().dropped >= 2, "empty clips dropped");
    // A clip finishes and frees its voice.
    Run(m, f.banks, 48000);
    m.BeginBlock(f.banks);
    Check(Active(m) == 0 && m.ActiveVoices() == 0, "finished clips free their voices");
}

void TestMergeAndInstanceCap() {
    Fixture f; EffectMixer m;
    // Nine spawn_flash cues in one frame: one voice, loudest gain.
    for (int i = 0; i < 9; ++i) m.Submit({kWorldBank, 0, .1F * float(i + 1), Priority::ambient});
    m.BeginBlock(f.banks);
    Check(Active(m) == 1, "same clip in one block merges");
    Check(std::abs(m.Inspect(0).gain - .9F) < 1e-6F, "merge keeps the loudest gain");
    Check(m.Stats().merged == 8, "eight merges counted");
    // The same clip after the merge window starts a second instance.
    Run(m, f.banks, kMergeWindowSamples + 1);
    m.Submit({kWorldBank, 0, .5F, Priority::ambient});
    m.BeginBlock(f.banks);
    Check(Active(m) == 2, "restart after the window is a new instance");
    // Merge raises priority.
    m.Submit({kWorldBank, 0, .2F, Priority::interface});
    m.BeginBlock(f.banks);
    bool raised = false;
    for (std::size_t i = 0; i < kVoiceCount; ++i) raised |= m.Inspect(i).active && m.Inspect(i).priority == Priority::interface;
    Check(raised && Active(m) == 2, "merge keeps the higher priority");
    // Instance cap: the fourth instance replaces the oldest.
    Run(m, f.banks, kMergeWindowSamples + 1);
    m.Submit({kWorldBank, 0, .5F, Priority::ambient});
    m.BeginBlock(f.banks);
    Check(Active(m) == 3, "third instance allowed");
    Run(m, f.banks, kMergeWindowSamples + 1);
    m.Submit({kWorldBank, 0, .5F, Priority::ambient});
    m.BeginBlock(f.banks);
    std::size_t stealing = 0;
    for (std::size_t i = 0; i < kVoiceCount; ++i) stealing += m.Inspect(i).stealing ? 1U : 0U;
    Check(Active(m) == 3 && stealing == 1, "fourth instance steals the oldest");
}

void TestPriorityStealing() {
    Fixture f; EffectMixer m;
    for (std::uint32_t i = 0; i < kVoiceCount; ++i) m.Submit(Gameplay(i, .5F, i == 3 ? Priority::ambient : Priority::mover));
    m.BeginBlock(f.banks);
    Check(Active(m) == kVoiceCount, "pool full");
    // Lower priority than everything: dropped, nothing is cut.
    const auto dropped = m.Stats().dropped;
    m.Submit(Gameplay(15, 1, Priority::ambient));
    m.BeginBlock(f.banks);
    // The only ambient voice is clip 3 at .5; an ambient request at 1.0 is louder,
    // so it may steal that equal-priority voice.
    Check(m.Inspect(3).stealing, "equal priority, louder request steals the quieter voice");
    m.Submit(Gameplay(16, .1F, Priority::ambient));
    m.BeginBlock(f.banks);
    Check(m.Stats().dropped == dropped + 1, "quieter low-priority request is dropped");
    // A higher-priority request steals the lowest-priority, quietest voice.
    m.Submit(Gameplay(17, .2F, Priority::interface));
    m.BeginBlock(f.banks);
    std::size_t stealing = 0;
    for (std::size_t i = 0; i < kVoiceCount; ++i) stealing += m.Inspect(i).stealing ? 1U : 0U;
    Check(stealing == 2 && m.Stats().stolen == 2, "interface request steals a mover voice");
    // The fade completes in kStealFadeSamples, then the new clips start.
    float before = 0, after = 0;
    before = m.NextSample(f.banks);
    Run(m, f.banks, kStealFadeSamples + 2, &after);
    bool has15 = false, has17 = false;
    for (std::size_t i = 0; i < kVoiceCount; ++i) {
        const auto v = m.Inspect(i);
        has15 |= v.active && v.clip == 15; has17 |= v.active && v.clip == 17 && v.priority == Priority::interface;
    }
    Check(has15 && has17 && Active(m) == kVoiceCount, "stolen voices restart with the new clips");
    Check(std::isfinite(before) && std::isfinite(after), "bus stays finite through the steal");
}

void TestStealFadeIsSmooth() {
    Fixture f; EffectMixer m;
    for (std::uint32_t i = 0; i < kVoiceCount; ++i) m.Submit(Gameplay(0 + (i % 1 ? 0 : i), .5F, Priority::ambient));
    m.BeginBlock(f.banks);
    m.Submit(Gameplay(19, 1, Priority::interface));
    m.BeginBlock(f.banks);
    float previous = m.NextSample(f.banks);
    float largest_step = 0;
    for (std::uint32_t i = 0; i < kStealFadeSamples; ++i) {
        const float value = m.NextSample(f.banks);
        largest_step = std::max(largest_step, std::abs(value - previous));
        previous = value;
    }
    // The stolen voice is clip 0 (value 100 at .5 = 50): a hard cut would be a
    // 50-unit step; the fade spreads it over 120 samples.
    Check(largest_step < 2.0F, "steal fades out instead of clicking");
}

void TestDistance() {
    Fixture f; EffectMixer m;
    EffectRequest door{kWorldBank, 1, 1, Priority::mover, true, {10, 0, 0}, 20};
    m.SetListener({0, 0, 0});
    m.Submit(door);
    m.BeginBlock(f.banks);
    Check(std::abs(m.Inspect(0).gain - .5F) < 1e-5F, "positional start gain uses the radius law");
    // Walk to the source: the gain glides up, never jumps.
    m.SetListener({10, 0, 0});
    m.BeginBlock(f.banks);
    const float first = m.NextSample(f.banks);
    Check(first < 100 * .52F, "gain glides, no jump");
    Run(m, f.banks, 4000);
    Check(std::abs(m.Inspect(0).gain - 1) < .01F, "gain reaches the near value");
    // Out of range at submit time: dropped.
    m.SetListener({100, 0, 0});
    m.Submit({kWorldBank, 2, 1, Priority::mover, true, {0, 0, 0}, 20});
    m.BeginBlock(f.banks);
    bool clip2 = false;
    for (std::size_t i = 0; i < kVoiceCount; ++i) clip2 |= m.Inspect(i).active && m.Inspect(i).clip == 2;
    Check(!clip2, "out-of-range positional cue dropped");
    // Scale applies after the clamp: TransientGain(...)*0.85 equivalence.
    EffectMixer s; s.SetListener({0, 0, 0});
    s.Submit({kWorldBank, 3, 2, Priority::ambient, true, {5, 0, 0}, 20, .75F});
    s.BeginBlock(f.banks);
    Check(std::abs(s.Inspect(0).gain - std::clamp(2 * (1 - 5.F / 20), 0.F, 1.F) * .75F) < 1e-5F, "scale after clamp");
}

void TestClearAndOverflow() {
    Fixture f; EffectMixer m;
    for (int i = 0; i < 4; ++i) m.Submit(Gameplay(std::uint32_t(i), 1));
    m.BeginBlock(f.banks);
    m.Submit(Gameplay(5, 1));
    m.Clear();
    m.BeginBlock(f.banks);
    Check(Active(m) == 0, "clear silences voices and stale requests");
    std::size_t accepted = 0;
    for (std::size_t i = 0; i < kRequestCapacity + 5; ++i) accepted += m.Submit(Gameplay(std::uint32_t(i % 20), 1)) ? 1U : 0U;
    Check(accepted == kRequestCapacity && m.Stats().overflowed == 5, "ring rejects past capacity");
    m.BeginBlock(f.banks);
    Check(Active(m) == kVoiceCount, "drained ring fills the pool");
    Check(m.Submit(Gameplay(0, 1)), "ring accepts again after the drain");
    m.Reset();
    m.BeginBlock(f.banks);
    Check(Active(m) == 0, "reset empties everything");
}

EffectRequest From(std::uint32_t clip, float gain, std::int32_t source, Slot slot = Slot::none,
                   Priority priority = Priority::mover) {
    EffectRequest r; r.bank = kWorldBank; r.clip = clip; r.gain = gain; r.priority = priority;
    r.source = source; r.slot = slot; return r;
}

void TestSourcesAndSlots() {
    Fixture f;
    // Mover.uc PlaySound(X, SLOT_None) from two actors (the map-5 Shutters6
    // pair): two voices, the bus is the sum of both.
    {
        EffectMixer m;
        m.Submit(From(0, .5F, 63)); m.Submit(From(0, .5F, 64));
        m.BeginBlock(f.banks);
        float sample = 0; Run(m, f.banks, 1, &sample);
        Check(Active(m) == 2 && m.Stats().merged == 0, "two actors, same clip: two voices");
        Check(std::abs(sample - 100.F) < 1e-3F, "the pair keeps its summed loudness");
    }
    // The same actor re-triggering the clip inside the window still merges.
    {
        EffectMixer m;
        m.Submit(From(0, .4F, 63)); m.Submit(From(0, .6F, 63));
        m.BeginBlock(f.banks);
        Check(Active(m) == 1 && m.Stats().merged == 1 && std::abs(m.Inspect(0).gain - .6F) < 1e-6F,
              "same actor, same clip merges to the louder");
    }
    // Nine spawn_flash SpecialEvents from nine actors: the instance cap holds
    // three voices, the rest fold in with their gains summed.
    {
        EffectMixer m;
        for (int i = 0; i < 9; ++i) m.Submit(From(0, .1F, 100 + i, Slot::misc, Priority::ambient));
        m.BeginBlock(f.banks);
        float sample = 0; Run(m, f.banks, 1, &sample);
        Check(Active(m) == 3 && m.Stats().merged == 6, "burst: three voices, six folds");
        Check(std::abs(sample - 9 * .1F * 100) < .01F, "burst keeps the summed gain");
        EffectMixer loud;
        for (int i = 0; i < 9; ++i) loud.Submit(From(0, .5F, 100 + i, Slot::misc, Priority::ambient));
        loud.BeginBlock(f.banks);
        Run(loud, f.banks, 1, &sample);
        Check(std::abs(sample - 3 * 100.F) < .01F, "folded gain is capped at full level per voice");
    }
    // hub4Peeves PlaySound(snd, SLOT_Talk): a new line from the same actor
    // replaces the playing one (with the steal fade); another actor does not.
    {
        EffectMixer m;
        m.Submit(Gameplay(0, 1)); m.BeginBlock(f.banks); Run(m, f.banks, 10);
        EffectRequest taunt = Gameplay(1, 1); taunt.source = 7; taunt.slot = Slot::talk;
        m.Submit(taunt); m.BeginBlock(f.banks); Run(m, f.banks, kMergeWindowSamples + 1);
        EffectRequest hit = Gameplay(2, 1); hit.source = 7; hit.slot = Slot::talk;
        EffectRequest other = Gameplay(3, 1); other.source = 8; other.slot = Slot::talk;
        m.Submit(hit); m.Submit(other); m.BeginBlock(f.banks);
        Check(Active(m) == 3 && m.Stats().stolen == 1, "same actor+slot steals, another actor plays");
        Run(m, f.banks, kStealFadeSamples + 2);
        bool has1 = false, has2 = false;
        for (std::size_t i = 0; i < kVoiceCount; ++i) {
            const auto v = m.Inspect(i);
            has1 |= v.active && v.clip == 1; has2 |= v.active && v.clip == 2 && v.source == 7 && v.slot == Slot::talk;
        }
        Check(!has1 && has2 && Active(m) == 3, "the new talk line replaced the old one");
        // SLOT_None from the same actor never replaces.
        EffectRequest a = Gameplay(4, 1); a.source = 9; EffectRequest b = Gameplay(5, 1); b.source = 9;
        m.Submit(a); m.Submit(b); m.BeginBlock(f.banks);
        Check(Active(m) == 5, "SLOT_None plays every call on its own channel");
    }
}

// Fluffy.PlayFlute: playerHarry.StopSound(SLOT_Talk) cuts the tune when the flute is lowered.
void TestStopSlot() {
    Fixture f; EffectMixer m;
    EffectRequest stop; stop.stop = true;
    Check(!m.Submit(stop), "stop without an actor is rejected");
    stop.source = 7; Check(!m.Submit(stop), "stop on SLOT_None is rejected");
    stop.slot = Slot::talk; stop.gain = 0; stop.bank = 99;
    Check(m.Submit(stop), "stop ignores bank, clip and gain");
    m.BeginBlock(f.banks); Check(Active(m) == 0 && m.Stats().dropped == 2, "stop on a silent channel is a no-op");
    EffectRequest tune = Gameplay(1, 1); tune.source = 7; tune.slot = Slot::talk;
    EffectRequest pant = Gameplay(2, 1); pant.source = 8; pant.slot = Slot::talk;
    EffectRequest misc = Gameplay(3, 1); misc.source = 7; misc.slot = Slot::misc;
    m.Submit(tune); m.Submit(pant); m.Submit(misc); m.BeginBlock(f.banks); Run(m, f.banks, 100);
    Check(Active(m) == 3, "tune, other actor and other slot play");
    m.Submit(stop); m.BeginBlock(f.banks);
    float sample = 0; Run(m, f.banks, kStealFadeSamples + 2, &sample);
    bool tune_left = false;
    for (std::size_t i = 0; i < kVoiceCount; ++i) tune_left |= m.Inspect(i).active && m.Inspect(i).clip == 1;
    Check(!tune_left && Active(m) == 2 && std::abs(sample - (300 + 400)) < 1e-3F, "stop fades only (actor 7, SLOT_Talk)");
    // A stop also cancels a replacement queued behind a steal fade, and a later start plays again.
    m.Submit(tune); m.BeginBlock(f.banks); Run(m, f.banks, kMergeWindowSamples + 1);
    EffectRequest miss = Gameplay(4, 1); miss.source = 7; miss.slot = Slot::talk;
    m.Submit(miss); m.Submit(stop); m.BeginBlock(f.banks); Run(m, f.banks, kStealFadeSamples + 2);
    bool talk_left = false;
    for (std::size_t i = 0; i < kVoiceCount; ++i) talk_left |= m.Inspect(i).active && m.Inspect(i).source == 7 && m.Inspect(i).slot == Slot::talk;
    Check(!talk_left, "stop drops the queued replacement");
    m.Submit(stop); m.Submit(miss); m.BeginBlock(f.banks); Run(m, f.banks, 2);
    talk_left = false;
    for (std::size_t i = 0; i < kVoiceCount; ++i) talk_left |= m.Inspect(i).active && m.Inspect(i).clip == 4;
    Check(talk_left, "a start right after a stop plays");
}

void TestClearKeepsLaterRequests() {
    Fixture f; EffectMixer m;
    m.Submit(Gameplay(0, 1));
    m.Clear();               // a cutscene skip ends here
    m.Submit(Gameplay(1, 1));  // the first cue of the next frame
    m.BeginBlock(f.banks);
    Check(Active(m) == 1 && m.Inspect(0).clip == 1, "clear drops only requests submitted before it");
}

void TestClassifier() {
    Check(ClassifyEffectName("save_game") == Priority::interface, "save_game is interface");
    Check(ClassifyEffectName("pickup_star") == Priority::interface, "star is interface");
    Check(ClassifyEffectName("Q_Whistle_Short") == Priority::interface, "whistle is interface");
    Check(ClassifyEffectName("snail_ouch1") == Priority::creature, "snail is creature");
    Check(ClassifyEffectName("doxy_attack3") == Priority::creature, "doxy is creature");
    Check(ClassifyEffectName("spawn_flash") == Priority::ambient, "spawn_flash is ambient");
    Check(ClassifyEffectName("Earth_Door_01") == Priority::mover, "earth door is mover");
    Check(ClassifyEffectName("s_dor_sque") == Priority::mover, "s_dor_sque is mover");
    Check(ClassifyEffectName("S_GEN_dooropen_latch") == Priority::mover, "latch is mover");
    Check(ClassifyEffectName("bookcase_open1") == Priority::mover, "bookcase is mover");
    Check(ClassifyEffectName("stone_door_long") == Priority::mover, "stone door is mover");
    Check(ClassifyEffectName("flipendo_switch") == Priority::gameplay, "spell switch stays gameplay");
}

}  // namespace

// PlaySound Pitch (Lev5_Snare's muffled recede at 0.6-0.7): a
// pitched voice reads a fractional cursor; pitch 1 stays the integer path.
void TestPitch() {
    std::vector<std::vector<std::int16_t>> ramp(1), none;
    for (int i = 0; i < 4800; ++i) ramp[0].push_back(static_cast<std::int16_t>(i));
    ClipBanks banks; banks.banks = {&ramp, &none};
    EffectMixer m;
    auto r = Gameplay(0, 1); r.pitch = .5F;
    Check(m.Submit(r), "pitched request accepted");
    m.BeginBlock(banks);
    float a = m.NextSample(banks), b = m.NextSample(banks), c = m.NextSample(banks);
    Check(a == 0 && std::abs(b - .5F) < 1e-4F && std::abs(c - 1) < 1e-4F, "pitch 0.5 interpolates half steps");
    Run(m, banks, 9600 - 3);
    Check(Active(m) == 0, "pitch 0.5 plays the clip for twice its length");
    EffectMixer fast; auto f = Gameplay(0, 1); f.pitch = 2;
    Check(fast.Submit(f), "pitch 2 accepted"); fast.BeginBlock(banks);
    (void)fast.NextSample(banks);
    Check(std::abs(fast.NextSample(banks) - 2) < 1e-4F, "pitch 2 skips every other sample");
    Run(fast, banks, 2398);
    Check(Active(fast) == 0, "pitch 2 halves the length");
    EffectMixer bad; auto n = Gameplay(0, 1); n.pitch = NAN;
    Check(!bad.Submit(n), "nan pitch rejected");
    EffectMixer clamp; auto z = Gameplay(0, 1); z.pitch = 0;
    Check(clamp.Submit(z), "zero pitch clamps to the floor"); clamp.BeginBlock(banks);
    Run(clamp, banks, 4 * 4800 - 8);
    Check(Active(clamp) == 1, "clamped pitch 1/4 still plays");
    EffectMixer one; Check(one.Submit(Gameplay(0, 1)), "unpitched"); one.BeginBlock(banks);
    (void)one.NextSample(banks);
    Check(one.NextSample(banks) == 1 && one.Inspect(0).position == 2, "default pitch keeps the integer cursor");
    // Two snares hitting the same DS_Hit clip in one block at different
    // RandRange pitches: two voices, each at its own pitch (no merge).
    EffectMixer pair; auto lo = Gameplay(0, .5F); lo.pitch = .75F; auto hi = Gameplay(0, .9F); hi.pitch = 1.1F;
    Check(pair.Submit(lo) && pair.Submit(hi), "two pitched requests accepted"); pair.BeginBlock(banks);
    Check(Active(pair) == 2 && pair.Stats().merged == 0, "same clip at different pitches is not merged");
    Run(pair, banks, 4365);
    Check(Active(pair) == 1, "the 1.1 voice ends first, the 0.75 voice keeps its own pitch");
    Run(pair, banks, 6400 - 4365 - 16);
    Check(Active(pair) == 1, "the 0.75 voice outlasts the unpitched clip length");
    Run(pair, banks, 32);
    Check(Active(pair) == 0, "the 0.75 voice lasts its pitched length (6400 samples)");
    // The same pitch still merges.
    EffectMixer same; auto s1 = Gameplay(0, .4F); s1.pitch = .8F; auto s2 = Gameplay(0, .6F); s2.pitch = .8F;
    same.Submit(s1); same.Submit(s2); same.BeginBlock(banks);
    Check(Active(same) == 1 && same.Stats().merged == 1, "same clip at the same pitch merges");
}

int main() {
    TestBasics();
    TestMergeAndInstanceCap();
    TestPriorityStealing();
    TestStealFadeIsSmooth();
    TestDistance();
    TestPitch();
    TestClearAndOverflow();
    TestSourcesAndSlots();
    TestClearKeepsLaterRequests();
    TestStopSlot();
    TestClassifier();
    std::cout << "EFFECT_MIXER_TESTS=" << (failures ? "FAIL" : "PASS") << " checks=" << checks << " failures=" << failures << "\n";
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
