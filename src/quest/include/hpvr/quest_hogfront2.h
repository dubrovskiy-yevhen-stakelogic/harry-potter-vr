#pragma once
// Lev2_HogFront_2 ("Hogwarts Front", campaign id 8) and the shared
// "grounds-lite" profile it introduces. The map is a cut-down copy of map 5's
// Lev_Out hub: it keeps the grounds runtime (patrol walkers, bump lines,
// chests, the fountain spellTrigger, the event graph and cutscenes) but has no
// merchant, snail, tentacula or Wingardium block, so the map 5 count asserts
// become per-map expectations. Everything here is pure data logic so the
// host tests can pin it without owned files.
#include "hpvr/quest_dialogue.h"
#include "hpvr/quest_maps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace hpvr::quest::grounds_profile {
// What LoadGroundsMetadata found in the owned census.
struct GroundsCensusSummary {
    unsigned snails=0,plants=0,merchant_price=0;
    bool merchant=false,sale_scene=false,opening_scene=false,harry=false;
};
// Map 5 asserts "6 snails, 28 plants, Fred sells for 25". A zero expectation
// takes whatever the census holds, so HF2 (and later HF3) load with none of
// them. A merchant is required exactly when the row prices one; a merchant on
// a map whose row prices none still needs a coherent sale.
constexpr bool AcceptGroundsCensus(const GroundsCensusSummary& found,const QuestMapCensusCounts& expected){
    if((expected.grounds_opening_scene&&!found.opening_scene)||!found.harry)return false;
    if(expected.grounds_snails&&found.snails!=expected.grounds_snails)return false;
    if(expected.grounds_plants&&found.plants!=expected.grounds_plants)return false;
    if(expected.merchant_price){
        return found.merchant&&found.merchant_price==expected.merchant_price&&found.sale_scene;
    }
    return !found.merchant||(found.merchant_price>0&&found.sale_scene);
}
// Charms layout: map 3 has 7 lesson blocks, map 5 one Wingardium block and
// HF2 none. Lessons always take the lesson count.
constexpr unsigned ExpectedCharmsBlocks(unsigned map_id,bool lessons){
    if(lessons)return 7;
    return QuestMapCounts(map_id).charms_blocks;
}
// baseChar's PatrolPoint EventToSend/PauseAnim. The grounds patrol reads them on every grounds
// map, map 5 included, so the gate is the grounds flag itself.
constexpr bool ReadsPatrolPauseFields(unsigned map_id){return HasGroundsRuntime(map_id);}
// CutScene.FinishPlaying resets a bPlayOnce=False scene. Only HF2 replays
// them for now: maps 3 and 4 have non-once scenes (Lev_Tut3 CutScene3/4/8/51,
// Lev_Tut3b CutScene11/20/34) validated as play-once.
constexpr bool ReplaysNonOnceScenes(unsigned map_id){return map_id==kHogwartsFront2MapId;}
// Retail CutScene pacing (GroundSpeed MoveTo, DeliverDialog/DoEmoteLine
// tails, CutTalkStart/EndAnim, FadeIn/FadeOut) and bBlockPlayers prop
// blockers. HF2 only: shipped maps keep their validated port pacing.
constexpr bool UsesRetailCutscenePacing(unsigned map_id){return map_id==kHogwartsFront2MapId;}
constexpr bool UsesPropBlockers(unsigned map_id){return map_id==kHogwartsFront2MapId;}
} // namespace hpvr::quest::grounds_profile

// Retail timing rules of HPBase.CutScene, all from the owned scripts.
namespace hpvr::quest::cutscene_pacing {
// baseDialog.DeliverDialog: a voiced line lasts GetSoundDuration + 0.5 s
// ("a little space between sounds"); a line without a sound lasts 3.0 s.
inline constexpr float kDialogueTailSeconds=.5F;
// baseChar.DoEmoteLine adds 0.75 s of slop after DeliverDialog.
inline constexpr float kEmoteTailSeconds=.75F;
// Seconds a speech command holds its track after the voice clip ends.
constexpr float LineTailSeconds(std::string_view op){
    return op=="emote"?kDialogueTailSeconds+kEmoteTailSeconds:kDialogueTailSeconds;
}
// baseChar.SetupMoveTo/CutMovingTo: straight walk at GroundSpeed; after
// distance/GroundSpeed + 1 s the actor is set down on the destination.
inline constexpr float kMoveSlopSeconds=1.0F;
// CutTalking: PlayAnim(CutTalkStartAnim), FinishAnim, LoopAnim(CutTalkAnim)
// while talking, PlayAnim(CutTalkEndAnim), FinishAnim, LoopAnim(CutIdleAnim).
enum class TalkPhase : std::uint8_t {none,start,loop,end};
} // namespace hpvr::quest::cutscene_pacing

