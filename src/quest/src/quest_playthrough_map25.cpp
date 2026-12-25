// Playthrough plug-in for campaign map 25, Lev5_Snare ("Devil's Snare").
//
// The room is not event-graph content: the 5 Hog2.DevilsSnareNew tentacles,
// the 2 Hog2.SausageRollKidOnAStick kids (Ron, Hermione), the Event-less
// BossEncounterTrigger, TriggerChangeActorProps and the MoveBlockAlls pen
// movers run in the map controller hpvr::quest::snare::SnareRoom
// (quest_snare_room.h). This plug-in runs that controller inside the
// simulator, wired as in the Quest runtime:
//   - effect reducer: every graph actor_trigger / mover_trigger goes to
//     SnareRoom::TriggerActor first (MapRuntime::OnEffect);
//   - projectile impact: a spell on a room actor goes to SnareRoom::ApplySpell
//     before MapEventGraph::Spell, and a consumed hit never reaches the graph
//     (MapRuntime::OnSpell). The spell lands only on a targetable head within
//     the encounter's trace range (512 uu, 1024 with bExtendedTargetting);
//   - challenge tick: SnareRoom::Advance, its TriggerEvent effects dispatched
//     into the graph (EndCutScene -> Dispatcher0 -> +0.5 s EndCutScene2).
// So the exit is proven by the real controller, not by hand-written broadcasts.
//
// Retail critical path: CutScene0 (bLevelLoadStarts) -> Trigger fallingMover, StartMusic,
// DevilsSnareNew (5 snares grow), SnareEncounter (encounter, extended targeting),
// TriggerChangeActorProps (the front pen wall closes) -> 5 Incendio hits on each kid's head ->
// the kid AnimEnd at Idle6 fires Event EndCutScene -> Dispatcher0 -> EndCutScene2 -> CutScene2:
// Trigger MoveBlockAlls, EndMusic, DevilsSnareNew (freeze), FadeOut, ChangeLevel Lev5_FlyKeys. No
// pickups, stars or house points.
#include "hpvr/quest_playthrough_sim.h"
#include "hpvr/quest_playthrough_bank.h"
#include "hpvr/quest_snare_room.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace hpvr::quest::playthrough {
namespace {
namespace cr = ::hpvr::quest::creature_sys;
namespace sn = ::hpvr::quest::snare;

constexpr float kTick = 1.0F / 90.0F;          // controller sub-step (the owned test runs 90 Hz too)
constexpr float kCastInterval = 1.0F;          // fight bot: one Incendio a second
constexpr float kFightLimit = 300.0F;          // give up after 5 minutes of fighting
constexpr float kHarryHalfHeight = 42.0F;      // baseHarry CollisionHeight

std::string FoldText(std::string text) {
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return text;
}

cr::Spell SpellFromClass(std::string_view spell) {
    if (spell == "spellincendio") return cr::Spell::Incendio;
    if (spell == "spellflip") return cr::Spell::Flipendo;
    if (spell == "spellaloho") return cr::Spell::Alohomora;
    if (spell == "spelllev") return cr::Spell::WingardiumLeviosa;
    if (spell == "spelllumas") return cr::Spell::Lumos;
    return cr::Spell::None;
}

std::string Format(const char* format, double a, double b = 0, double c = 0) {
    char text[200];
    std::snprintf(text, sizeof text, format, a, b, c);
    return text;
}

class SnareRuntime final : public MapRuntime {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, std::string* error) {
        if (!sn::LoadSnareRoomCensus(census, census_, error)) return false;
        if (census_.kids.size() != 2 || census_.snares.empty()) {
            if (error) *error = "Lev5_Snare census: expected 2 kids and the snares";
            return false;
        }
        if (!room_.Load(census_, sn::kSnareMapId)) {
            if (error) *error = "SnareRoom::Load rejected the census";
            return false;
        }
        context_.harry = PenSpot(census, census_);
        context_.harry[2] += kHarryHalfHeight;
        return true;
    }

