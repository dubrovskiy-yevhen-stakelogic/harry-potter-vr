#pragma once

// Venomous Tentacula (Hog2.VenomousTent1 body / VenomousTent2 head) controller
// with the retail Incendio reaction. Geometry-free and in Unreal units (z up):
// the scene converts Harry's position and supplies optional line-of-sight.
//
// Retail behaviour reproduced (Hog2 scripts, owned install):
//  - VT2 lunge cycle from timingData[6] (period, animSpeed); start delay;
//    "wait >= period after subtract -> 0"; a zero animSpeed after index 0 wraps.
//  - Full lunge check at fHeadExtendTime/animSpeed (two mouth spheres) and a
//    0.07 s body-proximity check outside wilt/stun states.
//  - HandleIncendioSpell: first hit sends Event (VT2 only); SMALL accumulates
//    WiltTime up to WiltTimeMax and wilts (collision off while wilted);
//    LARGE retracts, is stunned for StunTime (extended up to StunTimeMax), wakes.
//  - VT1 forwards a hit to every VT2 with the same VT_1_2_LinkName, or, when it
//    has none, to every VT2 within fAffectVT2sInThisRange (3D).
//  - VT1 bump damages Harry (5) only while it is in its patrol state.
//  - A triggered VT2 (bGotoIdleState) handles an Incendio hit on its next
//    active tick.

#include "hpvr/hp1_gesture.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::tentacula {

using Vec3 = std::array<float, 3>;

enum class Body : std::uint8_t { root, head };  // VT1, VT2
enum class Size : std::uint8_t { small, large };
enum class Phase : std::uint8_t {
    active, lunge, wilt_down, wilted, wilt_up, stun_down, stunned, stun_up
};

struct Clips {
    float stun = 1, wakeup = 1, attack = 1;  // seconds at rate 1
};

struct Plant {
    std::int32_t actor = 0;
    Body body = Body::head;
    Size size = Size::small;
    std::string object_name, link, event, idle_clip = "idle";
    Vec3 location{};
    std::int32_t original_yaw = 0;   // Unreal rotation units
    float draw_scale = 1, collision_radius = 5, collision_height = 5;
    float affect_range = 60, wilt_time = 3, wilt_max = 6, stun_time = 3, stun_max = 8;
    float start_delay = 1, head_extend = 1.1F, attack_distance = 110, attack_radius = 20;
    float idle_distance = 15, idle_radius = 30, rotation_rate = 15000;
    std::int32_t rotate_range = 20 * 65536 / 360;
    unsigned damage = 5;
    std::array<std::array<float, 2>, 6> timing{};
    Clips clips;
    // Runtime state.
    Phase phase = Phase::active;
    float phase_time = 0, stun_timer = 0, wait_timer = 0, close_timer = 0, anim_speed = 1;
    std::int32_t yaw = 0;
    unsigned timing_index = 0;
    bool first_hit = true, idle_request = false, hit_checked = false, collision = true;
};

struct Sound {
    std::string name;
    std::int32_t actor = 0;
};

struct Report {
    unsigned damage = 0;              // largest single hit this step (retail: one TakeDamage each)
    std::vector<std::int32_t> hitters;
    std::vector<Sound> sounds;
    std::vector<std::string> events;  // folded tags to dispatch into the map event graph
};

struct Pose {
    std::string clip;
    float time = 0;
    bool loop = true;
};

struct Harry {
    Vec3 location{};
    float radius = 17, height = 39;   // BaseHarry collision cylinder (uu)
    bool hittable = true;              // false while Harry is in his 'hit' state
};

// Optional world occlusion test (true when the segment is clear). Retail has
// none; the VR port may pass one so bites never reach through scenery.
using LineClear = std::function<bool(const Vec3&, const Vec3&)>;

class Field {
public:
    // Reads every Hog2.VenomousTent1/2 from the census. Fails on malformed data.
    bool Load(const wand::Hp1ActorVisualCensus& census);
    void SetClips(std::int32_t actor, const Clips& clips);
    // Incendio projectile hit (baseChar.TakeSpellEffect -> HandleIncendioSpell).
    // Returns false if the actor is unknown or currently not collidable.
    bool Incendio(std::int32_t actor, Report& report);
    // Event Trigger() on a VT2: queue a hit for its next active tick.
    bool Trigger(std::int32_t actor);
    Report Advance(float seconds, const Harry& harry, const LineClear& clear = {});
    [[nodiscard]] Pose PoseOf(std::int32_t actor) const;
    [[nodiscard]] const Plant* Find(std::int32_t actor) const;
    [[nodiscard]] const std::vector<Plant>& plants() const { return plants_; }
    [[nodiscard]] std::vector<std::int32_t> LinkedHeads(std::int32_t root) const;
    [[nodiscard]] bool Targetable(std::int32_t actor) const;
    [[nodiscard]] std::string Save() const;
    // Transactional: a malformed or foreign save changes nothing.
    bool Restore(std::string_view text);

private:
    void Handle(std::size_t index, Report& report);
    unsigned Random(unsigned range);
    std::vector<Plant> plants_;
    std::vector<std::vector<std::size_t>> links_;
    std::uint32_t seed_ = 0x2545F491U;
};

[[nodiscard]] bool Wilting(Phase phase);
[[nodiscard]] bool Stunned(Phase phase);

}  // namespace hpvr::quest::tentacula