namespace hpvr::quest::dialogue {
// Retail baseDialog.DeliverDialog: a line without an AllDialog sound lasts 3 s.
inline constexpr float kLiteralLineSeconds=3.0F;
// CutScene TALK hands the whole rest of the line to DeliverDialog. HF2's Crabbe
// guard (CutScene1) authors two English sentences there instead of dialogue
// ids. Retail then shows a localize-miss subtitle with no voice. Returns the
// normalized sentence for such a line, or nothing for ids, <id> forms, emotes
// and lines that resolve to a subtitle key.
inline std::optional<std::string> LiteralLine(std::string_view argument,const std::map<std::string,std::string>& subtitles){
    if(argument.find('<')!=std::string_view::npos||argument.find('(')!=std::string_view::npos)return std::nullopt;
    const auto normalized=Normalize(argument);
    if(normalized.empty()||Identifier(normalized)||normalized.find(' ')==std::string::npos)return std::nullopt;
    if(!Resolve(argument,subtitles).empty())return std::nullopt;
    return normalized;
}
// CUE/WAITFOR names: HF2 writes "CUE RonVoice " with a trailing space and
// "Waitfor Badguys" against "Cue BadGuys". Match trimmed and case-folded.
inline std::string CueKey(std::string_view text){
    while(!text.empty()&&(text.front()==' '||text.front()=='\t'))text.remove_prefix(1);
    while(!text.empty()&&(text.back()==' '||text.back()=='\t'||text.back()=='\r'||text.back()=='\n'))text.remove_suffix(1);
    std::string key(text);
    for(auto& c:key)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    return key;
}
} // namespace hpvr::quest::dialogue

namespace hpvr::quest::hogfront2 {
inline constexpr std::string_view kStem="lev2_hogfront_2";
inline constexpr std::string_view kExitStem="lev2_remchase";
// Owned-census facts the loaders and the cook verify (export references of
// Lev2_HogFront_2.unr, package v76). They are checks, never configuration.
inline constexpr std::int32_t kHarryActor=210;
inline constexpr std::int32_t kHagridActor=283;
inline constexpr std::int32_t kRonActor=282;
inline constexpr std::int32_t kCrabbeGuardActor=304;
inline constexpr unsigned kCutscenes=4;        // CutScene0, 1, 4 and 5.
inline constexpr unsigned kHagridLoop=6;       // PatrolPoint 3,2,6,0,4,1.
inline constexpr unsigned kBlockAllFences=95;  // 87 new fences + 8 shared with HF1.
inline constexpr unsigned kBlockAllBoxFences=1; // BlockAll143, CT_Box 12 x 128.
inline constexpr unsigned kPlacedBeans=10;
inline constexpr unsigned kChestBeans=6;

// CutScene5's Ron (Tut1Ron) and Malfoy (Tut3Malfoy) are admitted by the row's
// kMapGenericCast; H2Crabbe/H2Goyle/H2Neville are hub2.* already.
// CutScene5 ends with `ChangeLevel Lev2_RemChase.unr`.
enum class ExitAction : std::uint8_t {travel,end_notice};
struct ExitDecision {std::string stem;ExitAction action=ExitAction::end_notice;unsigned map_id=0;};
inline ExitDecision ResolveLevelExit(std::string_view changelevel_argument){
    ExitDecision decision;decision.stem=QuestLevelStem(changelevel_argument);
    // Shipped, or a developer preview while the developer switch is on.
    if(const auto* map=FindQuestMapByStem(decision.stem);map&&IsReachableQuestMap(map->id)){
        decision.action=ExitAction::travel;decision.map_id=map->id;
    }
    return decision;
}
} // namespace hpvr::quest::hogfront2
