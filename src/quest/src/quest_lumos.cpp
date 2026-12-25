#include "hpvr/quest_lumos.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace hpvr::quest::lumos {
namespace {
constexpr std::size_t kSamples = 64;
constexpr float kMetersPerUnrealUnit = .02F;
using Point = std::array<double, 2>;
using Shape = std::array<Point, kSamples>;

// Arc-length resampling; rejects non-finite, tiny or collinear input.
bool Resample(std::span<const std::array<float, 2>> input, Shape* output) {
    if (input.size() < 3 || input.size() > 16384) return false;
    double length = 0;
    for (std::size_t i = 0; i < input.size(); ++i) {
        for (const float value : input[i])
            if (!std::isfinite(value) || std::abs(value) > 10000.0F) return false;
        if (i) length += std::hypot(double(input[i][0]) - input[i - 1][0], double(input[i][1]) - input[i - 1][1]);
    }
    if (length < .02) return false;
    std::size_t segment = 1;
    double traversed = 0;
    for (std::size_t i = 0; i < kSamples; ++i) {
        const double wanted = length * double(i) / double(kSamples - 1);
        for (;;) {
            const auto& a = input[segment - 1];
            const auto& b = input[segment];
            const double edge = std::hypot(double(b[0]) - a[0], double(b[1]) - a[1]);
            if (segment + 1 == input.size() || traversed + edge >= wanted) {
                const double t = edge > 1e-12 ? std::clamp((wanted - traversed) / edge, 0.0, 1.0) : 0;
                (*output)[i] = {a[0] + (double(b[0]) - a[0]) * t, a[1] + (double(b[1]) - a[1]) * t};
                break;
            }
            traversed += edge;
            ++segment;
        }
    }
    return true;
}

// Centre on the centroid and scale to unit RMS radius.
bool Normalize(Shape& shape) {
    Point center{};
    for (const auto& p : shape) { center[0] += p[0] / kSamples; center[1] += p[1] / kSamples; }
    double energy = 0, xx = 0, yy = 0, xy = 0;
    for (auto& p : shape) {
        p[0] -= center[0]; p[1] -= center[1];
        xx += p[0] * p[0]; yy += p[1] * p[1]; xy += p[0] * p[1];
    }
    energy = xx + yy;
    if (energy < 1e-10 || xx * yy - xy * xy < energy * energy * 1e-4) return false;
    const double scale = 1.0 / std::sqrt(energy / kSamples);
    for (auto& p : shape) { p[0] *= scale; p[1] *= scale; }
    return true;
}

double Cross(const Point& o, const Point& a, const Point& b) {
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

double HullArea(const Shape& shape) {
    std::array<Point, kSamples> sorted = shape;
    std::ranges::sort(sorted, [](const Point& a, const Point& b) { return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]); });
    std::array<Point, 2 * kSamples> hull{};
    std::size_t k = 0;
    for (const auto& p : sorted) {
        while (k >= 2 && Cross(hull[k - 2], hull[k - 1], p) <= 0) --k;
        hull[k++] = p;
    }
    for (std::size_t i = kSamples - 1, lower = k + 1; i-- > 0;) {
        while (k >= lower && Cross(hull[k - 2], hull[k - 1], sorted[i]) <= 0) --k;
        hull[k++] = sorted[i];
    }
    double area = 0;
    for (std::size_t i = 0; i + 1 < k; ++i) area += hull[i][0] * hull[i + 1][1] - hull[i + 1][0] * hull[i][1];
    return std::abs(area) * .5;
}

double PolygonArea(const Shape& shape) {
    double area = 0;
    for (std::size_t i = 0; i < kSamples; ++i) {
        const auto& a = shape[i];
        const auto& b = shape[(i + 1) % kSamples];
        area += a[0] * b[1] - b[0] * a[1];
    }
    return std::abs(area) * .5;
}

