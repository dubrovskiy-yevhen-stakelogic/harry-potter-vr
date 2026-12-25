// Map 23 Lev4_Sneak2 ("Sneak Down From The Tower"): the retail critical path
// from the tower top to CutScene0 `ChangeLevel Lev5_Fluffy`, driven through
// the real map controller sneak::Session (cloak, Filch / Mrs Norris AI,
// lures, TriggerToggleHasCloak, TakeAllBeansTrigger).
//
// Sources: owned-data dumps (hpvr_quest_playthrough_sim --dump 23 and
// --props 23 <class> for locations). Gates stand in for
// doors, levels and the shaft; their placement is read from actor locations
// (UU), not BSP-verified.
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_bank.h"
#include "hpvr/quest_sneak_session.h"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

namespace hpvr::quest::playthrough {
namespace {

std::string Lower(std::string_view text) {
    std::string out(text);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return out;
}

// sneak::Session inside the simulator. Graph actor_trigger effects reach
// Session::OnActorTrigger exactly as quest_sneak_runtime.inl routes them;
// drive steps advance the guard AI with Harry standing still at an actor's
// location (cloaked, not aiming, no BSP: line of sight is always clear).
class Sneak2Runtime final : public MapRuntime {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) {
        if (!session_.Load(census, error)) return false;
        if (!session_.has_player()) {
            if (error) *error = "no Hub4.InvisibleHarry in the census";
            return false;
        }
        for (const auto& a : census.actors)
            places_.emplace_back(Lower(a.object_name),
                                 sneak::Vec3{a.location_unreal.x, a.location_unreal.y, a.location_unreal.z});
        return true;
    }

    std::vector<std::string> OnTag(std::string_view) override { return {}; }

    std::vector<std::string> OnActorTrigger(std::int32_t reference, std::string_view name) override {
        const std::string n(name);
        const bool sneak_class = n.starts_with("sneakfilch") || n.starts_with("sneaknorris") ||
            n.starts_with("sneakbasestation") || n.starts_with("triggertogglehascloak") || n.starts_with("takeallbeanstrigger");
        if (session_.OnActorTrigger(reference)) {
            handled_.push_back(n);
            for (const auto& st : session_.world().stations())
                if (st.actor_reference == reference && st.guard < 0) unresolved_.push_back(n + " (no guard named " + st.actor_name + ")");
        } else if (sneak_class) unresolved_.push_back(n + " (no sneak receiver)");
        return {};
    }

    bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary,
               std::string& problem) override {
        // "#n" suffixes keep repeated checks distinct progress keys.
        const std::string a(action.substr(0, action.find('#')));
        if (a.starts_with("guards:")) return Guards(a.substr(7), summary, problem);
        if (a == "audit") {
            // Every hub4 receiver the graph triggered reached the controller,
            // and every lure found its guard.
            std::size_t lures = 0, toggles = 0;
            for (const auto& n : handled_) (n.starts_with("sneakbasestation") ? lures : toggles)++;
            summary = std::to_string(handled_.size()) + " sneak triggers (" + std::to_string(lures) + " lures, " +
                std::to_string(toggles) + " guard/cloak/bean toggles), " + std::to_string(session_.world().warnings().size()) +
                " AI data warnings; active guards:";
            for (const auto& g : session_.world().guards()) if (g.active) summary += " " + Lower(g.name);
            if (!unresolved_.empty()) {
                for (const auto& u : unresolved_) problem += (problem.empty() ? "" : "; ") + u;
                return false;
            }
            return true;
        }
        if (a.starts_with("patrol:")) return Patrol(a.substr(7), dispatch, summary, problem);
        if (a == "cloak:on" || a == "cloak:off") {
            const bool want = a == "cloak:on";
            summary = std::string("cloak ") + (session_.cloak().has_cloak ? "on" : "off");
            if (session_.cloak().has_cloak != want) { problem = "Harry's cloak is " + summary.substr(6) + ", expected " + a.substr(6); return false; }
            return true;
        }
        if (a.starts_with("beans:")) {
            // TakeAllBeansTrigger: -25 beans, clamped at 0, no check (retail).
            const auto frame = session_.Advance(0.0F, Still());
            taken_ += frame.take_beans;
            const auto before = static_cast<std::uint32_t>(std::stoul(a.substr(6)));
            std::uint32_t after = before;
            for (std::uint32_t i = 0; i < taken_; ++i) after = sneak::TakeAllBeans(after);
            summary = "TakeAllBeans x" + std::to_string(taken_) + ": " + std::to_string(before) + " -> " + std::to_string(after);
            if (taken_ != 1) { problem = "TakeAllBeans fired " + std::to_string(taken_) + " times, expected once"; return false; }
            return true;
        }
        problem = "unknown sneak2 runtime action " + a;
        return false;
    }

    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<Sneak2Runtime>(*this); }

    [[nodiscard]] const sneak::Session& session() const { return session_; }
    [[nodiscard]] const std::vector<std::string>& handled() const { return handled_; }

    // sneak::Session banks guards and cloak (SNEAKSESSION); the
    // receivers seen and the bean takes are kept for the test.
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        return (bank::Writer("SNEAK2SIM1") << session_.Serialize() << handled_ << unresolved_ << harry_ << taken_).str();
    }
    bool RestoreState(std::string_view state) override {
        std::string saved;
        std::vector<std::string> handled, unresolved;
        sneak::Vec3 harry{};
        std::uint32_t taken = 0;
        bank::Reader in(state, "SNEAK2SIM1");
        in >> saved >> handled >> unresolved >> harry >> taken;
        auto session = session_;
        if (!in.done() || !session.Restore(saved)) return false;
        session_ = std::move(session);
        handled_ = std::move(handled);
        unresolved_ = std::move(unresolved);
        harry_ = harry;
        taken_ = taken;
        return true;
    }

private:
    sneak::PlayerInput Still() const {
        sneak::PlayerInput in;
        in.position = harry_;
        return in;
    }
    // "guards:<guard>=on|off,...": the AI's bSneakActive for each named guard.
    bool Guards(const std::string& spec, std::string& summary, std::string& problem) {
        std::size_t start = 0;
        bool ok = true;
        while (start < spec.size()) {
            auto comma = spec.find(',', start);
            if (comma == std::string::npos) comma = spec.size();
            const auto item = spec.substr(start, comma - start);
            start = comma + 1;
            const auto eq = item.find('=');
            const auto name = item.substr(0, eq);
            const bool want = eq != std::string::npos && item.substr(eq + 1) == "on";
            const sneak::Guard* guard = nullptr;
            for (const auto& g : session_.world().guards()) if (Lower(g.name) == name) guard = &g;
            if (!guard) { problem = "no guard " + name; return false; }
            const auto state = std::string(guard->active ? "on" : "off") + "/" + std::string(sneak::ModeName(guard->mode));
            summary += (summary.empty() ? "" : ", ") + name + " " + state;
            if (guard->active != want) {
                problem += (problem.empty() ? "" : "; ") + name + " is " + state + ", expected " + (want ? "on" : "off");
                ok = false;
            }
        }
        return ok;
    }
    // "patrol:<tag>@<actor>[/<seconds>]": Harry waits at <actor> until a
    // guard's PatrolPoint sends <tag> (PatrolPoint.EventToSend).
    bool Patrol(const std::string& spec, std::vector<std::string>& dispatch, std::string& summary, std::string& problem) {
        const auto at = spec.find('@');
        if (at == std::string::npos) { problem = "patrol needs <tag>@<actor>"; return false; }
        const auto tag = spec.substr(0, at);
        auto where = spec.substr(at + 1);
        float limit = 600.0F;
        if (const auto slash = where.find('/'); slash != std::string::npos) {
            limit = std::stof(where.substr(slash + 1));
            where = where.substr(0, slash);
        }
        bool found = false;
        for (const auto& [name, loc] : places_) if (name == where) { harry_ = loc; found = true; break; }
        if (!found) { problem = "no actor " + where + " to wait at"; return false; }
        constexpr float kStep = 0.1F;
        bool reached = false;
        float t = 0;
        for (; t < limit && !reached; t += kStep) {
            const auto frame = session_.Advance(kStep, Still());
            taken_ += frame.take_beans;
            for (const auto& out : frame.dispatch_tags) {
                dispatch.push_back(out);
                if (Lower(out) == tag) reached = true;
            }
            if (!frame.detected_guards.empty() || frame.freeze_player || frame.restart || session_.world().caught()) {
                const auto& g = session_.world().guards()[static_cast<std::size_t>(
                    frame.detected_guards.empty() ? std::max(session_.world().catcher(), 0) : frame.detected_guards.front())];
                char buf[96];
                std::snprintf(buf, sizeof buf, "%s detected Harry at %.1f s", g.name.c_str(), static_cast<double>(t));
                problem = buf;
                return false;
            }
        }
        char buf[128];
        std::snprintf(buf, sizeof buf, "guards patrol %.1f s, Harry still at %s, cloak opacity %.2f", static_cast<double>(t),
                      where.c_str(), static_cast<double>(session_.cloak().opacity));
        summary = buf;
        if (!reached) { problem = "no guard sent " + tag + " within " + std::to_string(static_cast<int>(limit)) + " s"; return false; }
        return true;
    }

    sneak::Session session_;
    std::vector<std::pair<std::string, sneak::Vec3>> places_;
    std::vector<std::string> handled_, unresolved_;
    sneak::Vec3 harry_{};
    std::uint32_t taken_{};
};

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Place(std::string target, std::string why) { return {StepKind::place, std::move(target), "spelllev", 0, std::move(why)}; }
Step Drive(std::string action, std::string why) { return {StepKind::drive, std::move(action), {}, 0, std::move(why)}; }

}  // namespace

