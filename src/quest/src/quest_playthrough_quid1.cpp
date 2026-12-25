// Map 13 Lev2_Quid1 playthrough runtime. Sources: the owned map and
// Hub2.u class defaults (through LoadQuidMetadata).
#include "hpvr/quest_playthrough_quid1.h"

#include "hpvr/quest_quid_bridge.h"
#include "hpvr/quest_quid_match.h"

#include <algorithm>
#include <cstdio>

namespace hpvr::quest::playthrough {
namespace {
namespace q = ::hpvr::quest::quidditch;

std::string Lower(std::string_view text) {
    std::string out(text);
    for (auto& c : out) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return out;
}
const char* RefereeStateName(q::RefereeState state) {
    switch (state) {
    case q::RefereeState::Intro: return "GameIntro";
    case q::RefereeState::Intro2: return "GameIntro2";
    case q::RefereeState::Intro3: return "GameIntro3";
    case q::RefereeState::Play: return "GamePlay";
    case q::RefereeState::Catch: return "GameCatch";
    case q::RefereeState::Won: return "GameWon";
    case q::RefereeState::Losing: return "GameLosing";
    case q::RefereeState::Lost: return "GameLost";
    }
    return "?";
}

class QuidditchOneRuntime final : public TagRuntime {
public:
    explicit QuidditchOneRuntime(std::shared_ptr<const q::QuidMetadata> metadata)
        : metadata_(std::move(metadata)) {
        q::MatchOptions options;
        options.seed = 7;  // Same seed as the owned quid_match test.
        // The glue's placeholder line length (LoadQuidditchMatch).
        match_ = std::make_unique<q::Match>(*metadata_, [](std::string_view) { return 2.0F; }, options);
        // Level load: referee PreBeginPlay/PostBeginPlay (big_cheerstream, TriggerEvent Intro).
        Collect(match_->Begin(), pending_);
    }

    std::vector<std::string> OnTag(std::string_view tag) override {
        auto out = std::move(pending_);
        pending_.clear();
        const auto before = match_->referee().state();
        Collect(match_->OnEvent(tag), out);
        if (Lower(tag) == "gamereferee") {
            ++referee_triggers_;
            transitions_ += std::string(transitions_.empty() ? "" : " ") + RefereeStateName(before) + "->" +
                RefereeStateName(match_->referee().state());
        }
        return out;
    }

    bool Run(std::string_view action, std::vector<std::string>& broadcasts, std::string& summary,
             std::string& problem) override {
        if (Lower(action) != "match") { problem = "Lev2_Quid1 runtime has no action '" + std::string(action) + "'"; return false; }
        if (played_) { problem = "the match was already played"; return false; }
        broadcasts = std::move(pending_);
        pending_.clear();
        // GamePlay needs CutScene0's three `Trigger GameReferee` lines.
        if (match_->referee().state() != q::RefereeState::Play || match_->harry_mode() != q::HarryMode::FreeFlight) {
            problem = "referee is in " + std::string(RefereeStateName(match_->referee().state())) + " after " +
                std::to_string(referee_triggers_) + " Trigger GameReferee line(s); GamePlay needs CutScene0's three";
            return false;
        }
        played_ = true;
        bool caught = false, ended = false, restarted = false;
        q::MatchInput input;
        input.delta_seconds = 1.0F / 72.0F;
        // Ideal VR player (tests/quest_quid_match_tests.cpp Play): steer at the
        // snitch, boost far / brake near, grab with the free hand in the catch zone.
        while (match_->level_time() < 900 && !ended && !restarted) {
            input.head_position = match_->harry_position();
            const auto to = q::Sub(match_->snitch().position(), match_->harry_position());
            input.head_forward = q::Normalize(to);
            input.aim_forward = input.head_forward;
            const float distance = q::Length(to);
            input.boost = distance > 200;
            input.brake = distance < 100;
            input.palm_valid = true;
            input.palm_position = match_->snitch_render_position();
            input.grab_pressed = match_->referee().state() == q::RefereeState::Catch && match_->catch_bar().target < 40;
            const auto events = match_->Tick(input);
            for (const auto& e : events) {
                caught |= e.kind == q::MatchEventKind::Caught;
                restarted |= e.kind == q::MatchEventKind::RestartMatch;
                if (e.kind == q::MatchEventKind::UnlockLeague) unlocked_ = true;
                if (e.kind == q::MatchEventKind::TriggerEvent) {
                    broadcasts.push_back(e.name);
                    ended |= Lower(e.name) == "end";
                }
            }
        }
        char text[160];
        std::snprintf(text, sizeof text, " referee %s; %s at %.1fs, score %d-%d%s", transitions_.c_str(),
                      ended ? "won" : (restarted ? "Harry died" : "no catch"), match_->level_time(),
                      match_->referee().gryffindor_score(), match_->referee().opponent_score(),
                      unlocked_ ? ", League unlocked" : "");
        summary += text;
        if (restarted) { problem = "GameLost -> RestartGame:" + summary; return false; }
        if (!caught || !ended) { problem = "no TriggerEvent('End') within 900 s:" + summary; return false; }
        return true;
    }

