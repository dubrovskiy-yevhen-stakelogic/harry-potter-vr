// Non-gameplay flow: front-end travel targets, loading
// screens, generic story books, the TriggerGotoStoryBook interlude hook,
// Snapes_Office / startup checks and the end game (folio, credits).
// argv[1] (or HPVR_TEST_HP1_DATA_ROOT) = owned game root adds retail checks.
#include "hpvr/quest_frontend_flow.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_map_events.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>

using namespace hpvr::quest;
using namespace hpvr::quest::flow;
using namespace hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
Hp1ClassDefaultProperty Text(std::string name,std::string value,std::int64_t index=-1){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=6;p.text_value=std::move(value);p.text_value_serialized=true;p.array_index=index;return p;
}
Hp1ClassDefaultProperty Integer(std::string name,std::uint32_t bits){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=2;
    for(unsigned i=0;i<4;++i)p.value.push_back(static_cast<std::uint8_t>(bits>>(i*8U)));return p;
}
Hp1ClassDefaultProperty Flag(std::string name,bool value){
    Hp1ClassDefaultProperty p;p.name=std::move(name);p.kind=3;p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string tag){
    Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name="Object"+std::to_string(ref);
    a.tag=std::move(tag);a.tag_serialized=!a.tag.empty();return a;
}

void TravelTests(){
    Check(ClassifyTravelStem("startup.unr").destination==TravelDestination::front_end,"startup.unr returns to the front end");
    Check(ClassifyTravelStem("Maps/Entry.unr").destination==TravelDestination::front_end,"Entry.unr is the engine entry level");
    Check(ClassifyTravelStem("Startup").destination==TravelDestination::front_end,"case-insensitive LocalMap");
    Check(ClassifyTravelStem("autoplay.unr").destination==TravelDestination::missing,"Default.ini Map=autoplay.unr does not exist");
    const auto inc=ClassifyTravelStem("Lev2_Inc_A");
    Check(inc.destination==TravelDestination::campaign_map&&inc.map&&inc.map->id==6&&inc.stem=="lev2_inc_a","campaign maps resolve through the table");
    Check(IsFrontEndStem("startup")&&!IsFrontEndStem("lev_tut1"),"front-end stems");
}

constexpr const char* kDobby="[text]\r\nn_lev_tut1=01\r\nn_lev2_fire1=16\r\nn_snapes_office=38\r\nn_lev5_final=36\r\n"
    "secret_lev_tut1=1/0/\r\nsecret_lev2_fire1=2/8/\r\nsecret_snapes_office=0/0/\r\n";
constexpr const char* kMenu="[help]\r\nlevel_name_01=\r\n[text]\r\nobjective_01=Attend class.\r\nlevel_name_01=Hogwarts Main Entrance\r\n"
    "level_name_16=Fire Seed Caves\r\nobjective_16=Collect the Fireseeds.\r\nlevel_name_38=The End\r\nlevel_name_36=The Final Encounter\r\n"
    "objective_36=Stop Quirrell from reaching the Sorcerer's Stone.\r\n";
constexpr const char* kPickup="[all]\r\nfind_wizard_text_01=Find 1 secret Wizard Card\r\nfind_wizard_text_02=Find 2 secret Wizard Cards\r\n"
    "find_secret_text_08=Find 8 secret areas\r\n";

