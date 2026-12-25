// Playthrough plug-in for campaign map 7, Lev2_Inc_B ("Incendio Challenge
// Two"). The route follows the retail room order east to west (start yard,
// Big VT room 1, middle room, Giant VT room 2, small VT room, fountain room,
// Sprout) and drives the map's shipped controllers headlessly:
//   - hpvr::quest::tentacula::Field (Venomous Tentacula, quest_inc_b_tentacula.h)
//   - hpvr::quest::spiky::Field (SpikyBush, quest_inc_b_spiky_bush.h)
// on the owned census. A VT room or a bush lane opens to the route only after
// the controller proves the hazard is beaten (runtime:<key> progress keys).
//
// Source: the owned census (hpvr_quest_playthrough_sim --dump 7 / --props 7 <name>). Door
// placement between rooms is read from mover, trigger and switch coordinates and from the camera
// beats each switch plays (CutScene1 shows ExitBgVTdoor, CutScene4 the Bigvtexit doors); it is
// not BSP-verified.
#include "hpvr/quest_inc_b.h"
#include "hpvr/quest_inc_b_spiky_bush.h"
#include "hpvr/quest_inc_b_tentacula.h"
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_bank.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace hpvr::quest::playthrough {
namespace {
std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
std::string Seconds(float value) {
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.1f s", static_cast<double>(value));
    return buffer;
}

using Vec3 = std::array<float, 3>;

// Assumed walking speed (uu/s) and frame step of the headless walks.
constexpr float kWalkSpeed = 200.0F;
constexpr float kFrame = 1.0F / 60.0F;
// baseHarry's hit state: one TakeDamage, then a short window without hits.
constexpr float kHitRecovery = 1.0F;
constexpr float kHarryZ = 88.0F;  // PlayerStart1 z; floor + BaseHarry half height
// Harry casts Incendio at a burned root once it is this close (uu), and again
// whenever its heads are all awake again, at most once per kRecast seconds.
constexpr float kCastRange = 600.0F;
constexpr float kRecast = 1.0F;

// A walk through a hazard room: waypoints (Unreal x, y) and the VT1 roots the
// route burns with Incendio from the first waypoint before walking.
struct RoomPath {
    std::string key;                     // "path:<key>" touch target, "runtime:path:<key>" grant
    std::string what;
    std::vector<std::array<float, 2>> points;
};

std::vector<RoomPath> Paths() {
    return {
        // GN doors (Mover27 bar at x -480) -> switch spellTrigger2 (-848, 5392) -> ExitBgVTdoor (Mover18, y 6528).
        {"bigvt1", "Big VT room 1 (Sam: VT1 + 6 large heads)", {{-480, 6400}, {-620, 6080}, {-640, 5800}, {-848, 5480}, {-640, 5800}, {-620, 6080}, {-832, 6480}}},
        // Middle-room west exit corridor (x -2142) south through Giant VT room 2 to Bigvtexit (y 4256).
        {"giantvt2", "Giant VT room 2 (Maximillian, Edward, Tristan)", {{-2142, 6300}, {-2142, 5420}, {-2143, 4300}}},
        // Bigvtexit -> savepoint0 -> switch spellTrigger10 (-3536, 3904) -> smvtport1 (Mover52, x -3712).
        {"smallvt", "small VT room (10 small VT1/VT2 pairs)", {{-2143, 4256}, {-2514, 4048}, {-2850, 3900}, {-3100, 3780}, {-3380, 3790}, {-3536, 3960}, {-3712, 4048}}},
    };
}

struct WalkResult {
    unsigned hits{}, casts{};
    std::set<std::int32_t> hitters;
    float seconds{};
};

class IncBController final : public RuntimeController {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) override {
        if (!plants_.Load(census)) { if (error) *error = "tentacula::Field rejected the census"; return false; }
        if (!bushes_.Load(census)) { if (error) *error = "spiky::Field rejected the census"; return false; }
        for (const auto& p : plants_.plants()) {
            names_[p.actor] = Fold(p.object_name);
            if (p.body == tentacula::Body::root) roots_[Fold(p.object_name)] = p.actor;
        }
        for (const auto& b : bushes_.bushes()) { names_[b.actor] = Fold(b.object_name); bush_by_name_[Fold(b.object_name)] = b.actor; }
        if (roots_.size() != 14 || bush_by_name_.size() != 6) {
            if (error) *error = "expected 14 VenomousTent1 and 6 SpikyBush (owned Lev2_Inc_B)";
            return false;
        }
        return true;
    }
    [[nodiscard]] bool Handles(const Step& step) const override {
        const auto target = Fold(step.target);
        if (step.kind == StepKind::spell) return roots_.contains(target) || bush_by_name_.contains(target);
        return step.kind == StepKind::touch && target.starts_with("path:");
    }
    Outcome Apply(const Step& step, const std::set<std::string>& known) override {
        Outcome out;
        const auto target = Fold(step.target);
        if (step.kind == StepKind::spell && !known.contains(step.spell)) {
            out.problem = step.spell + " is not known on this map yet";
            return out;
        }
        if (step.kind == StepKind::spell && roots_.contains(target)) return Burn(target, step.spell);
        if (step.kind == StepKind::spell) return Wither(target, step.spell);
        return Walk(target.substr(5));
    }
    // Both fields bank themselves (Field::Save); burned_ is which VT1
    // roots the route burns again on approach.
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        return (bank::Writer("INCB1") << plants_.Save() << bushes_.Save() << burned_).str();
    }
    bool RestoreState(std::string_view state) override {
        std::string plants, bushes;
        std::set<std::int32_t> burned;
        bank::Reader in(state, "INCB1");
        in >> plants >> bushes >> burned;
        auto field = plants_;
        auto lanes = bushes_;
        if (!in.done() || !field.Restore(plants) || !lanes.Restore(bushes)) return false;
        plants_ = std::move(field);
        bushes_ = std::move(lanes);
        burned_ = std::move(burned);
        return true;
    }

private:
    // VenomousTent1 eVulnerableToSpell=2: only spellIncendio reaches HandleIncendioSpell.
    Outcome Burn(const std::string& name, const std::string& spell) {
        Outcome out;
        if (spell != "spellincendio") { out.problem = name + " reacts only to spellincendio, not " + spell; return out; }
        const auto root = roots_.at(name);
        auto probe = plants_;
        tentacula::Report report;
        if (!probe.Incendio(root, report)) { out.problem = name + " is not targetable"; return out; }
        burned_.insert(root);
        const auto heads = plants_.LinkedHeads(root);
        out.ok = true;
        out.effects = " burn " + name + " (" + std::to_string(heads.size()) + " heads)";
        out.keys.push_back("runtime:burn:" + name);
        for (const auto& event : report.events) out.tags.push_back(event);
        if (heads.empty()) out.log.push_back(name + ": Incendio reaches no VT2 (link '" + plants_.Find(root)->link + "')");
        return out;
    }
    // SpikyBush: any spell class reaches TakeSpellEffect -> ShootSpikes, KillMaimDestroy.
    Outcome Wither(const std::string& name, const std::string& spell) {
        Outcome out;
        const auto actor = bush_by_name_.at(name);
        const auto* bush = bushes_.Find(actor);
        // Cast from 300 uu (outside the 200 uu volley range), on the room side (x -1100 .. -1952, y 6655).
        spiky::Harry harry;
        const float dy = 6655.0F - bush->location[1];
        harry.location = {bush->location[0], bush->location[1] + (dy < 0 ? -300.0F : 300.0F), kHarryZ};
        spiky::Report report;
        if (!bushes_.Spell(actor, harry, report)) { out.problem = name + " is already withered"; return out; }
        unsigned spikes = 0;
        for (float t = 0; t < 3.0F; t += kFrame) spikes += bushes_.Advance(kFrame, harry).spike_hits;
        if (bushes_.Alive(actor)) { out.problem = name + " still alive after " + spell; return out; }
        out.ok = true;
        out.effects = " wither " + name;
        out.keys.push_back("runtime:bush:" + name);
        out.log.push_back(name + ": " + spell + " -> withered (no-thorns mesh, stops blocking); parting volley hit Harry " +
                          std::to_string(spikes) + "x from 300 uu");
        return out;
    }
    WalkResult Simulate(const RoomPath& path, bool burn) const {
        auto field = plants_;
        WalkResult result;
        tentacula::Harry harry;
        harry.location = {path.points.front()[0], path.points.front()[1], kHarryZ};
        // Let the start delays run out as if Harry had been standing at the door.
        for (float t = 0; t < 8.0F; t += kFrame) (void)field.Advance(kFrame, {{-100000, -100000, kHarryZ}});
        std::map<std::int32_t, float> next_cast;
        const auto cast = [&](const Vec3& at) {
            if (!burn) return;
            for (const auto root : burned_) {
                const auto* p = field.Find(root);
                const float distance = std::hypot(p->location[0] - at[0], p->location[1] - at[1]);
                if (distance > kCastRange || result.seconds < next_cast[root]) continue;
                bool awake = true;
                for (const auto head : field.LinkedHeads(root)) {
                    const auto phase = field.Find(head)->phase;
                    awake &= !tentacula::Stunned(phase) && !tentacula::Wilting(phase);
                }
                if (!awake) continue;
                tentacula::Report report;
                if (field.Incendio(root, report)) { ++result.casts; next_cast[root] = result.seconds + kRecast; }
            }
        };
        float recovery = 0;
        for (std::size_t i = 1; i < path.points.size(); ++i) {
            const auto& a = path.points[i - 1];
            const auto& b = path.points[i];
            const float length = std::hypot(b[0] - a[0], b[1] - a[1]);
            const auto frames = static_cast<unsigned>(std::ceil(length / (kWalkSpeed * kFrame)));
            for (unsigned f = 1; f <= frames; ++f) {
                const float u = static_cast<float>(f) / static_cast<float>(frames);
                harry.location = {a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, kHarryZ};
                harry.hittable = recovery <= 0;
                cast(harry.location);
                const auto report = field.Advance(kFrame, harry);
                recovery -= kFrame;
                result.seconds += kFrame;
                if (report.damage > 0) {
                    ++result.hits;
                    recovery = kHitRecovery;
                    for (const auto h : report.hitters) result.hitters.insert(h);
                }
            }
        }
        return result;
    }
    std::string Names(const std::set<std::int32_t>& actors) const {
        std::string text;
        for (const auto a : actors) text += (text.empty() ? "" : ", ") + names_.at(a);
        return text.empty() ? "none" : text;
    }
    Outcome Walk(const std::string& key) {
        Outcome out;
        const auto paths = Paths();
        const auto found = std::ranges::find(paths, key, &RoomPath::key);
        if (found == paths.end()) { out.problem = "no hazard path '" + key + "'"; return out; }
        const auto control = Simulate(*found, false);
        const auto burned = Simulate(*found, true);
        out.log.push_back(found->what + ": walk " + Seconds(burned.seconds) + " at " + std::to_string(static_cast<int>(kWalkSpeed)) +
                          " uu/s; without Incendio " + std::to_string(control.hits) + " hits (" + Names(control.hitters) +
                          "), with the route's VT1s burned on approach (" + std::to_string(static_cast<int>(kCastRange)) + " uu, " +
                          std::to_string(burned.casts) + " Incendio casts) " + std::to_string(burned.hits) + " hits (" + Names(burned.hitters) + ")");
        if (burned.hits > 0) {
            out.problem = found->what + ": " + std::to_string(burned.hits) + " tentacula hits remain (" + Names(burned.hitters) + ")";
            return out;
        }
        out.ok = true;
        out.effects = " walk " + key + " unharmed";
        out.keys.push_back("runtime:path:" + key);
        return out;
    }

    tentacula::Field plants_;
    spiky::Field bushes_;
    std::map<std::int32_t, std::string> names_;
    std::map<std::string, std::int32_t> roots_, bush_by_name_;
    std::set<std::int32_t> burned_;
};

