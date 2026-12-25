#pragma once
// Non-gameplay campaign flow: front-end travel targets (startup.unr / Entry.unr), the per-map
// loading screen (HPConsole.DrawLevelInfo), generic story books (TriggerGotoStoryBook,
// FEStoryBookPage) and the end game after Lev5_Final / Snapes_Office (FEBook.EndGame -> folio ->
// FECreditsPage -> main menu).
//
// Everything here is portable and owns no GPU or audio state. Owned strings,
// textures and voices are read from the player's installation at run time;
// only counts and layout constants verified against the retail scripts are
// compiled in.
#include "hpvr/hp1_gesture.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/quest_maps.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::flow {

// ---------------------------------------------------------------------------
// Travel targets
// ---------------------------------------------------------------------------
enum class TravelDestination : std::uint8_t {
    campaign_map, // A row of the campaign table (the caller still checks IsReachableQuestMap).
    front_end,    // startup.unr (Default.ini LocalMap) or Entry.unr: return to the main menu.
    missing,      // Not a known map (Default.ini Map=autoplay.unr does not exist).
};
struct TravelTarget {
    TravelDestination destination=TravelDestination::missing;
    const QuestMapDescriptor* map=nullptr;
    std::string stem;
};
// "startup.unr", "Startup", "Maps/Entry.unr" -> front_end; "snapes_office.unr"
// -> campaign_map when the table declares it, otherwise missing.
TravelTarget ClassifyTravelStem(std::string_view name);
constexpr bool IsFrontEndStem(std::string_view stem){return stem=="startup"||stem=="entry";}

// ---------------------------------------------------------------------------
// Owned .int strings (Localize). Sections and keys are case-folded.
// ---------------------------------------------------------------------------
using IniSections=std::map<std::string,std::map<std::string,std::string>>;
IniSections ParseIniStrings(std::string_view text);
bool LoadIniStrings(const std::filesystem::path& file,IniSections* out,std::string* error=nullptr);
// Localize(section,key,package) without the "<?...?>" placeholder: empty when missing.
std::string Localize(const IniSections& strings,std::string_view section,std::string_view key);

// ---------------------------------------------------------------------------
// Loading screen: HPConsole.DrawLevelInfo(Canvas, URL)
// ---------------------------------------------------------------------------
struct LevelInfoStrings { IniSections dobby, menu, pickup; };
// system/Dobby.int, system/hpmenu.int and system/pickup.int.
bool LoadLevelInfoStrings(const std::filesystem::path& root,LevelInfoStrings* out,std::string* error=nullptr);
struct LevelInfoText {
    std::string stem;      // URL up to the first '.', folded ("lev2_inc_a").
    std::string index;     // Dobby n_<stem> ("09"); empty for an unknown map.
    std::string title;     // hpmenu [text] level_name_<index>.
    std::string objective; // hpmenu [text] objective_<index>.
    std::string cards;     // Pickup find_wizard_text_0<C> (hub flow, C > 0).
    std::string secrets;   // Pickup find_secret_text_0<S> (hub flow, S > 0).
};
// hub_flow: HPConsole.bInHubFlow (story travel); false for level select and
// the quidditch league, which hide the secret counts.
LevelInfoText ResolveLevelInfo(const LevelInfoStrings& strings,std::string_view url,bool hub_flow);
inline constexpr unsigned kLevelInfoWidth=640,kLevelInfoHeight=480;
// 6 owned 256x256 RGBA tiles (HPMenu.u HPLevelInfoBackground1..6) composed as
// retail (3x2, clipped to 640x480) plus centred black text in the parchment
// clip window [0.15, 0.85] x width. Returns 640x480 RGBA, alpha 255.
std::vector<std::uint8_t> ComposeLevelInfoScreen(const std::array<std::vector<std::uint8_t>,6>& tiles,const LevelInfoText& text);
bool LoadLevelInfoTiles(const std::filesystem::path& root,std::array<std::vector<std::uint8_t>,6>* out,std::string* error=nullptr);
// Convenience: tiles + strings + composition. Empty on failure.
std::vector<std::uint8_t> BuildLevelInfoScreen(const std::filesystem::path& root,std::string_view url,bool hub_flow,std::string* error=nullptr);
// Words wrapped to at most `columns` glyphs (upper-cased, Latin-1 folded to ASCII).
std::vector<std::string> WrapGlyphText(std::string_view text,std::size_t columns);
// Upper-case ASCII for the 5x7 glyph font; Latin-1 letters lose their accents.
std::string GlyphText(std::string_view text);

