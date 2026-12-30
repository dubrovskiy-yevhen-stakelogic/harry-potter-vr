#include "vr_menu_test_steps.h"
#include "hpvr/quest_cast_permissions.h"
#include "hpvr/quest_level_select_ui.h"
#include "hpvr/quest_subtitles.h"
#include "hpvr/quest_vr_menu_input.h"
#include <chrono>
#include <iostream>
#include <map>
#include <set>
using namespace hpvr::quest;
using namespace hpvr::quest::vrmenu;
namespace steps=hpvr::quest::vrmenu_test;
namespace {
void Check(bool ok,const std::string& what){if(!ok)throw std::runtime_error(what);}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("hpvr-vr-menu-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){std::filesystem::create_directories(path);}
    ~Temporary(){std::error_code ignored;std::filesystem::remove_all(path,ignored);}
};

// The Menu button as the frame loop feeds it, 72 samples a second.
struct Player {
    MenuButton button;std::int64_t now=5000;unsigned toggles=0,taps=0;
    void Run(bool pressed,int ms,float grips=0,bool focused=true){
        for(const auto end=now+ms;now<end;now+=14){
            const auto r=button.Update(focused,pressed,grips,grips,now);toggles+=r.toggle;taps+=r.tap;
            Check(!(r.toggle&&r.tap),"one sample cannot both open the VR menu and pause");
        }
    }
    void Expect(unsigned open,unsigned tap,const char* what){Check(toggles==open&&taps==tap,std::string(what)+": toggles "+std::to_string(toggles)+" taps "+std::to_string(taps));toggles=taps=0;}
};
void TestMenuButton(){
    Player p;
    p.Run(true,3000);p.Expect(0,0,"a button already down at the start does nothing");
    p.Run(false,100);p.Expect(0,0,"nor does letting it go");
    p.Run(true,200);p.Expect(0,0,"a short press waits for the release");
    p.Run(false,100);p.Expect(0,1,"then it counts once");
    p.Run(true,kHoldMs-30);p.Expect(0,0,"just under a second");p.Run(false,50);p.Expect(0,1,"is still a tap");
    p.Run(true,kHoldMs+30);p.Expect(1,0,"a second opens while the button is still down");
    p.Run(true,5000);p.Expect(0,0,"only once per hold");p.Run(false,100);p.Expect(0,0,"and never pauses as well");
    p.Run(true,kHoldMs+30);p.Expect(1,0,"holding again closes");p.Run(false,100);p.Expect(0,0,"without a tap");
    // Focus.
    p.Run(true,600);p.Run(true,200,0,false);p.Run(true,3000);p.Run(false,100);p.Expect(0,0,"a hold broken by the system menu is dropped");
    p.Run(true,100);p.Run(false,100);p.Expect(0,1,"the next press works again");
    p.Run(true,100);p.Run(false,100,0,false);p.Run(false,100);p.Expect(0,0,"a release while not in front is no tap");
    // Both grips, the old way.
    p.Run(true,14,1);p.Expect(1,0,"both grips and Menu open at once");
    p.Run(true,3000,1);p.Run(false,100);p.Expect(0,0,"without a second toggle or a pause");
    p.Run(true,100);p.Run(true,100,1);p.Expect(0,0,"grips added later do not open");p.Run(false,50);p.Expect(0,1,"that was a tap");
    p.Run(true,300);p.button={};p.Run(true,3000);p.Run(false,50);p.Expect(0,0,"after a level load the button must be let go first");
}

void TestNavigation(){
    Navigation n;Input up,down,none;up.left[1]=1;down.right[1]=-1;
    n.Arm();
    Check(n.Update(down).move==0&&n.Update(down).move==0,"a stick held while the menu opens does not move");
    (void)n.Update(none);
    Check(n.Update(down).move==1,"right stick down");(void)n.Update(none);
    Check(n.Update(up).move==-1,"left stick up");(void)n.Update(none);
    std::vector<std::int64_t> moved;
    for(std::int64_t t=0;t<1000;t+=10){down.now_ms=t;if(n.Update(down).move)moved.push_back(t);}
    Check(moved==std::vector<std::int64_t>{0,350,500,650,800,950},"first repeat after 350 ms, then every 150 ms");
    (void)n.Update(none);
    Input side;side.left[0]=1;side.left[1]=.4F;
    const auto e=n.Update(side);Check(!e.move&&!e.step&&!e.confirm&&!e.back,"sideways does nothing");
    side.left[1]=.8F;Check(n.Update(side).move==0,"nor does a mostly sideways push");(void)n.Update(none);
    Input half;half.right_trigger=.5F;Check(n.Update(half).step==0,"half a trigger is no press");
    half.right_trigger=.8F;Check(n.Update(half).step==1&&n.Update(half).step==0,"one step per press");
    half.right_trigger=.5F;(void)n.Update(half);half.right_trigger=.8F;Check(n.Update(half).step==0,"a trembling finger is one press");
    (void)n.Update(none);Check(n.Update({.left_trigger=1}).step==-1,"left trigger");(void)n.Update(none);
    Check(n.Update({.x=true}).group==-1,"X");(void)n.Update(none);Check(n.Update({.y=true}).group==1,"Y");
}

void TestCarry(){
    Carry c;std::array<bool,Carry::kControls> all{true,true,true,true,true},none{};
    c.Hold(all);Check(c.Filter(all)==all,"held controls stay away from the game");
    auto some=all;some[Carry::Trigger]=false;
    Check(!c.Filter(some)[Carry::Trigger]&&!c.Filter(all)[Carry::Trigger]&&c.Filter(all)[Carry::Jump],"each comes back after its own release");
    (void)c.Filter(none);Check(c.Filter(all)==none,"all are back");
    c.Hold(all);c.Hold(none);Check(c.held==all,"a control that is hidden already is not forgotten");
}

QuestFrontEnd Game(const Temporary& t){
    QuestFrontEnd front;front.saves=t.path/"saves";front.refresh_rates={0,72,80,90,120};front.BeginGame();return front;
}

// The frame loop of xr_vulkan_smoke.cpp around the front end, with the same steps in the same order.
struct Pad { float trigger=0,left_trigger=0;std::array<float,2> left{},right{};bool a=false,b=false,menu=false;float grips=0; };
struct FrameLoop {
    float trigger_value=0;bool cast_held=false,back_held=false,brake_held=false,jump_held=false,sprint_enabled=false;
    bool vr_menu_requested=false,ui_trigger_consumed=false;
    VrMenuChord vr_chord;
    struct { MenuButton button;Input sample;Carry carry;bool tap=false; } menu;
    QuestFrontEnd& front;std::int64_t now=5000;
    unsigned cast=0,jumped=0,walked=0,turned=0,backs=0; // frames in which the game saw it
    explicit FrameLoop(QuestFrontEnd& f):front(f){}
    void Frame(const Pad& p,bool focused=true){
        now+=14;
        LocomotionInput sticks;sticks.move_active=sticks.turn_active=focused;
        if(focused){sticks.move_x=p.left[0];sticks.move_y=p.left[1];sticks.turn_x=p.right[0];sticks.turn_y=p.right[1];}
        trigger_value=focused?p.trigger:0;bool held=cast_held=focused&&p.trigger>.5F;
        jump_held=focused&&p.a;back_held=brake_held=focused&&p.b;
        ReadMenuButton(*this,sticks,focused,focused&&p.menu,{p.grips,p.grips},now);
        menu.sample.left_trigger=focused?p.left_trigger:0;
        HideCarried(*this,&sticks,&held);
        const bool was=front.VrPanel(),was_visible=front.Visible();
        if(vr_menu_requested)front.ToggleVrMenu();
        if(!held)ui_trigger_consumed=false;
        if(front.VrPanel())front.VrInput(menu.sample);
        else front.Input(sticks.move_y,held&&!ui_trigger_consumed,back_held,sticks.move_x);
        if(was||front.VrPanel())KeepFromGame(*this,&sticks,&held);
        if(held&&was_visible&&!front.Visible())ui_trigger_consumed=true;
        if(ui_trigger_consumed)held=false;
        if(front.Visible())return;
        cast+=held||trigger_value>.15F;jumped+=jump_held;backs+=back_held||brake_held;
        walked+=std::hypot(sticks.move_x,sticks.move_y)>.18F;turned+=std::hypot(sticks.turn_x,sticks.turn_y)>.18F;
    }
    void Frames(const Pad& p,int count){for(int i=0;i<count;++i)Frame(p);}
    unsigned Seen()const{return cast+jumped+walked+turned+backs;}
};
void TestFrames(){
    Temporary t;
    // Each control goes down some frames before the menu closes and stays down after it.
    const std::map<std::string,Pad> pads{{"right trigger",{.trigger=1}},{"left stick",{.left={0,1}}},{"right stick",{.right={1,0}}},
        {"right stick back",{.right={0,-1}}},{"A",{.a=true}},{"B",{.b=true}}};
    enum Way { Tap, Hold, Choose, Pin };
    unsigned cases=0;
    for(const Way way:{Tap,Hold,Choose,Pin})for(const auto& [name,pad]:pads)for(int frames=1;frames<=7;++frames){
        const bool by_trigger=way==Choose||way==Pin;
        if(by_trigger&&name!="right trigger")continue;
        auto front=Game(t);FrameLoop loop(front);loop.Frames({},3);front.ToggleVrMenu();loop.Frames({},3);
        // On a page where this press leaves the menu open.
        steps::SelectRow(front,way==Choose?Row::Close:way==Pin?Row::Debugger:Row::TurnSpeed);
        if(way==Pin){steps::A(front);loop.Frames({},2);}
        const std::string what=name+" held, way "+std::to_string(way)+", frames "+std::to_string(frames);
        if(by_trigger){
            for(int i=1;i<=frames;++i)loop.Frame({.trigger=float(i)/float(frames)}); // a slow or a quick pull
        }else{
            auto both=pad;
            if(way==Tap){loop.Frames(pad,frames);both.menu=true;loop.Frames(both,5);loop.Frame(pad);}
            else{loop.Frames(pad,frames);both.menu=true;loop.Frames(both,int(kHoldMs/14)+2);}
        }
        Check(front.screen==FrontScreen::Game,what+": the menu is closed");
        Check(front.debug_pinned==(way==Pin),what+": pinned");
        Pad still=pad;still.menu=way==Hold;loop.Frames(still,30);
        Check(loop.Seen()==0&&front.screen==FrontScreen::Game,what+": the game sees nothing until it is let go, saw "+std::to_string(loop.Seen()));
        loop.Frames({},3);Check(loop.Seen()==0&&front.screen==FrontScreen::Game,what+": nor when it is let go");
        loop.Frames(pad,1);
        Check(name=="B"?front.screen==FrontScreen::Pause:front.screen==FrontScreen::Game&&loop.Seen()==1,what+": the next press is the game's own");
        ++cases;
    }
    Check(cases==2*6*7+2*7,"all ways to close");

    // What is held while the menu opens stays away as well, also after a quick close.
    auto front=Game(t);FrameLoop loop(front);loop.Frames({},3);
    loop.Frames({.menu=true,.grips=1},2);Check(front.VrPanel(),"both grips and Menu open");
    loop.Frames({.trigger=1},4);Check(front.VrPanel()&&front.selection==0,"a trigger on a group opens it");
    // Focus is lost with Menu down; no sample is taken until it is back.
    for(const bool down:{false,true}){
        auto away=Game(t);FrameLoop l(away);l.Frames({},3);l.Frames({.menu=true},5);
        ForgetPresses(l);l.now+=60000;l.Frames({.menu=down},down?200:3);l.Frames({},3);
        Check(away.screen==FrontScreen::Game&&!l.Seen(),"a press from before the focus loss neither pauses nor opens the menu");
        l.Frames({.menu=true},5);l.Frames({},2);Check(away.screen==FrontScreen::Pause,"the next tap pauses");
    }
}

void TestSettings(){
    Temporary t;auto front=Game(t);front.ToggleVrMenu();
    Check(front.VrPanel()&&front.WorldVisible()&&!front.PausesWorld()&&!front.PausesAudio(),"the game goes on behind the menu");
    // Every row but the ones of the first page appears on exactly one page, and every page is reachable.
    std::set<Row> seen;std::set<Page> pages{Page::Root};
    for(unsigned p=0;p<kPageCount;++p)for(const Row row:Rows(static_cast<Page>(p))){
        Check(seen.insert(row).second,"a row is on one page only");
        Check(std::string(Label(row)).size()>2&&Explain(row,front.vr).size()>10,"every row has a name and an explanation");
        if(Kind(row)==RowKind::Group)pages.insert(Target(row));
    }
    Check(seen.size()==static_cast<unsigned>(Row::Close)+1&&pages.size()==kPageCount,"nothing is left out");

    // The values each setting goes through with the right trigger, then with the left one.
    const std::map<Row,std::vector<std::string>> walk{
        {Row::Turning,{"SNAP","SMOOTH","SNAP"}},{Row::TurnSpeed,{"90 DEG/S","120 DEG/S","150 DEG/S","180 DEG/S","180 DEG/S"}},
        {Row::MatchSteering,{"RIGHT HAND","LOOK & STICK","RIGHT HAND"}},
        {Row::Casting,{"CLASSIC","VISIBLE GESTURE","GESTURE","CLASSIC"}},{Row::VoiceCast,{"OFF","ON","OFF"}},{Row::VoiceHints,{"OFF","ON","OFF"}},
        {Row::LessonDifficulty,{"RELAXED","ORIGINAL","RELAXED"}},{Row::FloorReflections,{"30%","35%","40%"}},{Row::RenderScale,{"100%","105%","110%"}},
        {Row::RefreshRate,{"90 HZ","120 HZ","120 HZ"}},{Row::GpuBoost,{"ON","OFF","ON"}},{Row::CutsceneCamera,{"HARRY 1ST PERSON","THEATRICAL","HARRY 1ST PERSON"}},
        {Row::Subtitles,{"ALL / HEAD","ALL / WORLD","OFF","TEXT / HEAD","TEXT / WORLD","ALL / HEAD"}},{Row::UnlockLevels,{"OFF","ON","OFF"}}};
    for(unsigned r=0;r<=static_cast<unsigned>(Row::Close);++r)
        Check(walk.contains(static_cast<Row>(r))==(Kind(static_cast<Row>(r))==RowKind::Option||Kind(static_cast<Row>(r))==RowKind::Number),"every setting is tested");
    for(const auto& [row,values]:walk){
        front.vr=VrSettings{};front.vr.generation=ReadVrSettings(t.path).generation;steps::SelectRow(front,row);
        const auto shown=[&]{const auto v=front.VrView();for(const auto& l:v.rows)if(l.selected)return l.value;return std::string{};};
        const std::string name=Label(row);
        for(std::size_t i=0;i<values.size();++i){
            Check(shown()==values[i],name+" shows "+shown()+" for "+values[i]);
            const auto generation=front.vr.generation;const bool last=i+1==values.size();
            if(last)break;
            steps::Next(front);
            const auto held=shown();front.VrInput({.right_trigger=1});front.VrInput({.right_trigger=1});
            Check(shown()==held,name+": a held trigger is one step");
            const bool stopped=values[i+1]==values[i];
            Check(front.vr.generation==(stopped?generation:generation+1),name+": saved once per change");
            const auto disk=ReadVrSettings(t.path);
            Check(stopped||Value(row,disk)==values[i+1],name+": the choice is on disk");
        }
        // Back again.
        for(std::size_t i=values.size()-1;i-->0;)if(values[i+1]!=values[i]){steps::Previous(front);Check(shown()==values[i],name+": left trigger goes back to "+values[i]);}
        const auto before=front.vr;steps::Press(front,{.left={1,0}});steps::Press(front,{.right={-1,0}});
        Check(front.vr.generation==before.generation,name+": the stick sideways changes nothing");
    }
    // Numbers stop at their ends with the triggers and go round with A.
    const auto clamp=[&](Row row,const char* low,const char* high){
        steps::SelectRow(front,row);
        for(int i=0;i<40;++i)steps::Next(front);Check(Value(row,front.vr)==high,std::string(Label(row))+" upper end");
        steps::A(front);Check(Value(row,front.vr)==low,std::string(Label(row))+" A goes round");
        for(int i=0;i<40;++i)steps::Previous(front);Check(Value(row,front.vr)==low,std::string(Label(row))+" lower end");
    };
    clamp(Row::RenderScale,"50%","175%");clamp(Row::FloorReflections,"OFF","100%");clamp(Row::TurnSpeed,"30 DEG/S","180 DEG/S");clamp(Row::RefreshRate,"AUTOMATIC","120 HZ");
    // A rate this headset does not offer is left upwards or downwards, never forgotten by itself.
    front.refresh_rates={72,90};front.vr.refresh_rate=80;steps::SelectRow(front,Row::RefreshRate);
    steps::Next(front);Check(front.vr.refresh_rate==90,"up from an unknown rate");front.vr.refresh_rate=80;steps::Previous(front);Check(front.vr.refresh_rate==72,"down from it");
    front.refresh_rates.clear();const auto kept=front.vr.generation;steps::A(front);Check(front.vr.refresh_rate==72&&front.vr.generation==kept,"no rates, no change");
}

void TestPages(){
    Temporary t;auto front=Game(t);front.page=11;front.progress.page=11;front.ToggleVrMenu();
    Check(front.vr_page==Page::Root&&front.selection==0,"opens on the first page");
    front.VrInput({.right_trigger=1,.a=true});Check(front.vr_page==Page::Root,"what was held while opening is not a press");
    for(unsigned i=0;i<kRootRows.size()-1;++i){front.VrInput({});front.VrInput({.left={0,-1}});}
    Check(steps::SelectedRow(front)==Row::Close,"down to the last row");
    front.VrInput({});front.VrInput({.left={0,-1}});Check(front.selection==0,"and round to the first");
    for(unsigned i=0;i<kPageCount-1;++i){
        for(const bool trigger:{false,true}){
            steps::SelectRow(front,kRootRows[i]);trigger?steps::Next(front):steps::A(front);
            Check(front.vr_page==Target(kRootRows[i])&&front.VrView().title==Title(front.vr_page),"A and the right trigger open a group");
            steps::B(front);Check(front.vr_page==Page::Root&&front.selection==i,"B comes back to its row");
        }
        steps::Previous(front);Check(front.vr_page==Page::Root,"the left trigger does nothing on a group");
    }
    steps::SelectRow(front,Row::OpenComfort);steps::A(front);
    for(unsigned i=2;i<kPageCount;++i){steps::Press(front,{.y=true});Check(front.vr_page==static_cast<Page>(i),"Y goes to the next group");}
    steps::Press(front,{.y=true});Check(front.vr_page==Page::Comfort,"and round");
    steps::Press(front,{.x=true});Check(front.vr_page==Page::Controls,"X goes back round");

    steps::SelectRow(front,Row::Recenter);Check(steps::A(front)==FrontAction::RecenterView&&front.VrPanel(),"recentering keeps the menu open");
    Check(steps::Next(front)==FrontAction::RecenterView&&steps::Previous(front)==FrontAction::None,"right trigger too, left one not");
    steps::SelectRow(front,Row::Close);Check(steps::A(front)==FrontAction::Resume&&front.screen==FrontScreen::Game,"CLOSE");
    front.ToggleVrMenu();Check(steps::B(front)==FrontAction::Resume&&front.screen==FrontScreen::Game,"B on the first page closes");
    Check(front.Input(0,false,true)==FrontAction::None&&front.screen==FrontScreen::Game,"the B that closed it does not pause");
    front.Input(0,false,false);front.Input(0,false,true);Check(front.screen==FrontScreen::Pause,"the next one does");front.Input(0,false,false);front.Input(0,false,true);

    // A tap of Menu closes from everywhere, without pausing.
    for(const auto screen:{FrontScreen::Vr,FrontScreen::Debug,FrontScreen::Controls}){
        front.ToggleVrMenu();front.VrInput({});front.screen=screen;
        Check(front.VrInput({.b=true,.tap=true})==FrontAction::Resume&&front.screen==FrontScreen::Game,"a tap closes the VR menu");
        front.Input(0,false,false);Check(front.screen==FrontScreen::Game,"and does not pause");
    }
    // Help.
    const auto generation=front.vr.generation;
    for(unsigned i=0;i<kHelpPageCount;++i){
        front.ToggleVrMenu();steps::SelectRow(front,kControlsRows[i]);steps::A(front);
        Check(front.screen==FrontScreen::Controls&&front.controls_page==i&&front.VrView().title==HelpTitle(i),"every help page opens");
        front.VrInput({.a=true});Check(front.controls_page==i,"the opening press does not turn the page");
        steps::Next(front);Check(front.controls_page==(i+1)%kHelpPageCount,"next page");steps::Previous(front);steps::Previous(front);
        Check(front.controls_page==(i+kHelpPageCount-1)%kHelpPageCount,"previous page");steps::Press(front,{.left={0,-1}});Check(front.controls_page==i,"stick down");
        steps::B(front);Check(front.screen==FrontScreen::Vr&&steps::SelectedRow(front)==kControlsRows[i],"B returns to its row");
        front.VrInput({.b=true});Check(front.screen==FrontScreen::Vr,"held B is one step");
        front.ToggleVrMenu();Check(front.screen==FrontScreen::Game,"a hold closes from any page");
    }
    Check(front.page==11&&front.progress.page==11&&front.vr.generation==generation,"help changes neither the story nor the settings");
    const auto mentions=[](unsigned page,const std::string& what){
        for(const auto& l:HelpLines(page))if((std::string(l.control)+" "+l.text).find(what)!=std::string::npos)return true;return false;};
    Check(mentions(0,"HOLD MENU")&&mentions(0,"BOTH GRIPS +")&&mentions(0,"recenter"),"basics name both ways into the menu and recentering");
    Check(mentions(1,"Release the trigger to cast"),"classic");Check(mentions(2,"follow the pattern"),"gesture lessons");
    for(const char* spell:{"Flipendo","Alohomora","Wingardium Leviosa","Incendio","Lumos","only tested by the author"})Check(mentions(3,spell),spell);
    Check(mentions(4,"climb and dive")&&mentions(4,"brake")&&mentions(5,"Locks need Alohomora"),"broom and charms");

    // Over the storybook and the welcome.
    front.BeginStory(7);front.ToggleVrMenu();steps::SelectRow(front,Row::HelpBasics);steps::A(front);steps::Next(front);front.ToggleVrMenu();
    Check(front.screen==FrontScreen::Story&&front.page==7,"the story page stays");
    front.ShowNotice(false);front.ToggleVrMenu();Check(front.WorldVisible()&&front.PausesWorld(),"over the welcome the game stays paused");
    front.ToggleVrMenu();Check(front.screen==FrontScreen::Welcome,"and the welcome is still there");
    // Over the end-game credits the menu gets the buttons, not the credits.
    front.ShowCredits();front.ToggleVrMenu();steps::SelectRow(front,Row::Turning);Check(steps::A(front)==FrontAction::None&&front.vr.turning_mode==TurningMode::Smooth,"works over the credits");
}

void TestLevels(){
    using namespace levels;
    // UNLOCK ALL LEVELS: at once, kept, and back.
    {
        Temporary t;auto front=Game(t);OpenLevelSelect(front);
        const auto startable=[&]{unsigned n=0;for(const auto& map:kQuestMaps)n+=RowStartable(RowStatus(map.id,front.level_ui.unlocks));return n;};
        const auto before=startable();Check(before<kQuestMaps.size(),"a fresh game has locked levels");
        front.ToggleVrMenu();steps::SelectRow(front,Row::UnlockLevels);steps::Next(front);front.ToggleVrMenu();
        Check(front.screen==FrontScreen::Levels&&startable()==kQuestMaps.size(),"every level is open, also on the page behind the menu");
        OpenLevelSelect(front);Check(startable()==kQuestMaps.size()&&ReadVrSettings(t.path).unlock_levels,"and stays open");
        front.ToggleVrMenu();steps::SelectRow(front,Row::UnlockLevels);steps::Next(front);front.ToggleVrMenu();
        Check(startable()==before,"OFF locks them again");
    }
    // SKIP THIS LEVEL: two presses, only in a game, not after the last level.
    Temporary t;auto front=Game(t);front.slot=0;front.progress.phase=2;front.progress.map_id=13;
    const auto extra=[&]{return front.VrView().extra;};
    front.ToggleVrMenu();steps::SelectRow(front,Row::SkipLevel);
    Check(front.SkipTarget()==14&&extra().starts_with("Next: "),"names the next level");
    Check(steps::A(front)==FrontAction::None&&front.skip_armed&&front.VrPanel()&&extra().starts_with("Press again"),"the first press asks");
    front.VrInput({.a=true});Check(front.VrPanel(),"a held button does not answer");
    steps::Press(front,{.left={0,-1}});Check(!front.skip_armed,"moving away takes it back");
    steps::SelectRow(front,Row::SkipLevel);steps::A(front);front.ToggleVrMenu();front.ToggleVrMenu();Check(!front.skip_armed,"closing too");
    steps::SelectRow(front,Row::SkipLevel);steps::A(front);
    Check(steps::A(front)==FrontAction::SkipLevel&&front.screen==FrontScreen::Game,"the second press skips");
    const auto refused=[&](const char* what){steps::SelectRow(front,Row::SkipLevel);steps::A(front);Check(steps::A(front)==FrontAction::None&&front.VrPanel()&&!front.skip_armed,what);front.ToggleVrMenu();};
    front.progress.map_id=29;front.ToggleVrMenu();refused("nothing after the last level");
    front.progress.map_id=13;front.screen=FrontScreen::Main;front.ToggleVrMenu();refused("not from the main menu");
    front.BeginGame();front.slot=kPracticeSlot;front.ToggleVrMenu();refused("not in the flying practice");
    // On a broom the menu stops the flight, or it would stay behind in the air.
    front.BeginGame();front.ToggleVrMenu();Check(!front.PausesWorld()&&front.WorldVisible(),"on foot the world goes on behind the menu");
    front.on_broom=true;Check(front.PausesWorld()&&front.WorldVisible(),"on a broom it waits, in view");
    front.ToggleVrMenu();Check(!front.PausesWorld(),"and goes on after closing");front.on_broom=false;
    // What the next level needs is learned on the way, better results stay.
    for(unsigned to=1;to<kQuestMaps.size();++to){
        ProgressSave p;p.lesson_best[0]=60;
        Check(LearnSkippedLessons(p,to),"a level to go to");
        const auto start=LevelSelectStart(to);
        for(unsigned i=0;i<p.lesson_best.size();++i)Check(p.lesson_best[i]==(i==0?60U:start->lesson_best[i]),"the spells of the next level");
    }
    for(const unsigned map:{2U,9U,13U,21U,26U})Check(FlownOnBroom(map),"no wand on a broom");
    unsigned hidden=0;for(const auto& map:kQuestMaps)hidden+=FlownOnBroom(map.id);
    Check(hidden==5,"the wand stays everywhere else");
}

void TestDebugger(){
    Temporary t;auto front=Game(t);front.ToggleVrMenu();steps::SelectRow(front,Row::Debugger);steps::A(front);
    Check(front.screen==FrontScreen::Debug&&front.VrView().layout==vrpanel::View::Layout::Debugger,"debugger opens");
    Check(front.VrView().big[0]=="-","no invented numbers");
    front.performance.fps=71.96F;front.performance.gpu_ms=9.25F;Check(front.VrView().big[0]=="72.0","live numbers");
    steps::B(front);Check(steps::SelectedRow(front)==Row::Debugger,"B returns to its row");
    steps::A(front);Check(steps::Next(front)==FrontAction::Resume&&front.debug_pinned&&!front.Visible(),"pinned, and the game goes on");
    Check(front.VrView().layout==vrpanel::View::Layout::Debugger&&front.VrView().hints.size()==1,"the pinned panel says how to get back");
    front.ToggleVrMenu();Check(!front.debug_pinned&&front.screen==FrontScreen::Vr,"a hold replaces it with the menu");
    front.ToggleVrMenu();front.screen=FrontScreen::Pause;front.ToggleVrMenu();steps::SelectRow(front,Row::Debugger);steps::A(front);steps::A(front);
    Check(front.screen==FrontScreen::Debug&&!front.debug_pinned,"cannot be pinned over the pause book");
}

void TestPicture(){
    QuestFrontEnd front;front.refresh_rates={0,72,80,90,120};front.BeginGame();front.ToggleVrMenu();
    vrpanel::Image image;std::size_t changed=0;
    const auto update=[&](const std::string& what){
        changed=0;for(const auto& r:image.Update(front.VrView())){
            Check(r.x0>=0&&r.y0>=0&&r.x1<=vrpanel::kWidth&&r.y1<=vrpanel::kHeight&&r.x0<r.x1&&r.y0<r.y1,"rectangle inside the picture");
            changed+=static_cast<std::size_t>((r.x1-r.x0)*(r.y1-r.y0));}
        Check(image.fits,"text does not fit: "+what);
        vrpanel::Image fresh;fresh.Update(front.VrView());Check(fresh.pixels==image.pixels,"a partial redraw gives the whole picture: "+what);
    };
    update("first page");update("nothing new");Check(changed==0,"nothing is drawn while nothing changes");
    front.selection=1;update("second row");Check(changed>0&&changed<vrpanel::kWidth*vrpanel::kHeight/3,"a step draws only its rows");
    for(const Row row:{Row::Turning,Row::Casting,Row::RenderScale,Row::RefreshRate,Row::CutsceneCamera,Row::HelpBasics})for(int look=0;look<3;++look){
        steps::SelectRow(front,row);front.vr.turning_mode=look?TurningMode::Smooth:TurningMode::Snap;front.vr.voice_cast=look==1;front.voice_status=static_cast<unsigned>(look*3+1);
        front.vr.casting_mode=static_cast<CastingMode>(look);front.vr.subtitles=look+1;front.vr.render_scale=50+look*60;front.vr.smooth_turn_speed=60+60*look;
        front.vr.first_person_cutscenes=look==1;front.vr_save_failed=look==2;front.vr_has_xy=look!=1;
        const auto count=Rows(front.vr_page).size();
        for(front.selection=0;front.selection<count;++front.selection)update(Title(front.vr_page));
    }
    front.screen=FrontScreen::Controls;for(front.controls_page=0;front.controls_page<kHelpPageCount;++front.controls_page)update(HelpTitle(front.controls_page));
    front.screen=FrontScreen::Debug;update("debugger");front.performance.width=4128;front.performance.height=4208;front.performance.scale=175;front.performance.fps=119.9F;front.performance.frame_ms=133.3F;
    front.performance.app_cpu_ms=133.4F;front.performance.cpu_util=100;update("debugger with large numbers");
    // A second later: only the numbers are drawn again, and not all in one frame.
    front.performance.fps=88.4F;front.performance.frame_ms=11.3F;front.performance.app_cpu_ms=7.1F;front.performance.cpu_util=62;update("debugger, next second");
    Check(changed>0&&changed<110000,"new numbers redraw "+std::to_string(changed)+" pixels");
    front.performance.gpu_ms=9.1F;update("one number");Check(changed<9000,"one number redraws only itself");
    front.performance.fps=72.1F;front.performance.frame_ms=13.8F;front.performance.gpu_util=70;front.performance.cpu_ms=6.2F;front.performance.gpu_eye={4.4F,4.5F};
    int parts=0;std::size_t most=0;
    do{std::size_t now=0;for(const auto& r:image.Update(front.VrView(),20000))now+=static_cast<std::size_t>((r.x1-r.x0)*(r.y1-r.y0));most=std::max(most,now);}while(!image.complete&&++parts<50);
    Check(parts>0&&parts<50&&most<40000,"the numbers come over several frames");
    // A small budget needs more calls and ends at the same picture.
    front.screen=FrontScreen::Vr;front.vr_page=Page::Root;front.selection=0;vrpanel::Image slow;int calls=0;
    do slow.Update(front.VrView(),1);while(!slow.complete&&++calls<100);
    vrpanel::Image fresh;fresh.Update(front.VrView());Check(calls>5&&calls<100&&slow.pixels==fresh.pixels,"drawn over several frames");
}
}
int main(){try{
    TestMenuButton();TestNavigation();TestCarry();TestFrames();TestSettings();TestPages();TestLevels();TestDebugger();TestPicture();
    std::cout<<"VR_MENU_TESTS=PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
