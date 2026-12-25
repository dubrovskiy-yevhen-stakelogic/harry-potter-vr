// Map 11 (Lev2_Fire2) creature controllers: SpikyBush, Doxie1, FireCrab,
// rolllog, zone pain and creature projectiles.
#include <algorithm>
#include "hpvr/quest_creature_projectile.h"
#include "hpvr/quest_fire2_doxie.h"
#include "hpvr/quest_fire2_fire_crab.h"
#include "hpvr/quest_pain_zone.h"
#include "hpvr/quest_roll_log.h"
#include "hpvr/quest_fire2_spiky_bush.h"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <string_view>

using namespace hpvr::quest;
namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) { std::cerr << "FAILED: " << message << '\n'; std::exit(1); }
}
bool Is(const char* a, std::string_view b) { return a && std::string_view(a) == b; }

void SpikyBush() {
    const spiky_bush::Config config{.4F, .8F};
    for (float hz : {72.F, 90.F, 120.F}) {
        auto bush = spiky_bush::Make(7);
        unsigned volleys = 0;
        for (unsigned i = 0; i < unsigned(hz * 10); ++i) volleys += spiky_bush::Advance(bush, config, 1 / hz, 10, false).volley;
        Check(volleys == 0, "far player never draws a volley");
        for (unsigned i = 0; i < unsigned(hz * 10); ++i) volleys += spiky_bush::Advance(bush, config, 1 / hz, 2, true).volley;
        Check(volleys == 0, "cutscene suppresses proximity volleys");
        for (unsigned i = 0; i < unsigned(hz * 10); ++i) volleys += spiky_bush::Advance(bush, config, 1 / hz, 2, false).volley;
        // Each cycle is Rand(2) s sleep + 0.4 s idle: 10 s gives 7..25 volleys.
        Check(volleys >= 7 && volleys <= 25, "near player draws repeated volleys");
        Check(spiky_bush::Alive(bush), "a proximity volley never wilts the bush");
    }
    auto bush = spiky_bush::Make(3);
    Check(spiky_bush::Destroy(bush) && !spiky_bush::Destroy(bush), "spell or bump destroys exactly once");
    Check(!spiky_bush::Presentation(bush).targetable && spiky_bush::Presentation(bush).blocking, "withering bush still blocks, no longer targetable");
    unsigned wilt = 0;
    for (unsigned i = 0; i < 200; ++i) {
        const auto s = spiky_bush::Advance(bush, {.4F, .8F}, 1 / 90.F, 1, false);
        wilt += s.wilt_sound;
        Check(!s.volley, "withered bush never shoots");
    }
    Check(wilt == 1 && bush.phase == spiky_bush::Phase::withered && !spiky_bush::Presentation(bush).blocking,
          "wilt sound once after 1 s, then collision drops");
    const auto spikes = spiky_bush::Volley({0, 0, 0}, 2.4F, {0, 1, 3});
    Check(spikes.size() == 8, "eight spikes per volley");
    for (unsigned i = 0; i < 8; ++i) {
        const auto& v = spikes[i].velocity;
        Check(std::abs(std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) - 6.F) < .001F, "spikes leave at 300 UU/s");
        Check(spikes[i].damage == 1 && std::abs(spikes[i].position[1] - .144F) < 1e-4F, "1 damage, spawned DrawScale*3 UU up");
    }
    Check(spikes[0].velocity[2] > 0 && spikes[2].velocity[0] > 0 && spikes[4].velocity[2] < 0, "radial yaw spread");
    // Spike toward a capsule 1.5 m away hits; harmless (cutscene) passes through.
    creature_projectile::Capsule harry{{0, .9F, 1.5F}, .35F, .9F};
    auto spike = spikes[0];
    const auto never = [](const auto&, const auto&) { return false; };
    creature_projectile::Outcome outcome{};
    for (unsigned i = 0; i < 200 && (outcome = creature_projectile::Step(spike, 1 / 90.F, harry, never, false)) == creature_projectile::Outcome::flying; ++i) {}
    Check(outcome == creature_projectile::Outcome::hit_player, "spike reaches a nearby Harry");
    spike = spikes[0];
    for (unsigned i = 0; i < 200 && (outcome = creature_projectile::Step(spike, 1 / 90.F, harry, never, true)) == creature_projectile::Outcome::flying; ++i) {}
    Check(outcome != creature_projectile::Outcome::hit_player, "cutscene spike is harmless");
    spike = spikes[4];
    const auto floor = [](const auto&, const auto& to) { return to[1] < 0; };
    for (unsigned i = 0; i < 400 && (outcome = creature_projectile::Step(spike, 1 / 90.F, harry, floor, false)) == creature_projectile::Outcome::flying; ++i) {}
    Check(outcome == creature_projectile::Outcome::hit_world, "spike away from Harry lands (net gravity 550 UU/s^2)");
}

