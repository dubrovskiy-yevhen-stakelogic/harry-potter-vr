#include "hpvr/quest_inc_b_tentacula.h"

#include "quest_census_fixture.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
using namespace hpvr::quest::tentacula;
namespace fx = hpvr::quest::fixture;

namespace {
unsigned checks = 0;
void Check(bool value, const char* why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
hpvr::wand::Hp1ActorVisualCensus Scene() {
    auto root = fx::Actor(1, "Hog2.VenomousTent1", {0, 0, 0});
    fx::Name(root, "VT_1_2_LinkName", "Sam");
    root.collision_radius = 170; root.collision_radius_serialized = true;
    root.collision_height = 200; root.collision_height_serialized = true;
    auto big_a = fx::Actor(2, "Hog2.VenomousTent2", {300, 0, 0});
    fx::Name(big_a, "VT_1_2_LinkName", "sam");
    fx::Byte(big_a, "eVTType", 1);
    fx::Float(big_a, "StunTime", 10); fx::Float(big_a, "StunTimeMax", 15); fx::Float(big_a, "fStartDelay", 3);
    big_a.event = "FirstBite";
    auto big_b = fx::Actor(3, "Hog2.VenomousTent2", {-300, 0, 0});
    fx::Name(big_b, "VT_1_2_LinkName", "SAM");
    fx::Byte(big_b, "eVTType", 1);
    auto small_root = fx::Actor(10, "Hog2.VenomousTent1", {5000, 0, 0});
    auto small_head = fx::Actor(11, "Hog2.VenomousTent2", {5036.9F, 0, 0});
    fx::Pair(small_head, "timingData", -1, 0.5F, 2.0F);
    fx::Pair(small_head, "timingData", 1, 0.5F, 1.0F);
    fx::Pair(small_head, "timingData", 2, 1.0F, 1.0F);
    fx::Pair(small_head, "timingData", 3, 1.0F, 1.0F);
    fx::Float(small_head, "fAttackRadiusFromMouth", 60);
    auto far_head = fx::Actor(12, "Hog2.VenomousTent2", {5100, 0, 0});
    return fx::Census({root, big_a, big_b, small_root, small_head, far_head});
}
Field Loaded() {
    Field f;
    Check(f.Load(Scene()), "synthetic tentacula census loads");
    for (const auto& p : f.plants()) f.SetClips(p.actor, {0.5F, 0.5F, 1.2F});
    return f;
}
Harry Away() { Harry h; h.location = {0, 4000, 0}; return h; }
void Run(Field& f, float seconds, float hz, const Harry& harry, Report* sum = nullptr) {
    const unsigned frames = static_cast<unsigned>(std::lround(seconds * hz));
    for (unsigned i = 0; i < frames; ++i) {
        auto r = f.Advance(1 / hz, harry);
        if (sum) {
            sum->damage += r.damage;
            sum->events.insert(sum->events.end(), r.events.begin(), r.events.end());
            sum->sounds.insert(sum->sounds.end(), r.sounds.begin(), r.sounds.end());
        }
    }
}
}  // namespace

int main() {
    try {
        {
            auto f = Loaded();
            auto sam = f.LinkedHeads(1);
            std::ranges::sort(sam);
            Check(sam == std::vector<std::int32_t>{2, 3}, "link name groups heads case-insensitively");
            Check(f.LinkedHeads(10) == std::vector<std::int32_t>{11}, "unlinked VT1 affects VT2 inside 60 uu only");
            Check(f.Find(2)->size == Size::large && f.Find(11)->size == Size::small, "eVTType byte selects size");
            Check(f.Find(11)->timing[3][0] == 1.0F && f.Find(11)->timing[4][1] == 0, "sparse timingData indexes kept");
        }
        for (const float hz : {72.F, 90.F, 120.F}) {
            auto f = Loaded();
            Report hit;
            Check(f.Incendio(1, hit), "hit on body accepted");
            Check(f.Find(1)->phase == Phase::wilt_down && f.Find(2)->phase == Phase::stun_down && f.Find(3)->phase == Phase::stun_down,
                  "body wilts and forwards a stun to every linked head");
            Check(std::ranges::count(hit.events, std::string("firstbite")) == 1, "first hit sends the head Event");
            Check(std::ranges::any_of(hit.sounds, [](const Sound& s) { return s.name.starts_with("vt_big_ouch"); }), "large ouch sound");
            Run(f, 0.55F, hz, Away());
            Check(f.Find(2)->phase == Phase::stunned && std::abs(f.Find(2)->stun_timer - 10) < 0.01F, "stun timer starts at StunTime");
            Check(!f.Find(1)->collision && f.Find(2)->collision, "small body loses collision; large heads keep it");
            Check(!f.Incendio(1, hit), "wilted body cannot be hit (collision off)");
            Report again;
            Check(f.Incendio(2, again) && again.events.empty(), "second hit sends no Event");
            Check(std::abs(f.Find(2)->stun_timer - 15) < 0.01F, "stun extension is capped at StunTimeMax");
            Run(f, 14.6F, hz, Away());
            Check(f.Find(2)->phase == Phase::stunned, "extended stun still running at 15.15 s");
            Run(f, 0.5F, hz, Away());
            Check(f.Find(2)->phase == Phase::stun_up, "head wakes after 0.5 + 15 s");
            Run(f, 0.6F, hz, Away());
            Check(!Stunned(f.Find(2)->phase) && !Stunned(f.Find(3)->phase), "heads return to the attack cycle");
            Check(f.Find(1)->phase == Phase::active && f.Find(1)->collision, "body recovers and collides again");
        }
        {
            // Small wilt accumulation: hit during wilt_down adds WiltTime up to WiltTimeMax.
            auto f = Loaded();
            Report r;
            Check(f.Incendio(11, r) && std::abs(f.Find(11)->stun_timer - 3) < 1e-4F, "small head wilt adds WiltTime");
            Check(std::ranges::any_of(r.sounds, [](const Sound& s) { return s.name == "vt_small_wilt"; }), "wilt sound");
            Check(f.Incendio(11, r) && std::abs(f.Find(11)->stun_timer - 6) < 1e-4F, "second hit in the stun anim accumulates");
            Check(f.Incendio(11, r) && std::abs(f.Find(11)->stun_timer - 6) < 1e-4F, "accumulation capped at WiltTimeMax");
            Run(f, 0.55F, 90, Away());
            Check(f.Find(11)->phase == Phase::wilted && !f.Targetable(11), "wilted head stops colliding");
            Check(f.Incendio(10, r) && std::abs(f.Find(11)->stun_timer - 6) < 0.6F, "unlinked body still reaches a wilted head");
            Check(f.PoseOf(11).clip == "stunned" && f.PoseOf(10).clip == "idle", "VT2 loops stunned; VT1 only idles");
        }
        for (const float hz : {72.F, 90.F, 120.F}) {
            // Lunge cycle: start delay 1, then periods 0.5/0.5/1/1 with speeds 2/1/1/1, index 4 wraps.
            auto f = Loaded();
            std::vector<unsigned> order;
            float first = -1, t = 0;
            Phase last = Phase::active;
            for (unsigned i = 0; i < static_cast<unsigned>(12 * hz); ++i) {
                const unsigned index = f.Find(11)->timing_index;
                (void)f.Advance(1 / hz, Away());
                t += 1 / hz;
                const auto phase = f.Find(11)->phase;
                if (phase == Phase::lunge && last != Phase::lunge) {
                    if (first < 0) first = t;
                    order.push_back(index);
                }
                last = phase;
            }
            Check(std::abs(first - 1.5F) < 2.5F / hz, "first lunge after start delay plus period");
            Check(order.size() >= 5 && order[0] == 0 && order[1] == 1 && order[2] == 2 && order[3] == 3 && order[4] == 0,
                  "zero animSpeed after index 0 wraps the cycle");
        }
        {
            // Full lunge check: Harry on the mouth sphere at extend time takes iVTDamageAmount.
            auto f = Loaded();
            Harry h;
            h.location = {5036.9F + 110, 0, 25};   // facing +X (yaw 0), mouth at 110 uu, +25 z
            Report sum;
            Run(f, 3, 90, h, &sum);
            Check(sum.damage >= 5, "Harry in bite reach is damaged");
            auto blocked = Loaded();
            unsigned damage = 0;
            for (unsigned i = 0; i < 270; ++i)
                damage += blocked.Advance(1 / 90.F, h, [](const Vec3&, const Vec3&) { return false; }).damage;
            Check(damage == 0, "optional line-of-sight blocks bites through scenery");
            Harry gated = h;
            gated.hittable = false;
            auto immune = Loaded();
            unsigned none = 0;
            for (unsigned i = 0; i < 270; ++i) none += immune.Advance(1 / 90.F, gated).damage;
            Check(none == 0, "Harry in his hit state takes no damage");
        }
        {
            auto f = Loaded();
            Harry h;
            h.location = {100, 0, 50};
            Check(f.Advance(1 / 90.F, h).damage == 5, "touching the body in patrol hurts 5");
            Report r;
            (void)f.Incendio(1, r);
            Run(f, 0.6F, 90, Away());
            unsigned d = 0;
            for (unsigned i = 0; i < 30; ++i) {
                const auto step = f.Advance(1 / 90.F, h);
                if (std::ranges::count(step.hitters, 1)) d += step.damage;
            }
            Check(d == 0, "wilted body does not bump-damage");
        }
        {
            auto f = Loaded();
            Check(f.Trigger(3) && !f.Trigger(1), "Trigger() only queues on heads");
            Report r = f.Advance(1 / 90.F, Away());
            Check(f.Find(3)->phase == Phase::stun_down && !r.sounds.empty(), "triggered head handles a hit on its next active tick");
        }
        {
            auto f = Loaded();
            Report r;
            (void)f.Incendio(1, r);
            Run(f, 2.3F, 90, Away());
            const auto bank = f.Save();
            auto g = Loaded();
            Check(g.Restore(bank) && g.Save() == bank, "mid-stun save round trip");
            Run(f, 3, 90, Away());
            Run(g, 3, 90, Away());
            Check(f.Save() == g.Save(), "restored field continues identically");
            const auto good = g.Save();
            Check(!g.Restore(good + " 1") && g.Save() == good, "trailing junk rejected transactionally");
            Check(!g.Restore("VT1 1 2 3") && g.Save() == good, "count mismatch rejected");
        }
        {
            auto bad = Scene();
            fx::Pair(bad.actors[4], "timingData", 7, 1, 1);
            Field f;
            Check(!f.Load(bad), "timingData index beyond 6 rejected");
        }
        std::cout << "TENTACULA_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "TENTACULA_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
