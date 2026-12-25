// Playthrough plug-in for campaign map 15, Lev3_Lumos ("Lumos Challenge").
//
// The route drives the retail critical path from owned data and runs the map
// controller (lumos_challenge::Director) the way the A/ scene wires it:
//   - every MapEventGraph effect goes to Director::Apply first; a consumed
//     effect skips the generic handler, a deferred mover_trigger (Mover
//     DelayTime) comes back through start_movers;
//   - cutscene `Trigger X` lines go to Director::ApplyCutsceneTrigger (the
//     TriggerReportCard -> TriggerChangeLevel exit fallback; MapEventGraph has the
//     TriggerChangeLevel node and reaches the exit itself, the director's travel request is the
//     fallback);
//   - a Flipendo hit on tut3peeves2 is an actor_spell effect that the
//     director consumes (Director::Apply -> HitPeeves); Peeves' defeat comes
//     back as a Signal request that broadcasts Peevesdies.
//
// Source: the owned dump (hpvr_quest_playthrough_sim --dump 15). Spatial gates are inferred from
// actor coordinates (rooms, pits, doors and platforms on the critical path) and are not
// BSP-verified.
#include "hpvr/quest_lumos_challenge.h"
#include "hpvr/quest_peeves.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_bank.h"

#include <memory>

namespace hpvr::quest::playthrough {
namespace {

class LumosController final : public DirectorController {
public:
    [[nodiscard]] std::unique_ptr<DirectorController> Clone() const override { return std::make_unique<LumosController>(*this); }
    [[nodiscard]] std::string name() const override { return "lumos_challenge::Director"; }

    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) override {
        const auto layout = lumos_challenge::BuildLayout(census);
        if (!layout.ok) {
            if (error) *error = layout.error;
            return false;
        }
        return director_.Load(layout);
    }

    bool Apply(const MapEventEffect& effect) override {
        const auto& peeves = director_.layout().peeves;
        if (effect.kind == MapEventKind::actor_spell && peeves.reference != 0 && effect.actor_reference == peeves.reference) {
            // A Flipendo hit on Peeves must be consumed by the director, never
            // reach the generic "spell hit completes the actor" path.
            auto& motion = director_.peeves().motion;
            if (!director_.peeves().released) {
                const bool consumed = director_.Apply(effect);
                notes_.push_back("Flipendo on " + peeves.name + " before PeevesEncounter released him: " +
                                 (consumed ? "ignored" : "NOT consumed"));
                return consumed;
            }
            // Scene stand-in: Peeves finishes his hit reaction and reaches the
            // next arena station (Taunt), where Flipendo can hit him.
            for (unsigned i = 0; i < 8 && motion.phase == peeves::Phase::Hit; ++i) (void)peeves::Advance(motion, .25F, {});
            if (motion.phase == peeves::Phase::Patrol) (void)peeves::Arrive(motion);
            const auto before = motion.hits_left;
            // The director consumes the actor_spell itself: the generic handler never sees a hit on Peeves.
            const bool consumed = director_.Apply(effect);
            const bool defeated = director_.peeves().defeat_signaled && before != 0 && motion.hits_left == 0;
            if (!consumed) notes_.push_back("lumos_challenge::Director did not consume the Flipendo hit on " + peeves.name);
            if (motion.hits_left != before)
                notes_.push_back("Flipendo hits " + peeves.name + " (" + std::to_string(motion.hits_left) + " left)" +
                                 (defeated ? ", defeated" : ""));
            return consumed;  // not consumed: the generic handler would complete Peeves on one hit
        }
        return director_.Apply(effect);
    }

    void CutsceneTrigger(std::string_view tag) override { (void)director_.ApplyCutsceneTrigger(tag); }

    void Advance(float seconds) override { director_.Advance(seconds); }

    [[nodiscard]] ControllerRequests Drain() override {
        auto requests = director_.Drain();
        ControllerRequests out;
        out.start_movers = std::move(requests.start_movers);
        out.signal_actors = std::move(requests.signal_actors);
        out.travel_stem = std::move(requests.travel_stem);
        out.notes = std::move(notes_);
        notes_.clear();
        if (requests.house_points) out.notes.push_back("StarsTrigger awards " + std::to_string(requests.house_points) + " house points");
        return out;
    }

