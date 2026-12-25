#include "hpvr/quest_lev3_intro.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_lesson_speech.h"
#include "hpvr/quest_map_events.h"

#include <bit>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace hpvr;
using namespace hpvr::quest::lev3_intro;
using Property = wand::Hp1ClassDefaultProperty;
using Actor = wand::Hp1ActorVisual;
std::size_t checks = 0;
void Check(bool value, const char* label) { ++checks; if (!value) throw std::runtime_error(label); }

Property Bool(std::string name, bool value) {
    Property p; p.name = std::move(name); p.kind = 3; p.boolean_value_serialized = true; p.boolean_value = value; return p;
}
Property Int(std::string name, std::int32_t value, int index = -1) {
    Property p; p.name = std::move(name); p.kind = 2; p.array_index = index;
    const auto bits = static_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    return p;
}
Property Byte(std::string name, std::uint8_t value) {
    Property p; p.name = std::move(name); p.kind = 1; p.value = {value}; return p;
}
Property Float(std::string name, float value, int index = -1) {
    Property p; p.name = std::move(name); p.kind = 4; p.array_index = index;
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned i = 0; i < 4; ++i) p.value.push_back(static_cast<std::uint8_t>(bits >> (i * 8)));
    return p;
}
Property Text(std::string name, std::string value, int index = -1) {
    Property p; p.name = std::move(name); p.kind = 6; p.array_index = index; p.text_value_serialized = true;
    p.text_value = std::move(value); return p;
}
Property Ref(std::string name, std::int32_t ref, std::string target, int index = -1) {
    Property p; p.name = std::move(name); p.kind = 5; p.array_index = index; p.object_reference_serialized = true;
    p.object_reference = ref; p.object_path = {std::move(target)}; p.text_value_serialized = true; p.text_value = "alias"; return p;
}
Actor Make(std::int32_t ref, std::string object, std::string cls, std::string tag = {}, std::string event = {}) {
    Actor a; a.actor_reference = ref; a.object_name = std::move(object); a.qualified_class_name = std::move(cls);
    a.tag = std::move(tag); a.tag_serialized = !a.tag.empty(); a.event = std::move(event); a.event_serialized = !a.event.empty();
    a.location_serialized = true; return a;
}
Actor Scene(std::int32_t ref, std::string object, std::string tag, std::vector<std::int32_t> cast,
            std::vector<std::string> commands, std::vector<Property> extra = {}) {
    auto a = Make(ref, std::move(object), "HPBase.CutScene", std::move(tag));
    a.collision_radius = 100;
    for (unsigned i = 0; i < cast.size(); ++i) a.serialized_properties.push_back(Ref("cast", cast[i], "Cast", static_cast<int>(i)));
    for (unsigned i = 0; i < commands.size(); ++i)
        a.serialized_properties.push_back(Text("Cast0Script", commands[i], static_cast<int>(i)));
    for (auto& p : extra) a.serialized_properties.push_back(std::move(p));
    return a;
}

