// Host tests for the Lumos spell: flight, sounds, particles,
// gameplay gesture, gargoyle, TriggerLight, view flash, ParticleTrigger,
// Mover DelayTime and LumosPlatform emitters. With HPVR_TEST_HP1_DATA_ROOT set
// to an owned US PC install, the retail LumosPattern and the four other spell
// templates are checked as well (never copied into the repository).
#include "hpvr/hp1_gesture_c.h"
#include "hpvr/hp1_package_linker.h"
#include "hpvr/quest_gargoyle.h"
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_gesture.h"
#include "hpvr/quest_lumos.h"
#include "hpvr/quest_lumos_lesson.h"
#include "hpvr/quest_lumos_reveal.h"
#include "hpvr/quest_lesson_speech.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Point = std::array<float, 2>;
using namespace hpvr::quest;
unsigned checks = 0;
void Expect(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
constexpr float kPi = 3.14159265358979F;

std::vector<Point> Transform(std::vector<Point> points, float angle, float scale, float aspect = 1,
                             bool reverse = false, std::size_t seam = 0, float jitter = 0) {
    const float c = std::cos(angle), s = std::sin(angle);
    for (std::size_t i = 0; i < points.size(); ++i) {
        auto& p = points[i];
        const float x = p[0] * aspect, y = p[1];
        const float n = jitter * std::sin(float(i) * 2.7F + 1.3F);
        p = {(c * x - s * y) * scale + .5F + n, (s * x + c * y) * scale + .5F - n};
    }
    if (seam) {
        // A closed contour drawn from another starting point.
        points.pop_back();
        std::rotate(points.begin(), points.begin() + std::ptrdiff_t(seam % points.size()), points.end());
        points.push_back(points.front());
    }
    if (reverse) std::reverse(points.begin(), points.end());
    return points;
}
// Outer circle R=1 at the origin minus an inner circle (radius r at (cx,0)).
std::vector<Point> Crescent(float r = .8F, float cx = .4F) {
    const float x = (1 - r * r + cx * cx) / (2 * cx), y = std::sqrt(std::max(0.0F, 1 - x * x));
    const float outer0 = std::atan2(y, x), inner0 = std::atan2(y, x - cx);
    std::vector<Point> points;
    for (unsigned i = 0; i <= 40; ++i) {
        const float a = outer0 + (2 * kPi - 2 * outer0) * float(i) / 40;
        points.push_back({std::cos(a), std::sin(a)});
    }
    for (unsigned i = 1; i <= 30; ++i) {
        const float a = (2 * kPi - inner0) - (2 * kPi - 2 * inner0) * float(i) / 30;
        points.push_back({cx + r * std::cos(a), r * std::sin(a)});
    }
    points.back() = points.front();
    return points;
}
std::vector<Point> Circle() {
    std::vector<Point> p;
    for (unsigned i = 0; i <= 48; ++i) p.push_back({std::cos(2 * kPi * i / 48), std::sin(2 * kPi * i / 48)});
    return p;
}
std::vector<Point> Teardrop() {
    std::vector<Point> p;
    for (unsigned i = 0; i <= 48; ++i) {
        const float t = 2 * kPi * i / 48;
        p.push_back({std::sin(t) * std::pow(std::sin(t * .5F), 1.5F), -std::cos(t)});
    }
    return p;
}
std::vector<Point> Keyhole() {
    return {{.5F, 0}, {.18F, .03F}, {0, .22F}, {.05F, .42F}, {.35F, .56F}, {.12F, 1}, {.86F, .93F},
            {.64F, .54F}, {.93F, .39F}, {1, .18F}, {.77F, .02F}, {.5F, 0}};
}
std::vector<Point> Square() { return {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}}; }
std::vector<Point> OpenC() {
    std::vector<Point> p;
    for (unsigned i = 0; i <= 40; ++i) {
        const float a = .9F + (2 * kPi - 1.8F) * float(i) / 40;
        p.push_back({std::cos(a), std::sin(a)});
    }
    return p;
}
std::vector<Point> Coil() {
    std::vector<Point> p;
    for (unsigned i = 0; i <= 80; ++i) {
        const float t = float(i) / 80, a = t * 2.4F * kPi, r = .15F + .85F * t;
        p.push_back({r * std::cos(a), r * std::sin(a)});
    }
    return p;
}
std::vector<Point> Wave() { return {{0, 0}, {.25F, 1}, {.5F, .2F}, {.75F, 1}, {1, 0}}; }
std::vector<Point> Star() {
    std::vector<Point> p;
    for (unsigned i = 0; i <= 10; ++i) {
        const float a = kPi * .5F + 2 * kPi * i / 10, r = i % 2 ? .4F : 1;
        p.push_back({r * std::cos(a), r * std::sin(a)});
    }
    return p;
}
std::vector<Point> FigureEight() {
    std::vector<Point> p;
    for (unsigned i = 0; i <= 64; ++i) {
        const float t = 2 * kPi * i / 64;
        p.push_back({std::sin(t), std::sin(t) * std::cos(t)});
    }
    return p;
}
std::vector<Point> DoubleCrescent() {
    // A crescent drawn twice around: repeated loops are not one rune.
    auto one = Crescent();
    auto two = one;
    two.insert(two.end(), one.begin() + 1, one.end());
    return two;
}