// Best rigid (rotation, optional mirror) RMS between two unit-RMS closed
// contours over every seam and both traversal directions.
double OrderedFit(const Shape& drawn, const Shape& pattern) {
    double best = std::numeric_limits<double>::infinity();
    for (const bool mirror : {false, true}) for (const bool reverse : {false, true}) {
        for (std::size_t seam = 0; seam < kSamples; ++seam) {
            double dot = 0, cross = 0;
            const auto at = [&](std::size_t i) {
                const std::size_t index = (seam + (reverse ? kSamples - i : i)) % kSamples;
                Point p = drawn[index];
                if (mirror) p[0] = -p[0];
                return p;
            };
            for (std::size_t i = 0; i < kSamples; ++i) {
                const auto a = at(i);
                const auto& b = pattern[i];
                dot += a[0] * b[0] + a[1] * b[1];
                cross += a[0] * b[1] - a[1] * b[0];
            }
            const double magnitude = std::hypot(dot, cross);
            const double c = magnitude > 1e-12 ? dot / magnitude : 1, s = magnitude > 1e-12 ? cross / magnitude : 0;
            double error = 0;
            for (std::size_t i = 0; i < kSamples; ++i) {
                const auto a = at(i);
                const double x = a[0] * c - a[1] * s - pattern[i][0];
                const double y = a[0] * s + a[1] * c - pattern[i][1];
                error += x * x + y * y;
            }
            best = std::min(best, std::sqrt(error / kSamples));
        }
    }
    return best;
}

// Acceptance window. Calibrated by quest_lumos_tests (synthetic crescents and,
// with owned data, the five retail templates). Crescents: solidity 0.39-0.62,
// fit to the retail LumosPattern <= 0.25 (retail itself 0.51 / 0). Retail
// AlohoPattern 0.77 / 0.55 and IncendioPattern 0.74 / 0.50 fail both tests;
// Flip/Lev are open strokes. The fit also rejects multi-notch closed scribbles.
constexpr float kMaximumClosure = .30F;
constexpr float kMinimumSolidity = .15F;
constexpr float kMaximumSolidity = .70F;
constexpr float kMaximumFitError = .42F;

float Random(std::uint64_t serial, unsigned index, unsigned salt) {
    std::uint32_t n = index * 747796405U + salt * 2891336453U + static_cast<std::uint32_t>(serial ^ (serial >> 32));
    n = ((n >> ((n >> 28U) + 4U)) ^ n) * 277803737U;
    n = (n >> 22U) ^ n;
    return float(n & 0xffffffU) / 16777216.0F;
}
}  // namespace

// ---- Flight ----------------------------------------------------------------
FlightState BeginFlight(const FlightConfig& config) {
    FlightState state;
    state.speed_uu = config.speed_uu;
    return state;
}

void AdvanceFlight(FlightState& state, float seconds, bool locked, const FlightConfig& config) {
    if (state.expired || !std::isfinite(seconds) || seconds <= 0) return;
    const bool reaches_end = seconds >= config.lifespan_s - state.age_s;
    float remaining = std::min(seconds, config.lifespan_s - state.age_s);
    if (remaining <= 0) { state.expired = true; return; }
    while (remaining > 0) {
        float h = std::min(remaining, 1.0F / 240.0F);
        // The first Timer tick replaces the launch thrust with the homing pull.
        if (locked && state.age_s < config.timer_s) h = std::min(h, config.timer_s - state.age_s);
        const float accel = locked && state.age_s >= config.timer_s ? config.homing_accel_uu : config.launch_accel_uu;
        const float start = state.speed_uu;
        state.speed_uu = std::min(config.max_speed_uu, start + accel * h);
        state.distance_uu += .5F * (start + state.speed_uu) * h;
        state.age_s += h;
        remaining -= h;
        if (h <= 0) break;
    }
    if (reaches_end || state.age_s >= config.lifespan_s) { state.age_s = config.lifespan_s; state.expired = true; }
}

float FlightRangeUnreal(bool locked, const FlightConfig& config) {
    auto state = BeginFlight(config);
    AdvanceFlight(state, config.lifespan_s + 1, locked, config);
    return state.distance_uu;
}

