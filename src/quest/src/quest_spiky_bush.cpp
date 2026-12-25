#include "hpvr/quest_inc_b_spiky_bush.h"

#include "hpvr/quest_census_props.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <numbers>
#include <sstream>

namespace hpvr::quest::spiky {
namespace {
constexpr std::size_t kMaximumBushes = 256;
constexpr std::size_t kMaximumSpikes = 512;
constexpr std::size_t kMaximumSave = 65536;
constexpr float kWiltSoundDelay = 1;
bool Finite(float v, float limit = 1.0e6F) { return std::isfinite(v) && std::abs(v) <= limit; }
bool Touches(const Vec3& spike, const Harry& harry) {
    return std::hypot(spike[0] - harry.location[0], spike[1] - harry.location[1]) < harry.radius + 1 &&
        std::abs(spike[2] - harry.location[2]) < harry.height + 1;
}
}  // namespace

bool Field::Load(const wand::Hp1ActorVisualCensus& source, const Settings& settings) {
    if (source.status != wand::Hp1ProfileStatus::ok) return false;
    if (!Finite(settings.zone_gravity, 10000) || !Finite(settings.range, 10000) || settings.range < 0 ||
        !Finite(settings.speed, 10000) || !Finite(settings.lift, 10000) || !Finite(settings.maximum_age, 600) ||
        settings.maximum_age <= 0 || settings.volley == 0 || settings.volley > 64)
        return false;
    std::vector<Bush> bushes;
    for (const auto& a : source.actors) {
        if (census::Fold(a.qualified_class_name) != "hub2.spikybush") continue;
        if (a.actor_reference <= 0 || bushes.size() >= kMaximumBushes) return false;
        Bush b;
        b.actor = a.actor_reference;
        b.object_name = census::Fold(a.object_name);
        b.location = census::Location(a);
        b.yaw = a.rotation_units[1] & 0xFFFF;
        b.draw_scale = a.draw_scale_serialized ? a.draw_scale : 2.4F;
        b.radius = a.collision_radius_serialized ? a.collision_radius : 48.0F;
        b.height = a.collision_height_serialized ? a.collision_height : 48.0F;
        if (!Finite(b.draw_scale, 100) || b.draw_scale <= 0 || !Finite(b.radius, 10000) || b.radius < 0 ||
            !Finite(b.height, 10000) || b.height < 0)
            return false;
        bushes.push_back(std::move(b));
    }
    bushes_ = std::move(bushes);
    spikes_.clear();
    settings_ = settings;
    seed_ = 0x9E3779B9U;
    for (auto& b : bushes_) b.timer = static_cast<float>(Random(2));
    return true;
}

void Field::SetClipDurations(std::int32_t actor, float idle, float wither) {
    for (auto& b : bushes_) if (b.actor == actor) {
        b.idle_duration = std::isfinite(idle) && idle > 0 && idle < 60 ? idle : 1;
        b.wither_duration = std::isfinite(wither) && wither > 0 && wither < 60 ? wither : 1;
    }
}

const Bush* Field::Find(std::int32_t actor) const {
    const auto found = std::ranges::find(bushes_, actor, &Bush::actor);
    return found == bushes_.end() ? nullptr : &*found;
}

bool Field::Alive(std::int32_t actor) const {
    const auto* b = Find(actor);
    return b && (b->phase == Phase::sleeping || b->phase == Phase::idling);
}

unsigned Field::Random(unsigned range) {
    seed_ = seed_ * 1664525U + 1013904223U;
    return range == 0 ? 0 : (seed_ >> 8U) % range;
}

void Field::Shoot(Bush& bush, const Harry& harry, Report& report) {
    Vec3 head = harry.location;
    head[2] += harry.height / 2;
    const float dx = head[0] - bush.location[0], dy = head[1] - bush.location[1], dz = head[2] - bush.location[2];
    // rotator(head - location).Pitch; the +3/4 turn on spawn and -3/4 turn in
    // BeginState cancel, and every spike's yaw is replaced by i*65536/N.
    const float pitch = std::atan2(dz, std::hypot(dx, dy));
    report.sounds.push_back({"spiky_bush_shootlots" + std::to_string(1 + Random(4)), bush.actor, bush.location});
    const unsigned count = settings_.volley;
    for (unsigned i = 0; i < count && spikes_.size() < kMaximumSpikes; ++i) {
        const float yaw = static_cast<float>(65536U / count * i) * 2 * std::numbers::pi_v<float> / 65536.0F;
        Spike s;
        s.owner = bush.actor;
        s.position = {bush.location[0], bush.location[1], bush.location[2] + bush.draw_scale * 3};
        s.velocity = {settings_.speed * std::cos(pitch) * std::cos(yaw), settings_.speed * std::cos(pitch) * std::sin(yaw),
                      settings_.speed * std::sin(pitch)};
        spikes_.push_back(s);
    }
}

void Field::Destroy(Bush& bush, const Harry& harry, Report& report) {
    Shoot(bush, harry, report);
    bush.phase = Phase::withering;
    bush.timer = 0;
    bush.wilt_sound = false;
    report.withered.push_back(bush.actor);
}

bool Field::Spell(std::int32_t actor, const Harry& harry, Report& report) {
    for (auto& b : bushes_) if (b.actor == actor) {
        if (!Alive(actor)) return false;
        Destroy(b, harry, report);
        return true;
    }
    return false;
}

bool Field::Bump(std::int32_t actor, const Harry& harry, Report& report) { return Spell(actor, harry, report); }

Report Field::Advance(float seconds, const Harry& harry, const WorldHit& world) {
    Report report;
    if (!std::isfinite(seconds) || seconds <= 0) return report;
    const float dt = std::min(seconds, 0.1F);
    for (auto& b : bushes_) {
        switch (b.phase) {
        case Phase::sleeping:
            b.timer -= dt;
            if (b.timer <= 0) { b.phase = Phase::idling; b.timer = 0; }
            break;
        case Phase::idling:
            b.timer += dt;
            if (b.timer >= b.idle_duration) {
                const float dx = b.location[0] - harry.location[0], dy = b.location[1] - harry.location[1],
                    dz = b.location[2] - harry.location[2];
                if (!harry.cutscene && std::sqrt(dx * dx + dy * dy + dz * dz) < settings_.range) Shoot(b, harry, report);
                b.phase = Phase::sleeping;
                b.timer = static_cast<float>(Random(2));
            }
            break;
        case Phase::withering:
            b.timer += dt;
            if (!b.wilt_sound && b.timer >= kWiltSoundDelay) {
                b.wilt_sound = true;
                report.sounds.push_back({"spiky_bush_wilt", b.actor, b.location});
            }
            if (b.timer >= b.wither_duration && b.wilt_sound) b.phase = Phase::withered;
            break;
        case Phase::withered:
            break;
        }
    }
    // Spikes: PHYS_Falling under zone gravity plus Lift; sub-stepped so a
    // 300 uu/s spike cannot skip over Harry's cylinder at low frame rates.
    const unsigned steps = static_cast<unsigned>(std::ceil(dt / 0.02F));
    const float h = dt / static_cast<float>(steps);
    for (unsigned step = 0; step < steps; ++step) {
        std::erase_if(spikes_, [&](Spike& s) {
            s.age += h;
            s.velocity[2] += (settings_.zone_gravity + settings_.lift) * h;
            const Vec3 from = s.position;
            for (unsigned i = 0; i < 3; ++i) s.position[i] += s.velocity[i] * h;
            if (world && world(from, s.position)) return true;
            if (!harry.cutscene && Touches(s.position, harry)) { ++report.spike_hits; return true; }
            return s.age >= settings_.maximum_age;
        });
    }
    return report;
}

Pose Field::PoseOf(std::int32_t actor) const {
    const auto* b = Find(actor);
    if (!b) return {};
    switch (b->phase) {
    case Phase::sleeping: return {"skspikybushmesh", "idle", b->idle_duration, false};
    case Phase::idling: return {"skspikybushmesh", "idle", b->timer, false};
    case Phase::withering: return {"skspikybushnothornsmesh", "wither", std::min(b->timer, b->wither_duration), false};
    case Phase::withered: return {"skspikybushnothornsmesh", "wither", b->wither_duration, false};
    }
    return {};
}

std::string Field::Save() const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(9) << "SPIKY1 " << seed_ << ' ' << bushes_.size();
    for (const auto& b : bushes_)
        out << ' ' << b.actor << ' ' << static_cast<unsigned>(b.phase) << ' ' << b.timer << ' ' << (b.wilt_sound ? 1 : 0);
    out << ' ' << spikes_.size();
    for (const auto& s : spikes_) {
        out << ' ' << s.owner << ' ' << s.age;
        for (const float v : s.position) out << ' ' << v;
        for (const float v : s.velocity) out << ' ' << v;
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
    if (!(in >> magic >> seed >> count) || magic != "SPIKY1" || count != bushes_.size()) return false;
    auto bushes = bushes_;
    for (auto& b : bushes) {
        std::int32_t actor = 0;
        unsigned phase = 0, sound = 0;
        if (!(in >> actor >> phase >> b.timer >> sound) || actor != b.actor || phase > 3 || sound > 1 ||
            !Finite(b.timer, 3600) || b.timer < 0)
            return false;
        b.phase = static_cast<Phase>(phase);
        b.wilt_sound = sound != 0;
    }
    if (!(in >> count) || count > kMaximumSpikes) return false;
    std::vector<Spike> spikes(count);
    for (auto& s : spikes) {
        if (!(in >> s.owner >> s.age) || !Finite(s.age, 600) || s.age < 0 ||
            std::ranges::none_of(bushes, [&](const Bush& b) { return b.actor == s.owner; }))
            return false;
        for (auto& v : s.position) if (!(in >> v) || !Finite(v)) return false;
        for (auto& v : s.velocity) if (!(in >> v) || !Finite(v, 100000)) return false;
    }
    in >> std::ws;
    if (!in.eof()) return false;
    bushes_ = std::move(bushes);
    spikes_ = std::move(spikes);
    seed_ = seed;
    return true;
}

}  // namespace hpvr::quest::spiky
