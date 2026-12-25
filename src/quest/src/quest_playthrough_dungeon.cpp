// Playthrough adapter for the Lev3_Dungeon map controller (dungeon::Runtime).
// It mirrors the scene: graph effects go to Runtime::OnEffect, cutscene commands to
// OnCutsceneCommand, ingredient pickups to Collect followed by MapEventGraph::Signal
// (Engine.Decoration Destroyed fires Event), and class-proximity plates (OwnsTrigger) to
// Runtime::Advance with the carrier moved onto the plate. Its mover effects and dispatch tags
// then reach the graph the way reduce_effects applies them.
#include "hpvr/quest_playthrough_controllers.h"
#include "hpvr/quest_playthrough_bank.h"

#include "hpvr/quest_dungeon.h"

#include <algorithm>
#include <cstdio>

namespace hpvr::quest::playthrough {
namespace {
namespace dg = ::hpvr::quest::dungeon;

std::string Folded(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}

class Dungeon final : public GameplayController {
public:
    [[nodiscard]] std::unique_ptr<GameplayController> Clone() const override { return std::make_unique<Dungeon>(*this); }

    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) override {
        if (!dg::LoadLayout(census, layout_)) { if (error) *error = "dungeon::LoadLayout failed"; return false; }
        if (!runtime_.Load(layout_)) { if (error) *error = "dungeon::Runtime::Load failed"; return false; }
        for (const auto& a : census.actors) {
            const auto name = Folded(a.object_name);
            names_[a.actor_reference] = name;
            if (!by_name_.contains(name)) by_name_[name] = a.actor_reference;
        }
        // Harry stands far from every plate, pit and ghost: plates are driven only by their carriers.
        inputs_.harry = {{1.0e6F, 1.0e6F, 1.0e6F}, 22, 45};
        return true;
    }

    void OnEffect(const MapEventEffect& effect) override {
        if (effect.kind == MapEventKind::checkpoint) SaveRoundTrip(Name(effect.actor_reference));
        (void)runtime_.OnEffect(effect);
        DrainRuntime();
        if (runtime_.errand_assigned() && !errand_) { errand_ = true; keys_.emplace_back("ctl:errand"); }
    }

    void OnCutsceneLine(std::int32_t scene, bool harry_track, std::string_view op, std::string_view argument) override {
        runtime_.OnCutsceneCommand(scene, harry_track, op, argument);
        DrainRuntime();
    }
    void OnCutsceneFinished(std::int32_t scene) override {
        runtime_.OnCutsceneFinished(scene);
        DrainRuntime();
        if (runtime_.errand_assigned() && !errand_) { errand_ = true; keys_.emplace_back("ctl:errand"); }
    }

    ControllerOutput Pickup(std::int32_t actor) override {
        ControllerOutput out;
        const auto found = std::ranges::find(layout_.ingredients, actor, &dg::IngredientPickup::actor);
        if (found == layout_.ingredients.end()) return out;
        out.handled = true;
        const auto collected = runtime_.Collect(actor);
        if (!collected) {
            out.problem = Name(actor) + (found->collectable ? " was already collected" : " is not collectable here (bCollideActors=False)");
            return out;
        }
        const auto flag = Folded(dg::TravelFlagName(collected->kind));
        keys_.push_back("ctl:has:" + flag);
        if (!collected->event.empty()) out.signals.push_back(actor);
        out.notes.push_back("dungeon::Runtime collects " + Name(actor) + ": " + std::string(dg::TravelFlagName(collected->kind)) +
                            ", " + std::string(dg::kIngredientPickupSound) +
                            (collected->event.empty() ? std::string{} : ", destroy fires " + collected->event));
        return out;
    }

    [[nodiscard]] bool OwnsTrigger(std::int32_t actor) const override { return runtime_.OwnsTrigger(actor); }

