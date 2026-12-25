// Lev2_fire1 gameplay modules. Portable checks always run; with
// the read-only US PC install as argv[1] the owned map is checked too.
#include "hpvr/quest_fire1_level.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>

using namespace hpvr;
using namespace hpvr::quest;
namespace {
unsigned checks = 0;
void Check(bool value, const char* why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}

wand::Hp1ClassDefaultProperty Int(const char* name, std::int32_t value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.kind = 2;
    p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4);
    return p;
}
wand::Hp1ClassDefaultProperty Float(const char* name, float value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.kind = 4;
    p.value.resize(4);
    std::memcpy(p.value.data(), &value, 4);
    return p;
}
wand::Hp1ClassDefaultProperty Bool(const char* name, bool value) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.boolean_value = value;
    p.boolean_value_serialized = true;
    return p;
}
wand::Hp1ClassDefaultProperty Name(const char* name, const char* value, std::int64_t index = -1) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.text_value = value;
    p.text_value_serialized = true;
    p.array_index = index;
    return p;
}
wand::Hp1ClassDefaultProperty ObjectRef(const char* name, std::vector<std::string> path) {
    wand::Hp1ClassDefaultProperty p;
    p.name = name;
    p.object_reference = 1;
    p.object_reference_serialized = true;
    p.object_path = std::move(path);
    return p;
}
wand::Hp1ClassDefaultProperty Route(const char* destination, const char* first_path, std::uint8_t behavior,
                                    float pause = 0) {
    wand::Hp1ClassDefaultProperty p;
    p.name = "aiData";
    wand::Hp1StationRoute route;
    route.destination = destination;
    route.first_path = first_path;
    route.path_type = "HPath_A";
    route.behavior = behavior;
    route.pause_seconds = pause;
    p.station_route = route;
    return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref, const char* name, const char* cls, std::array<float, 3> at,
                           std::vector<wand::Hp1ClassDefaultProperty> props = {}, const char* tag = "",
                           const char* event = "") {
    wand::Hp1ActorVisual a;
    a.actor_reference = ref;
    a.object_name = name;
    a.qualified_class_name = cls;
    a.location_unreal = {at[0], at[1], at[2]};
    a.location_serialized = true;
    a.tag = tag;
    a.event = event;
    a.serialized_properties = std::move(props);
    return a;
}
wand::Hp1ActorVisualCensus Census(std::vector<wand::Hp1ActorVisual> actors) {
    wand::Hp1ActorVisualCensus census;
    census.status = wand::Hp1ProfileStatus::ok;
    census.actors = std::move(actors);
    return census;
}
const fireseed::GroundProbe kFlat = [](const fireseed::Vec3&) { return std::optional<float>(0.0F); };