// A minimal model of the authored Lev3_Intro chain, with the roles the
// owned map uses (same object names, tags and flags).
wand::Hp1ActorVisualCensus Synthetic() {
    wand::Hp1ActorVisualCensus c; c.status = wand::Hp1ProfileStatus::ok;
    c.actors.push_back(Make(10, "harry0", "HarryPotter.Harry", "Harry"));
    c.actors.push_back(Make(11, "Tut1Quirrell0", "Tut1.Tut1Quirrell", "Tut1Quirrell"));
    auto fred0 = Make(12, "Tut1Fred0", "Tut1.Tut1Fred", "Tut1Fred");
    fred0.serialized_properties = {Bool("merchant", true), Int("salePrice", 25), Text("saleScene", "WizardCardCut")};
    auto fred1 = fred0; fred1.actor_reference = 13; fred1.object_name = "Tut1Fred1";
    c.actors.push_back(fred0); c.actors.push_back(fred1);
    c.actors.push_back(Make(14, "CutSnape0", "Tut1.CutSnape"));
    auto lesson = Make(20, "SpellLearnTrigger0", "HPBase.SpellLearnTrigger", "SpellLearnTrigger", "CUTFLIPBEGIN");
    lesson.serialized_properties = {Ref("Spell", -5, "spelllumas"), Ref("Teacher", 11, "Tut1Quirrell0"), Float("DrawTime", 12)};
    c.actors.push_back(lesson);
    auto door = Make(30, "Mover58", "Engine.Mover", "DADA1"); door.initial_state = "TriggerToggle";
    door.serialized_properties = {Byte("KeyNum", 1)};
    c.actors.push_back(door);
    auto flip = Make(31, "Mover36", "Engine.Mover", "enterFlip"); flip.initial_state = "TriggerToggle";
    c.actors.push_back(flip);
    auto music = Make(32, "MusicEvent9", "Engine.MusicEvent", "DADA1"); music.serialized_properties = {Bool("bSilence", true)};
    c.actors.push_back(music);
    auto spawn = Make(33, "SpawnThingy0", "HPBase.SpawnThingy", "SpawnWizardCard");
    spawn.serialized_properties = {Ref("SpawnClass", -9, "WCBott")};
    c.actors.push_back(spawn);
    auto dispatcher = Make(34, "Dispatcher0", "Engine.Dispatcher", "FireplaceFire");
    dispatcher.serialized_properties = {Text("OutEvents", "FireMover", 1), Float("OutDelays", .5F, 2), Float("OutDelays", 1, 4), Float("OutDelays", 1, 6)};
    c.actors.push_back(dispatcher);
    c.actors.push_back(Make(35, "savepoint3", "HarryPotter.savepoint"));
    c.actors.push_back(Scene(40, "CutScene0", "CutScene", {10}, {"Capture", "Release"},
        {Bool("bTouchStarts", false), Bool("bLevelLoadStarts", true)}));
    c.actors.push_back(Scene(41, "CutScene1", "CutScene", {10, 13}, {"Trigger FGMusic", "Trigger MU1"}));
    c.actors.push_back(Scene(42, "CutScene7", "CutScene", {10, 12}, {"Trigger FireplaceFire", "Trigger FireSound"}));
    c.actors.push_back(Scene(43, "CutScene3", "WizardCardCut", {10, 12, 33},
        {"Trigger SpawnWizardCard", "Trigger FireplaceFire"}, {Bool("bTouchStarts", false)}));
    c.actors.push_back(Scene(44, "CutScene5", "CutScene", {10, 14}, {"Trigger FluffySounds"}, {Bool("bTriggerStarts", false)}));
    c.actors.push_back(Scene(45, "CutScene50", "CutScriptII", {10, 11}, {"TRIGGER DADA1", "CAPTURE", "TRIGGER SpellLearnTrigger"}));
    c.actors.push_back(Scene(46, "CutScene4", "CUTFLIPBEGIN", {10, 11}, {"capture", "Trigger enterFlip", "ChangeLevel Lev3_Lumos.unr"}));
    return c;
}

quest::charms::Properties LessonDefaults() {
    quest::charms::Properties result{Float("DrawTime", 6), Float("fAccuracy", .03F), Float("fVGoodThreshold", .8F),
        Float("fVBadThreshold", .6F)};
    const std::array<float, 4> marks{.5F, .65F, .8F, .95F};
    for (unsigned i = 0; i < 4; ++i) {
        result.push_back(Float("PassMark", marks[i], static_cast<int>(i)));
        result.push_back(Float("iNumHousePoints", float(5 * (i + 1)), static_cast<int>(i)));
        result.push_back(Text("LessonPoints", "quirrell_lesson_" + std::to_string(30 + i), static_cast<int>(i)));
    }
    return result;
}

bool Has(const std::vector<Command>& commands, Action action) {
    return std::ranges::any_of(commands, [&](const Command& c) { return c.action == action; });
}

