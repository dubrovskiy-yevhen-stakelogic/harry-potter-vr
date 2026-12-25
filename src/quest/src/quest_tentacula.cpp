#include "hpvr/quest_inc_b_tentacula.h"

#include "hpvr/quest_census_props.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <numbers>
#include <sstream>

namespace hpvr::quest::tentacula {
namespace {
constexpr float kCloseCheckPeriod = 0.07F;
constexpr float kStunSleep = 0.5F;
constexpr std::size_t kMaximumPlants = 512;
constexpr std::size_t kMaximumSave = 65536;

float Radians(std::int32_t units) { return static_cast<float>(units) * 2 * std::numbers::pi_v<float> / 65536.0F; }
Vec3 Add(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Vec3 Scale(const Vec3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
float Distance(const Vec3& a, const Vec3& b) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
bool Finite(float v, float limit = 1.0e6F) { return std::isfinite(v) && std::abs(v) <= limit; }

// Retail stateLunge: sleep(extend/speed) then FinishAnim on a looping 'attack'.
float LungeEnd(const Plant& p) {
    const float attack = std::max(p.clips.attack, 0.001F);
    const float extend = std::max(p.head_extend, 0.0F);
    const float loops = std::max(1.0F, std::ceil(extend / attack - 1.0e-4F));
    return loops * attack / p.anim_speed;
}
// Retail VenomousTent2.tick: aim at Harry within OriginalYaw +- RotateRange.
std::int32_t DesiredYaw(const Plant& p, const Vec3& harry) {
    const float angle = std::atan2(harry[1] - p.location[1], harry[0] - p.location[0]);
    std::int32_t yaw = static_cast<std::int32_t>(std::lround(angle * 65536.0F / (2 * std::numbers::pi_v<float>)));
    const std::int32_t diff = (yaw - p.original_yaw) & 0xFFFF;
    if (diff < 32768) {
        if (diff > p.rotate_range) yaw = p.original_yaw + p.rotate_range;
    } else if (diff < 0xFFFF - p.rotate_range) {
        yaw = p.original_yaw - p.rotate_range;
    }
    return yaw;
}
std::int32_t TurnToward(std::int32_t current, std::int32_t desired, float step) {
    std::int32_t delta = (desired - current) & 0xFFFF;
    if (delta >= 32768) delta -= 65536;
    const auto limit = static_cast<std::int32_t>(std::max(0.0F, step));
    delta = std::clamp(delta, -limit, limit);
    return (current + delta) & 0xFFFF;
}
std::string ParseClass(const wand::Hp1ActorVisual& actor) { return census::Fold(actor.qualified_class_name); }
}  // namespace

bool Wilting(Phase phase) { return phase == Phase::wilt_down || phase == Phase::wilted || phase == Phase::wilt_up; }
bool Stunned(Phase phase) { return phase == Phase::stun_down || phase == Phase::stunned || phase == Phase::stun_up; }

bool Field::Load(const wand::Hp1ActorVisualCensus& source) {
    if (source.status != wand::Hp1ProfileStatus::ok) return false;
    std::vector<Plant> plants;
    for (const auto& a : source.actors) {
        const auto cls = ParseClass(a);
        if (cls != "hog2.venomoustent1" && cls != "hog2.venomoustent2") continue;
        if (a.actor_reference <= 0 || plants.size() >= kMaximumPlants) return false;
        Plant p;
        p.actor = a.actor_reference;
        p.body = cls == "hog2.venomoustent1" ? Body::root : Body::head;
        p.object_name = census::Fold(a.object_name);
        p.size = census::Int(a, "eVTType", 0) == 1 ? Size::large : Size::small;
        p.link = census::Name(a, "VT_1_2_LinkName");
        p.event = census::Fold(a.event) == "none" ? std::string{} : census::Fold(a.event);
        if (const auto idle = census::Name(a, "IdleAnimName"); !idle.empty()) p.idle_clip = idle;
        p.location = census::Location(a);
        p.original_yaw = p.yaw = a.rotation_units[1] & 0xFFFF;
        p.draw_scale = a.draw_scale_serialized ? a.draw_scale : 1.0F;
        p.collision_radius = a.collision_radius_serialized ? a.collision_radius : (p.body == Body::root ? 70.0F : 5.0F);
        p.collision_height = a.collision_height_serialized ? a.collision_height : (p.body == Body::root ? 42.0F : 5.0F);
        p.affect_range = census::Float(a, "fAffectVT2sInThisRange", 60);
        p.wilt_time = census::Float(a, "WiltTime", 3);
        p.wilt_max = census::Float(a, "WiltTimeMax", 6);
        p.stun_time = census::Float(a, "StunTime", 3);
        p.stun_max = census::Float(a, "StunTimeMax", 8);
        p.start_delay = census::Float(a, "fStartDelay", 1);
        p.head_extend = census::Float(a, "fHeadExtendTime", 1.1F);
        p.attack_distance = census::Float(a, "fAttackDistanceToMouth", 110);
        p.attack_radius = census::Float(a, "fAttackRadiusFromMouth", 20);
        p.idle_distance = census::Float(a, "fIdleAttackDistanceToMouth", 15);
        p.idle_radius = census::Float(a, "fIdleRadiusFromMouth", 30);
        p.rotate_range = std::clamp(census::Int(a, "DegreeRotateRange", 20), 0, 180) * 65536 / 360;
        const auto damage = census::Int(a, "iVTDamageAmount", 5);
        if (damage < 0 || damage > 100) return false;
        p.damage = static_cast<unsigned>(damage);
        for (const auto& prop : a.serialized_properties) {
            if (census::Fold(prop.name) != "timingdata") continue;
            const auto index = std::max<std::int64_t>(0, prop.array_index);
            if (index >= 6 || prop.value.size() != 8) return false;
            std::memcpy(p.timing[static_cast<std::size_t>(index)].data(), prop.value.data(), 8);
        }
        for (const auto& t : p.timing)
            if (!Finite(t[0], 3600) || !Finite(t[1], 10) || t[0] < 0 || t[1] < 0) return false;
        for (const float v : {p.draw_scale, p.collision_radius, p.collision_height, p.affect_range, p.wilt_time, p.wilt_max,
                              p.stun_time, p.stun_max, p.start_delay, p.head_extend, p.attack_distance, p.attack_radius,
                              p.idle_distance, p.idle_radius})
            if (!Finite(v, 100000) || v < 0) return false;
        if (p.draw_scale <= 0) return false;
        p.wait_timer = -p.start_delay;
        plants.push_back(std::move(p));
    }
    std::vector<std::vector<std::size_t>> links(plants.size());
    for (std::size_t i = 0; i < plants.size(); ++i) {
        if (plants[i].body != Body::root) continue;
        for (std::size_t j = 0; j < plants.size(); ++j) {
            if (plants[j].body != Body::head) continue;
            const bool linked = plants[i].link.empty()
                ? Distance(plants[j].location, plants[i].location) < plants[i].affect_range
                : plants[j].link == plants[i].link;
            if (linked) links[i].push_back(j);
        }
    }
    plants_ = std::move(plants);
    links_ = std::move(links);
    seed_ = 0x2545F491U;
    return true;
}

void Field::SetClips(std::int32_t actor, const Clips& clips) {
    for (auto& p : plants_) if (p.actor == actor) {
        p.clips.stun = std::isfinite(clips.stun) && clips.stun > 0 ? clips.stun : 1;
        p.clips.wakeup = std::isfinite(clips.wakeup) && clips.wakeup > 0 ? clips.wakeup : 1;
        p.clips.attack = std::isfinite(clips.attack) && clips.attack > 0 ? clips.attack : 1;
    }
}

const Plant* Field::Find(std::int32_t actor) const {
    const auto found = std::ranges::find(plants_, actor, &Plant::actor);
    return found == plants_.end() ? nullptr : &*found;
}

std::vector<std::int32_t> Field::LinkedHeads(std::int32_t root) const {
    std::vector<std::int32_t> result;
    for (std::size_t i = 0; i < plants_.size(); ++i)
        if (plants_[i].actor == root) for (const auto j : links_[i]) result.push_back(plants_[j].actor);
    return result;
}

bool Field::Targetable(std::int32_t actor) const {
    const auto* p = Find(actor);
    return p && p->collision;
}

unsigned Field::Random(unsigned range) {
    seed_ = seed_ * 1664525U + 1013904223U;
    return range == 0 ? 0 : (seed_ >> 8U) % range;
}

void Field::Handle(std::size_t index, Report& report) {
    auto& p = plants_[index];
    if (p.body == Body::root) {
        for (const auto head : links_[index]) Handle(head, report);
    } else if (p.first_hit) {
        p.first_hit = false;
        if (!p.event.empty()) report.events.push_back(p.event);
    }
    const bool head = p.body == Body::head;
    if (p.size == Size::small) {
        if (head) report.sounds.push_back({"vt_small_ouch" + std::to_string(1 + Random(2)), p.actor});
        p.stun_timer = std::min(p.stun_timer + p.wilt_time, p.wilt_max);
        if (!Wilting(p.phase)) {
            if (head) report.sounds.push_back({"vt_small_wilt", p.actor});
            p.phase = Phase::wilt_down;
            p.phase_time = 0;
        }
    } else {
        if (head) report.sounds.push_back({"vt_big_ouch" + std::to_string(1 + Random(3)), p.actor});
        if (p.phase == Phase::stunned) {
            p.stun_timer = std::min(p.stun_timer + p.stun_time, p.stun_max);
        } else if (p.phase != Phase::stun_down) {
            if (head) report.sounds.push_back({"vt_small_wilt", p.actor});
            p.phase = Phase::stun_down;
            p.phase_time = 0;
        }
    }
}

bool Field::Incendio(std::int32_t actor, Report& report) {
    for (std::size_t i = 0; i < plants_.size(); ++i) {
        if (plants_[i].actor != actor) continue;
        if (!plants_[i].collision) return false;
        Handle(i, report);
        return true;
    }
    return false;
}

bool Field::Trigger(std::int32_t actor) {
    for (auto& p : plants_) if (p.actor == actor && p.body == Body::head) { p.idle_request = true; return true; }
    return false;
}

Report Field::Advance(float seconds, const Harry& harry, const LineClear& clear) {
    Report report;
    if (!std::isfinite(seconds) || seconds <= 0) return report;
    const float dt = std::min(seconds, 0.1F);
    bool hittable = harry.hittable;
    const auto damage = [&](const Plant& p, unsigned amount) {
        if (!hittable) return;
        hittable = false;  // Harry enters his 'hit' state on the first TakeDamage.
        report.damage = amount;
        report.hitters.push_back(p.actor);
    };
    const auto reach = [&](const Vec3& from, const Vec3& to) { return !clear || clear(from, to); };
    for (std::size_t index = 0; index < plants_.size(); ++index) {
        auto& p = plants_[index];
        p.phase_time += dt;
        if (p.body == Body::root) {
            // Patrol bump: cylinder contact with Harry while not wilted/stunned.
            if (p.phase == Phase::active && p.collision) {
                const float horizontal = std::hypot(harry.location[0] - p.location[0], harry.location[1] - p.location[1]);
                if (horizontal < p.collision_radius + harry.radius &&
                    std::abs(harry.location[2] - p.location[2]) < p.collision_height + harry.height)
                    damage(p, 5);
            }
        } else {
            const bool tracking = p.phase == Phase::active || p.phase == Phase::lunge;
            if (tracking) p.yaw = TurnToward(p.yaw, DesiredYaw(p, harry.location) & 0xFFFF, p.rotation_rate * dt);
            const Vec3 forward{std::cos(Radians(p.yaw)), std::sin(Radians(p.yaw)), 0};
            p.close_timer += dt;
            if (p.close_timer >= kCloseCheckPeriod) {
                p.close_timer = 0;
                if (!Wilting(p.phase) && !Stunned(p.phase)) {
                    const auto mouth = Add(p.location, Add(Scale(forward, p.collision_radius + (p.idle_radius + p.idle_distance) * p.draw_scale),
                                                         {0, 0, 20 * p.draw_scale}));
                    if (Distance(mouth, harry.location) < p.idle_radius * p.draw_scale && reach(p.location, harry.location))
                        damage(p, p.damage);
                }
            }
            if (p.phase == Phase::active) {
                p.wait_timer += dt;
                if (p.idle_request) {
                    p.idle_request = false;
                    Handle(index, report);
                    continue;
                }
                const float period = p.timing[p.timing_index][0];
                if (p.wait_timer > period) {
                    p.wait_timer -= period;
                    if (p.wait_timer >= period) p.wait_timer = 0;
                    p.phase = Phase::lunge;
                    p.phase_time = 0;
                    p.hit_checked = false;
                    p.anim_speed = p.timing[p.timing_index][1] == 0 ? 1.0F : p.timing[p.timing_index][1];
                    report.sounds.push_back({p.size == Size::small ? "vt_small_attack" + std::to_string(1 + Random(5))
                                                                   : "vt_big_attack" + std::to_string(1 + Random(3)), p.actor});
                }
                continue;
            }
            if (p.phase == Phase::lunge) {
                p.wait_timer += dt;
                if (!p.hit_checked && p.phase_time >= p.head_extend / p.anim_speed) {
                    p.hit_checked = true;
                    const auto v2 = Add(Scale(forward, p.attack_distance * p.draw_scale), {0, 0, 25 * p.draw_scale});
                    const float radius = p.attack_radius * p.draw_scale;
                    const auto far = Add(p.location, v2), near = Add(p.location, Scale(v2, 0.6F));
                    if ((Distance(far, harry.location) < radius && reach(p.location, far)) ||
                        (Distance(near, harry.location) < radius && reach(p.location, near)))
                        damage(p, p.damage);
                }
                if (p.phase_time >= LungeEnd(p)) {
                    p.timing_index = (p.timing_index + 1) % 6;
                    if (p.timing_index > 0 && p.timing[p.timing_index][1] == 0) p.timing_index = 0;
                    p.phase = Phase::active;
                    p.phase_time = 0;
                }
                continue;
            }
        }
        // Wilt / stun sequence (VT1 plays only 'idle', so its clip times come from SetClips).
        switch (p.phase) {
        case Phase::wilt_down:
            if (p.phase_time >= p.clips.stun) {
                p.phase_time -= p.clips.stun;
                p.collision = false;
                p.phase = Phase::wilted;
            }
            break;
        case Phase::stun_down:
            if (p.phase_time >= p.clips.stun) {
                p.phase_time -= p.clips.stun;
                p.stun_timer = p.stun_time;
                p.phase = Phase::stunned;
            }
            break;
        case Phase::wilted:
        case Phase::stunned:
            while (p.phase_time >= kStunSleep && (p.phase == Phase::wilted || p.phase == Phase::stunned)) {
                p.phase_time -= kStunSleep;
                p.stun_timer -= kStunSleep;
                if (p.stun_timer <= 0) p.phase = p.phase == Phase::wilted ? Phase::wilt_up : Phase::stun_up;
            }
            if (p.phase == Phase::wilt_up || p.phase == Phase::stun_up) p.phase_time = 0;
            break;
        case Phase::wilt_up:
        case Phase::stun_up:
            if (p.phase_time >= p.clips.wakeup) {
                if (p.phase == Phase::wilt_up) p.collision = true;
                p.phase = Phase::active;
                p.phase_time = 0;
            }
            break;
        case Phase::active:
        case Phase::lunge:
            break;
        }
    }
    return report;
}

Pose Field::PoseOf(std::int32_t actor) const {
    const auto* p = Find(actor);
    if (!p) return {};
    const bool root = p->body == Body::root;
    switch (p->phase) {
    case Phase::active: return {p->idle_clip, p->phase_time, true};
    case Phase::lunge: return {"attack", p->phase_time * p->anim_speed, true};
    case Phase::wilt_down:
    case Phase::stun_down: return {root ? p->idle_clip : "stun", p->phase_time, false};
    case Phase::wilted:
    case Phase::stunned: return {root ? p->idle_clip : "stunned", p->phase_time, true};
    case Phase::wilt_up:
    case Phase::stun_up: return {root ? p->idle_clip : "wakeup", p->phase_time, false};
    }
    return {};
}

std::string Field::Save() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "VT1 " << seed_ << ' ' << plants_.size();
    for (const auto& p : plants_) {
        const unsigned flags = (p.first_hit ? 1U : 0U) | (p.idle_request ? 2U : 0U) | (p.hit_checked ? 4U : 0U) | (p.collision ? 8U : 0U);
        out << ' ' << p.actor << ' ' << static_cast<unsigned>(p.phase) << ' ' << p.phase_time << ' ' << p.stun_timer << ' '
            << p.wait_timer << ' ' << p.close_timer << ' ' << p.anim_speed << ' ' << p.yaw << ' ' << p.timing_index << ' ' << flags;
    }
    return out.str();
}

bool Field::Restore(std::string_view text) {
    if (text.empty() || text.size() > kMaximumSave) return false;
    std::istringstream in{std::string(text)};
    in.imbue(std::locale::classic());
    std::string magic;
    std::uint32_t seed = 0;
    std::size_t count = 0;
    if (!(in >> magic >> seed >> count) || magic != "VT1" || count != plants_.size()) return false;
    auto next = plants_;
    for (auto& p : next) {
        std::int32_t actor = 0, yaw = 0;
        unsigned phase = 0, flags = 0;
        if (!(in >> actor >> phase >> p.phase_time >> p.stun_timer >> p.wait_timer >> p.close_timer >> p.anim_speed >> yaw >>
              p.timing_index >> flags) || actor != p.actor || phase > static_cast<unsigned>(Phase::stun_up) || flags > 15 ||
            p.timing_index >= 6 || yaw < 0 || yaw > 0xFFFF)
            return false;
        if (!Finite(p.phase_time, 3600) || p.phase_time < 0 || !Finite(p.stun_timer, 3600) || !Finite(p.wait_timer, 3600) ||
            !Finite(p.close_timer, 1) || p.close_timer < 0 || !Finite(p.anim_speed, 10) || p.anim_speed <= 0)
            return false;
        p.phase = static_cast<Phase>(phase);
        if (p.body == Body::root && p.phase == Phase::lunge) return false;
        p.yaw = yaw;
        p.first_hit = (flags & 1U) != 0;
        p.idle_request = (flags & 2U) != 0;
        p.hit_checked = (flags & 4U) != 0;
        p.collision = (flags & 8U) != 0;
    }
    in >> std::ws;
    if (!in.eof()) return false;
    plants_ = std::move(next);
    seed_ = seed;
    return true;
}

}  // namespace hpvr::quest::tentacula
