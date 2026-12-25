// Playthrough plug-in for campaign map 18, Lev3_DungeonB ("Potions Challenge").
//
// The route drives the retail critical path from owned data and runs the
// map's own runtime module, dungeonb::Director (src/quest_dungeonb.cpp), as
// the map controller: every graph effect goes through Director::Apply, and
// each simulated tick runs Director::Advance with Harry's position, then
// ApplyGraphRequests, exactly as the Quest scene does. So the ingredient pickups, the Bloody
// Baron patrols that open the class-proximity ghost doors, the DestroyTrigger and the signed
// GiveHousePoints are the controller's real behaviour, not simulator shortcuts.
//
// Source: the owned dump, `hpvr_quest_playthrough_sim <HP> --dump 18`.
//
// Spatial gates (BSP is not simulated) follow the actor positions of the
// report: the entry pit and the first gargoyle (X -6800, Z -300), the second
// gargoyle (Y 2060, Z -9), the central hub (X -5500, Y 770, Z 0..400), the
// lower dungeon behind the mucus door Mover17 (X -3800..-2400, Z 666), the
// Hogbutter ghost door Mover0 (X -3312) in front of the Alohomora portcullis
// Mover9 (X -3008), the Dittany room above it (Y 360, Z 932), the Dittany
// door Mover18 (X -2784) and Snape's classroom (X -2088).
#include "hpvr/quest_playthrough_dungeonb.h"
#include "hpvr/quest_playthrough_bank.h"

#include "hpvr/quest_dungeonb.h"

#include <cmath>
#include <map>
#include <set>

namespace hpvr::quest::playthrough {
namespace {
std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}

class DungeonBController final : public TickController {
public:
    [[nodiscard]] std::unique_ptr<TickController> Clone() const override {
        return std::make_unique<DungeonBController>(*this);
    }
    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) override {
        const auto layout = dungeonb::BuildLayout(census);
        if (!layout.ok || !director_.Load(layout)) {
            if (error) *error = layout.error.empty() ? "dungeonb::Director::Load failed" : layout.error;
            return false;
        }
        for (const auto& actor : census.actors) names_[actor.actor_reference] = Fold(actor.object_name);
        for (const auto& p : layout.pickups) walk_targets_.insert(p.reference);
        for (const auto& d : layout.destroy_triggers) walk_targets_.insert(d.reference);
        return true;
    }
    void OnEffect(const MapEventEffect& effect, ControllerContext& context) override {
        if (director_.Apply(effect)) context.progress.push_back("director:" + Name(effect.actor_reference));
        Drain(context);
    }
    // The scene passes cutscene `Trigger <tag>` lines to the director as well
    // (Director::ApplyCutsceneTrigger).
    void OnCutsceneTrigger(std::string_view tag, ControllerContext& context) override {
        if (director_.ApplyCutsceneTrigger(tag)) context.progress.push_back("directortag:" + std::string(tag));
        Drain(context);
    }
    void Advance(float seconds, const std::array<float, 3>& harry, ControllerContext& context) override {
        dungeonb::HarryState state;
        state.location = harry;
        director_.Advance(seconds, state);
        Drain(context);
    }
    [[nodiscard]] bool OwnsWalkTarget(std::int32_t reference) const override { return walk_targets_.contains(reference); }
    // The scene banks Director::Serialize in CHALLENGE_WORLD.
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        return (bank::Writer("DGBSIM1") << director_.Serialize() << house_points_ << contacts_).str();
    }
    bool RestoreState(std::string_view state) override {
        std::string saved;
        int points = 0;
        unsigned contacts = 0;
        bank::Reader in(state, "DGBSIM1");
        in >> saved >> points >> contacts;
        auto director = director_;
        if (!in.done() || !director.Restore(saved)) return false;
        director_ = std::move(director);
        house_points_ = points;
        contacts_ = contacts;
        return true;
    }

