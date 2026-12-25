// Gameplay object FX on the ParticleFX GPU path (see header).
#include "hpvr/quest_gameplay_visuals.h"
#include "hpvr/quest_mesh_swap.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace hpvr::quest::gameplay_visuals {
namespace {

bool Finite(const Vec3& v) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

// Emitter ids of the presenter: high bit pattern no actor reference uses.
constexpr std::int32_t kIdBase = 0x60000000;

const std::array<Style, kKindCount> kStyles{{
    // Hub2.Bludger: trail Bludger_FX, halo Bludger_Halo; ExplodeMine spawns Bludger_Explo.
    {Kind::bludger_mine, "bludger_mine", {"hpparticle.bludger_halo", {}}, {"hpparticle.bludger_fx", {}},
     "hpparticle.bludger_explo", true, {0.55F, 0.42F, 0.30F, 0.9F}, 20, 0.12F},
    // Hub2.ThrownRemembrall: RememberAllMesh (cooked on row 9, kGameplayMeshes) with a Quaffle_FX trail.
    {Kind::remembrall, "remembrall", {}, {"hpparticle.quaffle_fx", {}}, {}, true, {0.95F, 0.85F, 0.85F, 0.95F}, 10, 0.06F},
    // Hub2.SpikeyPlantSpike: skspikybushthornMesh (sprite stand-in) and the SpikyBushSmoke trailer.
    {Kind::spike, "spike", {}, {"hub2.spikybushsmoke", "hpparticle.sb_flyingleaves"}, {}, true,
     {0.45F, 0.62F, 0.28F, 0.95F}, 5, 0.08F},
    // HPBase.spellFire: Mesh None, fly Crabfire; SmokeExplo_01 only in Flying.ProcessTouch.
    {Kind::crab_blast, "crab_blast", {"hpparticle.crabfire", {}}, {}, "hpparticle.smokeexplo_01", false,
     {1.0F, 0.55F, 0.2F, 0.9F}, 10, 0.1F},
    // Hog2.Doxie1: the Doxie_fx wing dust trails the flying doxie.
    {Kind::doxie, "doxie", {}, {"hpparticle.doxie_fx", {}}, {}, false, {0.7F, 0.8F, 1.0F, 0.6F}, 4, 0.15F},
    // SpawnThingy JellyBean in flight: bean mesh stand-in.
    {Kind::bean, "bean", {}, {}, {}, true, {0.95F, 0.75F, 0.25F, 0.95F}, 4, 0.1F},
    // HPBase.FireSeeds: FSSeedFire + FSSeedSmoke trailers while too hot to touch
    // (AppendFire1Sprites draws the body).
    {Kind::fire_seed, "fire_seed", {"hpparticle.fsseedfire", {}}, {"hpparticle.fsseedsmoke", {}}, {}, false,
     {1.0F, 0.62F, 0.25F, 0.9F}, 8, 0.12F},
    // HPBase.FireSeedPlant: FSPlantFire trailer until it wilts, FireSeedSmoke 80 uu up as steam.
    {Kind::fire_plant, "fire_plant", {"hpparticle.fsplantfire", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    {Kind::plant_steam, "plant_steam", {}, {}, "hpparticle.fireseedsmoke", false, {1, 1, 1, 1}, 8, 0.1F},
    // HarryPotter.boulder: BoulderTrail trailer while it rolls.
    {Kind::boulder, "boulder", {"hpparticle.bouldertrail", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    // HPBase.spellVoldemortStraight / Tracking: DrawType None, their fly and hit classes.
    {Kind::vold_straight, "vold_straight", {"hpparticle.spellvoldstraightfx", {}}, {}, "hpparticle.smokeexplo_01", false, {1, 0.35F, 0.25F, 1}, 12, 0.1F},
    {Kind::vold_tracking, "vold_tracking", {"hpparticle.spellvoldtrackingfx", {}}, {}, "hpparticle.repairo_hit", false, {0.55F, 1, 0.35F, 1}, 12, 0.1F},
    // The moving emitters of BossQuirrel.StateDead and the taunts (debris::Field moves them).
    {Kind::vold_fireball, "vold_fireball", {"hpparticle.voldbigfireball", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    {Kind::vold_circling, "vold_circling", {"hpparticle.voldeffectcircling", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    // Hub4.DummyPotionBottle Bottleflash (1.5 s) and Hub4.MagicPotionBottle bEmitParticles.
    {Kind::potion_flash, "potion_flash", {"hpparticle.potion_flash", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    {Kind::potion_sparkle, "potion_sparkle", {"hpparticle.potion_sparkle", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    {Kind::vold_lob, "vold_lob", {"hpparticle.voldeffectlob", {}}, {}, {}, false, {1, 1, 1, 1}, 8, 0.1F},
    // flyParticleEffectClass / hitParticleEffectClass of the spell classes.
    {Kind::spell_aloho, "spell_aloho", {"hpparticle.aloh_fly", {}}, {}, "hpparticle.aloh_hit", false, {1, 1, 1, 1}, 8, 0.1F},
    {Kind::spell_wing, "spell_wing", {"hpparticle.wing_fly", {}}, {}, "hpparticle.wing_hit", false, {1, 1, 1, 1}, 8, 0.1F},
}};

}  // namespace

const std::array<Style, kKindCount>& Styles() { return kStyles; }
const Style& StyleFor(Kind kind) { return kStyles[static_cast<std::size_t>(kind) % kKindCount]; }

std::vector<std::string> RequiredClasses() {
    std::vector<std::string> out;
    const auto add = [&](std::string_view name) {
        if (!name.empty() && std::ranges::find(out, name) == out.end()) out.emplace_back(name);
    };
    for (const auto& s : kStyles) {
        for (const auto name : s.follow) add(name);
        for (const auto name : s.trail) add(name);
        add(s.end);
    }
    return out;
}

particle_fx::Params CoreParams(const std::array<float, 4>& color, float size_uu) {
    auto p = particle_fx::EngineParticleParams();
    p.particles_per_sec = {24, 0};
    p.source_width = p.source_height = p.source_depth = {};
    p.angular_spread_width = p.angular_spread_height = {};
    p.speed = {};
    p.lifetime = {0.25F, 0};
    p.color_start.base = {color[0], color[1], color[2], 0};
    p.color_end.base = p.color_start.base;
    p.color_end_serialized = true;
    p.alpha_start = {std::clamp(color[3], 0.0F, 1.0F), 0};
    p.alpha_end = p.alpha_start;
    const float size = std::isfinite(size_uu) ? std::clamp(size_uu, 0.5F, 200.0F) : 8.0F;
    p.size_width = p.size_length = {size, 0};
    p.size_end_scale = {1, 0};
    p.gravity_modifier = 0;
    p.gravity = {};
    p.texture.clear();  // atlas glow fallback
    p.particles_max = 0;
    return p;
}

particle_fx::Params SegmentParams(const particle_fx::Params& cls, float interval) {
    auto p = cls;
    const float rate = std::isfinite(cls.particles_per_sec.base) ? std::clamp(particle_fx::EmissionRate(cls), 1.0F, 2000.0F) : 20.0F;
    const float span = std::isfinite(interval) ? std::clamp(interval, 0.01F, 1.0F) : 0.1F;
    p.particles_max = std::clamp(static_cast<std::int32_t>(std::ceil(rate * span)), 1,
                                 static_cast<std::int32_t>(particle_fx::kMaximumFxParticlesPerEmitter));
    return p;
}

const particle_fx::Params* ClassTable::Find(std::string_view folded) const {
    const auto found = params.find(folded);
    return found == params.end() ? nullptr : &found->second;
}
const particle_fx::Params* ClassTable::First(std::span<const std::string_view> candidates) const {
    for (const auto name : candidates)
        if (!name.empty())
            if (const auto* p = Find(name)) return p;
    return nullptr;
}

ClassTable ResolveClasses(std::span<const particle_fx::ClassDefaults* const> packages) {
    ClassTable table;
    for (const auto& name : RequiredClasses())
        for (const auto* package : packages) {
            if (!package) continue;
            const auto found = package->classes.find(name);
            if (found == package->classes.end()) continue;
            table.params.emplace(name, particle_fx::ResolveParams(found->second));
            break;
        }
    return table;
}

ClassTable LoadClasses(const std::filesystem::path& data_root) {
    const auto system = [&](std::string_view file) {
        for (const char* dir : {"System", "system"}) {
            const auto p = data_root / dir / file;
            std::error_code error;
            if (std::filesystem::exists(p, error)) return p;
        }
        return std::filesystem::path{};
    };
    const auto wanted = RequiredClasses();
    std::vector<std::string> particle_wanted, hub2_wanted;
    for (const auto& name : wanted) (name.starts_with("hub2.") ? hub2_wanted : particle_wanted).push_back(name);
    particle_fx::ClassDefaults particle, hub2;
    if (const auto p = system("HPParticle.u"); !p.empty()) particle = particle_fx::LoadClassDefaults(p, particle_wanted);
    if (const auto p = system("Hub2.u"); !p.empty() && !hub2_wanted.empty()) {
        // Hub2's ParticleFX subclasses chain into HPParticle/Engine: decode with the engine defaults.
        hub2 = particle_fx::LoadClassDefaults(p, hub2_wanted, system("Engine.u"));
    }
    const std::array<const particle_fx::ClassDefaults*, 2> packages{&particle, &hub2};
    return ResolveClasses(packages);
}

std::uint64_t LocationKey(const Vec3& location) {
    std::uint64_t h = 1469598103934665603ULL;
    for (const float f : location) {
        const auto bits = std::bit_cast<std::uint32_t>(f == 0.0F ? 0.0F : f);
        h = (h ^ bits) * 1099511628211ULL;
    }
    return h;
}

void Presenter::Load(ClassTable classes, world_fx::World& world) {
    Clear(world);
    classes_ = std::move(classes);
    world.gameplay_classes.clear();
    for (std::size_t k = 0; k < kKindCount; ++k) {
        const auto& s = kStyles[k];
        follow_[k] = classes_.First(s.follow);
        trail_[k] = classes_.First(s.trail);
        const std::array<std::string_view, 1> end{s.end};
        end_[k] = classes_.First(end);
        core_[k] = CoreParams(s.core_color, s.core_size_uu);
        for (const auto* p : {follow_[k], trail_[k], end_[k]})
            if (p) world.gameplay_classes.push_back(*p);
        if (s.core) world.gameplay_classes.push_back(core_[k]);
    }
    tracks_.clear();
    stats_ = {};
    loaded_ = true;
}

std::int32_t Presenter::Spawn(world_fx::World& world, const particle_fx::Params& params, const Vec3& position, bool persistent) {
    const auto seed = static_cast<std::int32_t>(kIdBase | (serial_++ & 0x0fffffffU));
    auto e = particle_fx::MakeBurst(params, position, world.clock, seed);
    e.unreal_axes = world.unreal_axes;
    if (persistent) {
        e.params.particles_max = 0;  // continuous while the object lives
        e.expires_at = -1;
    }
    world.gameplay.push_back(std::move(e));
    return seed;
}

void Presenter::Release(world_fx::World& world, std::int32_t id) {
    if (!id) return;
    for (auto& e : world.gameplay)
        if (e.actor_reference == id && e.expires_at < 0) {
            particle_fx::SetEmission(e, false, world.clock);
            e.expires_at = world.clock + particle_fx::MaximumLifetime(e.params) + 0.05;
            return;
        }
}

void Presenter::Move(world_fx::World& world, std::int32_t id, const Vec3& position) {
    if (!id) return;
    for (auto& e : world.gameplay)
        if (e.actor_reference == id) { particle_fx::MoveEmitter(e, position, world.clock); return; }
}

void Presenter::Bound(world_fx::World& world) {
    // Oldest finite emitters (segments, end bursts, released follows) go first;
    // a live object's own emitter is only dropped when nothing else is left.
    while (world.gameplay.size() > kMaximumGameplayEmitters) {
        auto victim = std::ranges::find_if(world.gameplay, [](const auto& e) { return e.expires_at >= 0; });
        if (victim == world.gameplay.end()) victim = world.gameplay.begin();
        world.gameplay.erase(victim);
        ++stats_.evicted;
    }
}

void Presenter::Update(world_fx::World& world, std::span<const Sample> alive, std::span<const Ending> endings) {
    if (!loaded_) return;
    particle_fx::PruneExpired(world.gameplay, world.clock);
    for (auto& [key, track] : tracks_) track.seen = false;
    for (const auto& sample : alive) {
        if (!Finite(sample.position)) continue;
        const auto k = static_cast<std::size_t>(sample.kind) % kKindCount;
        const Key key{static_cast<std::uint8_t>(k), sample.key};
        auto found = tracks_.find(key);
        if (found == tracks_.end()) {
            if (tracks_.size() >= kMaximumTracked) continue;
            Track t;
            t.position = sample.position;
            if (follow_[k]) { t.follow = Spawn(world, *follow_[k], sample.position, true); ++stats_.follow_emitters; }
            if (kStyles[k].core && !sample.meshed) { t.core = Spawn(world, core_[k], sample.position, true); ++stats_.follow_emitters; }
            found = tracks_.emplace(key, t).first;
        }
        auto& t = found->second;
        t.seen = true;
        t.position = sample.position;
        Move(world, t.follow, sample.position);
        Move(world, t.core, sample.position);
        if (trail_[k] && world.clock - t.last_segment >= kStyles[k].trail_interval) {
            (void)Spawn(world, SegmentParams(*trail_[k], kStyles[k].trail_interval), sample.position, false);
            t.last_segment = world.clock;
            ++stats_.segments;
        }
    }
    const auto finish = [&](std::size_t k, const Vec3& position, End end) {
        if (end == End::burst && end_[k] && Finite(position)) { (void)Spawn(world, *end_[k], position, false); ++stats_.bursts; }
    };
    for (const auto& ending : endings) {
        const auto k = static_cast<std::size_t>(ending.kind) % kKindCount;
        const Key key{static_cast<std::uint8_t>(k), ending.key};
        if (const auto found = tracks_.find(key); found != tracks_.end()) {
            Release(world, found->second.follow);
            Release(world, found->second.core);
            finish(k, Finite(ending.position) ? ending.position : found->second.position, ending.end);
            tracks_.erase(found);
        } else {
            finish(k, ending.position, ending.end);
        }
    }
    for (auto it = tracks_.begin(); it != tracks_.end();) {
        if (it->second.seen) { ++it; continue; }
        Release(world, it->second.follow);
        Release(world, it->second.core);
        it = tracks_.erase(it);
    }
    Bound(world);
    stats_.tracked = tracks_.size();
}

void Presenter::Clear(world_fx::World& world) {
    std::erase_if(world.gameplay, [](const auto& e) {
        return (static_cast<std::uint32_t>(e.actor_reference) & 0xf0000000U) == static_cast<std::uint32_t>(kIdBase);
    });
    tracks_.clear();
    stats_.tracked = 0;
}

std::vector<MeshVariant> MeshVariantsFor(const wand::Hp1ActorVisualCensus& census) {
    std::vector<MeshVariant> out;
    if (census.status != wand::Hp1ProfileStatus::ok) return out;
    const auto fold = [](std::string_view text) {
        std::string s(text);
        for (auto& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        return s;
    };
    const auto add = [&](std::int32_t actor, std::string mesh, std::string_view clip) {
        if (!actor || mesh.empty()) return;
        unsigned slot = 0;
        for (const auto& v : out)
            if (v.actor == actor) {
                if (v.mesh == mesh) return;
                ++slot;
            }
        if (slot < 8) out.push_back({actor, slot, std::move(mesh), std::string(clip)});
    };
    for (const auto& a : census.actors)
        if (const auto* replacement = mesh_swap::FindClassReplacement(fold(a.qualified_class_name)))
            add(a.actor_reference, std::string(replacement->mesh), replacement->clip);
    mesh_swap::MeshSwapBoard board;
    if (board.Load(census))
        for (const auto& rule : board.rules()) add(rule.target, rule.mesh, {});
    return out;
}

std::vector<GameplayMeshDraw> GameplayMeshesFor(unsigned map_id, const wand::Hp1ActorVisualCensus& census) {
    std::vector<GameplayMeshDraw> out;
    if (census.status != wand::Hp1ProfileStatus::ok) return out;
    const auto fold = [](std::string_view text) {
        std::string s(text);
        for (auto& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        return s;
    };
    for (const auto& m : kGameplayMeshes) {
        if (m.map_id != map_id) continue;
        std::int32_t anchor = 0;
        unsigned placed = 0;
        for (const auto& a : census.actors)
            if (a.actor_reference > 0 && a.location_serialized && fold(a.qualified_class_name) == m.anchor_class) {
                anchor = a.actor_reference;
                ++placed;
            }
        if (placed != 1) return {};
        for (unsigned i = 0; i < m.count; ++i) {
            const unsigned slot = m.first_slot + i;
            if (slot >= 8) return {};
            out.push_back({&m, anchor, MeshVariantReference(anchor, slot)});
        }
    }
    return out;
}

std::vector<std::optional<std::size_t>> AssignPoolSlots(std::vector<std::uint64_t>& slots, std::span<const std::uint64_t> alive) {
    std::vector<std::optional<std::size_t>> out(alive.size());
    // Free the slots of objects that are gone, keep the others where they are.
    for (auto& key : slots)
        if (key && std::ranges::find(alive, key) == alive.end()) key = 0;
    // A key listed twice: only its first entry takes (or keeps) a slot.
    const auto repeated = [&](std::size_t i) {
        const auto end = alive.begin() + static_cast<std::ptrdiff_t>(i);
        return std::find(alive.begin(), end, alive[i]) != end;
    };
    for (std::size_t i = 0; i < alive.size(); ++i) {
        if (!alive[i] || repeated(i)) continue;
        if (const auto kept = std::ranges::find(slots, alive[i]); kept != slots.end())
            out[i] = static_cast<std::size_t>(kept - slots.begin());
    }
    for (std::size_t i = 0; i < alive.size(); ++i) {
        if (out[i] || !alive[i] || repeated(i)) continue;
        const auto free = std::ranges::find(slots, std::uint64_t{0});
        if (free == slots.end()) continue;
        *free = alive[i];
        out[i] = static_cast<std::size_t>(free - slots.begin());
    }
    return out;
}

std::optional<Vec3> BeanFlightPosition(const BeanFlight& flight, double clock) {
    if (flight.path.empty() || !std::isfinite(clock)) return std::nullopt;
    const double t = clock - flight.start;
    if (t < 0) return std::nullopt;
    const float duration = std::isfinite(flight.duration) ? std::max(0.0F, flight.duration) : 0.0F;
    const float rest = std::isfinite(flight.rest_seconds) ? std::max(0.0F, flight.rest_seconds) : 0.0F;
    if (t > static_cast<double>(duration) + rest) return std::nullopt;
    if (flight.path.size() == 1 || duration <= 0 || t >= duration) return flight.path.back();
    const double f = t / duration * static_cast<double>(flight.path.size() - 1);
    const auto i = std::min(static_cast<std::size_t>(f), flight.path.size() - 2);
    const float u = static_cast<float>(f - static_cast<double>(i));
    const auto& a = flight.path[i];
    const auto& b = flight.path[i + 1];
    return Vec3{a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, a[2] + (b[2] - a[2]) * u};
}

}  // namespace hpvr::quest::gameplay_visuals