    // The scene banks SnareRoom::Serialize in CHALLENGE_WORLD.
    [[nodiscard]] std::optional<std::string> SaveState() const override {
        return (bank::Writer("SNARESIM1") << room_.Serialize() << context_.harry << triggers_ << damage_ << casts_).str();
    }
    bool RestoreState(std::string_view state) override {
        std::string saved;
        cr::Vec3 harry{};
        std::map<std::int32_t, unsigned> triggers;
        float damage = 0;
        unsigned casts = 0;
        bank::Reader in(state, "SNARESIM1");
        in >> saved >> harry >> triggers >> damage >> casts;
        auto room = room_;
        if (!in.done() || !room.Restore(saved)) return false;
        room_ = std::move(room);
        context_.harry = harry;
        triggers_ = std::move(triggers);
        damage_ = damage;
        casts_ = casts;
        return true;
    }

    std::vector<std::string> OnEffect(const MapEventEffect& effect) override {
        if (effect.kind == MapEventKind::actor_trigger || effect.kind == MapEventKind::mover_trigger) {
            if (room_.Owns(effect.actor_reference)) {
                (void)room_.TriggerActor(effect.actor_reference, context_);
                ++triggers_[effect.actor_reference];
            }
        }
        std::vector<std::string> out;
        Drain(out);
        return out;
    }

    bool OnSpell(std::int32_t reference, std::string_view spell, std::vector<std::string>& dispatch,
                 std::string& summary, std::string& problem) override {
        if (!room_.Owns(reference)) return false;
        const auto targets = room_.SpellTargets();
        const auto found = std::ranges::find_if(targets, [&](const auto& t) { return t.actor == reference; });
        if (found == targets.end()) {
            problem = "#" + std::to_string(reference) + " has no spell target (kid head destroyed or not a target)";
            return false;
        }
        if (!found->targetable) {
            problem = "#" + std::to_string(reference) + " is not targetable yet (snare head below AnimFrame 0.25)";
            return false;
        }
        const float range = room_.encounter().target_range;
        const float distance = cr::Distance(found->position, context_.harry);
        if (distance > range) {
            problem = Format("target is %.0f uu from Harry, beyond the %.0f uu trace", distance, range);
            return false;
        }
        const auto before = Fingerprint(reference);
        if (!room_.ApplySpell(reference, SpellFromClass(spell), context_)) return false;
        ++casts_;
        if (Fingerprint(reference) == before) {
            // Consumed but inert (Flipendo on a kid, Incendio on a receding or frozen snare).
            (void)room_.DrainEffects();
            problem = std::string(spell) + " has no effect on #" + std::to_string(reference);
            return true;
        }
        Drain(dispatch);
        summary = Format("(%.0f uu)", distance);
        if (const auto* kid = Kid(reference)) summary += " stage " + std::to_string(kid->stage);
        return true;
    }

    void Advance(float seconds, std::vector<std::string>& dispatch) override {
        for (float t = 0; t < seconds; t += kTick) {
            room_.Advance(std::min(kTick, seconds - t), context_);
            Drain(dispatch);
        }
    }

    bool Drive(std::string_view action, std::vector<std::string>& dispatch, std::string& summary,
               std::string& problem) override {
        if (action == "fight") return Fight(dispatch, summary, problem);
        problem = "unknown snare action " + std::string(action);
        return false;
    }

    [[nodiscard]] std::unique_ptr<MapRuntime> Clone() const override { return std::make_unique<SnareRuntime>(*this); }