void SeedTests() {
    const auto census = Census({
        Actor(10, "FireSeedPlant0", "HPBase.FireSeedPlant", {0, 0, 40}, {Int("iNumberHitsToWilt", 1)}, "", "PlantHit"),
        Actor(11, "FireSeedPlant1", "HPBase.FireSeedPlant", {2000, 0, 40}),
        Actor(20, "FireSeedTrigger0", "HPBase.FireSeedTrigger", {-1000, 0, 40},
              {Int("iNumSeedsToCollect", 3), Bool("bTriggerOnceOnly", true)}, "FireSeedTrigger", "OpenBridge"),
    });
    fireseed::Field field;
    Check(field.Load(census), "fire-seed field loads");
    Check(field.plants().size() == 2 && field.triggers().size() == 1, "plants and trigger found");
    Check(field.plants()[0].hits_remaining == 1 && field.plants()[1].hits_remaining == 3, "map override and class default hits");
    Check(field.available_seeds() == 12, "1x3 + 3x3 seeds available");
    std::vector<std::string> events;
    Check(field.Flipendo(10, &events) && events == std::vector<std::string>{"planthit"}, "first hit sends plant event");
    Check(field.seeds().size() == 3 && !field.Targetable(10), "three seeds and plant wilts after its only hit");
    Check(!field.Flipendo(10, &events) && events.size() == 1, "wilted plant ignores spells");
    Check(!field.Flipendo(99), "unknown target ignored");
    Check(field.Flipendo(11, &events) && events.size() == 1 && field.Targetable(11), "event only once; plant recovers");

    // Physics is independent of the display rate.
    for (const float hz : {72.0F, 90.0F, 120.0F}) {
        auto copy = field;
        const fireseed::Vec3 far{-5000, 0, 40};
        unsigned frames = 0;
        while (frames < unsigned(hz * 3) &&
               std::ranges::any_of(copy.seeds(), [](const auto& s) { return s.state == fireseed::SeedState::flying; })) {
            (void)copy.Step(1 / hz, far, kFlat);
            ++frames;
        }
        Check(std::ranges::all_of(copy.seeds(), [](const auto& s) { return s.state == fireseed::SeedState::landed; }),
              "seeds land within 3 s at every refresh rate");
        Check(frames >= unsigned(hz * 0.99F), "seeds fly at least one second");
        for (const auto& s : copy.seeds())
            Check(std::abs(s.position[2]) < 0.001F && std::hypot(s.position[0] - (s.plant == 10 ? 0 : 2000), s.position[1]) < 400,
                  "seeds rest on the floor near their plant");
    }
    // Land everything far from Harry.
    fireseed::Vec3 far{-5000, 0, 40};
    for (int i = 0; i < 300; ++i) (void)field.Step(0.01F, far, kFlat);
    const auto landed = field.seeds()[0];
    Check(landed.state == fireseed::SeedState::landed && landed.hot(field.tuning()), "landed seed still hot");
    // Walk next to it while hot: burns once per cooldown, no pickup.
    const fireseed::Vec3 near{landed.position[0] + 30, landed.position[1], landed.position[2] + 20};
    auto hot = field.Step(0.01F, near, kFlat);
    Check(hot.damage == field.tuning().seed_damage && hot.collected == 0, "hot seed burns instead of being picked up");
    Check(field.Step(0.01F, near, kFlat).damage == 0, "burn waits for the hurt cooldown");
    Check(field.Step(0.01F, near, kFlat, true).damage == 0, "cinematic never hurts");
    // Cool down away from the seeds, then sweep them up.
    for (int i = 0; i < 600; ++i) (void)field.Step(0.01F, far, kFlat);
    Check(std::ranges::none_of(field.seeds(), [&](const auto& s) { return s.hot(field.tuning()); }), "seeds cool down");
    // Harry first touches the counter with 0 seeds, then gathers three.
    auto touch = field.Step(0.01F, {-1000, 0, 40}, kFlat);
    Check(field.triggers()[0].armed && field.triggers()[0].snapshot == 0 && touch.events.empty(), "trigger snapshots on touch");
    std::vector<std::string> fired;
    for (const auto& seed : std::vector<fireseed::Seed>(field.seeds())) {
        for (int i = 0; i < 40; ++i) {
            auto step = field.Step(0.01F, {seed.position[0], seed.position[1], seed.position[2] + 30}, kFlat);
            fired.insert(fired.end(), step.events.begin(), step.events.end());
        }
    }
    Check(field.seed_count() == 6 && field.seeds().empty(), "all six seeds picked up after the fly-in");
    Check(fired == std::vector<std::string>{"openbridge"}, "relative counter fires exactly once");
    // Relative to a non-zero snapshot.
    fireseed::Field second;
    Check(second.Load(census), "reload");
    second.SetSeedCount(10);
    Check(second.Touch(20) && second.triggers()[0].snapshot == 10, "snapshot uses the carried-over count");
    second.SetSeedCount(12);
    Check(second.Step(0.01F, far, kFlat).events.empty(), "two more seeds are not enough");
    second.SetSeedCount(13);
    Check(second.Step(0.01F, far, kFlat).events.size() == 1, "three more seeds fire");
    Check(!second.Touch(20), "fired trigger cannot be re-armed");

    // Checkpoint round trip mid-flight, and transactional rejection.
    fireseed::Field mid;
    Check(mid.Load(census) && mid.Flipendo(11), "mid-flight setup");
    (void)mid.Step(0.2F, far, kFlat);
    const auto bank = mid.Save();
    fireseed::Field restored;
    Check(restored.Load(census) && restored.Restore(bank) && restored.Save() == bank, "seed field round trip");
    auto a = mid, b = restored;
    for (int i = 0; i < 100; ++i) { (void)a.Step(0.02F, far, kFlat); (void)b.Step(0.02F, far, kFlat); }
    Check(a.Save() == b.Save(), "restored field replays identically");
    Check(!restored.Restore(bank + " 1") && restored.Save() == bank, "trailing junk rejected transactionally");
    Check(!restored.Restore("FS1 1 1 0 9") && restored.Save() == bank, "foreign plant count rejected");
}

