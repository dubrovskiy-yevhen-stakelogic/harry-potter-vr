#include "hpvr/quest_fire1_fire_crab.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

namespace hpvr::quest::firecrab {
namespace {
using namespace fire1::census;
constexpr std::size_t kMaximumCrabs = 64;
constexpr std::size_t kMaximumBolts = 128;
constexpr float kPi = 3.14159265358979323846F;
constexpr float kSubStep = 0.05F;

bool Visible(const Probes& probes, const Vec3& from, const Vec3& to) {
    return !probes.line_of_sight || probes.line_of_sight(from, to);
}
}  // namespace

bool Pack::Load(const wand::Hp1ActorVisualCensus& census, const Tuning& tuning) {
    if (census.status != wand::Hp1ProfileStatus::ok || !(tuning.bolt_speed > 0) || !(tuning.time_on_back >= 0)) return false;
    Pack pack;
    pack.tuning_ = tuning;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hog2.firecrab") continue;
        const auto location = Location(actor);
        if (actor.actor_reference <= 0 || !Finite(location) || pack.crabs_.size() >= kMaximumCrabs) return false;
        Crab crab;
        crab.actor = actor.actor_reference;
        crab.home = crab.position = location;
        crab.yaw = static_cast<float>(actor.rotation_units[1]) * (2 * kPi / 65536.0F);
        crab.size = static_cast<std::uint8_t>(std::min<std::uint32_t>(Integer(actor, "eCrabSize", 1, 255), 2));
        crab.hits_to_flip = crab.hits_left = crab.size + 1U;
        // stateAsleep is the editable sleeping state; any other start uses the
        // PatrolForHarry fire timer.
        crab.state = Fold(actor.initial_state) == "patrolforharry" ? State::patrol : State::asleep;
        crab.look_for_harry = true;
        pack.crabs_.push_back(crab);
    }
    // PostBeginPlay: TimeUntilNextFire = FRand() (deterministic here).
    for (auto& crab : pack.crabs_) crab.fire_timer = pack.random_.Unit();
    pack.loaded_ = true;
    *this = std::move(pack);
    return true;
}

const Crab* Pack::Find(std::int32_t actor) const {
    const auto found = std::ranges::find(crabs_, actor, &Crab::actor);
    return found == crabs_.end() ? nullptr : &*found;
}
bool Pack::IsCrab(std::int32_t actor) const { return Find(actor) != nullptr; }
bool Pack::Targetable(std::int32_t actor) const {
    const auto* crab = Find(actor);
    return crab && crab->alive();
}

bool Pack::Flipendo(std::int32_t actor, const Vec3& player, std::vector<WorldSound>* sounds) {
    const auto found = std::ranges::find(crabs_, actor, &Crab::actor);
    if (!loaded_ || found == crabs_.end() || !found->alive() || !Finite(player)) return false;
    auto& crab = *found;
    if (sounds) sounds->push_back({random_.Below(2) ? "firecrab_sfx.fire_crab_hit_02" : "firecrab_sfx.fire_crab_hit_01", crab.position});
    if (crab.state == State::flipped) {
        Vec3 away{crab.position[0] - player[0], crab.position[1] - player[1], 0};
        const float length = std::hypot(away[0], away[1]);
        if (length > 0.001F) { away[0] /= length; away[1] /= length; }
        Vec3 direction{crab.slide_direction[0] + away[0], crab.slide_direction[1] + away[1], 0};
        const float combined = std::hypot(direction[0], direction[1]);
        crab.slide_direction = combined > 0.001F ? Vec3{direction[0] / combined, direction[1] / combined, 0} : away;
        crab.slide_speed += tuning_.slide_boost;
        crab.flip = FlipPhase::over;
        crab.timer = tuning_.flip_over_clip;
        return true;
    }
    if (crab.hits_left > 0) --crab.hits_left;
    if (crab.hits_left == 0) {
        crab.hits_left = crab.hits_to_flip;
        crab.state = State::flipped;
        crab.flip = FlipPhase::over;
        crab.timer = tuning_.flip_over_clip;
    } else {
        crab.state = State::hit_by_spell;
        crab.timer = 2 * (tuning_.attack_clip + tuning_.throw_clip);
    }
    return true;
}

