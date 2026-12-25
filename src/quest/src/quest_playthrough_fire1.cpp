// Map 12 Lev2_fire1 ("Hagrid's Hut" / fire-seed caves) playthrough plug-in.
//
// The authored chain (gates, gears, Alohomora doors, stalactites, the
// wizard-card branch, GoInside and NorbertHatchCutscene -> ChangeLevel
// Lev2_Quid1) runs through MapEventGraph as on every map. The parts the
// graph cannot see run through the map's own controller, fire1::Level, the
// code the Quest scene calls (A/quest_fire1_scene.inl):
//   - FireSeedPlant: Flipendo throws 3 FireSeeds (Field physics: flight,
//     landing, cooling, 70 uu pickup) and the pickup step walks Harry over them;
//   - FireSeedTrigger: the relative counter (snapshot on touch, Event at +N);
//     FireSeedTrigger1 (3) opens the Mover17 drawbridge, FireSeedTrigger0 (18)
//     sends TurnOnWizardCard;
//   - boulder: Flipendo rolls it along its HPath/baseStation route and the
//     TT_ClassProximity Trigger0/Trigger1 fire when it rolls through them;
//   - FireCrab: Flipendo flips it; TriggerChangeActorMesh: the egg swaps.
//
// Source: owned dumps (hpvr_quest_playthrough_sim --dump/--props/--zones 12).
#include "hpvr/quest_fire1_level.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_bank.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace hpvr::quest::playthrough {
namespace {
using fire1::census::Fold;
using Vec3 = fire1::census::Vec3;

constexpr float kStep = 1.0F / 30.0F;
constexpr Vec3 kAway{-20000.0F, -20000.0F, 0.0F};  // Harry out of reach of seeds and crabs

class Fire1Runtime final : public SessionRuntime {
public:
    [[nodiscard]] std::unique_ptr<SessionRuntime> Clone() const override { return std::make_unique<Fire1Runtime>(*this); }

    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) override {
        if (!level_.Load(census)) {
            if (error) *error = "fire1::Level::Load rejected Lev2_fire1";
            return false;
        }
        for (const auto& a : census.actors) {
            const auto name = Fold(a.object_name);
            if (!by_name_.contains(name)) by_name_[name] = a.actor_reference;
            names_[a.actor_reference] = name;
            where_[a.actor_reference] = {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z};
        }
        // Seeds land on the floor of the plant they came from (plant centre
        // minus 30 uu, as in the owned fire1 test); elsewhere no floor, so
        // crab bolts fly freely.
        const auto plants = level_.seeds.plants();
        probes_.ground = [plants](const Vec3& p) -> std::optional<float> {
            float best = 400.0F;
            std::optional<float> floor;
            for (const auto& plant : plants) {
                const float d = fire1::census::DistanceXY(p, plant.location);
                if (d < best) { best = d; floor = plant.location[2] - 30.0F; }
            }
            return floor;
        };
        return true;
    }