void TestIdentity() {
    Expect(lumos::IsLumosVulnerability(4) && !lumos::IsLumosVulnerability(1) &&
           !lumos::IsLumosVulnerability(2) && !lumos::IsLumosVulnerability(13), "only eVulnerableToSpell=4 is Lumos");
    Expect(lumos::IsLumosSpellName("spelllumas") && !lumos::IsLumosSpellName("spelllumos"), "retail class is spelllumas");
    Expect(static_cast<unsigned>(GestureSpell::Lumos) == 4 && static_cast<unsigned>(GestureSpell::Incendio) == 3,
           "persisted gesture ids are append-only");
    // Gates come from the campaign table (kMapLumosSpell rows 14, 15).
    for (unsigned id = 0; id < 14; ++id) Expect(!lumos::HasLumosProfile(id), "no Lumos before Lev3_Intro");
    Expect(lumos::HasLumosProfile(14) && lumos::HasLumosProfile(15) && lumos::HasLumosProfile(29) &&
           !lumos::HasLumosProfile(30), "profile loads from Lev3_Intro onward (row 29 included)");
    Expect(lumos::IsLumosLessonMap(14) && !lumos::IsLumosLessonMap(15), "Lev3_Intro is the lesson map");
    Expect(!lumos::SeedsLumos(14) && lumos::SeedsLumos(15), "level select seeds Lumos after the lesson map");
    Expect(lumos::IsSneakMap(22) && lumos::IsSneakMap(23) && !lumos::IsSneakMap(15) && !lumos::IsSneakMap(14),
           "only the Lev4_Sneak maps whisper");
}

void TestFlight() {
    const float locked = lumos::FlightRangeUnreal(true), free = lumos::FlightRangeUnreal(false);
    Expect(locked > 980 && locked < 1050, "locked Lumos covers about 1,000 uu in 3.3 s: " + std::to_string(locked));
    Expect(free > 4800 && free < 5000, "unlocked Lumos clamps at MaxSpeed for about 4,900 uu: " + std::to_string(free));
    auto state = lumos::BeginFlight();
    Expect(state.speed_uu == 170 && !state.expired, "launch speed is baseSpell.Speed");
    lumos::AdvanceFlight(state, .1F, true);
    Expect(std::abs(state.speed_uu - 270) < .5F, "first timer tick reaches 270 uu/s");
    lumos::AdvanceFlight(state, 1, true);
    Expect(std::abs(state.speed_uu - 295) < .5F, "homing adds only 25 uu/s^2");
    lumos::AdvanceFlight(state, 10, true);
    Expect(state.expired && state.age_s == 3.3F, "LifeSpan ends the projectile");
    const float before = state.distance_uu;
    lumos::AdvanceFlight(state, 1, true);
    Expect(state.distance_uu == before, "expired projectile no longer moves");
    float previous = 0;
    for (float d : {50.0F, 250.0F, 500.0F, 900.0F}) {
        const float t = lumos::FlightSecondsToDistance(d, true);
        Expect(t > previous && t < 3.3F, "time to distance increases");
        previous = t;
    }
    Expect(lumos::FlightSecondsToDistance(1200, true) < 0, "a locked target past ~20 m is out of range");
    Expect(lumos::FlightSecondsToDistance(1200, false) > 0, "the free flight goes further");
    Expect(lumos::FlightSecondsToDistance(0, true) == 0 && lumos::FlightSecondsToDistance(-1, true) < 0,
           "degenerate distances");
}

void TestSounds() {
    std::set<std::string> names;
    for (std::uint32_t r = 0; r < 64; ++r) names.insert(std::string(lumos::Incantation(false, r)));
    Expect(names == std::set<std::string>{"lumos6", "lumos7", "lumos8", "Spells12"}, "Rand(4) incantations");
    Expect(lumos::Incantation(true, 3) == "QSpells13_q", "sneaking incantation is whispered");
    const auto sounds = lumos::GameplaySounds();
    Expect(std::ranges::find(sounds, lumos::kGargoyleGrowl) != sounds.end() &&
           std::ranges::find(sounds, std::string_view{"QSpells13_q"}) != sounds.end(), "cook list covers every Lumos sound");
}

