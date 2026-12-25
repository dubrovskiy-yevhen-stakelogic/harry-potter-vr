#pragma once
// Lev3_Troll girls' washroom fight: Hub3.BathroomTroll, HProps.BaseToiletObject
// throwables, Hub3.BathroomClub (Ron's Wingardium Leviosa) and Hub3.BathroomRon.
// Pure logic in Unreal units (Z up). Harry never casts Wingardium here: his job is fast Flipendo
// on the throwables.
#include "hpvr/quest_troll_chase.h"

#include <optional>

namespace hpvr::quest::troll {

enum class ThrowKind : std::uint8_t { pipe, toilet, sink, stone, wood };
struct ThrowSpec {
    std::string_view class_name, hit_sound;
    unsigned damage, fragments;
    float hold_z;  // vThrowObjectOffset.z
};
inline constexpr std::array<ThrowSpec, 5> kThrowSpecs{{
    {"hprops.trollthrowpipe", "hub3_sfx.hit_pipe", 8, 6, 0},
    {"hprops.trollthrowtoilet", "hub3_sfx.hit_toilet", 15, 2, -10},
    {"hprops.trollthrowsink", "hub3_sfx.hit_sink", 15, 6, -20},
    {"hprops.trollthrowstone", "hub3_sfx.hit_stone", 8, 6, 10},
    {"hprops.trollthrowwood", "hub3_sfx.hit_wood", 8, 6, 0},
}};
inline constexpr float kThrowableRadius = 20, kThrowableHeight = 20;
// spellFastFlip: Harry's cast animation starts at frame 0.09 with rate 3.
inline constexpr float kFastFlipendoStartFrame = .09F, kFastFlipendoAnimRate = 3;

enum class Victim : std::uint8_t { none, harry, ron, hermione };

struct Throwable {
    std::uint32_t id = 0;
    ThrowKind kind{};
    Vec position{}, velocity{}, rotation{}, spin{};
    Victim aimed_at = Victim::none;
    bool held = true, flying = false;
};

struct Cylinder { Vec center{}; float radius = 20, height = 40; };

struct WashroomLayout {
    Cylinder troll{{16000, -1890, -372}, 60, 138}, ron{{15672, -2189, -459}, 17, 40},
        hermione{{16257, -2076, -477}, 17, 40};
    Vec club{15701, -2140, -514};
    float club_radius = 22, club_height = 5, floor_z = -510;
    float levitating_speed = 10, time_to_hit = 40, time_backwards = 1, move_backwards_speed = 100, bob_amount = 2;
    float troll_yaw_units = 57640;
    std::string victory_event = "victorycutscene";
    std::vector<Vec> sinks;  // 10 placed TrollThrowSink actors, Flipendo-breakable
};

struct BossConfig {
    // Animation lengths at rate 1 (seconds). Not decoded yet from
    // HPModels.sktrollnoclubMesh / skronMesh; replace once probed.
    float throw_seconds = 2.F, roar_seconds = 2.F, knockout_seconds = 3.F, breathe_seconds = 1.5F,
        ron_cast_seconds = 1.F, ron_hurt_seconds = 1.F, ron_release_seconds = 1.F;
    float gravity = 950, harry_radius = 17, harry_height = 40, max_flight_seconds = 4;
    // WeaponLoc (hand socket) relative to the troll origin, in troll yaw space.
    // bone "RightHand" of HPModels.sktrollnoclubMesh sampled in
    // the 4.4 s throw clip, x DrawScale 1.8, minus the actor's CollisionHeight 138.
    struct HandKey { float frame; Vec offset; };
    std::array<HandKey, 5> hand_path{{{0, {40, -74, -73}}, {.3F, {-101, -124, -7}}, {.525F, {-65, 45, 168}},
                                      {.6F, {-16, -32, 139}}, {.7F, {-18, 142, -62}}}};
    // VR option: solve the vertical launch speed so the retail horizontal
    // velocity (0.7 * delta per second) actually reaches the target. Off = retail:
    // released 257 UU above its landing height under ZoneGravity 950 the
    // object flies 0.74 s, so it bursts on the floor half way to a standing target.
    bool reach_target = false;
    // Soft-lock guard: the club that misses the troll still concusses it.
    bool club_miss_fallback = true;
};

enum class TrollPhase : std::uint8_t { initial, combat, concussed };
enum class TrollAnim : std::uint8_t { breathe, throw_object, roar, knockout, knocked_out };
enum class ClubPhase : std::uint8_t { start, levitating, moving, falling, landed };
enum class RonPhase : std::uint8_t { idle, casting, hurt, end_cast };

enum class BossEventKind : std::uint8_t {
    combat_started, troll_roar, throw_started, grab_sound, whoosh, released, attack_sound,
    victim_hit, object_exploded, sink_broken, club_levitate_loop, club_trail_fx, club_moving,
    club_falling, club_hit_troll, club_miss_fallback, troll_concussed, victory, ron_cast_line,
    ron_hurt, ron_end_cast
};
struct BossEvent {
    BossEventKind kind{};
    std::uint32_t id = 0;   // throwable id or sink index
    ThrowKind object{};
    Victim victim = Victim::none;
    unsigned damage = 0;
    std::uint8_t variant = 0;
    bool by_spell = false;
    Vec position{}, velocity{};
    std::string tag{};      // victory: event to dispatch (BathroomTroll0.Event)
};

struct BossFight {
    WashroomLayout layout;
    BossConfig config;
    TrollPhase troll = TrollPhase::initial;
    TrollAnim anim = TrollAnim::breathe;
    float anim_time = 0, anim_length = 1.5F, throw_rate = 1;
    bool last_anim_roar = false, grab_played = false, whoosh_played = false, throwing = false, knocked_out = false;
    std::uint32_t current_object = 0, next_id = 1;
    std::optional<std::uint32_t> held;
    std::vector<Throwable> objects;
    std::vector<bool> sinks_broken;
    // Club.
    ClubPhase club = ClubPhase::start;
    Vec club_position{}, club_start{}, club_target{}, club_velocity{}, club_rotation{};
    float club_wait = 0, bob_time = 0, club_elapsed = 0, club_distance = 1, backwards_left = 0;
    bool club_fx = false, going_backwards = false, club_hit = false;
    // Ron.
    RonPhase ron = RonPhase::idle;
    float ron_time = 0;
    bool started = false;
    Random random;
};

inline Vec RotateYaw(const Vec& v, float yaw_units) {
    const float a = yaw_units * 6.28318530718F / 65536.F;
    const float c = std::cos(a), s = std::sin(a);
    return {v[0] * c - v[1] * s, v[0] * s + v[1] * c, v[2]};
}
inline Vec HandLocation(const BossFight& f) {
    const auto& path = f.config.hand_path;
    const float frame = f.anim == TrollAnim::throw_object && f.anim_length > 0 ? f.anim_time / f.anim_length : 0;
    std::size_t k = 1;
    while (k + 1 < path.size() && frame > path[k].frame) ++k;
    const float a = std::clamp((frame - path[k - 1].frame) / (path[k].frame - path[k - 1].frame), 0.F, 1.F);
    const Vec offset = Add(path[k - 1].offset, Scale(Sub(path[k].offset, path[k - 1].offset), a));
    return Add(f.layout.troll.center, RotateYaw(offset, f.layout.troll_yaw_units));
}
inline bool CylindersTouch(const Vec& p, float r, float h, const Cylinder& c) {
    return Length2d(Sub(p, c.center)) < r + c.radius && std::abs(p[2] - c.center[2]) < h + c.height;
}

inline bool LoadFight(BossFight& f, const WashroomLayout& layout, const BossConfig& config, std::uint32_t seed = 7) {
    if (!Finite(layout.troll.center) || !Finite(layout.club) || !(layout.time_to_hit > 0) ||
        !(config.throw_seconds > 0) || !(config.gravity > 0)) return false;
    f = BossFight{};
    f.layout = layout; f.config = config;
    f.club_position = layout.club;
    f.sinks_broken.assign(layout.sinks.size(), false);
    f.anim_length = config.breathe_seconds;
    f.random.state = seed ? seed : 1;
    return true;
}

namespace detail {
inline void RonCasting(BossFight& f, std::vector<BossEvent>& out) {
    f.ron = RonPhase::casting; f.ron_time = 0;
    out.push_back({BossEventKind::ron_cast_line});  // theNarrator.FindDialog("ron_new_21")
}
inline void StartAnim(BossFight& f, TrollAnim anim, float length) {
    f.anim = anim; f.anim_time = 0; f.anim_length = std::max(.05F, length);
}
inline void Explode(BossFight& f, std::size_t index, bool by_spell, std::vector<BossEvent>& out) {
    const auto o = f.objects[index];
    BossEvent e{BossEventKind::object_exploded, o.id, o.kind};
    e.by_spell = by_spell; e.position = o.position; e.velocity = o.velocity;
    out.push_back(e);
    if (f.held && *f.held == o.id) { f.held.reset(); f.throwing = false; }
    f.objects.erase(f.objects.begin() + static_cast<std::ptrdiff_t>(index));
}
inline void HitVictim(BossFight& f, Victim victim, const Throwable& o, std::vector<BossEvent>& out) {
    BossEvent e{BossEventKind::victim_hit, o.id, o.kind, victim, kThrowSpecs[static_cast<unsigned>(o.kind)].damage};
    e.position = o.position;
    out.push_back(e);
    // BathroomRon.TakeDamage (EndCast ignores it): hurt, then Club.MoveBackwards().
    if (victim == Victim::ron && f.ron != RonPhase::end_cast) {
        f.ron = RonPhase::hurt; f.ron_time = 0;
        out.push_back({BossEventKind::ron_hurt});
        if (f.club == ClubPhase::moving) { f.going_backwards = true; f.backwards_left = f.layout.time_backwards; }
    }
}
inline void ChooseNextAnim(BossFight& f, std::vector<BossEvent>& out) {
    if (!f.last_anim_roar && f.random.Below(4) == 0 && f.throw_rate < 1.5F) {
        f.last_anim_roar = true;
        StartAnim(f, TrollAnim::roar, f.config.roar_seconds / 1.5F);
        out.push_back({BossEventKind::troll_roar, 0, {}, Victim::none, 0, static_cast<std::uint8_t>(f.random.Below(3))});
        return;
    }
    f.last_anim_roar = false;
    StartAnim(f, TrollAnim::throw_object, f.config.throw_seconds / std::max(.1F, f.throw_rate));
    f.grab_played = f.whoosh_played = false;
    f.throwing = true;
    Throwable o;
    o.id = f.next_id++;
    o.kind = static_cast<ThrowKind>(f.current_object);
    o.position = Add(HandLocation(f), {0, 0, kThrowSpecs[f.current_object].hold_z});
    f.objects.push_back(o);
    f.held = o.id;
    f.current_object = (f.current_object + 1) % 5;
    out.push_back({BossEventKind::throw_started, o.id, o.kind});
}
inline Throwable* FindObject(BossFight& f, std::uint32_t id) {
    for (auto& o : f.objects) if (o.id == id) return &o;
    return nullptr;
}
inline void Release(BossFight& f, const Vec& harry, std::vector<BossEvent>& out) {
    Throwable* o = f.held ? FindObject(f, *f.held) : nullptr;
    const bool at_harry = f.random.Unit() < .8F;
    if (o) {
        o->aimed_at = at_harry ? Victim::harry : Victim::ron;
        const Vec target = at_harry ? harry : f.layout.ron.center;
        Vec delta = Scale(Sub(target, o->position), .7F);
        delta[0] += -15.F + static_cast<float>(f.random.Below(30));
        delta[1] += -15.F + static_cast<float>(f.random.Below(30));
        o->velocity = {delta[0], delta[1], 0};
        if (f.config.reach_target) {
            // Flight time of the retail horizontal speed: 1/0.7 s to the target.
            const float t = 1 / .7F;
            o->velocity[2] = ((target[2] - o->position[2]) + .5F * f.config.gravity * t * t) / t;
        }
        for (auto& s : o->spin) s = static_cast<float>(f.random.Below(0x8000)) - 0x4000;
        o->held = false; o->flying = true;
        BossEvent e{BossEventKind::released, o->id, o->kind, o->aimed_at};
        e.position = o->position;
        out.push_back(e);
    }
    out.push_back({BossEventKind::attack_sound, 0, {}, Victim::none, 0, static_cast<std::uint8_t>(f.random.Below(3))});
    f.held.reset();
    f.throwing = false;
}
inline void Concuss(BossFight& f, std::vector<BossEvent>& out) {
    if (f.troll == TrollPhase::concussed) return;
    f.troll = TrollPhase::concussed;
    f.layout.troll_yaw_units -= 0x1fff;
    StartAnim(f, TrollAnim::knockout, f.config.knockout_seconds);
    f.knocked_out = false;
    out.push_back({BossEventKind::troll_concussed});
    if (f.held) {  // ThrownObject.Destroy()
        for (std::size_t i = 0; i < f.objects.size(); ++i)
            if (f.objects[i].id == *f.held) { f.objects.erase(f.objects.begin() + static_cast<std::ptrdiff_t>(i)); break; }
        f.held.reset();
    }
    f.throwing = false;
}
inline void StepTroll(BossFight& f, float dt, const Vec& harry, std::vector<BossEvent>& out) {
    f.anim_time += dt;
    const float frame = f.anim_time / f.anim_length;
    if (f.troll == TrollPhase::combat) {
        if (f.anim == TrollAnim::throw_object) {
            if (!f.grab_played && frame > .075F) { f.grab_played = true; out.push_back({BossEventKind::grab_sound}); }
            if (!f.whoosh_played && frame > .525F) { f.whoosh_played = true; out.push_back({BossEventKind::whoosh}); }
            if (frame > .6F && f.throwing) Release(f, harry, out);
        }
        if (f.throwing && f.held) {
            if (auto* o = FindObject(f, *f.held))
                o->position = Add(HandLocation(f), {0, 0, kThrowSpecs[static_cast<unsigned>(o->kind)].hold_z});
        }
        if (frame >= 1) ChooseNextAnim(f, out);  // AnimEnd
    } else if (f.troll == TrollPhase::concussed) {
        if (f.anim == TrollAnim::knockout && frame > .7F && !f.knocked_out) {
            f.knocked_out = true;
            BossEvent e{BossEventKind::victory};
            e.tag = f.layout.victory_event;
            out.push_back(e);
        }
        if (f.anim == TrollAnim::knockout && frame >= 1) StartAnim(f, TrollAnim::knocked_out, f.config.breathe_seconds);
    }
}
inline void StepObjects(BossFight& f, float dt, const Vec& harry, std::vector<BossEvent>& out) {
    const Cylinder harry_cylinder{harry, f.config.harry_radius, f.config.harry_height};
    for (std::size_t i = 0; i < f.objects.size();) {
        auto& o = f.objects[i];
        if (!o.flying) { ++i; continue; }
        o.velocity[2] -= f.config.gravity * dt;
        o.position = Add(o.position, Scale(o.velocity, dt));
        o.rotation = Add(o.rotation, Scale(o.spin, dt));
        Victim victim = Victim::none;
        if (CylindersTouch(o.position, kThrowableRadius, kThrowableHeight, harry_cylinder)) victim = Victim::harry;
        else if (CylindersTouch(o.position, kThrowableRadius, kThrowableHeight, f.layout.ron)) victim = Victim::ron;
        else if (CylindersTouch(o.position, kThrowableRadius, kThrowableHeight, f.layout.hermione)) victim = Victim::hermione;
        if (victim != Victim::none) {
            const Throwable copy = o;
            HitVictim(f, victim, copy, out);
            Explode(f, i, false, out);
            continue;
        }
        // HitWall on the floor (bBounce): explode. Walls are not modelled here,
        // so a long flight also ends in an explosion.
        if (o.position[2] - kThrowableHeight <= f.layout.floor_z || o.position[2] < f.layout.floor_z - 2000) {
            o.position[2] = std::max(o.position[2], f.layout.floor_z + kThrowableHeight);
            Explode(f, i, false, out);
            continue;
        }
        ++i;
    }
}
// BathroomClub.tick: yaw += 0x1fff/s, pitch = OriginalPitch + 0x1fff*sin(6*BobTime/4).
inline void RockClub(BossFight& f, float dt) {
    const float before = std::sin(6 * f.bob_time / 4);
    f.bob_time += dt;
    f.club_rotation[1] += 0x1fff * dt;
    f.club_rotation[0] += 0x1fff * (std::sin(6 * f.bob_time / 4) - before);
}
inline void StepClub(BossFight& f, float dt, std::vector<BossEvent>& out) {
    const auto& L = f.layout;
    switch (f.club) {
    case ClubPhase::start:
    case ClubPhase::landed:
        return;
    case ClubPhase::levitating:
        f.club_wait += dt;
        if (f.club_wait < 2) return;
        if (!f.club_fx) { f.club_fx = true; out.push_back({BossEventKind::club_trail_fx}); }
        RockClub(f, dt);
        if (f.club_position[2] >= f.club_target[2] - 50) {
            f.club = ClubPhase::moving;
            f.club_start = f.club_position;
            f.club_distance = std::max(1.F, Length(Sub(f.club_target, f.club_start)));
            f.club_elapsed = 0; f.going_backwards = false;
            out.push_back({BossEventKind::club_moving});
        } else if (f.ron != RonPhase::hurt) {
            f.club_position[2] += L.levitating_speed * dt;
        }
        return;
    case ClubPhase::moving: {
        RockClub(f, dt);
        bool fall = false;
        if (f.going_backwards) {
            f.backwards_left -= dt;
            if (f.backwards_left > 0)
                f.club_elapsed = std::max(0.F, f.club_elapsed - L.move_backwards_speed * dt / f.club_distance * L.time_to_hit);
            else f.going_backwards = false;
        } else if (f.club_elapsed < L.time_to_hit) {
            f.club_elapsed = std::min(L.time_to_hit, f.club_elapsed + dt);
        } else {
            f.club_elapsed = L.time_to_hit; fall = true;
        }
        const float height = std::sin(6 * f.bob_time / 4) * L.bob_amount;
        f.club_position = Add(f.club_start, Scale(Sub(f.club_target, f.club_start), f.club_elapsed / L.time_to_hit));
        f.club_position[2] += height;
        const float start_xy = Length2d(Sub(f.club_start, f.club_target));
        if (start_xy > .001F) f.throw_rate = 1 + (1 - Length2d(Sub(f.club_position, f.club_target)) / start_xy);
        if (fall) {
            f.club = ClubPhase::falling; f.club_velocity = {};
            f.ron = RonPhase::end_cast; f.ron_time = 0;
            out.push_back({BossEventKind::club_falling});
            out.push_back({BossEventKind::ron_end_cast});
        }
        return;
    }
    case ClubPhase::falling: {
        f.club_velocity[2] -= f.config.gravity * dt;
        f.club_position = Add(f.club_position, Scale(f.club_velocity, dt));
        if (!f.club_hit && CylindersTouch(f.club_position, L.club_radius, L.club_height, L.troll)) {
            // FallingState.HitWall(ClubTarget): bounce off and concuss the troll.
            f.club_hit = true;
            f.club_velocity = Scale(f.club_velocity, .25F);
            f.club_velocity[2] = std::abs(f.club_velocity[2]);
            f.club_velocity[0] = (200.F + static_cast<float>(f.random.Below(25))) * (f.random.Below(2) ? -1.F : 1.F);
            f.club_velocity[1] = (200.F + static_cast<float>(f.random.Below(25))) * (f.random.Below(2) ? -1.F : 1.F);
            BossEvent e{BossEventKind::club_hit_troll}; e.position = f.club_position;
            out.push_back(e);
            Concuss(f, out);
        }
        if (f.club_position[2] - L.club_height <= L.floor_z) {
            f.club_position[2] = L.floor_z + L.club_height;
            f.club = ClubPhase::landed;
            if (!f.club_hit && f.config.club_miss_fallback) {
                out.push_back({BossEventKind::club_miss_fallback});
                Concuss(f, out);
            }
        }
        return;
    }
    }
}
inline void StepRon(BossFight& f, float dt, std::vector<BossEvent>& out) {
    f.ron_time += dt;
    if (f.ron == RonPhase::hurt && f.ron_time >= f.config.ron_hurt_seconds) RonCasting(f, out);
}
}  // namespace detail

// BathroomRon.Trigger ("bathroomron"): troll to Combat, club to Levitating
// (whose BeginState sends Ron to casting), Hermione to idle.
inline std::vector<BossEvent> StartFight(BossFight& f) {
    std::vector<BossEvent> out;
    if (f.started) return out;
    f.started = true;
    f.troll = TrollPhase::combat;
    // Combat.BeginState starts no animation: the first AnimEnd comes at the
    // end of the current breathe cycle.
    f.anim = TrollAnim::breathe; f.anim_time = 0; f.anim_length = f.config.breathe_seconds;
    out.push_back({BossEventKind::combat_started});
    f.club = ClubPhase::levitating;
    f.club_wait = 0; f.bob_time = 0;
    f.club_target = Add(f.layout.troll.center, {0, 0, f.layout.troll.height / 2 + f.layout.club_height + 125});
    out.push_back({BossEventKind::club_levitate_loop});
    detail::RonCasting(f, out);
    return out;
}

// Where the troll and Ron stand when `bathroomron` fires. Retail samples the
// live actors then (BathroomClub.Levitating.BeginState reads ClubTarget.Location,
// BathroomTroll.Tick places objects at WeaponLoc), after CutScene1 walked them
// to their marks. The runtime passes the animated cast pose here.
struct FightPose {
    Vec troll{}, ron{};
    float troll_yaw_units = 0;
};
inline std::vector<BossEvent> StartFight(BossFight& f, const FightPose& pose) {
    if (!f.started && Finite(pose.troll) && Finite(pose.ron) && std::isfinite(pose.troll_yaw_units)) {
        f.layout.troll.center = pose.troll;
        f.layout.ron.center = pose.ron;
        f.layout.troll_yaw_units = pose.troll_yaw_units;
    }
    return StartFight(f);
}

inline std::vector<BossEvent> AdvanceFight(BossFight& f, float seconds, const Vec& harry) {
    std::vector<BossEvent> out;
    if (!f.started || !std::isfinite(seconds) || seconds <= 0 || !Finite(harry)) return out;
    float remaining = std::min(seconds, .25F);
    while (remaining > 1e-6F) {
        const float dt = std::min(remaining, .01F);
        remaining -= dt;
        detail::StepRon(f, dt, out);
        detail::StepClub(f, dt, out);
        detail::StepTroll(f, dt, harry, out);
        detail::StepObjects(f, dt, harry, out);
    }
    return out;
}

// A Flipendo projectile at `point` with radius `radius` (TakeSpellEffect →
// explode). Hits the nearest throwable (held or flying), else a placed sink.
inline std::vector<BossEvent> FlipendoAt(BossFight& f, const Vec& point, float radius) {
    std::vector<BossEvent> out;
    if (!Finite(point) || !(radius >= 0)) return out;
    std::size_t best = f.objects.size();
    float best_d = 1e9F;
    for (std::size_t i = 0; i < f.objects.size(); ++i) {
        const float d = Length(Sub(f.objects[i].position, point));
        if (d < radius + kThrowableRadius && d < best_d) { best_d = d; best = i; }
    }
    if (best < f.objects.size()) { detail::Explode(f, best, true, out); return out; }
    for (std::size_t i = 0; i < f.layout.sinks.size(); ++i) {
        if (f.sinks_broken[i]) continue;
        if (Length(Sub(f.layout.sinks[i], point)) < radius + 38) {
            f.sinks_broken[i] = true;
            BossEvent e{BossEventKind::sink_broken, static_cast<std::uint32_t>(i), ThrowKind::sink};
            e.by_spell = true; e.position = f.layout.sinks[i];
            out.push_back(e);
            return out;
        }
    }
    return out;
}

// Presentation state the runtime draws from (retail clip names).
// The spawned BaseToiletObject meshes (HProps, `#exec MESH MODELIMPORT`), by kind.
inline constexpr std::array<std::string_view, 5> kThrowMeshes{
    "trollthrowpipemesh", "trollthrowtoiletmesh", "trollthrowsinkmesh", "trollthrowstonemesh", "trollthrowwoodmesh"};
// Synthetic challenge-prop references of those meshes (+ ThrowKind), cooked on
// HasTrollChase rows; census references stay far below, and the reserved
// spell-target ranges (0x40000000-0x5fffffff) do not overlap.
inline constexpr std::int32_t kThrowMeshReference = 0x68000000;
constexpr bool IsThrowMeshReference(std::int32_t reference) {
    return reference >= kThrowMeshReference && reference < kThrowMeshReference + static_cast<std::int32_t>(kThrowMeshes.size());
}
// BathroomRon: casting plays 'cast' then loops 'levitate' (AnimEnd); stateHurt
// plays 'land1' (FinishAnim, back to casting); EndCast plays 'release' then
// loops 'breathe'. `fallback_hurt` is drawn when the mesh has no land1.
inline std::string_view RonClip(const BossFight& f) {
    switch (f.ron) {
    case RonPhase::casting: return f.ron_time < f.config.ron_cast_seconds ? "cast" : "levitate";
    case RonPhase::hurt: return "land1";
    case RonPhase::end_cast: return f.ron_time < f.config.ron_release_seconds ? "release" : "breathe";
    default: return "breathe";
    }
}
// BathroomHermione auto state idle: `if (FRand() < 0.9) shiver1, trans2shiver2,
// shiver2 else shiver2`, FinishAnim between each, then loop.
struct HermioneShiver {
    std::uint8_t step = 0;  // 0 shiver1, 1 trans2shiver2, 2 shiver2
    Random random;
};
// The clip to play after the current one finished (or on the first call with
// `finished=false` and an unstarted state, the first clip of the loop).
inline std::string_view NextShiverClip(HermioneShiver& h, bool started) {
    static constexpr std::array<std::string_view, 3> kClips{"shiver1", "trans2shiver2", "shiver2"};
    if (started && h.step < 2) ++h.step;
    else h.step = h.random.Unit() < .9F ? 0 : 2;
    return kClips[h.step];
}
// Sets the clip-dependent BossConfig lengths from the cooked clip durations
// (rate 1) of BathroomTroll0 (`troll`) and BathroomRon0 (`ron`). A lookup
// returns 0 for a clip the cook does not have, which keeps the placeholder.
template <class TrollLength, class RonLength>
inline unsigned ApplyClipLengths(BossConfig& c, TrollLength&& troll, RonLength&& ron) {
    unsigned applied = 0;
    const auto set = [&](float& field, float seconds) {
        if (std::isfinite(seconds) && seconds > .05F && seconds < 60) { field = seconds; ++applied; }
    };
    set(c.throw_seconds, troll("throw")); set(c.roar_seconds, troll("roar"));
    set(c.knockout_seconds, troll("knockout")); set(c.breathe_seconds, troll("breathe"));
    set(c.ron_cast_seconds, ron("cast")); set(c.ron_hurt_seconds, ron("land1")); set(c.ron_release_seconds, ron("release"));
    return applied;
}
// The lengths ApplyClipLengths reads from the row-20 cook (BathroomTroll0
// throw/roar/knockout/breathe, BathroomRon0 cast/land1/release, 30 fps frames).
// Host tests and the simulator have no cook, so they fight with this config;
// PREPARED_TROLL fails when the cook drifts from it.
inline BossConfig CookedClipConfig() {
    BossConfig c;
    c.throw_seconds = 132.F / 30; c.roar_seconds = 151.F / 30; c.knockout_seconds = 130.F / 30; c.breathe_seconds = 2.F;
    c.ron_cast_seconds = 1.6F; c.ron_hurt_seconds = 1.1F; c.ron_release_seconds = 37.F / 30;
    return c;
}
inline bool SameClipLengths(const BossConfig& a, const BossConfig& b) {
    const auto near = [](float x, float y) { return std::abs(x - y) < 1e-3F; };
    return near(a.throw_seconds, b.throw_seconds) && near(a.roar_seconds, b.roar_seconds) &&
           near(a.knockout_seconds, b.knockout_seconds) && near(a.breathe_seconds, b.breathe_seconds) &&
           near(a.ron_cast_seconds, b.ron_cast_seconds) && near(a.ron_hurt_seconds, b.ron_hurt_seconds) &&
           near(a.ron_release_seconds, b.ron_release_seconds);
}

// Club progress toward the troll's head for a boss HUD (0..1).
inline float ClubProgress(const BossFight& f) {
    if (f.club == ClubPhase::falling || f.club == ClubPhase::landed) return 1;
    if (f.club != ClubPhase::moving) return 0;
    return std::clamp(f.club_elapsed / f.layout.time_to_hit, 0.F, 1.F);
}

}  // namespace hpvr::quest::troll
