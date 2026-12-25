#pragma once

// Shared vocabulary for the map 6-12 creature controllers (Doxie, fire crab, gnome hide phase,
// Spiky Bush, Devil's Snare, Venomous Tentacula, hazard volumes). Everything here is portable and
// render-free.
//
// Frame: ORIGINAL Unreal units and axes (X forward, Y right, Z up), exactly as
// the owned map serializes them. The authored ranges (200 uu spike volley,
// 128 uu doxie swoop, 400 uu crab range...) then stay literal. The Android
// scene converts Harry's position into this frame once per tick and converts
// creature poses back.
//
// Behaviour is an independent re-implementation; no original script text is shipped.

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::creature_sys {

using Vec3 = std::array<float, 3>;

inline constexpr float kTau = 6.283185307179586F;
inline constexpr float kRotationUnitsToRadians = kTau / 65536.0F;

// Engine.Actor.ESpellType ordinals, as serialized in eVulnerableToSpell.
enum class Spell : std::uint8_t {
    None = 0, Alohomora = 1, Incendio = 2, LocomotorWibbly = 3, Lumos = 4, Nox = 5,
    PetrificusTotalus = 6, WingardiumLeviosa = 7, Verdimillious = 8, Vermillious = 9,
    Flintifores = 10, Reparo = 11, MucorAdNauseum = 12, Flipendo = 13, Ectomatic = 14,
    Avifores = 15, FireCracker = 16, Transfiguration = 17, WingSustain = 18,
};

// Spell-class names used by the existing spellTrigger zones ("spellflip"...).
inline std::string_view SpellClassName(Spell spell) {
    switch (spell) {
        case Spell::Alohomora: return "spellaloho";
        case Spell::Incendio: return "spellincendio";
        case Spell::WingardiumLeviosa: return "spelllev";
        case Spell::Flipendo: return "spellflip";
        default: return "";
    }
}
inline Spell SpellFromVulnerability(std::uint8_t value) {
    return value <= 18 ? static_cast<Spell>(value) : Spell::None;
}

inline Vec3 Plus(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
inline Vec3 Scale(const Vec3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
inline float Length(const Vec3& a) { return std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]); }
inline float Length2d(const Vec3& a) { return std::hypot(a[0], a[1]); }
inline float Distance(const Vec3& a, const Vec3& b) { return Length(Sub(a, b)); }
inline bool Finite(const Vec3& a) {
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]);
}
inline Vec3 Normal(const Vec3& a) {
    const float l = Length(a);
    return l > 1e-6F ? Scale(a, 1.0F / l) : Vec3{};
}
inline float YawTowards(const Vec3& from, const Vec3& to) {
    const float dx = to[0] - from[0], dy = to[1] - from[1];
    return (std::abs(dx) + std::abs(dy)) > 1e-6F ? std::atan2(dy, dx) : 0.0F;
}
inline Vec3 YawPitchVector(float yaw, float pitch) {
    return {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
}
// Moves `from` toward `to` by at most `step`; returns true on arrival.
inline bool StepTowards(Vec3& from, const Vec3& to, float step) {
    const Vec3 d = Sub(to, from);
    const float l = Length(d);
    if (l <= step || l < 1e-4F) { from = to; return true; }
    from = Plus(from, Scale(d, step / l));
    return false;
}

// Vertical cylinders, as the Engine's default CT_AlignedCylinder.
inline bool CylindersTouch(const Vec3& a, float ra, float ha, const Vec3& b, float rb, float hb) {
    return Length2d(Sub(a, b)) <= ra + rb && std::abs(a[2] - b[2]) <= ha + hb;
}

// Small deterministic generator standing in for Rand()/FRand(), so tests and
// checkpoint replays see the same choices.
struct Rng {
    std::uint32_t state = 0x9e3779b9U;
    explicit Rng(std::uint32_t seed = 0x9e3779b9U) : state(seed ? seed : 0x9e3779b9U) {}
    std::uint32_t Next() {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        return state;
    }
    int Rand(int n) { return n <= 0 ? 0 : static_cast<int>(Next() % static_cast<std::uint32_t>(n)); }
    float FRand() { return static_cast<float>(Next() & 0xFFFFFFU) / 16777216.0F; }
};

// Clip durations come from the owned skeletal animation (Android side); the
// fallback keeps the state machines bounded when a clip is missing.
struct ClipTable {
    std::map<std::string, float, std::less<>> seconds;
    [[nodiscard]] float Get(std::string_view clip, float fallback = 1.0F, float rate = 1.0F) const {
        float value = fallback;
        if (const auto it = seconds.find(clip); it != seconds.end() && std::isfinite(it->second) && it->second > 0)
            value = it->second;
        if (!std::isfinite(rate) || rate <= 1e-4F) rate = 1.0F;
        return std::clamp(value / rate, 0.01F, 120.0F);
    }
};

// Per-tick inputs shared by every controller.
struct Context {
    Vec3 harry{};                    // Harry's collision centre, Unreal units
    float harry_radius = 15.0F;      // baseHarry class default CollisionRadius
    float harry_height = 42.0F;      // baseHarry class default CollisionHeight (half height)
    bool harry_visible = true;       // line of sight (caller-traced); CanSee/PlayerCanSeeMe
    bool cutscene = false;           // baseHUD.bCutSceneMode
    bool harry_hit_state = false;    // Harry is in his 'hit' state (damage immunity window)
    std::uint32_t harry_beans = 0;   // for the gnome bean steal
    Vec3 camera{};                   // for the Doxie's fly-to-camera exit
    // Optional world sweep for projectiles; returns true when the segment hits
    // level geometry. Null means "open air".
    const std::function<bool(const Vec3&, const Vec3&)>* world_blocked = nullptr;
    // Optional per-creature line of sight (eye position, actor). When null,
    // harry_visible answers for every creature.
    const std::function<bool(const Vec3&, std::int32_t)>* line_of_sight = nullptr;
    // World pickups (jelly beans) the gnome bean-steal phase may chase.
    std::vector<Vec3> beans;
};
inline bool SeesHarry(const Context& context, const Vec3& eye, std::int32_t actor) {
    if (context.line_of_sight && *context.line_of_sight) return (*context.line_of_sight)(eye, actor);
    return context.harry_visible;
}

enum class EffectKind : std::uint8_t {
    DamageHarry,      // amount = hit points, name = damage type
    KillHarry,        // immediate death (encounter timer, kill volumes)
    StopHarry,        // zero Harry's velocity/acceleration (bumps)
    Sound,            // name = package sound path, position = emitter
    TriggerEvent,     // name = event tag to dispatch through MapEventGraph
    Defeated,         // creature finished (counter/save bookkeeping)
    StealBeans,       // amount = beans removed from Harry and dropped
    SpawnBeans,       // amount = bean count, position = drop origin
    BossEncounter,    // amount 1 = start (Harry held, can cast), 0 = stop
    PitDeath,         // Harry.TakeDamage 'ZonePain'/'pit': hit_InstantPitDeath (hidden, frozen, dies)
};

// HarryPotter.Harry.TakeDamage sends these damage types to hit_InstantPitDeath.
[[nodiscard]] inline bool IsPitDamageType(std::string_view type) {
    const auto eq = [&](std::string_view w) {
        return type.size() == w.size() && std::equal(type.begin(), type.end(), w.begin(), [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == b;
        });
    };
    return eq("zonepain") || eq("pit");
}

struct Effect {
    EffectKind kind{};
    std::int32_t actor = 0;
    float amount = 0;
    std::string name;
    Vec3 position{};
    // PlaySound(snd, slot, Volume, , , Pitch) for Sound effects
    // (UE1 defaults 1.0 / 1.0). Other kinds ignore them.
    float volume = 1.0F, pitch = 1.0F;
    // UE1 ESoundSlot the PlaySound call names (0 None, 1 Misc, 2 Pain,
    // 3 Interact, 4 Ambient, 5 Talk, 6 Interface); -1 = classify by sound name
    // (effect_mix::RetailSoundSlot). Only the effect mixer reads it.
    std::int8_t slot = -1;
};

// Render/collision presentation for one controlled actor.
struct Pose {
    std::int32_t actor = 0;
    Vec3 position{};
    float yaw = 0;
    std::string clip;
    float clip_rate = 1.0F;
    bool loop = true;
    bool visible = true;
    bool collides = true;     // blocks/bumps Harry
    bool targetable = true;   // accepts spell projectiles (bProjTarget)
};

// Engine.PatrolPoint as baseChar's patrol state reads it.
struct PatrolPoint {
    std::int32_t actor = 0, next = 0;  // next = NextPatrol_ObjectName (0 = none)
    Vec3 position{};
    float pause = 0;                   // pausetime
    std::string patrol_clip, pause_clip, event_to_send;
};
// baseChar.FindClosestPatrolPoint: nearest point other than `last`/`current`.
inline std::int32_t ClosestPatrolPoint(const std::vector<PatrolPoint>& points, const Vec3& from,
                                       std::int32_t last, std::int32_t current) {
    std::int32_t best = 0;
    float best_distance = 0;
    for (const auto& p : points) {
        if (p.actor == last || p.actor == current) continue;
        const float d = Distance(p.position, from);
        if (!best || d < best_distance) { best = p.actor; best_distance = d; }
    }
    return best;
}
inline const PatrolPoint* FindPatrolPoint(const std::vector<PatrolPoint>& points, std::int32_t actor) {
    for (const auto& p : points) if (p.actor == actor) return &p;
    return nullptr;
}

inline void PushSound(std::vector<Effect>& out, std::int32_t actor, std::string_view sound, const Vec3& at) {
    out.push_back({EffectKind::Sound, actor, 0, std::string(sound), at});
}
// PlaySound with an explicit volume and pitch. Every retail
// call of this shape (DevilsSnareNew, SausageRollKidOnAStick RandRange lines)
// names SLOT_None, so the slot is recorded as such.
inline void PushSound(std::vector<Effect>& out, std::int32_t actor, std::string_view sound, const Vec3& at, float volume, float pitch) {
    out.push_back({EffectKind::Sound, actor, 0, std::string(sound), at, volume, pitch, 0});
}
// PlaySound(snd, slot) where the same sound is played on another slot
// elsewhere in the script (Tut1Gnome spoth: SLOT_Misc while watching, SLOT_Talk
// while chasing), so the name alone cannot classify it.
inline void PushSlotSound(std::vector<Effect>& out, std::int32_t actor, std::string_view sound, const Vec3& at, std::int8_t slot) {
    out.push_back({EffectKind::Sound, actor, 0, std::string(sound), at, 1.0F, 1.0F, slot});
}

}  // namespace hpvr::quest::creature_sys
