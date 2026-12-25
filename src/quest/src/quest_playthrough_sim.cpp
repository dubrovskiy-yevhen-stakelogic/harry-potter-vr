#include "hpvr/quest_playthrough_sim.h"

#include "hpvr/quest_maps.h"
#include "hpvr/quest_playthrough_campaign.h"
#include "hpvr/quest_spell_types.h"

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <sstream>

namespace hpvr::quest::playthrough {
namespace {
std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
std::string Trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) text.remove_suffix(1);
    return std::string(text);
}
const char* KindName(MapEventNodeKind kind) {
    switch (kind) {
    case MapEventNodeKind::trigger: return "trigger";
    case MapEventNodeKind::spell_trigger: return "spell_trigger";
    case MapEventNodeKind::dispatcher: return "dispatcher";
    case MapEventNodeKind::counter: return "counter";
    case MapEventNodeKind::round_robin: return "round_robin";
    case MapEventNodeKind::mover: return "mover";
    case MapEventNodeKind::cutscene: return "cutscene";
    case MapEventNodeKind::sound: return "sound";
    case MapEventNodeKind::music: return "music";
    case MapEventNodeKind::actor: return "actor";
    case MapEventNodeKind::checkpoint: return "checkpoint";
    case MapEventNodeKind::star: return "star";
    case MapEventNodeKind::stars_trigger: return "stars_trigger";
    case MapEventNodeKind::change_level: return "change_level";
    case MapEventNodeKind::particle_trigger: return "particle_trigger";
    case MapEventNodeKind::particle: return "particle";
    }
    return "?";
}
const char* StepName(StepKind kind) {
    switch (kind) {
    case StepKind::touch: return "touch";
    case StepKind::spell: return "spell";
    case StepKind::collect_star: return "collect_star";
    case StepKind::signal: return "signal";
    case StepKind::dispatch: return "dispatch";
    case StepKind::learn: return "learn";
    case StepKind::wait: return "wait";
    case StepKind::place: return "place";
    case StepKind::pickup: return "pickup";
    case StepKind::runtime: return "runtime";
    case StepKind::drive: return "drive";
    case StepKind::walk: return "walk";
    case StepKind::watch: return "watch";
    }
    return "?";
}
std::string NodeState(const MapEventNode& node) {
    std::string s;
    s += node.active ? "active" : "inactive";
    if (node.consumed) s += ",consumed";
    if (node.signaled) s += ",signaled";
    if (node.awaiting_signal) s += ",awaiting";
    if (node.kind == MapEventNodeKind::counter) s += ",remaining=" + std::to_string(node.remaining);
    return s;
}
// Op and argument of a CastNScript line ("Trigger Foo" -> trigger, Foo).
std::pair<std::string, std::string> SplitCommand(std::string_view line) {
    const auto text = Trim(line);
    const auto space = text.find_first_of(" \t");
    if (space == std::string::npos) return {Fold(text), {}};
    return {Fold(text.substr(0, space)), Trim(std::string_view(text).substr(space + 1))};
}
bool IsLesson(const MapEventNode& node) { return node.class_name == "hpbase.spelllearntrigger"; }
// Retail class defaults the instance census leaves out (Hog2.u / Hub2.u
// / HarryPotter.u eVulnerableToSpell).
std::string ClassDefaultSpell(std::string_view cls) {
    if (cls == "hog2.snail" || cls == "hog2.doxie1" || cls == "hog2.firecrab" || cls == "harrypotter.rolllog")
        return std::string(SpellClassForVulnerability(kSpellFlipendo));
    if (cls == "hog2.venomoustent1" || cls == "hog2.venomoustent2" || cls == "hub2.spikybush")
        return std::string(SpellClassForVulnerability(kSpellIncendio));
    // Compiled class defaults of the spell-reactive props (bronzechest eVulnerableToSpell 1,
    // bronzecauldron 13; the iron, gold and wood chests are bronzechest subclasses; Flipendo vases
    // react to Flipendo).
    if (cls == "hprops.bronzechest" || cls == "hprops.ironchest" || cls == "hprops.goldchest" || cls == "hprops.woodchest")
        return "spellaloho";
    if (cls == "hprops.bronzecauldron" || cls.starts_with("hprops.flipendovase")) return "spellflip";
    return {};
}
// Hub2.SpikyBush overrides TakeSpellEffect: any spell wilts it.
bool AnySpellAffects(std::string_view cls) { return cls == "hub2.spikybush"; }
// Engine.Trigger ETriggerType values.
constexpr std::uint8_t kClassProximity = 2, kShoot = 4;
// Classes Harry himself satisfies on a TT_ClassProximity trigger (Harry -> baseHarry -> baseChar -> Pawn).
bool HarryIs(std::string_view cls) {
    return cls == "harrypotter.harry" || cls == "hpbase.baseharry" || cls == "hpbase.basechar" ||
        cls == "engine.pawn" || cls == "engine.actor";
}
}  // namespace

std::vector<CutsceneScript> LoadCutsceneScripts(const wand::Hp1ActorVisualCensus& census) {
    std::vector<CutsceneScript> result;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hpbase.cutscene") continue;
        CutsceneScript scene;
        scene.actor_reference = actor.actor_reference;
        scene.object_name = Fold(actor.object_name);
        scene.tag = Fold(actor.tag.empty() ? "cutscene" : actor.tag);
        std::array<bool, 10> cast{};
        std::array<std::int32_t, 10> cast_actor{};
        std::array<std::vector<std::string>, 10> lines;
        for (const auto& p : actor.serialized_properties) {
            const auto name = Fold(p.name);
            if (name == "blevelloadstarts" && p.boolean_value_serialized) scene.play_on_load = p.boolean_value;
            else if (name == "cast" && p.object_reference_serialized && p.object_reference != 0) {
                const auto index = p.array_index < 0 ? 0U : static_cast<std::size_t>(p.array_index);
                if (index < cast.size()) { cast[index] = true; cast_actor[index] = p.object_reference; }
            } else if (name.size() == 11 && name.starts_with("cast") && name.ends_with("script") &&
                       name[4] >= '0' && name[4] <= '9' && p.text_value_serialized) {
                auto& track = lines[static_cast<std::size_t>(name[4] - '0')];
                const auto index = p.array_index < 0 ? 0U : static_cast<std::size_t>(p.array_index);
                if (index >= 64) continue;
                if (track.size() <= index) track.resize(index + 1);
                track[index] = p.text_value;
            }
        }
        // The Quest interpreter plays only slots with a Cast actor (LoadIntroCutscene).
        for (std::size_t i = 0; i < cast.size(); ++i) {
            if (!cast[i]) continue;
            std::vector<std::string> track;
            for (const auto& line : lines[i]) if (!Trim(line).empty()) track.push_back(line);
            scene.tracks.push_back(std::move(track));
            scene.track_actors.push_back(cast_actor[i]);
        }
        result.push_back(std::move(scene));
    }
    return result;
}

CutsceneRun RunCutscene(const CutsceneScript& scene, const std::function<void(std::string_view)>& on_trigger,
                        const std::function<void(std::size_t, std::string_view, std::string_view)>& on_line) {
    CutsceneRun result;
    std::vector<std::size_t> cursor(scene.tracks.size());
    std::set<std::string> cues;
    for (unsigned pass = 0; pass < 4096; ++pass) {
        bool progress = false, finished = true;
        for (std::size_t i = 0; i < scene.tracks.size(); ++i) {
            const auto& commands = scene.tracks[i];
            while (cursor[i] < commands.size()) {
                const auto [op, argument] = SplitCommand(commands[cursor[i]]);
                if (op == "waitfor" && !cues.contains(Fold(argument))) break;
                ++cursor[i];
                progress = true;
                if (on_line) on_line(i, op, argument);
                if (op == "cue") cues.insert(Fold(argument));
                else if (op == "trigger") {
                    result.triggers.push_back(Fold(argument));
                    if (on_trigger) on_trigger(Fold(argument));
                } else if (op == "changelevel") {
                    result.change_level = QuestLevelStem(argument);
                    result.completed = true;
                    return result;
                }
            }
            if (cursor[i] < commands.size()) finished = false;
        }
        if (finished) { result.completed = true; return result; }
        if (!progress) break;
    }
    for (std::size_t i = 0; i < scene.tracks.size(); ++i)
        if (cursor[i] < scene.tracks[i].size()) result.stuck_waits.push_back(SplitCommand(scene.tracks[i][cursor[i]]).second);
    return result;
}

std::set<std::string> MapSpells(unsigned map_id) {
    std::set<std::string> spells;
    // Broom rows cast no spell (Lev3_Quid2 and Lev5_FlyKeys carry only kCampaign flags).
    if (IsBroomMap(map_id) || map_id == kLev3Quid2MapId || map_id == kLev5FlyKeysMapId) return spells;
    if (IsWalkingSpellMap(map_id) || map_id == kIntroductionMapId) spells.insert("spellflip");
    if (HasCharmsSpellProfiles(map_id)) { spells.insert("spellaloho"); spells.insert("spelllev"); }
    if (HasIncendioSpellProfile(map_id)) spells.insert("spellincendio");
    // Rows 14-29 carry only kCampaign flags so far: the spells a player has
    // learned by then (Flipendo, the charms, Incendio; Lumos from map 16).
    if (map_id >= kLev3IntroMapId && HasCampaignCharms(map_id)) {
        spells.insert("spellflip"); spells.insert("spellaloho"); spells.insert("spelllev");
        if (KnowsIncendioOnEntry(map_id)) spells.insert("spellincendio");
    }
    // Lumos is taught on Lev3_Intro (14); a map's own lesson removes it again at load.
    if (map_id >= kLev3IntroMapId && FindCampaignRow(map_id)) spells.insert("spelllumas");
    return spells;
}

