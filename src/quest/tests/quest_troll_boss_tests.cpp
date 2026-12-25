#include "hpvr/quest_troll_boss.h"

#include <iostream>
#include <stdexcept>

namespace t = hpvr::quest::troll;

namespace {
std::size_t Count(const std::vector<t::BossEvent>& events, t::BossEventKind kind) {
    std::size_t n = 0;
    for (const auto& e : events) n += e.kind == kind;
    return n;
}
void Append(std::vector<t::BossEvent>& all, std::vector<t::BossEvent> more) {
    all.insert(all.end(), more.begin(), more.end());
}
// Harry stands at CutScene1's cutmark19 by default.
constexpr t::Vec kHarry{15663, -2101, -459};
}  // namespace

int main() {
    try {
        unsigned checks = 0;
        const auto check = [&](bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); };

        t::WashroomLayout layout;
        for (int i = 0; i < 10; ++i) layout.sinks.push_back({15813.F + 55.F * static_cast<float>(i), -2274, -479});
        t::BossConfig config;
        t::BossFight fight;
        check(t::LoadFight(fight, layout, config), "fight loads");
        check(t::AdvanceFight(fight, .5F, kHarry).empty() && fight.club == t::ClubPhase::start, "nothing moves before bathroomron");

        auto events = t::StartFight(fight);
        check(Count(events, t::BossEventKind::combat_started) == 1 && Count(events, t::BossEventKind::club_levitate_loop) == 1 &&
                  Count(events, t::BossEventKind::ron_cast_line) == 1 && fight.ron == t::RonPhase::casting,
              "BathroomRon.Trigger starts combat and the club; the club sends Ron to casting");
        check(t::StartFight(fight).empty(), "the fight starts once");
        const float target_z = layout.troll.center[2] + layout.troll.height / 2 + layout.club_height + 125;
        check(std::abs(fight.club_target[2] - target_z) < .01F, "club target is above the troll's head (+125)");

        // Club waits 2 s, then rises at LevitatingSpeed 10.
        events = t::AdvanceFight(fight, .25F, kHarry);
        for (int i = 0; i < 7; ++i) Append(events, t::AdvanceFight(fight, .25F, kHarry));
        check(std::abs(fight.club_position[2] - layout.club[2]) < .01F, "club stays put for 2 s");
        for (int i = 0; i < 4; ++i) Append(events, t::AdvanceFight(fight, .25F, kHarry));
        check(std::abs(fight.club_position[2] - layout.club[2] - 10) < .2F && Count(events, t::BossEventKind::club_trail_fx) == 1,
              "club rises 10 uu/s with the PeevesTrail effect");

        // Throw cycle: pipe, toilet, sink, stone, wood, then pipe again.
        std::vector<t::ThrowKind> thrown;
        for (const auto& e : events) if (e.kind == t::BossEventKind::throw_started) thrown.push_back(e.object);
        std::size_t roars = 0;
        for (int i = 0; i < 400 && thrown.size() < 6; ++i) {
            const auto step = t::AdvanceFight(fight, .1F, kHarry);
            for (const auto& e : step) {
                if (e.kind == t::BossEventKind::throw_started) thrown.push_back(e.object);
                if (e.kind == t::BossEventKind::troll_roar) ++roars;
            }
            Append(events, step);
        }
        check(thrown.size() == 6 && thrown[0] == t::ThrowKind::pipe && thrown[1] == t::ThrowKind::toilet &&
                  thrown[2] == t::ThrowKind::sink && thrown[3] == t::ThrowKind::stone && thrown[4] == t::ThrowKind::wood &&
                  thrown[5] == t::ThrowKind::pipe,
              "the throw cycle is fixed");
        check(Count(events, t::BossEventKind::released) >= 5 && Count(events, t::BossEventKind::grab_sound) >= 5 &&
                  Count(events, t::BossEventKind::whoosh) >= 5,
              "each throw plays grab and whoosh and is released at frame 0.6");

        // Flipendo: a held object explodes, a sink breaks once.
        t::BossFight flip;
        t::LoadFight(flip, layout, config);
        t::StartFight(flip);
        for (int i = 0; i < 400 && !flip.held; ++i) t::AdvanceFight(flip, .01F, kHarry);
        check(flip.held.has_value(), "the troll picks up an object");
        const auto hand = flip.objects.front().position;
        auto hit = t::FlipendoAt(flip, hand, 10);
        check(Count(hit, t::BossEventKind::object_exploded) == 1 && hit[0].by_spell && !flip.held && flip.objects.empty(),
              "Flipendo explodes the held object");
        hit = t::FlipendoAt(flip, layout.sinks[3], 5);
        check(Count(hit, t::BossEventKind::sink_broken) == 1 && hit[0].id == 3 && t::FlipendoAt(flip, layout.sinks[3], 5).empty(),
              "placed sinks break once");
        bool released_after = false;
        for (int i = 0; i < 300; ++i)
            released_after = released_after || Count(t::AdvanceFight(flip, .01F, kHarry), t::BossEventKind::released) > 0;
        check(!released_after || flip.throwing == false, "a destroyed held object is not released");

        // Retail physics vs the VR reach option: the reach option lands on the target.
        t::BossConfig reach = config;
        reach.reach_target = true;
        t::BossFight aimed;
        t::LoadFight(aimed, layout, reach, 11);
        t::StartFight(aimed);
        std::size_t harry_hits = 0, ron_hits = 0, floor = 0;
        for (int i = 0; i < 2400 && aimed.troll != t::TrollPhase::concussed; ++i) {
            for (const auto& e : t::AdvanceFight(aimed, .05F, kHarry)) {
                if (e.kind == t::BossEventKind::victim_hit && e.victim == t::Victim::harry) ++harry_hits;
                if (e.kind == t::BossEventKind::victim_hit && e.victim == t::Victim::ron) ++ron_hits;
                if (e.kind == t::BossEventKind::object_exploded && !e.by_spell) ++floor;
            }
            // After 30 s Harry defends Ron: Flipendo every object thrown at him.
            if (i > 600)
                for (std::size_t k = 0; k < aimed.objects.size();)
                    if (aimed.objects[k].flying && aimed.objects[k].aimed_at == t::Victim::ron)
                        t::FlipendoAt(aimed, aimed.objects[k].position, 5);
                    else ++k;
        }
        check(harry_hits > 0 && ron_hits > 0, "VR reach throws hit both Harry (80%) and Ron (20%)");
        check(aimed.troll == t::TrollPhase::concussed, "the club still wins the fight even while Ron is hit");

        // Ron hits push the club back; repeated hits reset rather than stack.
        t::BossConfig no_throws = config;
        no_throws.breathe_seconds = 1e4F;  // keep the troll from throwing during this check
        t::BossFight back;
        t::LoadFight(back, layout, no_throws);
        t::StartFight(back);
        for (int i = 0; i < 2000 && back.club != t::ClubPhase::moving; ++i) t::AdvanceFight(back, .05F, kHarry);
        check(back.club == t::ClubPhase::moving, "club reaches the moving state");
        for (int i = 0; i < 600; ++i) t::AdvanceFight(back, .05F, kHarry);
        const float before = back.club_elapsed;
        t::Throwable rock;
        rock.kind = t::ThrowKind::stone; rock.position = back.layout.ron.center; rock.held = false; rock.flying = true;
        back.objects.push_back(rock);
        auto hurt = t::AdvanceFight(back, .01F, kHarry);
        check(Count(hurt, t::BossEventKind::ron_hurt) == 1 && back.going_backwards && back.ron == t::RonPhase::hurt,
              "a hit on Ron starts MoveBackwards");
        for (int i = 0; i < 50; ++i) t::AdvanceFight(back, .01F, kHarry);
        back.objects.push_back(rock);
        t::AdvanceFight(back, .01F, kHarry);
        check(std::abs(back.backwards_left - (layout.time_backwards - .01F)) < .02F, "a second hit resets the 1 s window");
        for (int i = 0; i < 150; ++i) t::AdvanceFight(back, .01F, kHarry);
        const float regress = before - back.club_elapsed;
        const float per_second = layout.move_backwards_speed / back.club_distance * layout.time_to_hit;
        check(regress > per_second * 1.2F && regress < per_second * 1.8F, "about 1.5 s of regression for two overlapping hits");
        check(back.ron == t::RonPhase::casting, "Ron returns to casting after the hurt animation");

        // Retail throws, full fight: club arrives after TimeToHit, falls on the troll, VictoryCutscene at 70%.
        t::BossFight win;
        t::LoadFight(win, layout, config, 3);
        t::StartFight(win);
        std::vector<t::BossEvent> all;
        float elapsed = 0, max_rate = 1, victory_at = -1;
        bool roar_after_fast = false;
        for (int i = 0; i < 2400 && victory_at < 0; ++i) {
            const auto step = t::AdvanceFight(win, .05F, kHarry);
            elapsed += .05F;
            max_rate = std::max(max_rate, win.throw_rate);
            for (const auto& e : step) {
                if (e.kind == t::BossEventKind::troll_roar && win.throw_rate >= 1.5F) roar_after_fast = true;
                if (e.kind == t::BossEventKind::victory) victory_at = elapsed;
            }
            Append(all, step);
        }
        check(Count(all, t::BossEventKind::club_falling) == 1 && Count(all, t::BossEventKind::ron_end_cast) == 1,
              "club falls once and Ron releases the spell");
        check(Count(all, t::BossEventKind::club_hit_troll) == 1 && Count(all, t::BossEventKind::club_miss_fallback) == 0,
              "the falling club lands on the troll");
        check(victory_at > 70 && victory_at < 80, "victory follows the 2 s wait, the 29 s rise, the 40 s lerp and the knockout");
        for (const auto& e : all) if (e.kind == t::BossEventKind::victory) check(e.tag == "victorycutscene", "victory dispatches the troll's Event");
        check(max_rate > 1.9F && !roar_after_fast, "ThrowRate climbs toward 2 and suppresses roars from 1.5");
        check(t::ClubProgress(win) == 1 && win.troll == t::TrollPhase::concussed && win.objects.size() <= 5,
              "knocked-out troll keeps no held object");
        const auto retail_hits = Count(all, t::BossEventKind::victim_hit);
        all.clear();
        for (int i = 0; i < 100; ++i) Append(all, t::AdvanceFight(win, .05F, kHarry));
        check(Count(all, t::BossEventKind::victory) == 0 && Count(all, t::BossEventKind::throw_started) == 0, "victory fires once and throwing stops");

        // Ron in EndCast ignores damage.
        rock.position = win.layout.ron.center;
        win.objects.push_back(rock);
        all = t::AdvanceFight(win, .01F, kHarry);
        check(Count(all, t::BossEventKind::victim_hit) == 1 && Count(all, t::BossEventKind::ron_hurt) == 0, "EndCast ignores TakeDamage");

        // Soft-lock guard: an offset troll makes the club miss; the fallback concusses it anyway.
        t::WashroomLayout offset = layout;
        t::BossFight miss;
        t::LoadFight(miss, offset, config);
        t::StartFight(miss);
        miss.layout.troll.center[0] += 400;  // the troll moved after the club locked its target
        bool fallback = false, won = false;
        for (int i = 0; i < 2400 && !won; ++i)
            for (const auto& e : t::AdvanceFight(miss, .05F, kHarry)) {
                fallback = fallback || e.kind == t::BossEventKind::club_miss_fallback;
                won = won || e.kind == t::BossEventKind::victory;
            }
        check(fallback && won, "a missed club still ends the fight");

        check(t::kThrowSpecs[1].damage == 15 && t::kThrowSpecs[2].damage == 15 && t::kThrowSpecs[0].damage == 8 &&
                  t::kThrowSpecs[1].fragments == 2,
              "toilet and sink do 15 damage; toilet breaks in two");

        // Retail presentation: Ron's clips, Hermione's shiver loop, cooked clip lengths.
        {
            t::BossConfig lengths;
            const auto applied = t::ApplyClipLengths(lengths,
                [](std::string_view clip) { return clip == "throw" ? 2.4F : clip == "knockout" ? 4.F : clip == "roar" ? 1.8F : 0.F; },
                [](std::string_view clip) { return clip == "cast" ? .8F : clip == "land1" ? .9F : clip == "release" ? 100.F : 0.F; });
            check(applied == 5 && lengths.throw_seconds == 2.4F && lengths.knockout_seconds == 4.F && lengths.roar_seconds == 1.8F &&
                      lengths.breathe_seconds == 1.5F && lengths.ron_cast_seconds == .8F && lengths.ron_hurt_seconds == .9F &&
                      lengths.ron_release_seconds == 1.F,
                  "cooked clip lengths replace placeholders; missing or absurd ones keep them");
            t::BossFight ron;
            check(t::LoadFight(ron, layout, lengths), "length fight loads");
            check(t::RonClip(ron) == "breathe", "Ron idles before the fight");
            t::StartFight(ron);
            check(t::RonClip(ron) == "cast", "Ron starts casting with 'cast'");
            t::AdvanceFight(ron, .2F, kHarry); t::AdvanceFight(ron, .2F, kHarry);
            t::AdvanceFight(ron, .2F, kHarry); t::AdvanceFight(ron, .25F, kHarry);
            check(t::RonClip(ron) == "levitate", "then loops 'levitate' (casting.AnimEnd)");
            ron.ron = t::RonPhase::hurt; ron.ron_time = 0;
            check(t::RonClip(ron) == "land1", "stateHurt plays 'land1'");
            ron.ron = t::RonPhase::end_cast; ron.ron_time = 0;
            check(t::RonClip(ron) == "release", "EndCast plays 'release'");
            ron.ron_time = 2;
            check(t::RonClip(ron) == "breathe", "then loops 'breathe'");

            t::HermioneShiver shiver;
            std::size_t full = 0, short_loops = 0;
            bool started = false;
            std::string_view previous;
            for (int i = 0; i < 3000; ++i) {
                const auto clip = t::NextShiverClip(shiver, started);
                if (clip == "shiver1") {
                    ++full;
                    check(!started || previous == "shiver2", "shiver1 starts a loop after shiver2");
                } else if (clip == "trans2shiver2") {
                    check(previous == "shiver1", "trans2shiver2 follows shiver1");
                } else {
                    check(clip == "shiver2", "only the three shiver clips");
                    if (previous != "trans2shiver2") ++short_loops;
                }
                previous = clip; started = true;
            }
            const float share = static_cast<float>(full) / static_cast<float>(full + short_loops);
            check(share > .85F && share < .95F, "90% of loops play shiver1 -> trans2shiver2 -> shiver2");
            check(t::IsThrowMeshReference(t::kThrowMeshReference) && t::IsThrowMeshReference(t::kThrowMeshReference + 4) &&
                      !t::IsThrowMeshReference(t::kThrowMeshReference + 5) && !t::IsThrowMeshReference(0x50000000),
                  "throwable mesh references are a 5-wide reserved range");
        }
        std::cout << "TROLL_BOSS_TESTS=PASS checks=" << checks << " victory_s=" << victory_at << " floor_explosions=" << floor
                  << " retail_victim_hits=" << retail_hits << " reach_harry_hits=" << harry_hits << " ron_hits=" << ron_hits << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "TROLL_BOSS_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