void Doxie() {
    doxie::Config config;
    config.air_speed = 150 * doxie::kMetersPerUnit;
    config.damage = 2;
    config.hover_to_fly = .3F;
    config.hover_to_spin = .4F;
    doxie::Player harry{{0, 1, 0}, {0, 1.6F, 0}};
    auto d = doxie::Make({10, 2, 0}, config);
    for (unsigned i = 0; i < 900; ++i) (void)doxie::Advance(d, config, 1 / 90.F, harry, false);
    Check(d.phase == doxie::Phase::hover && d.position == doxie::Vec3{10, 2, 0}, "untriggered doxie hovers in place");
    Check(doxie::Trigger(d), "DoxF wakes the doxie");
    unsigned damage = 0, bumps = 0;
    bool swooped = false;
    for (unsigned i = 0; i < 90 * 20; ++i) {
        const auto s = doxie::Advance(d, config, 1 / 90.F, harry, false);
        swooped |= d.phase == doxie::Phase::swoop;
        damage += s.damage;
        bumps += s.damage > 0;
    }
    Check(swooped && bumps > 0 && damage == 2 * bumps, "chases, swoops and bumps for int(nDoxieDamage)");
    // bCollideWorld: a wall at x=5 keeps it (and its bump) on the far side.
    auto walled = doxie::Make({10, 2, 0}, config);
    (void)doxie::Trigger(walled);
    const doxie::Blocked wall = [](const doxie::Vec3& from, const doxie::Vec3& to) { return (from[0] < 5) != (to[0] < 5); };
    float nearest = 10;
    unsigned through = 0;
    for (unsigned i = 0; i < 90 * 20; ++i) {
        through += doxie::Advance(walled, config, 1 / 90.F, harry, false, wall).damage;
        nearest = std::min(nearest, walled.position[0]);
    }
    Check(nearest >= 5 && nearest < 8 && through == 0, "a doxie does not fly through a wall");
    auto calm = doxie::Make({10, 2, 0}, config);
    (void)doxie::Trigger(calm);
    unsigned during_cutscene = 0;
    for (unsigned i = 0; i < 900; ++i) during_cutscene += doxie::Advance(calm, config, 1 / 90.F, harry, true).damage;
    Check(during_cutscene == 0, "cutscenes freeze the attack");
    auto target = doxie::Make({3, 1, 0}, config);
    Check(doxie::Flipendo(target) && !doxie::Flipendo(target), "one Flipendo hit, knockback ignores repeats");
    bool gone = false, completed = false;
    for (unsigned i = 0; i < 300; ++i) {
        const auto s = doxie::Advance(target, config, 1 / 90.F, harry, false);
        completed |= s.completed;
        gone |= !s.visible;
    }
    Check(gone && completed && target.phase == doxie::Phase::gone, "startstrength 1: knockback then KillDoxie removes it");
    Check(!doxie::Trigger(target) && !doxie::Flipendo(target), "a dead doxie ignores triggers and spells");
    doxie::Config tough = config;
    tough.start_strength = 2;
    auto strong = doxie::Make({3, 1, 0}, tough);
    (void)doxie::Flipendo(strong);
    for (unsigned i = 0; i < 200; ++i) (void)doxie::Advance(strong, tough, 1 / 90.F, harry, false);
    Check(strong.strength == 1 && strong.phase != doxie::Phase::knockback && strong.phase != doxie::Phase::dying &&
          strong.phase != doxie::Phase::gone, "surviving doxie backs off then resumes the attack");
}