void Pack::Fire(Crab& crab, const Vec3& player, StepResult& result) {
    if (bolts_.size() >= kMaximumBolts) return;
    static constexpr std::array<const char*, 3> kBlast{
        "firecrab_sfx.fire_crab_blast_07", "firecrab_sfx.fire_crab_blast_08", "firecrab_sfx.fire_crab_blast_09"};
    result.sounds.push_back({kBlast[random_.Below(3)], crab.position});
    // The crab faces away, then turns 180 degrees for the cast: the bolt
    // leaves toward Harry with AdjustAim's fixed 12 degree pitch.
    const float yaw = std::atan2(player[1] - crab.position[1], player[0] - crab.position[0]);
    const float pitch = tuning_.bolt_pitch_degrees * kPi / 180.0F;
    Bolt bolt;
    bolt.owner = crab.actor;
    bolt.position = {crab.position[0], crab.position[1], crab.position[2] + tuning_.muzzle_height};
    bolt.velocity = {std::cos(pitch) * std::cos(yaw) * tuning_.bolt_speed, std::cos(pitch) * std::sin(yaw) * tuning_.bolt_speed,
                     std::sin(pitch) * tuning_.bolt_speed};
    bolts_.push_back(bolt);
}

StepResult Pack::Step(float seconds, const Vec3& player, const Probes& probes, bool cinematic) {
    StepResult result;
    if (!loaded_ || !std::isfinite(seconds) || seconds <= 0 || !Finite(player)) return result;
    float remaining = std::min(seconds, 1.0F);
    while (remaining > 0.000001F) {
        const float dt = std::min(remaining, kSubStep);
        remaining -= dt;
        for (auto& crab : crabs_) {
            if (!crab.alive()) continue;
            const float distance = Distance(crab.position, player);
            const bool visible = !cinematic && distance <= tuning_.sight_range && Visible(probes, crab.position, player);
            const auto attack = [&]() {
                crab.state = State::turning;
                crab.timer = 0.05F;
                result.sounds.push_back({"firecrab_sfx.fire_crab_seeharry", crab.position});
            };
            switch (crab.state) {
            case State::asleep:
                // Global Tick still runs the ranged fire timer while asleep.
                crab.fire_timer -= dt;
                if (crab.fire_timer < 0) {
                    if (distance < tuning_.attack_range && visible) {
                        crab.fire_timer = tuning_.attack_delay[crab.size] + 1.0F;
                        if (crab.look_for_harry) { attack(); break; }
                    } else crab.fire_timer = 2.0F;
                }
                crab.timer -= dt;
                if (crab.timer <= 0) {
                    crab.timer = 1.0F;
                    if (!cinematic && distance < tuning_.wake_distance) attack();
                }
                break;
            case State::patrol:
                crab.fire_timer -= dt;
                if (crab.fire_timer < 0) {
                    if (visible) {
                        crab.fire_timer = 4.0F + random_.Unit() * 3.0F;
                        if (crab.look_for_harry) attack();
                    } else crab.fire_timer = 2.0F + random_.Unit() * 2.0F;
                }
                break;
            case State::turning:
                crab.yaw = std::atan2(crab.position[1] - player[1], crab.position[0] - player[0]);
                crab.timer -= dt;
                if (crab.timer <= 0) {
                    crab.state = State::throwing;
                    crab.shots_left = random_.Below(4) == 0 ? 3 + random_.Below(2) : 1;
                    crab.shot_fired = false;
                    crab.timer = tuning_.attack_clip;
                }
                break;
            case State::throwing:
                crab.yaw = std::atan2(crab.position[1] - player[1], crab.position[0] - player[0]);
                crab.timer -= dt;
                if (crab.timer > 0) break;
                if (!crab.shot_fired) {
                    if (!cinematic) Fire(crab, player, result);
                    crab.shot_fired = true;
                    crab.timer = tuning_.throw_clip;
                } else if (--crab.shots_left > 0) {
                    crab.shot_fired = false;
                    crab.timer = tuning_.attack_clip;
                } else crab.state = State::patrol;
                break;
            case State::hit_by_spell:
                crab.timer -= dt;
                if (crab.timer <= 0) {
                    crab.fire_timer = tuning_.attack_delay[crab.size] + 1.0F;
                    crab.state = State::patrol;
                }
                break;
            case State::flipped: {
                if (crab.slide_speed > 0) {
                    const Vec3 next{crab.position[0] + crab.slide_direction[0] * crab.slide_speed * dt,
                                    crab.position[1] + crab.slide_direction[1] * crab.slide_speed * dt, crab.position[2]};
                    crab.position = next;
                    if (probes.ground) if (const auto floor = probes.ground(next); floor && std::isfinite(*floor))
                        crab.position[2] = *floor;
                    crab.slide_speed = std::max(0.0F, crab.slide_speed - tuning_.slide_decel * dt);
                }
                crab.timer -= dt;
                if (crab.timer > 0) break;
                if (crab.flip == FlipPhase::over) {
                    crab.flip = FlipPhase::on_back;
                    crab.timer = tuning_.time_on_back;
                    result.sounds.push_back({random_.Below(2) ? "firecrab_sfx.fire_crab_dazed_02" : "firecrab_sfx.fire_crab_dazed_01",
                                             crab.position});
                } else if (crab.flip == FlipPhase::on_back) {
                    crab.flip = FlipPhase::back;
                    crab.timer = tuning_.flip_back_clip;
                } else {
                    crab.fire_timer = tuning_.attack_delay[crab.size] + 1.0F;
                    crab.state = State::patrol;
                }
                break;
            }
            case State::destroyed:
                break;
            }
            // TakeDamage(ZonePain) destroys the crab.
            if (probes.pain_zone && probes.pain_zone(crab.position)) {
                crab.state = State::destroyed;
                result.destroyed.push_back(crab.actor);
            }
        }
        for (auto& bolt : bolts_) {
            bolt.age += dt;
            bolt.velocity[2] += tuning_.bolt_gravity * dt;
            const float s1 = std::hypot(bolt.velocity[0], bolt.velocity[1], bolt.velocity[2]);
            if (s1 > 0.0001F) {
                const float s2 = tuning_.bolt_terminal + (s1 - tuning_.bolt_terminal) / (1.0F + 10.0F * dt);
                for (auto& v : bolt.velocity) v *= s2 / s1;
            }
            const Vec3 from = bolt.position;
            for (unsigned axis = 0; axis < 3; ++axis) bolt.position[axis] += bolt.velocity[axis] * dt;
            // MoveActor sweeps: at 2000 uu/s a frame may step right over Harry.
            const float sx = bolt.position[0] - from[0], sy = bolt.position[1] - from[1], length2 = sx * sx + sy * sy;
            const float along = length2 > 0.0001F ?
                std::clamp(((player[0] - from[0]) * sx + (player[1] - from[1]) * sy) / length2, 0.0F, 1.0F) : 1.0F;
            const Vec3 closest{from[0] + sx * along, from[1] + sy * along, from[2] + (bolt.position[2] - from[2]) * along};
            const bool hit = !cinematic &&
                DistanceXY(closest, player) <= tuning_.bolt_radius + tuning_.player_radius &&
                std::abs(closest[2] - player[2]) <= tuning_.player_half_height + tuning_.bolt_radius;
            if (hit) {
                bolt.position = closest;
                result.damage += tuning_.bolt_damage;
                result.touches.push_back(bolt.position);
                result.sounds.push_back({"critters_sfx.firecrab_attack", bolt.position});
                bolt.age = tuning_.bolt_life + 1;
                continue;
            }
            if (probes.ground) if (const auto floor = probes.ground(bolt.position); floor && bolt.position[2] <= *floor)
                bolt.age = tuning_.bolt_life + 1;
        }
        std::erase_if(bolts_, [&](const Bolt& bolt) { return bolt.age > tuning_.bolt_life; });
    }
    return result;
}

