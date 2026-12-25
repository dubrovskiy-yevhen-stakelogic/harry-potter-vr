// Particles that stay where a moving source left them, pawn trails and halos,
// debris bodies and the Fluffy head channels. With the owned install root as argument
// also the retail classes, meshes and skeleton they depend on.
#include "hpvr/hp1_gesture.h"
#include "hpvr/hp1_gesture_c.h"
#include "hpvr/quest_debris.h"
#include "hpvr/quest_gameplay_visuals.h"
#include "hpvr/quest_haptics.h"
#include "hpvr/quest_loose_beans.h"
#include "hpvr/quest_tut1_peeves.h"
#include "hpvr/quest_particle_render.h"
#include "hpvr/quest_pawn_fx.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace db = hpvr::quest::debris;
namespace fx = hpvr::quest::particle_fx;
namespace gv = hpvr::quest::gameplay_visuals;
namespace pf = hpvr::quest::pawn_fx;
namespace wf = hpvr::quest::world_fx;
namespace wand = hpvr::wand;

int checks = 0;
void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }
std::string Fold(std::string s) {
    for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

void MovingEmitters() {
    fx::Emitter e;
    e.params = fx::EngineParticleParams();
    e.params.lifetime = {1, 0};
    std::array<float, 3> at{};
    Check(fx::EmitterSourceAt(e, -5, &at) && at == e.position, "a still emitter has one source");
    // 2 m/s along x at 90 Hz.
    double now = 10;
    for (int i = 0; i < 180; ++i) { now += 1 / 90.0; fx::MoveEmitter(e, {static_cast<float>(i + 1) * 2 / 90, 0, 0}, now); }
    Check(e.path.size() <= fx::kEmitterPathSamples, "the path is bounded");
    for (const double age : {0.0, 0.25, 0.5, 0.9}) {
        Check(fx::EmitterSourceAt(e, now - age, &at) && Near(at[0], 4 - 2 * static_cast<float>(age), 0.12F),
              "a particle was born where the source was " + std::to_string(age) + " s ago");
    }
    fx::MoveEmitter(e, {100, 0, 0}, now + 0.01);
    Check(!fx::EmitterSourceAt(e, now, &at) && fx::EmitterSourceAt(e, now + 0.02, &at) && at[0] == 100, "a teleport starts a new wake");
    fx::Emitter relative;
    relative.params.system_relative = true;
    fx::MoveEmitter(relative, {1, 0, 0}, 1);
    Check(relative.path.empty() && relative.position[0] == 1, "bSystemRelative particles move with the source");
    fx::Params rate;
    rate.particles_per_sec = {10, 20};
    Check(Near(fx::EmissionRate(rate), 20, 1e-4F), "ParticlesPerSec.Rand adds its mean");
}

void Attachments() {
    std::set<std::int32_t> keys;
    for (const std::int32_t actor : {1, 800, 65535}) keys.insert({actor, pf::HaloReference(actor)});
    Check(keys.size() == 6, "trail and halo keys are distinct");
    Check(!pf::AttachmentFor("hub4.hub4peeves") && !pf::AttachmentFor("hub2.h2barron") && !pf::AttachmentFor("hub3.bloodybaron"),
          "these ghosts spawn no trail in retail");
    Check(pf::AttachmentFor("hub5.angrykey")->halo_texture.empty() && !pf::AttachmentFor("hub5.flyingkey")->halo_texture.empty(),
          "HaloClass is None on the angry keys only");
    const auto sprite = pf::SpriteParams("a.b", 32);
    Check(sprite.sprite && Near(sprite.size_width.base, 32, 1e-4F), "halo sprite");
    wf::World world;
    fx::Emitter e;
    e.params = sprite;
    e.emitting = e.emitting_before_toggle = false;
    world.emitter_by_reference[pf::HaloReference(5)] = 0;
    world.emitters.push_back(e);
    world.clock = 3;
    pf::Move(world, 5, {1, 2, 3}, true);
    Check(world.emitters[0].position[2] == 3 && fx::EmittingAt(world.emitters[0], 3), "shown pawn: the halo follows");
    world.clock = 4;
    pf::Move(world, 5, {1, 2, 4}, false);
    Check(!fx::EmittingAt(world.emitters[0], 4), "hidden pawn: the halo is off");
}

void Debris() {
    const auto floor = [](const db::Vec3&) { return std::optional<float>(0.0F); };
    db::Field field;
    for (int i = 0; i < 40; ++i) field.ColumnShard({0, 0, 50});
    std::set<std::string_view> meshes;
    for (const auto& b : field.bodies()) {
        meshes.insert(b.mesh);
        Check(b.scale >= 0.5F && b.scale <= 3, "ColumnShard DrawScale 0.5..3");
        const float side = std::hypot(b.velocity[0], b.velocity[1], b.velocity[2] - 500);
        Check(Near(side, 250, 1), "ColumnShard speed 200*1.25 plus 500 up");
    }
    Check(meshes.size() == 4, "all four pillar bits are used");
    float peak = 0;
    std::size_t smoke = 0;
    for (int i = 0; i < 90 * 8; ++i) {
        smoke += field.Step(1 / 90.0F, floor).smoke.size();
        for (const auto& b : field.bodies()) {
            peak = std::max(peak, b.position[2]);
            Check(b.position[2] >= -1e-3F, "a shard never sinks through the floor");
        }
    }
    Check(peak > 150 && peak < 400 && smoke > 10 && field.bodies().empty(), "shards fly up, smoke on bounces and are destroyed");

    // Fragments mirror off a wall and lie down before they are destroyed.
    field.TrollFragments(1, {0, 0, 80}, {600, 0, 0}, {-1, 0, 0}, 0, 0);
    Check(field.bodies().size() == 2 && Near(field.bodies()[0].velocity[0], -450, 0.5F), "a toilet breaks in two, 0.75 of its speed");
    field.Clear();
    for (unsigned kind : {0U, 2U, 3U, 4U}) {
        field.Clear();
        field.TrollFragments(kind, {0, 0, 80}, {600, 0, 0}, {-1, 0, 0}, 150, 100);
        Check(field.bodies().size() == 6 && field.bodies()[0].velocity[0] <= -150 && field.bodies()[0].velocity[0] >= -450, "six pieces at half speed");
    }
    std::size_t rested = 0;
    for (int i = 0; i < 90 * 6; ++i) rested += field.Step(1 / 90.0F, floor).rested.size();
    Check(rested == 6 && field.bodies().empty(), "every piece rests once");
    Check(db::FallSound("trollthrowwoodbitmesh", false) == "fall_wood_pieces", "fall sound by piece");

    // Voldemort's emitters.
    field.Fireball({0, 0, 0}, {1, 0, 0});
    field.Circling({0, 0, 0});
    field.Lob({0, 0, 0});
    float radius = 0;
    for (int i = 0; i < 90; ++i) {
        (void)field.Step(1 / 90.0F, floor);
        for (const auto& b : field.bodies()) if (b.kind == db::Kind::circling) radius = std::hypot(b.position[0], b.position[1]);
    }
    Check(field.bodies().size() == 3 && Near(field.bodies()[0].position[0], 400, 8) && Near(radius, 50, 2), "fireball 400 uu/s, orbit 30 + 20 uu/s");
    for (int i = 0; i < 90 * 2; ++i) (void)field.Step(1 / 90.0F, floor);
    Check(field.bodies().size() == 1, "fireball and lob live 2 s, the orbit 10 s");
    for (int i = 0; i < 400; ++i) field.ColumnShard({0, 0, 0});
    Check(field.bodies().size() == db::kMaximumBodies, "bounded");
    (void)field.Step(NAN, floor);
    (void)field.Step(-1, floor);
}

void Owned(const std::filesystem::path& root) {
    const auto system = root / "System";
    // Every attached and finale class resolves with a texture.
    std::vector<std::string> names;
    for (const auto& a : pf::kAttachments) if (std::ranges::find(names, a.trail_class) == names.end()) names.emplace_back(a.trail_class);
    for (const auto kind : {gv::Kind::fire_seed, gv::Kind::fire_plant, gv::Kind::plant_steam, gv::Kind::boulder, gv::Kind::vold_straight,
                            gv::Kind::vold_tracking, gv::Kind::vold_fireball, gv::Kind::vold_circling, gv::Kind::vold_lob}) {
        const auto& style = gv::StyleFor(kind);
        for (const auto name : {style.follow[0], style.trail[0], style.end})
            if (name.starts_with("hpparticle.") && std::ranges::find(names, name) == names.end()) names.emplace_back(name);
    }
    names.insert(names.end(), {"hpparticle.chessexplo", "hpparticle.fireseedsmoke"});
    const auto classes = fx::LoadClassDefaults(system / "HPParticle.u", names);
    for (const auto& name : names) {
        const auto found = classes.classes.find(name);
        Check(found != classes.classes.end() && !fx::ResolveParams(found->second).texture.empty(), "owned particle class " + name);
    }
    const std::vector<std::string> flute{"hub5.flutenotefx", "hub5.flutesleepfx"};
    const auto notes = fx::LoadClassDefaults(system / "Hub5.u", flute, system / "Engine.u");
    for (const auto& name : flute) Check(notes.classes.contains(name) && !fx::ResolveParams(notes.classes.at(name)).texture.empty(), "owned " + name);
    // The ball halos are Fire.IceTexture: their still base must reach the atlas.
    auto atlas = hpvr::quest::particle_render::MakeAtlas(256, 256, 0, 2, 4);
    const std::vector<std::string> halos{"hp_fx.general.snitch_halo", "hp_fx.general.bludger_halo"};
    const auto loaded = hpvr::quest::particle_render::LoadAtlas(atlas, root, halos, system / "HPParticle.u");
    Check(loaded.loaded == 2 && loaded.rejected == 0, "owned halo textures decode");
    // Runtime meshes.
    std::set<std::string> meshes;  // the ones the mesh loader accepts, textures included
    const auto collect = [&](const std::set<std::string>& names) {
        for (const auto file : db::kMeshPackages)
            for (const auto& e : wand::inspect_hp1_package_link_table(system / file).exports) {
                if (e.object_path.empty() || !Fold(e.qualified_class_name).ends_with("mesh")) continue;
                const auto name = Fold(e.object_path.back());
                if (!names.contains(name) || meshes.contains(name)) continue;
                hpvr_hp1_skeletal_mesh_report report{};
                if (hpvr_hp1_load_skeletal_mesh_utf8((system / file).string().c_str(), e.reference, 0.02F, nullptr, 0, nullptr, 0, &report) ==
                        HPVR_HP1_PROFILE_BUFFER_TOO_SMALL && report.required_vertex_count && report.required_texture_bytes) meshes.insert(name);
            }
    };
    std::set<std::string> wanted{"flutemesh", "fireseedmesh", "skspikybushthornmesh", "chesswhitechunk1mesh", "chesswhitechunk2mesh",
        "chesswhitechunk3mesh", "chessblackchunk1mesh", "chessblackchunk2mesh", "chessblackchunk3mesh"};
    for (const auto name : db::kColumnShards) wanted.emplace(name);
    for (const auto& set : db::kFragmentSets) for (unsigned i = 0; i < set.count; ++i) wanted.emplace(set.meshes[i]);
    collect(wanted);
    for (const auto& name : wanted) Check(meshes.contains(name), "owned mesh " + name);

    // Fluffy: a head channel moves its own head and nothing else.
    const auto table = wand::inspect_hp1_package_link_table(system / "HarryPotter.u");
    const auto mesh = std::ranges::find_if(table.exports, [](const auto& e) {
        return !e.object_path.empty() && Fold(e.object_path.back()) == "skfluffymesh" && Fold(e.qualified_class_name).ends_with("mesh"); });
    Check(mesh != table.exports.end(), "skfluffyMesh export");
    const auto skin = wand::load_hp1_skeletal_skin(system / "HarryPotter.u", mesh->reference);
    const auto anim = wand::load_hp1_animation(system / "HarryPotter.u", skin.census.animation_reference);
    Check(skin.status == wand::Hp1ProfileStatus::ok && anim.status == wand::Hp1ProfileStatus::ok, "Fluffy skeleton");
    const auto sequence = [&](const char* name) {
        const auto s = std::ranges::find_if(anim.sequences, [&](const auto& q) { return Fold(q.name) == name; });
        Check(s != anim.sequences.end(), std::string("Fluffy sequence ") + name);
        return static_cast<std::size_t>(s - anim.sequences.begin());
    };
    const auto breathe = sequence("bodybreath"), sleep = sequence("fullsleep");
    for (const char* name : {"headlfallasleep", "fullwake", "fullblink", "fullbark", "fullgrowl"}) (void)sequence(name);
    const auto body = wand::sample_hp1_skeletal_animation(skin, anim, breathe, 0.2F);
    std::vector<std::vector<bool>> moved;
    for (const char* name : {"bone_headl01", "bone_headm01", "bone_headr01"}) {
        const auto bone = std::ranges::find_if(skin.bones, [&](const auto& b) { return Fold(b.name) == name; });
        Check(bone != skin.bones.end(), std::string("Fluffy bone ") + name);
        const wand::Hp1AnimationChannel channel{static_cast<std::size_t>(bone - skin.bones.begin()), sleep, 0.1F, true};
        const auto pose = wand::sample_hp1_skeletal_animation(skin, anim, breathe, 0.2F, true, false, std::span(&channel, 1));
        Check(pose.status == wand::Hp1ProfileStatus::ok && pose.points.size() == body.points.size(), "channel pose");
        std::vector<bool> own(pose.points.size());
        for (std::size_t i = 0; i < pose.points.size(); ++i)
            own[i] = std::hypot(pose.points[i].x - body.points[i].x, pose.points[i].y - body.points[i].y, pose.points[i].z - body.points[i].z) > 0.05F;
        const auto count = std::ranges::count(own, true);
        Check(count > 20 && count < static_cast<std::ptrdiff_t>(own.size()) * 2 / 3, "a sleeping head moves only its part of the mesh");
        moved.push_back(std::move(own));
    }
    std::size_t shared = 0, total = 0;
    for (std::size_t i = 0; i < moved[0].size(); ++i) { shared += moved[0][i] && moved[2][i]; total += moved[0][i]; }
    Check(shared * 10 < total, "the outer heads are independent");
    const wand::Hp1AnimationChannel bad{skin.bones.size(), sleep, 0, true};
    Check(wand::sample_hp1_skeletal_animation(skin, anim, breathe, 0.2F, true, false, std::span(&bad, 1)).status != wand::Hp1ProfileStatus::ok,
          "an unknown channel bone is rejected");
    std::cout << "OWNED_PAWN_FX=PASS classes=" << names.size() << " meshes=" << wanted.size() << " fluffy_points=" << skin.points.size() << '\n';
}
}  // namespace