    [[nodiscard]] SnareRunStatus Status() const {
        SnareRunStatus st;
        st.encounter_active = room_.encounter().active;
        st.target_range = room_.encounter().target_range;
        st.face_yaw = room_.encounter().face_yaw;
        st.pen_closed = room_.PenClosed();
        st.complete = room_.complete();
        st.damage = damage_;
        st.casts = casts_;
        st.snares_idle = std::ranges::all_of(room_.snares().snares(), [](const auto& x) { return x.state == cr::SnareNewState::Idle; });
        for (const auto& k : room_.kids().kids()) { st.kid_stages.push_back(k.stage); st.kid_actors.push_back(k.config.actor); }
        for (const auto& x : room_.snares().snares()) {
            const auto it = triggers_.find(x.config.actor);
            st.snare_triggers.push_back(it == triggers_.end() ? 0U : it->second);
        }
        return st;
    }

private:
    // Harry in the pen casts Incendio once a second at the first targetable
    // head within range: a growing snare first (it is about to hit him), then
    // the kids. Ends when the controller fires the kids' Event.
    bool Fight(std::vector<std::string>& dispatch, std::string& summary, std::string& problem) {
        if (!room_.encounter().active) {
            problem = "the encounter never started (CutScene0 'Trigger SnareEncounter' did not reach the room)";
            return false;
        }
        if (!room_.PenClosed()) {
            problem = "the pen is open (CutScene0 'Trigger TriggerChangeActorProps' did not close BlockPlayer0)";
            return false;
        }
        const float damage_before = damage_;
        const unsigned casts_before = casts_;
        float seconds = 0, next_cast = 0;
        bool won = false;
        while (seconds < kFightLimit && !won) {
            if (seconds >= next_cast) {
                next_cast += kCastInterval;
                for (const auto& t : room_.SpellTargets()) {
                    if (!t.targetable || cr::Distance(t.position, context_.harry) > room_.encounter().target_range) continue;
                    (void)room_.ApplySpell(t.actor, cr::Spell::Incendio, context_);
                    ++casts_;
                    break;
                }
            }
            room_.Advance(kTick, context_);
            seconds += kTick;
            const auto before = dispatch.size();
            Drain(dispatch);
            for (auto i = before; i < dispatch.size(); ++i) won = won || dispatch[i] == KidEvent();
        }
        if (!won) {
            problem = Format("the kids were not freed in %.0f s (%.0f casts)", seconds, casts_ - casts_before);
            for (const auto& k : room_.kids().kids())
                problem += " kid#" + std::to_string(k.config.actor) + " stage " + std::to_string(k.stage) +
                           Format(" at (%.0f,%.0f,%.0f)", k.config.position[0], k.config.position[1], k.config.position[2]);
            for (const auto& t : room_.SpellTargets())
                problem += Format(" | target #%.0f d=%.0f t=%.0f", t.actor, cr::Distance(t.position, context_.harry), t.targetable ? 1 : 0);
            problem += Format(" | harry (%.0f,%.0f,%.0f)", context_.harry[0], context_.harry[1], context_.harry[2]);
            for (const auto& x : room_.snares().snares())
                problem += Format(" | snare #%.0f state %.0f trig %.0f", x.config.actor, static_cast<int>(x.state),
                                  triggers_.contains(x.config.actor) ? triggers_.at(x.config.actor) : 0);
            return false;
        }
        summary = Format("kids freed after %.1f s, %.0f Incendio casts, %.0f damage taken", seconds,
                         casts_ - casts_before, damage_ - damage_before);
        return true;
    }

    void Drain(std::vector<std::string>& dispatch) {
        for (const auto& e : room_.DrainEffects()) {
            if (e.kind == cr::EffectKind::DamageHarry) damage_ += e.amount;
            if (e.kind == cr::EffectKind::TriggerEvent && !e.name.empty()) dispatch.push_back(e.name);
        }
    }
    [[nodiscard]] const cr::SnareKid* Kid(std::int32_t actor) const {
        for (const auto& k : room_.kids().kids()) if (k.config.actor == actor) return &k;
        return nullptr;
    }
    // Kid stage or snare state of one room actor (what a spell hit changes).
    [[nodiscard]] int Fingerprint(std::int32_t actor) const {
        if (const auto* kid = Kid(actor)) return kid->stage;
        for (const auto& s : room_.snares().snares())
            if (s.config.actor == actor) return 100 + static_cast<int>(s.state);
        return -1;
    }
    [[nodiscard]] std::string KidEvent() const { return census_.kids.front().event; }