void TestParticles() {
    const std::array<float, 3> origin{0, 1, 0}, direction{0, 0, -1};
    const auto a = lumos::BuildLumosSpellParticles(origin, direction, .8F, 2, 10, false, 7);
    const auto b = lumos::BuildLumosSpellParticles(origin, direction, .8F, 2, 10, false, 7);
    Expect(!a.empty() && a.size() <= 128 && a.size() == b.size(), "bounded deterministic trail");
    for (std::size_t i = 0; i < a.size(); ++i)
        Expect(a[i].center == b[i].center && a[i].color == b[i].color, "both eyes see identical particles");
    const auto& young = a.back();
    Expect(young.color[0] > young.color[2], "fresh Lumos_fly sparks are golden (R,G,B order)");
    const auto later = lumos::BuildLumosSpellParticles(origin, direction, 1.9F, 2, 10, false, 7);
    Expect(later.front().color[2] > later.front().color[1] * .8F, "old sparks fade toward lavender");
    for (const auto& p : later) Expect(p.center[2] < .5F && p.center[2] > -11, "trail follows the flight path");
    const auto hit = lumos::BuildLumosSpellParticles(origin, direction, 2.05F, 2, 10, true, 7);
    const auto miss = lumos::BuildLumosSpellParticles(origin, direction, 2.05F, 2, 10, false, 7);
    const auto near_impact = [](const std::vector<OriginalSpellParticle>& particles) {
        return std::ranges::count_if(particles, [](const auto& p) { return std::abs(p.center[2] + 10) < .6F; });
    };
    Expect(hit.size() <= lumos::kMaxSpellParticles && near_impact(hit) > near_impact(miss),
           "Lumos_hit burst fits the shared spell buffer");
    for (float t : {0.0F, .5F, 1.0F, 2.0F, 3.3F})
        Expect(lumos::BuildLumosSpellParticles(origin, direction, t + 1.9F, 1.9F, 10, true, 3).size() <= lumos::kMaxSpellParticles &&
               lumos::BuildLumosSpellParticles(origin, direction, t, 3.3F, 20, false, 3).size() <= lumos::kMaxSpellParticles,
               "never more sprites than the vertex buffer holds");
    Expect(lumos::BuildLumosSpellParticles(origin, {0, 0, -5}, 1, 2, 10, false, 1).empty() &&
           lumos::BuildLumosSpellParticles(origin, direction, -1, 2, 10, false, 1).empty(), "invalid input fails closed");
}

bool Accepts(const std::vector<Point>& drawn, const std::vector<Point>& pattern) {
    const auto match = lumos::CompareGameplayLumosShape(drawn, pattern);
    return match.valid && match.score == 1;
}
std::string Describe(const std::vector<Point>& drawn, const std::vector<Point>& pattern) {
    const auto d = lumos::DescribeContour(drawn, pattern);
    return " closure=" + std::to_string(d.closure) + " solidity=" + std::to_string(d.solidity) +
           " fit=" + std::to_string(d.fit_error);
}

void TestSyntheticGesture() {
    const auto pattern = Transform(Crescent(), 0, .45F);
    unsigned accepted = 0;
    for (const auto& base : {Crescent(), Crescent(.85F, .3F), Crescent(.72F, .5F)})
        for (float angle : {-.35F, 0.0F, .35F, 1.6F, 3.1F, -2.2F})
            for (float scale : {.2F, .45F, 1.2F})
                for (float aspect : {.8F, 1.0F, 1.25F})
                    for (bool reverse : {false, true})
                        for (std::size_t seam : {std::size_t{0}, std::size_t{23}, std::size_t{51}}) {
                            const auto drawn = Transform(base, angle, scale, aspect, reverse, seam, .006F * scale);
                            Expect(Accepts(drawn, pattern), "crescent variant accepted:" + Describe(drawn, pattern));
                            ++accepted;
                        }
    // An imperfectly closed hand stroke still closes enough.
    auto gap = Transform(Crescent(), .2F, .4F);
    gap.erase(gap.end() - 3, gap.end());
    Expect(Accepts(gap, pattern), "slightly open crescent accepted:" + Describe(gap, pattern));
    const std::vector<std::pair<const char*, std::vector<Point>>> negatives{
        {"circle", Circle()}, {"teardrop", Teardrop()}, {"keyhole", Keyhole()}, {"square", Square()},
        {"open C", OpenC()}, {"coil", Coil()}, {"wave", Wave()}, {"star", Star()},
        {"figure eight", FigureEight()}, {"double crescent", DoubleCrescent()},
        {"line", {{0, 0}, {.5F, .5F}, {1, 1}}}};
    for (const auto& [name, shape] : negatives)
        for (float angle : {0.0F, 1.1F, 2.6F})
            for (bool reverse : {false, true}) {
                const auto drawn = Transform(shape, angle, .4F, 1, reverse);
                Expect(!Accepts(drawn, pattern), std::string(name) + " rejected:" + Describe(drawn, pattern));
            }
    Expect(!lumos::CompareGameplayLumosShape(Wave(), pattern).valid ||
           lumos::CompareGameplayLumosShape(Wave(), pattern).score == 0, "open stroke never scores");
    Expect(!lumos::CompareGameplayLumosShape(pattern, Circle()).valid, "a non-crescent template cannot accept anything");
    Expect(!lumos::CompareGameplayLumosShape(std::vector<Point>{{0, 0}, {0, 0}, {0, 0}}, pattern).valid,
           "degenerate input is invalid");
    std::cout << "synthetic Lumos strokes: " << accepted << " accepted variants, "
              << negatives.size() * 6 << " rejected negatives\n";
}