void IniAndLevelInfoTests(){
    const auto menu=ParseIniStrings(kMenu);
    Check(Localize(menu,"TEXT","Level_Name_01")=="Hogwarts Main Entrance","sections and keys fold; [help] duplicates are separate");
    Check(Localize(menu,"help","level_name_01").empty()&&Localize(menu,"text","missing").empty(),"missing keys are empty");
    LevelInfoStrings s{ParseIniStrings(kDobby),menu,ParseIniStrings(kPickup)};
    auto info=ResolveLevelInfo(s,"Lev_Tut1.unr?Game=x",true);
    Check(info.stem=="lev_tut1"&&info.index=="01"&&info.title=="Hogwarts Main Entrance"&&info.objective=="Attend class.","URL cut at the first dot");
    Check(info.cards=="Find 1 secret Wizard Card"&&info.secrets.empty(),"secret 1/0/ shows one card and no secret line");
    info=ResolveLevelInfo(s,"Lev2_fire1.unr",true);
    Check(info.cards=="Find 2 secret Wizard Cards"&&info.secrets=="Find 8 secret areas","Mid(text,2,1): fire1 2/8/");
    info=ResolveLevelInfo(s,"Lev2_fire1.unr",false);
    Check(info.cards.empty()&&info.secrets.empty()&&!info.title.empty(),"level select (not hub flow) hides secret counts");
    info=ResolveLevelInfo(s,"snapes_office.unr",true);
    Check(info.title=="The End"&&info.objective.empty()&&info.cards.empty(),"Snapes_Office has no objective_38");
    info=ResolveLevelInfo(s,"unknown.unr",true);
    Check(info.index.empty()&&info.title.empty(),"an unknown map draws only the parchment");
    // Composition: parchment tiles + black centred text in the clip window.
    std::array<std::vector<std::uint8_t>,6> tiles;
    for(unsigned t=0;t<6;++t){tiles[t].assign(256*256*4,0);for(std::size_t i=0;i<tiles[t].size();i+=4){tiles[t][i]=std::uint8_t(200+t);tiles[t][i+1]=180;tiles[t][i+2]=120;tiles[t][i+3]=255;}}
    const auto screen=ComposeLevelInfoScreen(tiles,ResolveLevelInfo(s,"Lev5_Final.unr",true));
    Check(screen.size()==640*480*4,"640x480 RGBA");
    const auto at=[&](unsigned x,unsigned y){return (std::size_t(y)*640+x)*4;};
    Check(screen[at(10,10)]==200&&screen[at(300,10)]==201&&screen[at(600,300)]==205,"3x2 tiles clipped to 640x480");
    unsigned black=0,outside=0,title_rows=0;
    for(unsigned y=0;y<480;++y)for(unsigned x=0;x<640;++x){
        const auto p=at(x,y);if(screen[p+3]!=255)throw std::runtime_error("opaque");
        if(screen[p]==0&&screen[p+1]==0&&screen[p+2]==0){++black;if(x<96||x>=544)++outside;if(y>=120&&y<180)++title_rows;}
    }
    Check(black>500&&outside==0&&title_rows>100,"title and objective inside the parchment clip window");
    const auto empty=ComposeLevelInfoScreen(tiles,{});
    Check(std::ranges::none_of(std::vector<std::size_t>{at(320,130),at(320,250)},[&](auto p){return empty[p]==0;}),"no text without strings");
    // Glyph text.
    Check(GlyphText("Sorcerer's Stone")=="SORCERER'S STONE"&&GlyphText("\xc9tienne")=="ETIENNE","upper case, Latin-1 folded");
    const auto wrapped=WrapGlyphText("Quidditch Match: Gryffindor vs. Slytherin",24);
    Check(wrapped.size()==2&&wrapped[0]=="QUIDDITCH MATCH:"&&std::ranges::all_of(wrapped,[](const auto& l){return l.size()<=24;}),"titles wrap by words");
    Check(WrapGlyphText(std::string(30,'X'),10).size()==3,"long tokens split");
}