const char* Pack::Clip(const Crab& crab) {
    switch (crab.state) {
    case State::asleep:
    case State::patrol:
    case State::turning: return "breath";
    case State::throwing: return crab.shot_fired ? "throwobject2" : "attack";
    case State::hit_by_spell: return "attack";
    case State::flipped: return crab.flip == FlipPhase::over ? "flipover" : crab.flip == FlipPhase::on_back ? "idleonback" : "flipback";
    case State::destroyed: return "";
    }
    return "breath";
}

std::string Pack::Save() const {
    if (!loaded_) return {};
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "FC1 " << random_.state << ' ' << crabs_.size();
    for (const auto& c : crabs_) {
        out << ' ' << c.actor << ' ' << static_cast<unsigned>(c.state) << ' ' << static_cast<unsigned>(c.flip) << ' '
            << c.hits_left << ' ' << c.shots_left << ' ' << c.shot_fired << ' ' << c.yaw << ' ' << c.timer << ' '
            << c.fire_timer << ' ' << c.slide_speed;
        for (const auto v : c.position) out << ' ' << v;
        for (const auto v : c.slide_direction) out << ' ' << v;
    }
    out << ' ' << bolts_.size();
    for (const auto& b : bolts_) {
        out << ' ' << b.owner << ' ' << b.age;
        for (const auto v : b.position) out << ' ' << v;
        for (const auto v : b.velocity) out << ' ' << v;
    }
    return out.str();
}