namespace {
void LooseBeans() {
    namespace lb = hpvr::quest::loose_beans;
    const std::array<float, 3> harry{0, 0.84F, 0}, gnome{0.7F, 0.4F, 0};
    lb::Field field;
    Check(field.Drop(harry, gnome, 9) == 3 && field.beans().size() == 3, "DropBeans throws at most three");
    // Bean 3 starts at the gnome, 30 uu further out and 75 uu up.
    const auto& first = field.beans()[0];
    Check(std::abs(first.position[0] - 1.3F) < 1e-4F && std::abs(first.position[1] - 1.9F) < 1e-4F && first.velocity[1] >= 145 * lb::kUnit,
          "the third bean leaves the gnome upwards");
    const lb::Trace floor = [](const std::array<float, 3>& at, const std::array<float, 3>& d, std::array<float, 3>* n) {
        if (d[1] >= -1e-6F) return INFINITY;
        *n = {0, 1, 0};
        return at[1] / -d[1];
    };
    unsigned bounces = 0, collected = 0;
    const std::array<float, 3> far{0, 0.84F, 40};
    for (int i = 0; i < 400; ++i) { const auto e = field.Advance(0.02F, far, floor); bounces += static_cast<unsigned>(e.bounces.size()); collected += e.collected; }
    Check(bounces >= 3 && collected == 0 && field.beans().size() == 3, "beans bounce and stay for a distant Harry");
    // Jellybean CollisionHeight 10 uu: the origin rests 0.20 m over the floor.
    for (const auto& b : field.beans()) Check(b.resting && std::abs(b.position[1] - 0.2F) < 0.01F, "beans rest on the floor at their collision height");
    const auto at = field.beans()[1].position;
    const auto e = field.Advance(0.02F, {at[0], at[1] + 0.8F, at[2]}, floor);
    Check(e.collected >= 1 && field.beans().size() == 3U - e.collected, "a bean within 60 uu flies back to Harry");
    field.Remove(99);
    field.Clear();
    Check(field.beans().empty(), "cleared");
    // A bean of a checkpoint lies where it was.
    field.Lay({2, 0.2F, 3}, 7);
    for (int i = 0; i < 100; ++i) (void)field.Advance(0.02F, far, floor);
    Check(field.beans().size() == 1 && field.beans()[0].id == 7 && field.beans()[0].resting &&
          std::abs(field.beans()[0].position[0] - 2) < 1e-4F && std::abs(field.beans()[0].position[1] - 0.2F) < 0.01F, "a restored bean settles in place");
    lb::Field open;
    (void)open.Drop(harry, gnome, 1);
    for (int i = 0; i < 1000; ++i) (void)open.Advance(0.1F, far, nullptr);
    Check(open.beans().empty(), "a bean that leaves the level is dropped");
}
// Tut1.tut1Peeves around the ambush: patrol, wait, taunt, one lap, hover.
void TutorialPeeves() {
    namespace tp = hpvr::quest::tut1_peeves;
    tp::Route r;
    r.spawn = {0, 2, 0}; r.patrol = {{4, 2, 0}, {8, 2, 0}}; r.wait = {12, 2, 0}; r.taunt = {20, 2, 0}; r.lap = {24, 2, 0};
    r.patrol_trigger = {0, 1, 30}; r.lap_trigger = {40, 1, 0};
    const tp::Vec3 away{0, 1, 90};
    tp::State s;
    auto step = tp::AdvanceBefore(s, r, away, 0.1F);
    Check(!step.visible && !step.trail && s.phase == tp::Phase::hidden, "Peeves waits for Trigger24");
    step = tp::AdvanceBefore(s, r, {0, 1, 26}, 0.1F);
    Check(step.visible && step.trail && step.voice && s.phase == tp::Phase::patrol, "Trigger24 starts the patrol with a line");
    float time = 0;
    while (s.phase == tp::Phase::patrol && time < 60) { step = tp::AdvanceBefore(s, r, away, 0.05F); time += 0.05F; }
    Check(s.phase == tp::Phase::wait && std::abs(time - 12 / tp::kPatrolSpeed) < 0.5F && s.position == r.wait, "the patrol ends at baseStation1 at 130 uu/s");
    Check(!step.trail && std::string(step.clip) == "look", "he waits without a trail");
    std::vector<std::string> lines;
    for (int i = 0; i < 1200; ++i) if (const auto t = tp::AdvanceAfter(s, r, away, 0.05F, 1.6F, true); t.voice) lines.emplace_back(t.voice);
    Check(s.position == r.taunt && lines.size() >= 4 && lines[0] == "111Peeves3" && lines[1] == "111Peeves2" &&
          lines[2] == "111Peeves4" && lines[3] == "111Peeves5", "the taunt repeats its four lines in order at basestation2");
    step = tp::AdvanceAfter(s, r, r.lap_trigger, 0.05F, 1.6F, true);
    Check(s.phase == tp::Phase::lap && step.trail && step.voice, "Trigger26 starts the lap");
    for (int i = 0; i < 200; ++i) step = tp::AdvanceAfter(s, r, r.lap_trigger, 0.05F, 1.6F, true);
    Check(s.phase == tp::Phase::hover && !step.trail && s.position == r.taunt, "one lap, then he hovers");
    tp::State resumed;
    step = tp::AdvanceAfter(resumed, r, away, 0.05F, 1.6F, false);
    Check(step.visible && resumed.phase == tp::Phase::to_taunt, "a resumed game goes on with the taunt");
}
}  // namespace