void InterludeTests(){
    StoryBookInterlude book;
    Check(std::ranges::all_of(kChapterMenuBooks,[](unsigned b){return IsStoryBookUsed(b);})&&kChapterMenuBooks.back()==kCreditsStoryBook,"chapter menu lists every used book, credits last");
    Check(book.Begin(16,{"x"},{},"ChangeLevel")==StoryBookOutcome::end_game&&!book.active(),"book 16 is the end game");
    Check(book.Begin(7,{"x"},{})==StoryBookOutcome::none&&!book.active(),"unused books do not open");
    // Book 6: 13 pages with StoryBook31 on page 2.
    const std::vector<std::string> six{"StoryBook29","StoryBook30","StoryBook31","StoryBook44","StoryBook45","StoryBook46",
        "StoryBook34","StoryBook35","StoryBook37","StoryBook38","StoryBook39","StoryBook40","StoryBook41"};
    std::vector<float> voices(13,3.0F);voices[1]=0;
    Check(book.Begin(6,six,voices,"ChangeLevel")==StoryBookOutcome::none&&book.active()&&book.page_count()==13,"book 6 opens");
    Check(book.done_event()=="changelevel","done event folds");
    Check(std::abs(book.page_timer()-6.0F)<1e-5F,"voice page: min 2 + 3 + 1 = 6 s");
    const StoryBookInventory poor{100,10},rich{250,24};
    // _StartSoundTimer loses a fixed 0.1 per tick (_LastLevelTime is never
    // assigned), so at 90 Hz the voice starts after 19-20 ticks, about 0.2 s.
    unsigned ticks=0,voice_tick=0;
    while(book.Tick(1.0F/90.0F,poor)==StoryBookOutcome::none){
        ++ticks;
        if(book.ConsumeVoiceStart()){Check(voice_tick==0&&!book.ConsumeVoiceStart(),"voice starts once");voice_tick=ticks;}
        if(book.page_time()>10)throw std::runtime_error("page timer");
    }
    Check(voice_tick>=19&&voice_tick<=20,"voice starts on the 19th-20th tick, not at 1.9 s");
    Check(ticks+1>=539&&ticks+1<=541,"the page timer runs on real time (6 s at 90 Hz)");
    // Long frames: the countdown still counts ticks; the page clock is not clamped.
    {
        StoryBookInterlude slow;(void)slow.Begin(6,six,voices,"ChangeLevel");
        unsigned n=0,started=0;
        while(slow.page()==0&&n<100){(void)slow.Tick(0.25F,poor);++n;if(slow.page()==0&&slow.ConsumeVoiceStart())started=n;}
        Check(n==24&&started>=19&&started<=20,"at 4 Hz the voice waits 19-20 ticks (~5 s) and the 6 s page turns after 24 ticks");
    }
    Check(book.page()==1&&!book.ConsumeVoiceStart(),"page turns at the timer; a silent page has no voice");
    Check(std::abs(book.page_timer()-kStoryDefaultPageTime)<1e-5F,"silent page lasts 6 s");
    Check(!book.SkipPage(),"no skip before the 2 s minimum");
    for(unsigned i=0;i<45;++i)(void)book.Tick(0.05F,poor);
    Check(book.SkipPage()&&book.Tick(0.0F,poor)==StoryBookOutcome::page_turned&&book.page()==2,"explicit skip after the minimum");
    (void)book.SkipPage();
    for(unsigned i=0;i<100&&book.page()==2;++i)(void)book.Tick(0.1F,poor);
    Check(book.page()==6&&!book.award_secret_card,"without 250 beans and 24 cards StoryBook31 jumps 4 pages");
    StoryBookOutcome last=StoryBookOutcome::none;
    for(unsigned i=0;i<2000&&book.active();++i)last=book.Tick(0.1F,poor);
    Check(last==StoryBookOutcome::send_event&&!book.active(),"book ends by sending TriggerToSendWhenDone");
    book.Begin(6,six,voices,"ChangeLevel");
    for(unsigned i=0;i<1000&&book.page()<3;++i)(void)book.Tick(0.1F,rich);
    Check(book.page()==3&&book.award_secret_card,"250 beans and 24 cards: card 100, then the secret pages");
    book.Begin(6,six,voices,"ChangeLevel");
    Check(book.SkipBook(rich)==StoryBookOutcome::send_event&&book.award_secret_card,"skipping the book keeps the secret card");
    book.Begin(2,{"storybook_new_3"},{},"");
    for(unsigned i=0;i<100&&book.active();++i)last=book.Tick(0.1F,poor);
    Check(last==StoryBookOutcome::resume_game,"no done event: resume");
    book.Begin(4,{"a","b"},{},"",true);
    Check(book.SkipBook(poor)==StoryBookOutcome::chapter_menu,"chapter replay ends on the chapter page");
    Check(book.Tick(1.0F,poor)==StoryBookOutcome::none,"inactive book does nothing");
    book.Begin(9,{"storybook_new_5"},{},"None");
    Check(book.done_event().empty(),"'None' is no event");
    // Quads.
    FrontAssets assets;assets.font=1;assets.white=2;for(unsigned i=0;i<6;++i)assets.paper[i]=10+i;
    std::vector<StoryPage> pages(1);pages[0].tiles={20,21,22,23};pages[0].subtitle="Harry woke in the hospital wing.";
    const auto quads=StoryBookQuads(assets,pages,book);
    Check(quads.size()>12&&quads[0].texture==10&&quads[6].texture==20&&quads[6].x==92&&quads[6].y==42,"paper then picture at (92,42)");
}