bool Pack::Restore(std::string_view state) {
    if (!loaded_ || state.empty() || state.size() > 65536) return false;
    std::istringstream in{std::string(state)};
    in.imbue(std::locale::classic());
    std::string magic;
    std::size_t count = 0;
    Pack next = *this;
    if (!(in >> magic >> next.random_.state >> count) || magic != "FC1" || count != crabs_.size() || next.random_.state == 0)
        return false;
    for (auto& c : next.crabs_) {
        std::int32_t actor = 0;
        unsigned kind = 0, flip = 0;
        if (!(in >> actor >> kind >> flip >> c.hits_left >> c.shots_left >> c.shot_fired >> c.yaw >> c.timer >> c.fire_timer >>
              c.slide_speed) || actor != c.actor || kind > 6 || flip > 2 || c.hits_left > c.hits_to_flip || c.shots_left > 8)
            return false;
        for (auto& v : c.position) in >> v;
        for (auto& v : c.slide_direction) in >> v;
        if (!in || !Finite(c.position) || !Finite(c.slide_direction) || !std::isfinite(c.yaw) || !std::isfinite(c.timer) ||
            !std::isfinite(c.fire_timer) || !std::isfinite(c.slide_speed) || c.slide_speed < 0) return false;
        c.state = static_cast<State>(kind);
        c.flip = static_cast<FlipPhase>(flip);
    }
    if (!(in >> count) || count > kMaximumBolts) return false;
    next.bolts_.clear();
    for (std::size_t i = 0; i < count; ++i) {
        Bolt b;
        if (!(in >> b.owner >> b.age) || !next.IsCrab(b.owner)) return false;
        for (auto& v : b.position) in >> v;
        for (auto& v : b.velocity) in >> v;
        if (!in || !Finite(b.position) || !Finite(b.velocity) || !std::isfinite(b.age)) return false;
        next.bolts_.push_back(b);
    }
    in >> std::ws;
    if (!in.eof()) return false;
    *this = std::move(next);
    return true;
}

}  // namespace hpvr::quest::firecrab