void TestReveal() {
    // Gargoyle: red -> change2green -> growl at 1 s -> green loop.
    gargoyle::State g;
    Expect(gargoyle::Current(g).clip == "red" && gargoyle::Current(g).loop, "gargoyle idles with red eyes");
    Expect(gargoyle::Trigger(g), "first Lumos hit starts the change and fires the own Event");
    Expect(!gargoyle::Trigger(g), "retrigger never replays the change");
    auto pose = gargoyle::Advance(g, .5F, .8F);
    Expect(pose.clip == "change2green" && !pose.loop && !pose.growl, "change plays once");
    pose = gargoyle::Advance(g, .49F, .8F);
    Expect(!pose.growl && g.phase == gargoyle::Phase::changing, "no growl before 1 s");
    pose = gargoyle::Advance(g, .02F, .8F);
    Expect(pose.growl && pose.clip == "green" && pose.restarted && pose.loop, "growl at 1 s, then green loop");
    pose = gargoyle::Advance(g, 5, .8F);
    Expect(!pose.growl && pose.clip == "green", "growl plays once");
    gargoyle::State long_clip;
    (void)gargoyle::Trigger(long_clip);
    pose = gargoyle::Advance(long_clip, 1.1F, 1.6F);
    Expect(pose.growl && pose.clip == "change2green", "finishanim waits for a longer change clip");
    pose = gargoyle::Advance(long_clip, .6F, 1.6F);
    Expect(pose.clip == "green" && !pose.growl, "green after the clip ends");
    gargoyle::State restored;
    gargoyle::Settle(restored);
    Expect(gargoyle::Current(restored).clip == "green" && !gargoyle::Trigger(restored), "save restore shows green");

    // TriggerLight TriggerTurnsOn, ChangeTime 2.
    lumos::TriggerLight light;
    light.brightness = 240 / 255.0F;
    lumos::BeginLight(light);
    Expect(lumos::LightIntensity(light) == 0, "authored light starts dark");
    lumos::AdvanceLight(light, 1);
    Expect(lumos::LightIntensity(light) == 0, "no light before the trigger");
    lumos::TriggerLightOn(light);
    lumos::AdvanceLight(light, 1);
    Expect(std::abs(lumos::LightIntensity(light) - .5F * light.brightness) < 1e-4F, "half bright after 1 s");
    lumos::AdvanceLight(light, 5);
    Expect(std::abs(lumos::LightIntensity(light) - light.brightness) < 1e-4F, "full after ChangeTime");
    lumos::TriggerLightOn(light);
    lumos::AdvanceLight(light, 1);
    Expect(light.alpha == 1, "TriggerTurnsOn stays on");
    lumos::TriggerLight toggle;
    toggle.mode = lumos::ParseLightMode("triggertoggle");
    toggle.change_time = 0;
    lumos::BeginLight(toggle);
    lumos::TriggerLightOn(toggle); lumos::AdvanceLight(toggle, .01F);
    Expect(toggle.alpha == 1, "toggle on, ChangeTime 0 is instant");
    lumos::TriggerLightOn(toggle); lumos::AdvanceLight(toggle, .01F);
    Expect(toggle.alpha == 0, "toggle off");
    lumos::TriggerLight control;
    control.mode = lumos::ParseLightMode("triggercontrol");
    lumos::BeginLight(control);
    lumos::TriggerLightOn(control); lumos::AdvanceLight(control, 2);
    lumos::UnTriggerLight(control); lumos::AdvanceLight(control, 1);
    Expect(std::abs(control.alpha - .5F) < 1e-4F, "control ramps back on UnTrigger");
    const auto warm = lumos::LightColor(32, 10);
    Expect(warm[0] > warm[1] && warm[1] > warm[2] && warm[2] < .1F, "hue 32 is a warm gold");
    const auto white = lumos::LightColor(32, 255);
    Expect(white[0] == 1 && white[1] == 1 && white[2] == 1, "saturation 255 is white");
    Expect(lumos::GlowRadiusMeters(light) >= .35F && lumos::GlowRadiusMeters(light) <= 1, "bounded glow sprite");

    // TriggeredViewFlash.
    lumos::ViewFlash flash;
    Expect(lumos::FlashTint(flash)[3] == 0, "idle flash is invisible");
    lumos::TriggerFlash(flash);
    const auto peak = lumos::FlashTint(flash);
    Expect(peak[3] > 0 && peak[3] <= lumos::kFlashComfortPeak && std::abs(peak[0] - .98F) < 1e-6F &&
           std::abs(peak[1] - .808F) < 1e-6F && std::abs(peak[2] - .3F) < 1e-6F, "ClientFlash colour, comfort-capped");
    lumos::AdvanceFlash(flash, .1F);
    Expect(lumos::FlashTint(flash)[3] < peak[3] * .4F, "decays at 10/s");
    lumos::AdvanceFlash(flash, 1);
    Expect(flash.age < 0 && lumos::FlashTint(flash)[3] == 0, "flash ends");

    // ParticleTrigger: cumulative delays, retrigger ignored while running.
    lumos::ParticleSequence sequence;
    sequence.outputs = {{"lumosplatformparticlesoff", .25F}, {"second", 1.0F}, {"third", 0.0F}};
    std::vector<std::string> due;
    lumos::AdvanceSequence(sequence, 5, &due);
    Expect(due.empty(), "idle sequence emits nothing");
    Expect(lumos::TriggerSequence(sequence) && !lumos::TriggerSequence(sequence), "dispatcher ignores Trigger while running");
    lumos::AdvanceSequence(sequence, .2F, &due);
    Expect(due.empty(), "first output waits OutDelays[0]");
    lumos::AdvanceSequence(sequence, .1F, &due);
    Expect(due == std::vector<std::string>{"lumosplatformparticlesoff"}, "first toggle at 0.25 s");
    lumos::AdvanceSequence(sequence, 1, &due);
    Expect(due.size() == 3 && due[1] == "second" && due[2] == "third" && !sequence.running, "delays are cumulative");
    Expect(lumos::TriggerSequence(sequence), "finished sequence can run again");
    lumos::ParticleSequence empty;
    Expect(!lumos::TriggerSequence(empty), "no outputs, nothing to run");

    // Mover DelayTime.
    lumos::MoverDelay mover{29, 4.5F};
    Expect(!lumos::DeferOpen(mover, false), "closing never waits");
    Expect(lumos::DeferOpen(mover, true) && lumos::DeferOpen(mover, true), "opening waits; retrigger ignored");
    Expect(!lumos::ElapseDelay(mover, 4.4F), "still waiting");
    Expect(lumos::ElapseDelay(mover, .2F), "starts after DelayTime");
    Expect(!lumos::ElapseDelay(mover, 1), "starts exactly once");
    lumos::MoverDelay instant{1, 0};
    Expect(!lumos::DeferOpen(instant, true), "DelayTime 0 opens at once");

    // LumosPlatform emitter.
    lumos::PlatformParticles platform;
    platform.actor_reference = 5;
    platform.origin = {1, -3, 2};
    platform.source_uu[1] = 20;
    auto emitter = lumos::PlatformEmitter(platform, {0, 14, 0});
    Expect(emitter.enabled && emitter.position[1] == 11 && std::abs(emitter.source_width_m - 1.92F) < 1e-5F &&
           std::abs(emitter.source_depth_m - .4F) < 1e-5F, "slab rides its AttachTag mover");
    Expect(emitter.color_start[0] > emitter.color_start[2] && emitter.color_end[2] > emitter.color_end[0],
           "gold to lavender");
    lumos::ToggleParticles(platform, false);
    Expect(!lumos::PlatformEmitter(platform, {}).enabled, "ParticleTrigger toggles emission");
    lumos::ToggleParticles(platform, false);
    lumos::ToggleParticles(platform, true);
    Expect(!lumos::PlatformEmitter(platform, {}).enabled && platform.emitting, "bParticleInstant toggles bHidden");
    std::vector<ambient::Emitter> emitters{lumos::PlatformEmitter(lumos::PlatformParticles{}, {0, 0, -2})};
    std::array<ambient::Particle, 32> particles{};
    Expect(ambient::BuildAmbientParticles(emitters, 1.5F, {0, 0, 0}, particles.data(), particles.size()) > 0,
           "platform shimmer renders through the ambient emitter path");
}