void RelayAndGraphTests(){
    Hp1ActorVisualCensus census;census.status=Hp1ProfileStatus::ok;
    auto book=Actor(1,"HarryPotter.TriggerGotoStoryBook","ReallyGotoStoryBook");
    book.serialized_properties={Text("TriggerToSendWhenDone","ChangeLevel"),Integer("StoryBookIdx",6),Flag("bCollideActors",false)};
    auto credits=Actor(2,"HarryPotter.TriggerGotoStoryBook","GotoCreditsStoryBook");
    credits.serialized_properties={Text("TriggerToSendWhenDone","ChangeLevel"),Integer("StoryBookIdx",16),Flag("bCollideActors",false)};
    auto change=Actor(3,"HPBase.TriggerChangeLevel","ChangeLevel");
    change.serialized_properties={Text("NewMapName","snapes_office.unr"),Flag("bCollideActors",false)};
    census.actors={book,credits,change};
    const auto relays=FindStoryBookRelays(census);
    Check(relays.size()==2&&relays[0].book==6&&relays[0].tag=="reallygotostorybook"&&relays[0].done_event=="changelevel"&&!relays[0].touch,"relays parse");
    Check(relays[1].book==16,"credits relay");
    const auto travel=[](const std::vector<MapEventEffect>& effects){
        return std::ranges::any_of(effects,[](const auto& e){return e.kind==MapEventKind::level_travel&&e.asset_path=="snapes_office";});};
    {MapEventGraph early;early.SetStoryBookInterludes(true);Check(early.Load(census)&&early.story_book_interludes(),"the setting survives Load");}
    MapEventGraph graph;Check(graph.Load(census),"graph loads");
    Check(!graph.story_book_interludes(),"interludes are off by default");
    auto relayed=graph;Check(relayed.Dispatch("reallygotostorybook")&&travel(relayed.DrainEffects()),"default: the relay passes straight on");
    auto held=graph;held.SetStoryBookInterludes(true);
    Check(held.Dispatch("reallygotostorybook"),"dispatch");
    auto effects=held.DrainEffects();
    Check(effects.size()==1&&effects[0].kind==MapEventKind::story_book&&effects[0].asset_path=="6"&&effects[0].actor_reference==1,
        "interludes on: the relay emits story_book 6 and holds ChangeLevel");
    {auto restored=graph;restored.SetStoryBookInterludes(true);auto pending=graph;pending.SetStoryBookInterludes(true);
     Check(pending.Dispatch("reallygotostorybook"),"pending");
     Check(restored.Restore(pending.Serialize())&&restored.DrainEffects().size()==1,"an undrained story_book effect restores");}
    Check(held.CompleteStoryBook(1)&&travel(held.DrainEffects()),"closing the book sends ChangeLevel");
    Check(!held.CompleteStoryBook(3),"only story-book relays complete");
    Check(held.Dispatch("gotocreditsstorybook"),"credits");
    effects=held.DrainEffects();
    Check(effects.size()==1&&effects[0].asset_path=="16","credits relay emits book 16");
    Check(held.CompleteStoryBook(2)&&held.DrainEffects().empty(),"book 16 drops TriggerToSendWhenDone (EndGame)");
}