private:
    std::string Name(std::int32_t reference) const {
        const auto found = names_.find(reference);
        return found == names_.end() ? "#" + std::to_string(reference) : found->second;
    }
    void Drain(ControllerContext& context) {
        auto requests = director_.Drain();
        for (const auto ref : requests.pickups) context.progress.push_back("pickup:" + Name(ref));
        for (const auto ref : requests.hide_actors) context.progress.push_back("destroyed:" + Name(ref));
        for (const auto ref : requests.touch_triggers) context.progress.push_back("baron:" + Name(ref));
        for (const auto ref : requests.close_movers) {
            context.progress.push_back("closed:" + Name(ref));
        }
        if (requests.house_points != 0) {
            house_points_ += requests.house_points;
            context.progress.push_back("points:" + std::to_string(house_points_));
            context.notes.push_back("dungeonb::Director: GiveHousePoints " + std::to_string(requests.house_points) +
                                    " (Gryffindor, signed)");
        }
        if (requests.damage > 0) {
            ++contacts_;
            context.progress.push_back("baroncontact:" + std::to_string(contacts_));
        }
        for (const auto ref : requests.pickups) {
            const auto& t = director_.travel();
            context.notes.push_back("dungeonb::Director: " + Name(ref) + " picked up; travel flags dittany=" +
                                    std::to_string(t.has_dittany) + " mucus=" + std::to_string(t.has_mucus));
        }
        if (!ApplyGraphRequests(context.graph, requests))
            context.notes.push_back("dungeonb::Director: a graph request (Touch/Signal) was refused");
    }
    dungeonb::Director director_;
    std::map<std::int32_t, std::string> names_;
    std::set<std::int32_t> walk_targets_;
    int house_points_{};
    unsigned contacts_{};
};

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Walk(std::string target, std::string why) { return {StepKind::walk, std::move(target), {}, 0, std::move(why)}; }
Step Watch(std::string target, float seconds, std::string why) {
    return {StepKind::watch, std::move(target), {}, seconds, std::move(why)};
}
Step Star(std::string target, std::string why) { return {StepKind::collect_star, std::move(target), {}, 0, std::move(why)}; }
}  // namespace

std::unique_ptr<TickController> MakeDungeonBController() { return std::make_unique<DungeonBController>(); }