// ---------------------------------------------------------------------------
// Story books (FEStoryBookPage)
// ---------------------------------------------------------------------------
inline constexpr unsigned kStoryBookCount=17;
inline constexpr unsigned kOpeningStoryBook=3;
inline constexpr unsigned kEndOfYearStoryBook=6;
inline constexpr unsigned kCreditsStoryBook=16; // CREDITS_STORY_BOOK: DoStoryBookInterlude -> EndGame.
// FEStoryBookPage.NumStoryPages; 7, 8, 10, 11 and 12 are "not used".
inline constexpr std::array<unsigned,kStoryBookCount> kRetailStoryPageCounts{2,1,1,14,8,6,13,0,0,1,0,0,0,8,1,1,1};
constexpr bool IsStoryBookUsed(unsigned book){return book<kStoryBookCount&&kRetailStoryPageCounts[book]>0;}
// FEChapterPage levSelectButtonsDef[10..21]: chapter replays, the last entry
// is "Credits" (FEBook.ShowCredits, no folio).
inline constexpr std::array<unsigned,12> kChapterMenuBooks{0,1,2,3,4,5,6,9,13,14,15,16};
inline constexpr float kStoryMinTimeOnPage=2.0F;  // _MinTimeOnPage.
inline constexpr float kStoryDefaultPageTime=6.0F;// _PageTimer without a voice.
inline constexpr float kStoryVoiceDelay=kStoryMinTimeOnPage-0.1F; // _StartSoundTimer, in ticks of kStoryVoiceTickStep.
// FEStoryBookPage.tick subtracts fmin(0.1, TimeSeconds - _LastLevelTime) and
// _LastLevelTime is never assigned, so every tick counts as 0.1 s.
inline constexpr float kStoryVoiceTickStep=0.1F;
inline constexpr unsigned kSecretCardBeans=250,kSecretCardCards=24,kSecretCardId=100;

struct StoryBookPageName { std::string graphic, dialog; };
// BookPages<book> from the owned HPMenu.u FEStoryBookPage defaults, validated
// against kRetailStoryPageCounts. Book 16 is the credits book (TempCredits0_).
bool LoadStoryBookNames(const std::filesystem::path& root,unsigned book,std::vector<StoryBookPageName>* out,std::string* error=nullptr);
// StoryPage::tiles value for a picture the owned StoryBookTest.utx does not
// contain (retail draws nothing there). Only books 3 and 6 have pictures.
inline constexpr std::uint32_t kMissingStoryTile=0xffffffffU;
// Appends the book's StoryBookTest tiles to assets->textures (shared with
// tiles already loaded, e.g. the opening book) and returns its pages with
// subtitles (hpdialog.int) and voices (AllDialog.uax). Not for book 16.
bool LoadStoryBook(const std::filesystem::path& root,unsigned book,FrontAssets* assets,std::vector<StoryPage>* pages,std::string* error=nullptr);

