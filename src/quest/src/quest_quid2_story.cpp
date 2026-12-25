#include "hpvr/quest_quid2_story.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace hpvr::quest::quidditch::quid2 {
namespace {

std::string_view Trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r' || text.back() == '\n'))
        text.remove_suffix(1);
    return text;
}

bool Flag(const wand::Hp1ActorVisual& actor, std::string_view name, bool fallback) {
    for (const auto& property : actor.serialized_properties)
        if (Fold(property.name) == Fold(name) && property.kind == 3) return property.boolean_value;
    return fallback;
}

// "Cast3Script" -> true.
bool IsCastScript(std::string_view folded) {
    return folded.size() == 11 && folded.starts_with("cast") && folded.ends_with("script") &&
           folded[4] >= '0' && folded[4] <= '9';
}

} // namespace

CutLine ParseCutLine(std::string_view line) {
    line = Trim(line);
    CutLine result;
    const auto space = line.find(' ');
    result.op = Fold(line.substr(0, space));
    if (space != std::string_view::npos) result.argument = std::string(Trim(line.substr(space + 1)));
    if (result.op == "none") result.op.clear();
    if (result.op.empty()) result.argument.clear();
    return result;
}

std::string MapStem(std::string_view map) {
    map = Trim(map);
    if (const auto slash = map.find_last_of("/\\"); slash != std::string_view::npos) map.remove_prefix(slash + 1);
    auto folded = Fold(map);
    if (const auto dot = folded.find('.'); dot != std::string::npos) folded.resize(dot);
    if (const auto query = folded.find('?'); query != std::string::npos) folded.resize(query);
    return folded;
}

std::vector<StoryCutscene> ParseStoryCutscenes(const wand::Hp1ActorVisualCensus& census) {
    std::vector<StoryCutscene> scenes;
    for (const auto& actor : census.actors) {
        if (Fold(actor.qualified_class_name) != "hpbase.cutscene") continue;
        StoryCutscene scene;
        scene.actor_reference = actor.actor_reference;
        scene.object_name = actor.object_name;
        scene.tag = actor.tag_serialized ? Fold(actor.tag) : std::string{};
        scene.level_load_starts = Flag(actor, "bLevelLoadStarts", false);
        scene.trigger_starts = Flag(actor, "bTriggerStarts", true);
        scene.touch_starts = Flag(actor, "bTouchStarts", true);
        scene.can_play = Flag(actor, "bCanPlay", true);
        scene.delay_level_fade_in = Flag(actor, "bDelayLevelFadeIn", false);
        for (const auto& property : actor.serialized_properties) {
            if (!property.text_value_serialized || !IsCastScript(Fold(property.name))) continue;
            const auto raw = ParseCutLine(property.text_value);
            if (raw.op.empty()) {
                // CUT_NONE; remember disabled exits so the chain check can
                // tell `None ChangeLevel` from a missing line.
                const auto words = Fold(Trim(property.text_value));
                if (words.starts_with("none") && words.find("changelevel") != std::string::npos)
                    ++scene.disabled_change_levels;
                continue;
            }
            if (raw.op == "trigger" && !raw.argument.empty()) {
                const auto target = Fold(raw.argument);
                if (target == "gamereferee") ++scene.referee_triggers;
                scene.triggers.push_back(target);
            } else if (raw.op == "changelevel" && !raw.argument.empty()) {
                scene.change_levels.push_back(MapStem(raw.argument));
            } else if (raw.op == "fadein" || raw.op == "fadeout") {
                ++scene.fades;
            }
        }
        scenes.push_back(std::move(scene));
    }
    return scenes;
}

const StoryCutscene* Chapter::Find(std::int32_t reference) const {
    const auto found = std::ranges::find(scenes, reference, &StoryCutscene::actor_reference);
    return found == scenes.end() ? nullptr : &*found;
}

const StoryCutscene* Chapter::FindTag(std::string_view tag) const {
    const auto folded = Fold(tag);
    const auto found = std::ranges::find(scenes, folded, &StoryCutscene::tag);
    return found == scenes.end() ? nullptr : &*found;
}

