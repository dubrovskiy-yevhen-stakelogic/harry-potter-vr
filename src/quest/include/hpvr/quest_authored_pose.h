#pragma once
// The one place that turns an authored Unreal transform into the scene.
//
// Axes. The scene is Unreal (x,y,z) -> (y, z, -x) in metres, minus PlayerStart,
// turned about +y by the PlayerStart yaw. The skeletal loader emits a mesh point
// p as (p.y, p.z, p.x); the retail renderer draws the same point at actor-local
// u = (p.x, -p.y, p.z). Putting both together, an actor of Rotation.Yaw t is
//   mesh (prop or character)        start_yaw + pi - t
//   heading of a -z forward (eye)   start_yaw - t
// The legacy start_yaw + t agrees with the first line only at a quarter turn and
// is wrong by |180 - 2t| elsewhere.
//
// Height. A mesh is drawn with its Mesh.Origin on Location (Mesh.Scale and
// DrawScale applied around it), whatever stands below: about 830 placed props of
// the 29 maps rest exactly on their floor that way, and sconces, torches, hanging
// plants and stacked furniture keep the height they were placed at.
// USkeletalMesh::GetMeshCoords of the owned Engine.dll adds one vertical shift
// (MeshAdjust) when bAlignBottom && bCollideWorld && Physics != PHYS_None and the
// actor does not collide by shape:
//   (Origin.Z - BoundingBox.Min.Z) * Scale.Z * DrawScale - (CollisionHeight + 2.5)
// so the reference pose's lowest point lands at Location.Z - CollisionHeight - 2.5.
// Props have no bCollideWorld; baseChar's `auto state patrol` starts PHYS_Walking,
// so ordinary cast stand on the floor below them.
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>