void BoulderTests() {
    const auto census = Census({
        Actor(30, "boulder0", "HarryPotter.boulder", {0, 0, 100},
              {Name("stationDestination", "baseStation5"), Name("pathType", "HPath_A"), Name("firstPath", "HPath_A1")}, "boulder"),
        Actor(31, "HPath_A1", "HarryPotter.HPath_A", {200, 0, 0}),
        Actor(32, "HPath_A4", "HarryPotter.HPath_A", {400, 400, 0}),
        Actor(33, "baseStation5", "HPBase.baseStation", {400, 0, 0}, {Route("baseStation3", "HPath_A4", 0)}),
        Actor(34, "baseStation3", "HPBase.baseStation", {400, 800, 0}, {Route("basestation0", "", 4)}),
        Actor(35, "Trigger0", "Engine.Trigger", {400, 600, -50},
              {Int("TriggerType", 2), Bool("bTriggerOnceOnly", true), ObjectRef("ClassProximityType", {"HarryPotter", "boulder"})},
              "Trigger", "CrunchyRockDoor1Dis"),
        Actor(36, "Trigger1", "Engine.Trigger", {0, 0, 0}, {}, "Trigger", "Music"),
    });
    boulder::Set set;
    Check(set.Load(census), "boulders load");
    Check(set.boulders().size() == 1 && set.stations().size() == 2 && set.triggers().size() == 1,
          "only class-proximity boulder triggers are tracked");
    Check(set.Targetable(30) && !set.Targetable(31), "boulder is a spell target");
    Check(set.Step(1.0F).touched.empty(), "idle boulder at its spawn touches nothing");
    std::vector<boulder::WorldSound> sounds;
    Check(set.Flipendo(30, &sounds) && sounds.size() == 1 && !set.Targetable(30), "flipendo starts the roll");
    std::vector<std::int32_t> touched, arrived, destroyed;
    auto run = [&](float seconds) {
        for (float t = 0; t < seconds; t += 1 / 90.0F) {
            auto r = set.Step(1 / 90.0F);
            touched.insert(touched.end(), r.touched.begin(), r.touched.end());
            arrived.insert(arrived.end(), r.arrived.begin(), r.arrived.end());
            destroyed.insert(destroyed.end(), r.destroyed.begin(), r.destroyed.end());
        }
    };
    run(3.0F);
    Check(arrived == std::vector<std::int32_t>{30} && set.Targetable(30), "BH_Idle1 waits for another spell");
    Check(std::abs(set.Find(30)->position[0] - 400) < 0.01F && std::abs(set.Find(30)->position[1]) < 0.01F, "rests on station");
    Check(set.Find(30)->destination == "basestation3", "aiData row copied at the station");
    Check(touched.empty(), "trigger not reached yet");
    Check(set.Flipendo(30), "second flipendo");
    const auto bank = set.Save();
    run(0.5F);
    boulder::Set restored;
    Check(restored.Load(census) && restored.Restore(bank), "mid-roll restore");
    run(5.0F);
    Check(touched == std::vector<std::int32_t>{35}, "class-proximity trigger touched once by the boulder");
    Check(destroyed == std::vector<std::int32_t>{30} && set.Find(30)->state == boulder::State::destroyed, "BH_Die removes it");
    Check(!set.Flipendo(30), "destroyed boulder is no target");
    for (int i = 0; i < 600; ++i) (void)restored.Step(1 / 90.0F);
    Check(restored.Find(30)->state == boulder::State::destroyed && restored.triggers()[0].fired, "restored roll completes");
    Check(!restored.Restore(bank + " x"), "corrupt boulder state rejected");

    // Raw EBehavior bytes: 1 = BH_Idle2 parks the boulder for good, and a
    // station without an aiData row reads the zero default BH_Idle1.
    const auto parked = Census({
        Actor(40, "boulder2", "HarryPotter.boulder", {0, 0, 0}, {Name("stationDestination", "baseStation6")}, "boulder"),
        Actor(41, "baseStation6", "HPBase.baseStation", {300, 0, 0}, {Route("baseStation3", "HPath_A4", 1)}),
        Actor(42, "boulder9", "HarryPotter.boulder", {0, 500, 0}, {Name("stationDestination", "bare")}, "boulder"),
        Actor(43, "bare", "HPBase.baseStation", {300, 500, 0}),
    });
    boulder::Set idle;
    Check(idle.Load(parked) && idle.stations()[0].rows[0].behavior == boulder::Behavior::idle2, "byte 1 decodes as BH_Idle2");
    Check(idle.Flipendo(40) && idle.Flipendo(42), "both boulders roll");
    for (int i = 0; i < 270; ++i) (void)idle.Step(1 / 90.0F);
    Check(idle.Find(40)->state == boulder::State::idle_forever && !idle.Targetable(40) && !idle.Flipendo(40),
          "BH_Idle2 waits forever and is no longer a spell target");
    Check(idle.Find(42)->state == boulder::State::waiting && idle.Targetable(42), "missing aiData row defaults to BH_Idle1");
}

void CrabTests() {
    const auto census = Census({
        Actor(40, "FireCrab0", "Hog2.FireCrab", {0, 0, 0}, {Int("eCrabSize", 0)}, "FireCrab"),
        Actor(41, "FireCrab1", "Hog2.FireCrab", {5000, 0, 0}, {Int("eCrabSize", 2)}, "FireCrab"),
        Actor(42, "FireCrab2", "Hog2.FireCrab", {-9000, 0, 0}, {}, "FireCrab"),
    });
    firecrab::Pack pack;
    Check(pack.Load(census) && pack.crabs().size() == 3, "crabs load");
    Check(pack.crabs()[0].hits_to_flip == 1 && pack.crabs()[1].hits_to_flip == 3, "hits to flip by size");
    Check(pack.crabs()[2].size == 1 && pack.crabs()[2].hits_to_flip == 2,
          "unserialized eCrabSize is the Hog2.FireCrab class default (CRAB_MEDIUM, 2 hits)");
    firecrab::Probes probes;
    probes.ground = [](const firecrab::Vec3&) { return std::optional<float>(-60.0F); };
    // Far away: stays asleep.
    for (int i = 0; i < 300; ++i) Check(pack.Step(1 / 60.0F, {2500, 0, 0}, probes).damage == 0, "far player safe");
    Check(pack.crabs()[0].state == firecrab::State::asleep, "far crab sleeps");
    // Within the wake distance: turns, throws, bolt reaches Harry.
    unsigned damage = 0;
    bool threw = false;
    for (int i = 0; i < 600 && damage == 0; ++i) {
        damage += pack.Step(1 / 60.0F, {150, 0, 18}, probes).damage;  // on one floor Harry (42) stands 18 uu above the crab's centre (24)
        threw = threw || !pack.bolts().empty();
    }
    Check(threw && damage == 5, "awake crab's bolt burns Harry for 5");
    // Rate independence of a single bolt flight.
    auto flight = [&](float hz) {
        firecrab::Pack p;
        (void)p.Load(census);
        float seconds = 0;
        for (int i = 0; i < int(hz * 20); ++i) {
            seconds += 1 / hz;
            if (p.Step(1 / hz, {150, 0, 18}, probes).damage) return seconds;
        }
        return -1.0F;
    };
    const float a = flight(72), b = flight(120);
    Check(a > 0 && b > 0 && std::abs(a - b) < 0.12F, "first hit time is refresh-rate independent");
    // Small crab flips on the first Flipendo and lies on its back.
    Check(pack.Flipendo(40, {150, 0, 0}) && pack.crabs()[0].on_back(), "small crab flips after one hit");
    Check(std::string(firecrab::Pack::Clip(pack.crabs()[0])) == "flipover", "flip-over clip");
    for (int i = 0; i < 60; ++i) (void)pack.Step(1 / 60.0F, {150, 0, 0}, probes);
    Check(std::string(firecrab::Pack::Clip(pack.crabs()[0])) == "idleonback", "lies on its back");
    // Hit again while flipped: slides away and restarts the flip.
    const auto before = pack.crabs()[0].position;
    Check(pack.Flipendo(40, {150, 0, 0}), "hit while flipped");
    for (int i = 0; i < 60; ++i) (void)pack.Step(1 / 60.0F, {150, 0, 0}, probes);
    Check(pack.crabs()[0].position[0] < before[0] - 100 && pack.crabs()[0].on_back(), "slides away from Harry");
    for (int i = 0; i < 60 * 8; ++i) (void)pack.Step(1 / 60.0F, {3000, 0, 0}, probes);
    Check(pack.crabs()[0].state == firecrab::State::patrol, "flips back and resumes after fTimeSpentOnBack");
    // Large crab needs three hits; the first two do not flip.
    Check(pack.Flipendo(41, {4800, 0, 0}) && pack.crabs()[1].state == firecrab::State::hit_by_spell, "large crab hit 1");
    Check(pack.Flipendo(41, {4800, 0, 0}) && pack.Flipendo(41, {4800, 0, 0}) && pack.crabs()[1].on_back(), "flips on hit 3");
    // Checkpoint round trip, then a slide into a pain zone destroys the crab.
    const auto bank = pack.Save();
    firecrab::Pack restored;
    Check(restored.Load(census) && restored.Restore(bank) && restored.Save() == bank, "crab state round trip");
    Check(!restored.Restore(bank + " 7") && restored.Save() == bank, "corrupt crab state rejected");
    probes.pain_zone = [](const firecrab::Vec3& p) { return p[0] > 5100; };
    Check(pack.Flipendo(41, {4800, 0, 0}), "push the flipped crab");
    std::vector<std::int32_t> destroyed;
    for (int i = 0; i < 120; ++i) {
        auto r = pack.Step(1 / 60.0F, {4800, 0, 0}, probes);
        destroyed.insert(destroyed.end(), r.destroyed.begin(), r.destroyed.end());
    }
    Check(destroyed == std::vector<std::int32_t>{41} && !pack.Targetable(41), "ZonePain destroys a pushed crab");
}

