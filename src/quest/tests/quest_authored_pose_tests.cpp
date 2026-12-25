// The authored transform rule (quest_authored_pose.h), checked against
// the UE1 rotator maths written out independently, not against its own helpers.
#include "hpvr/quest_authored_pose.h"
#include "hpvr/quest_chess_space.h"
#include "hpvr/quest_quid_bridge.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace hpvr::quest::authored_pose;
int checks = 0;
void Check(bool ok, const char* text) { ++checks; if (!ok) throw std::runtime_error(text); }
bool Near(const Vec3& a, const Vec3& b, float limit = 2e-4F) {
    for (unsigned i = 0; i < 3; ++i) if (!(std::abs(a[i] - b[i]) < limit)) return false;
    return true;
}
Vec3 Turn(const Vec3& p, float yaw) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {c * p[0] + s * p[2], p[1], -s * p[0] + c * p[2]};
}
// Unreal world direction -> scene (the ActorLocalPosition axes).
Vec3 Scene(const Vec3& w, float start_yaw) { return Turn({w[1], w[2], -w[0]}, start_yaw); }

void Facing() {
    for (const float start : {-2.9F, -0.5F, 0.0F, 1.7F})
        for (const float units : {-32768.0F, -16400.0F, 0.0F, 344.0F, 9584.0F, 16384.0F, 41000.0F}) {
            const float t = units * kUnitsToRadians;
            const Vec3 forward = Scene({std::cos(t), std::sin(t), 0}, start);
            // The loader emits a mesh point p as (p.y, p.z, p.x): the front (+X) is +z.
            Check(Near(Turn({0, 0, 1}, MeshYaw(start, units)), forward), "mesh front follows Rotation.Yaw");
            Check(Near(Turn({0, 0, -1}, HeadingYaw(start, units)), forward), "eye forward follows Rotation.Yaw");
            Check(Near(Turn({0, 0, -1}, HeadingOfMesh(MeshYaw(start, units))), forward), "eye looks where the mesh faces");
            Check(Near(MakeMeshPose(start, {0, static_cast<std::int32_t>(units), 0}).Rotate({0.3F, -0.2F, 0.9F}),
                       Turn({0.3F, -0.2F, 0.9F}, MeshYaw(start, units))), "a level rotator is the plain mesh yaw");
        }
    // The legacy yaw (start + t) is right only at a quarter turn.
    Check(std::abs(std::remainder(MeshYaw(0.4F, 16384) - (0.4F + kPi / 2), 2 * kPi)) < 1e-4F, "quarter turns do not change");
    Check(std::abs(std::abs(std::remainder(MeshYaw(0.4F, 0) - 0.4F, 2 * kPi)) - kPi) < 1e-4F, "yaw 0 was half a turn off");
}

void PitchAndRoll() {
    // Pitch +90 stands the mesh front up; roll +90 tips the mesh's top to its side.
    const auto up = MakeMeshPose(0.7F, {16384, 5000, 0});
    Check(Near(up.Rotate({0, 0, 1}), {0, 1, 0}), "positive pitch lifts the front");
    const auto rolled = MakeMeshPose(0, {0, 0, 16384});
    Check(Near(rolled.Rotate({0, 0, 1}), Scene({1, 0, 0}, 0)), "roll keeps the front");
    Check(std::abs(rolled.Rotate({0, 1, 0})[1]) < 1e-4F && std::abs(std::abs(rolled.Rotate({0, 1, 0})[0]) - 1) < 1e-4F, "roll lays the top down");
    // Mesh.RotOrigin turns the mesh before the actor: cancelling rolls give the level pose.
    const auto level = MakeMeshPose(0.2F, {0, 7000, 16384}, {0, 0, -16384});
    for (const Vec3& p : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}})
        Check(Near(level.Rotate(p), MakeMeshPose(0.2F, {0, 7000, 0}).Rotate(p)), "RotOrigin is applied first");
    // Rotations stay proper (no mirroring).
    const auto pose = MakeMeshPose(1.1F, {-1664, -43384, 5632});
    const auto x = pose.Rotate({1, 0, 0}), y = pose.Rotate({0, 1, 0}), z = pose.Rotate({0, 0, 1});
    Check(Near({x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]}, z), "pose is a proper rotation");
}

