// Lev5_Snare room director, DevilsSnareNew and SausageRollKidOnAStick.
// Pure tests always; with an owned US PC install as argv[1] the Lev5_Snare
// census, the owned meshes and a scripted full playthrough are checked.
#include "hpvr/quest_map_events.h"
#include "hpvr/quest_snare_room.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_campaign_travel.h"
#include "hpvr/quest_spell_types.h"

#include <filesystem>
#include <map>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
using namespace hpvr::quest::snare;
namespace cr = hpvr::quest::creature_sys;
namespace wand = hpvr::wand;

namespace {

unsigned g_checks = 0;
void Check(bool value, const char* why) {
    ++g_checks;
    if (!value) throw std::runtime_error(why);
}

std::int32_t FindMesh(const std::filesystem::path& package, std::string_view name) {
    const auto table = wand::inspect_hp1_package_link_table(package);
    if (table.status != wand::Hp1ProfileStatus::ok) return 0;
    for (const auto& e : table.exports) {
        if (e.object_path.empty()) continue;
        std::string n = e.object_path.back();
        for (auto& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (n == name && e.qualified_class_name.find("SkeletalMesh") != std::string::npos) return e.reference;
    }
    return 0;
}

void Probe(const std::filesystem::path& root) {
    {
        const auto hog2 = wand::inspect_hp1_package_link_table(root / "System/Hog2.u");
        for (const auto& i : hog2.imports) {
            if (i.object_path.empty() || i.qualified_class_name.find("Sound") == std::string::npos) continue;
            std::string path;
            for (const auto& part : i.object_path) path += (path.empty() ? "" : ".") + part;
            if (path.find("DS_") != std::string::npos || path.find("critters") != std::string::npos) std::cout << "HOG2_SOUND " << path << '\n';
        }
    }
    const auto package = root / "System/HPModels.u";
    for (const auto* name : {"skdevilplant2mesh", "skdevilronmesh", "skdevilhermionemesh"}) {
        const auto ref = FindMesh(package, name);
        std::cout << "MESH " << name << " ref=" << ref << '\n';
        if (!ref) continue;
        const auto skin = wand::load_hp1_skeletal_skin(package, ref);
        const auto anim = wand::load_hp1_animation(package, skin.census.animation_reference);
        std::cout << " skin=" << int(skin.status) << " anim=" << int(anim.status) << ' ' << anim.error
                  << " scale=" << skin.census.mesh_scale.x << ',' << skin.census.mesh_scale.y << ',' << skin.census.mesh_scale.z
                  << " origin=" << skin.census.mesh_origin.x << ',' << skin.census.mesh_origin.y << ',' << skin.census.mesh_origin.z
                  << " rot=" << skin.census.rotation_origin[0] << ',' << skin.census.rotation_origin[1] << ',' << skin.census.rotation_origin[2] << '\n';
        for (const auto& b : skin.bones) std::cout << " bone " << b.name;
        std::cout << '\n';
        for (std::size_t i = 0; i < anim.sequences.size(); ++i)
            std::cout << " seq " << anim.sequences[i].name << " frames=" << anim.sequences[i].frame_count << " rate=" << anim.sequences[i].rate
                      << " t=" << (i < anim.moves.size() ? anim.moves[i].track_time : -1) << '\n';
        if (std::string_view(name) == "skdevilplant2mesh") {
            cr::SnareRig rig;
            std::string error;
            const bool ok = BuildSnareRig(skin, anim, rig, &error);
            std::cout << " rig=" << ok << ' ' << error << '\n';
            if (ok) for (std::size_t k = 0; k < rig.grow.frame.size(); k += 4) {
                std::cout << "  grow f=" << rig.grow.frame[k];
                for (const auto& b : rig.grow.bones[k]) std::cout << " (" << b[0] << ',' << b[1] << ',' << b[2] << ')';
                std::cout << "\n  retr f=" << rig.retract.frame[k];
                for (const auto& b : rig.retract.bones[k]) std::cout << " (" << b[0] << ',' << b[1] << ',' << b[2] << ')';
                std::cout << '\n';
            }
        } else {
            const auto head = KidHeadOffset(skin, anim, std::string_view(name) == "skdevilronmesh" ? "ron" : "hermione");
            if (head) std::cout << " head=" << (*head)[0] << ',' << (*head)[1] << ',' << (*head)[2] << '\n';
            else std::cout << " head=none\n";
        }
    }
}


// ---------------------------------------------------------------------------
// Synthetic fixtures (Lev5_Snare values).

cr::SnareNewConfig SmallSnare(std::int32_t actor, float x) {
    cr::SnareNewConfig s;
    s.actor = actor; s.position = {x, 304, -449}; s.yaw = 16464 * cr::kRotationUnitsToRadians; s.draw_scale = .55F;
    s.overall_speed = 1; s.slow_grow_speed = .7F; s.fast_grow_speed = 2; s.recede_speed = 3;
    s.collision_radius = 50; s.collision_height = 30;
    return s;
}
cr::ClipTable SnareClips() { cr::ClipTable t; t.seconds["grow"] = 13; t.seconds["retract"] = 13; return t; }
cr::ClipTable KidClips() {
    cr::ClipTable t;
    for (int i = 1; i <= 5; ++i) t.seconds["idle" + std::to_string(i)] = 3;
    t.seconds["idle6"] = 1.0F / 6.0F;
    return t;
}
bool HasSound(const std::vector<cr::Effect>& effects, std::string_view suffix) {
    return std::ranges::any_of(effects, [&](const auto& e) { return e.kind == cr::EffectKind::Sound && e.name.ends_with(suffix); });
}
// Volume/pitch of the first sound whose name ends with suffix, all within the ranges.
bool SoundLevels(const std::vector<cr::Effect>& effects, std::string_view suffix, float v0, float v1, float p0, float p1) {
    bool any = false;
    for (const auto& e : effects) {
        if (e.kind != cr::EffectKind::Sound || !e.name.ends_with(suffix)) continue;
        any = true;
        if (e.volume < v0 - 1e-5F || e.volume > v1 + 1e-5F || e.pitch < p0 - 1e-5F || e.pitch > p1 + 1e-5F) return false;
    }
    return any;
}
int Count(const std::vector<cr::Effect>& effects, cr::EffectKind kind) {
    return static_cast<int>(std::ranges::count_if(effects, [&](const auto& e) { return e.kind == kind; }));
}

SnareRoomCensus SyntheticRoom() {
    SnareRoomCensus c;
    for (auto [actor, x] : {std::pair{101, -79.0F}, {102, 160.0F}, {103, 399.0F}}) {
        c.snares.push_back(SmallSnare(actor, x)); c.class_of[actor] = "hog2.devilssnarenew";
    }
    cr::SnareKidConfig ron; ron.actor = 201; ron.position = {-17, 141, -392}; ron.event = "endcutscene";
    cr::SnareKidConfig her = ron; her.actor = 202; her.position = {339, 141, -383}; her.ron = false; her.initial_frame = .5F;
    c.kids = {ron, her};
    c.class_of[201] = c.class_of[202] = "hog2.sausagerollkidonastick";
    EncounterConfig e; e.actor = 301; e.tag = "snareencounter"; e.position = {-163, 766, -400}; e.yaw = -16384 * cr::kRotationUnitsToRadians;
    e.can_cast = e.fixed_face = e.extended_targeting = e.dont_need_boss = true;
    c.encounters.push_back(e); c.class_of[301] = "hpbase.bossencountertrigger";
    ActorPropsConfig t; t.actor = 401; t.tag = "triggerchangeactorprops"; t.event = "tempblockplayer"; t.collide = 1; t.block_actors = -1; t.block_players = 1;
    c.props.push_back(t); c.class_of[401] = "hpbase.triggerchangeactorprops";
    const auto wall = [&](std::int32_t actor, std::string tag, Vec3 pos, float r, float w, bool on) {
        cr::BlockerConfig b; b.actor = actor; b.tag = std::move(tag); b.position = pos; b.shape = cr::BlockerShape::Box;
        b.radius = r; b.width = w; b.height = 32; b.collide = on; b.blocks_players = on;
        c.blockers.push_back(b); c.class_of[actor] = "engine.blockplayer";
    };
    wall(501, "tempblockplayer", {160, 528, -400}, 256, 14, false);
    wall(502, "tempblockplayer2", {160, 592, -400}, 256, 14, true);
    wall(503, "tempblockplayer2", {-96, 560, -400}, 16, 32, true);
    wall(504, "tempblockplayer2", {416, 560, -400}, 16, 32, true);
    AttachMoverConfig m1; m1.actor = 601; m1.tag = "moveblockalls"; m1.attach_tag = "tempblockplayer2"; m1.key1 = {0, 0, -608}; m1.move_time = 3;
    AttachMoverConfig m2 = m1; m2.actor = 602; m2.attach_tag = "tempblockplayer";
    c.movers = {m1, m2};
    c.class_of[601] = c.class_of[602] = "engine.mover";
    c.exit_stem = "lev5_flykeys";
    return c;
}

void SnareNewTests() {
    cr::Rng rng(7);
    cr::SnareNewField field;
    field.SetClips(SnareClips());
    field.Add(SmallSnare(1, 160), rng);
    std::vector<cr::Effect> out;
    cr::Context ctx; ctx.harry = {160, 2000, -434};   // out of reach
    auto& s = field.mutable_snares()[0];
    Check(s.state == cr::SnareNewState::Idle && s.targetable, "stateIdle: frozen grow frame 0, head still targetable (class default)");
    field.Advance(5, ctx, rng, out);
    Check(s.state == cr::SnareNewState::Idle && s.frame == 0, "idle snare never animates");
    Check(field.TriggerActor(1, rng, out) && s.state == cr::SnareNewState::Growing && s.active, "first Trigger starts growing");
    Check(!s.growing_fast && s.rate >= .7F * .8F - 1e-4F && s.rate <= .7F * 1.2F + 1e-4F, "first grow is always slow, 0.8-1.2 x fSlowGrowSpeed");
    field.Advance(.05F, ctx, rng, out);
    Check(!s.targetable, "head untargetable before AnimFrame 0.25");
    Check(field.ApplySpell(1, cr::Spell::Incendio, rng, out) && s.state == cr::SnareNewState::Growing, "early Incendio is absorbed without effect");
    while (s.frame < .3F) field.Advance(.1F, ctx, rng, out);
    Check(s.targetable, "head targetable from AnimFrame 0.25");
    Check(field.ApplySpell(1, cr::Spell::Flipendo, rng, out) && s.state == cr::SnareNewState::Growing, "only Incendio hurts the snare");
    out.clear();
    const float t = s.frame;
    Check(field.ApplySpell(1, cr::Spell::Incendio, rng, out) && s.state == cr::SnareNewState::Receding, "Incendio while growing -> receding");
    Check(std::abs(s.frame - (1 - t)) < 1e-5F && std::abs(s.growth() - t) < 1e-5F, "retract starts at 1 - AnimFrame (no visual jump)");
    Check(!s.targetable && s.rate >= 3 * .8F - 1e-4F && s.rate <= 3 * 1.2F + 1e-4F, "receding: untargetable, fRecedeSpeed x 0.8-1.2");
    Check(std::ranges::any_of(out, [](const auto& e) { return e.name.find("Hub5_sfx.DS_Hit_0") != std::string::npos && !e.name.ends_with("05_Long"); }),
          "growing hit sound is one of DS_Hit_01..04/06/07");
    Check(HasSound(out, "DS_grows1") || HasSound(out, "DS_grows2"), "muffled recede sound");
    Check(SoundLevels(out, "DS_grows1", .4F, .5F, .6F, .7F) || SoundLevels(out, "DS_grows2", .4F, .5F, .6F, .7F),
          "PlayRecedeSfx is muffled: volume 0.4-0.5, pitch 0.6-0.7");
    Check(std::ranges::any_of(out, [](const auto& e) { return e.name.find("DS_grows") != std::string::npos && e.pitch <= .7F && e.volume <= .5F; }),
          "recede sound pitch below 0.7, volume at most 0.5");
    Check(std::ranges::all_of(out, [](const auto& e) { return e.name.find("DS_grows") != std::string::npos || (e.volume == 1 && e.pitch == 1); }),
          "growing Incendio hit is a bare playsound (volume 1, pitch 1)");
    {
        // Ambient DS_grows1/2: volume 0.3-0.5, pitch 0.75-1.0 (idle snare, 20 s covers several 4-12 s cycles).
        cr::Rng arng(21);
        cr::SnareNewField amb;
        amb.SetClips(SnareClips());
        amb.Add(SmallSnare(9, 160), arng);
        std::vector<cr::Effect> aout;
        amb.Advance(.25F, ctx, arng, aout);
        for (int i = 0; i < 80; ++i) amb.Advance(.25F, ctx, arng, aout);
        Check(Count(aout, cr::EffectKind::Sound) >= 2 &&
                  std::ranges::all_of(aout, [](const auto& e) { return e.volume >= .3F && e.volume <= .5F && e.pitch >= .75F && e.pitch <= 1.0F; }),
              "ambient DS_grows: volume 0.3-0.5, pitch 0.75-1.0");
    }
    // Receding hits: DS_Hit_01..04, never twice in a row.
    std::string last;
    for (int i = 0; i < 12; ++i) {
        out.clear();
        s.targetable = true;   // receding heads are untargetable; force it to exercise PlayHitSfx
        (void)field.ApplySpell(1, cr::Spell::Incendio, rng, out);
        Check(out.size() == 1 && out[0].name.find("Hub5_sfx.DS_Hit_0") != std::string::npos && out[0].name != last, "receding hit sfx alternates");
        Check(out[0].volume >= .7F && out[0].volume <= 1.0F && out[0].pitch >= .75F && out[0].pitch <= 1.1F,
              "receding hit sfx: volume 0.7-1.0, pitch 0.75-1.1");
        last = out[0].name;
    }
    s.targetable = false;
    while (s.state == cr::SnareNewState::Receding) field.Advance(.1F, ctx, rng, out);
    Check(s.state == cr::SnareNewState::Growing && s.growing_fast, "after a recede GrowFast picks fast when no same-tag snare is fast");
    Check(s.rate >= 2 * .8F - 1e-4F && s.rate <= 2 * 1.2F + 1e-4F, "fast grow uses fFastGrowSpeed");
    // Second Trigger: retract and freeze.
    Check(field.TriggerActor(1, rng, out) && s.state == cr::SnareNewState::Receding && s.freeze_when_done && !s.active, "second Trigger freezes after receding");
    for (int i = 0; i < 100 && s.state != cr::SnareNewState::Idle; ++i) field.Advance(.1F, ctx, rng, out);
    Check(s.state == cr::SnareNewState::Idle && s.frame == 0 && s.growth() == 0, "frozen snare returns to stateIdle");
    // Third Trigger restarts it (toggle).
    Check(field.TriggerActor(1, rng, out) && s.state == cr::SnareNewState::Growing, "toggle back on");
}

void GrowFastTests() {
    // When another same-tag snare grows fast, a second one grows fast only ~10 % of the time.
    cr::Rng rng(99);
    int fast = 0, trials = 0;
    for (int trial = 0; trial < 400; ++trial) {
        cr::SnareNewField field;
        field.SetClips(SnareClips());
        field.Add(SmallSnare(1, 0), rng);
        field.Add(SmallSnare(2, 100), rng);
        auto& a = field.mutable_snares()[0];
        auto& b = field.mutable_snares()[1];
        a.ignored_first_fast = b.ignored_first_fast = true;
        a.state = cr::SnareNewState::Growing; a.growing_fast = true; a.rate = 1e-3F;
        b.state = cr::SnareNewState::Receding; b.frame = .999F; b.rate = 3;
        std::vector<cr::Effect> out;
        cr::Context ctx; ctx.harry = {0, 5000, 0};
        b.active = true;
        field.Advance(.05F, ctx, rng, out);
        if (b.state != cr::SnareNewState::Growing) continue;
        ++trials;
        fast += b.growing_fast ? 1 : 0;
    }
    Check(trials > 300 && fast > trials / 40 && fast < trials / 5, "a second fast grower appears ~10 % of the time");
}

void DamageTests() {
    cr::Rng rng(3);
    cr::SnareNewField field;
    field.SetClips(SnareClips());
    field.Add(SmallSnare(1, 160), rng);
    auto& s = field.mutable_snares()[0];
    std::vector<cr::Effect> out;
    cr::Context ctx;
    // Put Harry on the fully grown tip.
    (void)field.TriggerActor(1, rng, out);
    s.frame = .999F; s.rate = 1e-3F; s.yaw = s.config.yaw;
    const auto tip = field.Bones(s)[3];
    ctx.harry = {tip[0], tip[1], tip[2] - 20};
    Check(tip[1] > 528 && tip[1] < 600, "fallback tip of a 0.55 snare at y 304 reaches Harry's pen");
    ctx.cutscene = true;
    out.clear();
    field.Advance(.5F, ctx, rng, out);
    Check(Count(out, cr::EffectKind::DamageHarry) == 0, "no snare damage while a cutscene holds Harry");
    ctx.cutscene = false;
    s.state = cr::SnareNewState::Growing; s.frame = .999F; s.rate = 1e-3F; s.yaw = s.config.yaw;
    out.clear();
    for (int i = 0; i < 6 && Count(out, cr::EffectKind::DamageHarry) == 0; ++i) field.Advance(.05F, ctx, rng, out);
    Check(Count(out, cr::EffectKind::DamageHarry) == 1, "a bone within Harry radius + 20 deals damage on the next timer tick");
    const auto hit = *std::ranges::find_if(out, [](const auto& e) { return e.kind == cr::EffectKind::DamageHarry; });
    Check(hit.amount == 5 && s.no_damage > 1.6F && s.state == cr::SnareNewState::Receding, "5 damage, 1.75 s cooldown, the snare recedes");
    Check((HasSound(out, "DS_Hit_06") || HasSound(out, "DS_Hit_07")) && HasSound(out, "DS_Hit_05_Long"), "hit-Harry sounds");
    Check((SoundLevels(out, "DS_Hit_06", .8F, 1, .9F, 1.1F) || SoundLevels(out, "DS_Hit_07", .8F, 1, .9F, 1.1F)) &&
              SoundLevels(out, "DS_Hit_05_Long", .4F, .5F, .8F, 1),
          "PlayHitHarrySfx levels: DS_Hit_06/07 0.8-1.0 / 0.9-1.1, DS_Hit_05_Long 0.4-0.5 / 0.8-1.0");
    // Receding before 0.6 can still hurt once the cooldown ends.
    s.frame = .02F; s.rate = 1e-3F; s.no_damage = 0;
    ctx.harry = field.Bones(s)[3];
    out.clear();
    field.Advance(.3F, ctx, rng, out);
    Check(Count(out, cr::EffectKind::DamageHarry) == 1 && s.state == cr::SnareNewState::Receding, "receding snare (frame < 0.6) still hurts, stays receding");
    s.no_damage = 0; s.frame = .7F;
    ctx.harry = field.Bones(s)[3];
    out.clear();
    field.Advance(.3F, ctx, rng, out);
    Check(Count(out, cr::EffectKind::DamageHarry) == 0, "no damage when the retract is past 0.6");
    // Growing below 0.4 cannot hurt.
    s.state = cr::SnareNewState::Growing; s.frame = .3F; s.no_damage = 0;
    ctx.harry = field.Bones(s)[3];
    out.clear();
    field.Advance(.3F, ctx, rng, out);
    Check(Count(out, cr::EffectKind::DamageHarry) == 0, "no damage below AnimFrame 0.4");
    // Yaw tracking clamps at +-30 deg.
    s.state = cr::SnareNewState::Growing; s.frame = .5F; s.rate = 1e-3F;
    ctx.harry = {5000, 304, -449};   // 90 deg to the side
    for (int i = 0; i < 200; ++i) field.Advance(.05F, ctx, rng, out);
    Check(std::abs(std::abs(std::remainder(s.yaw - s.config.yaw, cr::kTau)) - cr::kTau / 12) < 1e-3F, "yaw clamps at OriginalYaw +- 30 deg");
}

void FrameRateTests() {
    // The grow -> recede cycle and its damage window are frame-rate independent.
    std::array<float, 3> growth{};
    std::array<int, 3> damage{};
    for (std::size_t r = 0; r < 3; ++r) {
        const float hz = std::array<float, 3>{72, 90, 120}[r];
        cr::Rng rng(5);
        cr::SnareNewField field;
        field.SetClips(SnareClips());
        field.Add(SmallSnare(1, 160), rng);
        std::vector<cr::Effect> out;
        cr::Context ctx; ctx.harry = {160, 560, -434 + 42};
        (void)field.TriggerActor(1, rng, out);
        const int ticks = static_cast<int>(40 * hz);
        for (int i = 0; i < ticks; ++i) field.Advance(1.0F / hz, ctx, rng, out);
        growth[r] = field.snares()[0].growth();
        damage[r] = Count(out, cr::EffectKind::DamageHarry);
    }
    Check(std::abs(growth[0] - growth[2]) < .05F && std::abs(growth[1] - growth[2]) < .05F, "same growth after 40 s at 72/90/120 Hz");
    Check(damage[0] == damage[2] && damage[1] == damage[2] && damage[0] > 0, "same damage count at 72/90/120 Hz, and Harry in the pen does get hit");
}

void KidTests() {
    cr::Rng rng(11);
    cr::SnareKidField kids;
    kids.SetClips(KidClips());
    auto c = SyntheticRoom();
    for (const auto& k : c.kids) kids.Add(k);
    std::vector<cr::Effect> out;
    Check(std::abs(kids.kids()[1].anim_time - 1.5F) < 1e-5F, "Hermione starts half-way through idle1 (AnimFrame 0.5)");
    Check(kids.ApplySpell(201, cr::Spell::Flipendo, rng, out) && kids.kids()[0].stage == 1, "only Incendio frees a kid");
    for (int i = 0; i < 4; ++i) (void)kids.ApplySpell(201, cr::Spell::Incendio, rng, out);
    Check(kids.kids()[0].stage == 5 && kids.kids()[0].head_alive, "four hits: Idle5, head still a target");
    Check(HasSound(out, "DS_pod_hit1") || HasSound(out, "DS_pod_hit2"), "pod hit sounds");
    Check(std::ranges::all_of(out, [](const auto& e) { return e.volume >= .95F && e.volume <= 1.0F && e.pitch >= .8F && e.pitch <= 1.0F; }),
          "pod hit levels: volume 0.95-1.0, pitch 0.8-1.0");
    out.clear();
    (void)kids.ApplySpell(201, cr::Spell::Incendio, rng, out);
    Check(kids.kids()[0].stage == 6 && !kids.kids()[0].head_alive && HasSound(out, "DS_Hit_05_Long"), "fifth hit: Idle6, head destroyed, long die sound");
    Check(SoundLevels(out, "DS_Hit_05_Long", 1, 1, 1, 1), "the long die sound is a bare playsound (volume 1, pitch 1)");
    out.clear();
    (void)kids.ApplySpell(201, cr::Spell::Incendio, rng, out);
    Check(out.empty() && kids.kids()[0].stage == 6, "a freed kid ignores more hits");
    Check(!kids.Advance(10, out) && Count(out, cr::EffectKind::TriggerEvent) == 0, "one kid freed alone does not win");
    for (int i = 0; i < 5; ++i) (void)kids.ApplySpell(202, cr::Spell::Incendio, rng, out);
    out.clear();
    // Ron's Idle6 loop keeps ending, but Hermione is still tweening into Idle6:
    // the first AnimEnd that sees both at 6 wins.
    bool freed = false;
    for (int i = 0; i < 40 && !freed; ++i) freed = kids.Advance(.05F, out);
    Check(freed && Count(out, cr::EffectKind::TriggerEvent) == 1 && out[0].name == "endcutscene", "both at Idle6: AnimEnd fires EndCutScene once");
    Check(kids.freed() && !kids.kids()[0].active && !kids.kids()[1].active, "both kids deactivate");
    out.clear();
    Check(!kids.Advance(10, out) && out.empty(), "the win fires only once");
    // Tween gate on a lone pair.
    cr::SnareKidField pair;
    pair.SetClips(KidClips());
    for (const auto& k : c.kids) pair.Add(k);
    for (int i = 0; i < 5; ++i) { (void)pair.ApplySpell(201, cr::Spell::Incendio, rng, out); (void)pair.ApplySpell(202, cr::Spell::Incendio, rng, out); }
    Check(!pair.Advance(1.4F, out), "no AnimEnd during the 1.5 s tween into Idle6");
    Check(pair.Advance(.4F, out), "first Idle6 loop end after the tween wins");
}

// ClipTable's 2 s fallback would make the snares grow 6.5x too fast, so the fields start from the
// owned retail lengths, and owned clips overlay them.
void FallbackClipTests() {
    const auto snare_clips = cr::DefaultSnareClips();
    Check(std::abs(snare_clips.Get("grow") - 13) < 1e-4F && std::abs(snare_clips.Get("retract") - 13) < 1e-4F,
          "fallback grow / retract are the owned 390 frames at 30 fps");
    cr::SnareNewField field;
    Check(std::abs(field.ClipLength("grow") - 13) < 1e-4F && std::abs(field.ClipLength("retract") - 13) < 1e-4F,
          "a fresh snare field grows over 13 s, not the 2 s generic fallback");
    cr::ClipTable partial;
    partial.seconds["grow"] = 5;
    field.SetClips(partial);
    Check(std::abs(field.ClipLength("grow") - 5) < 1e-4F && std::abs(field.ClipLength("retract") - 13) < 1e-4F,
          "owned clips overlay the defaults; a missing sequence keeps its retail length");
    // Kids: no SetClips at all. The 5th hits tween 1.5 s into Idle6, whose loop is 5 frames
    // (0.17 s): the win fires by ~1.7 s (the 2 s generic loop would take 3.5 s).
    cr::Rng rng(7);
    cr::SnareKidField kids;
    for (const auto& k : SyntheticRoom().kids) kids.Add(k);
    std::vector<cr::Effect> out;
    for (int i = 0; i < 5; ++i) { (void)kids.ApplySpell(201, cr::Spell::Incendio, rng, out); (void)kids.ApplySpell(202, cr::Spell::Incendio, rng, out); }
    Check(!kids.Advance(1.45F, out), "no win during the tween");
    Check(kids.Advance(.3F, out), "default Idle6 loop (0.17 s) ends right after the tween and wins");
    cr::SnareKidField loops;
    for (const auto& k : SyntheticRoom().kids) loops.Add(k);
    Check(std::abs(loops.kids()[1].anim_time - 1.5F) < 1e-5F, "default idle1 is 3 s: Hermione's AnimFrame 0.5 starts at 1.5 s");
}

void RoomTests() {
    SnareRoom room;
    Check(room.Load(SyntheticRoom(), 1), "synthetic room loads");
    room.SetSnareClips(SnareClips());
    room.SetKidClips(KidClips());
    cr::Context ctx; ctx.harry = {192, 560, -434};
    Check(!room.PenClosed() && room.PenFade({0, 0, 0}) == 0, "front wall open at load: no pen, no fade");
    // CutScene0 tail.
    Check(room.Trigger("DevilsSnareNew", ctx), "Trigger DevilsSnareNew reaches the snares");
    Check(std::ranges::all_of(room.snares().snares(), [](const auto& s) { return s.state == cr::SnareNewState::Growing; }), "all snares grow");
    Check(room.Trigger("SnareEncounter", ctx) && room.encounter().active && room.encounter().target_range == 1024, "encounter starts with extended targeting");
    Check(std::abs(room.encounter().face_yaw + cr::kTau / 4) < 1e-5F, "fixed face direction = trigger yaw -16384");
    auto effects = room.DrainEffects();
    Check(Count(effects, cr::EffectKind::BossEncounter) == 1, "one BossEncounter start");
    (void)room.Trigger("SnareEncounter", ctx);
    Check(Count(room.DrainEffects(), cr::EffectKind::BossEncounter) == 0, "second SnareEncounter is ignored (bDisabled)");
    Check(room.Trigger("TriggerChangeActorProps", ctx) && room.PenClosed(), "TriggerChangeActorProps closes the front wall");
    {
        // Level-start checkpoint (taken after CutScene0) restored into a freshly
        // loaded room: the snares must come back on, still hurt Harry, and
        // CutScene2's second toggle must still freeze them.
        const auto start = room.Serialize();
        SnareRoom fresh;
        (void)fresh.Load(SyntheticRoom(), 1);
        fresh.SetSnareClips(SnareClips());
        fresh.SetKidClips(KidClips());
        Check(std::ranges::none_of(fresh.snares().snares(), [](const auto& s) { return s.active; }), "fresh room: snares dormant");
        Check(fresh.Restore(start), "level-start checkpoint restores into a fresh room");
        Check(std::ranges::all_of(fresh.snares().snares(), [](const auto& s) { return s.active && s.state == cr::SnareNewState::Growing; }),
              "restored snares are active and growing");
        Check(fresh.Serialize() == start, "SN2 round trip is lossless");
        float hurt = 0;
        for (int i = 0; i < 400 && hurt == 0; ++i) {
            fresh.Advance(.05F, ctx);
            for (const auto& e : fresh.DrainEffects()) if (e.kind == cr::EffectKind::DamageHarry) hurt += e.amount;
        }
        Check(hurt > 0, "restored snares still damage Harry in the pen");
        const auto mid = fresh.Serialize();
        SnareRoom mid_copy;
        (void)mid_copy.Load(SyntheticRoom(), 1);
        Check(mid_copy.Restore(mid) && mid_copy.Serialize() == mid, "mid-grow/recede snare state round-trips");
        Check(fresh.Trigger("DevilsSnareNew", ctx), "CutScene2 toggle after restore");
        Check(std::ranges::all_of(fresh.snares().snares(), [](const auto& s) { return !s.active && s.state == cr::SnareNewState::Receding; }),
              "the toggle after a restore recedes (does not start growing)");
        for (int i = 0; i < 100; ++i) fresh.Advance(.1F, ctx);
        Check(std::ranges::all_of(fresh.snares().snares(), [](const auto& s) { return s.state == cr::SnareNewState::Idle; }),
              "restored snares freeze after the CutScene2 toggle");
        auto foreign = start;
        foreign.replace(foreign.find("SN2"), 3, "SN1");
        Check(!fresh.Restore(foreign), "SN1 banks are rejected");
    }
    Vec3 harry{192, 535, -434};
    Check(room.ResolvePlayer(harry) && harry[1] >= 528 + 14 + 15 - .01F, "front wall pushes Harry back into the pen");
    harry = {192, 560, -434};
    Check(!room.ResolvePlayer(harry), "Harry inside the pen is not moved");
    Check(room.PenFade({192, 560, -400}) == 0, "no fade inside the pen");
    Check(room.PenFade({192, 640, -400}) == 1, "full fade 0.8 m outside the pen");
    const float half = room.PenFade({192, 578 + 25, -400});
    Check(half > 0 && half < 1, "fade ramps in");
    // Spell targets: snare heads ride TENT_Bone25.
    room.Advance(.1F, ctx);
    const auto targets = room.SpellTargets();
    Check(targets.size() == 5 && targets[0].radius == 60 && targets[3].radius == 110, "3 snare heads + 2 kid heads");
    // Kids freed -> EndCutScene.
    for (int i = 0; i < 5; ++i) { (void)room.ApplySpell(201, cr::Spell::Incendio, ctx); (void)room.ApplySpell(202, cr::Spell::Incendio, ctx); }
    Check(room.SpellTargets().size() == 3, "destroyed kid heads are no longer targets");
    bool won = false;
    for (int i = 0; i < 60 && !won; ++i) {
        room.Advance(.05F, ctx);
        for (const auto& e : room.DrainEffects()) won |= e.kind == cr::EffectKind::TriggerEvent && e.name == "endcutscene";
    }
    Check(won && room.complete(), "win event");
    const auto saved = room.Serialize();
    // CutScene2: MoveBlockAlls sinks the pen, snares freeze.
    Check(room.Trigger("MoveBlockAlls", ctx), "MoveBlockAlls toggles both attach movers");
    Check(room.Trigger("DevilsSnareNew", ctx), "second DevilsSnareNew toggle");
    for (int i = 0; i < 40; ++i) room.Advance(.1F, ctx);
    Check(std::ranges::all_of(room.blockers().blockers(), [](const auto& b) { return std::abs(b.offset[2] + 608) < .01F; }),
          "all four BlockPlayers ride their movers 608 uu down in 3 s");
    Check(!room.PenClosed(), "pen open after MoveBlockAlls");
    harry = {192, 535, -434};
    Check(!room.ResolvePlayer(harry), "sunk walls no longer block");
    for (int i = 0; i < 100; ++i) room.Advance(.1F, ctx);
    Check(std::ranges::all_of(room.snares().snares(), [](const auto& s) { return s.state == cr::SnareNewState::Idle; }), "snares frozen");
    // Checkpoint round trip.
    SnareRoom again;
    (void)again.Load(SyntheticRoom(), 1);
    Check(again.Restore(saved) && again.complete() && again.encounter().active && again.PenClosed(), "checkpoint restores kids, encounter and pen");
    Check(again.Serialize() == saved, "restore is lossless");
    Check(Count(again.DrainEffects(), cr::EffectKind::BossEncounter) == 1, "a restored encounter re-announces itself to the scene");
    Check(!again.Restore("SN2 1 0 0 2 201:1:1 202:1:1 0 0"), "foreign fingerprint rejected");
    auto broken = saved; broken += " junk";
    const auto before = again.Serialize();
    Check(!again.Restore(broken) && again.Serialize() == before, "malformed state rejected transactionally");
    Check(QuestLevelStem(" Lev5_snare.unr ") == "lev5_snare" && QuestLevelStem("Lev5_FlyKeys") == "lev5_flykeys", "ChangeLevel stems");
}

// Campaign row 25 is a developer preview between Fluffy (24) and
// the winged keys (26), reached only with the developer switch.
void CampaignRowTests() {
    const auto* row = FindQuestMap(kSnareMapId);
    Check(row && row->package_path == "Maps/Lev5_Snare.unr" && row->next_stem == "lev5_flykeys" && row->shipped==kShipFullCampaign, "row 25 Lev5_Snare");
    Check(HasDeveloperPreviewRules(kSnareMapId) && HasSnareRoom(kSnareMapId), "row 25 has the snare room");
    unsigned snare_rooms = 0;
    for (const auto& map : kQuestMaps) snare_rooms += HasSnareRoom(map.id) ? 1U : 0U;
    Check(snare_rooms == 1, "only Lev5_Snare runs the snare room");
    SetDeveloperQuestMaps(false);
    Check(IsReachableQuestMap(kSnareMapId)==kShipFullCampaign, "release flows reach row 25 with the campaign");
    SetDeveloperQuestMaps(true);
    Check(IsReachableQuestMap(kSnareMapId), "developer switch reaches row 25");
    bool listed = false;
    for (unsigned i = 0; i < ReachableQuestMapCount(); ++i) listed |= ReachableQuestMapAt(i)->id == kSnareMapId;
    Check(listed, "level select lists row 25 with the switch on");
    SetDeveloperQuestMaps(false);
    const auto* fluffy = FindQuestMap(kSnareMapId - 1);
    Check(fluffy && campaign::TravelTarget(*fluffy, NormalizeLevelStem("Lev5_snare.unr")) == row, "Fluffy CutScene3 ChangeLevel resolves to row 25");
    const auto* next = campaign::TravelTarget(*row, NormalizeLevelStem("Lev5_FlyKeys"));
    Check(next && next->id == kSnareMapId + 1, "CutScene2 ChangeLevel resolves to row 26");
    Check(QuestHarryActor(kSnareMapId) == 0, "placed Harry0 comes from the census");
    const auto start = campaign::PerfectPriorProgress(kSnareMapId);
    Check(start && IncendioCastable(kSnareMapId, start->lesson_best), "level select seeds a castable Incendio");
}

wand::Hp1ActorVisual Actor(std::int32_t ref, std::string cls, std::string tag, std::string event = {}) {
    wand::Hp1ActorVisual a;
    a.actor_reference = ref; a.object_name = cls.substr(cls.find('.') + 1) + std::to_string(ref);
    a.qualified_class_name = std::move(cls); a.tag = std::move(tag); a.event = std::move(event);
    a.location_serialized = true;
    return a;
}

void GraphTests() {
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    census.actors.push_back(Actor(1, "Hog2.DevilsSnareNew", "DevilsSnareNew"));
    census.actors.push_back(Actor(2, "Hog2.DevilsSnareNew", "DevilsSnareNew"));
    census.actors.push_back(Actor(3, "HPBase.BossEncounterTrigger", "SnareEncounter"));
    census.actors.push_back(Actor(4, "HPBase.BossEncounterTrigger", "DuelStart", "MalfoyDuel"));
    census.actors.push_back(Actor(5, "HPBase.TriggerChangeActorProps", "TriggerChangeActorProps", "TempBlockPlayer"));
    MapEventGraph graph;
    Check(graph.Load(census), "graph loads the snare receivers");
    Check(graph.Dispatch("DevilsSnareNew"), "dispatch snares");
    auto effects = graph.DrainEffects();
    Check(effects.size() == 2 && std::ranges::all_of(effects, [](const auto& e) { return e.kind == MapEventKind::actor_trigger; }),
          "each Event-less DevilsSnareNew gets an actor_trigger");
    Check(graph.Dispatch("SnareEncounter"), "dispatch encounter");
    effects = graph.DrainEffects();
    Check(effects.size() == 1 && effects[0].kind == MapEventKind::actor_trigger && effects[0].actor_reference == 3,
          "an Event-less BossEncounterTrigger is an actor receiver");
    Check(graph.Find(4) && graph.Find(4)->kind == MapEventNodeKind::dispatcher, "a BossEncounterTrigger with an Event still relays it");
    Check(graph.Dispatch("TriggerChangeActorProps") && graph.DrainEffects().size() == 1, "TriggerChangeActorProps is an actor receiver");
}

// ---------------------------------------------------------------------------
// Owned data.

void OwnedTests(const std::filesystem::path& root) {
    const auto census = wand::inspect_hp1_actor_visuals(root / "Maps" / "Lev5_Snare.unr");
    Check(census.status == wand::Hp1ProfileStatus::ok, "owned Lev5_Snare census");
    SnareRoomCensus c;
    std::string error;
    Check(LoadSnareRoomCensus(census, c, &error), "owned room census loads");
    Check(c.snares.size() == 5 && c.kids.size() == 2 && c.encounters.size() == 1 && c.props.size() == 1 &&
          c.movers.size() == 2 && c.blockers.size() == 4, "5 snares, 2 kids, 1 encounter, 1 TCAP, 2 attach movers, 4 BlockPlayers");
    int large = 0;
    for (const auto& s : c.snares) {
        Check(s.tag == "devilssnarenew" && s.slow_grow_speed == .7F && s.fast_grow_speed == 2 && s.recede_speed == 3, "snare speed overrides");
        Check(s.collision_radius == 50 && s.collision_height == 30 && s.damage == 5 && std::abs(s.rotate_range - cr::kTau / 12) < 1e-5F,
              "snare collision 50x30, 5 damage, 30 deg range");
        Check(std::abs(s.yaw - 16464 * cr::kRotationUnitsToRadians) < 1e-4F, "snares face +Y toward the pen");
        if (s.overall_speed == .8F) { ++large; Check(std::abs(s.draw_scale - .84F) < 1e-4F && s.position[1] < 160, "large snares at y~157"); }
        else Check(s.overall_speed == 1 && std::abs(s.draw_scale - .55F) < 1e-4F, "small snares");
    }
    Check(large == 2, "two large snares (fOverAllSnareSpeed 0.8)");
    Check(c.kids[0].ron != c.kids[1].ron && c.kids[0].event == "endcutscene" && c.kids[1].event == "endcutscene" &&
          c.kids[0].tag == "sausagerollkidonastick" && c.kids[1].tag == c.kids[0].tag, "Ron + Hermione share Tag and Event EndCutScene");
    const auto& her = c.kids[0].ron ? c.kids[1] : c.kids[0];
    Check(std::abs(her.initial_frame - .5F) < 1e-5F, "Hermione AnimFrame 0.5");
    const auto& e = c.encounters[0];
    Check(e.tag == "snareencounter" && e.event.empty() && e.can_cast && e.fixed_face && e.extended_targeting && e.dont_need_boss &&
          !e.lock_onto_boss && std::abs(e.yaw + cr::kTau / 4) < 1e-4F, "SnareEncounter flags and yaw");
    Check(c.props[0].event == "tempblockplayer" && c.props[0].collide == 1 && c.props[0].block_actors == -1 && c.props[0].block_players == 1,
          "TriggerChangeActorProps 1/-1/1 on TempBlockPlayer");
    for (const auto& m : c.movers)
        Check(m.tag == "moveblockalls" && m.toggle && m.move_time == 3 && m.key1[2] == -608 && m.key1[0] == 0, "MoveBlockAlls movers");
    int closed = 0;
    for (const auto& b : c.blockers) {
        Check(b.shape == cr::BlockerShape::Box, "pen walls are CT_Box");
        closed += b.collide && b.blocks_players ? 1 : 0;
        if (b.tag == "tempblockplayer") Check(!b.collide && !b.blocks_players && b.radius == 256 && b.width == 14 && b.position[1] == 528,
                                              "BlockPlayer0 front wall starts open");
    }
    Check(closed == 3, "three walls closed at load");
    Check(c.exit_stem == kSnareExitStem && c.intro_cutscene == "cutscene0" && c.player_actor != 0, "exit stem lev5_flykeys, intro CutScene0, placed Harry");

    // The cutscene Trigger lines this room relies on are really authored.
    std::map<std::string, std::vector<std::string>> triggers;
    for (const auto& a : census.actors) {
        std::string cls = a.qualified_class_name;
        for (auto& ch : cls) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (cls != "hpbase.cutscene") continue;
        std::string tag = a.tag;
        for (auto& ch : tag) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        for (const auto& p : a.serialized_properties) {
            if (!p.text_value_serialized) continue;
            std::string line = p.text_value;
            for (auto& ch : line) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (line.starts_with("trigger ")) triggers[tag].push_back(QuestLevelStem(line.substr(8)));
        }
    }
    const auto has = [&](const char* scene, const char* tag) {
        const auto it = triggers.find(scene);
        return it != triggers.end() && std::ranges::find(it->second, tag) != it->second.end();
    };
    Check(has("cutscene", "devilssnarenew") && has("cutscene", "snareencounter") && has("cutscene", "triggerchangeactorprops") &&
          has("cutscene", "fallingmover") && has("cutscene", "startmusic"), "CutScene0 triggers snares, encounter, pen, falling mover, music");
    Check(has("endcutscene2", "moveblockalls") && has("endcutscene2", "devilssnarenew") && has("endcutscene2", "endmusic"),
          "CutScene2 sinks the pen, freezes the snares, ends the music");

    // Every sound the controllers emit is a real Hog2.u import.
    {
        const auto hog2 = wand::inspect_hp1_package_link_table(root / "System/Hog2.u");
        Check(hog2.status == wand::Hp1ProfileStatus::ok, "owned Hog2.u link table");
        for (const auto sound : cr::kSnareRoomSounds) {
            const bool found = std::ranges::any_of(hog2.imports, [&](const auto& i) {
                std::string path;
                for (const auto& part : i.object_path) path += (path.empty() ? "" : ".") + part;
                return path == sound;
            });
            Check(found, "snare sound path is a Hog2.u import");
        }
    }

    // Owned meshes: rig, clips, kid heads.
    const auto package = root / "System/HPModels.u";
    const auto plant = FindMesh(package, "skdevilplant2mesh");
    const auto skin = wand::load_hp1_skeletal_skin(package, plant);
    const auto anim = wand::load_hp1_animation(package, skin.census.animation_reference);
    cr::SnareRig rig;
    Check(plant && BuildSnareRig(skin, anim, rig, &error) && rig.owned, "owned snare rig samples TENT_Bone17/21/25/27");
    const auto tip = rig.grow.bones.back()[3];
    Check(tip[0] > 480 && tip[0] < 560 && std::abs(tip[1]) < 30, "fully grown tip lies on the mesh +X axis (~516 uu)");
    Check(rig.grow.bones.front()[3][0] < 5, "grow frame 0 is retracted");
    const auto mid_grow = rig.Sample(false, .5F), mid_retract = rig.Sample(true, .5F);
    Check(cr::Distance(mid_grow[3], mid_retract[3]) < 5, "retract mirrors grow, so 1 - AnimFrame restarts without a jump");
    const auto clips = ClipsFromAnimation(anim);
    Check(std::abs(clips.Get("grow") - 13) < .01F && std::abs(clips.Get("retract") - 13) < .01F, "grow / retract are 13 s");
    const auto fallback = cr::DefaultSnareRig();
    Check(cr::Distance(fallback.grow.bones.back()[3], tip) < 40, "fallback rig matches the owned reach");
    cr::ClipTable kid_clips;
    std::array<Vec3, 2> heads{};
    for (const bool ron : {true, false}) {
        const auto ref = FindMesh(package, ron ? "skdevilronmesh" : "skdevilhermionemesh");
        const auto ks = wand::load_hp1_skeletal_skin(package, ref);
        const auto ka = wand::load_hp1_animation(package, ks.census.animation_reference);
        const auto head = KidHeadOffset(ks, ka, ron ? "Ron" : "Hermione");
        Check(ref && head && (*head)[2] > 120 && (*head)[2] < 240 && std::hypot((*head)[0], (*head)[1]) < 40, "kid head bone (biped root) ~178 uu above the stick origin");
        heads[ron ? 0 : 1] = *head;
        std::cout << "KID_HEAD " << (ron ? "ron" : "hermione") << ' ' << (*head)[0] << ',' << (*head)[1] << ',' << (*head)[2] << '\n';
        kid_clips = ClipsFromAnimation(ka);
        Check(std::abs(kid_clips.Get("idle1") - 3) < .01F && kid_clips.Get("idle6") < .5F, "kid idle1 3 s, idle6 a short loop");
    }
    for (auto& k : c.kids) k.head_offset = heads[k.ron ? 0 : 1];

    // Graph routing on the owned map.
    MapEventGraph graph;
    Check(graph.Load(census), "owned Lev5_Snare event graph loads");
    Check(graph.Dispatch("DevilsSnareNew"), "dispatch");
    auto fx = graph.DrainEffects();
    Check(std::ranges::count_if(fx, [](const auto& f) { return f.kind == MapEventKind::actor_trigger; }) == 5, "5 snare actor_triggers");
    Check(graph.Dispatch("SnareEncounter") && graph.DrainEffects().size() == 1, "encounter actor_trigger");
    Check(graph.Dispatch("TriggerChangeActorProps") && graph.DrainEffects().size() == 1, "TCAP actor_trigger");
    Check(graph.Dispatch("MoveBlockAlls"), "dispatch movers");
    fx = graph.DrainEffects();
    Check(std::ranges::count_if(fx, [](const auto& f) { return f.kind == MapEventKind::mover_trigger; }) == 2, "2 MoveBlockAlls mover_triggers");

    // Scripted playthrough: graph + room, Harry standing in the pen.
    SnareRoom room;
    Check(room.Load(c, 25), "owned room director loads");
    room.SetRig(rig);
    room.SetSnareClips(clips);
    room.SetKidClips(kid_clips);
    MapEventGraph live;
    Check(live.Load(census), "live graph");
    cr::Context ctx; ctx.harry = {192, 560, -434 + 42};
    const auto route = [&](const std::vector<MapEventEffect>& effects, std::vector<std::string>* cutscenes) {
        for (const auto& f : effects) {
            if (f.kind == MapEventKind::actor_trigger || f.kind == MapEventKind::mover_trigger) (void)room.TriggerActor(f.actor_reference, ctx);
            if (f.kind == MapEventKind::cutscene_start && cutscenes) cutscenes->push_back(f.tag);
        }
    };
    for (const auto* tag : {"DevilsSnareNew", "SnareEncounter", "TriggerChangeActorProps"}) { (void)live.Dispatch(tag); route(live.DrainEffects(), nullptr); }
    Check(room.encounter().active && room.PenClosed(), "after CutScene0: encounter on, pen closed");
    float damage = 0;
    int casts = 0;
    std::vector<std::string> cutscenes;
    bool ended = false;
    float won_at = 0;
    bool sounds_ok = true;
    for (int tick = 0; tick < 90 * 240 && !ended; ++tick) {
        const float dt = 1.0F / 90.0F;
        room.Advance(dt, ctx);
        (void)live.Advance(dt);
        // From 20 s on Harry casts Incendio once a second: the first
        // targetable head in range (snares come first, then the kids).
        if (tick % 90 == 0 && tick > 90 * 20) {
            for (const auto& t : room.SpellTargets()) {
                if (!t.targetable || cr::Distance(t.position, ctx.harry) > room.encounter().target_range) continue;
                (void)room.ApplySpell(t.actor, cr::Spell::Incendio, ctx);
                ++casts;
                break;
            }
        }
        for (const auto& f : room.DrainEffects()) {
            if (f.kind == cr::EffectKind::DamageHarry) damage += f.amount;
            if (f.kind == cr::EffectKind::Sound) sounds_ok &= std::ranges::find(cr::kSnareRoomSounds, std::string_view(f.name)) != cr::kSnareRoomSounds.end();
            if (f.kind == cr::EffectKind::TriggerEvent) { won_at = static_cast<float>(tick) / 90.0F; (void)live.Dispatch(f.name); }
        }
        route(live.DrainEffects(), &cutscenes);
        ended = std::ranges::find(cutscenes, "endcutscene2") != cutscenes.end();
    }
    std::cout << "PLAYTHROUGH damage=" << damage << " casts=" << casts << " won_at_s=" << won_at << " complete=" << room.complete() << '\n';
    Check(sounds_ok, "every emitted sound is in kSnareRoomSounds");
    Check(damage > 0, "standing in the pen, the snares do reach Harry (owned rig)");
    Check(room.complete() && ended, "freeing both kids starts CutScene2 (EndCutScene -> Dispatcher0 -> EndCutScene2)");
    // CutScene2: Trigger MoveBlockAlls, Trigger DevilsSnareNew.
    for (const auto* tag : {"MoveBlockAlls", "DevilsSnareNew"}) { (void)live.Dispatch(tag); route(live.DrainEffects(), nullptr); }
    for (int i = 0; i < 90 * 20; ++i) room.Advance(1.0F / 90.0F, ctx);
    Check(!room.PenClosed() && std::ranges::all_of(room.snares().snares(), [](const auto& s) { return s.state == cr::SnareNewState::Idle; }),
          "CutScene2 sinks the pen and freezes every snare");
    Check(room.exit_stem() == "lev5_flykeys", "exit to Lev5_FlyKeys");
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 3 && std::string_view(argv[2]) == "--probe") { Probe(argv[1]); return 0; }
        SnareNewTests();
        GrowFastTests();
        DamageTests();
        FrameRateTests();
        KidTests();
        FallbackClipTests();
        RoomTests();
        GraphTests();
        CampaignRowTests();
        if (argc >= 2) OwnedTests(argv[1]);
        std::cout << "SNARE_ROOM_TESTS=PASS checks=" << g_checks << (argc >= 2 ? " owned=YES" : " owned=SKIPPED") << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << '\n';
        return 1;
    }
}