    ControllerOutput Place(std::int32_t plate, std::string_view carrier_name) override {
        ControllerOutput out;
        const auto trigger = std::ranges::find(layout_.proximity, plate, &dg::ProximityTrigger::actor);
        if (trigger == layout_.proximity.end()) return out;
        out.handled = true;
        const auto carrier = carrier_name.empty() ? std::int32_t{} : Find(carrier_name);
        if (!carrier_name.empty() && !carrier) { out.problem = std::string(carrier_name) + " is not placed on this map"; return out; }
        const auto& cls = trigger->proximity_class;
        if (cls == "baseprops") {
            const auto block = carrier ? carrier : FreeBlock();
            if (std::ranges::find(layout_.levitation_blocks, block, &dg::LevitationBlock::actor) == layout_.levitation_blocks.end()) {
                out.problem = (block ? Name(block) : std::string("no free block")) + " is not a WingardiumBlock the runtime tracks";
                return out;
            }
            auto at = trigger->shape.center;
            at[2] += 30;  // resting on the plate
            inputs_.levitation_positions[block] = at;
            plate_of_[block] = plate;
            Collect(runtime_.Advance(.016F, inputs_), out);
            out.notes.push_back("Wingardium: " + Name(block) + " rests on " + Name(plate));
        } else if (cls == "gridmover" || cls == "gridmover2") {
            const auto block = carrier ? carrier : GridCarrier(*trigger);
            const auto found = std::ranges::find(layout_.grid_blocks, block, &dg::GridBlock::actor);
            if (found == layout_.grid_blocks.end()) { out.problem = "no GridMover the runtime tracks can reach " + Name(plate); return out; }
            // Trigger.IsRelevant for the named plate: a block passing the pit spot may fire the
            // neighbouring trigger (Trigger9/11 are 10 uu apart), but not this one.
            if (!GridRelevant(*found, *trigger)) {
                out.problem = Name(block) + " is not relevant to " + Name(plate) + " (" + found->class_name + ", Event " + found->event +
                              "; plate wants " + cls + (trigger->must_match_tag ? ", Event " + trigger->tag : std::string{}) + ")";
                return out;
            }
            // Flipendo pushes the block across the pit trigger column, then on.
            inputs_.grid_positions[block] = {trigger->shape.center[0], trigger->shape.center[1], found->shape.center[2]};
            Collect(runtime_.Advance(.016F, inputs_), out);
            inputs_.grid_positions.erase(block);
            Collect(runtime_.Advance(.016F, inputs_), out);
            out.notes.push_back("Flipendo pushes " + Name(block) + " (Event " + found->event + ") through " + Name(plate));
        } else if (cls == "bloodybaron") {
            if (!runtime_.baron_active()) { out.problem = "the Bloody Baron is not patrolling (WindDispatcher not received)"; return out; }
            bool opened = false;
            for (int i = 0; i < 4800 && !(opened && !out.closed.empty()); ++i) {
                const auto size = out.opened.size();
                Collect(runtime_.Advance(.05F, inputs_), out);
                opened |= out.opened.size() > size;
            }
            out.notes.push_back("the Bloody Baron's patrol carries him through " + Name(plate));
        } else {
            out.problem = Name(plate) + " waits for " + cls + ", which the dungeon runtime does not move";
            return out;
        }
        if (out.opened.empty() && out.dispatch.empty()) out.problem = "dungeon::Runtime saw no " + cls + " contact on " + Name(plate);
        return out;
    }

    std::vector<std::string> DrainKeys() override { return std::exchange(keys_, {}); }
    // The scene banks Runtime::Serialize (DG1); the block positions on
    // their plates stand for its mover/prop bank.
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        if (!keys_.empty()) return std::nullopt;
        return (bank::Writer("DGSIM1") << runtime_.Serialize() << plate_of_ << inputs_.levitation_positions << travel_ << landing_
                                       << points_ << saves_ << errand_ << problems_).str();
    }
    bool RestoreState(std::string_view state) override {
        std::string saved;
        std::map<std::int32_t, std::int32_t> plates;
        std::map<std::int32_t, dg::Vec3> blocks;
        std::optional<std::string> travel;
        std::optional<dg::Vec3> landing;
        int points = 0;
        unsigned saves = 0;
        bool errand = false;
        std::vector<std::string> problems;
        bank::Reader in(state, "DGSIM1");
        in >> saved >> plates >> blocks >> travel >> landing >> points >> saves >> errand >> problems;
        dg::Runtime runtime;
        if (!in.done() || !runtime.Load(layout_) || !runtime.Restore(saved)) return false;
        runtime_ = std::move(runtime);
        plate_of_ = std::move(plates);
        inputs_.levitation_positions = std::move(blocks);
        travel_ = std::move(travel);
        landing_ = landing;
        points_ = points;
        saves_ = saves;
        errand_ = errand;
        problems_ = std::move(problems);
        return true;
    }
    [[nodiscard]] std::optional<std::string> Travel() const override { return travel_; }

