// Level select and between-level summary.
#include "hpvr/quest_level_select_ui.h"
#include "hpvr/quest_world_audio.h"

#include <algorithm>
#include <cstdint>
#include <sstream>

namespace hpvr::quest::levels {
namespace {

std::string Upper(std::string_view text){
    std::string s(text);
    for(auto& c:s)if(c>='a'&&c<='z')c=static_cast<char>(c-('a'-'A'));
    return s;
}
std::string Lower(std::string_view text){
    std::string s(text);
    for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    return s;
}
// "level_name_07" -> 7; nullopt unless the suffix is all digits.
std::optional<unsigned> Index(std::string_view key,std::string_view prefix){
    if(!key.starts_with(prefix)||key.size()==prefix.size()||key.size()>prefix.size()+3)return std::nullopt;
    unsigned n=0;
    for(const char c:key.substr(prefix.size())){if(c<'0'||c>'9')return std::nullopt;n=n*10U+unsigned(c-'0');}
    return n;
}

// Same quad encoding as QuestFrontEnd::Quads: 640x480 panel units, the owned
// 16x16 ASCII font atlas and the white tile.
struct Painter {
    const FrontAssets& assets;
    std::vector<FrontQuad>& out;
    void Tile(float x,float y,float w,float h,std::uint32_t texture,std::uint32_t tint=0xffffff)const{
        const float cw=std::min(w,640-x),ch=std::min(h,480-y);
        if(cw>0&&ch>0)out.push_back({x,y,cw,ch,0,0,cw/w,ch/h,texture,tint});
    }
    void Text(std::string_view s,float x,float y,float scale,std::uint32_t color)const{
        for(const unsigned char raw:s){unsigned char ch=raw;if(ch>='a'&&ch<='z')ch=static_cast<unsigned char>(ch-32);
            if(ch!=' '&&ch<128)out.push_back({x,y,5*scale,7*scale,
                float(ch%16*16+2)/256,float(ch/16*16+2)/256,5.0F/256,7.0F/256,assets.font,color});
            x+=6*scale;}
    }
    void Centered(std::string_view s,float y,float scale,std::uint32_t color)const{
        Text(s,std::max(16.0F,320-float(s.size())*3*scale),y,scale,color);
    }
};

// Greedy word wrap; the last allowed line ends with "..." when text remains.
std::vector<std::string> Wrap(std::string_view text,std::size_t columns,std::size_t max_lines){
    std::vector<std::string> lines;std::istringstream words{std::string(text)};std::string word,line;
    bool truncated=false;
    while(words>>word){
        if(word.size()>columns)word.resize(columns);
        if(!line.empty()&&line.size()+1+word.size()>columns){
            if(lines.size()+1==max_lines){truncated=true;break;}
            lines.push_back(line);line.clear();
        }
        if(!line.empty())line+=' ';line+=word;
    }
    if(!line.empty()&&lines.size()<max_lines){
        if(truncated){if(line.size()+3>columns)line.resize(columns-3);line+="...";}
        lines.push_back(line);
    }
    return lines;
}

// Levels layout.
constexpr float kRowTop=84,kRowPitch=29,kRowLeft=70,kRowWidth=500;
constexpr float kBoxTop=372;
float RowY(unsigned row){return kRowTop+kRowPitch*float(row);}

// Summary layout: field anchors (right edge of the number) and rows.
constexpr std::array<unsigned,4> kHouseOrder{3,2,0,1}; // Gryffindor, Slytherin, Ravenclaw, Hufflepuff.
constexpr std::array<std::string_view,4> kHouseNames{"RAVENCLAW","HUFFLEPUFF","SLYTHERIN","GRYFFINDOR"};
constexpr std::array<std::uint32_t,4> kHouseTints{0x8a4a1e,0x3cc8e6,0x3c8c28,0x2828c8};
constexpr unsigned kBarSteps=20;
constexpr float kBarLeft=250,kBarWidth=220,kDigitScale=1.8F;
float HouseRowY(unsigned house){
    for(unsigned i=0;i<kHouseOrder.size();++i)if(kHouseOrder[i]==house)return 136+28*float(i);
    return 136;
}
struct FieldAnchor { float right,y; };
FieldAnchor SummaryAnchor(unsigned field){
    if(field<4)return {580,HouseRowY(field)};
    switch(field){
    case 4:return {580,262};             // +points this level
    case 5:return {580,302};             // beans total
    case 6:return {450,302};             // +beans this level
    case 7:return {580,332};             // cards total
    case 8:return {450,332};             // +cards this level
    default:return {580,362};            // stars
    }
}

enum class OverlayKind : std::uint8_t { tag, done, hint, digit, plus, bar, earned, stars, next };
struct Overlay { OverlayKind kind; unsigned a=0,b=0,c=0; };

std::string OverlayKey(const Overlay& o){
    const auto n=[](unsigned v){return std::to_string(v);};
    switch(o.kind){
    case OverlayKind::tag:return "lvl_tag_"+n(o.a)+"_"+n(o.b);
    case OverlayKind::done:return "lvl_done_"+n(o.a)+"_"+n(o.b);
    case OverlayKind::hint:return "lvl_hint_"+n(o.a);
    case OverlayKind::digit:return "sum_digit_"+n(o.a)+"_"+n(o.b)+"_"+n(o.c);
    case OverlayKind::plus:return "sum_plus_"+n(o.a)+"_"+n(o.b);
    case OverlayKind::bar:return "sum_bar_"+n(o.a)+"_"+n(o.b);
    case OverlayKind::earned:return "sum_earned";
    case OverlayKind::stars:return "sum_stars";
    case OverlayKind::next:return "sum_next_"+n(o.a);
    }
    return "lvl_unknown";
}

std::vector<FrontQuad> OverlayQuads(const QuestFrontEnd& front,const Overlay& o,const std::vector<LevelSelectPage>& pages){
    std::vector<FrontQuad> out;const Painter p{front.assets,out};
    switch(o.kind){
    case OverlayKind::tag:{
        const auto at=FindLevelSelectRow(pages,o.a);if(!at)break;
        const auto tag=RowStatusTag(static_cast<LevelRowStatus>(o.b));if(tag.empty())break;
        const auto status=static_cast<LevelRowStatus>(o.b);
        const std::uint32_t color=status==LevelRowStatus::completed?0x7fe07fU:status==LevelRowStatus::locked?0x9999ffU:0x8c8c8cU;
        p.Text(tag,kRowLeft+kRowWidth-12-float(tag.size())*9,RowY(at->row)+1,1.5F,color);
        break;}
    case OverlayKind::done:{
        if(o.a>=pages.size())break;
        p.Centered("COMPLETED "+std::to_string(o.b)+" OF "+std::to_string(pages[o.a].maps.size()),64,1.3F,0x46342b);
        break;}
    case OverlayKind::hint:
        p.Text(static_cast<LevelRowStatus>(o.a)==LevelRowStatus::locked?"FINISH THE LEVEL BEFORE IT TO UNLOCK":
            "NOT PORTED YET - DEVELOPER LISTING ONLY",kRowLeft+10,kBoxTop+57,1.35F,0x9999ff);
        break;
    case OverlayKind::digit:{
        const auto anchor=SummaryAnchor(o.a);
        const float x=anchor.right-float(o.b+1)*6*kDigitScale;
        p.Text(std::string(1,static_cast<char>('0'+o.c)),x,anchor.y,kDigitScale,o.a==4||o.a==6||o.a==8?0x7fe07fU:0xffffffU);
        break;}
    case OverlayKind::bar:
        if(o.b)p.Tile(kBarLeft,HouseRowY(o.a)+1,kBarWidth*float(o.b)/float(kBarSteps),11,front.assets.white,kHouseTints[o.a%4]);
        break;
    case OverlayKind::earned:
        p.Text("POINTS THIS LEVEL",80,262,1.6F,0xd2beaa);
        break;
    case OverlayKind::plus:{
        // "+" just left of a gain of o.b digits.
        const auto anchor=SummaryAnchor(o.a);
        p.Text("+",anchor.right-float(o.b+1)*6*kDigitScale,anchor.y,kDigitScale,0x7fe07f);
        break;}
    case OverlayKind::stars:p.Text("CHALLENGE STARS",80,362,1.6F,0xd2beaa);break;
    case OverlayKind::next:
        if(const auto* map=FindQuestMap(o.a))p.Centered("NEXT: "+std::string(map->menu_title),396,1.8F,0xc7eaff);
        break;
    }
    return out;
}

std::vector<Overlay> ActiveOverlays(const QuestFrontEnd& front,const std::vector<LevelSelectPage>& pages){
    std::vector<Overlay> overlays;
    if(front.screen==FrontScreen::Levels&&!pages.empty()){
        const auto page=std::min<unsigned>(front.level_ui.page,static_cast<unsigned>(pages.size()-1));
        unsigned done=0;
        for(const auto map:pages[page].maps){
            const auto status=RowStatus(map,front.level_ui.unlocks);
            done+=status==LevelRowStatus::completed?1U:0U;
            if(!RowStatusTag(status).empty())overlays.push_back({OverlayKind::tag,map,static_cast<unsigned>(status)});
        }
        overlays.push_back({OverlayKind::done,page,done});
        if(front.selection<pages[page].maps.size()){
            const auto status=RowStatus(pages[page].maps[front.selection],front.level_ui.unlocks);
            if(!RowStartable(status))overlays.push_back({OverlayKind::hint,static_cast<unsigned>(status)});
        }
    }
    if(front.screen==FrontScreen::LevelSummary){
        const auto& s=front.level_ui.summary;
        unsigned top=1;for(const auto house:s.houses)top=std::max(top,house);
        for(unsigned house=0;house<4;++house)
            overlays.push_back({OverlayKind::bar,house,static_cast<unsigned>((std::uint64_t(s.houses[house])*kBarSteps+top-1)/top)});
        if(s.earned_known)overlays.push_back({OverlayKind::earned});
        if(s.stars)overlays.push_back({OverlayKind::stars});
        for(unsigned field=0;field<kSummaryFieldCount;++field){
            if((field==4||field==6||field==8)&&!s.earned_known)continue;
            if(field==9&&!s.stars)continue;
            auto value=SummaryField(s,field);unsigned place=0;
            do{overlays.push_back({OverlayKind::digit,field,place++,value%10});value/=10;}while(value&&place<kSummaryDigitPlaces);
            if(field==4||field==6||field==8)overlays.push_back({OverlayKind::plus,field,place});
        }
        if(FindQuestMap(s.to_map))overlays.push_back({OverlayKind::next,s.to_map});
    }
    return overlays;
}

std::vector<FrontQuad> LevelSelectPageQuads(const QuestFrontEnd& front,const std::vector<LevelSelectPage>& pages){
    std::vector<FrontQuad> out;const Painter p{front.assets,out};
    for(unsigned i=0;i<6;++i)p.Tile(float(i%3*256),float(i/3*256),256,256,front.assets.paper[i]);
    p.Centered("LEVEL SELECT",16,2,0xc7eaff);
    if(pages.empty())return out;
    const auto page=CurrentLevelPage(front);
    const auto& rows=pages[page].maps;
    const auto* chapter=FindChapter(pages[page].chapter);
    const std::string header="CHAPTER "+std::to_string(pages[page].chapter)+": "+std::string(chapter?chapter->title:"");
    p.Centered(header,42,1.8F,0xffe164);
    if(pages.size()>1){
        // The owned font has no '<'; the owned folio arrows mark the chapter push.
        p.Tile(kRowLeft-6,30,64,40,front.assets.arrow_left);p.Tile(kRowLeft+kRowWidth-58,30,64,40,front.assets.arrow_right);
        p.Text(std::to_string(page+1)+" / "+std::to_string(pages.size()),548,12,1.4F,0x46342b);
    }
    for(unsigned row=0;row<=rows.size();++row){
        const float y=RowY(row);const bool selected=row==front.selection;
        p.Tile(kRowLeft,y-6,kRowWidth,25,front.assets.white,selected?0x6f5124U:0x20180eU);
        const std::string label=row<rows.size()?std::string(FindQuestMap(rows[row])->menu_title):"BACK";
        p.Text(label,kRowLeft+25,y,1.7F,selected?0xe6f4ffU:0xaaaaaaU);
        if(selected)p.Text(">",kRowLeft+6,y,1.7F,0xffffff);
    }
    p.Tile(kRowLeft,kBoxTop,kRowWidth,72,front.assets.white,0x20180e);
    if(front.selection<rows.size()){
        const auto text=LookupLevelText(front.assets.level_text,rows[front.selection]);
        p.Text(text.title,kRowLeft+10,kBoxTop+7,1.5F,0xffe164);
        const auto lines=Wrap(Upper(text.objective),57,2);
        for(unsigned i=0;i<lines.size();++i)p.Text(lines[i],kRowLeft+10,kBoxTop+26+15*float(i),1.35F,0xffffff);
    }else p.Text("RETURN TO THE MAIN MENU",kRowLeft+10,kBoxTop+7,1.5F,0xffe164);
    p.Text("STICK: SELECT  LEFT/RIGHT: CHAPTER  TRIGGER: START  B: BACK",76,456,1.4F,0xffffff);
    return out;
}

std::vector<FrontQuad> LevelSummaryPageQuads(const QuestFrontEnd& front){
    std::vector<FrontQuad> out;const Painter p{front.assets,out};const auto& table=front.assets.level_text;
    p.Tile(0,0,640,480,front.assets.white,0x140a05);
    p.Tile(14,14,612,452,front.assets.white,0x26160a);
    p.Centered(Upper(ReportCardLabel(table,0,"REPORT CARD")),26,2.6F,0xcd78ff);
    const auto* from=FindQuestMap(front.assets.map_id);
    p.Centered(std::string(from?from->menu_title:"LEVEL")+" COMPLETE",68,2,0xffe164);
    p.Text(Upper(ReportCardLabel(table,2,"HOUSE POINTS")),80,104,1.8F,0xc7eaff);
    for(const auto house:kHouseOrder){
        const float y=HouseRowY(house);
        p.Text(kHouseNames[house],80,y,1.6F,house==campaign::kGryffindor?0xffe164U:0xffffffU);
        p.Tile(kBarLeft,y+1,kBarWidth,11,front.assets.white,0x140a05);
    }
    // Labels stop left of a 3-digit gain ("+" at x 418); longer owned text is cut.
    p.Text(Upper(ReportCardLabel(table,3,"BEANS")).substr(0,36),80,302,1.5F,0xd2beaa);
    p.Text(Upper(ReportCardLabel(table,1,"WIZARD CARDS")).substr(0,36),80,332,1.5F,0xd2beaa);
    p.Tile(42,428,556,32,front.assets.white,0x875f19);
    p.Centered("TRIGGER OR B: CONTINUE",436,2,0xffffff);
    return out;
}

// (index + step) modulo count for a step of -1 or +1.
unsigned Wrapped(unsigned index,int step,unsigned count){
    return count?static_cast<unsigned>((static_cast<long long>(index)+step+static_cast<long long>(count))%static_cast<long long>(count)):0U;
}

// LevelEntry snapshot of the current progress.
LevelEntry Snapshot(const QuestFrontEnd& front){
    const auto& p=front.progress;LevelEntry e;
    e.valid=true;e.map_id=p.map_id;e.generation=p.generation;e.houses=p.house_points;
    e.beans=front.ReportValue(0);e.cards=front.ReportValue(1);
    // Songs and help popups a level played on its own are not progress in it.
    e.fresh=p.collected_beans.empty()&&p.challenge_stars==0&&std::ranges::all_of(p.activated_events,[&](std::int32_t ref){
        return world_audio::IsPresentationMemory(ref)||std::ranges::any_of(front.assets.music_cues,[&](const auto& cue){return cue.actor_reference==ref;});});
    return e;
}

} // namespace

bool AcceptHpMenuLine(std::string_view section,std::string_view line,LevelTextTable* table){
    while(!section.empty()&&(section.back()=='\r'||section.back()==' '))section.remove_suffix(1);
    if(!table||Lower(section)!="[text]")return false;
    while(!line.empty()&&(line.back()=='\r'||line.back()=='\n'))line.remove_suffix(1);
    const auto eq=line.find('=');if(eq==std::string_view::npos)return false;
    const auto key=Lower(line.substr(0,eq));const auto value=line.substr(eq+1);
    if(const auto n=Index(key,"level_name_")){table->by_index[*n].title=std::string(value);return true;}
    if(const auto n=Index(key,"objective_")){table->by_index[*n].objective=std::string(value);return true;}
    if(const auto n=Index(key,"report_card_");n&&*n>=1&&*n<=table->report_card.size()){table->report_card[*n-1]=std::string(value);return true;}
    return false;
}

LevelText LookupLevelText(const LevelTextTable& table,unsigned map_id){
    LevelText text;const auto* map=FindQuestMap(map_id);if(!map)return text;
    if(const auto found=table.by_index.find(map->dobby_index);found!=table.by_index.end()){
        text.title=Upper(found->second.title);text.objective=found->second.objective;
    }
    if(text.title.empty())text.title=std::string(map->menu_title);
    return text;
}

std::string ReportCardLabel(const LevelTextTable& table,unsigned index,std::string_view fallback){
    if(index<table.report_card.size()&&!table.report_card[index].empty())return table.report_card[index];
    return std::string(fallback);
}

void RefreshLevelUnlocks(QuestFrontEnd& front){
    std::uint32_t reached=0,completed=0;
    for(unsigned slot=0;slot<3;++slot){
        ProgressSave save;
        if(!ReadProgress(front.saves,slot,&save))continue;
        if(save.map_id<32)reached|=1U<<save.map_id;
        completed|=save.completed_maps;
    }
    front.level_ui.unlocks=ComputeLevelUnlocks(reached,completed,front.level_ui.unlocks.unlock_all);
}

unsigned CurrentLevelPage(const QuestFrontEnd& front){
    const auto count=static_cast<unsigned>(LevelSelectPages().size());
    return count?std::min(front.level_ui.page,count-1):0U;
}
unsigned LevelSelectRowCount(const QuestFrontEnd& front){
    const auto pages=LevelSelectPages();
    return pages.empty()?1U:static_cast<unsigned>(pages[CurrentLevelPage(front)].maps.size())+1U;
}
std::optional<unsigned> LevelSelectRowMap(const QuestFrontEnd& front,unsigned row){
    const auto pages=LevelSelectPages();if(pages.empty())return std::nullopt;
    const auto& maps=pages[CurrentLevelPage(front)].maps;
    if(row>=maps.size())return std::nullopt;
    return maps[row];
}

void OpenLevelSelect(QuestFrontEnd& front){
    RefreshLevelUnlocks(front);
    front.screen=FrontScreen::Levels;front.level_ui.page=0;front.selection=0;
}
void ReturnToLevelSelect(QuestFrontEnd& front){
    front.screen=FrontScreen::Levels;front.selection=0;
    if(const auto at=FindLevelSelectRow(LevelSelectPages(),front.selected_map)){front.level_ui.page=at->page;front.selection=at->row;}
}

FrontAction LevelScreensInput(QuestFrontEnd& front,int step,bool press,bool cancel,int page_step){
    if(front.screen==FrontScreen::LevelSummary){
        if(!press&&!cancel)return FrontAction::None;
        front.BeginGame();return FrontAction::ContinueTravel;
    }
    if(front.screen!=FrontScreen::Levels)return FrontAction::None;
    const auto pages=LevelSelectPages();
    const auto page_count=static_cast<unsigned>(pages.size());
    if(page_step&&page_count>1){
        front.level_ui.page=Wrapped(CurrentLevelPage(front),page_step,page_count);
        front.selection=std::min(front.selection,LevelSelectRowCount(front)-1);
    }
    const auto count=LevelSelectRowCount(front);
    front.selection=std::min(front.selection,count-1);
    if(step)front.selection=Wrapped(front.selection,step,count);
    if(cancel){front.screen=FrontScreen::Main;front.selection=4;return FrontAction::None;}
    if(!press)return FrontAction::None;
    const auto map=LevelSelectRowMap(front,front.selection);
    if(!map){front.screen=FrontScreen::Main;front.selection=4;return FrontAction::None;}
    // Locked and not-ported rows stay put; their hint is on screen.
    if(!RowStartable(RowStatus(*map,front.level_ui.unlocks)))return FrontAction::None;
    front.selected_map=*map;front.RefreshSlots();front.screen=FrontScreen::LevelSlots;front.selection=0;
    return FrontAction::None;
}

void ObserveLevelEntry(QuestFrontEnd& front){
    auto& entry=front.level_ui.entry;
    switch(front.screen){
    case FrontScreen::Main:case FrontScreen::Slots:case FrontScreen::Slot:case FrontScreen::Replace:
    case FrontScreen::Levels:case FrontScreen::LevelSlots:case FrontScreen::LevelStart:case FrontScreen::Quidditch:
        entry.valid=false;return;
    case FrontScreen::Game:break;
    default:return;
    }
    if(entry.valid&&entry.map_id==front.progress.map_id&&front.progress.generation>=entry.generation)return;
    entry=Snapshot(front);
}

LevelSummary MakeLevelSummary(const QuestFrontEnd& front,unsigned to_map){
    const auto& p=front.progress;const auto& e=front.level_ui.entry;
    LevelSummary s;s.from_map=p.map_id;s.to_map=to_map;s.houses=p.house_points;
    s.beans=front.ReportValue(0);s.cards=front.ReportValue(1);s.stars=TotalStars(p);
    s.earned_known=e.valid&&e.fresh&&e.map_id==p.map_id;
    if(s.earned_known){
        const auto gain=[](unsigned now,unsigned then){return now>then?now-then:0U;};
        s.points_earned=gain(p.house_points[campaign::kGryffindor],e.houses[campaign::kGryffindor]);
        s.beans_earned=gain(s.beans,e.beans);s.cards_earned=gain(s.cards,e.cards);
    }
    return s;
}

std::vector<FrontQuad> LevelScreensQuads(const QuestFrontEnd& front,bool include_dynamic){
    const auto pages=LevelSelectPages();
    auto out=front.screen==FrontScreen::LevelSummary?LevelSummaryPageQuads(front):LevelSelectPageQuads(front,pages);
    if(include_dynamic)for(const auto& overlay:ActiveOverlays(front,pages)){
        const auto quads=OverlayQuads(front,overlay,pages);out.insert(out.end(),quads.begin(),quads.end());
    }
    return out;
}

std::string LevelScreensDrawKey(const QuestFrontEnd& front){
    const auto screen=std::to_string(static_cast<int>(front.screen));
    if(front.screen==FrontScreen::LevelSummary)return screen+"_summary";
    return screen+"_"+std::to_string(front.selection)+"_p"+std::to_string(CurrentLevelPage(front));
}

std::vector<std::string> LevelOverlayKeys(const QuestFrontEnd& front){
    std::vector<std::string> keys;
    if(front.screen!=FrontScreen::Levels&&front.screen!=FrontScreen::LevelSummary)return keys;
    for(const auto& overlay:ActiveOverlays(front,LevelSelectPages()))keys.push_back(OverlayKey(overlay));
    return keys;
}

std::vector<std::pair<std::string,std::vector<FrontQuad>>> LevelScreenBakes(QuestFrontEnd& layout){
    std::vector<std::pair<std::string,std::vector<FrontQuad>>> bakes;
    const auto pages=LevelSelectPages();
    const auto bake=[&](const Overlay& o){bakes.emplace_back(OverlayKey(o),OverlayQuads(layout,o,pages));};
    layout.screen=FrontScreen::Levels;
    for(unsigned page=0;page<pages.size();++page){
        layout.level_ui.page=page;
        for(unsigned row=0;row<=pages[page].maps.size();++row){
            layout.selection=row;bakes.emplace_back(LevelScreensDrawKey(layout),LevelScreensQuads(layout,false));
        }
        for(unsigned done=0;done<=pages[page].maps.size();++done)bake({OverlayKind::done,page,done});
        for(const auto map:pages[page].maps)for(const auto status:kLevelRowStatuses)
            if(!RowStatusTag(status).empty())bake({OverlayKind::tag,map,static_cast<unsigned>(status)});
    }
    for(const auto status:{LevelRowStatus::locked,LevelRowStatus::not_ported})bake({OverlayKind::hint,static_cast<unsigned>(status)});
    layout.screen=FrontScreen::LevelSummary;layout.selection=0;
    bakes.emplace_back(LevelScreensDrawKey(layout),LevelScreensQuads(layout,false));
    for(unsigned house=0;house<4;++house)for(unsigned step=0;step<=kBarSteps;++step)bake({OverlayKind::bar,house,step});
    for(unsigned field=0;field<kSummaryFieldCount;++field)for(unsigned place=0;place<kSummaryDigitPlaces;++place)
        for(unsigned digit=0;digit<10;++digit)bake({OverlayKind::digit,field,place,digit});
    for(const unsigned field:{4U,6U,8U})for(unsigned digits=1;digits<=kSummaryDigitPlaces;++digits)bake({OverlayKind::plus,field,digits});
    bake({OverlayKind::earned});bake({OverlayKind::stars});
    for(const auto& map:kQuestMaps)bake({OverlayKind::next,map.id});
    return bakes;
}

} // namespace hpvr::quest::levels

namespace hpvr::quest {
void QuestFrontEnd::ShowLevelSummary(unsigned to_map){
    levels::ObserveLevelEntry(*this);
    level_ui.summary=levels::MakeLevelSummary(*this,to_map);
    screen=FrontScreen::LevelSummary;selection=0;debug_pinned=false;
    // A held trigger or B from the exit must not dismiss the panel at once.
    confirm_down_=back_down_=stick_down_=horizontal_down_=true;
}
} // namespace hpvr::quest