float FlightSecondsToDistance(float distance_uu, bool locked, const FlightConfig& config) {
    if (!std::isfinite(distance_uu) || distance_uu < 0) return -1;
    if (distance_uu == 0) return 0;
    auto state = BeginFlight(config);
    while (!state.expired) {
        const auto before = state;
        AdvanceFlight(state, 1.0F / 240.0F, locked, config);
        if (state.distance_uu >= distance_uu) {
            const float span = state.distance_uu - before.distance_uu;
            const float t = span > 0 ? (distance_uu - before.distance_uu) / span : 0;
            return before.age_s + (state.age_s - before.age_s) * t;
        }
        if (state.age_s <= before.age_s) break;
    }
    return -1;
}

// ---- Sounds ----------------------------------------------------------------
std::string_view Incantation(bool sneaking, std::uint32_t random) {
    static constexpr std::array<std::string_view, 4> normal{"lumos6", "lumos7", "lumos8", "Spells12"};
    return sneaking ? std::string_view{"QSpells13_q"} : normal[random % normal.size()];
}

std::span<const std::string_view> GameplaySounds() {
    static constexpr std::array<std::string_view, 6> sounds{
        "lumos6", "lumos7", "lumos8", "Spells12", "QSpells13_q", kGargoyleGrowl};
    return sounds;
}

// ---- Particles ---------------------------------------------------------------
std::vector<OriginalSpellParticle> BuildLumosSpellParticles(
    const std::array<float, 3>& origin, const std::array<float, 3>& direction,
    float elapsed_s, float flight_s, float flight_distance_m, bool impact, std::uint64_t serial) {
    std::vector<OriginalSpellParticle> out;
    if (!std::isfinite(elapsed_s) || !std::isfinite(flight_s) || !std::isfinite(flight_distance_m) ||
        elapsed_s < 0 || flight_s < 0 || flight_distance_m < 0 || elapsed_s > 3600 || flight_s > 3600 ||
        flight_distance_m > 10000) return out;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!std::isfinite(origin[axis]) || !std::isfinite(direction[axis]) ||
            std::abs(origin[axis]) > 1.0e6F || std::abs(direction[axis]) > 1.01F) return out;
    out.reserve(128 + kLumosHit.max_particles);
    const auto start = Rgb(kLumosFly.color_start), end = Rgb(kLumosFly.color_end);
    const auto hit_start = Rgb(kLumosHit.color_start), hit_end = Rgb(kLumosHit.color_end);
    const auto emit = [&](unsigned id, float age, const ParticleClass& cls, const std::array<float, 3>& at,
                          const std::array<float, 3>& c0, const std::array<float, 3>& c1) {
        const float life = cls.lifetime_s + cls.lifetime_range_s * Random(serial, id, 1);
        if (age < 0 || age >= life) return;
        const float z = Random(serial, id, 7) * 2 - 1, angle = Random(serial, id, 8) * 6.283185307F;
        const float radius = std::sqrt(std::max(0.0F, 1 - z * z));
        const std::array<float, 3> velocity{radius * std::cos(angle), z, radius * std::sin(angle)};
        const float speed = cls.speed_uu * kMetersPerUnrealUnit;
        const float lift = .5F * cls.attraction_z_uu * kMetersPerUnrealUnit * age * age;
        OriginalSpellParticle p;
        for (unsigned axis = 0; axis < 3; ++axis) {
            const float jitter = (Random(serial, id, 20 + axis) - .5F) * cls.source_uu[axis] * kMetersPerUnrealUnit;
            p.center[axis] = at[axis] + jitter + velocity[axis] * speed * age;
        }
        p.center[1] += lift;
        const float phase = age / life;
        const float size = cls.size_uu + cls.size_range_uu * Random(serial, id, 2);
        const float scale = cls.end_scale + cls.end_scale_range * Random(serial, id, 3);
        p.size = kMetersPerUnrealUnit * size * (1 + (scale - 1) * phase);
        for (unsigned axis = 0; axis < 3; ++axis) p.color[axis] = c0[axis] + (c1[axis] - c0[axis]) * phase;
        p.color[3] = std::min(1.0F, age / .1F) * (1 - phase);
        p.rotation = Random(serial, id, 4) * 6.283185307F + age * (-2 + 4 * Random(serial, id, 5));
        out.push_back(p);
    };
    const float rate = kLumosFly.rate;
    const float flown = std::min(elapsed_s, flight_s);
    const int last = static_cast<int>(std::floor(flown * rate));
    // The scene's spell vertex buffer holds kMaxSpellParticles sprites; the
    // Lumos_hit burst keeps its retail 80, so a hit trims the oldest trail.
    const int trail = static_cast<int>(kMaxSpellParticles) - (impact ? static_cast<int>(kLumosHit.max_particles) : 50);
    for (int i = std::max(0, last - trail + 1); i <= last; ++i) {
        const float born = float(i) / rate;
        const float along = flight_s > 0 ? flight_distance_m * std::min(1.0F, born / flight_s) : 0;
        std::array<float, 3> at{};
        for (unsigned axis = 0; axis < 3; ++axis) at[axis] = origin[axis] + direction[axis] * along;
        emit(static_cast<unsigned>(i), elapsed_s - born, kLumosFly, at, start, end);
    }
    if (impact) {
        std::array<float, 3> at{};
        for (unsigned axis = 0; axis < 3; ++axis) at[axis] = origin[axis] + direction[axis] * flight_distance_m;
        for (unsigned i = 0; i < kLumosHit.max_particles; ++i)
            emit(10000 + i, elapsed_s - flight_s - float(i) / kLumosHit.rate, kLumosHit, at, hit_start, hit_end);
    }
    return out;
}