    [[nodiscard]] std::vector<std::string> Summary() const override {
        std::vector<std::string> lines;
        lines.push_back("house points applied " + std::to_string(points_) + " (GiveHousePoints)");
        std::string flags;
        for (std::size_t i = 0; i < dg::kIngredientCount; ++i)
            if (runtime_.travel().has[i]) flags += (flags.empty() ? "" : ", ") + std::string(dg::TravelFlagName(static_cast<dg::Ingredient>(i)));
        lines.push_back("travel flags set: " + (flags.empty() ? std::string("none") : flags));
        std::string remaining;
        for (const auto i : runtime_.ErrandRemaining()) remaining += (remaining.empty() ? "" : ", ") + std::string(dg::TravelFlagName(i));
        lines.push_back(std::string("errand ") + (runtime_.errand_assigned() ? "assigned" : "NOT assigned") +
                        (remaining.empty() ? std::string{} : "; still missing for the next map: " + remaining));
        if (landing_) {
            char text[96];
            std::snprintf(text, sizeof text, "bridge relocation to (%.1f, %.1f, %.1f)", (*landing_)[0], (*landing_)[1], (*landing_)[2]);
            lines.emplace_back(text);
        } else lines.emplace_back("no bridge relocation");
        lines.push_back("travel request: " + (travel_ ? *travel_ : std::string("none")));
        lines.push_back("save bank (DG1) restored into a fresh runtime at " + std::to_string(saves_) + " savepoint(s)");
        return lines;
    }
    [[nodiscard]] std::vector<std::string> Problems() const override { return problems_; }

private:
    std::string Name(std::int32_t actor) const {
        const auto found = names_.find(actor);
        return found == names_.end() ? "#" + std::to_string(actor) : found->second;
    }
    std::int32_t Find(std::string_view name) const {
        const auto found = by_name_.find(Folded(name));
        return found == by_name_.end() ? 0 : found->second;
    }
    std::int32_t FreeBlock() const {
        for (const auto& b : layout_.levitation_blocks) if (!plate_of_.contains(b.actor)) return b.actor;
        // Every block rests on a plate: lift the first one off its plate.
        return layout_.levitation_blocks.empty() ? 0 : layout_.levitation_blocks.front().actor;
    }
    // ClassIsChildOf plus bTT_CP_EventMustMatchTag, as Trigger.IsRelevant.
    static bool GridRelevant(const dg::GridBlock& block, const dg::ProximityTrigger& trigger) {
        if (trigger.proximity_class == "gridmover2" && block.class_name != "engine.gridmover2") return false;
        return !trigger.must_match_tag || block.event == trigger.tag;
    }
    std::int32_t GridCarrier(const dg::ProximityTrigger& trigger) const {
        for (const auto& b : layout_.grid_blocks) if (GridRelevant(b, trigger)) return b.actor;
        return 0;
    }
    void Collect(const dg::Output& frame, ControllerOutput& out) {
        for (const auto& e : frame.mover_effects) (e.enabled ? out.opened : out.closed).push_back(e.actor_reference);
        for (const auto& tag : frame.dispatch) out.dispatch.push_back(tag);
    }
    // The scene appends Runtime::Serialize to the CHALLENGE_WORLD record at a
    // savepoint and restores it on reload. Continue from the restored copy, so
    // anything the bank drops shows up later in the run.
    void SaveRoundTrip(const std::string& where) {
        const auto bank = runtime_.Serialize();
        dg::Runtime restored;
        if (bank.empty() || !restored.Load(layout_) || !restored.Restore(bank) || restored.Serialize() != bank) {
            problems_.push_back("dungeon save bank does not round-trip at " + where);
            return;
        }
        runtime_ = std::move(restored);
        ++saves_;
    }
    void DrainRuntime() {
        if (const auto at = runtime_.DrainRelocation()) { landing_ = at; keys_.emplace_back("ctl:landed"); }
        if (auto stem = runtime_.DrainTravel()) travel_ = std::move(stem);
        points_ += runtime_.DrainHousePointDelta();
    }

    dg::Layout layout_;
    dg::Runtime runtime_;
    dg::Inputs inputs_;
    std::map<std::int32_t, std::string> names_;
    std::map<std::string, std::int32_t> by_name_;
    std::map<std::int32_t, std::int32_t> plate_of_;
    std::vector<std::string> keys_;
    std::optional<std::string> travel_;
    std::optional<dg::Vec3> landing_;
    std::vector<std::string> problems_;
    int points_{};
    unsigned saves_{};
    bool errand_{};
};
}  // namespace

GameplayFactory DungeonController() {
    return [] { return std::make_unique<Dungeon>(); };
}

}  // namespace hpvr::quest::playthrough