enum class StoryBookOutcome : std::uint8_t {
    none,
    page_turned,
    send_event,      // Close the book and TriggerEvent(done_event) (map interlude).
    resume_game,     // A map interlude without TriggerToSendWhenDone (RunURL("") = no travel).
    chapter_menu,    // A chapter-menu replay ends on the chapter page.
    end_game,        // Book 16: FEBook.EndGame instead of a book.
};
// Harry's travel inventory the book-6 branch reads.
struct StoryBookInventory { unsigned beans=0, cards=0; };
class StoryBookInterlude {
public:
    // voice_seconds[i] <= 0: page i has no voice (6 s page). Returns end_game
    // for book 16 (nothing is shown) and none otherwise.
    StoryBookOutcome Begin(unsigned book,std::vector<std::string> dialogs,std::vector<float> voice_seconds,
                           std::string done_event={},bool from_chapter_menu=false);
    // Advances the page clock; at the page time turns the page (GotoNextPage)
    // or finishes. award_secret_card is set once when the book-6 branch
    // grants card 100 (baseHarry.addcard(100)).
    StoryBookOutcome Tick(float seconds,const StoryBookInventory& inventory);
    // Explicit page skip (trigger): honoured after the 2 s minimum on a page.
    bool SkipPage();
    // Pause menu "skip story": finishes now, still applying the book-6 branch.
    StoryBookOutcome SkipBook(const StoryBookInventory& inventory);
    // True once per page when it has a voice, after about 19-20 Tick calls
    // (a fixed 0.1 per tick off kStoryVoiceDelay), not after 1.9 s of real time.
    bool ConsumeVoiceStart();
    bool active() const {return active_;}
    unsigned book() const {return book_;}
    unsigned page() const {return page_;}
    unsigned page_count() const {return static_cast<unsigned>(dialogs_.size());}
    float page_time() const {return time_;}
    float page_timer() const {return timer_;}
    const std::string& done_event() const {return done_;}
    bool award_secret_card=false;
private:
    StoryBookOutcome Finish();
    void OpenPage(unsigned page);
    StoryBookOutcome NextPage(const StoryBookInventory& inventory);
    std::vector<std::string> dialogs_;
    std::vector<float> voices_;
    std::string done_;
    unsigned book_=0,page_=0;
    float time_=0,timer_=kStoryDefaultPageTime,voice_countdown_=kStoryVoiceDelay;
    bool active_=false,chapter_=false,voice_pending_=false;
};
// Theater-panel quads of the current page: paper, the 2x2 picture at
// (92,42), the subtitle box and the page counter.
std::vector<FrontQuad> StoryBookQuads(const FrontAssets& assets,const std::vector<StoryPage>& pages,const StoryBookInterlude& book);

// TriggerGotoStoryBook actors of a map census.
struct StoryBookRelay {
    std::int32_t actor_reference=0;
    std::string tag, done_event; // folded
    unsigned book=0;
    bool touch=true;             // bCollideActors (Trigger default true).
};
std::vector<StoryBookRelay> FindStoryBookRelays(const wand::Hp1ActorVisualCensus& census);

// ---------------------------------------------------------------------------
// Ending maps and the front-end backdrop
// ---------------------------------------------------------------------------
struct EndingMapPlan {
    bool ok=false;
    std::string error;
    std::int32_t entry_cutscene=0;  // The bLevelLoadStarts CutScene (Snapes_Office StartScene).
    std::int32_t credits_relay=0;   // TriggerGotoStoryBook with StoryBookIdx 16.
    std::int32_t front_end_exit=0;  // TriggerChangeLevel to startup.unr (never reached in retail).
    std::string credits_tag;        // "gotocreditsstorybook"
    bool spectator=true;            // No player control: Harry is parked off stage.
};
// Validates a cutscene-only ending map such as Snapes_Office: one level-load
// cutscene, one book-16 relay whose done event names a TriggerChangeLevel to
// the front end.
EndingMapPlan InspectEndingMap(const wand::Hp1ActorVisualCensus& census);
// startup.unr: a LOGO backdrop whose only logic is a level-load CutScene
// whose casts only Capture. HPVR shows its own theater instead of loading it.
bool IsFrontEndBackdrop(const wand::Hp1ActorVisualCensus& census);

// ---------------------------------------------------------------------------
// End game: FEBook.EndGame -> folio -> FECreditsPage -> MAIN
// ---------------------------------------------------------------------------
using CreditLine=FrontCreditLine;  // declared in quest_frontend.h (FrontAssets::credits)
// system/hpcredits.int [all] CREDITS_0.. up to the "/Q" terminator. "/b" =
// bold heading, "" = blank line. Fails when the terminator is missing.
bool LoadCredits(const std::filesystem::path& root,std::vector<CreditLine>* out,std::string* error=nullptr);
std::vector<CreditLine> ParseCredits(const IniSections& strings,std::string* error=nullptr);
struct CreditsLayout {
    // HPCreditsControl window inside the 640x480 page.
    float x=50,y=10,width=540,height=460;
    float speed=30;               // Pixels per second (TimeSeconds * 30).
    float line_height=18,bold_line_height=22;
    float scale=2,bold_scale=2.5F;
};
struct PlacedCredit { std::size_t line=0; float y=0; };
// Lines intersecting the window at `seconds` into one pass (window coordinates).
std::vector<PlacedCredit> VisibleCredits(const std::vector<CreditLine>& lines,float seconds,const CreditsLayout& layout={});
// One full pass: from the first line entering at the bottom to the last leaving the top.
float CreditsPassSeconds(const std::vector<CreditLine>& lines,const CreditsLayout& layout={});
std::vector<FrontQuad> CreditsQuads(const FrontAssets& assets,const std::vector<CreditLine>& lines,float seconds,const CreditsLayout& layout={});