void PainAndMeshTests() {
    const auto census = Census({
        Actor(50, "ZoneInfo0", "Engine.ZoneInfo", {0, 0, 0}, {Bool("bPainZone", true), Float("DamagePerSec", 200)}),
        Actor(51, "ZoneInfo1", "Engine.ZoneInfo", {0, 0, 0}, {Bool("bFogZone", true)}),
        Actor(52, "ZoneInfo2", "Engine.ZoneInfo", {0, 0, 0}, {Bool("bPainZone", true), Int("DamagePerSec", 500), Bool("bKillZone", true)}),
        Actor(60, "TriggerChangeActorMesh1", "HPBase.TriggerChangeActorMesh", {0, 0, 0},
              {ObjectRef("NewMesh", {"HPModels", "skNorbertEggShakeMesh"}), ObjectRef("NewSkelAnim", {"HPModels", "skNorbertEggShakeAnims"}),
               Name("AnimToPlay", "Break")}, "AddFireseeds", "NorbertEgg"),
        Actor(61, "TriggerChangeActorMesh4", "HPBase.TriggerChangeActorMesh", {0, 0, 0},
              {ObjectRef("NewMesh", {"HPModels", "skNorbertEggHatchedMesh"})}, "HatchTheEgg", "NorbertEgg"),
        Actor(62, "TriggerChangeActorMesh2", "HPBase.TriggerChangeActorMesh", {0, 0, 0},
              {ObjectRef("NewSkelAnim", {"HarryPotter", "skhagridAnims"})}, "ChangeCutHarryAnims", "CutHarry"),
        Actor(70, "CutNorbertEggShake0", "Hub2.CutNorbertEggShake", {0, 0, 0}, {}, "NorbertEgg"),
        Actor(71, "CutNorbertEggShake1", "Hub2.CutNorbertEggShake", {0, 0, 0}, {}, "NorbertEgg"),
    });
    pain::Table table;
    Check(table.Load({0, 50, 51, 52}, census) && table.zone_count() == 4 && table.pain_count() == 2, "pain zone table");
    Check(table.DamagePerSecond(3) == 500 && table.IsKill(3) && !table.IsKill(1), "int DamagePerSec tag and kill flag");
    Check(table.DamagePerSecond(1) == 200 && table.DamagePerSecond(2) == 0 && table.DamagePerSecond(std::nullopt) == 0,
          "rate by zone index");
    Check(table.IsPit(1) && !table.IsPit(2) && !table.IsPit(std::nullopt), "empty DamageType is ZonePain: a pit death");
    pain::Exposure exposure;
    auto tick = exposure.Step(200, 1 / 90.0F);
    Check(tick.ticks == 1 && tick.damage == 80, "first PainTimer fires right after entry at feet depth 0.4");
    tick = exposure.Step(200, 0.98F, pain::Depth(true, true, false));
    Check(tick.ticks == 0, "no second tick within the interval");
    tick = exposure.Step(200, 0.02F, pain::Depth(true, true, false));
    Check(tick.ticks == 1 && tick.damage == 160, "repeat tick after 1 s, feet and body depth 0.8");
    Check(exposure.Step(200, 1.0F, pain::Depth(true, true, true)).damage == 200, "fully immersed takes DamagePerSec");
    Check(pain::Depth(false, true, true) == 0, "no PainTimer without the feet in pain");
    Check(exposure.Step(0, 0.1F).ticks == 0 && !exposure.inside() && exposure.elapsed() < 0, "leaving the zone resets the tick");
    Check(exposure.Step(200, 0.02F).ticks == 1, "re-entry ticks at once");
    pain::Exposure saved;
    saved.set_elapsed(exposure.elapsed());
    Check(saved.inside() && saved.Step(200, 0.5F).ticks == 0, "restored exposure keeps its clock");
    saved.set_elapsed(-1);
    Check(!saved.inside() && saved.Step(200, 0.02F).ticks == 1, "restored outside state ticks on entry");
    Check(!table.Load(std::vector<std::int32_t>(65, 1), census), "zone limit enforced");

    // Level: the foot zone drives PainTimer; empty DamageType is a pit death,
    // an authored DamageType is plain damage.
    const auto lava = Census({
        Actor(90, "ZoneInfo3", "Engine.ZoneInfo", {0, 0, 0}, {Bool("bPainZone", true), Int("DamagePerSec", 200)}),
        Actor(91, "ZoneInfo4", "Engine.ZoneInfo", {0, 0, 0},
              {Bool("bPainZone", true), Int("DamagePerSec", 50), Name("DamageType", "Burned")}),
    });
    fire1::Level pit_level;
    Check(pit_level.Load(lava, {0, 90, 91}) && pit_level.pain_zones.IsPit(1) && !pit_level.pain_zones.IsPit(2),
          "authored DamageType is not a pit");
    fire1::Probes zone_probes;
    zone_probes.zone_at = [](const fire1::census::Vec3& p) {
        return p[2] < 0 ? std::optional<std::uint8_t>(p[0] > 1000 ? 2 : 1) : std::optional<std::uint8_t>(0);
    };
    auto frame = pit_level.Step(1 / 90.0F, {0, 0, 100}, zone_probes);
    Check(frame.damage == 0 && !frame.pit_death, "dry ground is safe");
    frame = pit_level.Step(1 / 90.0F, {0, 0, 30}, zone_probes);
    Check(frame.pit_death && frame.damage == 80, "feet in a ZonePain pit: instant pit death on entry");
    fire1::Level burn_level;
    (void)burn_level.Load(lava, {0, 90, 91});
    frame = burn_level.Step(1 / 90.0F, {2000, 0, -100}, zone_probes);
    Check(!frame.pit_death && frame.damage == 50, "fully immersed in a Burned zone takes DamagePerSec, no pit death");

    meshswap::Table meshes;
    Check(meshes.Load(census) && meshes.swaps().size() == 3, "mesh swaps load");
    Check(meshes.FindSwap(60)->target == 70, "first actor tagged with the Event receives the swap");
    Check(!meshes.Trigger(62), "swap without receiver is a no-op");
    Check(meshes.Trigger(60) == 70 && meshes.Current(70)->mesh == "hpmodels.sknorberteggshakemesh" &&
          meshes.Current(70)->skel_anim == "hpmodels.sknorberteggshakeanims", "egg shakes");
    Check(meshes.Trigger(61) == 70 && meshes.Current(70)->mesh == "hpmodels.sknorbertegghatchedmesh", "egg hatches");
    Check(meshes.Current(70)->skel_anim == "hpmodels.sknorberteggshakeanims", "unset SkelAnim keeps the previous one");
    Check(meshes.Current(71) == nullptr, "only the first tagged actor changes");
    meshswap::Table restored;
    Check(restored.Load(census) && restored.Restore(meshes.Save()) && restored.Current(70)->mesh == meshes.Current(70)->mesh,
          "mesh state replays");
    Check(meshes.RequiredAssets().size() == 4, "assets the cook must provide");
}

