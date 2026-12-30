#pragma once
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_vr_settings.h"
#include "hpvr/quest_vr_panel.h"
#include "hpvr/quest_performance.h"
#include "hpvr/quest_welcome.h"
#include "hpvr/quest_maps.h"
#include "hpvr/quest_house_point_hud.h"
#include "hpvr/quest_dialogue.h"
#include "hpvr/quest_level_select.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
namespace hpvr::quest {
struct FrontTexture { std::string name; std::vector<std::uint8_t> rgba; };
struct ReportSandArt {
    std::uint32_t texture{};
    unsigned x{},y{},width{},height{};
    unsigned source_x{},source_y{};
};
struct StoryPage {
    std::array<std::uint32_t,4> tiles{};
    std::string dialogue_name, subtitle;
    wand::Hp1MpegSound voice;
};
// One hpcredits.int line (flow::CreditLine is this type).
struct FrontCreditLine { std::string text; bool bold=false; };
struct FrontAssets {
    std::string owl_letter;
    struct BumpSpeech { std::int32_t actor_reference{}; std::vector<std::string> lines; };
    struct MusicCue {
        std::int32_t actor_reference{};
        std::string tag;
        int music_index=-1; // volume, boost and transition: world_audio::MusicDirector
    };
    unsigned map_id=0,level_music_index=~0U; // LevelInfo.Song; ~0U: the level opens in silence
    std::vector<std::int32_t> non_bean_pickups;
    std::vector<MusicCue> music_cues;
    std::vector<BumpSpeech> bump_speech;
    std::map<std::string,std::string> dialogue_aliases;
    std::vector<FrontTexture> textures;
    std::array<std::uint32_t,6> menu{}, paper{};
    std::array<std::uint32_t,2> logo{};
    std::array<std::uint32_t,6> book{}, report{};
    std::array<ReportSandArt,4> report_sand{};
    // FEFolioPage: FolioBackground / FolioHarryBackground (tiles 3 and 6 of both share
    // a layer, left half and right half), WizCard<stem>BigTexture per slot and the biographies.
    std::array<std::uint32_t,6> folio_back{},folio_harry{};
    std::array<std::uint32_t,25> card_big{};
    std::uint32_t missing_big{};
    std::array<std::string,25> card_bio;
    std::string harry_card_objective;                            // Pickup2 harry_potter_card_objective
    std::array<std::uint32_t,3> tabs{};
    std::array<std::uint32_t,4> bean_pile{};
    std::uint32_t health_full{},health_empty{},bean_counter{},point_badge{},star_icon{};
    std::uint32_t boss_empty{},peeves_health{},malfoy_health{};
    bool has_boss_art=false;
    // HPHud.DrawFluffyEnemyHealth art (Lev5_fluffy): FluffyHeadMAwake/Asleep over EnemyBarEmpty.
    std::uint32_t fluffy_awake{},fluffy_asleep{};
    bool has_fluffy_art=false;
    float fluffy_bar_size=128;                                   // FluffyHeadM* USize=VSize
    std::array<float,2> fluffy_band{0,1},boss_empty_band{0,1};   // opaque row span (fraction of the texture)
    std::uint32_t key_bar{},key_bar_empty{};bool has_key_bar=false; // Lev5_FlyKeys QuidHud KeyBar
    // BroomHud.HoopBar per row (HoopTimer, SnitchBar, KeyBar all use key_bar), the
    // BroomHud countdown, the baseQHudGame catch game, SeedHudItem and the Quirrell boss bar.
    struct HudArt {
        std::uint32_t timer_full{},seed_icon{},hand_bar{},bar_tip{},catch_target{},boss_bar{};
        std::array<std::uint32_t,4> hands{}; // open, half open, closed (missed), closed on the prize
        bool has_timer=false,has_seed=false,has_catch=false,has_boss=false;
    } hud;
    float health_top=0,health_bottom=1; // Alpha bounds of owned lightning art.
    std::uint32_t arrow_left{},arrow_right{};
    std::uint32_t font{}, white{}, smoke{};
    std::vector<StoryPage> story;
    std::vector<wand::Hp1MpegSound> music;
    std::vector<wand::Hp1MpegSound> gameplay_audio; // Ron, basic cast, twins lesson and pickup.
    wand::Hp1PcmSound frog_pickup;
    wand::Hp1PcmSound scroll_pickup;
    wand::Hp1MpegSound card_pickup;
    std::string level_objective;
    // Gameplay HUD popups (QuidHud basewarning): folded Pickup.int key
    // and the VR wording baked as "popup_<key>" (map 9 wrong-way and bump prompt).
    std::vector<std::pair<std::string,std::string>> gameplay_popups;
    levels::LevelTextTable level_text; // every row's owned title/objective.
    std::vector<FrontCreditLine> credits; // FECreditsPage roll (empty: "THE END" fallback)
    std::string error;
};
bool LoadFrontAssets(const std::filesystem::path& root, FrontAssets* out,unsigned map_id=0);
inline std::size_t ExpectedSceneAudioClipCount(const FrontAssets& assets) {
    // Five introductory lines precede the story and gameplay clips. The basic
    // cast has its own channel; the appended frog PCM occupies its count slot.
    return 5 + assets.story.size() + assets.gameplay_audio.size() +
        (assets.map_id == kHogwartsReturnMapId ? 1U : 0U); // Scroll PCM follows the frog.
}
// Dialogue index of gameplay_audio[0]: the story length is per map (book 6 has 13 pages).
inline std::size_t FirstGameplayDialogueIndex(const FrontAssets& assets){return 5+assets.story.size();}
std::string AudioCacheName(const wand::Hp1MpegSound& source, bool stereo=false);
// Distinct HPSounds cues named by the level's Mover sounds and SpecialEvents, in census order.
std::vector<std::string> AuthoredMapSoundNames(const wand::Hp1ActorVisualCensus& census);
struct ProgressSave {
    unsigned health=100,lesson_passes=0;
    bool frog_taken=false,card_awarded=false,card_taken=false;
    bool peeves_first_hit=false;
    unsigned peeves_phase=0; // 0 waiting, 1 encounter, 2 departure scene, 3 complete.
    bool twins_departed=false;
    bool filch_seen=false;
    unsigned filch_resume_stage=0;
    std::uint64_t generation=0;
    // 0: narrated book, 1: opening cutscene, 2: free movement after opening.
    unsigned phase=0, page=0, quest_stage=0;
    std::array<float,3> player{0,0.815F,0};
    float yaw=0;
    std::array<std::array<float,4>,11> cast{}; // Opening cast, then Filch, Draco, Crabbe, Goyle, Hermione, Quirrell.
    std::vector<std::int32_t> collected_beans; // Stable owned actor references, sorted.
    std::array<float,2> doors{};
    unsigned map_id=kIntroductionMapId; // Stable QuestMapDescriptor ID; actor references are map-local.
    unsigned banked_beans=0; // Beans collected on completed maps.
    unsigned spent_beans=0;
    std::uint32_t earned_cards=0,completed_maps=0;
    std::array<unsigned,4> house_points{}; // Ravenclaw, Hufflepuff, Slytherin, Gryffindor.
    std::array<unsigned,8> lesson_best{},lesson_points{};
    std::vector<std::int32_t> activated_events; // Sorted unique map-local one-shot references.
    unsigned challenge_stars=0;
    std::string graph_state; // Up to 16 KiB of event-reducer state, never executable script.
    std::string world_state; // Up to 32 KiB of map-local actor and mover state.
    std::string charms_state; // Map-local levitation blocks and lesson state.
    // Travel inventory (baseHarry var travel) beyond points, beans and cards.
    unsigned carried_stars=0;    // numStars brought in from earlier maps; challenge_stars stays map-local.
    std::uint32_t item_flags=0;  // campaign::kHasCloak..kHasBark.
};
// Retail numStars: stars carried in plus this map's collected stars.
inline unsigned TotalStars(const ProgressSave& p){return p.carried_stars+p.challenge_stars;}
bool TutorialRewardReady(const ProgressSave& progress);
void ApplyTutorialDamage(ProgressSave& progress);
bool ApplyFirstPeevesContact(ProgressSave& progress);
struct RewardApproach {
    bool ready=false, armed=false;
    bool Update(const ProgressSave& progress,float distance,bool visible);
};
bool ReadProgress(const std::filesystem::path& directory,unsigned slot,ProgressSave* out);
bool WriteProgress(const std::filesystem::path& directory,unsigned slot,ProgressSave* inout);
enum class FrontScreen { Main, Slots, Slot, Replace, Story, Game, Pause, Stub, Cards, Report, Objective, Vr, Debug, Welcome, ReleaseEnd, Levels, LevelSlots, LevelStart, Controls, Letter,
    LevelSummary /* between-level report card */,
    Credits /* FECreditsPage after the end-game folio */,
    Quidditch /* FEQuidMatchPage: broomstick practice (the league maps are not ported) */ };
enum class FrontAction { None, NewGame, Continue, StoryDone, SaveMenu, SkipScene, Resume, BeginLevel, StartSelectedLevel,
    ContinueTravel /* LevelSummary dismissed; travel to level_ui.summary.to_map */,
    InterludeNext /* trigger on a map interlude's page */,
    StartBroomPractice /* FEQuidMatchPage StartPracticeButton: Lev_Tut2, PM_MenuDirect */,
    EndGameNext /* trigger or B on the end-game folio or credits (flow::FrontendFlow::Input) */,
    RecenterView /* a row of the VR menu */, SkipLevel /* the same, after its second press */ };
struct FrontQuad {
    float x=0,y=0,w=0,h=0,u=0,v=0,uw=1,vh=1;
    std::uint32_t texture=0, tint=0xffffff;
};
// Bars drawn as "portrait 97 px, then f*(USize-97)"; the lesson's authored hoops.
inline constexpr unsigned kHudBarPixels=159,kBroomHudHoops=82;
inline unsigned HudBarPixels(float fill){return std::isfinite(fill)?static_cast<unsigned>(std::lround(std::clamp(fill,0.F,1.F)*float(kHudBarPixels))):0U;}
// DrawFluffyEnemyHealth crops (USize-HeadWidth)*Health+HeadWidth, HeadWidth 38.
inline constexpr unsigned kFluffyBarHeadWidth=38;
inline unsigned FluffyBarPixelSpan(float bar_size){return bar_size>kFluffyBarHeadWidth?static_cast<unsigned>(bar_size)-kFluffyBarHeadWidth:0U;}
inline unsigned FluffyBarPixels(float fill,float bar_size){
    const float f=std::isfinite(fill)?std::clamp(fill,0.F,1.F):0.F;return static_cast<unsigned>(std::lround(f*float(FluffyBarPixelSpan(bar_size))));}
// The "slot" of a menu-direct broomstick practice: a real session that never
// writes a save bank, so practising cannot replace a campaign game.
inline constexpr unsigned kPracticeSlot=3;
class QuestFrontEnd {
public:
    FrontAssets assets;
    std::filesystem::path saves;
    FrontScreen screen=FrontScreen::Main;
    FrontScreen paused=FrontScreen::Game;
    unsigned selection=0, slot=0, page=0;
    unsigned selected_map=0;
    std::vector<int> refresh_rates;
    unsigned card_page=0;
    int folio_selected=-1; // FEFolioPage.SelectedCardID as a folio slot; -1 shows no card
    unsigned controls_page=0; // Help navigation must not change the story page.
    float page_time=0;
    bool page_voice_started=false;
    std::array<bool,3> occupied{};
    bool practice_unlocked=false; // UnlockQuidditch("Broom"): some save has passed the lesson.
    ProgressSave progress;
    VrSettings vr;
    FrontScreen vr_return=FrontScreen::Game;
    unsigned vr_return_selection=0;
    bool vr_save_failed=false;
    bool debug_pinned=false; // Transient overlay, never written to a save.
    // The VR menu (quest_vr_menu.cpp). `selection` is the row on vr_page.
    vrmenu::Page vr_page=vrmenu::Page::Root;
    std::array<unsigned,vrmenu::kPageCount> vr_rows{}; // the row last used on every page
    bool skip_armed=false; // SKIP THIS LEVEL was pressed once
    bool on_broom=false; // in flight, set every frame: the VR menu stands in the air and would be left behind
    unsigned SkipTarget() const;
    unsigned voice_status=0;
    bool vr_has_xy=true; // name the X and Y buttons at the bottom
    PerformanceSnapshot performance;
    FrontAction VrInput(const vrmenu::Input& input);
    vrpanel::View VrView() const; // also the pinned performance panel
    levels::LevelSelectState level_ui; // page, unlocks, entry and summary.
    // show the between-level summary for an exit to `to_map`.
    void ShowLevelSummary(unsigned to_map);
    void ToggleVrMenu();
    void ShowNotice(bool finished);
    // FEBook.EndGame: the folio (wizard cards) then FECreditsPage, then MAIN.
    // The scene's flow::FrontendFlow decides the stage; these only present it.
    bool end_game_folio=false,end_game_secret_card=false;
    float credits_time=0;
    void ShowEndGameFolio(bool secret_card);
    void ShowCredits();
    void FinishEndGame();
    // Status 4 reads "SAY <word>"; the other statuses are the same for every spell.
    std::vector<FrontQuad> VoiceAimQuads(unsigned status, std::string_view word="FLIPENDO") const;
    std::string message;
    // Shown as live text on the main menu until the player enters a game, so
    // a failed level can be reported without device logs.
    std::string error_notice;
    void ShowError(std::string text);
    void RefreshSlots();
    FrontAction Input(float move_y,bool confirm,bool back,float move_x=0);
    FrontAction TickStory(float seconds,float voice_duration);
    void BeginStory(unsigned first_page);
    // A map interlude's page: the scene's flow::FrontendFlow owns the clock and
    // progress.page/phase stay those of the running game.
    bool story_interlude=false;
    void ShowInterludePage(unsigned index);
    void BeginGame();
    bool Save();
    bool Visible() const {return screen!=FrontScreen::Game;}
    bool VrPanel() const {return screen==FrontScreen::Vr||screen==FrontScreen::Debug||screen==FrontScreen::Controls;}
    bool DemoNotice() const {return screen==FrontScreen::Welcome||screen==FrontScreen::ReleaseEnd;}
    bool FloatingPanel() const {return VrPanel()||DemoNotice()||screen==FrontScreen::LevelSummary;}
    bool WorldVisible() const {return screen==FrontScreen::Game||DemoNotice()||screen==FrontScreen::LevelSummary||(VrPanel()&&(vr_return==FrontScreen::Game||vr_return==FrontScreen::Welcome||vr_return==FrontScreen::ReleaseEnd));}
    bool PausesWorld() const {return !(screen==FrontScreen::Game||(VrPanel()&&vr_return==FrontScreen::Game&&!on_broom));}
    bool PausesAudio() const {
        const auto underlying=VrPanel()?vr_return:screen;
        return underlying==FrontScreen::Pause||underlying==FrontScreen::Cards||underlying==FrontScreen::Report;
    }
    std::vector<FrontQuad> Quads(bool include_report_values=true) const;
    unsigned ReportValue(unsigned field) const;
    std::vector<FrontQuad> ReportDigitQuads(unsigned digit,unsigned field,unsigned place) const;
    std::vector<FrontQuad> ReportSandQuads(unsigned fill_pixels,unsigned house) const;
    std::vector<FrontQuad> FolioCardQuads(unsigned card_index) const;
    // FEFolioPage: the 256x256 card with its biography, and the locked Harry card text.
    std::vector<FrontQuad> FolioLargeQuads(unsigned card_index) const;
    std::vector<FrontQuad> FolioObjectiveQuads() const;
    std::uint32_t FolioMask() const;                       // owned cards, one bit per folio slot
    std::vector<std::string> FolioOverlayKeys() const;     // drawn over the Cards page, in order
    std::vector<std::pair<std::string,std::vector<FrontQuad>>> FolioBakes() const;
    std::vector<FrontQuad> BeanCounterQuads(unsigned count) const;
    std::vector<FrontQuad> HousePointQuads(int digit=-1,unsigned place=0,unsigned digits=1) const;
    std::vector<FrontQuad> ChallengeStarQuads(unsigned count,bool report=false) const;
    std::vector<FrontQuad> PeevesHealthQuads(unsigned hits_left,bool active) const;
    std::vector<FrontQuad> MalfoyHealthQuads(unsigned hits_left,bool active) const;
    // Fluffy's three head bars: slot 0 left (GetSpecialHealth(2)), 1 centre, 2 right.
    std::vector<FrontQuad> FluffyBarEmptyQuads(unsigned bar) const;
    std::vector<FrontQuad> FluffyBarQuads(unsigned bar,unsigned fill_pixels,bool asleep) const;
    // BroomHud.DrawHoopBar with HPMenu.KeyBar at `percent` (0..100).
    std::vector<FrontQuad> KeyBarQuads(unsigned percent) const;
    // Every level HUD element this row draws, by its baked key: see LevelHudBakes.
    std::vector<std::pair<std::string,std::vector<FrontQuad>>> LevelHudBakes() const;
    std::vector<FrontQuad> HudQuads(unsigned count,bool show_beans) const;
    std::vector<FrontQuad> StarPickupQuads(unsigned count) const;
    std::vector<FrontQuad> PlaqueCounterQuads(std::uint32_t icon,float x,unsigned count) const;
    std::vector<FrontQuad> LessonQuads(unsigned passes,bool ready) const;
    // One centred, shadowed HUD popup line (basewarning).
    std::vector<FrontQuad> PopupQuads(std::string_view text) const;
    std::string DrawKey() const;
private:
    bool confirm_down_=false,back_down_=false,stick_down_=false;
    bool horizontal_down_=false;
    vrmenu::Navigation vr_navigation;
    void OpenVrPage(vrmenu::Page page);
};
inline constexpr std::size_t kErrorNoticeColumns=54;
inline constexpr std::size_t kErrorNoticeLines=12;
// Header plus the upper-case notice wrapped for the main-menu font; long
// tokens are split and overflow ends with "...".
std::vector<std::string> ErrorNoticeLines(std::string_view text);
} // namespace hpvr::quest
