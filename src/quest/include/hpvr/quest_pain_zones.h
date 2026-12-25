#pragma once

// ZoneInfo bPainZone/DamagePerSec (13 zones at 200/s in Lev2_fire1; also
// Lumos, Dungeon, DungeonB, Troll, Sneak2 and Chess). The BSP zone lookup
// stays with the caller (A/quest_challenge_zones.h zones::Query::ZoneAt);
// this table only maps a zone index to its pain rate and turns a rate into
// whole health points with a fixed tick.
//
// Engine/Pawn.uc: FootZoneChange into a bPainZone sets PainTime = 0.01, so the
// first PainTimer fires right after entry; it then repeats every 1 s while the
// feet stay in a pain zone (leaving resets it). Each tick deals
// int(DamagePerSec * depth), depth = 0.4 (feet) + 0.4 (body) + 0.2 (head).
// With an empty ZoneInfo.DamageType the tick is 'ZonePain', and Harry.uc
// TakeDamage sends 'ZonePain' and 'pit' to hit_InstantPitDeath: an instant pit
// death, not a health drain. None of the 13 Lev2_fire1 pain zones sets one.

#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_fire1_census.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace hpvr::quest::pain {

inline constexpr std::size_t kMaximumZones = 64;

class Table {
public:
    // zone_actor_references: Hp1BspTopology::zone_actor_references.
    bool Load(const std::vector<std::int32_t>& zone_actor_references, const wand::Hp1ActorVisualCensus& census) {
        if (census.status != wand::Hp1ProfileStatus::ok || zone_actor_references.size() > kMaximumZones) return false;
        Table table;
        table.zone_count_ = zone_actor_references.size();
        for (std::size_t zone = 0; zone < zone_actor_references.size(); ++zone) {
            const auto reference = zone_actor_references[zone];
            const auto actor = std::ranges::find(census.actors, reference, &wand::Hp1ActorVisual::actor_reference);
            if (actor == census.actors.end()) continue;
            if (!fire1::census::Boolean(*actor, "bPainZone", false)) continue;
            // ZoneInfo default DamagePerSec is 0 in Engine; a pain zone with no
            // rate hurts nothing.
            // Engine.ZoneInfo declares DamagePerSec as an int; Number converts.
            table.rate_[zone] = fire1::census::Number(*actor, "DamagePerSec", 0.0F, 0.0F, 100000.0F);
            table.kill_[zone] = fire1::census::Boolean(*actor, "bKillZone", false);
            const auto type = fire1::census::Text(*actor, "DamageType");
            table.pit_[zone] = type.empty() || type == "zonepain" || type == "pit";
        }
        *this = table;
        return true;
    }
    [[nodiscard]] float DamagePerSecond(std::optional<std::uint8_t> zone) const {
        return zone && *zone < zone_count_ ? rate_[*zone] : 0.0F;
    }
    [[nodiscard]] bool IsPain(std::optional<std::uint8_t> zone) const { return DamagePerSecond(zone) > 0; }
    // Fire2 ZoneInfo1/2 and Chess ZoneInfo1 are pain and kill zones together.
    [[nodiscard]] bool IsKill(std::optional<std::uint8_t> zone) const { return zone && *zone < zone_count_ && kill_[*zone]; }
    // A tick in this zone is Harry's instant pit death (DamageType '' -> 'ZonePain', or 'pit').
    [[nodiscard]] bool IsPit(std::optional<std::uint8_t> zone) const { return IsPain(zone) && pit_[*zone]; }
    [[nodiscard]] std::size_t pain_count() const {
        return static_cast<std::size_t>(std::ranges::count_if(rate_, [](float r) { return r > 0; }));
    }
    [[nodiscard]] std::size_t zone_count() const { return zone_count_; }

private:
    std::array<float, kMaximumZones> rate_{};
    std::array<bool, kMaximumZones> kill_{};
    std::array<bool, kMaximumZones> pit_{};
    std::size_t zone_count_{};
};

// PainTimer immersion depth from which parts of the pawn are in pain zones.
// Pawn.uc only ticks while the feet are in one; the result is 0 otherwise.
[[nodiscard]] inline float Depth(bool feet, bool body, bool head) {
    return feet ? 0.4F + (body ? 0.4F : 0.0F) + (head ? 0.2F : 0.0F) : 0.0F;
}

struct Tick {
    std::uint32_t damage{};  // sum of int(rate * depth) over the ticks
    std::uint32_t ticks{};   // PainTimer calls this step
};

// One per pawn (Harry). Leaving the zone resets the tick clock.
class Exposure {
public:
    explicit Exposure(float interval = 1.0F) : interval_(interval > 0 && std::isfinite(interval) ? interval : 1.0F) {}
    // rate: the foot zone's DamagePerSec (0 when the feet are out of pain).
    Tick Step(float rate, float seconds, float depth = 0.4F) {
        if (!(rate > 0) || !std::isfinite(seconds) || seconds <= 0) { Reset(); return {}; }
        if (!inside_) {
            // FootZoneChange: PainTime = 0.01.
            inside_ = true;
            elapsed_ = std::max(0.0F, interval_ - kEntryDelay);
        }
        depth = std::isfinite(depth) ? std::clamp(depth, 0.4F, 1.0F) : 0.4F;
        elapsed_ += std::min(seconds, 10.0F);
        Tick tick;
        while (elapsed_ >= interval_) {
            elapsed_ -= interval_;
            ++tick.ticks;
            tick.damage += static_cast<std::uint32_t>(std::min(rate * depth, 1000000.0F));
        }
        return tick;
    }
    void Reset() { elapsed_ = 0; inside_ = false; }
    [[nodiscard]] bool inside() const { return inside_; }
    // Save form: -1 when outside, else the time since the last tick.
    [[nodiscard]] float elapsed() const { return inside_ ? elapsed_ : -1.0F; }
    void set_elapsed(float value) {
        inside_ = std::isfinite(value) && value >= 0;
        elapsed_ = inside_ ? std::min(value, interval_) : 0.0F;
    }

private:
    static constexpr float kEntryDelay = 0.01F;
    float interval_;
    float elapsed_{};
    bool inside_{};
};

}  // namespace hpvr::quest::pain