MapPlugin DungeonBPlugin() {
    MapPlugin p;
    p.map_id = kLev3DungeonBMapId;
    p.name = "Lev3_DungeonB potions challenge (dungeonb::Director)";
    p.tick = [] { return MakeDungeonBController(); };
    p.route = {
        // Entry and the tilting-floor pit (Group Jump3).
        Touch("trigger6", "entry: MU1 dark Hogwarts music"),
        Touch("trigger3", "floordispatcher: the floor1-3 / floor4-6 tile loops start tilting"),
        Touch("savepoint0", "save book before the first gargoyle"),
        // First gargoyle: Lumos reveals the first platform set.
        Cast("spelltrigger10", "spelllumas", "Lumos on the first gargoyle: MakeItSo plays CutScene2 (GargoyleGlow, GargoylePlatforms1)"),
        // Second gargoyle across the revealed platforms.
        Cast("spelltrigger0", "spelllumas", "Lumos on gargoyle gar2: CutScene9, Mover61/62 rise"),
        Touch("savepoint1", "save book by the second gargoyle"),
        // Central hub.
        Cast("spelltrigger18", "spellflip", "FlipSwitch37: Mover12 switch, LiftPad37 lift"),
        Cast("spelltrigger19", "spellflip", "FlipSwitch38: Mover20 switch starts LoopMover0, the platform east"),
        Star("star0", "hub star"),
        Cast("spelltrigger1", "spellflip", "CentersecretFLIP: Mover19 and CutScene3 (Trigger Centersecret opens the Mover16 gate)"),
        Touch("cutscene10", "Harry: 'That must be the Flobberworm mucus!'"),
        Walk("flobberwormmucus1", "pick up the Flobberworm mucus: Destroyed fires GotFlobberwormMucus (Mover17)"),
        // Lower dungeon.
        Touch("trigger7", "lower dungeon: MU2"),
        Touch("savepoint4", "save book in the lower dungeon"),
        Touch("trigger17", "SomeGhostDude: Bloody Baron 1 starts its 10-point patrol"),
        Watch("woodchest1", 60, "wait by the Hogbutter door until the Baron passes Trigger11 and Mover0 opens"),
        Cast("spelltrigger5", "spellaloho", "AlohoPortcully: Mover9 portcullis and PadLock0"),
        Touch("cutscene11", "Harry: 'That must be Dittany!'"),
        Walk("dittany1", "pick up the Dittany: Destroyed fires GotDittany (Mover18)"),
        // Side content: the upper corridors, Puzzle5 and the dragon secret.
        Touch("trigger0", "WindDispatcher: Bloody Baron 0 starts its upper patrol, torch flicker and wind; "
                          "within the settle it passes Trigger5 and opens the Alamo door Mover10"),
        Cast("spelltrigger2", "spelllumas", "Lumos: GargoylePlatforms3 starts LoopMover1 over the Puzzle5 pit"),
        Cast("spelltrigger17", "spelllumas", "Lumos: GargoylePlatforms4 starts LoopMover2/5"),
        Walk("destroytrigger0", "DestroyTrigger0 (KillBaronOne) removes Baron 1 and SpecialEvent7"),
        Cast("spelltrigger4", "spellflip", "DragonPlatform: Mover2 turns the statue, DragonDoor Mover4 opens on the Woodcroft card"),
        // Exit.
        Touch("cutscene1", "Snape's classroom: SnapeMusic, RemoveHousePoints (-3), three Snape lines, ChangeLevel Lev3_PreTroll"),
    };
    const auto gate = [&](std::initializer_list<const char*> targets, const char* key) {
        for (const auto* t : targets) p.gates[t].push_back(key);
    };
    // The second gargoyle stands beyond the first Lumos platforms (Mover8/59/60).
    gate({"spelltrigger0", "savepoint1"}, "mover:mover60");
    // The hub is reached over the gar2 platforms (Mover61/62).
    gate({"spelltrigger18", "spelltrigger19", "spelltrigger1", "star0", "bronzechest0", "cutscene10"}, "mover:mover62");
    // The mucus sits under the Centersecret gate (Mover16).
    gate({"cutscene10", "flobberwormmucus1"}, "mover:mover16");
    // East of the hub: the mucus door Mover17 and the LoopMover0 crossing lead to the lower dungeon.
    gate({"trigger7", "savepoint4", "trigger17", "woodchest1", "gridmover0"}, "mover:mover17");
    gate({"trigger7", "savepoint4", "trigger17", "woodchest1", "gridmover0"}, "mover:loopmover0");
    // The Hogbutter ghost door (Mover0) opens only while Baron 1 is in Trigger11.
    gate({"spelltrigger5", "trigger0", "trigger10", "woodchest0"}, "mover:mover0");
    // Behind the portcullis: the Dittany room.
    gate({"cutscene11", "dittany1", "goldchest1"}, "mover:mover9");
    // Upper corridors: the Alamo ghost door (Mover10) opens only while Baron 0 is in Trigger5.
    gate({"spelltrigger2", "spelltrigger4"}, "mover:mover10");
    gate({"spelltrigger17", "goldchest0"}, "mover:loopmover1");
    gate({"destroytrigger0"}, "mover:loopmover2");
    // Snape's classroom is through the Dittany door (Mover18).
    gate({"cutscene1"}, "mover:mover18");
    p.notes = {
        "Lev3_DungeonB: spatial gates follow the actor positions; BSP is not simulated.",
        "Map controller: dungeonb::Director runs every tick (Baron patrols at AirSpeed 90, class-proximity Touch/UnTouch, "
        "ingredient pickups, DestroyTrigger, signed house points); its graph requests go through ApplyGraphRequests.",
        "Spells on entry: Flipendo, Alohomora, Wingardium, Incendio and Lumos (Lumos learned on Lev3_Lumos).",
        "Side content (upper corridors, Puzzle5, dragon secret) is in the route but is not on the exit path.",
        "Baron contacts (baroncontact:N) are counted while the simulated Harry stands still on Trigger0, which lies on "
        "Baron 0's corridor between PatrolPoint3 and PatrolPoint9, for the 120 s settle; retail Harry walks on and the "
        "scene applies the Director's push_direction. Contact damage never gates progression.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