void Helpers() {
    Check(StrictLevelStem("Lev3_Lumos.unr") == "lev3_lumos" && StrictLevelStem("  lev3_intro ") == "lev3_intro",
          "ChangeLevel names fold and drop .unr");
    Check(StrictLevelStem("").empty() && StrictLevelStem("../Lev3_Lumos.unr").empty() &&
          StrictLevelStem("Lev3 Lumos").empty() && StrictLevelStem("x.unr?Game=1").empty(),
          "non-stem travel names are rejected");
    ToggleMover door{1, 0};
    Check(door.open() && !door.Trigger() && !door.open(), "KeyNum=1 door starts open and the first DADA1 closes it");
    Check(door.Trigger() && door.open() && !door.Trigger(), "TriggerToggle alternates after the first close");
    ToggleMover closed{};
    Check(closed.Trigger() && closed.open(), "KeyNum=0 movers open on the first trigger");
    DispatcherLockout lockout{2.5};
    Check(lockout.Accept(0) && !lockout.Accept(2.4) && lockout.Accept(2.5), "dispatcher ignores triggers inside its sequence");
    Check(!lockout.Accept(std::numeric_limits<double>::quiet_NaN()), "non-finite time is ignored");
    DispatcherLockout rewound{2.5};
    Check(rewound.Accept(50) && !rewound.Accept(51) && rewound.Accept(1) && !rewound.Accept(2),
          "a clock that runs backwards (reload, restore) clears the lockout instead of holding it");
    static_assert(kLumosLessonSlot == quest::campaign::kLumosLesson, "one Lumos slot for both");
    static_assert(kLumosLessonSlot < 5, "Lumos slot keeps the 50 point lesson limit");
    Check(quest::campaign::LessonPoints(4) == 50, "four Lumos rounds award at most fifty points");
}

void CensusRoles(const Census& census, bool owned) {
    Check(census.valid, census.error.c_str());
    Check(census.greeting == "cutscene0" && census.twins == "cutscene1" && census.fireplace == "cutscene7" &&
          census.card_sale == "cutscene3" && census.snape == "cutscene5" && census.lesson_intro == "cutscene50" &&
          census.exit == "cutscene4", "scene roles resolve from data");
    Check(census.lesson_tag == "spelllearntrigger" && census.lesson_event == "cutflipbegin", "lesson chain tags");
    Check(census.door_key_num == 1 && census.card_class == "wcbott", "door key and card class");
    Check(std::abs(census.fireplace_sequence_seconds - 2.5F) < .001F, "fireplace dispatcher runs 0/0.5/1.5/2.5 s");
    Check(census.merchants.size() == 1 && census.merchants.front().object_name == "tut1fred0" &&
          census.merchants.front().price == 25, "only Fred0, whom the sale scene casts, may sell");
    const auto* exit = census.Scene("CutScene4");
    Check(exit && exit->change_level == "lev3_lumos" && exit->trigger_starts && !exit->level_load, "exit scene data");
    Check(census.SceneByTag("cutscene") == nullptr, "the shared CutScene tag names no single scene");
    if (owned) {
        const auto* snape = census.Scene("CutScene5");
        Check(snape && !snape->trigger_starts && snape->touch, "Snape scene is touch-only");
        Check(std::abs(census.harry_location[0] + 690.2F) < 1 && std::abs(census.harry_location[1] + 684.1F) < 1 &&
              std::abs(census.harry_location[2] + 288.0F) < 1 && census.harry_yaw == -16400, "spawn is the placed harry0 pawn");
        // CollisionRadius is not serialized on CutScene4 (class default), but
        // bTouchStarts/bCollideActors stay on: the flow must suppress it.
        Check(exit->touch && exit->collide, "owned exit keeps a touch volume that the flow suppresses");
    }
}

