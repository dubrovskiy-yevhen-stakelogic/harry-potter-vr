#pragma once

// Headless runs of the shipped controllers behind the dispatch steps of the campaign routes of maps 2, 4, 6, 14
// and 16. Map 9's intro proof lives with the chase proof in quest_playthrough_remchase.cpp.
//
// Each Play* function drives the portable controller (or, for the sale, the
// portable gate) the Quest runtime runs on that map from the owned census, records the tags the controller itself
// sends (folded, in order) and says why a run failed. Plug-ins wrap them as
// MapPlugin::runtime_proofs (or rooted_runtime_proofs when the controller
// reads class defaults from the install), so a `dispatch <tag>` step is
// accepted only if the controller was won and sent exactly that tag.
// BSP is not simulated: the pilots fly and walk in open air over a flat
// floor, as the map-9, map-21 and map-26 proofs do.

#include "hpvr/quest_playthrough_sim.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::playthrough {

struct ControllerRun {
    bool won{};                           // the controller reached its winning terminal state
    std::vector<std::string> broadcasts;  // folded tags the controller sent, in order
    std::string detail;                   // what happened (or why it failed), for the report
};

// FNV-1a over every actor's reference, class, name, tag, event, location and
// serialized properties: the cache key
// the proofs use, so a census rebuilt at the same address is never mistaken
// for the previous one.
std::uint64_t CensusFingerprint(const wand::Hp1ActorVisualCensus& census);

// True when `run` was won and its controller sent `tag`; `detail` gets the run's detail.
bool ControllerSent(const ControllerRun& run, std::string_view tag, std::string& detail);

// Map 2 Lev_Tut2: broom::LoadLessonMetadata (Tut2.BroomPracticeReferee,
// HProps.BroomHoopStage1-5 and HarryPotter.BroomHarry defaults from
// `game_root`) and broom::BeginSession / AdvanceSession on the referee's
// first path, flown by an autopilot through each hoop centre at boost speed.
// The referee flow of quest_broom_runtime.inl: StartBroomScene("intro") at
// load, the trial, StartBroomScene(SessionResultTag(grade)), then
// StartBroomScene("exit") after a passing grade ("redo" and a retry
// otherwise). `minimum_pass` stops the pilot once MinHoopsToPass hoops are
// through and waits for the timer, so the referee grades `pass`; otherwise
// the pilot flies every hoop.
enum class BroomPilot { minimum_pass, every_hoop };
ControllerRun PlayBroomLesson(const wand::Hp1ActorVisualCensus& census, const std::filesystem::path& game_root,
                              BroomPilot pilot = BroomPilot::minimum_pass);

// Map 4 Lev_Tut3b: malfoy::Activate / Advance / Hit on the BossRailMove rails
// (NavPoint_MoveTagName, GroundSpeed / GroundSpeedEnd, iNumHitsToBeat) with
// cracker::Spawn / PickUp / Release / Advance for the firecrackers, as
// AdvanceReturnDuel runs them. Harry steps aside from each throw, picks the
// landed cracker up and throws it back. Sends TriggerToSendOnFirstThrow on
// the first throw and TrigEventWhenDefeated once Malfoy is beaten; fails if
// Harry's 100 health runs out.
ControllerRun PlayMalfoyDuel(const wand::Hp1ActorVisualCensus& census);

// Map 6 Lev2_Inc_A: creature_sys::LoadCreatureCensus + CreatureDirector (the
// map-6 Director runtime). Harry stands in the Devil's Snare room and casts
// Incendio at a targetable plant at most once per second until the five
// plants wilt for good and the DevilsSnareEncounter relays its
// TrigEventWhenDefeated. Fails on KillHarry or when no win comes in 10 min.
ControllerRun PlayDevilsSnare(const wand::Hp1ActorVisualCensus& census);

// Maps 14 and 16: Fred's bump sale through the shipped gate,
// merchant::DecideBumpSale, which AdvanceLev3Intro (map 14) and the
// Return-style bump loop of quest_challenge_runtime.inl (map 16) call every
// frame. The sale data comes from the loader the runtime uses
// (lev3_intro::LoadCensus on map 14, predungeon::LoadMetadata on map 16) and
// must agree with merchant::LoadSales. Harry walks the gate frame by frame:
// it must refuse during a cutscene, without a fresh approach from past
// 2.3 m (CutScene7 leaves him ~2.25 m away), with salePrice-1 beans, over
// dialogue, through a wall and a second time, and sell on a fresh approach
// with salePrice beans; the sale scene's Tag is the broadcast. The card is a
// census check only (FindSaleReward: the scene's Trigger line reaches a
// wizard-card SpawnThingy); the cutscene runtime is not run. The simulator
// does not count beans: the run sells with exactly salePrice.
ControllerRun PlayWizardCardSale(const wand::Hp1ActorVisualCensus& census, unsigned map_id);

}  // namespace hpvr::quest::playthrough