void LevelGraphTests() {
    const auto census = Census({
        Actor(80, "FireSeedPlant8", "HPBase.FireSeedPlant", {0, 0, 40}, {Int("iNumberHitsToWilt", 1)}),
        Actor(81, "FireSeedTrigger1", "HPBase.FireSeedTrigger", {0, 0, 40},
              {Int("iNumSeedsToCollect", 3), Bool("bTriggerOnceOnly", true)}, "FireSeedTrigger", "FireSeedPlant1"),
        Actor(82, "Mover17", "Engine.Mover", {0, 300, 0}, {}, "FireSeedPlant1"),
        Actor(83, "TriggerChangeActorMesh1", "HPBase.TriggerChangeActorMesh", {0, 0, 0},
              {ObjectRef("NewMesh", {"HPModels", "skNorbertEggShakeMesh"})}, "AddFireseeds", "NorbertEgg"),
        Actor(84, "CutNorbertEggShake0", "Hub2.CutNorbertEggShake", {0, 0, 0}, {}, "NorbertEgg"),
        Actor(85, "CutScene2", "HPBase.CutScene", {0, 0, 0},
              {Name("Cast6Script", "changelevel Lev2_Quid1.unr", 26), Name("Cast0Script", "capture")}, "NorbertHatchCutscene"),
    });
    MapEventGraph graph;
    fire1::Level level;
    Check(graph.Load(census) && level.Load(census), "graph and level load together");
    const auto exits = fire1::FindLevelExits(census);
    Check(exits.size() == 1 && exits[0].stem == fire1::kNextStem && exits[0].tag == "norberthatchcutscene",
          "Norbert hatch cutscene exits to Lev2_Quid1");
    fire1::Probes probes;
    probes.ground = [](const fire1::census::Vec3&) { return std::optional<float>(0.0F); };
    fire1::Frame hit;
    Check(level.Flipendo(80, {500, 0, 40}, &hit) == fire1::SpellTarget::plant && !hit.sounds.empty(), "plant hit routed");
    Check(level.Flipendo(80, {500, 0, 40}) == fire1::SpellTarget::none, "wilted plant no longer routed");
    bool mover = false;
    for (int i = 0; i < 90 * 12 && !mover; ++i) {
        // Harry stands on the counter until the seeds cool, then sweeps them.
        fire1::census::Vec3 harry{0, 0, 40};
        if (i > 90 * 6) for (const auto& s : level.seeds.seeds()) { harry = {s.position[0], s.position[1], s.position[2] + 30}; break; }
        const auto frame = level.Step(1 / 90.0F, harry, probes);
        Check(fire1::Level::Apply(graph, frame), "frame applies to the graph");
        for (const auto& effect : graph.DrainEffects())
            mover = mover || (effect.kind == MapEventKind::mover_trigger && effect.actor_reference == 82);
    }
    Check(mover && level.seeds.seed_count() == 3, "three seeds open the FireSeedPlant1 drawbridge");
    Check(graph.Dispatch("addfireseeds"), "cutscene trigger AddFireseeds");
    fire1::Frame swap;
    bool handled = false;
    for (const auto& effect : graph.DrainEffects()) handled = level.HandleEffect(effect, &swap) || handled;
    Check(handled && swap.mesh_changed == std::vector<std::int32_t>{84} &&
          level.meshes.Current(84)->mesh == "hpmodels.sknorberteggshakemesh", "graph effect swaps the egg mesh");
    const auto bank = level.Save();
    fire1::Level restored;
    Check(restored.Load(census) && restored.Restore(bank) && restored.Save() == bank, "level checkpoint round trip");
    Check(!restored.Restore("F1L1 \"x\" \"y\" \"z\" \"w\" 0") && restored.Save() == bank, "bad level state rejected");
}