    bool Apply(Session& session, const Step& step, bool* ok, std::string* summary, std::string* issue) override {
        const auto ref = Resolve(step.target);
        if (!ref) return false;
        const auto name = NameOf(ref);
        switch (step.kind) {
        case StepKind::touch:
            if (!level_.seeds.IsTrigger(ref)) return false;
            *ok = level_.seeds.Touch(ref);
            if (*ok) {
                const auto* t = Trigger(ref);
                session.Mark("seedtrigger:" + name);
                *summary += " arm " + name + " (count " + std::to_string(level_.seeds.seed_count()) + ", fires at +" +
                    std::to_string(t ? t->required : 0) + " -> " + (t ? t->event : std::string("?")) + ")";
            } else {
                *issue = name + " is already armed or fired";
            }
            return true;
        case StepKind::spell: {
            const bool plant = level_.seeds.IsPlant(ref), rock = level_.boulders.Find(ref) != nullptr,
                       crab = level_.crabs.IsCrab(ref);
            if (!plant && !rock && !crab) return false;
            // FireSeedPlant.TakeSpellEffect takes only spellFlip; boulder.waitforspell
            // and FireCrab (eVulnerableToSpell 13) the same.
            if (step.spell != "spellflip") { *ok = false; *issue = name + " reacts only to spellflip, not " + step.spell; return true; }
            if (!session.Knows("spellflip")) { *ok = false; *issue = "spellflip is not known on this map"; return true; }
            fire1::Frame frame;
            const auto here = Near(ref);
            const auto hit = level_.Flipendo(ref, here, &frame);
            if (hit == fire1::SpellTarget::none) {
                *ok = false;
                *issue = name + (plant ? " is wilted" : rock ? " is not waiting for a spell (rolling, parked or destroyed)" :
                                 " is not a Flipendo target now");
                return true;
            }
            session.Mark("spellhit:" + name);
            *ok = Feed(session, frame, summary);
            if (plant) {
                *summary += " " + name + " throws " + std::to_string(Pending(ref)) + " seeds";
                *ok = Run(session, 2.0F, kAway, summary) && *ok;
            } else if (rock) {
                *ok = RunBoulder(session, ref, summary) && *ok;
            } else {
                const auto* c = level_.crabs.Find(ref);
                *ok = Run(session, 0.5F, here, summary) && *ok;
                c = level_.crabs.Find(ref);
                if (c && c->on_back()) session.Mark("crabflipped:" + name);
                *summary += " " + name + (c && c->on_back() ? " flipped onto its back" :
                                          " hit (" + std::to_string(c ? c->hits_left : 0) + " more to flip)");
            }
            return true;
        }
        case StepKind::pickup: {
            if (!level_.seeds.IsPlant(ref)) return false;
            const auto before = level_.seeds.seed_count();
            std::uint32_t damage = 0;
            for (float t = 0; t < 30.0F && Pending(ref) > 0; t += kStep) {
                // Harry keeps clear while the seeds are hot and walks onto the first cool one.
                Vec3 harry = kAway;
                for (const auto& seed : level_.seeds.seeds())
                    if (seed.plant == ref && seed.state == fireseed::SeedState::landed && !seed.hot(level_.seeds.tuning())) {
                        harry = {seed.position[0], seed.position[1], seed.position[2] + 30.0F};
                        break;
                    }
                auto frame = level_.Step(kStep, harry, probes_);
                damage += frame.damage;
                if (!Feed(session, frame, summary)) { *ok = false; *issue = "graph failed on a seed event"; return true; }
            }
            const auto got = level_.seeds.seed_count() - before;
            *ok = got > 0;
            if (*ok) session.Mark("seeds:" + name);
            *summary += " +" + std::to_string(got) + " seeds from " + name + " (total " + std::to_string(level_.seeds.seed_count()) + ")";
            if (damage) *summary += ", burned " + std::to_string(damage);
            if (!*ok) *issue = name + " has no seeds left to pick up";
            if (Pending(ref) > 0) *issue = std::to_string(Pending(ref)) + " seeds of " + name + " never became collectable";
            return true;
        }
        default:
            return false;
        }
    }

    // The scene banks fire1::Level::Save in CHALLENGE_WORLD.
    [[nodiscard]] std::optional<std::string> SaveState() const override { return (bank::Writer("FIRE1S1") << level_.Save()).str(); }
    bool RestoreState(std::string_view state) override {
        std::string saved;
        bank::Reader in(state, "FIRE1S1");
        in >> saved;
        auto level = level_;
        if (!in.done() || !level.Restore(saved)) return false;
        level_ = std::move(level);
        return true;
    }

