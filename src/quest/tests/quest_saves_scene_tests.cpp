// Scene-side checkpoint banks: the CHALLENGE_WORLD version rules
// and the Lev3_Troll TROLL_WORLD bank (savepoint1 chase snapshot). With the
// owned install (argument or HPVR_TROLL_GAME_ROOT / HPVR_TEST_HP1_DATA_ROOT)
// a mid-chase checkpoint is banked, restored into a fresh chapter runtime (a
// Continue after an app restart) and must resume the chase exactly.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
namespace wand = hpvr::wand;
namespace {
unsigned checks = 0;
void Check(bool value, const char* message) { ++checks; if (!value) throw std::runtime_error(message); }

void TestVersions() {
    // Only the Lev3_Troll row moves (3 -> 8); maps 0-5 keep their banks.
    for (unsigned id = 0; id < kQuestMaps.size(); ++id) {
        const unsigned before = HasReturnBattle(id) ? 5U : HasGroundsRuntime(id) ? 6U : IsPreDungeonQuestMap(id) || HasDungeonRuntime(id) ? 7U : 3U;
        Check(ChallengeWorldVersion(id) == (HasTrollChase(id) ? 8U : before), "only the troll row changes its CHALLENGE_WORLD version");
        Check(AcceptsChallengeWorldVersion(id, before) && IsCurrentChallengeWorldVersion(id, before), "every row still reads the bank it wrote before");
        Check(!AcceptsChallengeWorldVersion(id, 9) && !AcceptsChallengeWorldVersion(id, 0), "unknown bank versions are rejected");
    }
    Check(HasTrollChase(20) && !HasTrollChase(19) && ChallengeWorldVersion(20) == 8 && AcceptsChallengeWorldVersion(20, 3) &&
          !AcceptsChallengeWorldVersion(20, 2) && AcceptsChallengeWorldVersion(6, 2) && !AcceptsChallengeWorldVersion(4, 3),
          "row 20 reads v3 and v8; v3 rows keep reading v1-v3");
    Check(IsCurrentChallengeBank(20, "CHALLENGE_WORLD 8 0") && IsCurrentChallengeBank(20, "CHALLENGE_WORLD 3 0") &&
          !IsCurrentChallengeBank(20, "CHALLENGE_WORLD 2 0") && IsCurrentChallengeBank(6, "CHALLENGE_WORLD 3 0") &&
          !IsCurrentChallengeBank(6, "CHALLENGE_WORLD 8 0") && !IsCurrentChallengeBank(6, "CHALLENGE_WORLD 30 0") &&
          !IsCurrentChallengeBank(6, "CHALLENGE_WORLD 3") && !IsCurrentChallengeBank(6, "MAP_WORLD 3 0") && IsCurrentChallengeBank(4, "CHALLENGE_WORLD 5 x"),
          "current-bank test parses the version word");
}

// A v10/v11 save of row 20 written before TROLL_WORLD (CHALLENGE_WORLD 3)
// still reads, keeps its travel inventory and counts as a current bank.
void TestOlderTrollSaves() {
    SetDeveloperQuestMaps(true);
    const auto dir = std::filesystem::temp_directory_path() /
        ("hpvr-saves-scene-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto bank_text = [&] {
        std::string text;
        for (const auto* name : {"slot1.0.hpvr", "slot1.1.hpvr"}) {
            std::ifstream f(dir / name, std::ios::binary);
            std::string all((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (all.size() > text.size()) text = all;
        }
        return text;
    };
    for (const bool travel : {true, false}) {
        std::filesystem::remove_all(dir);
        ProgressSave p;
        p.map_id = 20;
        p.phase = 2;
        p.page = 14;
        p.carried_stars = travel ? 3U : 0U;
        p.item_flags = travel ? campaign::kHasDittany | campaign::kHasMucus : 0U;
        p.graph_state = "ME2 1 0 0 0 0";
        p.world_state = "CHALLENGE_WORLD 3 0 0 0 0 0 0 0 0";
        Check(WriteProgress(dir, 0, &p), "a row-20 save with a v3 world bank writes");
        Check(bank_text().starts_with(travel ? "HPVR_PROGRESS 11 " : "HPVR_PROGRESS 10 "), "the save version is unchanged (10, or 11 with travel inventory)");
        ProgressSave read;
        Check(ReadProgress(dir, 0, &read) && read.world_state == p.world_state && read.carried_stars == p.carried_stars &&
              read.item_flags == p.item_flags && IsCurrentChallengeBank(20, read.world_state),
              "the older row-20 bank reads back as a current checkpoint");
    }
    std::filesystem::remove_all(dir);
    SetDeveloperQuestMaps(false);
}

void TestTrollBankText() {
    TrollChapterRuntime fresh;
    const auto bank = SaveTrollCheckpoint(fresh);
    Check(bank == "TROLL_WORLD 1 0 0 \"\"", "a fresh chapter banks no snapshot");
    Check(SaveTrollCheckpoint(troll::ChapterPhase::intro, nullptr) == bank, "the map-start bank (InitialChallengeWorldSnapshot) is a fresh chapter's");
    TrollCheckpoint read;
    Check(RestoreTrollCheckpoint(bank, read) && !read.savepoint_valid && read.last_live_phase == troll::ChapterPhase::intro, "fresh bank reads back");
    for (const char* bad : {"TROLL_WORLD 2 0 0 \"\"", "TROLL_WORLD 1 9 0 \"\"", "TROLL_WORLD 1 0 1 \"\"", "TROLL_WORLD 1 0 0 \"x\"",
                            "TROLL_WORLD 1 0 0 \"\" extra", "TROLL_WORLD 1 0 0", "troll"})
        Check(!RestoreTrollCheckpoint(bad, read), "malformed troll banks are rejected");
    troll::ChapterSnapshot snapshot;
    snapshot.phase = troll::ChapterPhase::chase;
    snapshot.encounter = true;
    snapshot.fired = {true, false, true};
    snapshot.troll.state = troll::ChaseState::jump;
    snapshot.troll.position = {1.25F, -3.0e3F, 0.1F};
    snapshot.troll.target = 7;
    snapshot.troll.ambient_door_timer = 1.0F / 3.0F;
    snapshot.troll.animation = "JumpLeft";
    snapshot.troll.random.state = 0xdeadbeefU;
    snapshot.troll.left_foot = true;
    troll::ChapterSnapshot back;
    const auto text = troll::SaveChapterSnapshot(snapshot);
    Check(troll::RestoreChapterSnapshot(text, back) && troll::SaveChapterSnapshot(back) == text && back.troll.animation == "JumpLeft" &&
          back.troll.position == snapshot.troll.position && back.troll.ambient_door_timer == snapshot.troll.ambient_door_timer &&
          back.fired == snapshot.fired && back.troll.random.state == 0xdeadbeefU && back.troll.state == troll::ChaseState::jump,
          "a chase snapshot restores bit for bit");
    // Adopt: a runtime that already knows the chapter keeps it (death retry).
    TrollChapterRuntime known;
    known.chase = true;
    known.savepoint_valid = true;
    known.last_live_phase = troll::ChapterPhase::fight;
    TrollCheckpoint banked;
    banked.savepoint = back;
    banked.savepoint_valid = true;
    banked.last_live_phase = troll::ChapterPhase::chase;
    AdoptTrollCheckpoint(known, banked);
    Check(known.last_live_phase == troll::ChapterPhase::fight && known.savepoint.troll.target == 0, "in-session state wins over the bank");
    TrollChapterRuntime restarted;
    restarted.chase = true;
    AdoptTrollCheckpoint(restarted, banked);
    Check(restarted.savepoint_valid && restarted.last_live_phase == troll::ChapterPhase::chase && restarted.savepoint.troll.target == 7,
          "a fresh runtime adopts the banked snapshot");
}

void TestOwnedTroll(const std::filesystem::path& root) {
    const auto census = wand::inspect_hp1_actor_visuals(root / "Maps/Lev3_Troll.unr");
    Check(census.status == wand::Hp1ProfileStatus::ok, "Lev3_Troll census loads");
    hpvr_hp1_player_start_report start{};
    const float yaw = 0;
    TrollChapterRuntime live;
    std::string error;
    Check(LoadTrollChapterRuntime(20, census, start, yaw, live, &error), "the troll chapter runtime loads");
    std::vector<CharacterDraw> draws;
    (void)live.chapter.OnEvent("ericsezrun");
    const auto& chain = live.layout.course.chain;
    troll::Vec harry{chain.front().location[0] + 420.F, chain.front().location[1], 0};
    // Run ahead of the troll for a while, then touch savepoint1 (the snapshot tick).
    for (int i = 0; i < 400; ++i) {
        harry[0] += 300.F * .02F;
        harry[2] = troll::RouteHeightAt(chain, harry[0]);
        (void)AdvanceTrollChapterRuntime(live, draws, TrollToLocal(live, harry), .02F, false, false);
    }
    Check(live.chapter.phase() == troll::ChapterPhase::chase && live.chapter.chase_troll().state != troll::ChaseState::idle, "the chase runs");
    (void)AdvanceTrollChapterRuntime(live, draws, TrollToLocal(live, harry), .02F, false, true);
    Check(live.savepoint_valid, "the save book snapshots the chase");
    const auto bank = SaveTrollCheckpoint(live);
    ProgressSave saved;
    saved.map_id = 20;
    saved.world_state = "CHALLENGE_WORLD 8 0";
    // Continue after an app restart: a fresh runtime, the bank, then the scene's restore.
    TrollChapterRuntime resumed;
    Check(LoadTrollChapterRuntime(20, census, start, yaw, resumed, &error), "a fresh runtime loads");
    TrollCheckpoint read;
    Check(RestoreTrollCheckpoint(bank, read) && read.savepoint_valid && read.last_live_phase == troll::ChapterPhase::chase, "the bank reads back");
    AdoptTrollCheckpoint(resumed, read);
    RestoreTrollChapterAfterCheckpoint(resumed, 20, {}, saved);
    const auto& want = live.savepoint.troll;
    const auto& got = resumed.chapter.chase_troll();
    Check(resumed.chapter.phase() == troll::ChapterPhase::chase && resumed.chapter.chase_input() && got.position == want.position &&
          got.target == want.target && got.random.state == want.random.state, "the chase resumes at the savepoint snapshot");
    // Without a snapshot the restart puts the troll back at the chase start.
    TrollChapterRuntime old;
    Check(LoadTrollChapterRuntime(20, census, start, yaw, old, &error), "a second fresh runtime loads");
    old.last_live_phase = troll::ChapterPhase::chase;
    RestoreTrollChapterAfterCheckpoint(old, 20, {}, saved);
    Check(old.chapter.phase() == troll::ChapterPhase::chase && old.chapter.chase_troll().position != want.position,
          "without the bank the troll would restart away from the savepoint");
    // The in-session death retry (the live runtime back at its own snapshot) and
    // the restarted runtime then run the same chase under the same input.
    Check(live.chapter.Restore(live.savepoint), "the live runtime rewinds to its savepoint");
    for (int i = 0; i < 200; ++i) {
        harry[0] += 300.F * .02F;
        harry[2] = troll::RouteHeightAt(chain, harry[0]);
        (void)live.chapter.Advance(.02F, harry, false);
        (void)resumed.chapter.Advance(.02F, harry, false);
    }
    Check(live.chapter.phase() == resumed.chapter.phase() && live.chapter.chase_troll().position == resumed.chapter.chase_troll().position &&
          live.chapter.chase_troll().random.state == resumed.chapter.chase_troll().random.state,
          "the restarted chase runs exactly as the in-session retry");
    std::cout << "OWNED_TROLL_BANK=PASS bytes=" << bank.size() << '\n';
}
}  // namespace

int main(int argc, char** argv) {
    try {
        TestVersions();
        TestTrollBankText();
        TestOlderTrollSaves();
        std::filesystem::path root;
        if (argc >= 2) root = argv[1];
        else if (const char* env = std::getenv("HPVR_TROLL_GAME_ROOT")) root = env;
        else if (const char* data = std::getenv("HPVR_TEST_HP1_DATA_ROOT")) root = data;
        if (!root.empty()) TestOwnedTroll(root);
        std::cout << "SAVES_SCENE_TESTS=PASS checks=" << checks << '\n';
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "SAVES_SCENE_TESTS=FAIL " << error.what() << '\n';
        return 1;
    }
}