void FireCrab() {
    fire_crab::Config config;
    config.attack = .3F;
    config.throw_object = .3F;
    config.flip_over = .4F;
    config.flip_back = .4F;
    const auto walk = [](const fire_crab::Vec3&, const fire_crab::Vec3& to) { return std::optional<fire_crab::Vec3>(to); };
    auto crab = fire_crab::Make({0, 0, 0}, 0, config, 11);
    unsigned blasts = 0;
    for (unsigned i = 0; i < 90 * 10; ++i) blasts += fire_crab::Advance(crab, config, 1 / 90.F, {0, 0, 20}, true, false, walk).blast.has_value();
    Check(blasts == 0 && crab.phase == fire_crab::Phase::idle, "crab ignores Harry beyond 400 UU before its first attack");
    for (unsigned i = 0; i < 90 * 4; ++i) blasts += fire_crab::Advance(crab, config, 1 / 90.F, {0, 0, 5}, false, false, walk).blast.has_value();
    Check(blasts == 0, "crab needs to be seen to attack");
    std::optional<fire_crab::Blast> first;
    for (unsigned i = 0; i < 90 * 4 && !first; ++i) first = fire_crab::Advance(crab, config, 1 / 90.F, {0, 0, 5}, true, false, walk).blast;
    Check(first.has_value() && first->velocity[2] > 39 && first->velocity[1] > 0, "seen within range: blast toward Harry, pitched up");
    // Blast physics: drag to 100 UU/s, 5 damage.
    creature_projectile::Projectile blast;
    blast.position = first->position;
    blast.velocity = first->velocity;
    blast.gravity = fire_crab::kBlastAcceleration;
    blast.terminal_speed = fire_crab::kBlastTerminal;
    blast.damage = fire_crab::kBlastDamage;
    const creature_projectile::Capsule harry{{0, .9F, 5}, .35F, .9F};
    creature_projectile::Outcome outcome{};
    const auto never = [](const auto&, const auto&) { return false; };
    for (unsigned i = 0; i < 900 && (outcome = creature_projectile::Step(blast, 1 / 90.F, harry, never, false)) == creature_projectile::Outcome::flying; ++i) {}
    Check(outcome == creature_projectile::Outcome::hit_player && blast.damage == 5, "fire blast reaches Harry at 5 m");
    // Flipendo: first hit staggers, second flips (medium crab).
    auto target = fire_crab::Make({0, 0, 0}, 0, config, 5);
    Check(fire_crab::Flipendo(target, config, {0, 0, -3}) && target.phase == fire_crab::Phase::hit, "first hit staggers");
    for (unsigned i = 0; i < 200; ++i) (void)fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -30}, false, false, walk);
    Check(target.phase == fire_crab::Phase::wander || target.phase == fire_crab::Phase::turn, "stagger returns to wandering");
    Check(fire_crab::Flipendo(target, config, {0, 0, -3}) && target.phase == fire_crab::Phase::flip, "second hit flips it");
    const auto before = target.position;
    Check(fire_crab::Flipendo(target, config, {0, 0, -3}), "hit while flipped slides it");
    unsigned blasts_on_back = 0;
    for (unsigned i = 0; i < 90 * 4; ++i) blasts_on_back += fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -3}, true, false, walk).blast.has_value();
    Check(blasts_on_back == 0 && target.phase == fire_crab::Phase::flip, "flipped crab cannot shoot for fTimeSpentOnBack");
    Check(target.position[2] > before[2] + 2, "slide pushes the crab away from the caster");
    for (unsigned i = 0; i < 90 * 3; ++i) (void)fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -30}, false, false, walk);
    Check(target.phase != fire_crab::Phase::flip, "crab flips back after 5 s");
    fire_crab::ZonePain(target);
    Check(!fire_crab::Alive(target) && !fire_crab::Flipendo(target, config, {}) &&
          !fire_crab::Advance(target, config, .1F, {}, true, false, walk).visible, "ZonePain destroys the crab");
    // Wander stays near its origin.
    auto wander = fire_crab::Make({0, 0, 0}, 0, config, 99);
    wander.phase = fire_crab::Phase::wander;
    float farthest = 0;
    for (unsigned i = 0; i < 90 * 30; ++i) {
        (void)fire_crab::Advance(wander, config, 1 / 90.F, {0, 0, 40}, false, false, walk);
        farthest = std::max(farthest, std::hypot(wander.position[0], wander.position[2]));
    }
    Check(farthest < 3, "wander is tethered near WanderDistance");
}