Step Touch(std::string target, std::string why) { return {StepKind::touch, std::move(target), {}, 0, std::move(why)}; }
Step Cast(std::string target, std::string spell, std::string why) {
    return {StepKind::spell, std::move(target), std::move(spell), 0, std::move(why)};
}
Step Star(std::string target, std::string why) { return {StepKind::collect_star, std::move(target), {}, 0, std::move(why)}; }
}  // namespace

MapPlugin IncendioChallengeTwo() {
    MapPlugin p;
    p.map_id = inc_b::kMapId;
    p.name = "Lev2_Inc_B Incendio challenge two";
    p.runtime_controller = [] { return std::make_shared<IncBController>(); };
    p.route = {
        // Start / gnome yard.
        Cast("spelltrigger3", "spellflip", "north gnome switch: GNdis1, GNrobin opens GNdoor1 (glass Mover24/25)"),
        Cast("spelltrigger4", "spellflip", "south gnome switch: GNdis2, GNrobin opens GNdoor2 (metal bar Mover27)"),
        // Big VT room 1.
        Cast("venomoustent1", "spellincendio", "burn Sam (VT1): HandleIncendioSpell stuns its six linked large heads"),
        Touch("path:bigvt1", "walk to the switch past Sam while the heads are stunned (tentacula::Field)"),
        Cast("spelltrigger2", "spellflip", "Big VT switch: Bigvt1dis, firstdoorcut camera, ExitBgVTdoor (Mover18) opens"),
        // Hub and middle room.
        Star("star1", "hub star in front of the middle room"),
        Touch("trigger1", "enter the middle room: MIdroomenter toggles the glass doors Mover29/30 behind Harry"),
        Cast("spikybush4", "spellincendio", "burn the bush in the south switch lane"),
        Cast("spelltrigger0", "spellflip", "south middle switch: middis2, spikescene camera, Midrobin opens Midex2 (glass)"),
        Cast("spikybush1", "spellincendio", "burn the bush in the north switch lane"),
        Cast("spelltrigger1", "spellflip", "north middle switch: middis1, spikescene2 camera, Midrobin opens midexport (bar)"),
        // Giant VT room 2.
        Cast("venomoustent19", "spellincendio", "burn Maximillian"),
        Cast("venomoustent20", "spellincendio", "burn Edward"),
        Cast("venomoustent0", "spellincendio", "burn Tristan"),
        Touch("path:giantvt2", "cross Giant VT room 2 while the large heads are stunned"),
        Star("star0", "ledge star next to GoldChest0"),
        Cast("spelltrigger9", "spellflip", "ledge switch: BGVT2dis, blacklightcut camera, Bigvtexit doors (Mover40/41) open"),
        // Small VT room.
        Touch("path:smallvt", "cross the small VT room to the switch and the bar door"),
        Cast("spelltrigger10", "spellflip", "small VT switch: SMVTdis opens smvtport1 (Mover52)"),
        Star("star2", "star past smvtport1"),
        // Fountain room.
        Cast("spelltrigger5", "spellflip", "paddle 1 (once-only): FlipPaddle1, FountainCounter 1/4"),
        Cast("spelltrigger6", "spellflip", "paddle 2: FountainCounter 2/4"),
        Cast("spelltrigger7", "spellflip", "paddle 3: FountainCounter 3/4"),
        Cast("spelltrigger8", "spellflip", "paddle 4: FountainCounter 4/4, FountainPuzzleComplete opens Mover34/35"),
        // Sprout and the exit.
        Touch("trigger14", "enter the greenhouse: GreenhouseR9Door toggles the glass doors Mover36/37 behind Harry"),
        Touch("starstrigger0", "Sprout grades the stars: ALLSTARS / SOMESTARS / MINSTARS -> Trigger TriggerReportCard -> ChangeLevel"),
    };
    const auto gate = [&](std::initializer_list<const char*> targets, std::initializer_list<const char*> keys) {
        for (const auto* t : targets) for (const auto* k : keys) p.gates[t].push_back(k);
    };
    // The yard's west exit is a glass door then a bar door (both RoundRobin1 outputs).
    gate({"venomoustent1", "path:bigvt1", "spelltrigger2"}, {"mover:mover24", "mover:mover27"});
    gate({"spelltrigger2"}, {"runtime:path:bigvt1"});
    // ExitBgVTdoor (Mover18, y 6528) leads from Big VT room 1 into the hub.
    gate({"star1", "savepoint2", "spelltrigger11", "trigger1", "trigger3", "trigger4", "trigger5", "trigger6", "bronzechest13",
          "bronzechest14", "spikybush0", "spikybush1", "spikybush2", "spikybush3", "spikybush4", "spikybush5",
          "gridmover2", "gridmover3"}, {"mover:mover18"});
    // The bushes block the lanes to the two middle switches.
    gate({"spelltrigger0"}, {"mover:mover18", "runtime:bush:spikybush4"});
    gate({"spelltrigger1"}, {"mover:mover18", "runtime:bush:spikybush1"});
    // Midrobin: the glass doors (Midex2, Mover31/32) and the bar (midexport, Mover7) at x -1952.
    gate({"trigger2", "trigger25", "trigger7", "trigger8", "venomoustent19", "venomoustent20", "venomoustent0", "path:giantvt2",
          "star0", "goldchest0", "trigger18", "trigger19", "spelltrigger9"}, {"mover:mover31", "mover:mover7"});
    gate({"spelltrigger9"}, {"runtime:path:giantvt2"});
    // Bigvtexit (Mover40/41, y 4256) opens the small VT room.
    gate({"path:smallvt", "savepoint0", "woodchest0", "bronzechest1", "bronzechest0", "trigger9", "trigger10", "trigger11",
          "trigger13", "spelltrigger10"}, {"mover:mover40"});
    gate({"spelltrigger10"}, {"runtime:path:smallvt"});
    // smvtport1 (Mover52, x -3712) leads to Star2, MU3/MU4 and the fountain room.
    gate({"star2", "trigger26", "trigger27", "spelltrigger5", "spelltrigger6", "spelltrigger7", "spelltrigger8"}, {"mover:mover52"});
    // FountainPuzzleComplete (Mover34/35, x -4752) leads to Sprout's greenhouse. GreenhouseR9Door
    // (Mover36/37, y 2848) is not a gate: Trigger14 (r 80 at y 2704) lies 144 uu inside the
    // doorway, so Harry is already through it when the trigger toggles the doors (the same
    // close-behind pattern as MIdroomenter: Trigger1 at x -1400 is inside Mover29/30 at x -1056).
    gate({"trigger14", "starstrigger0", "cutscene9", "cutscene10", "cutscene53", "triggerreportcard0"}, {"mover:mover34"});
    p.notes = {
        "Room order and doors follow the mover/switch coordinates; gates are not BSP-verified.",
        "VT rooms: a gate opens when tentacula::Field shows Harry walking the room path at 200 uu/s takes no hit after the "
        "route's Incendio casts (the same walk without them is reported). Retail Harry could tank the 5-damage bites, so these "
        "gates encode the designed Incendio use, not a hard wall.",
        "Middle room: a switch opens when spiky::Field shows the bush in its lane withered (SpikyBushNoThorns stops blocking).",
        "Star carry-over (Inc_A 5 + Inc_B 3 = 8) is graded by MapEventGraph::SetCarriedStars.",
        "TriggerReportCard0 is touchable in retail (no bCollideActors=False) and sits in Sprout's "
        "greenhouse behind the same Mover34 gate as StarsTrigger0, so retail lets Harry skip the grading. HPVR row 7 "
        "sets kMapReportCardTriggerOnly: the node fires only from the outro's Trigger line.",
        "TriggerReportCard0 -> ChangeLevel -> TriggerChangeLevel1 run through MapEventGraph's relay and change_level "
        "nodes.",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