    [[nodiscard]] const lumos_challenge::Director& director() const { return director_; }
    // Gargoyle reveals, shimmers, Peeves and the deferred movers (Director::Serialize).
    [[nodiscard]] std::optional<std::string> SaveState() const override { return (bank::Writer("LUMOSD1") << director_.Serialize()).str(); }
    bool RestoreState(std::string_view state) override {
        std::string saved;
        bank::Reader in(state, "LUMOSD1");
        in >> saved;
        auto director = director_;
        if (!in.done() || !director.Restore(saved)) return false;
        director_ = std::move(director);
        notes_.clear();
        return true;
    }

private:
    lumos_challenge::Director director_;
    std::vector<std::string> notes_;
};

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Place(std::string target, std::string spell, std::string why) {
    return {StepKind::place, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Star(std::string target, std::string why) { return {StepKind::collect_star, std::move(target), {}, 0, std::move(why)}; }
Step Wait(float seconds, std::string why) { return {StepKind::wait, {}, {}, seconds, std::move(why)}; }

}  // namespace

MapPlugin Lev3LumosPlugin() {
    MapPlugin p;
    p.map_id = kLev3LumosMapId;
    p.name = "Lev3_Lumos Lumos Challenge";
    p.director = [] { return std::make_unique<LumosController>(); };
    const std::string lumos = "spelllumas", flip = "spellflip", aloho = "spellaloho";
    p.route = {
        // Intro room (CutScene1 plays at level load: Quirrell, QUIRRELL_037/038).
        Cast("spelltrigger2", lumos, "G1: Lumos on gargoyle8; Dispatcher6 plays CutScene2 at 1.5 s and raises Mover29 at 3.1 s"),
        Star("star7", "Star7 past the intro pit, on the Mover29 platform side"),
        Touch("trigger5", "RegDoor1 opens Mover28, the intro room door"),
        Touch("trigger7", "the second RegDoor1 plate (closes Mover28 behind Harry)"),
        // Corridor at Y -48: two Flipendo switch doors and the third and second gargoyles.
        Cast("spelltrigger4", flip, "DoorFlipSwitch2: Mover35, then DoorFlip2 raises Mover33/46 (west doors)"),
        Cast("spelltrigger5", lumos, "G3: Lumos on gargoyle4; CutScene8; Mover37 rises after DelayTime 5.0"),
        Star("star4", "Star4 above the corridor, from the Mover37 platform"),
        Cast("spelltrigger6", lumos, "G4: Lumos on gargoyle3; CutScene11; Mover38/39/40 rise after DelayTime 3.5"),
        Star("star6", "Star6 at the east end of the Mover38-40 platform row (MusicFive)"),
        Cast("spelltrigger18", aloho, "secret: Winder moves Mover26 and exposes the WCVablatsky card"),
        Cast("spelltrigger3", flip, "DoorFlipSwitch1: Mover23, then DoorFlip1 raises Mover34/47 (east doors)"),
        Cast("spelltrigger1", lumos, "G2: Lumos on gargoyle7; CutScene10; AttachMover0-3 move after DelayTime 4.2 (stairs up)"),
        // Second floor, north wing.
        Cast("spelltrigger17", lumos, "G7: Lumos on gargoyle6; CutScene6; Mover20 drops into the north gap after DelayTime 4.5"),
        Place("trigger3", "spelllev", "Wingardium: WingardiumBlock13 onto Trigger3; Mover32 plate opens gate Mover19 (GargoyleGate1)"),
        Cast("spelltrigger8", lumos, "G5: Lumos on gargoyle9; CutScene13 Trigger GargoyleLooperCut starts LoopMover3"),
        Cast("spelltrigger10", lumos, "G6: Lumos on gargoyle5; CutScene12; Mover24 drops after DelayTime 4.5"),
        Star("star8", "Star8 on the Mover24 side (MusicTen)"),
        Star("star9", "Star9 across the LoopMover3 platform"),
        // Peeves arena (Trigger2 sits on Star10).
        Star("star10", "Star10 in the arena centre"),
        Touch("trigger2", "PeevesDispatcher: Peeves released, CutScene14, Pdoor1 seals the arena at 2.0 s"),
        Cast("tut3peeves2", flip, "Flipendo 1/4"),
        Cast("tut3peeves2", flip, "Flipendo 2/4"),
        Cast("tut3peeves2", flip, "Flipendo 3/4"),
        Cast("tut3peeves2", flip, "Flipendo 4/4: Peevesdies, CutScene4, Dispatcher5 reopens Pdoor1 at 1.25 s"),
        // East half.
        Touch("trigger4", "RegDoor2 opens Mover30"),
        Cast("spelltrigger15", lumos, "G11: Lumos on gargoyle1; CutScene15 (Trigger RegDoor2); LoopMover1 crosses the ZoneInfo1 pit"),
        Cast("spelltrigger13", lumos, "G10: Lumos on gargoyle0; CutScene16; LoopMover0 lifts to the upper level; LumosPlatform11 at 8 s"),
        Touch("trigger0", "DoxieDoor1: Mover3/4 open and Doxie0 attacks (runtime AI, not on the graph)"),
        Cast("spelltrigger0", flip, "BridgesSwitch: Mover22, CutScene3, BridgeDoor1 gates sink at 3.2 s, Bridges flip at 7.2 s"),
        Star("star0", "Star0 beyond the flipped bridges"),
        Cast("spelltrigger16", lumos, "G100: Lumos on gargoyle2; CutScene17; LoopMover2 circles over the ZoneInfo0 pit from 11 s"),
        Wait(12.0F, "ride LoopMover2 (8-key circle) across the pit"),
        Touch("trigger11", "MusicThirty on the exit landing"),
        Touch("starstrigger1", "7 stars >= winnerStarCount 6: ALLSTARS plays CutScene7 (Quirrell QUIRRELL_041, +20), "
                               "Trigger TriggerReportCard -> ChangeLevel -> TriggerChangeLevel0 Lev3_PreDungeon"),
    };
    // Spatial gates (inferred from coordinates).
    p.gates = {
        {"star7", {"mover:mover29"}},            // the intro pit (ZoneInfo3, Y 1428) is crossed on Mover29
        {"trigger5", {"mover:mover29"}},
        {"trigger7", {"mover:mover28"}},         // beyond the intro room door
        {"spelltrigger3", {"mover:mover28"}},
        {"spelltrigger4", {"mover:mover28"}},
        {"spelltrigger5", {"mover:mover33"}},    // west of DoorFlip2
        {"spelltrigger6", {"mover:mover33"}},
        {"star4", {"mover:mover37"}},
        {"star6", {"mover:mover40"}},
        {"spelltrigger18", {"mover:mover40"}},
        {"spelltrigger1", {"mover:mover34"}},    // east of DoorFlip1
        {"spelltrigger17", {"mover:attachmover0"}},  // the second floor is reached on the second gargoyle's stairs
        {"trigger3", {"mover:mover20"}},
        {"spelltrigger8", {"mover:mover19"}},    // behind GargoyleGate1
        {"spelltrigger10", {"mover:mover20"}},
        {"star8", {"mover:mover24"}},
        {"star9", {"mover:loopmover3"}},         // the fifth gargoyle's platform moves only through CutScene13
        {"star10", {"mover:attachmover0"}},
        {"trigger2", {"mover:attachmover0"}},
        {"tut3peeves2", {"mover:attachmover0"}},
        {"trigger4", {"mover:mover41@2"}},       // the arena doors reopen after Peevesdies
        {"spelltrigger15", {"mover:mover30"}},
        {"spelltrigger13", {"mover:mover30"}},
        {"trigger0", {"mover:loopmover1"}},
        {"spelltrigger0", {"mover:mover3"}},
        {"star0", {"mover:mover10"}},
        {"spelltrigger16", {"mover:loopmover0"}},
        {"trigger11", {"mover:loopmover2"}},
        {"starstrigger1", {"mover:loopmover2"}},
    };
    p.notes = {
        "Lev3_Lumos: the event graph never gates StarsTrigger1; every gate on this route is spatial (doors, pits, "
        "invisible Lumos platforms) and inferred from coordinates, not BSP-verified.",
        "StarsTrigger1 exits with any star count (MINSTARS below 5), so stars are not graph-required; the route collects "
        "all 7 for ALLSTARS (+20).",
        "Star10 shares Trigger2's spot (r30), so a full-star run always starts the Peeves encounter; Pdoor1 then seals "
        "the arena until Peevesdies.",
        "Doxie0/Doxie1 attack after DoxieDoor1/2 open; their AI is runtime-only and not on the exit path.",
        "Peeves hits assume the scene's arena route brings him to a station (Taunt) between hits; hitCount 4 is the "
        "map-4 value (tut3Peeves default not decoded).",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
