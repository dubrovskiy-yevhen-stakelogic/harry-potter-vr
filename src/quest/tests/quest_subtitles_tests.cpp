// Subtitle / prompt overlay text pipeline (hpvr/quest_subtitles.h):
// menu setting and its VR9 persistence, owned-string lookup with VR prompt
// wording, cutscene line resolution (ids, <id>, literal text), timing, paging,
// presenter state and the 640x480 panel layout. argv[1] = owned game root for
// the hpdialog.int / pickup.int checks.
#include "vr_menu_test_steps.h"
#include "hpvr/quest_subtitles.h"
#include "hpvr/quest_chess_fx.h"
#include "hpvr/quest_flykeys_scene.h"
#include "hpvr/quest_remchase_scene.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
struct Temporary {
    std::filesystem::path path=std::filesystem::temp_directory_path()/
        ("hpvr-subtitles-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Temporary(){std::filesystem::create_directories(path);}
    ~Temporary(){std::error_code ignored;std::filesystem::remove_all(path,ignored);}
};
subtitles::Strings Synthetic(){
    subtitles::Strings s;
    s.dialog=flow::ParseIniStrings("[all]\r\nHAG_012=Hello there, Harry!\r\n111DumbledoreInfo1=Welcome to Hogwarts.\r\nRON_001=Bloody hell!\r\n"
        "EmotiveRon3=EMOTIVE - grunt 3\r\nEmotiveDracoMalfoy11=ahhhhh!\r\n");
    s.pickup=flow::ParseIniStrings("[all]\r\ningame_help_28=WRONG WAY!  \r\nhit_malfoy_text=Press CONTROL key to bump Malfoy!\r\n"
        "hit_malfoy_text=Press JUMP key to bump Malfoy!\r\ningame_help_25=Move  MARKER with ARROW KEYS\r\n");
    return s;
}

void TestSetting(){
    using namespace subtitles;
    Check(SettingMode(0)==Mode::Off&&SettingMode(1)==Mode::Text&&SettingMode(2)==Mode::Text&&
          SettingMode(3)==Mode::All&&SettingMode(4)==Mode::All&&SettingMode(9)==Mode::Off,"setting modes");
    Check(SettingAnchor(1)==Anchor::Head&&SettingAnchor(2)==Anchor::World&&SettingAnchor(3)==Anchor::Head&&SettingAnchor(4)==Anchor::World,"anchors");
    Check(NextSetting(4,1)==0&&NextSetting(0,-1)==4&&NextSetting(1,1)==2&&NextSetting(7,1)==(kDefaultSetting+1)%5,"setting cycles both ways");
    Check(SettingLabel(0)=="OFF"&&SettingLabel(4)=="ALL / WORLD"&&SettingLabel(-3)=="OFF","labels");
    Check(kDefaultSetting==3&&VrSettings{}.subtitles==kDefaultSetting,"default ALL / HEAD, as baseHud.bDrawDialogText");
    // Default TEXT: voiced lines (all of maps 0-5) stay uncaptioned.
    Check(!Shows(Mode::Text,Source::Voiced)&&Shows(Mode::Text,Source::Literal)&&Shows(Mode::Text,Source::Popup),"TEXT shows unvoiced only");
    Check(Shows(Mode::All,Source::Voiced)&&!Shows(Mode::Off,Source::Popup)&&!Shows(Mode::Off,Source::Literal),"ALL and OFF");
}

void TestPersistence(){
    Temporary t;
    for(int setting=0;setting<subtitles::kSettingCount;++setting){
        VrSettings v;v.subtitles=setting;
        Check(WriteVrSettings(t.path/"a",v),"VR9 write");
        Check(ReadVrSettings(t.path/"a").subtitles==setting,"subtitle setting round-trips");
    }
    {std::ifstream f(t.path/"a"/"vr-settings.1");std::string magic;f>>magic;
     std::ifstream g(t.path/"a"/"vr-settings.0");std::string other;g>>other;
     Check(magic=="HPVR_VR11"||other=="HPVR_VR11","writes VR11");}
    VrSettings bad;bad.subtitles=5;Check(!WriteVrSettings(t.path/"b",bad),"invalid setting not written");
    // A VR8 bank (written before subtitles) reads with the default.
    VrSettings v;v.subtitles=3;Check(WriteVrSettings(t.path/"c",v),"write");
    for(int bank=0;bank<2;++bank){
        std::ifstream in(t.path/"c"/("vr-settings."+std::to_string(bank)));std::string line;
        if(!std::getline(in,line))continue;in.close();
        std::istringstream words(line);std::vector<std::string> f;std::string w;while(words>>w)f.push_back(w);
        Check(f.size()==18&&f[0]=="HPVR_VR11"&&f[14]=="3"&&f[15]=="0"&&f[16]=="0","VR11 record layout");
        // Rebuild it as VR8: drop the subtitle field and use the VR8 checksum.
        VrSettings r=ReadVrSettings(t.path/"c");
        std::string v8="HPVR_VR8";for(std::size_t i=1;i<14;++i)v8+=" "+f[i];
        v8+=" "+std::to_string(VrSettingsChecksumV8(r,r.generation));
        std::ofstream out(t.path/"c"/("vr-settings."+std::to_string(bank)),std::ios::trunc);out<<v8<<'\n';out.close();
        const auto read=ReadVrSettings(t.path/"c");
        Check(read.generation==r.generation&&read.subtitles==subtitles::kDefaultSetting,"VR8 bank migrates to the default setting");
        // A VR9 bank (before the open level select) reads as locked.
        {
            std::string old="HPVR_VR9";for(std::size_t i=1;i<15;++i)old+=" "+f[i];
            auto nine=r;nine.subtitles=3;old+=" "+std::to_string(VrSettingsChecksumV9(nine,r.generation));
            std::ofstream o9(t.path/"c"/("vr-settings."+std::to_string(bank)),std::ios::trunc);o9<<old<<'\n';o9.close();
            const auto from9=ReadVrSettings(t.path/"c");
            Check(from9.generation==r.generation&&from9.subtitles==3&&!from9.unlock_levels,"VR9 bank migrates");
        }
        // A VR10 bank (before the steering choice) keeps the open level select.
        {
            std::string old="HPVR_VR10";for(std::size_t i=1;i<15;++i)old+=" "+f[i];
            auto ten=r;ten.subtitles=3;ten.unlock_levels=true;old+=" 1 "+std::to_string(VrSettingsChecksumV10(ten,r.generation));
            std::ofstream o10(t.path/"c"/("vr-settings."+std::to_string(bank)),std::ios::trunc);o10<<old<<'\n';o10.close();
            const auto from10=ReadVrSettings(t.path/"c");
            Check(from10.generation==r.generation&&from10.unlock_levels&&!from10.broom_by_look,"VR10 bank migrates");
        }
        // A VR9 bank with an out-of-range setting is rejected.
        r.subtitles=7;
        std::string v9="HPVR_VR9";for(std::size_t i=1;i<14;++i)v9+=" "+f[i];
        v9+=" 7 "+std::to_string(VrSettingsChecksumV9(r,r.generation));
        std::ofstream o2(t.path/"c"/("vr-settings."+std::to_string(bank)),std::ios::trunc);o2<<v9<<'\n';o2.close();
        Check(ReadVrSettings(t.path/"c").generation!=r.generation,"out-of-range VR9 bank rejected");
        break;
    }
}

void TestMenu(){
    Temporary t;
    QuestFrontEnd front;front.saves=t.path/"saves";front.assets.font=11;front.assets.white=12;
    front.BeginGame();front.ToggleVrMenu();
    vrmenu_test::SelectRow(front,vrmenu::Row::Subtitles);
    Check(front.vr.subtitles==3,"menu starts at default");
    vrmenu_test::A(front);Check(front.vr.subtitles==4&&ReadVrSettings(t.path).subtitles==4,"A cycles and saves");
    front.VrInput({.a=true});Check(front.vr.subtitles==4,"a held button cannot repeat");
    vrmenu_test::Previous(front);Check(front.vr.subtitles==3,"left trigger goes back");
    for(int i=0;i<3;++i)vrmenu_test::Previous(front);
    Check(front.vr.subtitles==0,"to OFF");
    vrmenu_test::Previous(front);Check(front.vr.subtitles==4,"wraps to ALL / WORLD");
    for(int setting=0;setting<subtitles::kSettingCount;++setting){
        front.vr.subtitles=setting;
        Check(front.VrView().rows[front.selection].value==subtitles::SettingLabel(setting),"the row shows the choice");
    }
}

void TestStrings(){
    const auto s=Synthetic();
    Check(subtitles::DialogueText(s,"hag_012")=="Hello there, Harry!","dialogue lookup is case-folded");
    // Retail Narrator.DeliverDialog skips ids whose caps() contains EMOTIV.
    Check(subtitles::DialogueText(s,"EmotiveRon3").empty()&&subtitles::DialogueText(s,"EmotiveDracoMalfoy11").empty(),"emote ids are not captioned");
    Check(subtitles::IsEmotiveId("emotiveron3")&&subtitles::IsEmotiveId("xEMOTIVx")&&!subtitles::IsEmotiveId("EMOTI")&&!subtitles::IsEmotiveId("HAG_012"),"EMOTIV match");
    Check(subtitles::CutsceneLineText(s,"EmotiveRon3").empty()&&subtitles::CutsceneLineText(s,"<EmotiveDracoMalfoy11>").empty(),"cutscene emote ids are silent");
    Check(subtitles::CutsceneLineText(s,"Emotive grunt, not a dialogue id").empty(),"a literal TALK argument with EMOTIV is silent too");
    Check(subtitles::PromptText(s,"ingame_help_28")=="WRONG WAY!","owned prompt (trimmed)");
    Check(subtitles::PromptText(s,"hit_malfoy_text")=="Pull the trigger to bump Malfoy!","VR wording replaces CONTROL key");
    Check(subtitles::PromptText(s,"INGAME_HELP_25 ")=="Point the wand at a square and pull the trigger","VR chess wording, key folded");
    for(const auto& prompt:subtitles::kOwnPrompts)Check(subtitles::PromptText({},prompt.key)==prompt.text,"own prompts need no game text");
    Check(subtitles::PromptText(s,"no_such_key").empty(),"missing prompt is empty");
    // Every key the scenes raise has VR wording or owned text.
    for(const auto key:{remchase::kWrongWayKey,remchase::kBumpPromptKey,chess::kHelpPopupKey,flykeys::kCatchPromptKey})
        Check(!subtitles::PromptText(s,key).empty()||key==flykeys::kCatchPromptKey,"scene prompt resolves");
    Check(!subtitles::PromptText({},flykeys::kCatchPromptKey).empty(),"catch prompt has VR wording");
    // Cutscene arguments.
    Check(subtitles::CutsceneLineText(s,"HAG_012")=="Hello there, Harry!","bare id");
    Check(subtitles::CutsceneLineText(s,"(offyego) <HAG_012>")=="Hello there, Harry!","emote <id>");
    Check(subtitles::CutsceneLineText(s,"Bloody hell!")=="Bloody hell!","subtitle text resolves to its own line");
    Check(subtitles::CutsceneLineText(s,"Stop right there, first-year.  You may not pass. ")=="stop right there, first-year. you may not pass.",
          "literal Crabbe text shown (glyph font upper-cases)");
    Check(subtitles::CutsceneLineText(s,"").empty()&&subtitles::CutsceneLineText(s,"   ").empty(),"empty");
    Check(subtitles::CutsceneLineText(s,"NotAKey").empty(),"unknown id is silent");
}

void TestTiming(){
    using namespace subtitles;
    Check(LineSeconds(Source::Voiced,2.0F)==2.0F+kVoicedTailSeconds,"voiced = clip + tail");
    Check(LineSeconds(Source::Voiced,.2F)==kMinimumSeconds,"short voiced lines stay readable");
    Check(LineSeconds(Source::Literal,9)==dialogue::kLiteralLineSeconds,"literal = retail 3 s");
    Check(LineSeconds(Source::Popup,0)==kPromptSeconds&&LineSeconds(Source::Popup,10)==10,"prompt default / explicit");
}

void TestPresenter(){
    using namespace subtitles;
    Presenter p;
    Check(!p.Show(Channel::Dialogue,"Hello",2,Source::Voiced,Mode::Text),"TEXT drops voiced lines");
    Check(!p.Show(Channel::Dialogue,"Hello",2,Source::Literal,Mode::Off),"OFF drops all");
    Check(!p.Show(Channel::Dialogue,"   ",2,Source::Literal,Mode::All),"blank text drops");
    Check(!p.Show(Channel::Dialogue,"Hi",0,Source::Literal,Mode::All),"zero duration drops");
    Check(p.generation==0&&!p.Visible(),"nothing shown yet");
    Check(p.Show(Channel::Dialogue,"Stop right there",3,Source::Literal,Mode::Text),"literal shows");
    Check(p.generation==1&&p.shown==1&&p.Lines(Channel::Dialogue)->front()=="STOP RIGHT THERE","upper-case glyph line");
    Check(p.Show(Channel::Prompt,"WRONG WAY!",4,Source::Popup,Mode::Text)&&p.Lines(Channel::Prompt),"prompt has its own slot");
    p.Advance(2.9F);Check(p.Lines(Channel::Dialogue)&&p.generation==2,"still showing");
    p.Advance(.2F);Check(!p.Lines(Channel::Dialogue)&&p.Lines(Channel::Prompt)&&p.generation==3,"line expires on time");
    p.Hide(Channel::Prompt);Check(!p.Visible()&&p.generation==4,"hide");
    p.Hide(Channel::Prompt);Check(p.generation==4,"hiding nothing changes nothing");
    p.Advance(-1);p.Advance(std::numeric_limits<float>::quiet_NaN());Check(p.generation==4,"bad steps ignored");
    // Paging: 3 lines of 44 columns per page, time split by length.
    std::string long_text;for(unsigned i=0;i<25;++i)long_text+="word"+std::to_string(i)+" ";
    const auto pages=Pages(long_text);
    Check(pages.size()==2&&pages[0].size()==kMaxLines,"long line pages");
    for(const auto& page:pages)for(const auto& l:page)Check(l.size()<=kColumns,"wrapped to the column limit");
    Check(p.Show(Channel::Dialogue,long_text,10,Source::Voiced,Mode::All),"voiced shows in ALL");
    const auto first=p.generation;const auto end0=p.slots[0]->page_ends[0];
    Check(end0>5&&end0<10&&p.slots[0]->page_ends.back()==10,"page time proportional to text");
    p.Advance(end0-.01F);Check(p.slots[0]->page==0&&p.generation==first,"first page");
    p.Advance(.02F);Check(p.slots[0]->page==1&&p.generation==first+1,"flips to page 2");
    p.Clear();Check(!p.Visible()&&p.generation==first+2,"clear");
    p.Show(Channel::Dialogue,"a",1,Source::Literal,Mode::Text);p.Show(Channel::Dialogue,"b",1,Source::Literal,Mode::Text);
    Check(p.Lines(Channel::Dialogue)->front()=="B"&&p.shown==5,"a new line replaces the old one");
}

void TestLayout(){
    using namespace subtitles;
    Presenter p;
    Check(PanelQuads(p,1,2).empty(),"nothing visible, no quads");
    p.Show(Channel::Dialogue,"Stop right there, first-year.",3,Source::Literal,Mode::Text);
    auto quads=PanelQuads(p,1,2);
    std::size_t glyphs=0;for(const char c:std::string("STOPRIGHTTHERE,FIRST-YEAR."))glyphs+=c!=' ';
    Check(quads.size()==1+glyphs&&quads.front().texture==2&&quads.front().tint==kBoxTint,"box then glyphs");
    const auto& box=quads.front();
    Check(std::abs(box.y+box.h-kDialogueBottom)<.01F&&std::abs(box.x+box.w/2-320)<.01F,"dialogue box low and centred");
    for(std::size_t i=1;i<quads.size();++i){
        const auto& q=quads[i];
        Check(q.texture==1&&q.tint==kDialogueTint&&q.x>=box.x&&q.x+q.w<=box.x+box.w&&q.y>=box.y&&q.y+q.h<=box.y+box.h,"glyph inside its box");
        Check(q.uw==5.0F/256&&q.vh==7.0F/256,"front-end 5x7 font cell");
    }
    // 'S' -> atlas cell (83%16, 83/16) = (3,5).
    Check(std::abs(quads[1].u-float(3*16+2)/256)<1e-6F&&std::abs(quads[1].v-float(5*16+2)/256)<1e-6F,"glyph UV");
    p.Show(Channel::Prompt,"WRONG WAY!",4,Source::Popup,Mode::Text);
    quads=PanelQuads(p,1,2);
    unsigned boxes=0;for(const auto& q:quads)if(q.texture==2){++boxes;if(q.y<240)Check(std::abs(q.y-kPromptTop)<.01F,"prompt box high");}
    Check(boxes==2,"one box per channel");
    // Worst case fits the GPU buffer and the 640x480 frame.
    std::string full;for(unsigned i=0;i<kColumns*kMaxLines*2;++i)full+='W';
    p.Show(Channel::Dialogue,full,3,Source::Literal,Mode::Text);p.Show(Channel::Prompt,full,3,Source::Popup,Mode::Text);
    quads=PanelQuads(p,1,2);
    Check(quads.size()<=kQuadCapacity&&quads.size()*6<=kVertexCapacity,"capacity");
    for(const auto& q:quads)Check(q.x>=0&&q.x+q.w<=640&&q.y>=0&&q.y+q.h<=480,"inside the menu frame");
}

void TestDialogueIndex(){
    FrontAssets a;
    for(const char* name:{"RON_001","spell_dud","FRED_GEORGE_001","HAG_012"}){hpvr::wand::Hp1MpegSound s;s.object_name=name;a.gameplay_audio.push_back(s);}
    a.story.resize(14);  // the opening book: 19 for entry 0, entry 1 skipped, then 20, 21...
    Check(subtitles::GameplayDialogueName(a,19)=="RON_001","first gameplay line");
    Check(subtitles::GameplayDialogueName(a,20)=="FRED_GEORGE_001"&&subtitles::GameplayDialogueName(a,21)=="HAG_012","skips the cast channel");
    Check(subtitles::GameplayDialogueName(a,22).empty()&&subtitles::GameplayDialogueName(a,5).empty()&&subtitles::GameplayDialogueName(a,18).empty(),
          "story pages, intro lines and out of range have no name");
    a.story.resize(13);  // map 28 carries story book 6
    Check(subtitles::GameplayDialogueName(a,17).empty()&&subtitles::GameplayDialogueName(a,18)=="RON_001"&&
          subtitles::GameplayDialogueName(a,20)=="HAG_012"&&subtitles::GameplayDialogueName(a,21).empty(),"a shorter book moves every index");
}

void TestOwned(const std::filesystem::path& root){
    subtitles::Strings s;std::string error;
    Check(subtitles::LoadStrings(root,&s,&error),"owned hpdialog.int and pickup.int load");
    Check(subtitles::DialogueText(s,"111DumbledoreInfo1").starts_with("Welcome to Hogwarts"),"owned dialogue line");
    Check(!flow::Localize(s.dialog,"all","EmotiveRon3").empty()&&subtitles::DialogueText(s,"EmotiveRon3").empty()&&
          subtitles::DialogueText(s,"EmotiveDracoMalfoy11").empty(),"owned emote lines exist but are not captioned");
    Check(subtitles::PromptText(s,remchase::kWrongWayKey)=="WRONG WAY!","owned wrong-way prompt");
    Check(flow::Localize(s.pickup,"all",remchase::kBumpPromptKey).find("CONTROL")!=std::string::npos,"first hit_malfoy_text wins (keyboard text)");
    for(const auto& prompt:subtitles::kVrPrompts)
        Check(!flow::Localize(s.pickup,"all",prompt.key).empty(),"every VR-worded key exists in owned pickup.int");
    for(const auto key:{remchase::kWrongWayKey,remchase::kBumpPromptKey,chess::kHelpPopupKey,flykeys::kCatchPromptKey})
        Check(!subtitles::PromptText(s,key).empty(),"every scene prompt resolves");
    // Every owned dialogue line lays out within the panel limits.
    std::size_t lines=0,max_pages=0;
    for(const auto& [key,text]:subtitles::DialogSection(s)){
        const auto pages=subtitles::Pages(text);
        if(pages.empty())continue;++lines;max_pages=std::max(max_pages,pages.size());
        subtitles::Presenter p;Check(p.Show(subtitles::Channel::Dialogue,text,5,subtitles::Source::Voiced,subtitles::Mode::All),"owned line shows");
        Check(subtitles::PanelQuads(p,0,1).size()<=subtitles::kQuadCapacity,"owned line fits");
    }
    Check(lines>1000,"owned hpdialog.int has the full dialogue table");
    std::cout<<"SUBTITLES_OWNED=PASS dialogue_lines="<<lines<<" max_pages="<<max_pages<<'\n';
}
} // namespace

int main(int argc,char** argv){
    try{
        TestSetting();TestPersistence();TestMenu();TestStrings();TestTiming();TestPresenter();TestLayout();TestDialogueIndex();
        if(argc>1)TestOwned(argv[1]);
        std::cout<<"SUBTITLES_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"SUBTITLES_TESTS=FAIL "<<e.what()<<'\n';return 1;}
}