MapPlugin Sneak2Plugin() {
    MapPlugin p;
    p.map_id = 23;
    p.name = "Lev4_Sneak2 sneak down from the tower";
    p.runtime = [](const wand::Hp1ActorVisualCensus& census, std::string* error) -> std::unique_ptr<MapRuntime> {
        auto runtime = std::make_unique<Sneak2Runtime>();
        if (!runtime->Load(census, error)) return nullptr;
        return runtime;
    };
    p.route = {
        // Tower top. CutScene10 (load) wakes SneakFilch0 (Trigger bridge_filch).
        Drive("guards:sneakfilch0=on", "CutScene10 Trigger bridge_filch woke the bridge Filch"),
        Drive("patrol:bridge_norris1_cut@playerstart1",
              "Harry waits cloaked on the tower; Filch patrols to bridge_filchpoint1 (PatrolPoint0 EventToSend) and CutScene2 plays"),
        Cast("spelltrigger9", "spellaloho", "bridge-room padlock shown by CutScene2: Dispatcher8 breaks it and opens bridgeroom_door1"),
        Touch("cutscene3", "bridge room: Filch and Norris walk through room1_door1; Dispatcher2 re-locks it and arms spellTrigger8"),
        Touch("trigger2", "bridgeroom_door1 closes behind Harry"),
        Cast("spelltrigger8", "spellaloho", "room1_door1 re-locked padlock"),
        Touch("trigger0", "room 1: CutScene4 (Filch, filch_sneak_5/6) closes the door and wakes room1_filch / room1_norris"),
        Cast("spelltrigger7", "spellaloho", "room1_door2 padlock"),
        Touch("trigger1", "CutScene6: the door closes behind Harry; Filch and Norris leave by the secret bookcase"),
        // Room 3 with Nearly Headless Nick.
        Touch("trigger19", "Dispatcher6 starts Nick's introduction (CutScene17)"),
        Touch("trigger18", "room3_goFilch wakes room3_filch / room3_norris and sends them to their first stations"),
        Touch("cutscene18", "Nick points the way"),
        Touch("cutscene20", "Nick; Filch takes his second path"),
        Touch("cutscene22", "Nick; Filch to his first base station"),
        Touch("cutscene24", "Nick; Filch third path, Norris second path"),
        Cast("spelltrigger4", "spellaloho", "room3_door1 first padlock: the door opens toward the Erised corridor"),
        Touch("trigger8", "room3_door1 closes behind Harry"),
        // Mirror of Erised.
        Cast("spelltrigger6", "spellaloho", "erised_door padlock"),
        Touch("trigger10", "CutScene11 mirror_in: cloak off"),
        Drive("cloak:off", "the mirror scene took the cloak off (TriggerToggleHasCloak)"),
        Touch("trigger12", "CutScene13 mirror story (Storybook9-16, Dumbledore) -> CutScene12 mirror_out: cloak on, "
                           "erised_door opens, the filch-book and room3_door1 second lock are armed"),
        Drive("cloak:on", "CutScene12 gave the cloak back"),
        Cast("spelltrigger10", "spellaloho", "room3_door1 second padlock (unhidden by CutScene12): back into room 3"),
        Cast("spelltrigger1", "spellaloho", "filch-book bookcase lock: the bookcases open to the east corridor"),
        Touch("trigger9", "the bookcases and wall close behind Harry"),
        Touch("savepoint4", "east-corridor savepoint"),
        Cast("spelltrigger3", "spellaloho", "room4_door1 padlock"),
        Cast("spelltrigger12", "spellaloho", "room4_door2 padlock (upper landing)"),
        Touch("trigger11", "CutScene14: the door shuts, Filch and Norris jump into room 4 and start patrolling"),
        Drive("guards:sneakfilch3=on,sneaknorris3=on", "room-4 Filch and Norris patrol"),
        // Room 4 weights: four WingardiumBlocks onto their class-proximity plates.
        Place("trigger3", "room4_blockplat1: Mover3 -> filchdisB -> weight-1 round + Filch stop B"),
        Place("trigger5", "room4_blockplat2: Mover5 -> filchdisA -> weight-1 round + Filch stop A"),
        Place("trigger7", "room4_blockplat3: Mover7 -> catdisB -> weight-2 round + cat stop B"),
        Place("trigger6", "room4_blockplat4: Mover6 -> catdisA -> weight-2 round; RoundRobin3 4th call plays CutScene16, "
                          "which arms Trigger14-17"),
        Drive("guards:sneakfilch3=on,sneaknorris3=on#2", "after the 4th weight: Counter1 stopSneak toggled them off, CutScene16 back on"),
        Touch("trigger17", "CutScene5 room4_opencut: Peeves, the east doors open, Filch leaves; room-4 vases armed"),
        Drive("guards:sneakfilch3=off,sneaknorris3=on#3", "Filch left by room4_door1 (CutScene5 Trigger room4_filch); Norris chases the vases"),
        Touch("trigger13", "room4_opendoors close behind Harry"),
        // Fred and George.
        Touch("trigger22", "CutScene26: the twins' secret wall, floor and platform machine"),
        Touch("trigger23", "CutScene28: ride the shaft to the bean room; cloak toggled off; Trigger20 armed"),
        Drive("cloak:off#2", "CutScene28 ends with TriggerToggleHasCloak: Harry stays visible to the exit"),
        Touch("cutscene29", "bean trade: George takes 25 beans (TakeAllBeans), Fred gives the Ravenclaw card"),
        Drive("beans:30", "TakeAllBeansTrigger takes 25 beans, clamped at 0"),
        Touch("trigger20", "CutScene27: ride back up from the bean room"),
        Drive("audit", "every sneak receiver the graph triggered reached sneak::Session"),
        Touch("cutscene0", "exit: FadeOut, ChangeLevel Lev5_Fluffy"),
    };
    auto gate = [&p](std::initializer_list<const char*> targets, std::vector<std::string> keys) {
        for (const auto* t : targets) p.gates[t] = keys;
    };
    // Filch patrols the bridge until CutScene2; the bridge padlock is shown by it.
    gate({"spelltrigger9"}, {"scene:cutscene2"});
    // Bridge room, past bridgeroom_door1 (Mover128, y 704): Norris opens and
    // closes it in CutScene2, Harry's Alohomora is its third move.
    gate({"cutscene3", "trigger2"}, {"mover:mover128@3"});
    gate({"spelltrigger8"}, {"scene:cutscene3"});
    // Room 1 past room1_door1 (Mover55 x 992): Filch opens, Dispatcher2 closes, Harry opens.
    gate({"trigger0"}, {"mover:mover55@3"});
    gate({"spelltrigger7", "spelltrigger0"}, {"scene:cutscene4"});
    // The corridor past room1_door2 (Mover56 y -1344).
    gate({"trigger1"}, {"mover:mover56"});
    // Room 3 (x 1450-3400) and savepoint3 after the corridor scene.
    gate({"trigger18", "trigger19", "spelltrigger5", "savepoint3", "cutscene18", "cutscene20", "cutscene22", "cutscene24",
          "spelltrigger4"},
         {"scene:cutscene6"});
    // The Erised corridor south of room3_door1 (Mover57 y -3776).
    gate({"trigger8", "spelltrigger6"}, {"mover:mover57"});
    // The Erised room past erised_door (Mover58).
    gate({"trigger10"}, {"mover:mover58"});
    // Trigger12 (1021, -3169) lies deep in the room; Trigger10 (r200) spans its
    // entrance at (1523, -4083), so mirror_in always plays first.
    gate({"trigger12"}, {"mover:mover58", "scene:cutscene11"});
    // Back in room 3: room3_door1 reopened by the second lock, or the gate CutScene12 drops.
    gate({"spelltrigger1"}, {"mover:mover57@3|mover:mover73"});
    // East corridor past the filch-book bookcases (Mover53): CutScene12 opens
    // and closes them for Norris and Filch, Harry's Alohomora is the third move.
    gate({"trigger9", "savepoint4", "bronzechest1", "spelltrigger2", "spelltrigger3"}, {"mover:mover53@3"});
    // Upper landing past room4_door1 (Mover60), then room 4 past room4_door2 (Mover71).
    gate({"spelltrigger12"}, {"mover:mover60"});
    gate({"trigger11"}, {"mover:mover71"});
    gate({"trigger3", "trigger5", "trigger6", "trigger7", "trigger14", "trigger15", "trigger16", "trigger17"},
         {"scene:cutscene14"});
    // Fred and George's room past room4_opendoors (GradualMover0/2 x 6232).
    gate({"trigger13", "trigger22"}, {"mover:gradualmover0"});
    // The shaft platform (Mover127 F_G_Secret_1Plat) is up only after the twins' machine.
    gate({"trigger23"}, {"mover:mover127"});
    // The bean room is reached only by the shaft ride; the exit only by the ride back up
    // (BlockPlayer4 near the exit blocks the upper corridor).
    gate({"cutscene29", "trigger20"}, {"scene:cutscene28"});
    gate({"cutscene0"}, {"scene:cutscene27"});
    // Touch-start scenes placed under the floor (z 0) are started by tag only.
    gate({"cutscene2", "cutscene4", "cutscene6", "cutscene11", "cutscene12", "cutscene13", "cutscene14", "cutscene17",
          "cutscene26", "cutscene27", "cutscene28"},
         {"under-floor:never"});
    p.notes = {
        "Lev4_Sneak2 has no TriggerChangeLevel: the only exit is CutScene0 `ChangeLevel Lev5_Fluffy`.",
        "The map runtime is sneak::Session (quest_sneak_session.h): graph actor_trigger effects for guards, SneakBaseStations, "
        "TriggerToggleHasCloak and TakeAllBeansTrigger go to Session::OnActorTrigger; drive steps advance the guard AI.",
        "Tower vases are not cast at: FlipendoVaseMing never fires its Event in retail, "
        "so the StupidVases lure is not on the path.",
        "Gates are read from actor locations (doors, levels, the shaft), not BSP-verified. Touch-start cutscenes at z 0 "
        "are unreachable by walking and start by tag only.",
        "Guard detection during the walk is not simulated (no BSP sight, no footstep surfaces); only the tower wait runs the AI.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