void EndingTests(){
    Hp1ActorVisualCensus office;office.status=Hp1ProfileStatus::ok;
    auto start=Actor(10,"HPBase.CutScene","StartScene");start.serialized_properties={Flag("bLevelLoadStarts",true),Text("Cast2Script","Trigger SnapesOfficeScene",19)};
    auto scene=Actor(11,"HPBase.CutScene","SnapesOfficeScene");scene.serialized_properties={Text("Cast6Script","Trigger GotoCreditsStoryBook",32)};
    auto relay=Actor(12,"HarryPotter.TriggerGotoStoryBook","GotoCreditsStoryBook");
    relay.serialized_properties={Text("TriggerToSendWhenDone","ChangeLevel"),Integer("StoryBookIdx",16)};
    auto exit=Actor(13,"HPBase.TriggerChangeLevel","ChangeLevel");exit.serialized_properties={Text("NewMapName","startup.unr")};
    office.actors={start,scene,relay,exit};
    auto plan=InspectEndingMap(office);
    Check(plan.ok&&plan.entry_cutscene==10&&plan.credits_relay==12&&plan.front_end_exit==13&&plan.credits_tag=="gotocreditsstorybook",plan.error.c_str());
    auto broken=office;broken.actors[3].serialized_properties={Text("NewMapName","lev_tut1.unr")};
    Check(!InspectEndingMap(broken).ok,"the credits relay must lead to the front end");
    broken=office;broken.actors.erase(broken.actors.begin()+1);
    Check(!InspectEndingMap(broken).ok,"a cutscene must fire the credits relay");
    Check(!IsFrontEndBackdrop(office),"Snapes_Office is not a backdrop");
    Hp1ActorVisualCensus logo;logo.status=Hp1ProfileStatus::ok;
    auto capture=Actor(18,"HPBase.CutScene","CutScene");
    capture.serialized_properties={Flag("bLevelLoadStarts",true),Text("Cast0Script","Capture",1),Text("Cast1Script","Capture",1)};
    logo.actors={Actor(7,"HarryPotter.PotCam","PotCam"),Actor(8,"HarryPotter.Harry","Harry"),capture};
    Check(IsFrontEndBackdrop(logo),"startup: a capture-only level-load cutscene");
    logo.actors[2].serialized_properties.push_back(Text("Cast0Script","Moveto Somewhere",2));
    Check(!IsFrontEndBackdrop(logo),"a scripted cutscene is not a backdrop");

    // Credits.
    const auto strings=ParseIniStrings("[all]\r\nCREDITS_0=/bPC Team Credits\r\nCREDITS_1=/bProducer\r\nCREDITS_2=Someone\r\nCREDITS_3=\r\nCREDITS_4=/QUIT\r\nCREDITS_5=after\r\n");
    std::string error;auto lines=ParseCredits(strings,&error);
    Check(lines.size()==4&&lines[0].bold&&lines[0].text=="PC Team Credits"&&!lines[2].bold&&lines[3].text.empty(),"credits parse to /Q");
    Check(ParseCredits(ParseIniStrings("[all]\r\nCREDITS_0=x\r\n"),&error).empty()&&!error.empty(),"missing terminator is damaged data");
    CreditsLayout layout;
    const float pass=CreditsPassSeconds(lines,layout);
    Check(std::abs(pass-(460.0F+22+22+18+18)/30.0F)<1e-4F,"pass = (window + total) / 30 px/s");
    Check(VisibleCredits(lines,0,layout).empty(),"the roll starts below the window");
    auto visible=VisibleCredits(lines,2.0F,layout);
    Check(visible.size()==3&&visible[0].line==0&&std::abs(visible[0].y-400)<1e-4F,"lines rise at 30 px/s");
    Check(VisibleCredits(lines,pass+0.1F,layout).empty(),"everything has scrolled off after one pass");
    FrontAssets assets;assets.font=1;assets.white=2;
    const auto quads=CreditsQuads(assets,lines,6.0F,layout);
    Check(!quads.empty()&&quads[0].texture==2&&quads[0].tint==0,"black page");
    Check(std::ranges::all_of(quads.begin()+1,quads.end(),[&](const auto& q){return q.y>=layout.y&&q.y+q.h<=layout.y+layout.height+0.01F;}),"credits clip to the control window");

    // End game.
    EndGameFlow end;
    Check(end.stage()==EndGameStage::inactive&&!end.saves_disabled(),"inactive");
    end.Begin(campaign::kCardBits&~campaign::CardMask(100));
    Check(end.stage()==EndGameStage::folio&&end.saves_disabled()&&end.folio_page()==6&&!end.secret_card_selected(),"24 cards: folio page 6, no card 100");
    end.Begin(campaign::kCardBits);
    Check(end.secret_card_selected(),"all 25 cards select card 100");
    Check(end.Tick(100,pass)==EndGameStage::folio,"the folio waits for input");
    Check(end.Input(false,true)==EndGameStage::credits,"B on the folio opens the credits");
    Check(end.Tick(pass*0.5F,pass)==EndGameStage::credits&&end.Tick(pass,pass)==EndGameStage::finished,"credits end after one pass");
    end.Begin(0);(void)end.Input(true,false);
    Check(end.Input(true,false)==EndGameStage::finished,"trigger ends the credits early");
}