void RollLog() {
    roll_log::Route route;
    route.points = {{0, 0, 3.5F}, {0, 0, 7}};
    route.station_yaw = 1.5F;
    roll_log::Log log;
    Check(roll_log::Advance(log, route, .1F).targetable, "waiting log is a Flipendo target");
    for (unsigned i = 0; i < 90; ++i) (void)roll_log::Advance(log, route, 1 / 90.F);
    Check(log.position == roll_log::Vec3{}, "log waits for a spell");
    Check(roll_log::Flipendo(log, route) && !roll_log::Flipendo(log, route), "Flipendo starts the roll once");
    bool thump = false, roll_sound = false;
    for (unsigned i = 0; i < 90 * 3 / 2; ++i) {  // 7 m at 4 m/s takes 1.75 s
        const auto s = roll_log::Advance(log, route, 1 / 90.F);
        thump |= Is(s.sound, "big_boulder_thump");
        roll_sound |= Is(s.sound, "big_boulder_roll");
        if (i == 45) Check(std::abs(log.position[2] - 2.F) < .05F, "rolls at GroundSpeed 200 UU/s");
    }
    Check(!thump && roll_sound && log.phase == roll_log::Phase::rolling, "still rolling before the station");
    for (unsigned i = 0; i < 90 * 4; ++i) thump |= Is(roll_log::Advance(log, route, 1 / 90.F).sound, "big_boulder_thump");
    Check(thump && log.phase == roll_log::Phase::resting && log.position == route.points.back() && std::abs(log.yaw - 1.5F) < 1e-4F,
          "station: thump, station yaw, then justwaitforever (BH_Idle3)");
    Check(!roll_log::Flipendo(log, route) && !roll_log::Advance(log, route, .1F).targetable, "a resting log is no longer a target");
    route.behavior = roll_log::StationBehavior::die;
    roll_log::Log doomed;
    (void)roll_log::Flipendo(doomed, route);
    for (unsigned i = 0; i < 90 * 6; ++i) (void)roll_log::Advance(doomed, route, 1 / 90.F);
    Check(doomed.phase == roll_log::Phase::destroyed, "BH_Die removes the log");
}