void Walkthrough(const Census& census, std::int32_t non_seller) {
    const auto seller = census.merchants.front().actor_reference;
    Flow flow;
    Check(!flow.Bind(Census{}) && flow.Bind(census), "flow binds only a valid census");
    Check(!flow.AllowTouch("CutScene1"), "nothing is touchable before the greeting");
    const auto start = flow.Start();
    Check(start.size() == 1 && start[0] == Command{Action::play_scene, "cutscene0"}, "level load plays the greeting");
    (void)flow.SceneStarted("CutScene0");
    Check(flow.Start().empty(), "the greeting starts once");
    (void)flow.SceneFinished("CutScene0");
    Check(flow.stage() == Stage::exploring, "greeting hands control to the player");
    const auto checkpoint = flow.Serialize();

    Check(!flow.AllowTouch("CutScene0") && !flow.AllowTouch("CutScene3") && !flow.AllowTouch("CutScene4"),
          "load, sale and exit scenes never start on touch");
    Check(!flow.AllowEventStart("CutScene1", "CutScene") && !flow.AllowEventStart("CutScene5", "CutScene"),
          "the shared unfired CutScene tag starts nothing");
    Check(!flow.AllowEventStart("CutScene4", "CUTFLIPBEGIN"), "exit waits for the lesson");
    Check(flow.ScriptTrigger("CutScene50", "SpellLearnTrigger", 100.0).empty(), "lesson cannot start outside its scene");

    Check(flow.AllowTouch("CutScene1"), "twins scene on touch");
    (void)flow.SceneStarted("CutScene1");
    Check(!flow.AllowTouch("CutScene5"), "no second touch scene while one plays");
    const auto music = flow.ScriptTrigger("CutScene1", "MU1", 100.0);
    Check(music.size() == 1 && music[0] == Command{Action::dispatch, "mu1"}, "ordinary tags pass to the event graph");
    (void)flow.SceneFinished("CutScene1");
    Check(!flow.AllowTouch("CutScene1"), "touch scenes play once");

    Check(flow.Sale(non_seller, 99).empty(), "Fred1 cannot start the fireplace sale");
    Check(flow.AllowTouch("CutScene7"), "fireplace scene");
    (void)flow.SceneStarted("CutScene7");
    Check(Has(flow.ScriptTrigger("CutScene7", "FireplaceFire", 10.0), Action::dispatch), "first fireplace fire passes");
    Check(flow.ScriptTrigger("CutScene7", "FireplaceFire", 11.0).empty(), "second fire inside 2.5 s is dropped");
    Check(Has(flow.ScriptTrigger("CutScene7", "FireplaceFire", 13.0), Action::dispatch),
          "second fire after more than 2.5 s of map time passes");
    Check(flow.Sale(seller, 25).empty(), "no sale while a scene plays");
    (void)flow.SceneFinished("CutScene7");
    Check(flow.Sale(seller, 24).empty(), "sale needs 25 beans");
    const auto sale = flow.Sale(seller, 30);
    Check(sale.size() == 2 && sale[0] == Command{Action::take_beans, {}, seller, 25} &&
          sale[1] == Command{Action::play_scene, "cutscene3"}, "Fred0 sells the card scene for 25 beans");
    Check(flow.Sale(seller, 30).empty(), "sale is not repeated while pending");
    Check(flow.AllowEventStart("CutScene3", "WizardCardCut"), "pending sale starts its scene");
    (void)flow.SceneStarted("CutScene3");
    const auto card = flow.ScriptTrigger("CutScene3", "SpawnWizardCard", 100.0);
    Check(card.size() == 1 && card[0].action == Action::spawn_card && card[0].amount == kBertieBottCardId,
          "sale spawns Bertie Bott (69)");
    Check(flow.ScriptTrigger("CutScene3", "SpawnWizardCard", 100.0).empty() && flow.card_awarded(), "one card");
    Check(Has(flow.ScriptTrigger("CutScene3", "FireplaceFire", 40.0), Action::dispatch) &&
          Has(flow.ScriptTrigger("CutScene3", "FireplaceFire", 44.0), Action::dispatch),
          "both WizardCardCut fireplace fires reach the graph (twins exit through the hearth)");
    Check(quest::campaign::CardMask(kBertieBottCardId) != 0, "card 69 is a known collection slot");
    (void)flow.SceneFinished("CutScene3");
    Check(flow.Sale(seller, 99).empty(), "no second sale");

    Check(flow.AllowTouch("CutScene5") && !flow.AllowEventStart("CutScene5", "CutScene"), "Snape scene is touch-only");
    (void)flow.SceneStarted("CutScene5"); (void)flow.SceneFinished("CutScene5");

    const auto saved = flow.Serialize();
    Flow restored; (void)restored.Bind(census);
    Check(restored.Restore(saved) && restored.Serialize() == saved && restored.card_awarded(), "exploring checkpoint round-trips");
    Check(restored.Restore(checkpoint) && !restored.card_awarded() && restored.Played("CutScene0"), "earlier checkpoint restores");
    Check(!restored.Restore("LEV3_INTRO 2" + saved.substr(12)) && !restored.Restore(saved + " 1") && !restored.Restore("junk"),
          "malformed checkpoints rejected");
    // Fields after the scene mask: key prev flip card music lumos started finished points.
    auto bad_card = saved; bad_card[bad_card.size() - 11] = '0';
    Check(bad_card != saved && !restored.Restore(bad_card), "card flag must match the sale scene");

    Check(flow.AllowTouch("CutScene50"), "DADA lesson intro on touch");
    (void)flow.SceneStarted("CutScene50");
    Check(flow.stage() == Stage::lesson_intro && !flow.AllowTouch("CutScene50"), "lesson intro plays once");
    const auto door = flow.ScriptTrigger("CutScene50", "DADA1", 100.0);
    Check(door.size() == 2 && door[0] == Command{Action::toggle_door, {}, census.door, 0} &&
          door[1].action == Action::music && door[1].actor == census.door_music, "DADA1 closes the open door and silences music");
    Check(!flow.door().open(), "door closed behind Harry");
    const auto lesson = flow.ScriptTrigger("CutScene50", "SpellLearnTrigger", 100.0);
    Check(lesson.size() == 2 && lesson[0].action == Action::grant_lumos && lesson[1] == Command{Action::start_lesson, {}, census.lesson},
          "camera track hands off to the Lumos lesson and grants Lumos");
    Check(flow.lumos_granted() && flow.stage() == Stage::lesson && flow.ScriptTrigger("CutScene50", "SpellLearnTrigger", 100.0).empty(),
          "lesson starts once");
    (void)flow.SceneFinished("CutScene50");
    std::string mid_lesson = flow.Serialize();
    Check(!restored.Restore(mid_lesson), "no checkpoint inside the lesson");
    Check(flow.ScriptChangeLevel("CutScene4", "Lev3_Lumos.unr").empty(), "no travel before the exit scene");
    const auto exit = flow.LessonFinished(80);
    Check(exit.size() == 1 && exit[0] == Command{Action::play_scene, "cutscene4"} && flow.lesson_points() == 50,
          "lesson end fires CUTFLIPBEGIN and clamps points");
    Check(flow.LessonFinished(5).empty(), "lesson ends once");
    (void)flow.SceneStarted("CutScene4");
    Check(flow.stage() == Stage::exit_scene, "exit scene");
    const auto panel = flow.ScriptTrigger("CutScene4", "enterFlip", 100.0);
    Check(panel.size() == 1 && panel[0] == Command{Action::toggle_flip_panel, {}, census.flip_panel, 1}, "Quirrell opens the flip panel");
    Check(flow.ScriptChangeLevel("CutScene4", "Lev2_Quid1.unr").empty(), "only the authored destination travels");
    const auto travel = flow.ScriptChangeLevel("CutScene4", "Lev3_Lumos.unr");
    Check(travel.size() == 1 && travel[0] == Command{Action::request_travel, std::string(kNextStem)} && flow.stage() == Stage::travel,
          "ChangeLevel requests travel to lev3_lumos");
    Check(flow.ScriptChangeLevel("CutScene4", "Lev3_Lumos.unr").empty(), "travel requested once");
}