std::string Fold(std::string text) {
    for (auto& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

std::vector<Point> OwnedTemplate(const std::filesystem::path& root, const char* lesson, const char* pattern,
                                 const char* spell) {
    std::vector<hpvr_wand_vec2> points(HPVR_HP1_GESTURE_MAX_TEMPLATE_POINTS);
    std::vector<std::int32_t> segments(HPVR_HP1_GESTURE_MAX_SEGMENTS);
    hpvr_hp1_spell_profile_report report{};
    const auto status = hpvr_hp1_load_spell_profile_utf8((root / "system/HPBase.u").string().c_str(),
        (root / "Maps" / lesson).string().c_str(), pattern, spell, points.data(),
        static_cast<std::uint32_t>(points.size()), segments.data(), static_cast<std::uint32_t>(segments.size()), &report);
    if (status != HPVR_HP1_PROFILE_OK) return {};
    points.resize(report.template_point_count);
    std::vector<Point> out;
    for (const auto& p : points) out.push_back({p.x, p.y});
    return out;
}

void TestOwnedData(const std::filesystem::path& root) {
    QuestGesture gesture;
    Expect(!gesture.SelectSpell(GestureSpell::Lumos), "Lumos cannot be selected before its profile loads");
    Expect(gesture.LoadProfiles(root, true), "existing owned profiles load");
    Expect(!gesture.SelectSpell(GestureSpell::Lumos), "LoadProfiles alone does not provide Lumos");
    Expect(!gesture.LoadLumosProfile(root / "missing"), "missing data fails");
    Expect(gesture.LoadLumosProfile(root), "owned LumosPattern loads from Lev3_Intro");
    Expect(gesture.SelectSpell(GestureSpell::Lumos) && gesture.selected_spell() == GestureSpell::Lumos, "Lumos selectable");
    Expect(gesture.time_limit_seconds() == 12.0F, "Lev3_Intro DrawTime 12 overrides the class default 6");
    Expect(gesture.threshold() == .5F && std::abs(gesture.authored_accuracy() - .03F) < 1e-6F, "authored marks");
    Expect(gesture.SelectSpell(GestureSpell::Alohomora) && gesture.SelectSpell(GestureSpell::Lumos),
           "switching keeps both profiles");
    Expect(!gesture.SelectSpell(GestureSpell::Incendio), "Incendio slot stays empty here");

    const auto lumos_shape = OwnedTemplate(root, "Lev3_Intro.unr", "LumosPattern", "spelllumas");
    Expect(lumos_shape.size() == 26, "LumosPattern has 26 points");
    const float closure = std::hypot(lumos_shape.front()[0] - lumos_shape.back()[0], lumos_shape.front()[1] - lumos_shape.back()[1]);
    Expect(closure < .02F, "retail stroke closes (0.009)");
    Expect(Accepts(lumos_shape, lumos_shape), "retail template matches itself:" + Describe(lumos_shape, lumos_shape));
    for (float angle : {-.35F, .35F, 2.0F})
        for (bool reverse : {false, true}) {
            auto drawn = lumos_shape;
            for (auto& p : drawn) p = {p[0] - .5F, p[1] - .5F};
            drawn = Transform(drawn, angle, .7F, 1, reverse, 0, .004F);
            Expect(Accepts(drawn, lumos_shape), "rotated retail crescent accepted:" + Describe(drawn, lumos_shape));
        }
    float worst_fit = 0, low_solidity = 1, high_solidity = 0;
    for (const auto& base : {Crescent(), Crescent(.85F, .3F), Crescent(.72F, .5F)})
        for (float angle : {0.0F, 1.6F, -2.2F})
            for (float aspect : {.8F, 1.0F, 1.25F})
                for (bool reverse : {false, true}) {
                    const auto drawn = Transform(base, angle, .4F, aspect, reverse, 17, .003F);
                    Expect(Accepts(drawn, lumos_shape), "synthetic crescent matches the retail template:" + Describe(drawn, lumos_shape));
                    const auto d = lumos::DescribeContour(drawn, lumos_shape);
                    worst_fit = std::max(worst_fit, d.fit_error);
                    low_solidity = std::min(low_solidity, d.solidity);
                    high_solidity = std::max(high_solidity, d.solidity);
                }
    std::cout << "synthetic vs retail crescent: worst fit=" << worst_fit << " solidity=" << low_solidity
              << ".." << high_solidity << '\n';
    struct Other { const char* lesson; const char* pattern; const char* spell; };
    for (const auto& other : {Other{"Lev_Tut1.unr", "FlipPattern", "spellFlip"}, Other{"Lev_Tut3.unr", "AlohoPattern", "spellAloho"},
                              Other{"Lev_Tut3.unr", "LevPattern", "SPELLLEV"}, Other{"Lev2_Inc_A.unr", "IncendioPattern", "spellIncendio"}}) {
        const auto shape = OwnedTemplate(root, other.lesson, other.pattern, other.spell);
        if (shape.empty()) { std::cout << "owned " << other.pattern << ": not available, skipped\n"; continue; }
        std::cout << "owned " << other.pattern << ":" << Describe(shape, lumos_shape) << '\n';
        Expect(!Accepts(shape, lumos_shape), std::string("Lumos rejects ") + other.pattern + Describe(shape, lumos_shape));
        for (float angle : {.4F, 1.8F, 3.0F}) {
            auto drawn = shape;
            for (auto& p : drawn) p = {p[0] - .5F, p[1] - .5F};
            drawn = Transform(drawn, angle, .8F, 1, true);
            Expect(!Accepts(drawn, lumos_shape), std::string("Lumos rejects rotated ") + other.pattern);
        }
        if (std::string_view(other.pattern) == "AlohoPattern") {
            const auto aloho = CompareGameplayAlohomoraShape(lumos_shape, shape);
            Expect(!aloho.valid || aloho.score == 0, "Alohomora's keyhole comparer rejects the Lumos crescent");
        }
    }
    std::cout << "owned LumosPattern:" << Describe(lumos_shape, lumos_shape) << '\n';

    // Lev3_Intro SpellLearnTrigger0 (the Lumos lesson metadata).
    const auto intro = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Intro.unr");
    const auto lesson = lumos::LoadLesson(root, intro);
    Expect(lesson.valid, "Lumos lesson loads: " + lesson.error);
    Expect(lesson.spell == charms::Spell::lumos && Fold(lesson.pattern_class) == "lumospattern" &&
           lesson.draw_seconds == 12 && std::abs(lesson.accuracy - .03F) < 1e-6F, "DrawTime 12, fAccuracy 0.03");
    Expect(lesson.pass_marks == std::array<float, 4>{.5F, .65F, .8F, .95F} &&
           lesson.house_points == std::array<unsigned, 4>{5, 10, 15, 20}, "compiled PassMark and house points");
    Expect(Fold(lesson.event) == lumos::kLessonEvent, "lesson Event CUTFLIPBEGIN");
    Expect(Fold(charms::LessonLine(lesson, "LessonIntro")) == "quirrell_lesson_98", "Quirrell's Lumos lesson intro");
    Expect(!lumos::LoadLesson(root, hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev_Tut3.unr")).valid,
           "Lev_Tut3 has no Lumos lesson");
    const auto charms_lessons = charms::LoadLessons(root, hpvr::wand::inspect_hp1_actor_visuals(root / "Maps/Lev_Tut3.unr"));
    Expect(charms_lessons[0].valid && charms_lessons[1].valid, "the charms lessons are unchanged");

    // Every sound the Lumos maps append resolves and decodes from the owned HPSounds.u.
    const auto sounds = root / "system/HPSounds.u";
    const auto table = hpvr::wand::inspect_hp1_package_link_table(sounds);
    for (const auto name : lumos::GameplaySounds()) {
        std::int32_t reference = 0;
        unsigned matches = 0;
        for (const auto& e : table.exports)
            if (e.qualified_class_name == "Engine.Sound" && !e.object_path.empty() &&
                Fold(e.object_path.back()) == Fold(std::string(name))) { if (!reference) reference = e.reference; ++matches; }
        Expect(reference != 0, "owned sound exists: " + std::string(name));
        const auto decoded = hpvr::wand::load_hp1_mpeg_sound(sounds, reference);
        Expect(decoded.status == hpvr::wand::Hp1ProfileStatus::ok, "owned sound decodes: " + std::string(name) + " " + decoded.error);
        std::cout << "  sound " << name << " exports=" << matches << '\n';
    }
}

// The six shipped maps contain no Lumos receivers, so their event graphs,
// fingerprints and runtime are unchanged by the Lumos hooks.
void TestShippedMapsUnaffected(const std::filesystem::path& root) {
    for (const auto* name : {"Lev_Tut1.unr", "Lev_Tut1b.unr", "Lev_Tut2.unr", "Lev_Tut3.unr", "Lev_Tut3b.unr", "Lev2_HogFront.unr"}) {
        const auto census = hpvr::wand::inspect_hp1_actor_visuals(root / "Maps" / name);
        Expect(census.status == hpvr::wand::Hp1ProfileStatus::ok, std::string("shipped census ") + name);
        MapEventGraph graph;
        Expect(graph.Load(census), std::string("shipped graph ") + name);
        unsigned receivers = 0, other = 0;
        for (const auto& a : census.actors) {
            const auto cls = Fold(a.qualified_class_name);
            receivers += cls == "harrypotter.gargoyle" || cls == "hpparticle.lumosplatform";
            if (cls == "hpbase.triggeredviewflash" || cls == "engine.particletrigger") {
                ++other;
                // Every ParticleTrigger/ViewFlash is a graph node (old saves restore through the pre_particle
                // fingerprint).
                Expect(graph.Find(a.actor_reference) != nullptr,
                       std::string("ParticleTrigger/ViewFlash is a graph node in ") + name);
            }
            if (cls == "hpbase.spelltrigger")
                for (const auto& p : a.serialized_properties)
                    receivers += Fold(p.name) == "evulnerabletospell" && p.value.size() == 1 && lumos::IsLumosVulnerability(p.value[0]);
        }
        std::cout << "  shipped " << name << " Lumos receivers=" << receivers << " other particle/flash=" << other << '\n';
        Expect(receivers == 0, std::string("no Lumos receivers in shipped map ") + name);
    }
}

// Lev3_Lumos platform movers: invisible (PF_Invisible) but they must produce
// solid triangles, and the reveal receivers must enter the event graph.
void TestOwnedLumosMap(const std::filesystem::path& root) {
    const auto map = root / "Maps/Lev3_Lumos.unr";
    if (!std::filesystem::exists(map)) { std::cout << "owned Lev3_Lumos: skipped\n"; return; }
    const auto census = hpvr::wand::inspect_hp1_actor_visuals(map);
    Expect(census.status == hpvr::wand::Hp1ProfileStatus::ok, "Lev3_Lumos census");
    MapEventGraph graph;
    Expect(graph.Load(census), "Lev3_Lumos event graph loads with the reveal receivers");
    unsigned gargoyles = 0, flashes = 0, particle_triggers = 0, lights = 0, lumos_triggers = 0, platforms = 0;
    std::set<std::string> platform_tags;
    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        const auto* node = graph.Find(a.actor_reference);
        if (cls == "harrypotter.gargoyle") { ++gargoyles; Expect(node && node->kind == MapEventNodeKind::actor, "gargoyle node"); }
        if (cls == "hpbase.triggeredviewflash") { ++flashes; Expect(node && node->kind == MapEventNodeKind::actor, "flash node"); }
        if (cls == "engine.particletrigger") { ++particle_triggers; Expect(node && node->kind == MapEventNodeKind::particle_trigger, "particle trigger node"); }
        if (cls == "engine.triggerlight") ++lights;
        if (cls == "hpparticle.lumosplatform") { ++platforms; platform_tags.insert(Fold(a.tag)); }
        if (cls == "hpbase.spelltrigger")
            for (const auto& p : a.serialized_properties)
                if (Fold(p.name) == "evulnerabletospell" && p.value.size() == 1 && lumos::IsLumosVulnerability(p.value[0]))
                    ++lumos_triggers;
    }
    Expect(gargoyles == 10 && flashes == 11 && particle_triggers == 4 && lights == 10 && lumos_triggers == 10 &&
           platforms == 15, "Lev3_Lumos reveal census: " + std::to_string(gargoyles) + " gargoyles " +
           std::to_string(flashes) + " flashes " + std::to_string(particle_triggers) + " particle triggers " +
           std::to_string(lumos_triggers) + " Lumos triggers " + std::to_string(platforms) + " platforms");
    const auto context = hpvr::wand::prepare_hp1_bsp_build_context(root, map);
    Expect(context.status() == hpvr::wand::Hp1ProfileStatus::ok, "Lev3_Lumos BSP context");
    unsigned movers = 0, solid = 0, ui_bit = 0;
    for (const auto& a : census.actors) {
        const auto cls = Fold(a.qualified_class_name);
        if (!cls.starts_with("engine.") || !cls.ends_with("mover")) continue;
        std::string attach;
        std::int32_t brush = 0;
        float delay = 0;
        for (const auto& p : a.serialized_properties) {
            const auto name = Fold(p.name);
            if (name == "attachtag" && p.text_value_serialized) attach = Fold(p.text_value);
            if (name == "brush" && p.object_reference_serialized) brush = p.object_reference;
            if (name == "delaytime" && p.value.size() == 4) std::memcpy(&delay, p.value.data(), 4);
        }
        if (!platform_tags.contains(attach) || brush <= 0) continue;
        ++movers;
        const auto model = hpvr::wand::build_hp1_textured_bsp_scene(root, map, .02F, 4096, brush, &context, false);
        Expect(model.status == hpvr::wand::Hp1ProfileStatus::ok && !model.vertices.empty() &&
               model.fallback_triangle_count == 0 && model.omitted_triangle_count == 0,
               "platform brush builds complete triangles: " + a.object_name);
        const bool invisible = std::ranges::all_of(model.vertices, [](const auto& v) { return (v.polygon_flags & 1U) != 0; });
        solid += invisible;
        Expect(std::ranges::all_of(model.vertices, [](const auto& v) {
                   const auto flags = lumos::PlatformPolygonFlags(v.polygon_flags);
                   return (flags & 1U) != 0 && (flags & 8U) == (v.polygon_flags & 8U);
               }), "runtime rule draws every platform invisible without changing solidity");
        ui_bit += std::ranges::any_of(model.vertices, [](const auto& v) { return (v.polygon_flags & 0x40000000U) != 0; });
        std::cout << "  platform mover " << a.object_name << " attach=" << attach << " delay=" << delay
                  << " vertices=" << model.vertices.size() << " decoded=" << model.decoded_texture_count
                  << " fallback=" << model.fallback_triangle_count << " invisible=" << invisible
                  << (model.error.empty() ? "" : " error=" + model.error) << '\n';
    }
    // Not asserted: the wand brush loader reports PF_Invisible on only part of the platform brushes;
    // all 15 are invisible in retail.
    std::cout << "owned Lev3_Lumos: " << movers << " platform movers, " << solid
              << " already PF_Invisible in the wand loader, " << ui_bit << " carrying bit 0x40000000\n";
    Expect(movers == 15, "every LumosPlatform has an AttachTag mover");
}
}  // namespace

int main() {
    try {
        TestIdentity();
        TestFlight();
        TestSounds();
        TestParticles();
        TestSyntheticGesture();
        TestReveal();
        if (const char* root = std::getenv("HPVR_TEST_HP1_DATA_ROOT"); root && root[0] &&
            std::filesystem::exists(std::filesystem::path(root) / "Maps/Lev3_Intro.unr")) {
            TestOwnedData(root);
            TestOwnedLumosMap(root);
            TestShippedMapsUnaffected(root);
        }
        else std::cout << "owned Lumos data: skipped (set HPVR_TEST_HP1_DATA_ROOT)\n";
        std::cout << "lumos: PASS (" << checks << " checks)\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "lumos: FAIL: " << error.what() << '\n';
        return 1;
    }
}