void PainZone() {
    using namespace pain_zone;
    const Zone pit = Normalize({500, false, false});
    Check(pit.pain, "DamagePerSec implies bPainZone");
    Check(TickDamage({pit, {}, {}}) == 200 && TickDamage({pit, pit, {}}) == 400 && TickDamage({pit, pit, pit}) == 500,
          "depth 0.4/0.8/1.0 scales DamagePerSec");
    Check(TickDamage({{}, pit, pit}) == 0, "only the feet arm zone pain");
    Timer timer;
    unsigned total = 0, ticks = 0;
    for (unsigned i = 0; i < 90 * 3; ++i) {
        const auto d = Advance(timer, {Normalize({200, true, true}), {}, {}}, 1 / 90.F, true);
        total += d;
        ticks += d > 0;
        if (i == 1) Check(total == 80, "first pain tick after 0.01 s");
    }
    Check(ticks == 3 && total == 240, "then once per second");
    Check(Advance(timer, {}, 1 / 90.F, true) == 0 && timer.pain_time < 0, "leaving the zone disarms the timer");
}
// Retail cue picks and the crab's back-first throw.
void RetailCues() {
    fire_crab::Config config;
    config.attack = .3F;
    config.throw_object = .3F;
    config.flip_over = .4F;
    config.flip_back = .4F;
    const auto walk = [](const fire_crab::Vec3&, const fire_crab::Vec3& to) { return std::optional<fire_crab::Vec3>(to); };
    const auto in = [](const char* cue, const auto& set) { for (const auto* c : set) if (Is(cue, c)) return true; return false; };
    // TurnTo(Location + Location - Harry): Harry at +Z, the crab looks along -Z while it throws.
    auto crab = fire_crab::Make({0, 0, 0}, .7F, config, 11);
    crab.phase = fire_crab::Phase::wander;
    crab.next_fire = 0;
    bool facing_away = true, threw = false, back_to_wander = false;
    std::set<std::string> blasts;
    for (unsigned i = 0; i < 90 * 8; ++i) {
        const float wander_yaw = crab.phase == fire_crab::Phase::wander ? crab.yaw : crab.move_yaw;
        const bool attacking = crab.phase == fire_crab::Phase::attack || crab.phase == fire_crab::Phase::throwing;
        const auto s = fire_crab::Advance(crab, config, 1 / 90.F, {0, 0, 5}, true, false, walk);
        if (attacking && (crab.phase == fire_crab::Phase::attack || crab.phase == fire_crab::Phase::throwing))
            facing_away = facing_away && std::abs(std::remainder(crab.yaw - std::atan2(crab.position[0], crab.position[2] - 5), 6.2831853F)) < .01F;
        if (s.blast) { threw = true; Check(s.blast->velocity[2] > 35, "the blast still flies toward Harry"); Check(in(s.sound, fire_crab::kBlastSounds), "blast cue is Blast_07/08/09"); blasts.insert(s.sound); }
        if (threw && crab.phase == fire_crab::Phase::wander && !back_to_wander) {
            back_to_wander = true;
            Check(std::abs(crab.yaw - wander_yaw) < 1e-4F, "after throwing the crab turns back to vMoveDir");
        }
    }
    Check(threw && facing_away && back_to_wander, "the crab faces away from Harry while attacking");
    Check(blasts.size() >= 2, "blast cues vary (Rand(3))");
    // Every Flipendo plays Hit_01/02 (TakeSpellEffect), and the flip plays Dazed_01/02.
    auto target = fire_crab::Make({0, 0, 0}, 0, config, 5);
    (void)fire_crab::Flipendo(target, config, {0, 0, -3});
    auto s = fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -30}, false, false, walk);
    Check(in(s.hit_sound, fire_crab::kHitSounds) && !s.sound, "stagger hit plays a Hit cue once");
    Check(!fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -30}, false, false, walk).hit_sound, "the hit cue is not repeated");
    for (unsigned i = 0; i < 200; ++i) (void)fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -30}, false, false, walk);
    (void)fire_crab::Flipendo(target, config, {0, 0, -3});
    unsigned dazed = 0, hits = 0;
    for (unsigned i = 0; i < 90; ++i) {
        const auto f = fire_crab::Advance(target, config, 1 / 90.F, {0, 0, -30}, false, false, walk);
        dazed += in(f.sound, fire_crab::kDazedSounds);
        hits += in(f.hit_sound, fire_crab::kHitSounds);
    }
    Check(dazed == 1 && hits == 1, "flip: one Hit cue, then Dazed after flipover");
    // PatrolForHarry: idle chatter on some 0.5 s tether checks.
    auto chatter = fire_crab::Make({0, 0, 0}, 0, config, 99);
    chatter.phase = fire_crab::Phase::wander;
    unsigned idles = 0;
    for (unsigned i = 0; i < 90 * 30; ++i) idles += in(fire_crab::Advance(chatter, config, 1 / 90.F, {0, 0, 40}, false, false, walk).sound, fire_crab::kIdleSounds);
    Check(idles >= 5 && idles <= 40, "Fire_Crab_Idle_02..06 on about 5 of 12 tether checks");
    // Doxie KnockBack: the cue waits for hover_to_spin; ouch1/2/3 vary.
    doxie::Config dc;
    dc.hover_to_spin = .4F;
    dc.start_strength = 4;
    const doxie::Player harry{{0, 1, 0}, {0, 1.6F, 0}};
    auto d = doxie::Make({3, 1, 0}, dc);
    std::set<std::string> ouches;
    for (unsigned hit = 0; hit < 3; ++hit) {
        (void)doxie::Flipendo(d);
        float at = -1, t = 0;
        for (unsigned i = 0; i < 180; ++i) {
            const auto x = doxie::Advance(d, dc, 1 / 90.F, harry, false);
            t += 1 / 90.F;
            if (x.sound && std::string_view(x.sound).starts_with("doxy_ouch") && at < 0) { at = t; ouches.insert(x.sound); }
        }
        Check(at >= .4F - 1e-3F && at < .4F + 2 / 90.F, "ouch follows FinishAnim(hover_to_spin)");
        d.phase = doxie::Phase::hover;
    }
    Check(ouches.size() >= 2, "ouch cue varies (Rand(3))");
}
}  // namespace

int main() {
    SpikyBush();
    Doxie();
    FireCrab();
    RollLog();
    PainZone();
    RetailCues();
    std::cout << "quest_fire2_creatures_tests passed " << checks << " checks\n";
    return 0;
}
