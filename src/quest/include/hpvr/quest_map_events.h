#pragma once

#include "hpvr/hp1_gesture.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest {

enum class MapEventKind : std::uint8_t {
    mover_trigger, cutscene_start, sound, music, actor_trigger, actor_spell,
    checkpoint, star_collected,
    level_travel,  // TriggerChangeLevel: asset_path holds the normalised NewMapName stem.
    // TriggerGotoStoryBook with interludes enabled.
    // asset_path holds StoryBookIdx; TriggerToSendWhenDone waits for CompleteStoryBook.
    story_book,
    stars_award,   // StarsTrigger touched: award StarsTriggerPoints once.
    warning        // HPBase.WarnTrigger triggered by an event: show its pickup.int popup.
};

struct MapEventEffect {
    MapEventKind kind{};
    std::int32_t actor_reference{};
    std::string tag;
    std::string asset_path;
    bool enabled{true};
};

enum class MapEventNodeKind : std::uint8_t {
    trigger, spell_trigger, dispatcher, counter, round_robin, mover, cutscene,
    sound, music, actor, checkpoint, star, stars_trigger,
    // Engine.ParticleTrigger (Dispatcher that toggles ParticleFX
    // by Tag instead of triggering events) and placed ParticleFX emitters.
    particle_trigger, particle,
    change_level  // HPBase.TriggerChangeLevel (touch or trigger).
};

struct MapEventNode {
    std::int32_t actor_reference{};
    MapEventNodeKind kind{};
    std::string class_name, object_name, tag, event, state, asset_path;
    std::vector<std::pair<std::string, float>> outputs;
    std::string low_stars_event, average_stars_event, all_stars_event;
    std::int32_t average_stars{6}, all_stars{8};
    std::uint32_t counter_initial{2}, remaining{2}, round_index{};
    bool initial_active{true}, active{true}, consumed{}, signaled{}, awaiting_signal{}, once{},
        touch_enabled{}, trigger_enabled{true}, silence{};
    // Particle nodes keep bEmit in `active` and a bHidden toggle
    // in `parity`; TriggerLight nodes record `triggered` and the toggle parity,
    // so emitters and light ramps can be rebuilt from a restored save.
    bool particle_instant{}, initial_hidden{}, triggered{}, parity{};
    // RoundRobin.bLoop (default false).
    bool loop{};
    float retrigger_delay{};
    double ready_at{};
};

// HPBase.StarsTrigger.Touch: baseHarry.addhousepoints(20)
// at winnerStarCount, (10) at avgStarCount, else (5); total = carried + collected.
constexpr unsigned StarsTriggerPoints(const MapEventNode& node, std::uint32_t total) {
    return total >= static_cast<std::uint32_t>(node.all_stars) ? 20U :
        total >= static_cast<std::uint32_t>(node.average_stars) ? 10U : 5U;
}

// Developer trace of the reducer (desk bench). Null, so silent and free, unless a developer build
// installs a sink. `node` is null for a bare tag (DISPATCH, NO_RECEIVER).
struct MapEventTraceStep {
    const char* op;      // TOUCH, SPELL, TRIGGER, SIGNAL, DISPATCH, QUEUE, EFFECT
    const char* result;  // FIRED or the reason nothing happened; the effect kind for EFFECT
    const MapEventNode* node;
    std::string tag;
};
using MapEventTraceSink = void (*)(const MapEventTraceStep&);
inline MapEventTraceSink map_event_trace_sink = nullptr;

