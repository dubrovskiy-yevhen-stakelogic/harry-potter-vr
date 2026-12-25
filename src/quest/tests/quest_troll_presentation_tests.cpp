#include "hpvr/quest_troll_presentation.h"

#include <iostream>
#include <set>
#include <stdexcept>

namespace t = hpvr::quest::troll;

int main() {
    try {
        unsigned checks = 0;
        const auto check = [&](bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); };

        std::set<std::string> unique;
        for (const auto s : t::kTrollChapterSounds) {
            std::string folded(s);
            for (auto& ch : folded) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            unique.insert(folded);
        }
        check(unique.size() == t::kTrollChapterSounds.size(), "the sound census has no duplicates");

        t::ChaseEvent door{t::ChaseEventKind::ambient_door, {}, 0, 1};
        check(t::SoundsFor(door).size() == 1 && t::SoundsFor(door)[0].ends_with("wood_door_open1"), "door variant 1 opens");
        check(t::SoundsFor(t::ChaseEvent{t::ChaseEventKind::club_kill})[0].ends_with("troll_club_hit"), "club kill sound");
        check(t::SoundsFor(t::ChaseEvent{t::ChaseEventKind::reached_point}).empty(), "silent events play nothing");
        t::BossEvent boom{t::BossEventKind::object_exploded};
        boom.object = t::ThrowKind::stone;
        check(t::SoundsFor(boom)[0].ends_with("hit_stone"), "explosions use the per-object hit sound");
        check(t::SoundsFor(t::BossEvent{t::BossEventKind::troll_concussed}).size() == 2, "concussion plays club hit and defeat");
        check(t::DialogueFor(t::BossEvent{t::BossEventKind::ron_cast_line}) == "ron_new_21" &&
                  t::DialogueFor(t::BossEvent{t::BossEventKind::ron_hurt}) == "EmotiveRon3",
              "Ron's scripted lines");
        for (unsigned k = 0; k < 5; ++k) {
            const auto sound = t::kTrollChapterSounds[19 + k];
            check(sound.ends_with(t::kThrowSpecs[k].hit_sound.substr(t::kThrowSpecs[k].hit_sound.find('.') + 1)),
                  "hit sound table matches the throw specs");
        }

        // Live spell targets and their resolution.
        t::WashroomLayout layout;
        layout.sinks = {{15813, -2273, -479}, {15866, -2273, -479}};
        t::BossFight fight;
        t::LoadFight(fight, layout, {});
        t::StartFight(fight);
        for (int i = 0; i < 400 && fight.objects.empty(); ++i) t::AdvanceFight(fight, .01F, {15663, -2101, -459});
        check(!fight.objects.empty(), "a throwable exists");
        auto targets = t::SpellTargets(fight);
        check(targets.size() == 3, "one throwable and two sinks are targetable");
        const auto m = t::PackageMeters(fight.objects[0].position);
        bool inside = true;
        for (unsigned i = 0; i < 3; ++i) inside = inside && m[i] >= targets[0].bounds_min[i] && m[i] <= targets[0].bounds_max[i];
        check(inside && targets[0].bounds_max[1] - targets[0].bounds_min[1] > .79F, "throwable box surrounds it in package meters");
        for (const auto& d : targets) check(d.actor_reference > 0, "synthetic target references are positive");
        check(targets[0].actor_reference == t::kThrowableTargetBase + static_cast<std::int32_t>(fight.objects[0].id) &&
                  targets[1].actor_reference == t::kSinkTargetBase && targets[2].actor_reference == t::kSinkTargetBase + 1,
              "throwables and sinks use their reserved reference ranges");

        // Runtime path: SpellTargets -> QuestSpellTargets -> Consume -> ApplySpellTarget.
        hpvr::quest::QuestSpellTargets runtime;
        check(t::InstallSpellTargets(runtime, fight) && runtime.TargetCount() == 3, "QuestSpellTargets accepts the troll targets");
        hpvr::quest::FlipendoEvent cast;
        cast.serial = 1;
        cast.score = 1;
        cast.threshold = .5F;
        std::array<float, 3> center{};
        for (unsigned i = 0; i < 3; ++i) center[i] = (targets[0].bounds_min[i] + targets[0].bounds_max[i]) / 2;
        cast.locked_origin = {center[0] + 3, center[1], center[2]};
        cast.locked_direction = {-1, 0, 0};
        hpvr::quest::SpellTargetResult hit;
        check(runtime.Consume(cast, &hit) && hit.hit && hit.actor_reference == targets[0].actor_reference,
              "a Flipendo aimed at the throwable hits it through QuestSpellTargets");
        auto events = t::ApplySpellTarget(fight, hit.actor_reference);
        check(events.size() == 1 && events[0].kind == t::BossEventKind::object_exploded && fight.objects.empty(), "target hit explodes it");
        events = t::ApplySpellTarget(fight, targets[2].actor_reference);
        check(events.size() == 1 && events[0].kind == t::BossEventKind::sink_broken && events[0].id == 1, "sink target breaks sink 1");
        check(t::SpellTargets(fight).size() == 1 && t::ApplySpellTarget(fight, -42).empty() &&
                  t::ApplySpellTarget(fight, t::kThrowableTargetBase + 9999).empty() && t::ApplySpellTarget(fight, 42).empty(),
              "broken sinks and stale ids drop out");
        check(t::InstallSpellTargets(runtime, fight) && runtime.TargetCount() == 1, "the live list shrinks with the fight");
        t::ApplySpellTarget(fight, t::kSinkTargetBase);
        check(t::SpellTargets(fight).empty() && !t::InstallSpellTargets(runtime, fight) && runtime.TargetCount() == 0,
              "an empty list clears the installed targets instead of leaving stale ones");

        // Arena fence: BlockPlayer1 (yaw 17104, half extents 300 x 10).
        std::vector<t::Fence> fences{{{15697, -2121, -344}, 300, 10, 200, 17104, "blockplayerbroomtroll", false}};
        const t::Vec inside_point{15697 + 3, -2121, -430};
        check(t::ConstrainToFences(fences, inside_point, 17) == inside_point, "an open fence does not block");
        fences[0].blocking = true;
        const auto pushed = t::ConstrainToFences(fences, inside_point, 17);
        check(t::Length2d(t::Sub(pushed, fences[0].center)) > 26.9F && t::Length2d(t::Sub(pushed, fences[0].center)) < 27.1F,
              "a blocking fence pushes the player out of its thin side");
        check(t::ConstrainToFences(fences, {15697, -2121, 100}, 17)[2] == 100, "the fence has a finite height");
        {
            // CT_AlignedCylinder BlockAll and the player half height.
            std::vector<t::Fence> pillar{{{0, 0, 0}, 24, 24, 40, 0, "blockall", true, true, true}};
            const auto out = t::ConstrainToFences(pillar, {10, 0, 0}, 15);
            check(std::abs(out[0] - 39) < .01F && out[1] == 0, "a cylinder fence pushes radially to radius + player radius");
            check(t::ConstrainToFences(pillar, {10, 0, 70}, 15)[0] == 10, "above the cylinder is clear");
            check(t::ConstrainToFences(pillar, {10, 0, 70}, 15, 42)[0] > 38, "the player's half height overlaps it");
        }

        std::cout << "TROLL_PRESENTATION_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "TROLL_PRESENTATION_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