void Heights() {
    // voldmortchallengepillarMesh: Scale (.75,.75,1), Origin z 128; 5.12 m tall in the loader.
    const auto pillar = MakeMeshFrame({0, 0, 128}, {.75F, .75F, 1}, .02F);
    Check(std::abs(pillar.Place({0, 0, 0}, 1)[1] + 2.56F) < 1e-4F && std::abs(pillar.Place({0, 5.12F, 0}, 1)[1] - 2.56F) < 1e-4F,
          "Origin sits on Location");
    Check(std::abs(pillar.Place({1, 0, 0}, 2)[0] - 1.5F) < 1e-4F, "Mesh.Scale and DrawScale apply");
    // Fluffy: Origin (70,0,60) moves the drawn body back along its facing.
    const auto fluffy = MakeMeshFrame({70, 0, 60}, {1, 1, 1}, .02F);
    Check(Near(fluffy.Place({0, 0, 0}, 2), {0, -2.4F, -2.8F}), "Fluffy's Origin in loader axes");
    // USkeletalMesh::MeshAdjust: the reference pose's lowest point lands CollisionHeight + 2.5 under Location.
    const auto lands = [](const MeshFrame& frame, float lowest, float scale, const PawnHeight& height) {
        return (frame.Place({0, lowest, 0}, scale)[1] + MeshAdjust(height, frame, lowest, scale, .02F)) / .02F;
    };
    const auto near = [](float a, float b) { return std::abs(a - b) < 1e-2F; };
    Check(near(lands(fluffy, -.3F, 2, *HeightOf("hub5.fluffy")), -104.5F), "Fluffy: 92 + 2.5, PrePivot 10 lower");
    Check(near(lands(pillar, .4F, 1.5F, *HeightOf("hog2.sausagerollkidonastick")), -102.5F), "a kid in the snare hangs by his cylinder");
    Check(near(lands(pillar, 0, 2, *HeightOf("hog2.doxie1")), -24.5F), "a doxie flies bottom-aligned");
    Check(near(lands(pillar, 0, 2, *HeightOf("hog2.doxie1", {{}, {}, 30.0F})), -32.5F), "the placed CollisionHeight wins");
    Check(!HeightOf("hog2.doxie1", {{}, false, {}})->aligned, "bAlignBottom False keeps the Origin on Location");
    Check(near(lands(pillar, 0, .84F, *HeightOf("hog2.devilssnarenew", {{}, {}, 30.0F})), -32.5F), "the snare plants stand on their base");
    Check(HeightOf("hpmodels.quidgoal", {4U, {}, 300.0F})->drop_units == 302.5F && !HeightOf("hpmodels.quidgoal", {{}, {}, 555.0F})->aligned,
          "only the PHYS_Flying hoops are bottom-aligned");
    Check(MeshAdjust(*HeightOf("hub3.bloodybaron"), pillar, 0, 1, .02F) == 0 && !HeightOf("hub4.hub4peeves")->aligned &&
          !HeightOf("harrypotter.gargoyle")->aligned, "no bCollideWorld or PHYS_None: Origin on Location");
    Check(HeightOf("harrypotter.ronclass") && !HeightOf("harrypotter.ronclass")->aligned, "the seated classmates keep Origin on Location");
    Check(HeightOf("hub2.spikybush") && !HeightOf("hub2.spikybush", {1U, {}, {}}), "a PHYS_Walking bush stands on the floor");
    Check(!HeightOf("harrypotter.nhnick") && !HeightOf("tut1.tut1ron") && !HeightOf("tut2.broomhooch"), "walkers and broom riders");
    Check(!KeepsTilt("hog2.venomoustent2") && KeepsTilt("hog2.venomoustent1") && KeepsTilt("hog2.devilssnare"), "tentacula heads level out");
}

void SavedYaw() {
    const float start = 0.8F, units = 3000, base = MeshYaw(start, units), legacy = start + units * kUnitsToRadians;
    Check(MigrateRestYaw(legacy, base, start) == base, "old rest yaw becomes the new one");
    Check(MigrateRestYaw(legacy + 2 * kPi, base, start) == base, "whole turns are ignored");
    Check(MigrateRestYaw(base, base, start) == base && MigrateRestYaw(1.234F, base, start) == 1.234F, "other yaws are kept");
    const float turned = SaveYaw(legacy, base, start);
    Check(std::abs(turned - legacy) < 0.002F && MigrateRestYaw(turned, base, start) == turned, "a new save that faces the old rest yaw keeps it");
    Check(SaveYaw(base, base, start) == base && SaveYaw(1.234F, base, start) == 1.234F, "every other yaw is saved as it is");
}

void Users() {
    hpvr::quest::chess::SceneFrame chess{};
    chess.yaw = 0.6F;
    Check(std::abs(chess.YawToScene(1234) - MeshYaw(0.6F, 1234)) < 1e-6F, "chess pieces use the mesh yaw");
    hpvr::quest::quidditch::SceneFrame pitch{};
    pitch.start_yaw = -1.3F;
    const float t = 9000 * kUnitsToRadians;
    Check(std::abs(std::remainder(pitch.SceneYaw({std::cos(t), std::sin(t), 0}) - MeshYaw(-1.3F, 9000), 2 * kPi)) < 1e-4F,
          "match pawns fly face first");
}
}  // namespace

int main() {
    try {
        Facing(); PitchAndRoll(); Heights(); SavedYaw(); Users();
        std::cout << "PASS: authored pose, " << checks << " checks\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