// Bounded reducer for authored level events. Geometry, animation, audio and
// actor AI stay in their existing systems; this class never moves an actor.
class MapEventGraph {
public:
    // retail_dispatcher_delays: Engine.Dispatcher sleeps OutDelays[i] only for
    // a non-empty OutEvents[i]. Maps 0-5 keep the legacy sum over every slot
    // (Lev_Tut1/Tut1b/Tut3 author delays on empty slots).
    bool Load(const wand::Hp1ActorVisualCensus& census, bool retail_dispatcher_delays = false);
    bool Dispatch(std::string_view tag);
    bool Touch(std::int32_t actor_reference);
    bool Spell(std::int32_t actor_reference);
    // Call only when the actor's physical action completes (e.g. mover arrival
    // or defeated gnome), not as soon as an animation or spell starts.
    bool Signal(std::int32_t actor_reference);
    bool CollectStar(std::int32_t actor_reference);
    // --- story-book interludes ---
    // Off (the default): TriggerGotoStoryBook relays TriggerToSendWhenDone at
    // once. On: it emits story_book and holds the relay until the book closes.
    void SetStoryBookInterludes(bool enabled) { story_book_interludes_ = enabled; }
    [[nodiscard]] bool story_book_interludes() const { return story_book_interludes_; }
    // Sends the held TriggerToSendWhenDone. Book 16 (FEBook.EndGame) drops it, as in retail.
    bool CompleteStoryBook(std::int32_t actor_reference);
    bool Advance(float seconds);
    [[nodiscard]] std::vector<MapEventEffect> DrainEffects();
    [[nodiscard]] const MapEventNode* Find(std::int32_t reference) const;
    [[nodiscard]] const std::vector<MapEventNode>& nodes() const { return nodes_; }
    [[nodiscard]] std::uint32_t star_count() const { return stars_; }
    // baseHarry.numStars carried in from earlier maps. StarsTrigger compares
    // carried + collected; saves keep only this map's stars.
    void SetCarriedStars(std::uint32_t stars) { carried_stars_ = std::min<std::uint32_t>(stars, 1024); }
    [[nodiscard]] std::uint32_t carried_stars() const { return carried_stars_; }
    // Load-time policy: nodes of `class_name` (lower case, e.g.
    // "hpmenu.triggerreportcard") stop reacting to touch; triggering them by
    // tag is unchanged. Not saved state: apply after every Load. Returns the count.
    std::size_t DisableTouchForClass(std::string_view class_name) {
        std::size_t changed = 0;
        for (auto& node : nodes_)
            if (node.class_name == class_name && node.touch_enabled) { node.touch_enabled = false; ++changed; }
        return changed;
    }
    [[nodiscard]] bool healthy() const { return healthy_; }
    [[nodiscard]] std::string Serialize() const;
    // Transactional: invalid, oversized or another map's state changes nothing.
    bool Restore(std::string_view state);

private:
    struct Pending {
        double due{};
        std::uint64_t order{};
        std::string tag;
    };
    bool Queue(std::string_view tag, double due);
    bool Pump();
    bool Activate(std::size_t index, bool touch, bool spell=false);
    bool Emit(MapEventKind kind, const MapEventNode& node, bool enabled = true);
    std::vector<MapEventNode> nodes_;
    std::map<std::int32_t, std::size_t> by_reference_;
    std::map<std::string, std::vector<std::size_t>, std::less<>> by_tag_;
    std::vector<Pending> pending_;
    std::vector<MapEventEffect> effects_;
    std::uint64_t fingerprint_{}, order_{};
    std::uint64_t legacy_fingerprint_{};
    // Saves made before the particle/flash receivers existed.
    std::uint64_t pre_particle_fingerprint_{};
    std::uint64_t release_014_fingerprint_{};
    double clock_{};
    std::uint32_t stars_{}, carried_stars_{};
    bool healthy_{true};
    bool story_book_interludes_{};
};

// The single StarsTrigger house-point path (maps 7 and 15 alike):
// only the stars_award effect pays, once per StarsTrigger.Touch. The ALLSTARS /
// SOMESTARS / MINSTARS cutscene it queues never awards on its own.
[[nodiscard]] inline unsigned StarsAwardHousePoints(const MapEventGraph& graph, const MapEventEffect& effect) {
    if (effect.kind != MapEventKind::stars_award) return 0;
    const auto* node = graph.Find(effect.actor_reference);
    return node && node->kind == MapEventNodeKind::stars_trigger ? StarsTriggerPoints(*node, graph.star_count() + graph.carried_stars()) : 0;
}

// Per-map touch policy on a loaded graph. `report_card_trigger_only`
// is ReportCardIsTriggerOnly(map_id) (row 7, Lev2_Inc_B): its TriggerReportCard0 then
// fires only from the Sprout cutscene's `Trigger TriggerReportCard`, never on touch.
inline std::size_t ApplyMapTouchPolicy(MapEventGraph& graph, bool report_card_trigger_only) {
    return report_card_trigger_only ? graph.DisableTouchForClass("hpmenu.triggerreportcard") : 0;
}

}  // namespace hpvr::quest