// ---- Gesture -----------------------------------------------------------------
ContourShape DescribeContour(std::span<const std::array<float, 2>> drawn,
                             std::span<const std::array<float, 2>> pattern) {
    ContourShape result;
    Shape a{}, b{};
    if (!Resample(drawn, &a)) return result;
    Point low{1e20, 1e20}, high{-1e20, -1e20};
    for (const auto& p : a) for (unsigned axis = 0; axis < 2; ++axis) {
        low[axis] = std::min(low[axis], p[axis]);
        high[axis] = std::max(high[axis], p[axis]);
    }
    const double diagonal = std::hypot(high[0] - low[0], high[1] - low[1]);
    if (diagonal < 1e-6) return result;
    result.closure = static_cast<float>(std::hypot(a.front()[0] - a.back()[0], a.front()[1] - a.back()[1]) / diagonal);
    const double hull = HullArea(a);
    if (hull < diagonal * diagonal * 1e-4) return result;
    result.solidity = static_cast<float>(std::clamp(PolygonArea(a) / hull, 0.0, 1.0));
    if (!Normalize(a)) return result;
    result.valid = true;
    if (!pattern.empty() && Resample(pattern, &b) && Normalize(b)) result.fit_error = static_cast<float>(OrderedFit(a, b));
    return result;
}

GestureShapeMatch CompareGameplayLumosShape(std::span<const std::array<float, 2>> drawn,
                                           std::span<const std::array<float, 2>> pattern) {
    // The template itself must be a closed crescent, or nothing can match.
    const auto reference = DescribeContour(pattern, {});
    if (!reference.valid || reference.closure > kMaximumClosure ||
        reference.solidity < kMinimumSolidity || reference.solidity > kMaximumSolidity) return {};
    const auto shape = DescribeContour(drawn, pattern);
    if (!shape.valid) return {};
    const bool crescent = shape.closure <= kMaximumClosure &&
        shape.solidity >= kMinimumSolidity && shape.solidity <= kMaximumSolidity &&
        shape.fit_error <= kMaximumFitError;
    return {true, crescent ? 1.0F : 0.0F};
}

}  // namespace hpvr::quest::lumos