// BroomShadow: a decal flat on the floor, turned with the flyer, near-black x scene.
void Shadows() {
    namespace pr = hpvr::quest::particle_render;
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    wand::Hp1ActorVisual harry;
    harry.actor_reference = 5;
    harry.qualified_class_name = "HarryPotter.BroomHarry";
    harry.location_serialized = true;
    census.actors.push_back(harry);
    wf::World world;
    fx::Frame frame;
    const auto report = pf::Attach(world, {}, census, frame);
    Check(report.shadows == 1 && report.halos == 0 && world.emitter_by_reference.contains(pf::ShadowReference(5)), "a flyer owns a BroomShadow");
    Check(!pf::HasBroomShadow("hub2.snitch") && pf::HasBroomShadow("harrypotter.quidplayer"), "BroomShadow classes");
    world.draw_enabled = true;
    world.clock = 2;
    pr::Atlas atlas;
    atlas.tiles.push_back({});
    atlas.tile_by_texture["harrypotter.broomshadowt"] = 0;
    atlas.layer_count = 1;
    atlas.has_fallback = true;
    pr::Camera camera;
    camera.head = {0, 2, 0};
    std::vector<pr::Vertex> vertices(64);
    std::array<pr::Batch, 4> batches{};
    const auto draw = [&] { return pr::BuildDrawList(world, atlas, camera, {}, vertices.data(), vertices.size(), batches.data(), batches.size()); };
    Check(draw().vertices == 0, "no shadow until the flyer moves over a floor");
    pf::MoveShadow(world, 5, {0, -1, -3}, {1, 0, 0}, true);
    world.clock = 3;
    const auto stats = draw();
    Check(stats.vertices == 6, "one quad: " + std::to_string(stats.vertices));
    std::array<float, 3> low{99, 99, 99}, high{-99, -99, -99};
    for (int i = 0; i < 6; ++i) for (int a = 0; a < 3; ++a) {
        low[a] = std::min(low[a], vertices[i].position[a]);
        high[a] = std::max(high[a], vertices[i].position[a]);
    }
    Check(Near(low[1], -0.97F, 1e-4F) && Near(high[1], -0.97F, 1e-4F), "it lies on the floor");
    Check(Near(high[0] - low[0], pf::kBroomShadowUnits * 0.02F, 0.01F) && Near((low[2] + high[2]) / 2, -3, 0.01F), "it has the pawn's extent");
    pf::MoveShadow(world, 5, {0, -1, -3}, {1, 0, 0}, false);
    world.clock = 9;
    Check(draw().vertices == 0, "no floor below: no shadow");
}

