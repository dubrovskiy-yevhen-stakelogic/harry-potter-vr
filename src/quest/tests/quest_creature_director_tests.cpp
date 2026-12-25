// Doxie, fire crab, gnome hide phase, Spiky Bush, Devil's
// Snare, Venomous Tentacula, pain zones / damage events / blockers.
// argv[1] (optional) = owned US PC install root for the map census checks.
#include "hpvr/quest_creature_director.h"
#include "hpvr/quest_map_events.h"

#include <algorithm>
#include <cctype>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iostream>
#include <string_view>

using namespace hpvr::quest::creature_sys;
namespace wand = hpvr::wand;

namespace {
unsigned g_checks = 0;
void Check(bool value, const char* message) {
    ++g_checks;
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}
std::size_t Count(const std::vector<Effect>& effects, EffectKind kind) {
    std::size_t n = 0;
    for (const auto& e : effects) n += e.kind == kind;
    return n;
}
float Sum(const std::vector<Effect>& effects, EffectKind kind) {
    float n = 0;
    for (const auto& e : effects) if (e.kind == kind) n += e.amount;
    return n;
}
bool HasSound(const std::vector<Effect>& effects, std::string_view needle) {
    for (const auto& e : effects) if (e.kind == EffectKind::Sound && e.name.find(needle) != std::string::npos) return true;
    return false;
}
bool HasEvent(const std::vector<Effect>& effects, std::string_view tag) {
    for (const auto& e : effects) if (e.kind == EffectKind::TriggerEvent && e.name == tag) return true;
    return false;
}
ClipTable Clips(std::initializer_list<std::pair<const char*, float>> list) {
    ClipTable t;
    for (const auto& [k, v] : list) t.seconds[k] = v;
    return t;
}
Context Far() {
    Context c;
    c.harry = {100000, 100000, 0};
    c.harry_visible = false;
    return c;
}

void TentaculaTests() {
    // Small head: wilt accumulates up to WiltTimeMax, collision off while down.
    {
        TentaculaField field;
        TentaculaHeadConfig h;
        h.actor = 1; h.event = "firsthit";
        field.AddHead(h);
        std::vector<Effect> out;
        Check(field.ApplySpell(1, Spell::Incendio, out), "VT2 owns its Incendio hit");
        Check(HasEvent(out, "firsthit") && HasSound(out, "vt_small_ouch") && HasSound(out, "vt_small_wilt"),
              "first Incendio sends the head Event, ouch and wilt");
        out.clear();
        Check(field.ApplySpell(1, Spell::Incendio, out) && !HasEvent(out, "firsthit") && !HasSound(out, "vt_small_wilt"),
              "second hit: no repeated first-hit Event, no second wilt cue");
        Check(field.heads()[0].stun_timer == 6.0F, "WiltTime accumulates and caps at WiltTimeMax");
        Check(!field.HeadLungeAllowed(1), "wilted head cannot lunge");
        const Context far = Far();
        float down = 0;
        bool collision_off = false;
        for (int i = 0; i < 2000 && field.heads()[0].phase != HeadPhase::Active; ++i) {
            field.Advance(1.0F / 90, far, out);
            down += 1.0F / 90;
            collision_off |= !field.heads()[0].collides;
        }
        Check(collision_off && field.heads()[0].collides, "small head drops collision only while wilted");
        Check(std::abs(down - 8.0F) < 0.1F, "stun clip 1 s + 6 s wilted + wakeup 1 s");
        out.clear();
        Check(field.ApplySpell(1, Spell::Flipendo, out) && out.empty(), "other spells are consumed without effect");
    }
    // stateWiltAndComeBack: SetCollision(false) makes a wilted head / body untouchable.
    {
        TentaculaField field;
        TentaculaHeadConfig h; h.actor = 1; h.link = "sam";
        field.AddHead(h);
        TentaculaRootConfig r; r.actor = 2; r.link = "sam";
        field.AddRoot(r);
        std::vector<Effect> out;
        const Context far = Far();
        Check(field.ApplySpell(2, Spell::Incendio, out), "VT1 burn");
        for (int i = 0; i < 90 * 2; ++i) field.Advance(1.0F / 90, far, out);
        Check(field.heads()[0].phase == HeadPhase::WiltLoop && field.roots()[0].phase == RootPhase::WiltLoop, "both wilted");
        std::vector<Pose> poses;
        field.Poses(poses);
        Check(!poses[0].targetable && !poses[1].targetable, "wilted head and body are not spell targets");
        const float head_timer = field.heads()[0].stun_timer, root_timer = field.roots()[0].stun_timer;
        out.clear();
        Check(field.ApplySpell(2, Spell::Incendio, out) && field.ApplySpell(1, Spell::Incendio, out), "stray projectile is consumed");
        Check(out.empty() && field.heads()[0].stun_timer == head_timer && field.roots()[0].stun_timer == root_timer,
              "a hit with collision off neither re-wilts nor relays to linked heads");
        for (int i = 0; i < 90 * 10; ++i) field.Advance(1.0F / 90, far, out);
        poses.clear();
        field.Poses(poses);
        Check(poses[0].targetable && poses[1].targetable, "wakeup restores the targets");
    }
    // Large head: stun -> stunned (+StunTime while stunned, capped) -> wakeup.
    {
        TentaculaField field;
        TentaculaHeadConfig h;
        h.actor = 2; h.type = TentaculaType::Large; h.stun_time = 3; h.stun_time_max = 5;
        field.AddHead(h);
        std::vector<Effect> out;
        (void)field.ApplySpell(2, Spell::Incendio, out);
        Check(field.heads()[0].phase == HeadPhase::StunRetract && HasSound(out, "vt_big_ouch"), "large head retracts");
        const Context far = Far();
        for (int i = 0; i < 95; ++i) field.Advance(1.0F / 90, far, out);
        Check(field.heads()[0].phase == HeadPhase::Stunned, "retract clip leads to stunned");
        (void)field.ApplySpell(2, Spell::Incendio, out);
        Check(field.heads()[0].stun_timer <= 5.0F && field.heads()[0].stun_timer > 4.5F, "hit while stunned adds StunTime up to StunTimeMax");
        Check(field.heads()[0].collides, "large head keeps collision while stunned");
    }
    // VT1 propagation: link group by name, else by range.
    {
        TentaculaField field;
        TentaculaHeadConfig a; a.actor = 10; a.link = "sam"; a.position = {500, 0, 0};
        TentaculaHeadConfig b; b.actor = 11; b.link = "sam"; b.position = {-900, 0, 0};
        TentaculaHeadConfig c; c.actor = 12; c.link = "max"; c.position = {10, 0, 0};
        TentaculaHeadConfig d; d.actor = 13; d.position = {40, 0, 0};
        TentaculaHeadConfig e; e.actor = 14; e.position = {100, 0, 0};
        for (const auto* h : {&a, &b, &c, &d, &e}) field.AddHead(*h);
        TentaculaRootConfig linked; linked.actor = 20; linked.link = "sam";
        TentaculaRootConfig ranged; ranged.actor = 21; ranged.affect_range = 60;
        field.AddRoot(linked); field.AddRoot(ranged);
        Check((field.LinkedHeads(20) == std::vector<std::int32_t>{10, 11}), "link name reaches every head in the group, any distance");
        Check((field.LinkedHeads(21) == std::vector<std::int32_t>{12, 13}), "unlinked VT1 reaches heads inside fAffectVT2sInThisRange");
        std::vector<Effect> out;
        (void)field.ApplySpell(20, Spell::Incendio, out);
        Check(!field.HeadLungeAllowed(10) && !field.HeadLungeAllowed(11) && field.HeadLungeAllowed(12), "body hit wilts its linked heads");
        Check(field.roots()[0].phase == RootPhase::WiltIntro, "small VT1 wilts itself");
    }
    // Lunge cadence from timingData and the mouth-sphere damage.
    {
        TentaculaField field;
        field.SetClips(Clips({{"attack", 1.0F}}));
        TentaculaHeadConfig h; h.actor = 30; h.start_delay = 0;
        h.timing[0] = {0.5F, 2.0F};
        field.AddHead(h);
        Context c; c.harry = {110, 0, 25};
        std::vector<Effect> out;
        float first_damage = -1, t = 0;
        unsigned lunges = 0;
        HeadPhase last = HeadPhase::Active;
        for (int i = 0; i < 90 * 3; ++i) {
            field.Advance(1.0F / 90, c, out);
            t += 1.0F / 90;
            if (first_damage < 0 && Count(out, EffectKind::DamageHarry)) first_damage = t;
            if (field.heads()[0].phase == HeadPhase::Lunge && last != HeadPhase::Lunge) ++lunges;
            last = field.heads()[0].phase;
        }
        Check(first_damage > 1.0F && first_damage < 1.15F, "lunge after 0.5 s period, hit at fHeadExtendTime/animSpeed");
        Check(Sum(out, EffectKind::DamageHarry) >= 5 && out.front().kind == EffectKind::Sound, "lunge plays attack cue and deals iVTDamageAmount");
        Check(lunges >= 2 && field.heads()[0].timing_index == 0, "zero animSpeed entry wraps timing back to index 0");
        out.clear();
        c.harry_hit_state = true;
        for (int i = 0; i < 90 * 2; ++i) field.Advance(1.0F / 90, c, out);
        Check(Count(out, EffectKind::DamageHarry) == 0, "Harry's hit state blocks repeat damage");
    }
    // Frame-rate independence of the wilt cycle.
    for (float hz : {72.0F, 90.0F, 120.0F}) {
        TentaculaField field;
        TentaculaHeadConfig h; h.actor = 40;
        field.AddHead(h);
        std::vector<Effect> out;
        (void)field.ApplySpell(40, Spell::Incendio, out);
        float t = 0;
        while (field.heads()[0].phase != HeadPhase::Active && t < 30) { field.Advance(1 / hz, Far(), out); t += 1 / hz; }
        Check(std::abs(t - 5.0F) < 0.05F, "wilt cycle duration independent of refresh rate");
    }
    // VT1 bump: 5 damage + stop, once per contact window; disabled when non-blocking.
    {
        TentaculaField field;
        TentaculaRootConfig r; r.actor = 50;
        field.AddRoot(r);
        TentaculaRootConfig ghost; ghost.actor = 51; ghost.position = {0, 1000, 0}; ghost.bump_damage = false;
        field.AddRoot(ghost);
        Context c; c.harry = {80, 0, 0};
        std::vector<Effect> out;
        for (int i = 0; i < 45; ++i) field.Advance(1.0F / 90, c, out);
        Check(Sum(out, EffectKind::DamageHarry) == 5 && Count(out, EffectKind::StopHarry) == 1, "VT1 bump costs 5 once per contact window");
        out.clear();
        c.harry = {0, 1050, 0};
        for (int i = 0; i < 90; ++i) field.Advance(1.0F / 90, c, out);
        Check(out.empty(), "VT1 that does not block players never bumps");
    }
    // Trigger -> bGotoIdleState -> same reaction as Incendio.
    {
        TentaculaField field;
        TentaculaHeadConfig h; h.actor = 60; h.tag = "greenhousevt1hit"; h.wilt_time = 9000; h.wilt_time_max = 9000;
        field.AddHead(h);
        Check(field.Trigger("greenhousevt1hit"), "VT2 receives its Tag");
        std::vector<Effect> out;
        field.Advance(1.0F / 90, Far(), out);
        Check(field.heads()[0].phase == HeadPhase::WiltStun, "triggered head runs HandleIncendioSpell on its next tick");
        for (int i = 0; i < 90 * 60; ++i) field.Advance(1.0F / 90, Far(), out);
        Check(field.heads()[0].phase == HeadPhase::WiltLoop, "WiltTime 9000 (with a 9000 cap) keeps the plant down");
    }
}

void SnareTests() {
    DevilsSnareField field;
    field.SetClips(Clips({{"extend", 2.0F}, {"retract", 2.0F}}));
    for (int i = 0; i < 3; ++i) {
        DevilsSnareConfig s; s.actor = 100 + i;
        field.AddPlant(s);
    }
    DevilsSnareEncounterConfig e; e.actor = 200; e.tag = "devilssnareencounter"; e.defeated_event = "vinesdown"; e.randomize_plants = false;
    field.AddEncounter(e);
    field.Begin(7);
    std::vector<Effect> out;
    for (int i = 0; i < 90 * 20; ++i) field.Advance(1.0F / 90, out);
    for (const auto& p : field.plants()) Check(p.phase == SnarePhase::Grown && p.targetable, "plants finish their first grow");
    Check(field.ApplySpell(100, Spell::Incendio, out) && field.plants()[0].phase == SnarePhase::Receding && HasSound(out, "DS_Hit"),
          "Incendio makes a grown snare recede with a DS_Hit cue");
    for (int i = 0; i < 90 * 7; ++i) field.Advance(1.0F / 90, out);
    Check(field.plants()[0].phase == SnarePhase::Wilted && !field.defeated(), "one wilted plant is not a win");
    out.clear();
    (void)field.ApplySpell(101, Spell::Incendio, out);
    (void)field.ApplySpell(102, Spell::Incendio, out);
    for (int i = 0; i < 90 * 7; ++i) field.Advance(1.0F / 90, out);
    Check(field.defeated() && HasEvent(out, "vinesdown"), "last plant to wilt sends TrigEventWhenDefeated");
    std::size_t vines = 0;
    for (const auto& x : out) vines += x.kind == EffectKind::TriggerEvent && x.name == "vinesdown";
    Check(vines == 1 && Count(out, EffectKind::BossEncounter) == 0, "defeat relays once and never stops an encounter it did not start");
    for (const auto& p : field.plants()) Check(p.phase == SnarePhase::WiltedForGood, "all plants stay down for good");
    for (int i = 0; i < 90 * 60; ++i) field.Advance(1.0F / 90, out);
    for (const auto& p : field.plants()) Check(p.phase == SnarePhase::WiltedForGood, "no regrow after defeat");

    // Regrow after fWiltedTime / fOverAllSnareSpeed; Incendio while wilted resets it.
    DevilsSnareField regrow;
    regrow.SetClips(Clips({{"extend", 1.0F}, {"retract", 0.3F}}));
    DevilsSnareConfig a; a.actor = 1; a.wilted_time = 3; a.overall_speed = 1; a.recede_speed = 1;
    DevilsSnareConfig b; b.actor = 2;
    regrow.AddPlant(a); regrow.AddPlant(b);
    regrow.Begin(1);
    for (int i = 0; i < 90 * 10; ++i) regrow.Advance(1.0F / 90, out);
    (void)regrow.ApplySpell(1, Spell::Incendio, out);
    for (int i = 0; i < 90 * 2; ++i) regrow.Advance(1.0F / 90, out);
    Check(regrow.plants()[0].phase == SnarePhase::Wilted, "receded");
    (void)regrow.ApplySpell(1, Spell::Incendio, out);
    Check(regrow.plants()[0].wilted_timer == 0, "Incendio on a wilted snare restarts its timer");
    for (int i = 0; i < 90 * 4; ++i) regrow.Advance(1.0F / 90, out);
    Check(regrow.plants()[0].phase == SnarePhase::Growing, "a lone wilted snare regrows");

    // bTargetOnlyWhenFullyGrown hides a regrowing plant from spells.
    DevilsSnareField strict;
    strict.SetClips(Clips({{"extend", 1.0F}, {"retract", 0.2F}}));
    DevilsSnareConfig s; s.actor = 5; s.target_only_when_fully_grown = true; s.wilted_time = 0.3F; s.overall_speed = 1; s.recede_speed = 1; s.grow_speed = 0.1F;
    strict.AddPlant(s); strict.AddPlant(b);
    strict.Begin(3);
    for (int i = 0; i < 90 * 20; ++i) strict.Advance(1.0F / 90, out);
    (void)strict.ApplySpell(5, Spell::Incendio, out);
    Check(!strict.plants()[0].targetable, "receding strict snare is not a target");
    for (int i = 0; i < 90 * 2; ++i) strict.Advance(1.0F / 90, out);
    Check(strict.plants()[0].phase == SnarePhase::Growing && !strict.plants()[0].targetable, "regrowing strict snare stays untargetable");

    // The encounter's kill timer only runs once triggered.
    DevilsSnareField timed;
    DevilsSnareConfig only; only.actor = 9;
    timed.AddPlant(only);
    DevilsSnareEncounterConfig enc; enc.actor = 10; enc.tag = "timer"; enc.time_limit = 30; enc.randomize_plants = false;
    timed.AddEncounter(enc);
    out.clear();
    for (int i = 0; i < 90 * 40; ++i) timed.Advance(1.0F / 90, out);
    Check(Count(out, EffectKind::KillHarry) == 0, "untriggered encounter never kills");
    Check(timed.Trigger("timer", out) && Count(out, EffectKind::BossEncounter) == 1, "Trigger starts the boss encounter");
    float t = 0, death = -1;
    for (int i = 0; i < 90 * 40 && death < 0; ++i) { timed.Advance(1.0F / 90, out); t += 1.0F / 90; if (Count(out, EffectKind::KillHarry)) death = t; }
    Check(death > 29 && death < 30.5F, "vine kills at 97.5 % of its grow time (1 s polling)");
}

void SpikyTests() {
    SpikyBushField field;
    field.SetClips(Clips({{"idle", 1.0F}, {"wither", 2.0F}}));
    SpikyBushConfig b; b.actor = 1;
    field.Add(b);
    Context c; c.harry = {150, 0, 0};
    std::vector<Effect> out;
    float t = 0, first = -1;
    for (int i = 0; i < 90 * 3; ++i) {
        field.Advance(1.0F / 90, c, out);
        t += 1.0F / 90;
        if (first < 0 && HasSound(out, "spiky_bush_shootlots")) { first = t; Check(field.spikes().size() == 8, "volley is 8 spikes"); }
    }
    Check(first > 0.9F && first < 2.1F, "volley after Rand(2) wait plus one idle cycle");
    Check(Sum(out, EffectKind::DamageHarry) >= 1 && SpikyBushField::Armed(field.bushes()[0]), "spike hits for 1, proximity volley never wilts the bush");
    for (const auto& e : out) if (e.kind == EffectKind::DamageHarry) Check(e.name == "Spiked" && e.amount == 1, "spike damage type");

    SpikyBushField quiet;
    quiet.Add(b);
    out.clear();
    Context cut = c; cut.cutscene = true;
    for (int i = 0; i < 90 * 5; ++i) quiet.Advance(1.0F / 90, cut, out);
    Check(out.empty() && quiet.spikes().empty(), "no volley during cutscenes");
    Context far = c; far.harry = {250, 0, 0};
    for (int i = 0; i < 90 * 5; ++i) quiet.Advance(1.0F / 90, far, out);
    Check(out.empty(), "no volley beyond 200 uu");

    out.clear();
    Check(quiet.ApplySpell(1, Spell::Incendio, far, out) && field.Owns(1), "spell hits a bush");
    Check(HasSound(out, "shootlots") && quiet.spikes().size() == 8 && !SpikyBushField::Armed(quiet.bushes()[0]), "spell: last volley, then thornless");
    std::vector<Pose> poses;
    quiet.Poses(poses);
    Check(!poses[0].collides && !poses[0].targetable && poses[0].clip == "wither" && !poses[0].loop, "withered bush has no collision and plays wither");
    out.clear();
    for (int i = 0; i < 95; ++i) quiet.Advance(1.0F / 90, far, out);
    Check(HasSound(out, "spiky_bush_wilt"), "wilt sound one second into the wither");
    out.clear();
    Check(quiet.ApplySpell(1, Spell::Flipendo, far, out) && out.empty(), "dead bush ignores further spells");

    SpikyBushField bump;
    bump.Add(b);
    Context touch; touch.harry = {50, 0, 0};
    out.clear();
    bump.Advance(1.0F / 90, touch, out);
    Check(Count(out, EffectKind::StopHarry) == 1 && bump.spikes().size() == 8 && !SpikyBushField::Armed(bump.bushes()[0]),
          "bump stops Harry, fires and wilts the bush");
}

void DoxieTests() {
    DoxieField field;
    field.SetClips(Clips({{"hover_to_fly", 0.5F}, {"hover_to_spin", 0.5F}}));
    DoxieConfig d; d.actor = 1; d.position = {0, 0, 100}; d.attack_on_sight = true; d.tag = "doxie1";
    field.Add(d);
    Context c; c.harry = {500, 0, 100};
    std::vector<Effect> out;
    bool swooped = false;
    float hit = -1, t = 0;
    for (int i = 0; i < 90 * 8 && hit < 0; ++i) {
        field.Advance(1.0F / 90, c, out);
        t += 1.0F / 90;
        swooped |= field.doxies()[0].phase == DoxiePhase::SwoopDive;
        if (Count(out, EffectKind::DamageHarry)) hit = t;
    }
    Check(swooped && hit > 0 && Sum(out, EffectKind::DamageHarry) == 5, "sight -> takeoff -> chase -> swoop -> nDoxieDamage");
    Check(field.doxies()[0].phase == DoxiePhase::Backoff, "after the hit it backs off home");
    for (int i = 0; i < 90 * 4 && field.doxies()[0].phase == DoxiePhase::Backoff; ++i) field.Advance(1.0F / 90, c, out);
    Check(field.doxies()[0].phase == DoxiePhase::MoveToScowl, "home reached -> attacks again");
    out.clear();
    Check(field.ApplySpell(1, Spell::Flipendo, out) && field.doxies()[0].phase == DoxiePhase::KnockbackSpin, "Flipendo knocks it back");
    bool defeated_sound = false;
    for (int i = 0; i < 90 * 3; ++i) { field.Advance(1.0F / 90, c, out); defeated_sound |= HasSound(out, "doxy_defeated"); }
    Check(defeated_sound && HasSound(out, "doxy_stunned") && HasSound(out, "doxy_run_away"), "strength 0: defeated, stunned, run-away cues");
    Check(field.doxies()[0].phase == DoxiePhase::Gone && Count(out, EffectKind::Defeated) == 1, "KillDoxie removes it once");
    std::vector<Pose> poses;
    field.Poses(poses);
    Check(!poses[0].visible && !poses[0].targetable, "gone doxie is hidden");
    Check(!field.Trigger("doxie1"), "dead doxie ignores its Tag");

    // bCollideWorld: a wall at x=150 keeps the doxie on its side and the chase gives up instead of hanging.
    DoxieField walled;
    walled.SetClips(Clips({{"hover_to_fly", 0.5F}, {"hover_to_spin", 0.5F}}));
    walled.Add(d);
    const std::function<bool(const Vec3&, const Vec3&)> wall = [](const Vec3& from, const Vec3& to) {
        return (from[0] < 150) != (to[0] < 150); };
    Context blocked = c;
    blocked.world_blocked = &wall;
    out.clear();
    float furthest = 0;
    bool left_home = false;
    for (int i = 0; i < 90 * 20; ++i) {
        walled.Advance(1.0F / 90, blocked, out);
        furthest = std::max(furthest, walled.doxies()[0].position[0]);
        left_home |= walled.doxies()[0].position[0] > 60;
    }
    Check(left_home && furthest < 150 && Count(out, EffectKind::DamageHarry) == 0, "a doxie does not fly through a wall");

    // CutScene Teleport = SetLocation: from the far side of the wall the same doxie reaches Harry, and
    // Backoff still heads for its placement (Doxie1.home).
    DoxieField moved;
    moved.SetClips(Clips({{"hover_to_fly", 0.5F}, {"hover_to_spin", 0.5F}}));
    moved.Add(d);
    Check(!moved.Place(99, {200, 0, 100}) && moved.Place(1, {200, 0, 100}) && moved.doxies()[0].position == Vec3{200, 0, 100} &&
          moved.doxies()[0].home == d.position, "Place moves the doxie, not its home");
    out.clear();
    for (int i = 0; i < 90 * 20 && !Count(out, EffectKind::DamageHarry); ++i) moved.Advance(1.0F / 90, blocked, out);
    Check(Count(out, EffectKind::DamageHarry) == 1 && moved.doxies()[0].phase == DoxiePhase::Backoff, "a teleported doxie attacks from its mark");
    Check(!field.Place(1, {200, 0, 100}), "a gone doxie is not brought back");

    // bMoveAround=False (idlehover) has no spell handler.
    DoxieField idle;
    DoxieConfig h; h.actor = 2; h.move_around = false; h.tag = "doxiecv";
    idle.Add(h);
    out.clear();
    (void)idle.ApplySpell(2, Spell::Flipendo, out);
    Check(idle.doxies()[0].phase == DoxiePhase::Hover, "idlehover ignores Flipendo");
    Check(idle.Trigger("doxiecv") && idle.doxies()[0].phase == DoxiePhase::PreMoveTakeoff, "Trigger starts the attack");
    (void)idle.ApplySpell(2, Spell::Flipendo, out);
    Check(idle.doxies()[0].phase == DoxiePhase::KnockbackSpin, "attacking doxie is knocked back");

    // Patrol path via TriggerSetBaseCharOnPatrolPath, pause, EventToSend.
    DoxieField patrol;
    std::vector<PatrolPoint> points(2);
    points[0].actor = 100; points[0].next = 101; points[0].position = {200, 0, 100};
    points[1].actor = 101; points[1].position = {200, 200, 100}; points[1].pause = 0.5F; points[1].event_to_send = "arrived";
    patrol.SetPatrolPoints(points);
    DoxieConfig p; p.actor = 3; p.position = {0, 0, 100}; p.tag = "doxie1";
    patrol.Add(p);
    Check(patrol.SetOnPatrolPath("doxie1", 100) && patrol.doxies()[0].phase == DoxiePhase::PatrolMove, "patrol trigger starts the path");
    out.clear();
    for (int i = 0; i < 90 * 4; ++i) patrol.Advance(1.0F / 90, Far(), out);
    Check(HasEvent(out, "arrived") && patrol.doxies()[0].phase == DoxiePhase::Hover, "path runs, sends EventToSend, ends hovering");
    Check(Distance(patrol.doxies()[0].position, points[1].position) <= 50.0F, "doxie stopped within fNavPointColRadius of the last point");
}

void CrabTests() {
    // Find where a shot is after 0.25 s, then stand Harry there.
    Vec3 sample{};
    {
        FireCrabField probe;
        probe.SetClips(Clips({{"attack", 0.2F}, {"throwobject2", 0.2F}}));
        FireCrabConfig c; c.actor = 1; c.attack_range = 100000;
        probe.Add(c);
        Context ctx; ctx.harry = {3000, 0, 0};
        std::vector<Effect> out;
        float since = -1;
        for (int i = 0; i < 90 * 4; ++i) {
            probe.Advance(1.0F / 90, ctx, out);
            if (since < 0 && !probe.shots().empty()) since = 0;
            else if (since >= 0) { since += 1.0F / 90; if (since >= 0.25F && !probe.shots().empty()) { sample = probe.shots()[0].position; break; } }
        }
        Check(sample[0] > 50 && std::abs(sample[1]) < 1, "shot flies toward Harry's bearing");
    }
    {
        FireCrabField field;
        field.SetClips(Clips({{"attack", 0.2F}, {"throwobject2", 0.2F}}));
        FireCrabConfig c; c.actor = 1;
        field.Add(c);
        Context ctx; ctx.harry = {sample[0], 0, sample[2]};
        std::vector<Effect> out;
        for (int i = 0; i < 90 * 4; ++i) field.Advance(1.0F / 90, ctx, out);
        Check(HasSound(out, "Fire_Crab_SeeHarry") && HasSound(out, "Fire_Crab_Blast") && Sum(out, EffectKind::DamageHarry) >= 5,
              "crab in range sees Harry, blasts, spellFire hits for 5");
        Context hidden = ctx; hidden.harry_visible = false;
        FireCrabField blind;
        blind.Add(c);
        out.clear();
        for (int i = 0; i < 90 * 6; ++i) blind.Advance(1.0F / 90, hidden, out);
        Check(blind.shots().empty() && !HasSound(out, "SeeHarry"), "unseen Harry is never targeted");
    }
    // Hits to flip by size, time on back, slide.
    {
        FireCrabField field;
        field.SetClips(Clips({{"attack", 0.25F}, {"throwobject2", 0.25F}, {"flipover", 0.5F}, {"flipback", 0.5F}}));
        FireCrabConfig small; small.actor = 1; small.size = CrabSize::Small;
        FireCrabConfig medium; medium.actor = 2; medium.size = CrabSize::Medium; medium.position = {1000, 0, 0};
        field.Add(small); field.Add(medium);
        const Context far = Far();
        std::vector<Effect> out;
        Context near; near.harry = {-100, 0, 0}; near.harry_visible = false;
        Check(field.ApplySpell(1, Spell::Flipendo, near, out) && field.crabs()[0].phase == CrabPhase::FlipOver, "small crab flips on one hit");
        Check(field.ApplySpell(2, Spell::Flipendo, near, out) && field.crabs()[1].phase == CrabPhase::HitBySpell, "medium crab needs a second hit");
        (void)field.ApplySpell(2, Spell::Flipendo, near, out);
        Check(field.crabs()[1].phase == CrabPhase::FlipOver, "second hit flips the medium crab");
        out.clear();
        Check(field.ApplySpell(1, Spell::Incendio, near, out) && out.empty(), "only Flipendo affects a crab");
        for (int i = 0; i < 60; ++i) field.Advance(1.0F / 90, far, out);
        Check(field.crabs()[0].phase == CrabPhase::OnBack && HasSound(out, "Fire_Crab_Dazed"), "flipover clip -> dazed on its back");
        const auto before = field.crabs()[0].position;
        (void)field.ApplySpell(1, Spell::Flipendo, near, out);
        for (int i = 0; i < 90; ++i) field.Advance(1.0F / 90, far, out);
        Check(field.crabs()[0].position[0] > before[0] + 100, "Flipendo on a flipped crab slides it away from Harry");
        float t = 0;
        while (field.crabs()[0].phase != CrabPhase::Wander && t < 20) { field.Advance(1.0F / 90, far, out); t += 1.0F / 90; }
        Check(t > 4.4F && t < 5.6F, "restarted flip: 0.5 s flipover + 5 s on back + 0.5 s flipback, 1 s already elapsed");
        Check(field.ZonePain(1) && !field.Owns(1), "ZonePain destroys a crab");
    }
    // A flipped crab slid by repeated Flipendo stops at a wall (MoveSmooth).
    {
        FireCrabField field;
        field.SetClips(Clips({{"attack", 0.25F}, {"throwobject2", 0.25F}, {"flipover", 0.5F}, {"flipback", 0.5F}}));
        FireCrabConfig c; c.actor = 1; c.size = CrabSize::Small; c.move_around = false;
        field.Add(c);
        const std::function<bool(const Vec3&, const Vec3&)> wall = [](const Vec3& from, const Vec3& to) {
            return (from[0] < 190.0F) != (to[0] < 190.0F);
        };
        Context near; near.harry = {-100, 0, 0}; near.harry_visible = false; near.world_blocked = &wall;
        Context far = Far(); far.world_blocked = &wall;
        std::vector<Effect> out;
        (void)field.ApplySpell(1, Spell::Flipendo, near, out);
        Check(field.crabs()[0].phase == CrabPhase::FlipOver, "wall test: crab flipped");
        for (int hit = 0; hit < 3; ++hit) {
            (void)field.ApplySpell(1, Spell::Flipendo, near, out);
            for (int i = 0; i < 30; ++i) field.Advance(1.0F / 90, far, out);
        }
        for (int i = 0; i < 90 * 4; ++i) field.Advance(1.0F / 90, far, out);
        Check(field.crabs()[0].position[0] < 190.0F && field.crabs()[0].position[0] > 50.0F,
              "repeated Flipendo slides the flipped crab up to the wall, never through it");
        Check(field.crabs()[0].slide_speed == 0.0F, "blocked slide stops dead");
    }
    // stateAsleep wakes inside fWakeupDistance.
    {
        FireCrabField field;
        FireCrabConfig c; c.actor = 3; c.start_asleep = true; c.attack_range = 10;
        field.Add(c);
        Context ctx; ctx.harry = {150, 0, 0}; ctx.harry_visible = false;
        std::vector<Effect> out;
        for (int i = 0; i < 100; ++i) field.Advance(1.0F / 90, ctx, out);
        Check(HasSound(out, "Fire_Crab_SeeHarry"), "asleep crab wakes within 200 uu (1 s poll)");
    }
}

void GnomeTests() {
    GnomeHideField field;
    GnomeHideConfig g; g.actor = 1; g.tag = "gnomeaa"; g.event = "out22"; g.has_safespot = true; g.safespot = {300, 0, 0};
    field.Add(g);
    Context c; c.harry = {-300, 0, 0}; c.harry_beans = 10;
    std::vector<Effect> out;
    for (int i = 0; i < 90; ++i) field.Advance(1.0F / 90, c, out);
    Check(field.gnomes()[0].phase == GnomeHidePhase::WaitForTrigger, "gnome waits for its Tag");
    Check(field.Trigger("gnomeaa", c) && field.gnomes()[0].phase == GnomeHidePhase::Hide, "Trigger sends it to hide");
    bool watched = false, attacked = false, picked = false, retraced = false, rehid = false;
    float steal = 0, damage = 0;
    for (int i = 0; i < 90 * 30; ++i) {
        field.Advance(1.0F / 90, c, out);
        const auto phase = field.gnomes()[0].phase;
        watched |= phase == GnomeHidePhase::Watch;
        attacked |= phase == GnomeHidePhase::Attack;
        picked |= phase == GnomeHidePhase::PickupBeans;
        retraced |= phase == GnomeHidePhase::FindHide;
        rehid |= retraced && phase == GnomeHidePhase::Hide;
        if (rehid) break;
    }
    steal = Sum(out, EffectKind::StealBeans);
    damage = Sum(out, EffectKind::DamageHarry);
    Check(watched && attacked, "hides at the safespot, watches, then attacks on sight");
    Check(damage == 2 && steal == 3 && Count(out, EffectKind::SpawnBeans) == 1, "bump: iDamageCaused and up to 3 stolen beans");
    Check(picked && retraced && rehid, "bean phase, path retrace, hide again");
    Check(HasSound(out, "gnome_sfx.laugh") && HasSound(out, "gnome_sfx.spoth"), "laugh on steal, spoth on sight");
    out.clear();
    Check(field.ApplySpell(1, Spell::Flipendo, out) && field.gnomes()[0].phase == GnomeHidePhase::Knockback, "Flipendo knocks it down");
    for (int i = 0; i < 90 * 10; ++i) field.Advance(1.0F / 90, c, out);
    Check(HasEvent(out, "out22") && Count(out, EffectKind::Defeated) == 1, "stunned gnome fires its Event once");
    (void)field.ApplySpell(1, Spell::Flipendo, out);
    for (int i = 0; i < 90 * 10; ++i) field.Advance(1.0F / 90, c, out);
    std::size_t events = 0;
    for (const auto& e : out) events += e.kind == EffectKind::TriggerEvent;
    Check(events == 1, "stunned gnome ignores spells and never re-fires");
    std::vector<Pose> poses;
    field.Poses(poses);
    Check(!poses[0].collides && !poses[0].targetable, "stunned gnome has no collision");

    GnomeHideField poor;
    poor.Add(g);
    Context broke = c; broke.harry_beans = 1; broke.harry = {320, 0, 0};
    (void)poor.Trigger("gnomeaa", broke);
    out.clear();
    for (int i = 0; i < 90 * 15 && Count(out, EffectKind::StealBeans) == 0; ++i) poor.Advance(1.0F / 90, broke, out);
    Check(Sum(out, EffectKind::StealBeans) == 1, "cannot steal more beans than Harry has");
    Check(poor.RestoreDefeated(1) && poor.gnomes()[0].phase == GnomeHidePhase::Stunned, "checkpoint restores a defeated gnome seated");
}

void HazardTests() {
    PainZones pain;
    PainZoneConfig z; z.actor = 7; z.zone = 3; z.pain = true; z.damage_per_second = 200; z.tag = "lava"; z.damage_type = "burned";
    pain.Add(z);
    PainZoneConfig off; off.actor = 8; off.zone = 4; off.damage_per_second = 10; off.tag = "later"; off.damage_type = "burned";
    pain.Add(off);
    std::vector<Effect> out;
    ZoneSample all{3, 3, 3};
    pain.Advance(0.02F, all, false, out);
    Check(Sum(out, EffectKind::DamageHarry) == 200, "first pain tick 0.01 s after entry, full depth = DamagePerSec");
    out.clear();
    for (int i = 0; i < 90; ++i) pain.Advance(1.0F / 90, all, false, out);
    Check(Count(out, EffectKind::DamageHarry) == 1, "then once per second");
    out.clear();
    ZoneSample feet{3, 0, 0};
    pain.Advance(0.5F, {}, false, out);
    pain.Advance(0.02F, feet, false, out);
    Check(Sum(out, EffectKind::DamageHarry) == 80, "feet only: 0.4 depth, leaving the zone re-arms the entry tick");
    out.clear();
    ZoneSample later{4, 4, 4};
    pain.Advance(2.0F, later, false, out);
    Check(out.empty() && pain.Trigger("later"), "pain off until ZoneInfo is triggered");
    pain.Advance(2.0F, later, false, out);
    Check(Sum(out, EffectKind::DamageHarry) == 20, "triggered zone hurts (two ticks in 2 s)");

    // Harry.TakeDamage: 'ZonePain' (PainTimer's default) and 'pit' are
    // hit_InstantPitDeath, not health damage.
    PainZones pit;
    PainZoneConfig fire; fire.actor = 9; fire.zone = 5; fire.pain = true; fire.damage_per_second = 200;
    pit.Add(fire);
    PainZoneConfig named; named.actor = 10; named.zone = 6; named.pain = true; named.damage_per_second = 50; named.damage_type = "pit";
    pit.Add(named);
    out.clear();
    for (int i = 0; i < 90 * 3; ++i) pit.Advance(1.0F / 90, ZoneSample{5, 0, 0}, false, out);
    Check(Count(out, EffectKind::PitDeath) == 1 && Count(out, EffectKind::DamageHarry) == 0 && out[0].name == "ZonePain",
          "untyped pain zone is one pit death per entry, no health damage");
    out.clear();
    pit.Advance(0.1F, {}, false, out);
    pit.Advance(0.02F, ZoneSample{6, 6, 6}, false, out);
    Check(Count(out, EffectKind::PitDeath) == 1 && out[0].name == "pit", "DamageType 'pit' is a pit death too");
    out.clear();
    pit.Advance(0.1F, {}, false, out);
    pit.Advance(0.02F, ZoneSample{5, 5, 5}, true, out);
    Check(out.empty(), "no pit death during a cutscene");

    SpecialDamage special;
    special.Add({1, "damageevent", "", 2, false});
    special.Add({2, "deathevent", "", 500, false});
    special.Add({3, "kill", "", 0, true});
    special.Add({4, "pitevent", "pit", 10, false});
    out.clear();
    Check(special.Trigger("damageevent", false, out) && Sum(out, EffectKind::DamageHarry) == 2, "DamageInstigator damage");
    Check(special.TriggerActor(2, false, out) && Sum(out, EffectKind::DamageHarry) == 502, "500-damage death pit");
    Check(special.TriggerActor(3, false, out) && Count(out, EffectKind::KillHarry) == 1, "KillInstigator kills");
    Check(special.TriggerActor(4, false, out) && Count(out, EffectKind::PitDeath) == 1, "DamageInstigator 'pit' is a pit death");

    Blockers blockers;
    BlockerConfig cyl; cyl.actor = 1; cyl.radius = 50; cyl.height = 50;
    blockers.Add(cyl);
    Vec3 harry{40, 0, 0};
    Check(blockers.ResolvePlayer(harry, 15, 42) && std::abs(harry[0] - 65) < 1e-3F, "cylinder pushes Harry out radially");
    harry = {0, 0, 88};
    Check(blockers.ResolvePlayer(harry, 15, 42) && std::abs(harry[2] - 92) < 1e-3F, "Harry near the top stands on it");
    Check(blockers.SetOffset(1, {0, 0, 512}), "MoveTheBlockPlayer lifts it");
    harry = {40, 0, 0};
    Check(!blockers.ResolvePlayer(harry, 15, 42), "lifted blocker no longer blocks");
    Blockers box;
    BlockerConfig b; b.actor = 2; b.shape = BlockerShape::Box; b.radius = 100; b.width = 20; b.height = 50; b.rotation = {0, kTau / 4, 0};
    box.Add(b);
    harry = {-1, 10, 0};
    Check(box.ResolvePlayer(harry, 15, 42) && std::abs(harry[0] + 35) < 1e-3F && std::abs(harry[1] - 10) < 1e-3F,
          "CT_Box pushes out along its thin local axis");
    Blockers players;
    BlockerConfig bp; bp.actor = 3; bp.blocks_actors = false;
    players.Add(bp);
    Check(!players.BlocksActorSegment({-100, 0, 0}, {100, 0, 0}), "BlockPlayer lets projectiles through");
    BlockerConfig ba = bp; ba.actor = 4; ba.blocks_actors = true;
    players.Add(ba);
    Check(players.BlocksActorSegment({-100, 0, 0}, {100, 0, 0}), "BlockAll stops projectiles");
    Blockers ring;
    BlockerConfig disc; disc.actor = 5; disc.shape = BlockerShape::OrientedCylinder; disc.radius = 100; disc.height = 5;
    disc.rotation = {kTau / 4, 0, 0};
    ring.Add(disc);
    Check(Blockers::Contains(ring.blockers()[0], {0, 0, 90}) && !Blockers::Contains(ring.blockers()[0], {50, 0, 0}),
          "oriented cylinder pitched 90 deg stands as a vertical disc");
}

// Synthetic census helpers.
wand::Hp1ClassDefaultProperty FloatProp(const char* name, float v, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p; p.name = name; p.array_index = index;
    p.value.resize(4); std::memcpy(p.value.data(), &v, 4);
    return p;
}
wand::Hp1ClassDefaultProperty IntProp(const char* name, std::int32_t v) {
    wand::Hp1ClassDefaultProperty p; p.name = name;
    p.value.resize(4); std::memcpy(p.value.data(), &v, 4);
    return p;
}
wand::Hp1ClassDefaultProperty NameProp(const char* name, const char* v) {
    wand::Hp1ClassDefaultProperty p; p.name = name; p.text_value = v; p.text_value_serialized = true;
    return p;
}
wand::Hp1ClassDefaultProperty BoolProp(const char* name, bool v) {
    wand::Hp1ClassDefaultProperty p; p.name = name; p.boolean_value = v; p.boolean_value_serialized = true;
    return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref, const char* name, const char* cls, Vec3 at, const char* tag = "", const char* event = "") {
    wand::Hp1ActorVisual a;
    a.actor_reference = ref; a.object_name = name; a.qualified_class_name = cls;
    a.location_unreal = {at[0], at[1], at[2]};
    a.tag = tag; a.event = event;
    return a;
}

void DirectorTests() {
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    auto root = Actor(10, "VenomousTent1", "Hog2.VenomousTent1", {0, 0, 0});
    root.serialized_properties = {NameProp("VT_1_2_LinkName", "Sam")};
    auto head = Actor(11, "VenomousTent2", "Hog2.VenomousTent2", {2000, 0, 0}, "", "FirstHit");
    head.serialized_properties = {NameProp("VT_1_2_LinkName", "Sam"), FloatProp("timingData", 0), FloatProp("WiltTime", 9000)};
    head.serialized_properties[1].value.resize(8);   // struct (period, speed)
    auto snare = Actor(12, "DevilsSnare0", "Hog2.DevilsSnare", {500, 0, 0});
    snare.serialized_properties = {FloatProp("fWiltedTime", 9999), BoolProp("bTargetOnlyWhenFullyGrown", true)};
    auto encounter = Actor(13, "DevilsSnareEncounter0", "Hog2.DevilsSnareEncounter", {500, 0, 0});
    encounter.serialized_properties = {NameProp("TrigEventWhenDefeated", "VinesDown"), FloatProp("fTimeLimit", 300000), BoolProp("bRandomizePlants", false)};
    auto bush = Actor(14, "SpikyBush0", "Hub2.SpikyBush", {-500, 0, 0});
    auto doxie = Actor(15, "Doxie0", "Hog2.Doxie1", {0, 800, 100}, "Doxie1");
    doxie.serialized_properties = {BoolProp("bAttackOnSight", true), FloatProp("AirSpeed", 175)};
    auto set_path = Actor(16, "TriggerSetBaseCharOnPatrolPath0", "HPBase.TriggerSetBaseCharOnPatrolPath", {0, 0, 0}, "TriggerSetBaseCharOnPatrolPath", "Doxie1");
    set_path.serialized_properties = {NameProp("DestPatrolPoint_ObjectName", "PatrolPoint0")};
    auto p0 = Actor(17, "PatrolPoint0", "Engine.PatrolPoint", {0, 900, 100});
    p0.serialized_properties = {NameProp("NextPatrol_ObjectName", "PatrolPoint1")};
    auto p1 = Actor(18, "PatrolPoint1", "Engine.PatrolPoint", {100, 900, 100});
    p1.serialized_properties = {FloatProp("pausetime", 1)};
    auto damage = Actor(19, "SpecialEvent1", "Engine.SpecialEvent", {0, 0, 0}, "DamageEvent");
    damage.initial_state = "DamageInstigator";
    damage.serialized_properties = {IntProp("Damage", 2)};
    auto block = Actor(20, "BlockPlayer1", "Engine.BlockPlayer", {0, -500, 0}, "TreeBlocker");
    block.collision_radius = 64; block.collision_radius_serialized = true;
    auto gnome = Actor(21, "Tut1Gnome0", "Tut1.Tut1Gnome", {0, 300, 0}, "GnomeAA", "out22");
    gnome.serialized_properties = {NameProp("safespot", "HPoint0")};
    auto hpoint = Actor(22, "HPoint0", "HarryPotter.HPoint", {0, 600, 0});
    auto zone = Actor(23, "ZoneInfo0", "Engine.ZoneInfo", {0, 0, -500});
    zone.serialized_properties = {BoolProp("bPainZone", true), IntProp("DamagePerSec", 200)};
    auto crab = Actor(24, "FireCrab1", "Hog2.FireCrab", {3000, 3000, 0}, "FireCrab");
    census.actors = {root, head, snare, encounter, bush, doxie, set_path, p0, p1, damage, block, gnome, hpoint, zone, crab};

    CreatureCensus parsed;
    const std::map<std::int32_t, std::uint8_t> zones{{23, 5}};
    std::string error;
    Check(LoadCreatureCensus(census, parsed, &zones, &error), "synthetic census loads");
    Check(parsed.heads.size() == 1 && parsed.roots.size() == 1 && parsed.snares.size() == 1 && parsed.encounters.size() == 1 &&
          parsed.bushes.size() == 1 && parsed.doxies.size() == 1 && parsed.gnomes.size() == 1 && parsed.crabs.size() == 1 &&
          parsed.patrol_points.size() == 2 && parsed.patrol_triggers.size() == 1 && parsed.special_damage.size() == 1 &&
          parsed.blockers.size() == 1 && parsed.pain_zones.size() == 1, "every supported class is parsed");
    Check(parsed.heads[0].link == "sam" && parsed.heads[0].event == "firsthit" && parsed.heads[0].wilt_time == 9000 &&
          parsed.heads[0].wilt_time_max == 6, "VT2 instance overrides, class defaults elsewhere");
    Check(parsed.encounters[0].defeated_event == "vinesdown" && parsed.snares[0].target_only_when_fully_grown &&
          parsed.snares[0].wilted_time == 9999, "snare + encounter overrides");
    Check(parsed.gnomes[0].has_safespot && parsed.gnomes[0].safespot[1] == 600, "safespot resolves to the HPoint location");
    Check(parsed.doxies[0].tag == "doxie1" && parsed.doxies[0].air_speed == 175 && parsed.doxies[0].attack_on_sight, "doxie overrides");
    Check(parsed.patrol_points[0].next == 18 && parsed.pain_zones[0].zone == 5 && parsed.blockers[0].radius == 64, "links and sizes");
    Check(parsed.bushes[0].draw_scale == 2.4F && parsed.crabs[0].size == CrabSize::Medium, "class defaults for unset fields");

    CreatureDirector director;
    Check(director.Load(parsed), "director loads");
    Check(director.Owns(11) && director.Owns(19) && !director.Owns(17), "ownership covers creatures and hazards, not nav points");
    const auto targets = director.SpellTargets();
    std::size_t incendio_targets = 0;
    for (const auto& t : targets) incendio_targets += t.vulnerable == Spell::Incendio;
    Check(incendio_targets == 4, "VT1, VT2, snare and bush are Incendio targets");
    const Context far = Far();
    Check(director.ApplySpell(10, Spell::Incendio, far), "Incendio hook routes to the VT1");
    auto effects = director.DrainEffects();
    Check(HasEvent(effects, "firsthit"), "linked head reacts across 2000 uu and fires its Event");
    Check(director.TriggerActor(19, far) && Sum(director.DrainEffects(), EffectKind::DamageHarry) == 2, "SpecialEvent damage via graph relay");
    Check(director.TriggerActor(16, far) && director.doxies().doxies()[0].phase == DoxiePhase::PatrolMove, "patrol trigger puts the doxie on its path");
    Check(director.Trigger("gnomeaa", far) && director.gnomes().gnomes()[0].phase == GnomeHidePhase::Hide, "gnome Tag reaches the hide phase");
    Check(director.ApplySpell(14, Spell::Flipendo, far), "bush burns to any spell");
    Check(director.ApplySpell(15, Spell::Flipendo, far), "doxie hit routed");
    for (int i = 0; i < 90 * 5; ++i) director.Advance(1.0F / 90, far, ZoneSample{5, 5, 5});
    effects = director.DrainEffects();
    Check(Count(effects, EffectKind::PitDeath) == 1, "untyped fire pain zone is a pit death through the director");
    const auto saved = director.Serialize();
    CreatureDirector restored;
    Check(restored.Load(parsed) && restored.Restore(saved) && restored.Serialize() == saved, "checkpoint round trip");
    Check(!SpikyBushField::Armed(restored.bushes().bushes()[0]) && restored.doxies().doxies()[0].phase == DoxiePhase::Gone,
          "restored bush stays burnt, doxie stays gone");
    Check(!restored.Restore("CR1 1 0") && !restored.Restore(saved + " X") && !restored.Restore("junk"), "foreign or malformed state rejected");
    Check(!director.ApplySpell(17, Spell::Incendio, far), "non-creature actors are not consumed");

    // MapEventGraph relays a Tag to an Event-less doxie as actor_trigger.
    wand::Hp1ActorVisualCensus graph_census;
    graph_census.status = wand::Hp1ProfileStatus::ok;
    auto trigger = Actor(30, "Trigger2", "Engine.Trigger", {0, 0, 0}, "Trigger", "doxieCV");
    auto cv = Actor(31, "Doxie1", "Hog2.Doxie1", {0, 0, 0}, "doxieCV");
    graph_census.actors = {trigger, cv};
    hpvr::quest::MapEventGraph graph;
    Check(graph.Load(graph_census), "graph loads creature receivers");
    Check(graph.Touch(30), "trigger touch dispatches");
    (void)graph.Advance(0.1F);
    bool relayed = false;
    for (const auto& e : graph.DrainEffects())
        relayed |= e.kind == hpvr::quest::MapEventKind::actor_trigger && e.actor_reference == 31;
    Check(relayed, "Event-less Doxie1 receives its Tag through the graph");
}

// Seconds of 90 Hz ticks while `still()` holds.
template <class Probe>
float TimeWhile(CreatureDirector& director, Probe still, float limit = 60) {
    const Context far = Far();
    float t = 0;
    while (still() && t < limit) { director.Advance(1.0F / 90, far); t += 1.0F / 90; }
    (void)director.DrainEffects();
    return t;
}

void DirectorClipTests() {
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    auto root = Actor(10, "VenomousTent1", "Hog2.VenomousTent1", {0, 0, 0});
    root.serialized_properties = {NameProp("VT_1_2_LinkName", "Root")};
    auto head = Actor(11, "VenomousTent2", "Hog2.VenomousTent2", {5000, 0, 0});
    head.serialized_properties = {NameProp("VT_1_2_LinkName", "Head")};
    auto snare = Actor(12, "DevilsSnare2", "Hog2.DevilsSnare", {500, 0, 0});
    snare.collision_radius = 50.097F; snare.collision_radius_serialized = true;
    snare.collision_height = 193.117F; snare.collision_height_serialized = true;
    auto encounter = Actor(13, "DevilsSnareEncounter0", "Hog2.DevilsSnareEncounter", {500, 0, 0});
    encounter.serialized_properties = {BoolProp("bRandomizePlants", false)};
    census.actors = {root, head, snare, encounter};
    CreatureCensus parsed;
    Check(LoadCreatureCensus(census, parsed), "clip census loads");
    Check(parsed.snares[0].collision_radius > 50 && parsed.snares[0].collision_height > 193, "snare collision is read from the map");

    for (const bool head_last : {true, false}) for (const bool snare_last : {true, false}) {
        CreatureDirector d;
        Check(d.Load(parsed), "clip director loads");
        const auto vt1 = Clips({{"idle", 3.0F}});
        const auto vt2 = Clips({{"stun", 2.0F}, {"wakeup", 0.5F}, {"attack", 1.0F}});
        const auto plant = Clips({{"extend", 2.0F}, {"retract", 2.0F}});
        const auto enc = Clips({{"grow", 10.0F}});
        if (head_last) { d.SetClips("hog2.venomoustent1", vt1); d.SetClips("hog2.venomoustent2", vt2); }
        else { d.SetClips("hog2.venomoustent2", vt2); d.SetClips("hog2.venomoustent1", vt1); }
        if (snare_last) { d.SetClips("hog2.devilssnare", plant); d.SetClips("hog2.devilssnareencounter", enc); }
        else { d.SetClips("hog2.devilssnareencounter", enc); d.SetClips("hog2.devilssnare", plant); }
        d.SetClips("hog2.devilssnare", ClipTable{});   // a mesh-less class never erases loaded durations
        const Context far = Far();
        d.Advance(1.0F / 90, far);   // first grow seeds a random start height
        const float g0 = d.snares().plants()[0].growth;
        for (int i = 0; i < 90; ++i) d.Advance(1.0F / 90, far);
        const float rate = d.snares().plants()[0].growth - g0;
        Check(std::abs(rate - 0.2F * 0.75F / 2.0F) < 0.005F,
              "plant grow uses the plant 'extend' clip");
        (void)TimeWhile(d, [&] { return d.snares().plants()[0].phase != SnarePhase::Grown; });
        Check(d.ApplySpell(11, Spell::Incendio, far) && d.ApplySpell(10, Spell::Incendio, far), "both tentacula burn");
        float t = 0, stun = -1, idle = -1;
        while (t < 20 && (stun < 0 || idle < 0)) {
            d.Advance(1.0F / 90, far); t += 1.0F / 90;
            if (stun < 0 && d.tentacula().heads()[0].phase != HeadPhase::WiltStun) stun = t;
            if (idle < 0 && d.tentacula().roots()[0].phase != RootPhase::WiltIntro) idle = t;
        }
        (void)d.DrainEffects();
        Check(std::abs(stun - 2.0F) < 0.05F, "VT2 head uses its own 'stun' clip whatever the SetClips order");
        Check(std::abs(idle - 3.0F) < 0.05F, "VT1 body uses its own 'idle' clip whatever the SetClips order");
        for (const auto& target : d.SpellTargets())
            if (target.actor == 12) Check(target.radius > 50 && target.height > 193, "snare spell target uses its collision");
        Check(d.TriggerActor(13, far), "encounter trigger");
        t = 0;
        float kill = -1;
        while (t < 60 && kill < 0) {
            d.Advance(1.0F / 90, far); t += 1.0F / 90;
            if (Count(d.DrainEffects(), EffectKind::KillHarry)) kill = t;
        }
        Check(kill > 9 && kill < 10.5F, "encounter kill timer uses the encounter 'grow' clip");
    }
}

std::map<std::int32_t, std::uint8_t> ZoneMap(const std::filesystem::path& map) {
    std::map<std::int32_t, std::uint8_t> zones;
    const auto topology = wand::load_hp1_bsp_topology(map);
    if (topology.status != wand::Hp1ProfileStatus::ok) return zones;
    for (std::size_t i = 0; i < topology.zone_actor_references.size() && i < 256; ++i)
        zones[topology.zone_actor_references[i]] = static_cast<std::uint8_t>(i);
    return zones;
}

void OwnedTests(const std::filesystem::path& root) {
    struct Expect {
        const char* map;
        std::size_t heads, roots, snares, bushes, doxies, crabs, gnomes, blockers, pain;
    };
    const Expect expect[] = {
        {"Lev2_Inc_A", 4, 4, 5, 30, 3, 0, 11, 10, 0},
        {"Lev2_Inc_B", 25, 14, 0, 6, 0, 0, 2, 8, 0},
        // fire1 authors 13 pain ZoneInfos; ZoneInfo1 is not in the compiled
        // BSP zone table, so 12 can ever hold Harry.
        {"Lev2_fire1", 10, 7, 0, 0, 3, 2, 0, 60, 12},
    };
    for (const auto& e : expect) {
        const auto path = root / "Maps" / (std::string(e.map) + ".unr");
        const auto census = wand::inspect_hp1_actor_visuals(path);
        Check(census.status == wand::Hp1ProfileStatus::ok, "owned map census");
        const auto zones = ZoneMap(path);
        CreatureCensus parsed;
        std::string error;
        if (!LoadCreatureCensus(census, parsed, &zones, &error)) { std::cerr << e.map << ": " << error << '\n'; Check(false, "owned creature census loads"); }
        std::cout << e.map << " heads=" << parsed.heads.size() << " roots=" << parsed.roots.size() << " snares=" << parsed.snares.size()
                  << " bushes=" << parsed.bushes.size() << " doxies=" << parsed.doxies.size() << " crabs=" << parsed.crabs.size()
                  << " gnomes=" << parsed.gnomes.size() << " blockers=" << parsed.blockers.size() << " pain=" << parsed.pain_zones.size()
                  << " damage_events=" << parsed.special_damage.size() << " patrol_triggers=" << parsed.patrol_triggers.size() << '\n';
        Check(parsed.heads.size() == e.heads && parsed.roots.size() == e.roots, "tentacula counts match the reports");
        Check(parsed.snares.size() == e.snares && parsed.bushes.size() == e.bushes, "snare / bush counts match the reports");
        Check(parsed.doxies.size() == e.doxies && parsed.crabs.size() == e.crabs && parsed.gnomes.size() == e.gnomes, "creature counts match");
        if (parsed.pain_zones.size() != e.pain) {
            for (const auto& a : census.actors) {
                if (a.qualified_class_name.find("ZoneInfo") == std::string::npos) continue;
                std::cout << "  " << a.object_name << " ref=" << a.actor_reference << " mapped=" << zones.contains(a.actor_reference);
                for (const auto& p : a.serialized_properties)
                    if (p.name == "bPainZone" || p.name == "DamagePerSec") std::cout << ' ' << p.name << '=' << (p.boolean_value_serialized ? int(p.boolean_value) : int(p.value.size()));
                std::cout << '\n';
            }
        }
        Check(parsed.blockers.size() == e.blockers && parsed.pain_zones.size() == e.pain, "blocker / pain zone counts match");
        CreatureDirector director;
        Check(director.Load(parsed), "owned director loads");
        const Context far = Far();
        for (int i = 0; i < 90 * 10; ++i) director.Advance(1.0F / 90, far);
        Check(director.Restore(director.Serialize()), "owned checkpoint round trip");
        if (std::string_view(e.map) == "Lev2_Inc_A") {
            Check(parsed.encounters.size() == 1 && parsed.encounters[0].defeated_event == "vinesdown", "Inc_A encounter relays VinesDown");
            std::size_t pit = 0, snare_damage = 0;
            for (const auto& s : parsed.special_damage) { pit += s.damage == 500; snare_damage += s.damage == 2; }
            Check(pit == 1 && snare_damage == 1, "Inc_A DamageEvent 2 and the 500 death pit");
            std::size_t first_vt = 0, safespots = 0;
            for (const auto& h : parsed.heads) first_vt += h.link == "firstvt";
            for (const auto& g : parsed.gnomes) safespots += g.has_safespot;
            Check(first_vt == 1 && safespots >= 9, "FirstVT link and gnome safespots");
            for (const auto& h : parsed.heads) if (h.link == "firstvt")
                std::cout << "  FirstVT head wilt=" << h.wilt_time << "/" << h.wilt_time_max << " stun=" << h.stun_time << "/" << h.stun_time_max << '\n';
            for (const auto& s : parsed.snares) Check(s.wilted_time == 9999 && s.target_only_when_fully_grown, "Inc_A snare overrides");
            for (const auto& s : parsed.snares) Check(s.collision_height > 190 && s.collision_radius > 50, "Inc_A vines are ~386 uu tall targets");
            // Burn all five plants: the encounter must relay VinesDown once.
            for (int i = 0; i < 90 * 120; ++i) director.Advance(1.0F / 90, far);
            for (const auto& s : parsed.snares) (void)director.ApplySpell(s.actor, Spell::Incendio, far);
            std::size_t vines = 0;
            for (int i = 0; i < 90 * 60; ++i) {
                director.Advance(1.0F / 90, far);
                for (const auto& x : director.DrainEffects()) vines += x.kind == EffectKind::TriggerEvent && x.name == "vinesdown";
            }
            Check(vines == 1 && director.snares().defeated(), "owned Devil's Snare room relays VinesDown once");
        }
        if (std::string_view(e.map) == "Lev2_Inc_B") {
            std::size_t sam = 0, large = 0;
            for (const auto& h : parsed.heads) { sam += h.link == "sam"; large += h.type == TentaculaType::Large; }
            Check(sam == 6 && large >= 6, "Inc_B Sam group has 6 large heads");
        }
        if (std::string_view(e.map) == "Lev2_fire1") {
            for (const auto& h : parsed.heads) Check(h.damage == 8, "fire1 VT2 iVTDamageAmount 8");
            for (const auto& z : parsed.pain_zones) Check(z.pain && z.damage_per_second == 200, "fire1 pain zones 200/s");
            std::size_t passive = 0;
            for (const auto& d : parsed.doxies) passive += !d.move_around;
            Check(passive == 2, "fire1 has two bMoveAround=False doxies");
        }
    }
    {
        // Lev2_Fire2 (map 11): 5 doxies and 16 Spiky Bushes.
        const auto census = wand::inspect_hp1_actor_visuals(root / "Maps" / "Lev2_Fire2.unr");
        CreatureCensus parsed;
        Check(census.status == wand::Hp1ProfileStatus::ok && LoadCreatureCensus(census, parsed), "Fire2 census loads");
        std::cout << "Lev2_Fire2 heads=" << parsed.heads.size() << " roots=" << parsed.roots.size() << " bushes=" << parsed.bushes.size()
                  << " doxies=" << parsed.doxies.size() << " blockers=" << parsed.blockers.size() << '\n';
        Check(parsed.doxies.size() == 5 && parsed.bushes.size() == 16, "Fire2 doxie / bush counts");
    }
    // Saves written before the creatures existed (their event-graph fingerprints) must still restore.
    const std::pair<const char*, std::uint64_t> previous[] = {
        {"Lev_Tut1", 9628485378933424208ULL}, {"Lev_Tut3", 18242376190983379593ULL},
        {"Lev_Tut3b", 8829433296656983188ULL}, {"Lev2_HogFront", 5848064894255173494ULL}};
    for (const auto& [map, fingerprint] : previous) {
        const auto census = wand::inspect_hp1_actor_visuals(root / "Maps" / (std::string(map) + ".unr"));
        hpvr::quest::MapEventGraph graph;
        Check(graph.Load(census), "released map graph loads");
        const auto saved = graph.Serialize();
        std::cout << map << " event state " << saved.substr(0, 28) << '\n';
        // fingerprint_ also hashes the particle receivers, so the current tag may differ; the old tag
        // still restores via pre_particle_fingerprint_.
        Check(saved.rfind("ME2 ", 0) == 0, "graph serializes");
        Check(graph.Restore(saved), "current checkpoint round-trips");
        Check(graph.Restore("ME2 " + std::to_string(fingerprint) + " 0 0 0 0"), "pre-creature checkpoint restores");
        // Also compare against the same build's graph without the
        // creature receivers (hog2.doxie1 stays hashed, as in quest_map_events.cpp).
        auto without = census;
        std::erase_if(without.actors, [](const auto& a) {
            std::string c = a.qualified_class_name;
            for (auto& ch : c) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return a.event.empty() && c != "hog2.doxie1" && hpvr::quest::creature_sys::IsTriggerReceiverClass(c);
        });
        hpvr::quest::MapEventGraph previous_graph;
        Check(previous_graph.Load(without), "released map graph loads without creature receivers");
        const auto old_state = previous_graph.Serialize();
        const auto old_fingerprint = old_state.substr(0, old_state.find(' ', 4));
        Check(saved.rfind(old_fingerprint + " ", 0) == 0, "fingerprint unchanged by creature receivers");
        Check(graph.Restore(old_state), "pre-creature checkpoint restores (same build)");
    }
    // The graph hook: maps 3-5 still load, and Inc_A's doxieCV mover event
    // reaches both Event-less corridor doxies.
    for (const char* map : {"Lev_Tut3", "Lev_Tut3b", "Lev2_HogFront", "Lev2_Inc_A", "Lev2_fire1"}) {
        const auto census = wand::inspect_hp1_actor_visuals(root / "Maps" / (std::string(map) + ".unr"));
        hpvr::quest::MapEventGraph graph;
        Check(graph.Load(census) && graph.healthy(), "event graph loads with creature receivers");
        if (std::string_view(map) != "Lev2_Inc_A") continue;
        Check(graph.Dispatch("doxiecv"), "doxieCV dispatches");
        (void)graph.Advance(0.1F);
        std::size_t doxies = 0;
        for (const auto& e : graph.DrainEffects())
            if (e.kind == hpvr::quest::MapEventKind::actor_trigger)
                if (const auto* node = graph.Find(e.actor_reference); node && node->class_name == "hog2.doxie1") ++doxies;
        Check(doxies == 2, "both doxieCV doxies receive the Tag");
    }
}

}  // namespace

int main(int argc, char** argv) {
    TentaculaTests();
    SnareTests();
    SpikyTests();
    DoxieTests();
    CrabTests();
    GnomeTests();
    HazardTests();
    DirectorTests();
    DirectorClipTests();
    if (argc >= 2) OwnedTests(argv[1]);
    std::cout << "CREATURE_TESTS=PASS checks=" << g_checks << (argc >= 2 ? " owned=YES" : " owned=SKIPPED") << '\n';
    return 0;
}
