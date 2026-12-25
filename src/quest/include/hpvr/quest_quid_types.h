#pragma once

// Shared value types for the Quidditch match runtime (map 13 Lev2_Quid1 and
// the later Lev3_Quid2 / Quid_* / FlyKeys configurations). Everything in the
// quidditch modules works in Unreal units (uu) and Unreal axes (x, y, z with
// z up) so that authored constants (radii, speeds) can be used unchanged.
// The Android glue converts to meters with kMetersPerUnrealUnit.
//
// No original script text is reproduced.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace hpvr::quest::quidditch {

using Vec3 = std::array<float, 3>;

inline constexpr float kRotationUnitsPerDegree = 65536.0F / 360.0F;
inline constexpr float kPi = 3.14159265358979323846F;

[[nodiscard]] inline Vec3 Add(const Vec3& a, const Vec3& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
[[nodiscard]] inline Vec3 Sub(const Vec3& a, const Vec3& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
[[nodiscard]] inline Vec3 Scale(const Vec3& a, float s) { return {a[0] * s, a[1] * s, a[2] * s}; }
[[nodiscard]] inline float Dot(const Vec3& a, const Vec3& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
[[nodiscard]] inline float Length(const Vec3& a) { return std::sqrt(Dot(a, a)); }
[[nodiscard]] inline float Distance(const Vec3& a, const Vec3& b) { return Length(Sub(a, b)); }
[[nodiscard]] inline bool Finite(const Vec3& a) {
    return std::isfinite(a[0]) && std::isfinite(a[1]) && std::isfinite(a[2]);
}
[[nodiscard]] inline Vec3 Normalize(const Vec3& a, const Vec3& fallback = {1, 0, 0}) {
    const float length = Length(a);
    if (!std::isfinite(length) || length < 1.0e-6F) return fallback;
    return Scale(a, 1.0F / length);
}
[[nodiscard]] inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) {
    return {a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t};
}

// Unreal rotator helpers (yaw about z, pitch toward +z), radians.
[[nodiscard]] inline Vec3 DirectionFromYawPitch(float yaw, float pitch) {
    return {std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
}
[[nodiscard]] inline float YawOf(const Vec3& d) { return std::atan2(d[1], d[0]); }
[[nodiscard]] inline float PitchOf(const Vec3& d) {
    return std::atan2(d[2], std::sqrt(d[0] * d[0] + d[1] * d[1]));
}
[[nodiscard]] inline float WrapAngle(float radians) {
    if (!std::isfinite(radians)) return 0;
    radians = std::fmod(radians + kPi, 2 * kPi);
    if (radians < 0) radians += 2 * kPi;
    return radians - kPi;
}
[[nodiscard]] inline float RotationUnitsToRadians(float units) { return units * (2 * kPi / 65536.0F); }

// Deterministic generator so tests and replays are reproducible. FRand() is in
// [0, 1); Rand(n) is in [0, n) like UnrealScript.
struct Random {
    std::uint32_t state = 0x9E3779B9U;
    explicit Random(std::uint32_t seed = 0x9E3779B9U) : state(seed ? seed : 0x9E3779B9U) {}
    std::uint32_t NextBits() {
        state ^= state << 13U;
        state ^= state >> 17U;
        state ^= state << 5U;
        return state;
    }
    float FRand() { return static_cast<float>(NextBits() >> 8U) / 16777216.0F; }
    int Rand(int n) {
        if (n <= 0) return 0;
        return static_cast<int>(NextBits() % static_cast<std::uint32_t>(n));
    }
};

// Hub2 house/team enums (order matters: it matches the authored byte values).
enum class House : std::uint8_t { Gryffindor = 0, Ravenclaw = 1, Hufflepuff = 2, Slytherin = 3, Neutral = 4 };
enum class Team : std::uint8_t { Gryffindor = 0, Opponent = 1, Neutral = 2 };

// QuidCommentator comment slots in authored order (QC_None == 0).
enum class Comment : std::uint8_t {
    None, HasQuaffle, Scores, WinsSlyth, WinsAgain, WinsMatch, WinsCup, TheresTheSnitch,
    HereComesSeeker, ClosingOnSnitch, ClosingOnSnitch2, ReachingForSnitch, MissedSnitch,
    CaughtSnitch, DontGiveUp, BludgerPursuit, BludgerPursuitMulti, BludgerMiss, BludgerHit,
    HitNearDeath, HitDying, Dying, Dead, ReturnToFlight, KeeperDives, Block, Foul, Positive,
    SigningOff, Count
};
inline constexpr std::size_t kCommentCount = static_cast<std::size_t>(Comment::Count);

[[nodiscard]] inline std::string Fold(std::string_view value) {
    std::string result(value);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return result;
}

} // namespace hpvr::quest::quidditch