namespace hpvr::quest::authored_pose {
using Vec3 = std::array<float, 3>;
using Rotator = std::array<std::int32_t, 3>;  // pitch, yaw, roll (65536 per turn)
inline constexpr float kPi = 3.14159265358979323846F;
inline constexpr float kUnitsToRadians = 2 * kPi / 65536.0F;

[[nodiscard]] inline float MeshYaw(float start_yaw, float yaw_units) { return start_yaw + kPi - yaw_units * kUnitsToRadians; }
[[nodiscard]] inline float MeshYawRadians(float start_yaw, float unreal_yaw) { return start_yaw + kPi - unreal_yaw; }
[[nodiscard]] inline float HeadingYaw(float start_yaw, float yaw_units) { return start_yaw - yaw_units * kUnitsToRadians; }
// The head yaw that looks where a mesh drawn at `mesh_yaw` faces, and wrapped to +-pi.
[[nodiscard]] inline float HeadingOfMesh(float mesh_yaw) { return std::remainder(mesh_yaw - kPi, 2 * kPi); }
// A checkpoint written before every facing used MeshYaw holds the old rest yaw
// (start_yaw + t) of each actor that had not turned yet: read it as the new one.
[[nodiscard]] inline float MigrateRestYaw(float saved, float base_yaw, float start_yaw) {
    const auto same = [](float a, float b) { return std::abs(std::remainder(a - b, 2 * kPi)) < 0.0005F; };
    return !same(saved, base_yaw) && same(saved, 2 * start_yaw + kPi - base_yaw) ? base_yaw : saved;
}

// The rule above goes by value, so a new save must never hold that one value for an actor
// that really turned there: it is written a thousandth of a radian beside it.
[[nodiscard]] inline float SaveYaw(float yaw, float base_yaw, float start_yaw) {
    return MigrateRestYaw(yaw, base_yaw, start_yaw) == yaw ? yaw : yaw + 0.001F;
}

// Mesh point (loader order p.y, p.z, p.x) -> scene offset from the actor.
struct MeshPose {
    std::array<Vec3, 3> columns{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    [[nodiscard]] Vec3 Rotate(const Vec3& p) const {
        Vec3 out{};
        for (unsigned axis = 0; axis < 3; ++axis)
            out[axis] = columns[0][axis] * p[0] + columns[1][axis] * p[1] + columns[2][axis] * p[2];
        return out;
    }
};

namespace detail {
[[nodiscard]] inline Vec3 TurnY(const Vec3& p, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {c * p[0] + s * p[2], p[1], -s * p[0] + c * p[2]};
}
// Actor-local Unreal vector -> world, for a (pitch, yaw, roll) rotator.
[[nodiscard]] inline Vec3 ToWorld(const Vec3& u, const Rotator& r) {
    const float cp = std::cos(r[0] * kUnitsToRadians), sp = std::sin(r[0] * kUnitsToRadians);
    const float cy = std::cos(r[1] * kUnitsToRadians), sy = std::sin(r[1] * kUnitsToRadians);
    const float cr = std::cos(r[2] * kUnitsToRadians), sr = std::sin(r[2] * kUnitsToRadians);
    const Vec3 x{cp * cy, cp * sy, sp};
    const Vec3 y{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    const Vec3 z{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    return {u[0] * x[0] + u[1] * y[0] + u[2] * z[0], u[0] * x[1] + u[1] * y[1] + u[2] * z[1],
            u[0] * x[2] + u[1] * y[2] + u[2] * z[2]};
}
}  // namespace detail

// Full rotator: 19 placed props carry pitch or roll (thrown books, picks, flutes).
// Mesh.RotOrigin is applied to the mesh before the actor's own rotation.
[[nodiscard]] inline MeshPose MakeMeshPose(float start_yaw, const Rotator& rotation, const Rotator& mesh_rotation = {}) {
    MeshPose pose;
    for (unsigned axis = 0; axis < 3; ++axis) {
        Vec3 p{};
        p[axis] = 1;
        const Vec3 world = detail::ToWorld(detail::ToWorld({p[2], -p[0], p[1]}, mesh_rotation), rotation);
        pose.columns[axis] = detail::TurnY({world[1], world[2], -world[0]}, start_yaw);
    }
    return pose;
}

// Mesh.Origin / Mesh.Scale in loader order, metres per mesh unit already applied
// to the origin: a drawn point is Location + Rotate((p - pivot) * scale * DrawScale).
struct MeshFrame {
    Vec3 pivot{0, 0, 0};
    Vec3 scale{1, 1, 1};
    Rotator rotation{0, 0, 0};  // Mesh.RotOrigin (HProps.FluteMesh only)
    [[nodiscard]] Vec3 Place(const Vec3& p, float draw_scale) const {
        return {(p[0] - pivot[0]) * scale[0] * draw_scale, (p[1] - pivot[1]) * scale[1] * draw_scale,
                (p[2] - pivot[2]) * scale[2] * draw_scale};
    }
};
[[nodiscard]] inline MeshFrame MakeMeshFrame(const Vec3& mesh_origin, const Vec3& mesh_scale, float meters_per_unit,
                                              const Rotator& mesh_rotation = {}) {
    return {{mesh_origin[1] * meters_per_unit, mesh_origin[2] * meters_per_unit, mesh_origin[0] * meters_per_unit},
            {mesh_scale[1], mesh_scale[2], mesh_scale[0]}, mesh_rotation};
}

// Where retail draws a pawn whose Location is its anchor (it flies, or never
// leaves PHYS_None). nullopt: an ordinary walker, drawn standing on the floor.
struct PawnHeight {
    bool aligned = false;    // MeshAdjust applies
    float drop_units = 0;    // Location.Z minus the reference pose's lowest point
};
// The placed actor's own values; empty fields fall back to the class defaults.
struct PlacedPawn {
    std::optional<unsigned> physics;  // EPhysics, 0 = PHYS_None
    std::optional<bool> align_bottom;
    std::optional<float> collision_height;
};
inline constexpr float kAlignGapUnits = 2.5F;
inline constexpr std::string_view kFluffyClass = "hub5.fluffy";
inline constexpr std::string_view kSnareKidClass = "hog2.sausagerollkidonastick";
[[nodiscard]] inline std::optional<PawnHeight> HeightOf(std::string_view cls, const PlacedPawn& placed = {}) {
    const auto on = [&](float class_height, float pre_pivot_down = 0) -> std::optional<PawnHeight> {
        if (!placed.align_bottom.value_or(true)) return PawnHeight{};
        return PawnHeight{true, placed.collision_height.value_or(class_height) + kAlignGapUnits + pre_pivot_down};
    };
    // Fluffy.PostBeginPlay lowers PrePivot.Z by 10 ("move the feet down onto the trapdoor").
    if (cls == kFluffyClass) return on(92, 10);
    if (cls == kSnareKidClass) return on(100);
    if (cls == "hog2.doxie1") return on(22);          // PostBeginPlay: PHYS_Flying
    if (cls == "hog2.devilssnarenew") return on(20);  // PHYS_Rotating: the plants stand on their DevilSnarePlantBase
    if (cls == "harrypotter.hedwig") return on(42);
    // Not here: Hooch and BroomHarry. The port flies the player with Location read as the feet, so both
    // riders sit CollisionHeight + 2.5 above retail together; lowering one alone would part them.
    if (cls == "hpmodels.quidgoal") return placed.physics.value_or(0) != 0 ? on(22) : std::optional{PawnHeight{}};
    // PHYS_None plants and statues: `auto` states that never call SetPhysics.
    if (cls == "hub2.spikybush" || cls == "hub2.spikybushnothorns")
        return placed.physics.value_or(0) != 0 ? std::nullopt : std::optional{PawnHeight{}};
    // The seated classmates call SetPhysics(PHYS_None) first in `auto state lookaround`.
    for (const std::string_view still : {"harrypotter.ronclass", "harrypotter.hermioneclass", "harrypotter.nevilleclass", "hog2.venomoustent1", "hog2.venomoustent2", "hog2.devilssnare", "harrypotter.gargoyle",
             // Fliers without bCollideWorld or bAlignBottom.
             "hub4.hub4peeves", "tut3.tut3peeves", "hub3.bloodybaron", "harrypotter.quidplayer", "hub2.bludger", "hub2.snitch",
             "hub2.quaffle", "hub5.flyingkey"})
        if (cls == still) return PawnHeight{};
    return std::nullopt;
}
// Hog2.VenomousTent2.tick writes DesiredRotation with pitch and roll 0 from its
// first frame, so a head's authored pitch is gone before Harry sees it.
[[nodiscard]] inline bool KeepsTilt(std::string_view cls) { return cls != "hog2.venomoustent2"; }
// Vertical scene offset added to MeshFrame::Place: `lowest` is the reference pose's
// lowest loader height (metres).
[[nodiscard]] inline float MeshAdjust(const PawnHeight& height, const MeshFrame& frame, float lowest, float draw_scale,
                                      float meters_per_unit) {
    return height.aligned ? (frame.pivot[1] - lowest) * frame.scale[1] * draw_scale - height.drop_units * meters_per_unit : 0.0F;
}
}  // namespace hpvr::quest::authored_pose