    // Glue rule (quest_quidditch_runtime.inl OnQuidditchChangeLevel).
    std::string OnChangeLevel(std::string_view stem) override {
        const auto travel = q::QuidditchOneChangeLevel(kLev2Quid1MapId, stem);
        return travel ? *travel : std::string{};
    }

private:
    static void Collect(const std::vector<q::MatchEvent>& events, std::vector<std::string>& out) {
        for (const auto& e : events) if (e.kind == q::MatchEventKind::TriggerEvent) out.push_back(e.name);
    }
    std::shared_ptr<const q::QuidMetadata> metadata_;
    std::unique_ptr<q::Match> match_;
    std::vector<std::string> pending_;
    std::string transitions_;
    unsigned referee_triggers_ = 0;
    bool played_ = false, unlocked_ = false;
};
}  // namespace

std::shared_ptr<TagRuntime> MakeQuidditchOneRuntime(const wand::Hp1ActorVisualCensus& census,
                                                    const std::filesystem::path& game_root, std::string* error) {
    // Necessity re-runs build a runtime per run; parse the owned data once.
    static std::filesystem::path cached_root;
    static const wand::Hp1ActorVisualCensus* cached_census = nullptr;
    static std::size_t cached_actors = 0;
    static std::shared_ptr<const q::QuidMetadata> cached;
    if (!cached || cached_root != game_root || cached_census != &census || cached_actors != census.actors.size()) {
        try {
            auto parsed = game_root.empty() ? q::ParseQuidMetadata(census) : q::LoadQuidMetadata(game_root, census);
            cached = std::make_shared<const q::QuidMetadata>(std::move(parsed));
        } catch (const std::exception& e) {
            if (error) *error = std::string("LoadQuidMetadata: ") + e.what();
            cached.reset();
            return nullptr;
        }
        cached_root = game_root;
        cached_census = &census;
        cached_actors = census.actors.size();
    }
    if (!cached->valid) {
        if (error) *error = "quidditch metadata: " + cached->error;
        return nullptr;
    }
    return std::make_shared<QuidditchOneRuntime>(cached);
}

MapPlugin QuidditchOnePlugin() {
    MapPlugin p;
    p.map_id = kLev2Quid1MapId;
    p.name = "Lev2_Quid1";
    p.tag_runtime = MakeQuidditchOneRuntime;
    p.route = {
        {StepKind::runtime, "match", {}, 0,
         "fly the match: CutScene0's three Trigger GameReferee lines put the referee in GamePlay; follow the snitch "
         "to 100 %, grab it in the catch zone; GameWon -> FanfareMusicEnd, victory lap, TriggerEvent End"},
    };
    p.notes = {
        "CutScene0 (bLevelLoadStarts) feeds Trigger GameReferee x3, Snitch x2, Bludger to quidditch::Match (the Android glue's routing).",
        "The match is played by quidditch::Match with an ideal VR player (seed 7, 72 Hz); BSP wall contact is not simulated.",
        "Exit: referee TriggerEvent('End') starts CutScene1 (Tag End); its ChangeLevel lev3_intro goes through "
        "quidditch::QuidditchOneChangeLevel. TriggerChangeLevel1/TriggerGotoStoryBook1 are dead loaders (nothing sends their tags).",
    };
    return p;
}

}  // namespace hpvr::quest::playthrough