bool Has(const std::vector<FlowCommand>& commands,FlowAction action){
    return std::ranges::any_of(commands,[&](const auto& c){return c.action==action;});
}
void ControllerTests(){
    ProgressSave progress;progress.banked_beans=200;progress.spent_beans=25;
    progress.earned_cards=campaign::kCardBits&~campaign::CardMask(100);
    auto inventory=InventoryOf(progress,80);
    Check(inventory.beans==255&&inventory.cards==24,"numBeans = banked + this map - spent; 24 cards");
    Check(InventoryOf(ProgressSave{},0).beans==0,"no beans");
    const std::vector<std::string> six{"StoryBook29","StoryBook30","StoryBook31","StoryBook44","StoryBook45","StoryBook46",
        "StoryBook34","StoryBook35","StoryBook37","StoryBook38","StoryBook39","StoryBook40","StoryBook41"};
    FrontendFlow flow;
    auto out=flow.OnStoryBook(77,6,six,std::vector<float>(13,1.0F),progress);
    Check(flow.mode()==FrontendFlow::Mode::story_book&&flow.PausesWorld()&&Has(out,FlowAction::page_turned)&&!Has(out,FlowAction::complete_relay),
        "book 6 opens and holds the relay");
    Check(flow.OnStoryBook(78,2,{"x"},{},progress).empty(),"one interlude at a time");
    bool voice=false,award=false,completed=false,resumed=false;
    for(unsigned i=0;i<4000&&flow.mode()==FrontendFlow::Mode::story_book;++i){
        out=flow.Tick(0.05F,inventory,0);
        voice|=Has(out,FlowAction::start_page_voice);award|=Has(out,FlowAction::award_secret_card);
        for(const auto& c:out)if(c.action==FlowAction::complete_relay&&c.relay==77)completed=true;
        resumed|=Has(out,FlowAction::resume_game);
    }
    Check(voice&&award&&completed&&resumed&&flow.mode()==FrontendFlow::Mode::idle,"pages voice, card 100 is awarded, the relay completes, play resumes");
    out=flow.OnStoryBook(77,6,six,{},progress);
    out=flow.Input(false,true,StoryBookInventory{0,0});
    Check(Has(out,FlowAction::complete_relay)&&!Has(out,FlowAction::award_secret_card)&&flow.mode()==FrontendFlow::Mode::idle,"B skips the book");
    out=flow.OnStoryBook(77,2,{"storybook_new_3"},{},progress);
    Check(flow.Input(true,false,inventory).empty(),"no page skip before 2 s");
    (void)flow.Tick(0.1F,inventory,0);for(unsigned i=0;i<25;++i)(void)flow.Tick(0.1F,inventory,0);
    out=flow.Input(true,false,inventory);
    Check(Has(out,FlowAction::complete_relay)&&flow.mode()==FrontendFlow::Mode::idle,"skipping the only page closes the book");
    // Book 16 -> end game -> credits -> main menu.
    out=flow.OnStoryBook(692,16,{""},{},progress);
    Check(Has(out,FlowAction::begin_end_game)&&flow.mode()==FrontendFlow::Mode::end_game&&flow.SavesDisabled()&&
          !flow.end_game().secret_card_selected(),"book 16 starts the end game with saves off");
    Check(flow.Tick(60,inventory,10).empty(),"the folio waits");
    out=flow.Input(false,true,inventory);
    Check(Has(out,FlowAction::show_credits)&&flow.end_game().stage()==EndGameStage::credits,"B opens the credits");
    out=flow.Tick(11,inventory,10);
    Check(Has(out,FlowAction::return_to_main_menu)&&flow.mode()==FrontendFlow::Mode::idle&&!flow.SavesDisabled(),"credits end on the main menu");
    progress.earned_cards=campaign::kCardBits;
    (void)flow.OnStoryBook(692,16,{""},{},progress);
    Check(flow.end_game().secret_card_selected(),"all 25 cards select card 100 on the folio");
    out=flow.OnTravel("startup.unr");
    Check(Has(out,FlowAction::return_to_main_menu)&&flow.mode()==FrontendFlow::Mode::idle,"startup.unr returns to the main menu");
    Check(Has(flow.OnTravel("autoplay"),FlowAction::reject_travel),"missing maps are rejected");
    Check(flow.OnTravel("lev2_inc_b").empty(),"campaign travel is left to RequestLevelTravel");
    out=flow.OnStoryBook(5,11,{"x"},{},progress);
    Check(Has(out,FlowAction::complete_relay)&&flow.mode()==FrontendFlow::Mode::idle,"an unused book relays on at once");
}