void OwnedTests(const std::filesystem::path& root) {
    const auto map = root / "Maps/Lev2_fire1.unr";
    const auto census = wand::inspect_hp1_actor_visuals(map);
    Check(census.status == wand::Hp1ProfileStatus::ok, "owned Lev2_fire1 census");
    const auto topology = wand::load_hp1_bsp_topology(map);
    Check(topology.status == wand::Hp1ProfileStatus::ok, "owned Lev2_fire1 BSP topology");
    MapEventGraph graph;
    Check(graph.Load(census), "owned map event graph loads");
    fire1::Level level;
    Check(level.Load(census, topology.zone_actor_references), "owned level loads");
    Check(level.seeds.plants().size() == 7, "7 FireSeedPlants");
    Check(std::ranges::all_of(level.seeds.plants(), [](const auto& p) { return p.hits_remaining == 1 && p.event.empty(); }),
          "plants wilt after one hit and send no Event");
    Check(level.seeds.available_seeds() == 21, "21 seeds in the map");
    Check(level.seeds.triggers().size() == 2, "2 FireSeedTriggers");
    const fireseed::CountTrigger* bridge = nullptr;
    const fireseed::CountTrigger* card = nullptr;
    for (const auto& t : level.seeds.triggers()) (t.required == 3 ? bridge : card) = &t;
    Check(bridge && card && bridge->event == "fireseedplant1" && card->required == 18 && card->event == "turnonwizardcard",
          "3-seed bridge and 18-seed wizard-card counters");
    Check(level.boulders.boulders().size() == 6 && level.boulders.stations().size() == 7, "6 boulders, 7 stations");
    Check(level.boulders.triggers().size() == 2, "Trigger0/Trigger1 are boulder class-proximity triggers");
    Check(level.crabs.crabs().size() == 2, "2 fire crabs");
    for (const auto& crab : level.crabs.crabs())
        Check(crab.size == 1 && crab.hits_to_flip == 2, "Lev2_fire1 crabs are class-default CRAB_MEDIUM (2 Flipendo hits)");
    Check(level.meshes.swaps().size() == 5, "5 TriggerChangeActorMesh");
    std::size_t authored_pain = 0;
    for (const auto& a : census.actors)
        if (fire1::census::Fold(a.qualified_class_name) == "engine.zoneinfo" && fire1::census::Boolean(a, "bPainZone", false))
            ++authored_pain;
    std::cout << "FIRE1_OWNED_ZONES bsp_zones=" << topology.zone_count << " pain_actors=" << authored_pain
              << " pain_bsp_zones=" << level.pain_zones.pain_count() << '\n';
    Check(authored_pain == 13, "13 bPainZone ZoneInfos");
    std::string unbound;
    for (const auto& a : census.actors)
        if (fire1::census::Fold(a.qualified_class_name) == "engine.zoneinfo" && fire1::census::Boolean(a, "bPainZone", false) &&
            std::ranges::find(topology.zone_actor_references, a.actor_reference) == topology.zone_actor_references.end())
            unbound += (unbound.empty() ? "" : ",") + a.object_name;
    std::cout << "FIRE1_OWNED_ZONES unbound_pain=" << (unbound.empty() ? "none" : unbound) << '\n';
    // One authored pain ZoneInfo is not referenced by any BSP zone, so it can
    // never hurt in retail either; 12 zones are live.
    Check(level.pain_zones.pain_count() == 12 && !unbound.empty(), "12 live pain zones bound to BSP zones");
    for (std::size_t z = 0; z < level.pain_zones.zone_count(); ++z)
        if (level.pain_zones.IsPain(static_cast<std::uint8_t>(z)))
            Check(level.pain_zones.DamagePerSecond(static_cast<std::uint8_t>(z)) == 200 &&
                      level.pain_zones.IsPit(static_cast<std::uint8_t>(z)), "pain zones are 200/s ZonePain pits");
    const auto exits = fire1::FindLevelExits(census);
    Check(exits.size() == 1 && exits[0].stem == "lev2_quid1" && exits[0].tag == "norberthatchcutscene",
          "the only exit is NorbertHatchCutscene -> Lev2_Quid1");
    // The egg swaps target CutNorbertEggShake0.
    std::int32_t egg = 0;
    for (const auto& a : census.actors) if (a.object_name == "CutNorbertEggShake0") egg = a.actor_reference;
    for (const auto& s : level.meshes.swaps())
        if (s.tag == "addfireseeds" || s.tag == "cracktheegg" || s.tag == "hatchtheegg")
            Check(s.target == egg && egg != 0 && !s.mesh.empty(), "egg stage swaps resolve to the egg");

    // Drawbridge: touch FireSeedTrigger1, hit the nearest plants, collect 3.
    std::int32_t mover17 = 0, mover3 = 0;
    for (const auto& a : census.actors) {
        if (a.object_name == "Mover17") mover17 = a.actor_reference;
        if (a.object_name == "Mover3") mover3 = a.actor_reference;
    }
    Check(mover17 && mover3, "drawbridge and rock door movers present");
    const auto plant_floor = [&](const fire1::census::Vec3& p) {
        float best = 1e30F, floor = 0;
        for (const auto& plant : level.seeds.plants()) {
            const float d = fire1::census::DistanceXY(p, plant.location);
            if (d < best) { best = d; floor = plant.location[2] - 30; }
        }
        return std::optional<float>(floor);
    };
    fire1::Probes probes;
    probes.ground = plant_floor;
    probes.zone_at = [](const fire1::census::Vec3&) { return std::optional<std::uint8_t>{}; };
    (void)level.Step(0.01F, bridge->location, probes);
    Check(level.seeds.triggers()[bridge == &level.seeds.triggers()[0] ? 0 : 1].armed, "bridge counter armed by touch");
    const auto& plant = level.seeds.plants()[0];
    Check(level.Flipendo(plant.actor, plant.location) == fire1::SpellTarget::plant, "owned plant takes Flipendo");
    bool bridge_open = false;
    for (int i = 0; i < 90 * 14 && !bridge_open; ++i) {
        fire1::census::Vec3 harry{-20000, -20000, 0};
        if (i > 90 * 7) for (const auto& s : level.seeds.seeds()) { harry = {s.position[0], s.position[1], s.position[2] + 30}; break; }
        const auto frame = level.Step(1 / 90.0F, harry, probes);
        Check(fire1::Level::Apply(graph, frame), "owned frame applies");
        for (const auto& e : graph.DrainEffects()) bridge_open = bridge_open || (e.kind == MapEventKind::mover_trigger && e.actor_reference == mover17);
    }
    Check(bridge_open, "three owned seeds open Mover17");

    // Boulder0 rolls into Trigger0 and opens CrunchyRockDoor1 after 0.5 s.
    std::int32_t boulder0 = 0;
    for (const auto& a : census.actors) if (a.object_name == "boulder0") boulder0 = a.actor_reference;
    Check(level.Flipendo(boulder0, {5000, -4070, 100}) == fire1::SpellTarget::boulder, "boulder0 takes Flipendo");
    bool door = false, gone = false;
    for (int i = 0; i < 90 * 6; ++i) {
        const auto frame = level.Step(1 / 90.0F, {-20000, -20000, 0}, probes);
        gone = gone || std::ranges::find(frame.removed, boulder0) != frame.removed.end();
        Check(fire1::Level::Apply(graph, frame) && graph.Advance(1 / 90.0F), "owned boulder frame applies");
        for (const auto& e : graph.DrainEffects()) door = door || (e.kind == MapEventKind::mover_trigger && e.actor_reference == mover3);
    }
    Check(door && gone, "boulder opens CrunchyRockDoor1 and is destroyed at basestation1");
    // BoulderArea pile: boulder2 stops for good at baseStation6 (behavior 1 =
    // BH_Idle2). boulder3 waits at basestation2 (behavior 0 = BH_Idle1); a
    // second spell sends it via HPath_A4 to baseStation3 (BH_Die).
    std::int32_t boulder2 = 0, boulder3 = 0;
    for (const auto& a : census.actors) {
        if (a.object_name == "boulder2") boulder2 = a.actor_reference;
        if (a.object_name == "boulder3") boulder3 = a.actor_reference;
    }
    Check(level.Flipendo(boulder2, {2391, -5100, 0}) == fire1::SpellTarget::boulder, "boulder2 takes Flipendo");
    for (int i = 0; i < 90 * 6; ++i) (void)level.Step(1 / 90.0F, {-20000, -20000, 0}, probes);
    const auto* pile = level.boulders.Find(boulder2);
    Check(pile->state == boulder::State::idle_forever && pile->station == "basestation6" && !level.boulders.Targetable(boulder2),
          "boulder2 stays at baseStation6 (BH_Idle2)");
    Check(level.Flipendo(boulder2, {2391, -5100, 0}) == fire1::SpellTarget::none, "parked boulder2 ignores Flipendo");
    Check(level.Flipendo(boulder3, {1928, -5520, 0}) == fire1::SpellTarget::boulder, "boulder3 takes Flipendo");
    for (int i = 0; i < 90 * 6; ++i) (void)level.Step(1 / 90.0F, {-20000, -20000, 0}, probes);
    const auto* waiter = level.boulders.Find(boulder3);
    Check(waiter->state == boulder::State::waiting && waiter->station == "basestation2" && waiter->destination == "basestation3",
          "boulder3 waits at basestation2 (BH_Idle1)");
    Check(level.Flipendo(boulder3, {1928, -5520, 0}) == fire1::SpellTarget::boulder, "boulder3 second Flipendo");
    for (int i = 0; i < 90 * 8; ++i) (void)level.Step(1 / 90.0F, {-20000, -20000, 0}, probes);
    Check(level.boulders.Find(boulder3)->state == boulder::State::destroyed, "boulder3 is destroyed at baseStation3");
    // FireCrab2 wakes when Harry comes within fWakeupDistance and fires.
    const auto& crab2 = level.crabs.crabs()[0].home[0] > 10000 ? level.crabs.crabs()[1] : level.crabs.crabs()[0];
    const fire1::census::Vec3 by_crab{crab2.home[0] + 150, crab2.home[1], crab2.home[2] + 18};  // both stand on one floor
    fire1::Probes open_floor;  // the plant-height floor above would swallow the bolt
    bool shot = false;
    std::uint32_t burned = 0;
    for (int i = 0; i < 90 * 6 && !burned; ++i) {
        burned += level.Step(1 / 90.0F, by_crab, open_floor).damage;
        shot = shot || !level.crabs.bolts().empty();
    }
    Check(shot && burned >= 5, "owned fire crab wakes and its bolt burns a close Harry");
    // Egg swap through the authored tag.
    Check(graph.Dispatch("addfireseeds"), "AddFireseeds dispatch");
    fire1::Frame swap;
    for (const auto& e : graph.DrainEffects()) (void)level.HandleEffect(e, &swap);
    Check(swap.mesh_changed == std::vector<std::int32_t>{egg} &&
          level.meshes.Current(egg)->mesh == "hpmodels.sknorberteggshakemesh", "owned egg swap via graph");
    const auto bank = level.Save();
    fire1::Level restored;
    Check(restored.Load(census, topology.zone_actor_references), "owned level reloads");
    Check(restored.seeds.Restore(level.seeds.Save()), "owned seed state restores");
    Check(restored.boulders.Restore(level.boulders.Save()), "owned boulder state restores");
    Check(restored.crabs.Restore(level.crabs.Save()), "owned crab state restores");
    Check(restored.meshes.Restore(level.meshes.Save()), "owned mesh state restores");
    const bool restored_ok = restored.Restore(bank);
    if (!restored_ok || restored.Save() != bank) std::cerr << "BANK " << bank << "\nAGAIN " << restored.Save() << '\n';
    Check(restored_ok && restored.Save() == bank, "owned level checkpoint round trip");
    std::cout << "FIRE1_OWNED=PASS plants=7 seeds=21 boulders=6 crabs=2 pain_zones=12/13 exit=lev2_quid1\n";
}
}  // namespace