void LessonSchedule(const LumosLesson& lesson) {
    const auto& m = lesson.metadata;
    Check(m.valid && lesson.lumos, m.error.c_str());
    Check(m.spell == quest::charms::Spell::lumos, "lesson metadata names Lumos");
    Check(m.draw_seconds == 12 && m.pass_marks == std::array<float, 4>{.5F, .65F, .8F, .95F} &&
          m.house_points == std::array<unsigned, 4>{5, 10, 15, 20}, "compiled pass marks and points");
    Check(lesson.teacher_animation == "Lumos" && lesson.vgood_threshold == .8F && lesson.vbad_threshold == .6F, "teacher clip and thresholds");
    Check(quest::charms::detail::Fold(m.event) == "cutflipbegin", "lesson exit event");
    quest::charms::LessonSession session; session.Begin();
    Check(session.Submit(m, .4F) == quest::charms::AttemptResult::retry, "round-0 failure repeats the template");
    for (unsigned round = 0; round < 3; ++round)
        Check(session.Submit(m, m.pass_marks[round]) == quest::charms::AttemptResult::passed, "pass at the mark");
    Check(session.Submit(m, 1) == quest::charms::AttemptResult::complete && session.points == 50, "full lesson gives fifty");
    session.Begin(); (void)session.Submit(m, 1);
    Check(session.Submit(m, .6F) == quest::charms::AttemptResult::complete && session.points == 5, "later failure keeps earned points");
    const auto feedback = quest::charms::LessonFeedback(m, 0, 1, false, 1, 0);
    Check(std::ranges::any_of(feedback, [](const std::string& line) {
              return quest::charms::detail::Fold(line) == "quirrell_lesson_30"; }), "feedback names the LessonPoints line");
}
}

