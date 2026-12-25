// Checkpoint coverage driver (quest_playthrough_saves.h).
#include "hpvr/quest_playthrough_saves.h"

#include "hpvr/quest_flykeys.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <optional>
#include <sstream>
#include <utility>

namespace hpvr::quest::playthrough::saves {
namespace {
std::string Fold(std::string_view text) {
    std::string result(text);
    for (auto& c : result) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return result;
}
constexpr double kNearBook = 1500.0;  // uu: a book this close to a route target is on Harry's way
const char* PolicyName(CheckpointPolicy policy) { return policy == CheckpointPolicy::map_start ? "map_start" : "authored"; }

struct Capture {
    std::size_t after{};
    std::string source;
    std::optional<Session::Checkpoint> bank;
    std::string error;
};

// The progress the scene writes at a checkpoint of this map.
ProgressSave CheckpointProgress(const SaveRunOptions& options, unsigned map_id, const Session::Checkpoint* bank) {
    auto p = options.arrival;
    p.map_id = map_id;
    p.phase = 2;
    p.page = 14;
    p.quest_stage = 0;
    p.health = 100;
    p.carried_stars = CarriesStarsIn(map_id) ? options.run.carried_stars : 0U;
    p.challenge_stars = bank ? bank->stars : 0U;
    p.graph_state = bank ? bank->graph_state : std::string{};
    p.world_state = bank ? bank->world_state : std::string{};
    p.collected_beans.clear();
    p.activated_events.clear();
    p.charms_state.clear();
    return p;
}
}  // namespace

CheckpointPolicy PolicyFor(unsigned map_id) {
    // QuestScene::SaveCheckpoint: the RemChase and FlyKeys runtimes keep a
    // map-start snapshot and a Quidditch save resumes at the match start.
    return IsRemembrallChase(map_id) || map_id == flykeys::kFlyKeysMapId || HasQuidditchMatch(map_id) ? CheckpointPolicy::map_start
                                                                                                      : CheckpointPolicy::authored;
}

SaveRunResult RunRouteWithCheckpoints(unsigned map_id, const wand::Hp1ActorVisualCensus& census, const MapPlugin& plugin,
                                      const SaveRunOptions& options) {
    SaveRunResult out;
    out.map_id = map_id;
    out.policy = PolicyFor(map_id);
    Session reference;
    out.reference = PrepareSession(map_id, census, reference, plugin, options.run, true);
    if (!out.reference.loaded) { out.error = "reference session: " + out.reference.error; return out; }
    // Save books (HarryPotter.SavePoint) the route does not name but the plug-in
    // places behind a spatial gate: Harry passes them, so he touches each once
    // its gate opens, like a player would.
    std::vector<std::string> books;
    if (options.add_gated_books) {
        std::set<std::string> named;
        for (const auto& step : plugin.route) named.insert(Fold(step.target));
        for (const auto& actor : census.actors) {
            const auto name = Fold(actor.object_name);
            if (Fold(actor.qualified_class_name) != "harrypotter.savepoint" || named.contains(name) || !plugin.gates.contains(name)) continue;
            if (reference.graph().Find(actor.actor_reference) && std::ranges::find(books, name) == books.end()) books.push_back(name);
        }
    }
    // Save books with no gate: touched right after the route step whose target
    // stands nearest to the book (within kNearBook), as Harry walks past it.
    std::map<std::size_t, std::vector<std::string>> nearby;
    if (options.add_nearby_books) {
        std::map<std::string, std::array<double, 3>> where;
        std::map<std::int32_t, std::string> names;
        for (const auto& a : census.actors) {
            const auto name = Fold(a.object_name);
            names[a.actor_reference] = name;
            if (a.location_serialized && !where.contains(name)) where[name] = {a.location_unreal.x, a.location_unreal.y, a.location_unreal.z};
        }
        std::set<std::string> named;
        for (const auto& step : plugin.route) named.insert(Fold(step.target));
        for (const auto& actor : census.actors) {
            const auto book = Fold(actor.object_name);
            if (Fold(actor.qualified_class_name) != "harrypotter.savepoint" || named.contains(book) || plugin.gates.contains(book) ||
                std::ranges::find(books, book) != books.end() || !actor.location_serialized || !reference.graph().Find(actor.actor_reference))
                continue;
            double best = kNearBook;
            std::optional<std::size_t> at;
            for (std::size_t i = 0; i < plugin.route.size(); ++i) {
                auto target = Fold(plugin.route[i].target);
                if (target.starts_with('#')) {
                    try { target = names[std::stoi(target.substr(1))]; } catch (...) { continue; }
                }
                const auto found = where.find(target);
                if (found == where.end()) continue;
                const auto& p = found->second;
                const double dx = p[0] - actor.location_unreal.x, dy = p[1] - actor.location_unreal.y, dz = p[2] - actor.location_unreal.z;
                const double d = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (d < best) { best = d; at = i; }
            }
            if (at) nearby[*at].push_back(book);
            else out.books_off_route.push_back(book);
        }
    }
    std::vector<Capture> captures;
    std::vector<bool> accepted;
    const auto capture = [&](std::string source) {
        Capture c{out.route.size(), std::move(source), std::nullopt, {}};
        if (out.policy == CheckpointPolicy::authored) c.bank = reference.SaveCheckpoint(&c.error);
        captures.push_back(std::move(c));
    };
    const auto apply = [&](const Step& step) {
        const auto before = reference.checkpoint_keys();
        TraceEntry entry{step, false, {}};
        std::string problem;
        entry.accepted = reference.Apply(step, &entry.effects, &problem);
        if (!entry.accepted)
            out.reference.warnings.push_back("step " + std::to_string(out.route.size() + 1) + " (" + step.target + ") rejected: " + problem);
        out.route.push_back(step);
        accepted.push_back(entry.accepted);
        out.reference.trace.push_back(std::move(entry));
        // A SavePoint fired (MapEventKind::checkpoint): the scene commits an authored checkpoint.
        if (!reference.exit().reached && reference.checkpoint_keys() > before) capture(Fold(step.target));
    };
    const auto touch_open_books = [&] {
        for (auto it = books.begin(); it != books.end() && !reference.exit().reached;) {
            if (!reference.GateMissing(*it).empty()) { ++it; continue; }
            out.books_added.push_back(*it);
            apply({StepKind::touch, *it, {}, 0, "save book on the way (gate open)"});
            it = books.erase(it);
        }
    };
    capture("arrival");
    touch_open_books();
    for (std::size_t i = 0; i < plugin.route.size(); ++i) {
        if (reference.exit().reached) break;
        apply(plugin.route[i]);
        touch_open_books();
        if (const auto found = nearby.find(i); found != nearby.end())
            for (const auto& book : found->second) {
                if (reference.exit().reached) break;
                out.books_nearby.push_back(book);
                apply({StepKind::touch, book, {}, 0, "save book next to this step's target"});
            }
    }
    for (const auto& note : plugin.notes) out.reference.assumptions.push_back(note);
    FinishSession(out.reference, reference);
    if (!out.reference.passed) { out.error = "the reference route does not reach its exit"; return out; }
    out.exit_progress = CheckpointProgress(options, map_id, nullptr);
    out.exit_progress.challenge_stars = out.reference.stars;
    std::error_code ec;
    std::filesystem::create_directories(options.save_dir, ec);
    for (const auto& c : captures) {
        CheckpointResume r;
        r.after_step = c.after;
        r.source = c.source;
        if (out.policy == CheckpointPolicy::authored && !c.bank) { r.problem = "bank: " + c.error; out.checkpoints.push_back(r); continue; }
        r.banked = true;
        auto save = CheckpointProgress(options, map_id, c.bank ? &*c.bank : nullptr);
        r.graph_bytes = save.graph_state.size();
        r.world_bytes = save.world_state.size();
        r.stars = save.challenge_stars;
        r.written = WriteProgress(options.save_dir, options.slot, &save);
        ProgressSave read;
        r.read_back = r.written && ReadProgress(options.save_dir, options.slot, &read) && read.generation == save.generation &&
            read.graph_state == save.graph_state && read.world_state == save.world_state &&
            read.challenge_stars == save.challenge_stars && read.carried_stars == save.carried_stars &&
            read.earned_cards == save.earned_cards && read.banked_beans == save.banked_beans && read.item_flags == save.item_flags;
        if (!r.read_back) {
            r.problem = r.written ? "ReadProgress does not return the written checkpoint" : "WriteProgress rejected the checkpoint";
            out.checkpoints.push_back(r);
            continue;
        }
        // The scene's reload: a fresh map, the carried stars from the save, then the banks.
        Session resumed;
        auto run_options = options.run;
        run_options.carried_stars = read.carried_stars;
        const bool from_start = out.policy == CheckpointPolicy::map_start;
        auto result = PrepareSession(map_id, census, resumed, plugin, run_options, from_start);
        if (!result.loaded) { r.problem = "resume session: " + result.error; out.checkpoints.push_back(r); continue; }
        std::size_t next = 0;
        if (!from_start) {
            Session::Checkpoint bank{read.graph_state, read.world_state, c.bank->sim_state, read.challenge_stars};
            std::string error;
            if (!resumed.RestoreCheckpoint(bank, &error)) { r.problem = "restore: " + error; out.checkpoints.push_back(r); continue; }
            next = c.after;
        }
        r.restored = true;
        for (std::size_t i = next; i < out.route.size() && !resumed.exit().reached; ++i) {
            std::string problem;
            const bool ok = resumed.Apply(out.route[i], nullptr, &problem);
            if (ok != accepted[i])
                r.mismatches.push_back("step " + std::to_string(i + 1) + " (" + out.route[i].target + ") " +
                                       (ok ? "accepted, the reference rejected it" : "rejected: " + problem));
        }
        FinishSession(result, resumed);
        r.exit = result.exit.stem;
        r.finished = result.passed && result.exit.stem == out.reference.exit.stem && result.stars == out.reference.stars;
        if (!r.finished) {
            r.problem = !result.exit.reached ? "the resumed route does not reach the exit" :
                result.exit.stem != out.reference.exit.stem ? "the resumed route leaves for " + result.exit.stem :
                result.stars != out.reference.stars ? "the resumed route ends with " + std::to_string(result.stars) + " stars, the reference " +
                    std::to_string(out.reference.stars) : "the resumed run fails its grading";
            for (const auto& w : result.warnings) r.problem += "; " + w;
        }
        out.checkpoints.push_back(std::move(r));
    }
    out.passed = !out.checkpoints.empty() && std::ranges::all_of(out.checkpoints, [](const CheckpointResume& r) {
        return r.finished && r.mismatches.empty();
    });
    if (!out.passed && out.error.empty()) out.error = "a checkpoint does not resume to the exit";
    return out;
}

std::string FormatSaveReport(const SaveRunResult& result) {
    std::ostringstream text;
    text << "SAVE_COVERAGE map=" << result.map_id << " stem=" << result.reference.map_stem << " policy=" << PolicyName(result.policy)
         << " exit=" << result.reference.exit.stem << " stars=" << result.reference.stars << " checkpoints=" << result.checkpoints.size()
         << " status=" << (result.passed ? "PASS" : "FAIL") << '\n';
    const auto list = [&](const char* what, const std::vector<std::string>& books) {
        if (books.empty()) return;
        text << "  " << what << ':';
        for (const auto& book : books) text << ' ' << book;
        text << '\n';
    };
    list("books touched on the way (gate open)", result.books_added);
    list("books touched next to a route target", result.books_nearby);
    list("books off the route (not touched)", result.books_off_route);
    for (const auto& c : result.checkpoints) {
        text << "  checkpoint " << c.source << " after_step=" << c.after_step << " graph=" << c.graph_bytes << "B world=" << c.world_bytes
             << "B stars=" << c.stars << " -> " << (c.finished && c.mismatches.empty() ? "RESUMED" : "BROKEN") << ' ' << c.exit;
        if (!c.problem.empty()) text << " (" << c.problem << ')';
        text << '\n';
        for (const auto& m : c.mismatches) text << "    MISMATCH " << m << '\n';
    }
    if (!result.error.empty()) text << "  ERROR " << result.error << '\n';
    for (const auto& w : result.reference.warnings) text << "  WARNING " << w << '\n';
    return text.str();
}

}  // namespace hpvr::quest::playthrough::saves
