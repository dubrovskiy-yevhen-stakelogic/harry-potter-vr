#pragma once

// Hub2.SpikyBush controller with its SpikeyPlantSpike volley and the
// SpikyBushNoThorns replacement. Geometry-free, Unreal units (z up).
//
// Retail behaviour reproduced (Hub2 scripts, owned install):
//  - ReadyAndWaiting loop: Sleep(Rand(2)) -> play 'idle' to its end -> if no
//    cutscene and |bush - Harry| < 200 uu (3D) then ShootSpikes; repeat.
//    A proximity volley never destroys the bush.
//  - ShootSpikes: 8 spikes at yaw i*8192, pitch aimed at Harry's head
//    (Location.z + CollisionHeight/2), spawned DrawScale*3 above the bush,
//    300 uu/s, PHYS_Falling with Lift 400 against zone gravity; a spike that
//    touches Harry outside cutscenes deals 1 'Spiked' damage and vanishes;
//    landing or hitting a wall destroys it.
//  - Any spell (TakeSpellEffect) or a BaseHarry bump: ShootSpikes, then the
//    bush is replaced by the no-thorns mesh that plays 'wither', plays
//    spiky_bush_wilt after 1 s and stops blocking.

#include "hpvr/hp1_gesture.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::spiky {

using Vec3 = std::array<float, 3>;

enum class Phase : std::uint8_t { sleeping, idling, withering, withered };

struct Bush {
    std::int32_t actor = 0;
    std::string object_name;
    Vec3 location{};
    std::int32_t yaw = 0;
    float draw_scale = 2.4F, radius = 48, height = 48;
    float idle_duration = 1, wither_duration = 1;
    Phase phase = Phase::sleeping;
    float timer = 0;           // remaining sleep, or elapsed anim time
    bool wilt_sound = false;   // the 1 s wither sound has played
};

struct Spike {
    std::int32_t owner = 0;
    Vec3 position{}, velocity{};
    float age = 0;
};

struct Settings {
    float zone_gravity = -950;   // Engine.ZoneInfo default ZoneGravity.Z
    float range = 200;
    float speed = 300, lift = 400;
    float maximum_age = 8;       // safety net; retail relies on Landed/HitWall
    unsigned volley = 8;
};

struct Harry {
    Vec3 location{};
    float radius = 17, height = 39;
    bool cutscene = false;
};

struct Sound {
    std::string name;
    std::int32_t actor = 0;
    Vec3 location{};
};

struct Report {
    unsigned spike_hits = 0;     // each is 1 damage in retail
    std::vector<Sound> sounds;
    std::vector<std::int32_t> withered;  // bushes replaced by SpikyBushNoThorns this step
};

struct Pose {
    std::string mesh;   // "skspikybushmesh" or "skspikybushnothornsmesh"
    std::string clip;
    float time = 0;
    bool loop = false;
};

// Returns true when the segment from -> to hits world geometry.
using WorldHit = std::function<bool(const Vec3&, const Vec3&)>;

class Field {
public:
    bool Load(const wand::Hp1ActorVisualCensus& census, const Settings& settings = {});
    void SetClipDurations(std::int32_t actor, float idle, float wither);
    // Spell projectile hit (any spell class reaches TakeSpellEffect).
    bool Spell(std::int32_t actor, const Harry& harry, Report& report);
    // BaseHarry bumped into a live bush.
    bool Bump(std::int32_t actor, const Harry& harry, Report& report);
    Report Advance(float seconds, const Harry& harry, const WorldHit& world = {});
    [[nodiscard]] const std::vector<Bush>& bushes() const { return bushes_; }
    [[nodiscard]] const std::vector<Spike>& spikes() const { return spikes_; }
    [[nodiscard]] const Bush* Find(std::int32_t actor) const;
    // Live bushes block Harry and accept spells; withered ones do neither.
    [[nodiscard]] bool Alive(std::int32_t actor) const;
    [[nodiscard]] Pose PoseOf(std::int32_t actor) const;
    [[nodiscard]] std::string Save() const;
    bool Restore(std::string_view text);

private:
    void Shoot(Bush& bush, const Harry& harry, Report& report);
    void Destroy(Bush& bush, const Harry& harry, Report& report);
    unsigned Random(unsigned range);
    std::vector<Bush> bushes_;
    std::vector<Spike> spikes_;
    Settings settings_;
    std::uint32_t seed_ = 0x9E3779B9U;
};

}  // namespace hpvr::quest::spiky