int main(int argc, char** argv) {
    try {
        Helpers();
        const auto synthetic = Synthetic();
        const auto census = LoadCensus(synthetic);
        CensusRoles(census, false);
        Walkthrough(census, 13);
        auto broken = synthetic;
        std::erase_if(broken.actors, [](const Actor& a) { return a.object_name == "CutScene4"; });
        Check(!LoadCensus(broken).valid, "missing exit scene rejected");
        broken = synthetic;
        for (auto& a : broken.actors) if (a.object_name == "CutScene4") a.serialized_properties.back().text_value = "ChangeLevel Lev2_Quid1";
        Check(!LoadCensus(broken).valid, "exit to the wrong map rejected");
        broken = synthetic;
        for (auto& a : broken.actors) if (a.object_name == "Tut1Fred0") a.serialized_properties[1] = Int("salePrice", 0);
        Check(!LoadCensus(broken).valid, "zero price merchant rejected");

        const auto* lesson_actor = &*std::ranges::find_if(synthetic.actors, [](const Actor& a) { return a.actor_reference == 20; });
        const quest::charms::Properties lumos{Ref("Gesture", 7, "LumosPattern")};
        LessonSchedule(ParseLumosLesson(*lesson_actor, LessonDefaults(), lumos));
        Check(!ParseLumosLesson(*lesson_actor, LessonDefaults(), {Ref("Gesture", 7, "AlohoPattern")}).metadata.valid,
              "Lumos lesson rejects another gesture");
        auto aloho = *lesson_actor; aloho.serialized_properties[0] = Ref("Spell", -5, "spellAloho");
        Check(!ParseLumosLesson(aloho, LessonDefaults(), lumos).metadata.valid, "non-Lumos lesson rejected");
        auto greedy = LessonDefaults(); greedy.push_back(Float("iNumHousePoints", 100, 3)); greedy.erase(greedy.begin() + 4 + 3 * 3 + 1);
        Check(!ParseLumosLesson(*lesson_actor, greedy, lumos).metadata.valid, "points above the lesson limit rejected");

        if (argc == 2) {
            const std::filesystem::path root(argv[1]);
            const auto owned = wand::inspect_hp1_actor_visuals(root / kPackagePath);
            Check(owned.status == wand::Hp1ProfileStatus::ok, owned.error.c_str());
            const auto owned_census = LoadCensus(owned);
            CensusRoles(owned_census, true);
            const auto owned_lesson = LoadLumosLesson(root, owned);
            LessonSchedule(owned_lesson);
            Check(owned_lesson.metadata.teacher_reference == owned_census.teacher &&
                  owned_lesson.metadata.actor_reference == owned_census.lesson, "lesson roles agree with census");
            Check(quest::charms::LessonLine(owned_lesson.metadata, "LessonIntro") == "quirrell_lesson_98" &&
                  quest::charms::LessonLine(owned_lesson.metadata, "LessonFullMarks") == "quirrell_lesson_76",
                  "owned lesson dialog keys");
            quest::MapEventGraph graph;
            Check(graph.Load(owned), "owned event graph loads");
            Check(graph.Dispatch(owned_census.lesson_event), "lesson event dispatches");
            auto effects = graph.DrainEffects();
            Check(effects.size() == 1 && effects[0].kind == quest::MapEventKind::cutscene_start &&
                  effects[0].actor_reference == owned_census.Scene(owned_census.exit)->actor_reference,
                  "CUTFLIPBEGIN starts only the exit scene");
            Check(graph.Dispatch(owned_census.lesson_tag), "lesson tag dispatches");
            effects = graph.DrainEffects();
            Check(effects.size() == 1 && effects[0].kind == quest::MapEventKind::actor_trigger &&
                  effects[0].actor_reference == owned_census.lesson, "SpellLearnTrigger tag reaches the lesson actor");
            std::int32_t fred1 = 0;
            for (const auto& a : owned.actors) if (quest::charms::detail::Fold(a.object_name) == "tut1fred1") fred1 = a.actor_reference;
            Check(fred1 > 0, "owned Fred1 present");
            Walkthrough(owned_census, fred1);
            std::cout << "OWNED_LEV3_INTRO=PASS scenes=" << owned_census.scenes.size()
                      << " lesson_points_max=50 next=" << kNextStem << '\n';
        }
        std::cout << "LEV3_INTRO=PASS checks=" << checks << '\n';
    } catch (const std::exception& error) {
        std::cerr << "LEV3_INTRO=FAIL " << error.what() << '\n';
        return 1;
    }
}