void Owned(const std::filesystem::path& root){
    // Story books.
    for(unsigned book=0;book<kStoryBookCount;++book){
        std::vector<StoryBookPageName> names;std::string error;
        const bool ok=LoadStoryBookNames(root,book,&names,&error);
        Check(ok==IsStoryBookUsed(book),("book table matches NumStoryPages: "+error).c_str());
        if(ok)Check(names.size()==kRetailStoryPageCounts[book],"page count");
        if(book==6)Check(names[2].dialog=="StoryBook31"&&names[9].graphic=="8_0_"&&names[12].dialog=="StoryBook41","book 6 pages");
        if(book==3)Check(names[0].graphic=="3_1_"&&names[8].graphic=="6_6_"&&names[13].dialog=="StoryBook49","book 3 pages");
        if(book==16)Check(names[0].graphic=="TempCredits0_"&&names[0].dialog.empty(),"book 16 is the credits stub");
    }
    FrontAssets assets;
    for(const unsigned book:{0U,1U,2U,4U,5U,6U,9U,13U,14U,15U}){
        std::vector<StoryPage> pages;std::string error;
        const bool loaded=LoadStoryBook(root,book,&assets,&pages,&error);
        Check(loaded,("story book loads: "+std::to_string(book)+" "+error).c_str());
        Check(pages.size()==kRetailStoryPageCounts[book]&&std::ranges::all_of(pages,[](const auto& p){return !p.subtitle.empty()&&!p.voice.encoded_bytes.empty();}),
            "every page has a subtitle and a voice");
        const bool pictured=book==6;
        Check(std::ranges::all_of(pages,[&](const auto& p){return std::ranges::all_of(p.tiles,[&](auto t){return (t!=kMissingStoryTile)==pictured;});}),
            "only book 6 (and the opening book 3) has owned pictures");
    }
    std::set<std::string> names;for(const auto& t:assets.textures)Check(names.insert(t.name).second,"story tiles are shared, never duplicated");
    {std::vector<StoryPage> pages;Check(!LoadStoryBook(root,16,&assets,&pages),"book 16 is not a story book");}
    // Loading screens for every Dobby map.
    LevelInfoStrings strings;std::string error;
    const bool strings_loaded=LoadLevelInfoStrings(root,&strings,&error);Check(strings_loaded,error.c_str());
    for(const auto& [key,value]:strings.dobby.at("text")){
        if(!key.starts_with("n_"))continue;
        const auto info=ResolveLevelInfo(strings,key.substr(2)+".unr",true);
        Check(!info.title.empty(),("every Dobby map has a title: "+key).c_str());
    }
    for(const auto& map:kQuestMaps){
        const auto info=ResolveLevelInfo(strings,map.package_path,true);
        Check(std::stoul(info.index)==map.dobby_index,"campaign table dobby_index matches Dobby.int");
    }
    auto info=ResolveLevelInfo(strings,"snapes_office.unr",true);
    Check(info.title=="The End"&&info.objective.empty(),"The End");
    info=ResolveLevelInfo(strings,"Lev2_fire1.unr",true);
    Check(info.cards=="Find 2 secret Wizard Cards"&&info.secrets=="Find 8 secret areas","fire1 secrets");
    const auto screen=BuildLevelInfoScreen(root,"Lev2_Inc_A.unr",true,&error);
    Check(screen.size()==640*480*4,("owned loading screen: "+error).c_str());
    // Credits.
    std::vector<CreditLine> credits;
    const bool credits_loaded=LoadCredits(root,&credits,&error);
    Check(credits_loaded&&credits.size()==269&&credits[0].bold&&credits[0].text=="PC Team Credits","owned credits");
    Check(CreditsPassSeconds(credits)>100,"the roll lasts minutes");
    // Maps.
    const auto census=[&](const char* map){return inspect_hp1_actor_visuals(root/"Maps"/map);};
    const auto office=census("Snapes_Office.unr");
    const auto plan=InspectEndingMap(office);
    Check(plan.ok,("Snapes_Office is the ending map: "+plan.error).c_str());
    Check(plan.credits_tag=="gotocreditsstorybook","credits tag");
    Check(IsFrontEndBackdrop(census("startup.unr")),"startup.unr is a backdrop");
    const auto final=FindStoryBookRelays(census("Lev5_Final.unr"));
    Check(final.size()==2&&std::ranges::any_of(final,[](const auto& r){return r.book==6&&r.tag=="reallygotostorybook"&&r.done_event=="changelevel";})&&
        std::ranges::any_of(final,[](const auto& r){return r.book==16;}),"Lev5_Final relays: book 6 and the dead credits relay");
    for(const auto* map:{"Lev_Tut2.unr","Lev2_Quid1.unr","Lev4_Sneak.unr"}){
        const auto relays=FindStoryBookRelays(census(map));
        Check(relays.size()==1&&!relays[0].touch,"chapter relays are trigger-only");
    }
    Check(FindStoryBookRelays(census("Lev_Tut2.unr"))[0].book==2&&FindStoryBookRelays(census("Lev2_Quid1.unr"))[0].book==9&&
          FindStoryBookRelays(census("Lev4_Sneak.unr"))[0].book==15,"books 2, 9 and 15");
    MapEventGraph graph;graph.SetStoryBookInterludes(true);
    Check(graph.Load(office),"Snapes_Office graph loads");
    Check(graph.Dispatch(plan.credits_tag),"credits dispatch");
    const auto effects=graph.DrainEffects();
    Check(std::ranges::any_of(effects,[](const auto& e){return e.kind==MapEventKind::story_book&&e.asset_path=="16";}),"owned credits relay emits book 16");
    Check(graph.CompleteStoryBook(plan.credits_relay)&&graph.DrainEffects().empty(),"EndGame never travels to startup.unr");
    std::cout<<"OWNED_FRONTEND_FLOW=PASS\n";
}
} // namespace

int main(int argc,char** argv){
    try{
        TravelTests();IniAndLevelInfoTests();InterludeTests();RelayAndGraphTests();EndingTests();ControllerTests();
        const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT");
        if(argc>=2)Owned(argv[1]);else if(env&&*env)Owned(env);
        std::cout<<"FRONTEND_FLOW_TESTS=PASS checks="<<checks<<'\n';return 0;
    }catch(const std::exception& e){std::cerr<<"FRONTEND_FLOW_TESTS=FAIL "<<e.what()<<'\n';return 1;}
}