bool MapPlugin::ProvesDispatch(std::string_view tag) const {
    const auto folded = Fold(tag);
    if (runtime_proofs.contains(folded) || rooted_runtime_proofs.contains(folded)) return true;
    // A gate on a runtime:<key> needs the runtime_proof won first.
    const auto gate = gates.find(folded);
    return runtime_proof && gate != gates.end() &&
           std::ranges::any_of(gate->second, [](const auto& key) { return key.starts_with("runtime:"); });
}

void PluginRegistry::Register(MapPlugin plugin) { plugins_[plugin.map_id] = std::move(plugin); }
const MapPlugin* PluginRegistry::Find(unsigned map_id) const {
    const auto found = plugins_.find(map_id);
    return found == plugins_.end() ? nullptr : &found->second;
}
std::vector<unsigned> PluginRegistry::Maps() const {
    std::vector<unsigned> ids;
    for (const auto& [id, plugin] : plugins_) ids.push_back(id);
    return ids;
}

bool Session::Load(unsigned map_id, const wand::Hp1ActorVisualCensus& census, std::string* error) {
    *this = Session{};
    map_id_ = map_id;
    census_ = &census;
    if (!graph_.Load(census, UsesRetailDispatcherDelays(map_id))) {
        if (error) *error = "MapEventGraph::Load rejected the census";
        return false;
    }
    ApplyMapTouchPolicy(graph_, ReportCardIsTriggerOnly(map_id));  // as the scene does (map 7)
    scenes_ = LoadCutsceneScripts(census);
    for (std::size_t i = 0; i < scenes_.size(); ++i) scene_by_ref_[scenes_[i].actor_reference] = i;
    for (const auto& actor : census.actors) {
        const auto name = Fold(actor.object_name);
        if (!by_name_.contains(name)) by_name_[name] = actor.actor_reference;
        names_[actor.actor_reference] = name;
        const auto cls = Fold(actor.qualified_class_name);
        if (cls == "harrypotter.harry" && !harry_) harry_ = actor.actor_reference;
        locations_[actor.actor_reference] = {static_cast<float>(actor.location_unreal.x),
            static_cast<float>(actor.location_unreal.y), static_cast<float>(actor.location_unreal.z)};
        if (cls == "engine.playerstart" && harry_position_ == std::array<float, 3>{}) harry_position_ = locations_[actor.actor_reference];
        std::string spell;
        bool vulnerable = false;
        std::uint8_t trigger_type = 0;
        std::string proximity;
        for (const auto& p : actor.serialized_properties) {
            const auto property = Fold(p.name);
            if (property == "spellname" && p.text_value_serialized) spell = Fold(p.text_value);
            // SpellLearnTrigger.Spell (class<BaseSpell>) names the spell the lesson teaches.
            if (property == "spell" && cls == "hpbase.spelllearntrigger" && p.object_reference_serialized &&
                !p.object_path.empty())
                spell = Fold(p.object_path.back());
            if (property == "triggertype" && p.value.size() == 1) trigger_type = p.value[0];
            if (property == "classproximitytype" && p.object_reference_serialized && !p.object_path.empty()) {
                for (const auto& part : p.object_path) proximity += (proximity.empty() ? "" : ".") + part;
                proximity = Fold(proximity);
            }
            if (property == "evulnerabletospell" && p.value.size() == 1 && spell.empty()) {
                spell = std::string(SpellClassForVulnerability(p.value[0]));
                vulnerable = true;
            }
        }
        if (spell.empty() && cls == "hpbase.spelltrigger") spell = "spellflip";
        // TakeSpellEffect calls HandleFlipSpell or HandleIncendioSpell
        // only for the class-default spell.
        if (spell.empty()) if (const auto fallback = ClassDefaultSpell(cls); !fallback.empty()) { spell = fallback; vulnerable = true; }
        if (!spell.empty() && (cls == "hpbase.spelltrigger" || vulnerable || cls == "hpbase.spelllearntrigger"))
            spells_[actor.actor_reference] = spell;
        if (cls == "engine.trigger" && trigger_type == kClassProximity && !proximity.empty())
            proximity_[actor.actor_reference] = proximity;
        if (cls == "engine.trigger" && trigger_type == kShoot) shoot_only_.insert(actor.actor_reference);
    }
    known_ = MapSpells(map_id);
    // Every spell a SpellLearnTrigger on this map teaches stays unknown until
    // that lesson is passed (Flipendo on Lev_Tut1, Alohomora and Wingardium
    // on Lev_Tut3, Incendio on Lev2_Inc_A), on any map.
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hpbase.spelllearntrigger") continue;
        const auto taught = SpellOf(actor.actor_reference);
        if (taught.empty()) warnings_.push_back(Fold(actor.object_name) + " has no Spell class");
        else known_.erase(taught);
    }
    return true;
}

bool Session::SetTickController(std::unique_ptr<TickController> controller, const wand::Hp1ActorVisualCensus& census,
                                std::string* error) {
    if (!controller) return false;
    std::string problem;
    if (!controller->Load(census, &problem)) {
        if (error) *error = "map controller rejected the census: " + problem;
        return false;
    }
    tick_.value = std::move(controller);
    return true;
}

void Session::Absorb(std::vector<std::string>& keys, std::vector<std::string>& notes, std::string* summary) {
    for (auto& key : keys) {
        if (seen_.insert(key).second && summary) *summary += " " + key;
    }
    for (auto& note : notes)
        if (std::ranges::find(assumptions_, note) == assumptions_.end()) assumptions_.push_back(std::move(note));
    keys.clear();
    notes.clear();
}

void Session::AdvanceTick(float seconds, std::string* summary) {
    auto* tick = tick_.get();
    if (!tick) return;
    std::vector<std::string> keys, notes;
    ControllerContext context{graph_, keys, notes};
    tick->Advance(seconds, harry_position_, context);
    Absorb(keys, notes, summary);
}