enum class EndGameStage : std::uint8_t { inactive, folio, credits, finished };
class EndGameFlow {
public:
    // bInEndGame; saves disabled (SetSelectedSlot(-1)); folio page 6; card 100
    // selected when Harry owns every wizard card (25).
    void Begin(std::uint32_t earned_cards);
    // Folio: B (Escape) or trigger -> credits. Credits: B / trigger (Escape /
    // Space) -> finished. Returns the stage after the input.
    EndGameStage Input(bool confirm,bool back);
    // Credits finish on their own after one full pass (retail loops until a key).
    EndGameStage Tick(float seconds,float credits_pass_seconds);
    EndGameStage stage() const {return stage_;}
    bool saves_disabled() const {return stage_!=EndGameStage::inactive;}
    unsigned folio_page() const {return 6;}
    bool secret_card_selected() const {return secret_;}
    float credits_time() const {return credits_time_;}
    void Reset(){*this={};}
private:
    EndGameStage stage_=EndGameStage::inactive;
    bool secret_=false;
    float credits_time_=0;
};

// ---------------------------------------------------------------------------
// Controller: one place the scene runtime forwards story-book effects, input,
// time and travel to. It returns commands; it never touches GPU, audio or saves.
// ---------------------------------------------------------------------------
enum class FlowAction : std::uint8_t {
    start_page_voice,    // Play pages[page].voice now (about 20 ticks after the page opened).
    page_turned,         // Redraw the theater panel.
    award_secret_card,   // progress.earned_cards |= CardMask(100) (book 6, 250 beans + 24 cards).
    complete_relay,      // MapEventGraph::CompleteStoryBook(relay): sends TriggerToSendWhenDone.
    resume_game,         // Close the panel and return to play.
    begin_end_game,      // FEBook.EndGame: saves off, show folio page 6 (card 100 when selected).
    show_credits,        // FECreditsPage.
    return_to_main_menu, // MAIN: end of the credits, or travel to startup.unr / Entry.unr.
    reject_travel,       // A missing map (autoplay.unr): keep the current map, report the error.
};
struct FlowCommand {
    FlowAction action{};
    std::int32_t relay=0;
    unsigned book=0, page=0;
};
// numBeans and getNumCards() for the book-6 branch.
StoryBookInventory InventoryOf(const ProgressSave& progress,unsigned beans_collected_on_this_map);
class FrontendFlow {
public:
    enum class Mode : std::uint8_t { idle, story_book, end_game };
    // A MapEventKind::story_book effect (book = std::stoul(asset_path)).
    // voice_seconds[i] <= 0 marks a page without a voice.
    std::vector<FlowCommand> OnStoryBook(std::int32_t relay,unsigned book,std::vector<std::string> dialogs,
                                         std::vector<float> voice_seconds,const ProgressSave& progress);
    std::vector<FlowCommand> Tick(float seconds,const StoryBookInventory& inventory,float credits_pass_seconds);
    // Story book: trigger skips the page (after 2 s), B skips the book. End game: either advances.
    std::vector<FlowCommand> Input(bool confirm,bool back,const StoryBookInventory& inventory);
    // Every ChangeLevel / TriggerChangeLevel stem passes here before the campaign travel.
    std::vector<FlowCommand> OnTravel(std::string_view stem);
    Mode mode() const {return mode_;}
    bool PausesWorld() const {return mode_!=Mode::idle;}
    bool SavesDisabled() const {return end_.saves_disabled();}
    const StoryBookInterlude& book() const {return book_;}
    const EndGameFlow& end_game() const {return end_;}
    std::int32_t relay() const {return relay_;}
private:
    std::vector<FlowCommand> Close(StoryBookOutcome outcome);
    std::vector<FlowCommand> AfterStoryStep(StoryBookOutcome outcome);
    void BeginEndGame(std::uint32_t earned_cards,std::vector<FlowCommand>& out);
    StoryBookInterlude book_;
    EndGameFlow end_;
    Mode mode_=Mode::idle;
    std::int32_t relay_=0;
    std::uint32_t cards_=0;
};

} // namespace hpvr::quest::flow