    // Where CutScene0 leaves Harry: the last `moveto` of the intro scene's cast
    // slot that holds the placed HarryPotter.Harry (CutDest5 on owned data).
    static cr::Vec3 PenSpot(const wand::Hp1ActorVisualCensus& census, const sn::SnareRoomCensus& room) {
        cr::Vec3 spot{};
        for (const auto& b : room.blockers) { spot[0] += b.position[0]; spot[1] += b.position[1]; spot[2] += b.position[2]; }
        if (!room.blockers.empty()) for (auto& v : spot) v /= static_cast<float>(room.blockers.size());
        for (const auto& scene : census.actors) {
            if (FoldText(scene.qualified_class_name) != "hpbase.cutscene" || FoldText(scene.object_name) != room.intro_cutscene) continue;
            int slot = -1;
            for (const auto& p : scene.serialized_properties)
                if (FoldText(p.name) == "cast" && p.object_reference_serialized && p.object_reference == room.player_actor)
                    slot = p.array_index < 0 ? 0 : static_cast<int>(p.array_index);
            if (slot < 0 || slot > 9) break;
            const auto script = "cast" + std::to_string(slot) + "script";
            std::string mark;
            int best = -1;
            for (const auto& p : scene.serialized_properties) {
                if (FoldText(p.name) != script || !p.text_value_serialized || p.array_index < best) continue;
                const auto line = FoldText(p.text_value);
                if (line.starts_with("moveto ")) { mark = line.substr(7); best = static_cast<int>(p.array_index); }
            }
            while (!mark.empty() && (mark.back() == ' ' || mark.back() == '\t' || mark.back() == '\r')) mark.pop_back();
            // Cutscene lines name a Locs entry ("HarryDest1"): the entry's text is the
            // name and its object the CutDest actor (CutDest5 on owned data).
            std::int32_t loc_ref = 0;
            for (const auto& p : scene.serialized_properties)
                if (FoldText(p.name) == "locs" && p.text_value_serialized && p.object_reference_serialized &&
                    FoldText(p.text_value) == mark)
                    loc_ref = p.object_reference;
            for (const auto& a : census.actors)
                if (loc_ref != 0 && a.actor_reference == loc_ref)
                    spot = {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z};
        }
        return spot;
    }

    sn::SnareRoomCensus census_;
    sn::SnareRoom room_;
    cr::Context context_;
    std::map<std::int32_t, unsigned> triggers_;
    float damage_ = 0;
    unsigned casts_ = 0;
};

}  // namespace

std::optional<SnareRunStatus> SnareStatus(const Session& session) {
    const auto* runtime = dynamic_cast<const SnareRuntime*>(session.runtime());
    if (!runtime) return std::nullopt;
    return runtime->Status();
}

namespace {
Step Drive(std::string action, std::string why) { return {StepKind::drive, std::move(action), {}, 0, std::move(why)}; }
}  // namespace

MapPlugin SnarePlugin() {
    MapPlugin p;
    p.map_id = sn::kSnareMapId;
    p.name = "Lev5_Snare Devil's Snare room";
    p.runtime = [](const wand::Hp1ActorVisualCensus& census, std::string* error) -> std::unique_ptr<MapRuntime> {
        auto runtime = std::make_unique<SnareRuntime>();
        if (!runtime->Load(census, error)) return nullptr;
        return runtime;
    };
    // CutScene0 (bLevelLoadStarts) already dropped Harry into the pen, started
    // the snares and the encounter and closed the front wall.
    p.route = {
        Drive("fight", "in the pen, Incendio the growing snare heads that reach for Harry and 5 times each kid's head "
                       "(Ron, Hermione) until both reach Idle6 and fire EndCutScene"),
    };
    // The fight needs CutScene0's encounter and pen. CutScene2 is trigger-started
    // only (EndCutScene2 from Dispatcher0); gating it keeps the explorer honest.
    p.gates = {{"fight", {"scene:cutscene0", "tag:snareencounter", "tag:triggerchangeactorprops"}},
               {"cutscene2", {"tag:endcutscene"}}};
    p.notes = {
        "The room runs in the real map controller (snare::SnareRoom) with Harry standing at the CutScene0 pen spot "
        "(the last moveto of the placed Harry's cast track); geometry and line of sight are not simulated.",
        "The controller uses its fallback snare rig and the retail default clip lengths (grow/retract 13 s, kid "
        "idle1-5 3 s, idle6 0.17 s, measured on the owned HPModels.u) here, since the simulator reads only the map "
        "census; the owned rig and clips are checked in hpvr_quest_snare_room_tests.",
        "Snare damage is counted, not applied: Harry's health, death and restart are generic runtime.",
        "Lev5_Snare has no pickups, stars, counters, SpellTriggers or house points; the kids are the only win targets "
        "(DevilsSnareNew.CheckForGameWin is commented out in retail).",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