// Campaign row 12: developer preview only, fire1 runtime on no other row,
// exit through the table's next stem, world fx drawn on the unshipped row.
void CampaignRowTests() {
    using namespace hpvr::quest;
    const auto* row = FindQuestMap(fire1::kMapId);
    Check(row && row->package_path == "Maps/Lev2_fire1.unr" && row->next_stem == "lev2_quid1" && row->shipped == kShipFullCampaign,
          "row 12 is the unshipped Lev2_fire1 with the Lev2_Quid1 exit");
    Check(IsDeveloperPreviewMap(12) == !kShipFullCampaign && HasDeveloperPreviewRules(12) && HasFire1Runtime(12) && HasCreatureRuntime(12) && IsWalkingSpellMap(12) &&
              UsesSharedLevelExit(12) && HasIncendioSpellProfile(12) && !HasCharmsScene(12) && !HasGroundsRuntime(12),
          "row 12 flags");
    for (const auto& map : kQuestMaps) Check(HasFire1Runtime(map.id) == (map.id == 12), "only row 12 runs fire1::Level");
    SetDeveloperQuestMaps(false);
    Check(IsReachableQuestMap(12) == kShipFullCampaign, "release flows reach map 12 only with the campaign");
    SetDeveloperQuestMaps(true);
    Check(IsReachableQuestMap(12) && FindQuestMapByStem("Lev2_fire1.unr ") == row, "developer switch and retail stem reach map 12");
    SetDeveloperQuestMaps(false);
    Check(fire1::kNextStem == row->next_stem && fire1::kObjectiveKey == row->objective_key, "fire1 constants come from the table");
}

int main(int argc, char** argv) {
    try {
        CampaignRowTests();
        SeedTests();
        BoulderTests();
        CrabTests();
        PainAndMeshTests();
        LevelGraphTests();
        if (argc == 2) OwnedTests(argv[1]);
        else if (argc > 2) return 2;
        std::cout << "FIRE1_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FIRE1_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