void Haptics() {
    namespace hp = hpvr::quest::haptics;
    hp::Pulse pending;
    hp::Queue(pending, 0.2F, 0.1F);
    hp::Queue(pending, 0.8F, 0.25F);
    hp::Queue(pending, 0.4F, 1.0F);
    hp::Queue(pending, NAN, 1.0F);
    const auto pulse = hp::Take(pending);
    Check(pulse.amplitude == 0.8F && pulse.seconds == 0.25F, "the strongest pulse of a frame is felt");
    Check(hp::Take(pending).amplitude == 0, "and only once");
    hp::Queue(pending, 9, 60);
    Check(pending.amplitude == 1 && pending.seconds == 2, "a pulse is bounded");
    float last = 0;
    for (int level = 1; level <= 4; ++level) { const auto p = hp::MatchPulse(level); Check(p.amplitude > last && p.seconds > 0, "match pulses grow"); last = p.amplitude; }
    Check(hp::MatchPulse(0).amplitude == 0, "no pulse without an event");
}

int main(int argc, char** argv) {
    try {
        Shadows();
        Haptics();
        LooseBeans();
        TutorialPeeves();
        MovingEmitters();
        Attachments();
        Debris();
        if (argc > 1) Owned(argv[1]);
        std::cout << "HPVR_PAWN_FX_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "HPVR_PAWN_FX_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