Chapter BuildChapter(const wand::Hp1ActorVisualCensus& census) {
    Chapter chapter;
    try {
        if (census.status != wand::Hp1ProfileStatus::ok) throw std::runtime_error(census.error);
        chapter.scenes = ParseStoryCutscenes(census);
        if (chapter.scenes.size() != kQuidditchTwoCutscenes)
            throw std::runtime_error("Lev3_Quid2 expects 5 cutscenes, found " + std::to_string(chapter.scenes.size()));
        auto require = [&](std::string_view tag) {
            const auto* scene = chapter.FindTag(tag);
            if (!scene) throw std::runtime_error("Missing Lev3_Quid2 cutscene tag " + std::string(tag));
            return scene;
        };
        const auto* intro = require("intro");
        const auto* match = require("quidintro");
        const auto* outro = require("end");
        const auto* hut = require("hagridhutcut");
        const auto* room = require("commonroomcut");
        chapter.storybook_intro = intro->actor_reference;
        chapter.match_intro = match->actor_reference;
        chapter.outro = outro->actor_reference;
        chapter.hagrid_hut = hut->actor_reference;
        chapter.common_room = room->actor_reference;
        auto triggers = [](const StoryCutscene* scene, std::string_view tag) {
            return std::ranges::find(scene->triggers, Fold(tag)) != scene->triggers.end();
        };
        // The level-load scene is the storybook intro, and it must ignore the
        // referee's TriggerEvent('Intro').
        for (const auto& scene : chapter.scenes)
            if (scene.level_load_starts != (scene.actor_reference == chapter.storybook_intro))
                throw std::runtime_error("Lev3_Quid2: only CutScene Intro may start on level load");
        if (intro->trigger_starts) throw std::runtime_error("Lev3_Quid2: CutScene Intro must have bTriggerStarts=False");
        for (const auto* scene : {match, outro, hut, room})
            if (!scene->trigger_starts || !scene->can_play)
                throw std::runtime_error("Lev3_Quid2: chapter scene " + scene->tag + " cannot be triggered");
        if (!triggers(intro, "quidintro") || !triggers(outro, "hagridhutcut") || !triggers(hut, "commonroomcut"))
            throw std::runtime_error("Lev3_Quid2: broken cutscene chain");
        if (match->referee_triggers != 3)
            throw std::runtime_error("Lev3_Quid2: CutScene QuidIntro must send 3 GameReferee triggers");
        if (!outro->change_levels.empty() || outro->disabled_change_levels == 0)
            throw std::runtime_error("Lev3_Quid2: the outro's ChangeLevel must stay disabled");
        for (const auto& scene : chapter.scenes)
            if (scene.actor_reference != chapter.common_room && !scene.change_levels.empty())
                throw std::runtime_error("Lev3_Quid2: unexpected ChangeLevel in " + scene.object_name);
        if (room->change_levels.size() != 1) throw std::runtime_error("Lev3_Quid2: CommonRoomCut must hold the exit");
        chapter.exit_stem = room->change_levels.front();
        chapter.valid = true;
    } catch (const std::exception& error) {
        chapter.valid = false;
        chapter.error = error.what();
    }
    return chapter;
}

Story::Story(const Chapter* chapter, StoryOptions options) : chapter_(chapter), options_(options) {}

Phase Story::PhaseOf(std::int32_t reference) const {
    if (!chapter_) return Phase::Loading;
    if (reference == chapter_->storybook_intro) return Phase::StorybookIntro;
    if (reference == chapter_->match_intro) return Phase::MatchIntro;
    if (reference == chapter_->outro) return Phase::Outro;
    if (reference == chapter_->hagrid_hut) return Phase::HagridHut;
    if (reference == chapter_->common_room) return Phase::CommonRoom;
    return Phase::Loading;
}

std::int32_t Story::Begin(bool restart) {
    if (!chapter_ || !chapter_->valid) return 0;
    if (restart) ++restarts_;
    const bool skip = restart && options_.skip_storybook_on_restart && match_intro_seen_;
    if (!skip) {
        // Level load, or retail RestartGame (reloads the level: level time
        // and the storybook intro start over).
        match_intro_seen_ = false;
        match_intro_level_time_ = 0;
    }
    // On a VR restart the new referee starts at GameIntro and CutScene0 drives
    // it as on the first run; the match resumes at restart_level_time().
    active_ = skip ? chapter_->match_intro : chapter_->storybook_intro;
    phase_ = PhaseOf(active_);
    return active_;
}

bool Story::RequestScene(std::int32_t reference, double level_time) {
    if (!chapter_ || !chapter_->valid || phase_ == Phase::Travel) return false;
    const auto* scene = chapter_->Find(reference);
    if (!scene || !scene->trigger_starts || !scene->can_play) return false;
    const Phase next = PhaseOf(reference);
    // The chapter only moves forward along the authored chain; a late or
    // duplicate trigger never rewinds or skips the story.
    bool allowed = false;
    switch (next) {
        case Phase::MatchIntro: allowed = phase_ == Phase::StorybookIntro; break;
        case Phase::Outro: allowed = phase_ == Phase::Match || phase_ == Phase::MatchIntro; break;
        case Phase::HagridHut: allowed = phase_ == Phase::Outro; break;
        case Phase::CommonRoom: allowed = phase_ == Phase::HagridHut; break;
        default: allowed = false; break;
    }
    if (!allowed) return false;
    if (next == Phase::MatchIntro && !match_intro_seen_) {
        match_intro_seen_ = true;
        match_intro_level_time_ = level_time;
    }
    active_ = reference;
    phase_ = next;
    return true;
}

std::int32_t Story::SceneForEvent(std::string_view tag) const {
    if (!chapter_ || !chapter_->valid) return 0;
    const auto* scene = chapter_->FindTag(tag);
    if (!scene || !scene->trigger_starts || !scene->can_play) return 0;
    return scene->actor_reference;
}

void Story::SceneFinished(std::int32_t reference) {
    if (reference != active_ || !chapter_) return;
    active_ = 0;
    // CutScene0 ends with the referee in GamePlay: the match runs until the
    // referee's TriggerEvent('End').
    if (reference == chapter_->match_intro) phase_ = Phase::Match;
}

std::optional<std::string> Story::ChangeLevel(std::string_view map) {
    if (!chapter_ || !chapter_->valid || phase_ == Phase::Travel) return std::nullopt;
    const auto stem = MapStem(map);
    if (stem != chapter_->exit_stem || phase_ != Phase::CommonRoom) return std::nullopt;
    phase_ = Phase::Travel;
    active_ = 0;
    return stem;
}

float ScriptedFlightFade(HarryMode mode, float speed, const ComfortOptions& options) {
    if (!options.enabled || (mode != HarryMode::IntroPath && mode != HarryMode::VictoryPath)) return 0;
    if (!std::isfinite(speed) || speed <= options.fade_start_uu_per_s) return 0;
    const float span = std::max(1.0F, options.fade_full_uu_per_s - options.fade_start_uu_per_s);
    return std::clamp((speed - options.fade_start_uu_per_s) / span, 0.0F, 1.0F) * options.max_alpha;
}

} // namespace hpvr::quest::quidditch::quid2