    void OnEffect(Session& session, const MapEventEffect& effect) override {
        fire1::Frame frame;
        if (level_.HandleEffect(effect, &frame))
            for (const auto target : frame.mesh_changed) {
                const auto* swap = level_.meshes.Current(target);
                session.Mark("mesh:" + NameOf(target) + ":" + (swap ? swap->mesh : std::string("?")));
            }
    }

private:
    std::int32_t Resolve(std::string_view target) const {
        if (target.starts_with('#')) {
            try { return std::stoi(std::string(target.substr(1))); } catch (...) { return 0; }
        }
        const auto found = by_name_.find(Fold(target));
        return found == by_name_.end() ? 0 : found->second;
    }
    std::string NameOf(std::int32_t ref) const {
        const auto found = names_.find(ref);
        return found == names_.end() ? "#" + std::to_string(ref) : found->second;
    }
    // Where Harry stands to cast: 150 uu from the target, same height.
    Vec3 Near(std::int32_t ref) const {
        const auto found = where_.find(ref);
        if (found == where_.end()) return kAway;
        return {found->second[0] - 150.0F, found->second[1], found->second[2]};
    }
    const fireseed::CountTrigger* Trigger(std::int32_t ref) const {
        for (const auto& t : level_.seeds.triggers()) if (t.actor == ref) return &t;
        return nullptr;
    }
    std::uint32_t Pending(std::int32_t plant) const {
        return static_cast<std::uint32_t>(std::ranges::count(level_.seeds.seeds(), plant, &fireseed::Seed::plant));
    }
    // Controller outputs into the graph (fire1::Level::Apply through the session).
    bool Feed(Session& session, const fire1::Frame& frame, std::string* summary) {
        bool ok = true;
        for (const auto& tag : frame.dispatch) {
            *summary += " event " + tag;
            ok = session.RuntimeDispatch(tag) && ok;
        }
        for (const auto actor : frame.touch) {
            *summary += " boulder enters " + NameOf(actor);
            ok = session.RuntimeTouch(actor) && ok;
        }
        for (const auto actor : frame.removed) *summary += " removed " + NameOf(actor);
        return ok;
    }
    bool Run(Session& session, float seconds, const Vec3& harry, std::string* summary) {
        for (float t = 0; t < seconds; t += kStep)
            if (!Feed(session, level_.Step(kStep, harry, probes_), summary)) return false;
        return true;
    }
    bool RunBoulder(Session& session, std::int32_t ref, std::string* summary) {
        float t = 0;
        for (; t < 30.0F; t += kStep) {
            if (!Feed(session, level_.Step(kStep, kAway, probes_), summary)) return false;
            const auto* b = level_.boulders.Find(ref);
            if (!b || b->state != boulder::State::rolling) break;
        }
        const auto* b = level_.boulders.Find(ref);
        if (!b) return true;
        const char* state = b->state == boulder::State::destroyed ? "destroyed" : b->state == boulder::State::idle_forever ? "parked for good" :
            b->state == boulder::State::waiting ? "waiting for another spell" : b->state == boulder::State::rolling ? "still rolling" : "at station";
        *summary += " " + NameOf(ref) + " rolls to " + (b->station.empty() ? std::string("?") : b->station) + " (" + state + ")";
        session.Mark("boulder:" + NameOf(ref) + "@" + b->station);
        return b->state != boulder::State::rolling;
    }

    fire1::Level level_;
    fire1::Probes probes_;
    std::map<std::string, std::int32_t> by_name_;
    std::map<std::int32_t, std::string> names_;
    std::map<std::int32_t, Vec3> where_;
};

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Flip(std::string target, std::string why) { return Cast(std::move(target), "spellflip", std::move(why)); }
Step Pickup(std::string target, std::string why) { return {StepKind::pickup, std::move(target), {}, 0, std::move(why)}; }
}  // namespace