std::string Session::GateMissing(std::string_view target) const {
    auto name = Fold(target);
    if (name.starts_with('#')) name = NameOf(Resolve(name));
    const auto found = gates_.find(name);
    if (found == gates_.end()) return {};
    // A key "a|b" is met when any alternative has fired.
    for (const auto& key : found->second) {
        bool met = false;
        std::size_t start = 0;
        const auto folded = Fold(key);
        while (!met && start <= folded.size()) {
            const auto bar = folded.find('|', start);
            met = seen_.contains(folded.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
            if (bar == std::string::npos) break;
            start = bar + 1;
        }
        if (!met) return folded;
    }
    return {};
}

std::int32_t Session::Resolve(std::string_view target) const {
    if (target.starts_with('#')) {
        try { return std::stoi(std::string(target.substr(1))); } catch (...) { return 0; }
    }
    const auto found = by_name_.find(Fold(target));
    return found == by_name_.end() ? 0 : found->second;
}
std::string Session::NameOf(std::int32_t reference) const {
    const auto found = names_.find(reference);
    return found == names_.end() ? "#" + std::to_string(reference) : found->second;
}
std::string Session::SpellOf(std::int32_t reference) const {
    const auto found = spells_.find(reference);
    return found == spells_.end() ? std::string{} : found->second;
}
std::string Session::ProximityClassOf(std::int32_t reference) const {
    const auto found = proximity_.find(reference);
    return found == proximity_.end() ? std::string{} : found->second;
}
bool Session::HarryCanTouch(std::int32_t reference) const {
    if (shoot_only_.contains(reference)) return false;
    const auto cls = ProximityClassOf(reference);
    return cls.empty() || HarryIs(cls);
}
std::string Session::CarrierSpell(std::string_view proximity_class) {
    if (proximity_class == "hprops.wingardiumblock") return "spelllev";
    if (proximity_class == "harrypotter.boulder") return "spellflip";
    // (Lev3_Dungeon): Flipendo pushes the GridMover blocks onto the
    // 3blockroom triggers; the only movable baseProps on its Wingardium plates
    // are WingardiumBlocks (Trigger14/16/17, ClassProximityType HPBase.baseProps).
    if (proximity_class == "engine.gridmover" || proximity_class == "engine.gridmover2") return "spellflip";
    if (proximity_class == "hpbase.baseprops") return "spelllev";
    return {};
}

bool Session::RunScene(std::int32_t reference, std::string* summary) {
    const auto found = scene_by_ref_.find(reference);
    if (found == scene_by_ref_.end()) {
        warnings_.push_back("cutscene_start for " + NameOf(reference) + " without a script");
        return false;
    }
    const auto& scene = scenes_[found->second];
    ++cutscenes_run_;
    scene_names_.push_back(scene.object_name);
    scene_order_.push_back(reference);
    seen_.insert("scene:" + scene.object_name);
    if (summary) *summary += " play " + scene.object_name;
    auto* gameplay = gameplay_.get();
    const auto run = RunCutscene(scene, [&](std::string_view tag) {
        fired_tags_.insert(std::string(tag));
        if (auto* director = director_.get()) director->CutsceneTrigger(tag);
        // FireTag lets the MapRuntime hear the line before the graph.
        if (!FireTag(tag, scene.object_name, summary))
            warnings_.push_back("graph unhealthy after " + scene.object_name + " Trigger " + std::string(tag));
        if (auto* tick = tick_.get()) {
            std::vector<std::string> keys, notes;
            ControllerContext context{graph_, keys, notes};
            tick->OnCutsceneTrigger(tag, context);
            Absorb(keys, notes, summary);
        }
        // The map controller hears the line too (Trigger GameReferee / Snitch / Bludger).
        if (tag_runtime_) for (auto& t : tag_runtime_->OnTag(tag)) runtime_broadcasts_.push_back(std::move(t));
    }, [&](std::size_t track, std::string_view op, std::string_view argument) {
        if (!gameplay) return;
        const bool harry_track = track < scene.track_actors.size() && harry_ && scene.track_actors[track] == harry_;
        gameplay->OnCutsceneLine(scene.actor_reference, harry_track, op, argument);
    });
    if (gameplay) gameplay->OnCutsceneFinished(scene.actor_reference);
    if (!run.stuck_waits.empty()) {
        std::string waits;
        for (const auto& w : run.stuck_waits) waits += (waits.empty() ? "" : ", ") + w;
        const auto text = scene.object_name + " stops at WAITFOR " + waits;
        if (std::ranges::find(warnings_, text) == warnings_.end()) warnings_.push_back(text);
    }
    if (!run.change_level.empty() && !exit_.reached) {
        // With a tag runtime, its glue decides whether the line travels.
        const auto stem = tag_runtime_ ? tag_runtime_->OnChangeLevel(run.change_level) : run.change_level;
        if (stem.empty()) {
            const auto text = scene.object_name + " ChangeLevel " + run.change_level + " is ignored by the map runtime";
            if (std::ranges::find(warnings_, text) == warnings_.end()) warnings_.push_back(text);
        } else {
            exit_ = {true, stem, scene.object_name + " ChangeLevel"};
            if (summary) *summary += " -> ChangeLevel " + stem;
        }
    }
    if (!runtime_broadcasts_.empty()) {
        auto tags = std::move(runtime_broadcasts_);
        runtime_broadcasts_.clear();
        Broadcast(tags, summary);
    }
    return true;
}

bool Session::FireTag(std::string_view raw, std::string_view source, std::string* summary) {
    const auto tag = Fold(raw);
    // The runtime hook sees the tag before the graph (map controller OnEvent).
    std::vector<std::string> extra;
    if (runtime_.value) extra = runtime_.value->OnTag(tag);
    seen_.insert("tag:" + tag);
    bool ok = graph_.Dispatch(tag);
    for (const auto& out : extra) {
        const auto folded = Fold(out);
        seen_.insert("tag:" + folded);
        fired_tags_.insert(folded);
        if (summary) *summary += " runtime(" + tag + ")->" + folded;
        ok = graph_.Dispatch(folded) && ok;
    }
    (void)source;
    return ok;
}

bool Session::DispatchRuntime(const std::vector<std::string>& tags, std::string_view from, std::string* summary) {
    bool ok = true;
    for (const auto& tag : tags) {
        const auto folded = Fold(tag);
        seen_.insert("tag:" + folded);
        fired_tags_.insert(folded);
        if (summary) *summary += " runtime(" + std::string(from) + ")->" + folded;
        ok = graph_.Dispatch(folded) && ok;
    }
    return ok;
}

void Session::Broadcast(const std::vector<std::string>& tags, std::string* summary) {
    for (const auto& raw : tags) {
        const auto tag = Fold(raw);
        seen_.insert("tag:" + tag);
        if (summary) *summary += " broadcast " + tag;
        if (!graph_.Dispatch(tag)) warnings_.push_back("graph unhealthy after runtime broadcast " + tag);
    }
}

bool Session::HandleEffects(std::string* summary) {
    bool any = false;
    for (unsigned guard = 0; guard < 256; ++guard) {
        auto effects = graph_.DrainEffects();
        if (effects.empty()) break;
        any = true;
        for (const auto& effect : effects) {
            if (observer_) observer_(effect);
            // The runtime effect reducer sees every graph effect first (map
            // controllers claim actor_trigger / mover_trigger of their actors).
            if (runtime_.value) (void)DispatchRuntime(runtime_.value->OnEffect(effect), NameOf(effect.actor_reference), summary);
            if (auto* gameplay = gameplay_.get()) gameplay->OnEffect(effect);
            if (auto* tick = tick_.get()) {  // the map's runtime module sees every effect first, as in the scene.
                std::vector<std::string> keys, notes;
                ControllerContext context{graph_, keys, notes};
                tick->OnEffect(effect, context);
                Absorb(keys, notes, summary);
            }
            const auto* node = graph_.Find(effect.actor_reference);
            const auto name = NameOf(effect.actor_reference);
            // The map director sees every effect first, as the scene routes it.
            if (auto* director = director_.get(); director && director->Apply(effect)) {
                const auto key = "ctl:" + std::to_string(static_cast<int>(effect.kind)) + ":" + name;
                seen_.insert(key + "#" + std::to_string(++consumed_[key]));
                if (effect.kind == MapEventKind::actor_trigger) seen_.insert("actor:" + name);
                if (effect.kind == MapEventKind::actor_spell) seen_.insert("spellhit:" + name);
                if (summary) *summary += " " + director->name() + "<-" + name;
                continue;
            }
            switch (effect.kind) {
            case MapEventKind::cutscene_start:
                (void)RunScene(effect.actor_reference, summary);
                break;
            case MapEventKind::story_book:  // a held TriggerGotoStoryBook relay
                seen_.insert("storybook:" + effect.asset_path);
                if (summary) *summary += " storybook " + effect.asset_path;
                if (runtime_.value && !exit_.reached)
                    if (const auto stem = runtime_.value->FrontEndExit()) {
                        exit_ = {true, *stem, name + " end game"};
                        if (summary) *summary += " -> " + name + " end game " + *stem;
                    }
                break;
            case MapEventKind::level_travel:
                seen_.insert("travel:" + name);
                if (!exit_.reached) {
                    exit_ = {true, effect.asset_path, name};
                    if (summary) *summary += " -> " + name + " " + effect.asset_path;
                }
                break;
            case MapEventKind::mover_trigger:
                StartMover(effect.actor_reference, summary);
                break;
            case MapEventKind::actor_trigger:
                seen_.insert("actor:" + name);
                if (summary) *summary += " actor " + name;
                if (runtime_.value) {  // event-less receivers the MapRuntime owns
                    for (const auto& out : runtime_.value->OnActorTrigger(effect.actor_reference, name)) {
                        const auto folded = Fold(out);
                        seen_.insert("tag:" + folded);
                        fired_tags_.insert(folded);
                        if (summary) *summary += " runtime(" + name + ")->" + folded;
                        if (!graph_.Dispatch(folded)) warnings_.push_back("graph unhealthy after runtime tag " + folded);
                    }
                }
                if (auto_signal_actors_ && node && !node->signaled && !node->event.empty() &&
                    graph_.Signal(effect.actor_reference))
                    Note("assumed runtime completion of " + name + " (" + node->class_name + ") -> " + node->event);
                break;
            case MapEventKind::actor_spell:
                seen_.insert("spellhit:" + name);
                if (summary) *summary += " hit " + name;
                // A spell hit completes the actor's action (barrel rolls, chest opens,
                // padlock breaks). A lesson completes only through a signal step.
                if (node && !IsLesson(*node) && !node->signaled && !node->event.empty() &&
                    graph_.Signal(effect.actor_reference))
                    Note("spell hit completes " + name + " (" + node->class_name + ") -> " + node->event);
                break;
            case MapEventKind::star_collected: seen_.insert("star:" + name); break;
            case MapEventKind::checkpoint: seen_.insert("checkpoint:" + name); break;
            case MapEventKind::sound:
            case MapEventKind::music: seen_.insert("fx:" + name); break;
            default: break;
            }
            if (auto* runtime = session_runtime_.get()) runtime->OnEffect(*this, effect);
        }
    }
    // Node state changes without an effect (toggled triggers, counters) are progress too.
    for (const auto& node : graph_.nodes())
        seen_.insert("state:" + std::to_string(node.actor_reference) + ":" + NodeState(node));
    return any;
}

void Session::StartMover(std::int32_t reference, std::string* summary) {
    const auto name = NameOf(reference);
    // "mover:x" on the first trigger, "mover:x@2" on the second (a door that closes and reopens).
    if (const auto n = ++mover_triggers_[name]; n == 1) seen_.insert("mover:" + name);
    else seen_.insert("mover:" + name + "@" + std::to_string(n));
    if (summary) *summary += " mover " + name;
    (void)graph_.Signal(reference);  // The mover arrives and fires its Event.
}

bool Session::PumpDirector(std::string* summary) {
    auto* director = director_.get();
    if (!director) return false;
    auto requests = director->Drain();
    bool any = false;
    for (const auto ref : requests.start_movers) { StartMover(ref, summary); any = true; }
    for (const auto ref : requests.signal_actors) {
        const auto name = NameOf(ref);
        if (graph_.Signal(ref)) {
            seen_.insert("signal:" + name);
            Note(director->name() + " completes " + name);
            if (summary) *summary += " " + director->name() + " signal " + name;
        } else {
            warnings_.push_back(director->name() + " asked to signal " + name + ", the graph refused");
        }
        any = true;
    }
    for (auto& note : requests.notes) { seen_.insert("note:" + note); Note(director->name() + ": " + note); any = true; }
    if (!requests.travel_stem.empty()) {
        seen_.insert("travel:" + requests.travel_stem);
        if (!exit_.reached) {
            exit_ = {true, requests.travel_stem, director->name() + " travel"};
            if (summary) *summary += " -> " + director->name() + " travel " + requests.travel_stem;
        }
        any = true;
    }
    if (any) (void)HandleEffects(summary);
    return any;
}

bool Session::AttachDirector(std::unique_ptr<DirectorController> director, const wand::Hp1ActorVisualCensus& census,
                             std::string* error) {
    director_.value.reset();
    if (!director) return true;
    std::string problem;
    if (!director->Load(census, &problem)) {
        if (error) *error = director->name() + " rejected the map: " + problem;
        return false;
    }
    director_.value = std::move(director);
    return true;
}

bool Session::Settle(float seconds, std::string* summary) {
    if (!graph_.healthy()) return false;
    (void)HandleEffects(summary);
    (void)PumpDirector(summary);
    for (float t = 0; t < seconds && !exit_.reached; t += 0.5F) {
        if (runtime_.value) {  // the map runtime's clock
            std::vector<std::string> out;
            runtime_.value->Advance(0.5F, out);
            (void)DispatchRuntime(out, "advance", summary);
        }
        if (!graph_.Advance(0.5F)) return false;
        (void)HandleEffects(summary);
        if (auto* director = director_.get()) director->Advance(0.5F);
        (void)PumpDirector(summary);
        if (tick_.get()) {
            AdvanceTick(0.5F, summary);
            (void)HandleEffects(summary);
        }
    }
    DrainGameplayKeys();
    return graph_.healthy();
}

void Session::DrainGameplayKeys() {
    if (auto* gameplay = gameplay_.get())
        for (auto& key : gameplay->DrainKeys()) seen_.insert(std::move(key));
}

bool Session::ApplyGameplay(const ControllerOutput& output, std::string* summary) {
    for (const auto mover : output.opened) {
        const auto name = NameOf(mover);
        seen_.erase("closed:" + name);
        seen_.insert("mover:" + name);
        if (summary) *summary += " open " + name;
    }
    for (const auto mover : output.closed) {
        // TriggerControl: the door closes again, so gates on it fail from now on.
        const auto name = NameOf(mover);
        seen_.erase("mover:" + name);
        seen_.insert("closed:" + name);
        if (summary) *summary += " close " + name;
    }
    bool ok = true;
    for (const auto& tag : output.dispatch) {
        seen_.insert("tag:" + tag);
        ok &= graph_.Dispatch(tag);
        if (summary) *summary += " dispatch " + tag;
    }
    for (const auto actor : output.signals) {
        ok &= graph_.Signal(actor);
        if (summary) *summary += " signal " + NameOf(actor);
    }
    for (const auto& note : output.notes) Note(note);
    return ok;
}

bool Session::SetSessionRuntime(std::unique_ptr<SessionRuntime> runtime, const wand::Hp1ActorVisualCensus& census,
                                std::string* error) {
    session_runtime_.value.reset();
    if (!runtime) return true;
    std::string problem;
    if (!runtime->Load(census, &problem)) {
        if (error) *error = "map runtime rejected the census" + (problem.empty() ? std::string{} : ": " + problem);
        return false;
    }
    session_runtime_.value = std::move(runtime);
    return true;
}

bool Session::RuntimeDispatch(std::string_view tag) {
    const auto folded = Fold(tag);
    seen_.insert("tag:" + folded);
    return graph_.Dispatch(folded);
}

bool Session::RuntimeTouch(std::int32_t reference) {
    seen_.insert("runtimetouch:" + NameOf(reference));
    return graph_.Touch(reference);
}

void Session::StartLevel() {
    for (const auto& scene : scenes_) if (scene.play_on_load) (void)RunScene(scene.actor_reference, nullptr);
    (void)Settle();
}

bool Session::Apply(const Step& step, std::string* effects, std::string* problem) {
    std::string summary, issue;
    const auto before = progress();
    bool ok = true;
    const auto ref = step.kind == StepKind::dispatch || step.kind == StepKind::learn || step.kind == StepKind::wait ||
        step.kind == StepKind::runtime || step.kind == StepKind::drive ||
        (step.kind == StepKind::collect_star && step.target.empty()) ? 0 : Resolve(step.target);
    const MapEventNode* node = ref ? graph_.Find(ref) : nullptr;
    const bool needs_node = step.kind == StepKind::touch || step.kind == StepKind::spell || step.kind == StepKind::signal ||
        step.kind == StepKind::place || (step.kind == StepKind::collect_star && !step.target.empty());
    // Dispatch steps are gated by their tag: a runtime broadcast needs the runtime started.
    const bool walks = step.kind == StepKind::walk || step.kind == StepKind::watch;
    const bool gated = (needs_node && step.kind != StepKind::signal) || step.kind == StepKind::dispatch ||
        step.kind == StepKind::pickup || walks || step.kind == StepKind::drive;
    // Harry goes to what he touches, casts at, places, collects or walks onto.
    const auto move_harry = [&] {
        if (const auto found = locations_.find(ref); found != locations_.end() && step.kind != StepKind::signal)
            harry_position_ = found->second;
    };
    const bool runtime = runtime_controller_ && runtime_controller_->Handles(step);
    const auto gate = gated || runtime ? GateMissing(step.target) : std::string{};
    // The session runtime sees an ungated step first: it owns the
    // targets the graph cannot see (FireSeedPlants, boulders, FireSeedTriggers).
    const bool claimed = gate.empty() && session_runtime_.get() &&
        session_runtime_.get()->Apply(*this, step, &ok, &summary, &issue);
    // The gameplay controller owns pickups (actor touches) and its plates.
    auto* gameplay = gameplay_.get();
    const bool pickup = step.kind == StepKind::touch && gameplay && ref && (!node || node->kind == MapEventNodeKind::actor);
    const bool owned_plate = step.kind == StepKind::place && gameplay && ref && gameplay->OwnsTrigger(ref);
    // The projectile-impact hook: a map runtime may consume a spell on its own actors.
    bool consumed = false;
    if (!claimed && gate.empty() && step.kind == StepKind::spell && runtime_.value && ref) {
        if (!Knows(step.spell)) {
            issue = step.spell + " is not known on this map yet";
            ok = false;
        } else {
            std::vector<std::string> out;
            std::string text;
            consumed = runtime_.value->OnSpell(ref, step.spell, out, text, issue);
            if (!issue.empty()) ok = false;
            else if (consumed) {
                const auto n = ++runtime_hits_[ref];
                seen_.insert("spellhit:" + NameOf(ref) + (n == 1 ? std::string{} : "@" + std::to_string(n)));
                summary += " runtime hit " + NameOf(ref) + (text.empty() ? "" : " " + text);
                ok = DispatchRuntime(out, NameOf(ref), &summary);
            }
        }
    }
    if (claimed) {
    } else if (!ok || consumed) {
        // Handled (or refused) by the runtime spell hook above.
    } else if (!gate.empty()) {
        issue = step.target + " is behind a gate: needs " + gate;
        ok = false;
    } else if (pickup || owned_plate) {
        // The map controller owns this input; the scene does not touch the graph for it.
        if (owned_plate) {
            const auto cls = ProximityClassOf(ref);
            const auto carrier = CarrierSpell(cls);
            if (!step.spell.empty() && step.spell != carrier) {
                issue = step.target + " waits for " + cls + ", moved with " + (carrier.empty() ? std::string("the runtime") : carrier) +
                    ", not " + step.spell;
                ok = false;
            } else if (!carrier.empty() && !Knows(carrier)) {
                issue = carrier + " is not known on this map yet (" + cls + ")";
                ok = false;
            }
        }
        if (ok) {
            const auto output = pickup ? gameplay->Pickup(ref) : gameplay->Place(ref, step.carrier);
            if (!output.handled) { issue = step.target + (pickup ? " is not a pickup the controller owns" : " is not handled by the controller"); ok = false; }
            else if (!output.problem.empty()) { issue = output.problem; ok = false; }
            else {
                if (owned_plate) summary += " " + ProximityClassOf(ref) + (step.carrier.empty() ? "" : " " + step.carrier) + " on " + NameOf(ref);
                else seen_.insert("pickup:" + NameOf(ref));
                ok = ApplyGameplay(output, &summary);
            }
        }
    } else if (runtime) {
        // The map's shipped runtime controller owns this step (creature, minigame).
        auto outcome = runtime_controller_->Apply(step, known_);
        ok = outcome.ok;
        issue = outcome.problem;
        summary += outcome.effects;
        for (auto& line : outcome.log) runtime_log_.push_back(std::move(line));
        if (ok) {
            for (const auto& key : outcome.keys) { seen_.insert(key); summary += " +" + key; }
            for (const auto& tag : outcome.tags) {
                seen_.insert("tag:" + tag);
                if (!graph_.Dispatch(tag)) { ok = false; issue = "graph unhealthy after runtime tag " + tag; break; }
            }
            // Keep the graph's view of the hit (spellhit:<actor>) where the target is a node.
            if (step.kind == StepKind::spell && node) (void)graph_.Spell(ref);
        }
    } else if (walks && !ref) {
        issue = step.target + " is not placed on this map";
        ok = false;
    } else if (walks && !tick_.get()) {
        issue = std::string(StepName(step.kind)) + " needs a map controller";
        ok = false;
    } else if (walks) {
        move_harry();
        if (step.kind == StepKind::walk && !tick_.get()->OwnsWalkTarget(ref)) {
            issue = step.target + " means nothing to the map controller";
            ok = false;
        } else if (step.kind == StepKind::watch) {
            ok = Settle(std::clamp(step.seconds, 0.5F, 600.0F), &summary);
            if (ok) summary += " watched " + std::to_string(static_cast<int>(step.seconds)) + "s";
        }
    } else if (needs_node && !node) {
        issue = ref ? step.target + " is not an event-graph node" : step.target + " is not placed on this map";
        ok = false;
    } else if ((move_harry(), false)) {  // Harry moves to the target, then the step runs
    } else switch (step.kind) {
    case StepKind::touch:
        if (!node->touch_enabled) { issue = step.target + " is trigger-only (no touch)"; ok = false; break; }
        if (!HarryCanTouch(ref)) {
            issue = step.target + (shoot_only_.contains(ref) ? std::string(" fires only when shot (TT_Shoot)") :
                " fires only for " + ProximityClassOf(ref) + " (TT_ClassProximity); needs a place step");
            ok = false;
            break;
        }
        if (!node->active || node->consumed) { issue = step.target + " is " + NodeState(*node); ok = false; break; }
        ok = graph_.Touch(ref);
        break;
    case StepKind::place: {
        const auto cls = ProximityClassOf(ref);
        if (cls.empty() || HarryIs(cls)) { issue = step.target + " is not a TT_ClassProximity plate for another class"; ok = false; break; }
        const auto carrier = CarrierSpell(cls);
        if (!step.spell.empty() && step.spell != carrier) {
            issue = step.target + " waits for " + cls + (carrier.empty() ? std::string(" (runtime-moved)") : ", moved with " + carrier) +
                ", not " + step.spell;
            ok = false;
            break;
        }
        if (!carrier.empty() && !Knows(carrier)) { issue = carrier + " is not known on this map yet (" + cls + ")"; ok = false; break; }
        if (!node->active || node->consumed) { issue = step.target + " is " + NodeState(*node); ok = false; break; }
        ok = graph_.Touch(ref);  // The carried actor enters the trigger's collision.
        if (ok) {
            summary += " " + cls + " on " + NameOf(ref);
            if (carrier.empty()) Note("runtime moves " + cls + " onto " + NameOf(ref) + (step.why.empty() ? "" : ": " + step.why));
        }
        break;
    }
    case StepKind::spell: {
        if (!IsLesson(*node) && !Knows(step.spell)) { issue = step.spell + " is not known on this map yet"; ok = false; break; }
        const auto wanted = SpellOf(ref);
        if (IsLesson(*node) && wanted != step.spell) {
            issue = step.target + " teaches " + (wanted.empty() ? std::string("no spell") : wanted) + ", not " + step.spell;
            ok = false;
            break;
        }
        if (node->kind == MapEventNodeKind::spell_trigger && !wanted.empty() && wanted != step.spell) {
            issue = step.target + " accepts " + wanted + ", not " + step.spell; ok = false; break;
        }
        // An actor with eVulnerableToSpell (tut3Peeves: Flipendo) only answers to that spell, like a
        // spellTrigger.
        const bool actor_wants_other = node->kind == MapEventNodeKind::actor && !IsLesson(*node) && !wanted.empty() &&
            wanted != step.spell && !AnySpellAffects(node->class_name);
        // A creature or prop with eVulnerableToSpell (instance or
        // class default) reacts only to that spell (a Snail's Event fires from
        // HandleFlipSpell alone); a SpikyBush wilts on any spell.
        if (actor_wants_other) {
            issue = step.target + " (" + node->class_name + ") reacts only to " + wanted + ", not " + step.spell +
                " (accepts " + wanted + ")";
            ok = false;
            break;
        }
        ok = graph_.Spell(ref);
        if (!ok) issue = step.target + " rejects the spell (" + NodeState(*node) + ")";
        break;
    }
    case StepKind::collect_star:
        if (step.target.empty()) {
            unsigned count = 0;
            for (const auto& n : graph_.nodes())
                if (n.kind == MapEventNodeKind::star && n.active && !n.consumed && GateMissing(n.object_name).empty() &&
                    graph_.CollectStar(n.actor_reference)) ++count;
            summary += " stars+" + std::to_string(count);
            ok = count > 0;
            if (!ok) issue = "no collectable star";
        } else {
            ok = graph_.CollectStar(ref);
            if (!ok) issue = step.target + " is not a collectable star";
        }
        break;
    case StepKind::signal:
        // A runtime completes only what the graph started: an actor must have
        // been triggered or hit first (movers are checked by the graph).
        if (node->kind == MapEventNodeKind::actor && !seen_.contains("actor:" + NameOf(ref)) &&
            !seen_.contains("spellhit:" + NameOf(ref))) {
            issue = step.target + " was never triggered or hit, so nothing can complete it";
            ok = false;
            break;
        }
        ok = graph_.Signal(ref);
        if (ok) Note("runtime completes " + step.target + (step.why.empty() ? "" : ": " + step.why));
        else issue = step.target + " cannot be signalled (" + NodeState(*node) + ")";
        // A passed lesson teaches exactly the spell its Spell class names.
        if (ok && IsLesson(*node)) {
            const auto taught = SpellOf(ref);
            if (!taught.empty() && known_.insert(taught).second) {
                seen_.insert("learn:" + taught);
                summary += " learn " + taught;
            }
        }
        break;
    case StepKind::dispatch:
        // A proved tag needs its controller won from the owned census first.
        if (const auto proof = proofs_.find(Fold(step.target)); proof != proofs_.end()) {
            std::string detail;
            if (!census_ || !proof->second || !proof->second(*census_, Fold(step.target), detail)) {
                issue = "runtime proof for " + Fold(step.target) + " failed: " + detail;
                ok = false;
                break;
            }
            Note("runtime proof " + Fold(step.target) + ": " + detail);
        }
        ok = FireTag(step.target, "dispatch", &summary);  // the MapRuntime hears dispatch steps too
        // the TagRuntime hears dispatch steps too (FinaleSceneDispatch).
        if (ok && tag_runtime_) Broadcast(tag_runtime_->OnTag(Fold(step.target)), &summary);
        Note("runtime broadcasts " + Fold(step.target) + (step.why.empty() ? "" : ": " + step.why));
        break;
    case StepKind::learn:
        known_.insert(step.spell);
        seen_.insert("learn:" + step.spell);
        break;
    case StepKind::wait: {
        const float total = std::clamp(step.seconds, 0.0F, 3600.0F);
        if (runtime_.value) {  // the map runtime ticks through the wait
            for (float t = 0; t < total && ok; t += 0.5F) {
                const float dt = std::min(0.5F, total - t);
                std::vector<std::string> out;
                runtime_.value->Advance(dt, out);
                ok = DispatchRuntime(out, "advance", &summary) && graph_.Advance(dt);
                (void)HandleEffects(&summary);
            }
        } else ok = graph_.Advance(total);
        break;
    }
    case StepKind::pickup:
        issue = "no map runtime spawns pickups from " + step.target;
        ok = false;
        break;
    case StepKind::walk:
    case StepKind::watch:
        break;  // handled above.
    case StepKind::drive: {
        if (!runtime_.value) { issue = "no map runtime to drive " + step.target; ok = false; break; }
        std::vector<std::string> out;
        std::string text;
        ok = runtime_.value->Drive(Fold(step.target), out, text, issue);
        seen_.insert("drive:" + Fold(step.target));
        if (ok && !exit_.reached)  // an end game that returned to the front end
            if (const auto stem = runtime_.value->FrontEndExit()) exit_ = {true, *stem, "drive " + Fold(step.target) + " end game"};
        if (!text.empty()) summary += " " + text;
        // The controller's own broadcasts go straight to the graph (the runtime
        // effect pump dispatches ChapterOutput::dispatch into the graph).
        for (const auto& tag : out) {
            const auto folded = Fold(tag);
            seen_.insert("tag:" + folded);
            fired_tags_.insert(folded);
            summary += " ->" + folded;
            if (!graph_.Dispatch(folded)) ok = false;
        }
        if (ok) Note("map runtime drives " + Fold(step.target) + (step.why.empty() ? "" : ": " + step.why) +
                     (text.empty() ? "" : " (" + text + ")"));
        break;
    }
    case StepKind::runtime: {
        if (!tag_runtime_) { issue = "no map runtime for " + step.target; ok = false; break; }
        if (const auto missing = GateMissing(step.target); !missing.empty()) {
            issue = step.target + " is behind a gate: needs " + missing; ok = false; break;
        }
        std::vector<std::string> tags;
        std::string played;
        ok = tag_runtime_->Run(step.target, tags, played, issue);
        summary += played;
        if (ok) {
            seen_.insert("runtime:" + Fold(step.target));
            Note("map runtime played " + step.target + ":" + played + (step.why.empty() ? "" : " (" + step.why + ")"));
            Broadcast(tags, &summary);
        }
        break;
    }
    }
    // The step's trace records what the graph did while settling.
    if (ok) ok = Settle(120.0F, &summary);
    if (ok && progress() == before && step.kind != StepKind::wait) { ok = false; issue = "no effect"; }
    if (effects) *effects = summary;
    if (problem) *problem = issue;
    return ok;
}

std::vector<Blocker> Session::Diagnose() const {
    std::vector<Blocker> blockers;
    if (exit_.reached) return blockers;
    // Who broadcasts a tag: events, dispatcher outputs, StarsTrigger results and cutscene lines.
    const auto senders = [&](const std::string& tag) {
        std::vector<std::string> list;
        for (const auto& n : graph_.nodes()) {
            bool sends = n.event == tag || n.low_stars_event == tag || n.average_stars_event == tag || n.all_stars_event == tag;
            for (const auto& [out, delay] : n.outputs) sends |= out == tag;
            if (sends) list.push_back(Fold(n.object_name) + " [" + KindName(n.kind) + ", " + NodeState(n) +
                (n.touch_enabled ? ",touch" : "") + (n.tag.empty() ? "" : ", tag=" + n.tag) + "]");
        }
        for (const auto& s : scenes_)
            for (const auto& track : s.tracks)
                for (const auto& line : track) {
                    const auto [op, arg] = SplitCommand(line);
                    if (op == "trigger" && Fold(arg) == tag) {
                        list.push_back(s.object_name + " [cutscene line 'Trigger " + arg + "', " +
                            (seen_.contains("scene:" + s.object_name) ? "played" : "not played") + "]");
                        goto next_scene;
                    }
                }
        next_scene:;
        return list;
    };
    const auto describe = [&](const MapEventNode* node, std::string name, Blocker& b) {
        if (!node) { b.reason = "not an event node"; return; }
        if (!node->active) b.reason = "inactive (bCanPlay/bInitiallyActive false) and nothing enables it";
        else if (node->consumed) b.reason = "already used without reaching the exit";
        else if (node->touch_enabled) b.reason = "touchable, but the route never entered it";
        else b.reason = "trigger-only; tag '" + node->tag + "' was never broadcast";
        for (const auto& s : senders(node->tag)) b.chain.push_back(s);
        if (b.chain.empty() && !node->touch_enabled) b.chain.push_back("nothing in the graph or cutscenes sends '" + node->tag + "'");
        (void)name;
    };
    for (const auto& s : scenes_) {
        bool exit_line = false;
        for (const auto& track : s.tracks) for (const auto& line : track) exit_line |= SplitCommand(line).first == "changelevel";
        if (!exit_line) continue;
        Blocker b;
        b.exit = s.object_name + " (ChangeLevel)";
        const auto* node = graph_.Find(s.actor_reference);
        if (node && node->consumed && seen_.contains("scene:" + s.object_name))
            b.reason = "played, but its ChangeLevel line is behind a WAITFOR that never arrives";
        else describe(node, s.object_name, b);
        blockers.push_back(std::move(b));
    }
    for (const auto& n : graph_.nodes()) {
        if (n.kind != MapEventNodeKind::change_level) continue;
        Blocker b;
        b.exit = Fold(n.object_name) + " (TriggerChangeLevel " + n.asset_path + ")";
        describe(&n, n.object_name, b);
        blockers.push_back(std::move(b));
    }
    if (blockers.empty()) blockers.push_back({"(none)", "the map has no ChangeLevel cutscene line or TriggerChangeLevel", {}});
    return blockers;
}

namespace {
SimResult Begin(unsigned map_id, const wand::Hp1ActorVisualCensus& census, Session& session, const RunOptions& options,
                bool auto_signal, const MapPlugin* plugin = nullptr, bool start_level = true) {  // start_level
    SimResult result;
    result.map_id = map_id;
    if (const auto* row = FindQuestMap(map_id)) {
        result.map_stem = QuestLevelStem(row->package_path);
        result.expected_next = std::string(row->next_stem);
    }
    std::string error;
    result.loaded = session.Load(map_id, census, &error);
    if (result.loaded && plugin && plugin->story_book_interludes) session.EnableStoryBookInterludes();
    if (result.loaded && plugin && plugin->session_runtime)
        result.loaded = session.SetSessionRuntime(plugin->session_runtime(), census, &error);
    result.error = error;
    if (!result.loaded) return result;
    session.SetAutoSignalActors(auto_signal);
    if (plugin) {  // rooted proofs bound to the owned install
        session.SetGates(plugin->gates);
        auto proofs = plugin->runtime_proofs;
        for (const auto& [tag, rooted] : plugin->rooted_runtime_proofs)
            proofs[tag] = [rooted, root = options.game_root](const wand::Hp1ActorVisualCensus& c, std::string_view t, std::string& detail) {
                return rooted && rooted(c, root, t, detail);
            };
        session.SetRuntimeProofs(std::move(proofs));
    }
    if (plugin && plugin->runtime_controller) {
        auto controller = plugin->runtime_controller();
        std::string why;
        if (!controller || !controller->Load(census, &why)) {
            result.loaded = false;
            result.error = "runtime controller failed to load: " + why;
            return result;
        }
        session.SetRuntimeController(std::move(controller));
    }
    if (plugin && plugin->tag_runtime) {
        std::string runtime_error;
        auto runtime = plugin->tag_runtime(census, options.game_root, &runtime_error);
        if (!runtime) {
            result.loaded = false;
            result.error = "map runtime: " + runtime_error;
            return result;
        }
        session.SetTagRuntime(std::move(runtime));
    }
    if (plugin && plugin->gameplay) {
        auto controller = plugin->gameplay();
        std::string controller_error;
        if (!controller || !controller->Load(census, &controller_error)) {
            result.loaded = false;
            result.error = "map controller rejected the census: " + controller_error;
            return result;
        }
        session.SetGameplay(std::move(controller));
    }
    if (plugin && plugin->runtime) {
        std::string runtime_error;
        auto runtime = plugin->runtime(census, &runtime_error);
        if (!runtime) {
            result.loaded = false;
            result.error = "map runtime failed to load: " + runtime_error;
            return result;
        }
        session.SetRuntime(std::move(runtime));
    }
    if (plugin && plugin->tick && !session.SetTickController(plugin->tick(), census, &error)) {
        result.loaded = false;
        result.error = error;
        return result;
    }
    if (plugin && plugin->director && !session.AttachDirector(plugin->director(), census, &error)) {
        result.loaded = false;
        result.error = error;
        return result;
    }
    if (plugin && plugin->runtime_proof) {
        const auto proof = plugin->runtime_proof(census);
        result.runtime_proof_ran = true;
        result.runtime_proof_passed = proof.passed;
        result.runtime_log = proof.log;
        if (proof.passed) for (const auto& key : proof.keys) session.Grant(key);
        else result.runtime_log.push_back("FAILED: " + proof.error);
    }
    if (CarriesStarsIn(map_id)) { session.SetCarriedStars(options.carried_stars); result.carried_stars = options.carried_stars; }
    if (start_level) session.StartLevel();
    return result;
}
void Finish(SimResult& result, const Session& session) {
    result.exit = session.exit();
    result.assumptions = session.assumptions();
    for (const auto& line : session.runtime_log()) result.runtime_log.push_back(line);
    result.scene_order = session.scene_order();
    if (const auto* director = session.director()) result.controller_state = director->Describe();
    for (const auto& w : session.warnings()) result.warnings.push_back(w);
    result.stars = session.graph().star_count();
    result.cutscenes_run = session.cutscenes_run();
    result.nodes = static_cast<std::uint32_t>(session.graph().nodes().size());
    result.cutscenes = static_cast<std::uint32_t>(session.cutscenes().size());
    if (!result.exit.reached) result.blockers = session.Diagnose();
    else if (!result.expected_next.empty() && result.exit.stem != result.expected_next)
        result.warnings.push_back("exit leads to " + result.exit.stem + ", campaign table expects " + result.expected_next);
    if (result.runtime_proof_ran && !result.runtime_proof_passed) {
        const auto why = result.runtime_log.empty() ? std::string("runtime proof failed") : result.runtime_log.back();
        result.warnings.push_back("runtime controller not won: " + why);
        result.blockers.push_back({"(runtime controller)", why, {}});
    }
    bool controller_travel = true;
    if (const auto* gameplay = session.gameplay()) {
        for (const auto& line : gameplay->Summary()) result.assumptions.push_back("controller: " + line);
        for (const auto& problem : gameplay->Problems()) {
            result.warnings.push_back("map controller: " + problem);
            controller_travel = false;
        }
        // The scene travels on the controller's request (RequestLevelTravel), so it must agree with the exit.
        if (result.exit.reached) {
            const auto travel = gameplay->Travel();
            const bool agrees = travel && *travel == result.exit.stem;
            controller_travel = controller_travel && agrees;
            if (!agrees)
                result.warnings.push_back("map controller travel " + (travel ? *travel : std::string("(none)")) +
                                          " does not match the exit " + result.exit.stem);
        }
    }
    result.passed = result.loaded && result.exit.reached && controller_travel && (!result.runtime_proof_ran || result.runtime_proof_passed) &&
        (result.expected_next.empty() || result.exit.stem == result.expected_next);
}
std::string StepText(const Step& step) {
    std::string text = StepName(step.kind);
    if (!step.target.empty()) text += " " + step.target;
    if (!step.spell.empty()) text += " " + step.spell;
    if (step.kind == StepKind::wait || step.kind == StepKind::watch) { char b[32]; std::snprintf(b, sizeof b, " %.1fs", step.seconds); text += b; }
    return text;
}
// Runs a route quietly; true when it reaches the expected exit.
bool RouteReaches(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const MapPlugin& plugin,
                  const std::vector<Step>& route, const RunOptions& options, const std::string& expected) {
    Session session;
    auto r = Begin(map_id, census, session, options, plugin.auto_signal_actors, &plugin);
    if (!r.loaded) return false;
    for (const auto& step : route) { (void)session.Apply(step); if (session.exit().reached) break; }
    return session.exit().reached && (expected.empty() || session.exit().stem == expected);
}
}  // namespace

SimResult PrepareSession(unsigned map_id, const wand::Hp1ActorVisualCensus& census, Session& session,
                         const MapPlugin& plugin, const RunOptions& options, bool start_level) {
    auto result = Begin(map_id, census, session, options, plugin.auto_signal_actors, &plugin, start_level);
    result.plugin = plugin.name;
    result.mode = "route";
    return result;
}
void FinishSession(SimResult& result, const Session& session) { Finish(result, session); }

namespace {
constexpr const char* kSimWorldMagic = "SIM_WORLD";
constexpr const char* kSimStateMagic = "SIM_STATE";
template <class Set> void PutSet(std::ostream& out, const Set& items) {
    out << ' ' << items.size();
    for (const auto& item : items) out << ' ' << std::quoted(item);
}
template <class Map> void PutCounts(std::ostream& out, const Map& items) {
    out << ' ' << items.size();
    for (const auto& [key, count] : items) out << ' ' << std::quoted(key) << ' ' << count;
}
bool GetSet(std::istream& in, std::set<std::string>& items) {
    std::size_t count = 0;
    if (!(in >> count) || count > 1000000) return false;
    items.clear();
    for (std::size_t i = 0; i < count; ++i) {
        std::string item;
        if (!(in >> std::quoted(item))) return false;
        items.insert(std::move(item));
    }
    return true;
}
bool GetCounts(std::istream& in, std::map<std::string, unsigned>& items) {
    std::size_t count = 0;
    if (!(in >> count) || count > 1000000) return false;
    items.clear();
    for (std::size_t i = 0; i < count; ++i) {
        std::string key;
        unsigned n = 0;
        if (!(in >> std::quoted(key) >> n)) return false;
        items[std::move(key)] = n;
    }
    return true;
}
}  // namespace

std::size_t Session::checkpoint_keys() const {
    return static_cast<std::size_t>(std::ranges::count_if(seen_, [](const std::string& key) { return key.starts_with("checkpoint:"); }));
}

std::optional<Session::Checkpoint> Session::SaveCheckpoint(std::string* error) const {
    const auto fail = [&](std::string why) -> std::optional<Checkpoint> {
        if (error) *error = std::move(why);
        return std::nullopt;
    };
    if (!graph_.healthy()) return fail("the event graph is unhealthy");
    if (!runtime_broadcasts_.empty()) return fail("runtime broadcasts are queued (a cutscene is running)");
    Checkpoint out;
    out.graph_state = graph_.Serialize();
    if (out.graph_state.empty()) return fail("MapEventGraph::Serialize returned no bank");
    out.stars = graph_.star_count();
    // One quoted bank per attached hook, in a fixed order; RestoreCheckpoint
    // expects the same hooks (PrepareSession attaches them from the plug-in).
    std::ostringstream world;
    world.imbue(std::locale::classic());
    world << kSimWorldMagic << " 1";
    std::string why;
    const auto bank = [&](char tag, const char* what, const auto* hook) {
        if (!hook) return true;
        const auto state = hook->SaveState();
        if (!state) { why = std::string(what) + " has no checkpoint bank (SaveState)"; return false; }
        world << ' ' << tag << ' ' << std::quoted(*state);
        return true;
    };
    if (!bank('C', "the runtime controller", runtime_controller_.get()) || !bank('S', "the session runtime", session_runtime_.get()) ||
        !bank('T', "the tag runtime", tag_runtime_.get()) || !bank('D', "the director", director_.get()) ||
        !bank('G', "the gameplay controller", gameplay_.get()) || !bank('K', "the tick controller", tick_.get()) ||
        !bank('R', "the map runtime", runtime_.value.get()))
        return fail(why);
    out.world_state = world.str();
    std::ostringstream sim;
    sim.imbue(std::locale::classic());
    sim << std::setprecision(9) << kSimStateMagic << " 1";
    PutSet(sim, seen_);
    PutSet(sim, known_);
    PutSet(sim, fired_tags_);
    PutCounts(sim, mover_triggers_);
    PutCounts(sim, consumed_);
    sim << ' ' << runtime_hits_.size();
    for (const auto& [ref, hits] : runtime_hits_) sim << ' ' << ref << ' ' << hits;
    for (const float v : harry_position_) sim << ' ' << v;
    sim << ' ' << cutscenes_run_;
    out.sim_state = sim.str();
    return out;
}

bool Session::RestoreCheckpoint(const Checkpoint& checkpoint, std::string* error) {
    const auto fail = [&](std::string why) {
        if (error) *error = std::move(why);
        return false;
    };
    if (exit_.reached || cutscenes_run_ != 0) return fail("restore needs a session prepared without StartLevel");
    auto graph = graph_;
    if (!graph.Restore(checkpoint.graph_state)) return fail("MapEventGraph::Restore rejected the graph bank");
    if (graph.star_count() != checkpoint.stars) return fail("the restored graph counts other stars");
    std::istringstream world(checkpoint.world_state);
    world.imbue(std::locale::classic());
    std::string magic;
    unsigned version = 0;
    if (!(world >> magic >> version) || magic != kSimWorldMagic || version != 1) return fail("not a SIM_WORLD 1 bank");
    std::string why;
    const auto restore = [&](char tag, const char* what, auto* hook) {
        if (!hook) return true;
        char got = 0;
        std::string state;
        if (!(world >> got >> std::quoted(state)) || got != tag) { why = std::string("the bank has no state for ") + what; return false; }
        if (!hook->RestoreState(state)) { why = std::string(what) + " rejected its checkpoint bank"; return false; }
        return true;
    };
    if (!restore('C', "the runtime controller", runtime_controller_.get()) || !restore('S', "the session runtime", session_runtime_.get()) ||
        !restore('T', "the tag runtime", tag_runtime_.get()) || !restore('D', "the director", director_.get()) ||
        !restore('G', "the gameplay controller", gameplay_.get()) || !restore('K', "the tick controller", tick_.get()) ||
        !restore('R', "the map runtime", runtime_.value.get()))
        return fail(why);
    world >> std::ws;
    if (!world.eof()) return fail("the SIM_WORLD bank has trailing data (another hook set)");
    std::istringstream sim(checkpoint.sim_state);
    sim.imbue(std::locale::classic());
    std::set<std::string> seen, known, fired;
    std::map<std::string, unsigned> movers, consumed;
    std::map<std::int32_t, unsigned> hits;
    std::array<float, 3> harry{};
    std::size_t count = 0;
    unsigned scenes = 0;
    bool ok = (sim >> magic >> version) && magic == kSimStateMagic && version == 1 && GetSet(sim, seen) && GetSet(sim, known) &&
        GetSet(sim, fired) && GetCounts(sim, movers) && GetCounts(sim, consumed) && (sim >> count) && count < 100000;
    for (std::size_t i = 0; ok && i < count; ++i) {
        std::int32_t ref = 0;
        unsigned n = 0;
        ok = bool(sim >> ref >> n);
        hits[ref] = n;
    }
    for (auto& v : harry) ok = ok && bool(sim >> v);
    ok = ok && bool(sim >> scenes);
    if (!ok) return fail("the SIM_STATE bank does not parse");
    graph_ = std::move(graph);
    graph_.SetCarriedStars(carried_stars_);  // ProgressSave::carried_stars feeds the StarsTriggers again
    seen_ = std::move(seen);
    known_ = std::move(known);
    fired_tags_ = std::move(fired);
    mover_triggers_ = std::move(movers);
    consumed_ = std::move(consumed);
    runtime_hits_ = std::move(hits);
    harry_position_ = harry;
    cutscenes_run_ = scenes;
    return true;
}


SimResult RunRoute(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const MapPlugin& plugin,
                   const RunOptions& options) {
    Session session;
    auto result = Begin(map_id, census, session, options, plugin.auto_signal_actors, &plugin);
    result.plugin = plugin.name;
    result.mode = "route";
    if (!result.loaded) return result;
    for (const auto& note : plugin.notes) result.assumptions.push_back(note);
    std::size_t used = 0;
    for (const auto& step : plugin.route) {
        ++used;
        TraceEntry entry{step, false, {}};
        std::string problem;
        entry.accepted = session.Apply(step, &entry.effects, &problem);
        if (!entry.accepted) result.warnings.push_back("step " + std::to_string(used) + " (" + StepText(step) + ") rejected: " + problem);
        if (entry.step.target.starts_with('#')) entry.step.target = session.NameOf(session.Resolve(entry.step.target)) + entry.step.target;
        result.trace.push_back(std::move(entry));
        if (session.exit().reached) break;
    }
    auto notes = result.assumptions;
    Finish(result, session);
    result.assumptions.insert(result.assumptions.begin(), notes.begin(), notes.end());
    if (session.exit().reached && used < plugin.route.size())
        result.warnings.push_back("exit reached after step " + std::to_string(used) + " of " + std::to_string(plugin.route.size()));
    result.scenes_played = session.scene_names();
    if (result.passed && plugin.controller_check) {
        auto check = plugin.controller_check(census, result);
        result.controller_checked = true;
        result.controller_ok = check.ok;
        result.controller_log = std::move(check.log);
        result.controller_problems = std::move(check.problems);
        if (!result.controller_ok) {
            result.passed = false;
            result.warnings.push_back("the map controller does not reach the exit on this route");
        }
    }
    if (result.passed && options.necessity) {
        for (std::size_t i = 0; i < used; ++i) {
            auto reduced = plugin.route;
            reduced.resize(used);
            reduced.erase(reduced.begin() + static_cast<std::ptrdiff_t>(i));
            const auto text = std::to_string(i + 1) + ". " + StepText(plugin.route[i]);
            if (RouteReaches(map_id, census, plugin, reduced, options, result.expected_next)) result.optional_steps.push_back(text);
            else result.required_steps.push_back(text);
        }
    }
    return result;
}

SimResult Explore(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const RunOptions& options,
                  const MapPlugin* gates) {
    Session session;
    auto result = Begin(map_id, census, session, options, true, gates);
    result.plugin = "explorer";
    result.mode = "explore";
    if (!result.loaded) return result;
    const auto attempt = [&](const Step& step) {
        if (session.exit().reached) return;
        TraceEntry entry{step, false, {}};
        entry.accepted = session.Apply(step, &entry.effects);
        if (entry.accepted) {
            result.trace.push_back(std::move(entry));  // A lesson's signal teaches its own Spell (Session::Apply).
        }
    };
    for (unsigned round = 0; round < options.explore_rounds && !session.exit().reached; ++round) {
        const auto before = session.progress();
        attempt({StepKind::collect_star, {}, {}, 0, "collect every reachable star"});
        std::vector<std::int32_t> spells, touches, stars_triggers, lessons, plates;
        for (const auto& n : session.graph().nodes()) {
            if (n.consumed || !n.active) continue;
            if (IsLesson(n)) lessons.push_back(n.actor_reference);
            else if (n.kind == MapEventNodeKind::spell_trigger || (n.kind == MapEventNodeKind::actor && !session.SpellOf(n.actor_reference).empty()) ||
                (n.kind == MapEventNodeKind::actor && (n.class_name == "tut1.flipbarrel" || n.class_name == "tut1.tut1gnome" ||
                    n.class_name.starts_with("hprops.flipendovase") || n.class_name.ends_with("chest") || n.class_name == "hprops.padlock")) ||
                (n.kind == MapEventNodeKind::mover && (n.class_name == "engine.gridmover" || n.class_name == "engine.gridmover2")))
                spells.push_back(n.actor_reference);
            // Plates another class fires (WingardiumBlock, boulder, NPC) are not walked onto.
            if (n.touch_enabled && !session.HarryCanTouch(n.actor_reference)) {
                if (!session.ProximityClassOf(n.actor_reference).empty()) plates.push_back(n.actor_reference);
            } else if (n.touch_enabled) {
                (n.kind == MapEventNodeKind::stars_trigger ? stars_triggers : touches).push_back(n.actor_reference);
            }
        }
        for (const auto ref : lessons) {
            const auto name = "#" + std::to_string(ref);
            attempt({StepKind::spell, name, session.SpellOf(ref), 0, "lesson cast"});
            attempt({StepKind::signal, name, {}, 0, "lesson passed"});
        }
        for (const auto ref : spells) {
            auto spell = session.SpellOf(ref);
            if (spell.empty()) spell = "spellflip";
            if (session.Knows(spell)) attempt({StepKind::spell, "#" + std::to_string(ref), spell, 0, "cast"});
        }
        for (const auto ref : touches) attempt({StepKind::touch, "#" + std::to_string(ref), {}, 0, "walk in"});
        // A gameplay controller owns pickups (actor nodes Harry collects by touch).
        if (session.gameplay())
            for (const auto& n : session.graph().nodes())
                if (n.kind == MapEventNodeKind::actor && !session.Seen("pickup:" + session.NameOf(n.actor_reference)))
                    attempt({StepKind::touch, "#" + std::to_string(n.actor_reference), {}, 0, "pick up"});
        for (const auto ref : plates)
            attempt({StepKind::place, "#" + std::to_string(ref), {}, 0, "bring " + session.ProximityClassOf(ref) + " onto the plate"});
        for (const auto ref : stars_triggers) attempt({StepKind::touch, "#" + std::to_string(ref), {}, 0, "stars check"});
        if (session.progress() == before && gates) {
            for (const auto& tag : gates->runtime_events)
                if (!session.Seen("tag:" + tag)) {
                    attempt({StepKind::dispatch, tag, {}, 0, "runtime system broadcast (plug-in)"});
                    if (session.progress() != before) break;
                }
        }
        if (session.progress() == before) break;
    }
    // Name the targets for the report.
    for (auto& entry : result.trace)
        if (entry.step.target.starts_with('#')) entry.step.target = session.NameOf(session.Resolve(entry.step.target));
    Finish(result, session);
    result.assumptions.insert(result.assumptions.begin(), "explorer: every actor trigger and spell hit is completed by its runtime system");
    return result;
}

std::vector<Step> MinimizeRoute(unsigned map_id, const wand::Hp1ActorVisualCensus& census, std::vector<Step> route,
                                const MapPlugin& plugin, const RunOptions& options) {
    const auto* row = FindQuestMap(map_id);
    const std::string expected = row ? std::string(row->next_stem) : std::string{};
    if (!RouteReaches(map_id, census, plugin, route, options, expected)) return route;
    for (std::size_t i = route.size(); i-- > 0;) {
        auto reduced = route;
        reduced.erase(reduced.begin() + static_cast<std::ptrdiff_t>(i));
        if (RouteReaches(map_id, census, plugin, reduced, options, expected)) route = std::move(reduced);
    }
    return route;
}

SimResult RunMap(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const PluginRegistry& plugins,
                 const RunOptions& options) {
    const auto* plugin = plugins.Find(map_id);
    if (plugin && !plugin->route.empty()) return RunRoute(map_id, census, *plugin, options);
    auto result = Explore(map_id, census, options, plugin);
    if (plugin) { result.plugin = plugin->name + " (explorer)"; for (const auto& n : plugin->notes) result.assumptions.push_back(n); }
    return result;
}

std::string FormatReport(const std::vector<SimResult>& results, std::string_view header) {
    std::ostringstream out;
    out << header;
    out << "| Map | Stem | Mode | Exit reached | Exit source | Next (table) | Steps | Stars | Cutscenes run | Result |\n";
    out << "|---|---|---|---|---|---|---|---|---|---|\n";
    for (const auto& r : results) {
        out << "| " << r.map_id << " | " << r.map_stem << " | " << r.mode << " | "
            << (r.exit.reached ? r.exit.stem : std::string("no")) << " | " << (r.exit.reached ? r.exit.source : "-") << " | "
            << r.expected_next << " | " << r.trace.size() << " | " << r.stars
            << (r.carried_stars ? " (+" + std::to_string(r.carried_stars) + " carried)" : "") << " | "
            << r.cutscenes_run << "/" << r.cutscenes << " | " << (r.passed ? "**PASS**" : "**BLOCKED**") << " |\n";
    }
    for (const auto& r : results) {
        out << "\n## Map " << r.map_id << " " << r.map_stem << " (" << r.plugin << ")\n\n";
        if (!r.loaded) { out << "Load failed: " << r.error << "\n"; continue; }
        out << "- Graph nodes " << r.nodes << ", cutscenes " << r.cutscenes << ", played " << r.cutscenes_run << ".\n";
        out << "- Exit: " << (r.exit.reached ? r.exit.source + " -> " + r.exit.stem : std::string("NOT REACHED")) << "\n";
        out << "\nCritical path:\n\n";
        unsigned i = 0;
        for (const auto& t : r.trace) {
            out << ++i << ". `" << StepText(t.step) << "`" << (t.accepted ? "" : " (REJECTED)");
            if (!t.step.why.empty()) out << " - " << t.step.why;
            if (!t.effects.empty()) out << " ->" << t.effects;
            out << "\n";
        }
        if (!r.required_steps.empty() || !r.optional_steps.empty()) {
            out << "\nNecessity (route re-run without each step): " << r.required_steps.size() << " graph-required, "
                << r.optional_steps.size() << " not required by the event graph (spatial, presentation or alternative paths).\n";
            if (!r.optional_steps.empty()) {
                out << "Not graph-required:";
                for (const auto& s : r.optional_steps) out << " `" << s << "`";
                out << "\n";
            }
        }
        if (r.controller_checked) {
            out << "\nMap controller replay: " << (r.controller_ok ? "reaches the exit" : "**BLOCKED**") << "\n";
            for (const auto& line : r.controller_log) out << "- " << line << "\n";
            for (const auto& line : r.controller_problems) out << "- PROBLEM: " << line << "\n";
        }
        if (r.runtime_proof_ran) {
            out << "\nRuntime controller proof: " << (r.runtime_proof_passed ? "WON" : "NOT WON") << "\n";
            for (const auto& line : r.runtime_log) out << "- " << line << "\n";
        } else if (!r.runtime_log.empty()) {
            out << "\nRuntime controller proofs:\n";
            for (const auto& line : r.runtime_log) out << "- " << line << "\n";
        }
        if (!r.assumptions.empty()) {
            out << "\nAssumptions:\n";
            std::set<std::string> printed;
            for (const auto& a : r.assumptions) if (printed.insert(a).second) out << "- " << a << "\n";
        }
        if (!r.warnings.empty()) {
            out << "\nWarnings:\n";
            for (const auto& w : r.warnings) out << "- " << w << "\n";
        }
        if (!r.blockers.empty()) {
            out << "\nBlockers:\n";
            for (const auto& b : r.blockers) {
                out << "- " << b.exit << ": " << b.reason << "\n";
                for (const auto& c : b.chain) out << "  - sent by " << c << "\n";
            }
        }
    }
    return out.str();
}

std::string DescribeGraph(const Session& session) {
    std::ostringstream out;
    for (const auto& n : session.graph().nodes()) {
        out << n.actor_reference << ' ' << KindName(n.kind) << ' ' << n.object_name << " cls=" << n.class_name
            << " tag=" << n.tag << " event=" << n.event << " state=" << n.state << " [" << NodeState(n)
            << (n.touch_enabled ? ",touch" : "") << (n.trigger_enabled ? ",trig" : "") << (n.once ? ",once" : "") << "]";
        if (!session.SpellOf(n.actor_reference).empty()) out << " spell=" << session.SpellOf(n.actor_reference);
        if (!n.asset_path.empty() && n.kind == MapEventNodeKind::change_level) out << " map=" << n.asset_path;
        for (const auto& [tag, delay] : n.outputs) out << " ->" << tag << '@' << delay;
        if (n.kind == MapEventNodeKind::stars_trigger)
            out << " low=" << n.low_stars_event << " avg(" << n.average_stars << ")=" << n.average_stars_event
                << " all(" << n.all_stars << ")=" << n.all_stars_event;
        out << '\n';
    }
    for (const auto& s : session.cutscenes()) {
        out << "SCENE " << s.object_name << " #" << s.actor_reference << " tag=" << s.tag << (s.play_on_load ? " LOAD" : "") << '\n';
        for (std::size_t t = 0; t < s.tracks.size(); ++t) {
            out << "  [" << t << "]";
            for (const auto& line : s.tracks[t]) out << " | " << line;
            out << '\n';
        }
    }
    return out.str();
}

}  // namespace hpvr::quest::playthrough
