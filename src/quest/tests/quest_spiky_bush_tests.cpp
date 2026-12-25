#include "hpvr/quest_inc_b_spiky_bush.h"

#include "quest_census_fixture.h"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest::spiky;
namespace fx = hpvr::quest::fixture;

namespace {
unsigned checks = 0;
void Check(bool value, const char* why) {
    ++checks;
    if (!value) throw std::runtime_error(why);
}
Field Loaded() {
    auto bush = fx::Actor(5, "Hub2.SpikyBush", {0, 0, 0});
    bush.draw_scale = 2.5F; bush.draw_scale_serialized = true;
    auto other = fx::Actor(6, "Hub2.SpikyBush", {5000, 0, 0});
    Field f;
    Check(f.Load(fx::Census({bush, other})), "bushes load");
    f.SetClipDurations(5, 0.8F, 1.5F);
    f.SetClipDurations(6, 0.8F, 1.5F);
    return f;
}
Harry At(float x, bool cutscene = false) { Harry h; h.location = {x, 0, 0}; h.cutscene = cutscene; return h; }
struct Totals { unsigned hits = 0, volleys = 0, wilts = 0; };
Totals Run(Field& f, float seconds, float hz, const Harry& h, const WorldHit& world = {}) {
    Totals t;
    for (unsigned i = 0; i < static_cast<unsigned>(std::lround(seconds * hz)); ++i) {
        const auto r = f.Advance(1 / hz, h, world);
        t.hits += r.spike_hits;
        for (const auto& s : r.sounds) {
            if (s.name.starts_with("spiky_bush_shootlots")) ++t.volleys;
            if (s.name == "spiky_bush_wilt") ++t.wilts;
        }
    }
    return t;
}
}  // namespace

int main() {
    try {
        for (const float hz : {72.F, 90.F, 120.F}) {
            auto f = Loaded();
            const auto near = Run(f, 6, hz, At(150));
            Check(near.volleys >= 3 && near.volleys <= 8, "proximity volleys repeat every Sleep(Rand(2)) + idle");
            Check(near.hits >= near.volleys, "the spike aimed along Harry's bearing reaches him");
            Check(f.Alive(5), "a proximity volley never destroys the bush");
            auto calm = Loaded();
            const auto far = Run(calm, 6, hz, At(260));
            Check(far.volleys == 0 && far.hits == 0, "no volley outside 200 uu");
            auto scene = Loaded();
            const auto cut = Run(scene, 6, hz, At(150, true));
            Check(cut.volleys == 0 && cut.hits == 0, "cutscene mode suppresses volleys");
        }
        {
            auto f = Loaded();
            Report r;
            Check(f.Spell(5, At(1000), r), "any spell hit is accepted");
            Check(r.withered == std::vector<std::int32_t>{5} && f.spikes().size() == 8, "spell hit fires a full volley then withers");
            Check(std::abs(f.spikes()[2].velocity[1] - 300 * std::cos(std::atan2(19.5F, 1000.F))) < 0.5F, "spike 2 flies along yaw 16384");
            Check(std::abs(f.spikes()[0].position[2] - 7.5F) < 1e-4F, "spikes spawn DrawScale*3 above the bush");
            Check(!f.Alive(5) && f.PoseOf(5).mesh == "skspikybushnothornsmesh", "replacement uses the no-thorns mesh");
            Check(!f.Spell(5, At(1000), r), "withered bush ignores further spells");
            const auto t = Run(f, 1.6F, 90, At(4000));
            Check(t.wilts == 1 && f.Find(5)->phase == Phase::withered, "wilt sound once after 1 s, then hold wither");
            Report bump;
            Check(f.Bump(6, At(5000), bump) && !f.Alive(6), "bump destroys too");
        }
        {
            auto f = Loaded();
            Report r;
            (void)f.Spell(5, At(150), r);
            (void)f.Advance(0.1F, At(150));
            const auto bank = f.Save();
            auto g = Loaded();
            Check(g.Restore(bank) && g.Save() == bank, "spikes in flight survive a checkpoint");
            const auto a = Run(f, 1, 90, At(150)), b = Run(g, 1, 90, At(150));
            Check(a.hits == b.hits && f.Save() == g.Save(), "restored volley continues identically");
            const auto good = g.Save();
            Check(!g.Restore(good + " x") && g.Save() == good, "corrupt save rejected transactionally");
        }
        {
            auto f = Loaded();
            Report r;
            (void)f.Spell(5, At(150), r);
            const auto t = Run(f, 2, 90, At(150), [](const Vec3&, const Vec3& to) { return to[2] < 7.0F; });
            Check(f.spikes().empty() && t.hits == 0, "a spike that reaches the world is destroyed before it hits");
            auto g = Loaded();
            (void)g.Spell(5, At(150), r);
            Run(g, 9, 90, At(4000));
            Check(g.spikes().empty(), "stray spikes expire");
        }
        std::cout << "SPIKY_BUSH_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "SPIKY_BUSH_TESTS=FAIL " << e.what() << '\n';
        return 1;
    }
}