MapPlugin Lev2Fire1Plugin(bool wizard_card) {
    MapPlugin p;
    p.map_id = 12;
    p.name = wizard_card ? "Lev2_fire1 fire-seed caves (18 seeds, wizard card)" : "Lev2_fire1 fire-seed caves";
    p.session_runtime = [] { return std::make_unique<Fire1Runtime>(); };
    // Level load: CutScene0 (bLevelLoadStarts) -> InsideHutCutscene -> Harry at CutMark11 by the hut.
    p.route = {
        Touch("trigger4", "leaving the yard: Doxie13 wakes Doxie2"),
        Touch("trigger5", "Gate1 swings (TriggerToggle, once)"),
        Touch("trigger11", "ToggleNoCardTrig: Trigger9 (NoWizardCard) turns on"),
        Touch("fireseedtrigger0", "FireSeedTrigger0 snapshots the seed count (18 more send TurnOnWizardCard)"),
        Touch("trigger2", "cave mouth: Doxie1 wakes Doxie0"),
        Cast("doxie0", "spellflip", "knock the doxie back"),
        Flip("spelltrigger0", "gear1 turns: LogDoor1 rises out of the pit"),
        Flip("spelltrigger14", "gear2 turns: LogDoor2 rises out of the pit"),
        Cast("spelltrigger7", "spellaloho", "AlohomoraCaveDoor2 (Mover16) slides open"),
        Touch("trigger18", "outside ledge"),
        Flip("spelltrigger11", "gear3 drives LogPlatform1 (TriggerOpenTimed)"),
        Flip("spelltrigger13", "the log bridge falls across the chasm"),
        Touch("savepoint1", "save"),
        Flip("boulder2", "clear the BoulderArea pile: boulder2 rolls to baseStation6"),
        Flip("boulder4", "boulder4 rolls to baseStation5"),
        Touch("fireseedtrigger1", "FireSeedTrigger1 snapshots the seed count (3 more open the drawbridge)"),
        Touch("trigger20", "FireseedCutscene: Harry spots the first Fire Seed plant"),
        Flip("fireseedplant8", "the first plant throws three seeds"),
        Pickup("fireseedplant8", "collect them once they cool: FireSeedTrigger1 sends FireSeedPlant1 -> Mover17 drawbridge"),
        Touch("trigger3", "past the drawbridge: Doxie2 wakes Doxie1"),
        Flip("fireseedplant4", "ledge plant"),
        Pickup("fireseedplant4", "collect"),
        Touch("trigger22", "waterfall room"),
        Touch("savepoint2", "save"),
        Flip("fireseedplant3", "waterfall plant"),
        Pickup("fireseedplant3", "collect"),
        Flip("fireseedplant2", "upper passage plant"),
        Pickup("fireseedplant2", "collect"),
        Flip("boulder0", "boulder0 rolls down HPath_A3 into Trigger0: CrunchyRockDoor1Dis -> Mover3 breaks open"),
        Flip("firecrab2", "fire crab behind the rock door: flip it"),
        Touch("savepoint3", "save"),
        Touch("trigger23", "Tentacula gauntlet (TentacularMusic)"),
        Cast("venomoustent12", "spellincendio", "burn the tentacula lining the corridor"),
        Cast("venomoustent0", "spellincendio", "burn the tentacula lining the corridor"),
        Flip("fireseedplant0", "corridor plant"),
        Pickup("fireseedplant0", "collect"),
        Touch("trigger24", "ShutUpAndStuff"),
        Touch("savepoint4", "save"),
        Touch("trigger25", "stalactite room"),
        Flip("spelltrigger10", "Stalag1 drops"),
        Flip("spelltrigger1", "Stalag2 drops"),
        Flip("spelltrigger2", "Stalag3 drops"),
        Flip("spelltrigger3", "Stalag4 drops"),
        Flip("spelltrigger4", "Stalag5 drops"),
        Flip("spelltrigger5", "Stalag6 drops"),
        Flip("fireseedplant6", "north-bank plant"),
        Pickup("fireseedplant6", "collect: with the card route this is seed 18 since FireSeedTrigger0, so TurnOnWizardCard turns Trigger8 and Trigger12 on"),
        Touch("trigger10", "GateFromCavesOn: Trigger6 turns on"),
        Touch("trigger7", "GateFromCaves (Mover1) opens"),
    };
    if (wizard_card) {
        p.route.insert(p.route.end(), {
            Touch("trigger26", "towards the last area"),
            Flip("spelltrigger8", "gear20 turns: LogDoor20 rises"),
            Touch("trigger28", "LastAreaMusicAndSnacks"),
            Touch("trigger27", "DumbLittleRoomMusic"),
            Flip("fireseedplant7", "last plant"),
            Pickup("fireseedplant7", "collect: all 21 seeds"),
            Flip("boulder1", "boulder1 rolls into Trigger1: CrunchyRockDoor2 opens the way back"),
        });
    }
    p.route.insert(p.route.end(), {
        Touch("cutscene5", "cave exit: Harry walks out through GateFromCaves to CutMark7"),
        Touch("trigger12", "TurnOnWizardCard: Trigger9 off again (only once the card is earned)"),
        Touch("trigger6", "GateFromCaves closes behind Harry"),
    });
    p.route.push_back(wizard_card ? Touch("trigger8", "GiveWizardCardCutscene: Salazar Slytherin card; TurnOnNextCutscene")
                                  : Touch("trigger9", "NoWizardCard: Hagrid thanks Harry; TurnOnNextCutscene"));
    p.route.push_back(Touch("trigger16", "hut door: GoInsideCutscene -> NorbertHatchCutscene -> ChangeLevel Lev2_Quid1"));
    if (!wizard_card) {
        // "The level can be finished without all the seeds": only the three
        // seeds of FireSeedPlant8 (the drawbridge) are collected.
        std::erase_if(p.route, [](const Step& s) { return s.target.starts_with("fireseedplant") && s.target != "fireseedplant8"; });
        std::erase_if(p.route, [](const Step& s) { return s.target == "trigger12"; });
    }

    // Spatial gates (doors the event graph cannot see). Region order from the
    // owned BSP zones (--zones 12): the cave end (zone 1: stalactite room,
    // Trigger7/10, CutScene5, last area) connects to the rest of the caves
    // (zone 3) only through zone 6 (portals at y=-2064 x~5960 and y=-1272
    // x~9330: the tentacula corridor with FireSeedPlant0, Trigger24 and
    // savepoint4). Inside zone 3 the order follows the savepoints, music triggers and coordinates;
    // those are inferred, not BSP-traced.
    const auto gate = [&](std::initializer_list<const char*> targets, const char* key) {
        for (const auto* t : targets) p.gates[t].push_back(key);
    };
    // Gear room -> pit log doors (either) -> AlohomoraCaveDoor2 -> outside ledge.
    gate({"spelltrigger7"}, "mover:mover31|mover:mover32");
    gate({"trigger18", "spelltrigger11"}, "mover:mover16");
    gate({"spelltrigger13"}, "mover:mover27");
    // Log bridge -> savepoint1, the boulder pile and the FireSeedTrigger1 room.
    gate({"savepoint1", "boulder2", "boulder3", "boulder4", "boulder5", "fireseedtrigger1", "trigger20", "fireseedplant8",
          "woodchest1", "ironchest2"}, "mover:mover13");
    // Mover17 drawbridge (FireSeedTrigger1): the report's main progression gate.
    gate({"trigger3", "fireseedplant4", "trigger22", "savepoint2", "fireseedplant3", "fireseedplant2", "boulder0",
          "spelltrigger12", "spelltrigger6", "ironchest3"}, "mover:mover17");
    // CrunchyRockDoor1 (Mover3, boulder0 through Trigger0) -> crab, savepoint3,
    // tentacula corridor (zone 6) and the whole cave end (zone 1).
    gate({"firecrab2", "savepoint3", "trigger23", "spelltrigger15", "spelltrigger9", "venomoustent12", "venomoustent0",
          "fireseedplant0", "trigger24", "savepoint4", "trigger25", "spelltrigger10", "spelltrigger1", "spelltrigger2",
          "spelltrigger3", "spelltrigger4", "spelltrigger5", "trigger10", "trigger7", "cutscene5", "trigger26",
          "spelltrigger8", "trigger28", "boulder1"}, "mover:mover3");
    // Stepping stones: Stalag4 lands next to the north-bank plant (BSP pit zone 2, x 8917-10255).
    gate({"fireseedplant6"}, "mover:mover18");
    // Last area beyond LogDoor20.
    gate({"trigger27", "fireseedplant7"}, "mover:mover14");
    // CutScene5 walks Harry from CutMark26 to CutMark7 through GateFromCaves: it must be open (Trigger7).
    gate({"cutscene5"}, "mover:mover1");
    // Back at the hut only through CutScene5's teleport (the caves are one-way).
    gate({"trigger12", "trigger6", "trigger8", "trigger9", "trigger16"}, "scene:cutscene5");
    // Hagrid's hut interior is a separate pocket: CutScene2/4 (touch-startable
    // by class default) are reachable only after GoInsideCutscene.
    gate({"cutscene2", "cutscene4"}, "scene:cutscene7");
    p.notes = {
        "Map runtime: fire1::Level (the map-12 controller) owns plants, seeds, FireSeedTriggers, boulders, crabs and mesh swaps; "
        "its outputs feed MapEventGraph as quest_fire1_scene.inl does.",
        "Gates: zone order from the owned BSP (cave end zone 1 only via the zone 6 corridor); door order inside zone 3 is inferred "
        "from savepoints, music triggers and coordinates, not BSP-traced.",
        "Encounters (doxies, tentacula, fire crab) are hazards in retail, not graph locks: their steps exercise the controllers and "
        "show as not graph-required.",
        "Seeds land on a plant-height floor probe (no BSP floor), so seed flight and pickup positions are approximate.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
