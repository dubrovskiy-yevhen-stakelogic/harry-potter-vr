#include "hpvr/quest_frontend_flow.h"
#include "hpvr/quest_campaign_progress.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <sstream>
#include <stdexcept>

namespace hpvr::quest::flow {
namespace {
std::string Fold(std::string_view text){
    std::string s(text);
    for(auto& c:s)if(c>='A'&&c<='Z')c=static_cast<char>(c+('a'-'A'));
    return s;
}
std::string_view Trim(std::string_view s){
    while(!s.empty()&&(s.front()==' '||s.front()=='\t'))s.remove_prefix(1);
    while(!s.empty()&&(s.back()==' '||s.back()=='\t'||s.back()=='\r'||s.back()=='\n'))s.remove_suffix(1);
    return s;
}
bool ReadFile(const std::filesystem::path& file,std::string* out){
    std::ifstream in(file,std::ios::binary);
    if(!in)return false;
    out->assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
    return true;
}
const wand::Hp1ClassDefaultProperty* Property(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=-1){
    for(const auto& p:actor.serialized_properties)
        if(Fold(p.name)==Fold(name)&&(p.array_index==index||(index<=0&&p.array_index<=0)))return &p;
    return nullptr;
}
std::uint32_t Bits(const wand::Hp1ClassDefaultProperty* p,std::uint32_t fallback){
    if(!p||p->value.empty())return fallback;
    if(p->value.size()==1)return p->value[0];
    if(p->value.size()!=4)return fallback;
    return std::uint32_t(p->value[0])|(std::uint32_t(p->value[1])<<8U)|(std::uint32_t(p->value[2])<<16U)|(std::uint32_t(p->value[3])<<24U);
}
bool Boolean(const wand::Hp1ActorVisual& actor,std::string_view name,bool fallback){
    const auto* p=Property(actor,name);
    return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
std::string Text(const wand::Hp1ActorVisual& actor,std::string_view name,std::int64_t index=-1){
    const auto* p=Property(actor,name,index);
    return p&&p->text_value_serialized?p->text_value:std::string{};
}
// FEStoryBookPage cStoryBookPage: two compact ANSI strings (graphic, dialog).
bool CompactString(const std::vector<std::uint8_t>& bytes,std::size_t& at,std::string* out){
    if(at>=bytes.size())return false;
    const unsigned n=bytes[at++];
    if(!n){out->clear();return true;} // Length 0: the empty string (BookPages16 dialog).
    if((n&0xc0U)||n>bytes.size()-at||bytes[at+n-1]!=0)return false;
    out->assign(reinterpret_cast<const char*>(bytes.data()+at),n-1);at+=n;return true;
}
std::int32_t ExportReference(const wand::Hp1PackageLinkTable& table,std::string_view name,std::string_view cls){
    for(const auto& e:table.exports)
        if(e.qualified_class_name==cls&&!e.object_path.empty()&&Fold(e.object_path.back())==Fold(name))return e.reference;
    return 0;
}
// 256x256 RGBA resample of mip 0, as LoadFrontAssets does for menu tiles.
bool Tile256(const std::filesystem::path& package,std::int32_t reference,bool masked,std::vector<std::uint8_t>* out,std::string* error){
    const auto t=wand::load_hp1_p8_texture(package,reference,masked);
    if(t.status!=wand::Hp1ProfileStatus::ok||t.mips.empty()){if(error)*error=t.error.empty()?"texture":t.error;return false;}
    const auto& m=t.mips.front();
    if(!m.width||!m.height||t.rgba8.size()<std::size_t(m.width)*m.height*4){if(error)*error="texture size";return false;}
    out->assign(256*256*4,0);
    for(std::size_t y=0;y<256;++y)for(std::size_t x=0;x<256;++x){
        const auto src=((y*m.height/256)*m.width+x*m.width/256)*4;
        std::copy_n(t.rgba8.begin()+static_cast<std::ptrdiff_t>(src),4,out->begin()+static_cast<std::ptrdiff_t>((y*256+x)*4));
    }
    return true;
}
// Original-work 5x7 glyph rows, identical to the front-end menu font.
const std::map<char,std::array<unsigned char,7>>& Glyphs(){
    static const std::map<char,std::array<unsigned char,7>> glyphs{
        {'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},{'C',{14,17,16,16,16,17,14}},{'D',{30,17,17,17,17,17,30}},
        {'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},{'G',{14,17,16,23,17,17,15}},{'H',{17,17,17,31,17,17,17}},
        {'I',{14,4,4,4,4,4,14}},{'J',{7,2,2,2,18,18,12}},{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
        {'M',{17,27,21,21,17,17,17}},{'N',{17,25,21,19,17,17,17}},{'O',{14,17,17,17,17,17,14}},{'P',{30,17,17,30,16,16,16}},
        {'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},{'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},
        {'U',{17,17,17,17,17,17,14}},{'V',{17,17,17,17,17,10,4}},{'W',{17,17,17,21,21,21,10}},{'X',{17,17,10,4,10,17,17}},
        {'Y',{17,17,10,4,4,4,4}},{'Z',{31,1,2,4,8,16,31}},{'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},
        {'2',{14,17,1,2,4,8,31}},{'3',{30,1,1,14,1,1,30}},{'4',{2,6,10,18,31,2,2}},{'5',{31,16,16,30,1,1,30}},
        {'6',{14,16,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},{'8',{14,17,17,14,17,17,14}},{'9',{14,17,17,15,1,1,14}},
        {'.',{0,0,0,0,0,12,12}},{',',{0,0,0,0,0,4,8}},{'!',{4,4,4,4,4,0,4}},{'?',{14,17,1,2,4,0,4}},
        {'-',{0,0,0,31,0,0,0}},{':',{0,4,4,0,4,4,0}},{'/',{1,2,2,4,8,8,16}},{'\'',{4,4,8,0,0,0,0}},
        {'+',{0,4,4,31,4,4,0}},{'%',{25,25,2,4,8,19,19}},{'(',{2,4,8,8,8,4,2}},{')',{8,4,2,2,2,4,8}},
        {'>',{16,8,4,2,4,8,16}}};
    return glyphs;
}
// Draws 5x7 glyph text into a 640x480 RGBA canvas at an integer scale.
void Raster(std::vector<std::uint8_t>& canvas,std::string_view text,int x,int y,int scale,std::array<std::uint8_t,3> rgb){
    for(const char ch:text){
        if(const auto g=Glyphs().find(ch);g!=Glyphs().end())
            for(int row=0;row<7;++row)for(int col=0;col<5;++col){
                if(!(g->second[static_cast<std::size_t>(row)]&(1U<<(4-col))))continue;
                for(int dy=0;dy<scale;++dy)for(int dx=0;dx<scale;++dx){
                    const int px=x+col*scale+dx,py=y+row*scale+dy;
                    if(px<0||py<0||px>=int(kLevelInfoWidth)||py>=int(kLevelInfoHeight))continue;
                    const auto at=(std::size_t(py)*kLevelInfoWidth+std::size_t(px))*4;
                    canvas[at]=rgb[0];canvas[at+1]=rgb[1];canvas[at+2]=rgb[2];canvas[at+3]=255;
                }
            }
        x+=6*scale;
    }
}
// Glyph quads in the front-end font atlas (the same UV rule as QuestFrontEnd::Quads).
void QuadText(std::vector<FrontQuad>& out,const FrontAssets& assets,std::string_view s,float x,float y,float scale,std::uint32_t color){
    for(const char raw:GlyphText(s)){
        const auto ch=static_cast<unsigned char>(raw);
        if(ch!=' '&&ch<128)out.push_back({x,y,5*scale,7*scale,float(ch%16*16+2)/256,float(ch/16*16+2)/256,5.0F/256,7.0F/256,assets.font,color});
        x+=6*scale;
    }
}
void QuadTile(std::vector<FrontQuad>& out,float x,float y,float w,float h,std::uint32_t t,std::uint32_t tint=0xffffff){
    const float cw=std::min(w,640-x),ch=std::min(h,480-y);
    if(cw>0&&ch>0)out.push_back({x,y,cw,ch,0,0,cw/w,ch/h,t,tint});
}
} // namespace

// ---------------------------------------------------------------------------
TravelTarget ClassifyTravelStem(std::string_view name){
    TravelTarget target;
    target.stem=QuestLevelStem(name);
    if(IsFrontEndStem(target.stem)){target.destination=TravelDestination::front_end;return target;}
    target.map=FindQuestMapByStem(target.stem);
    target.destination=target.map?TravelDestination::campaign_map:TravelDestination::missing;
    return target;
}

// ---------------------------------------------------------------------------
IniSections ParseIniStrings(std::string_view text){
    IniSections sections;std::string section;
    while(!text.empty()){
        const auto end=text.find('\n');
        auto line=Trim(text.substr(0,end));
        text.remove_prefix(end==std::string_view::npos?text.size():end+1);
        if(line.empty()||line.front()==';')continue;
        if(line.front()=='['){
            const auto close=line.find(']');
            section=Fold(line.substr(1,close==std::string_view::npos?std::string_view::npos:close-1));
            continue;
        }
        const auto eq=line.find('=');
        if(eq==std::string_view::npos||eq==0)continue;
        // First definition wins (UE1 GetPrivateProfileString semantics).
        sections[section].try_emplace(Fold(Trim(line.substr(0,eq))),std::string(line.substr(eq+1)));
    }
    return sections;
}
bool LoadIniStrings(const std::filesystem::path& file,IniSections* out,std::string* error){
    std::string text;
    if(!out||!ReadFile(file,&text)){if(error)*error="Missing owned strings: "+file.string();return false;}
    *out=ParseIniStrings(text);return true;
}
std::string Localize(const IniSections& strings,std::string_view section,std::string_view key){
    const auto s=strings.find(Fold(section));
    if(s==strings.end())return {};
    const auto k=s->second.find(Fold(key));
    return k==s->second.end()?std::string{}:k->second;
}

// ---------------------------------------------------------------------------
bool LoadLevelInfoStrings(const std::filesystem::path& root,LevelInfoStrings* out,std::string* error){
    if(!out)return false;
    LevelInfoStrings s;
    if(!LoadIniStrings(root/"system/Dobby.int",&s.dobby,error)||!LoadIniStrings(root/"system/hpmenu.int",&s.menu,error)||
       !LoadIniStrings(root/"system/pickup.int",&s.pickup,error))return false;
    *out=std::move(s);return true;
}
LevelInfoText ResolveLevelInfo(const LevelInfoStrings& strings,std::string_view url,bool hub_flow){
    LevelInfoText info;
    // DrawLevelInfo: URL = Left(URL, InStr(URL, ".")). Directories never reach it.
    if(const auto slash=url.find_last_of("/\\");slash!=std::string_view::npos)url.remove_prefix(slash+1);
    if(const auto dot=url.find('.');dot!=std::string_view::npos)url=url.substr(0,dot);
    info.stem=Fold(Trim(url));
    info.index=Localize(strings.dobby,"text","n_"+info.stem);
    if(info.index.empty())return info;
    info.title=Localize(strings.menu,"text","level_name_"+info.index);
    info.objective=Localize(strings.menu,"text","objective_"+info.index);
    if(hub_flow){
        const auto secret=Localize(strings.dobby,"text","secret_"+info.stem);
        // int(Left(text,1)) and int(Mid(text,2,1)): single digits, "C/S/".
        const auto digit=[&](std::size_t at){return at<secret.size()&&secret[at]>='0'&&secret[at]<='9'?unsigned(secret[at]-'0'):0U;};
        const unsigned cards=digit(0),secrets=digit(2);
        if(cards)info.cards=Localize(strings.pickup,"all","find_wizard_text_0"+std::to_string(cards));
        if(secrets)info.secrets=Localize(strings.pickup,"all","find_secret_text_0"+std::to_string(secrets));
    }
    return info;
}
std::string GlyphText(std::string_view text){
    // Latin-1 0xC0..0xFF without accents; anything else non-printable becomes '?'.
    static constexpr char latin[]="AAAAAAACEEEEIIIIDNOOOOOXOUUUUYTSAAAAAAACEEEEIIIIDNOOOOO/OUUUUYTY";
    std::string out;out.reserve(text.size());
    for(const char raw:text){
        const auto c=static_cast<unsigned char>(raw);
        if(c>='a'&&c<='z')out.push_back(static_cast<char>(c-32));
        else if(c>=0xc0)out.push_back(latin[c-0xc0]);
        else if(c=='\t')out.push_back(' ');
        else if(c>=32&&c<127)out.push_back(static_cast<char>(c));
        else if(c==0x92||c==0x91)out.push_back('\'');
        else out.push_back('?');
    }
    return out;
}
std::vector<std::string> WrapGlyphText(std::string_view text,std::size_t columns){
    std::vector<std::string> lines;std::string line;
    std::istringstream words(GlyphText(text));std::string word;
    while(words>>word){
        while(word.size()>columns){
            if(!line.empty()){lines.push_back(line);line.clear();}
            lines.push_back(word.substr(0,columns));word.erase(0,columns);
        }
        if(!line.empty()&&line.size()+1+word.size()>columns){lines.push_back(line);line.clear();}
        if(!line.empty())line+=' ';
        line+=word;
    }
    if(!line.empty())lines.push_back(line);
    return lines;
}
std::vector<std::uint8_t> ComposeLevelInfoScreen(const std::array<std::vector<std::uint8_t>,6>& tiles,const LevelInfoText& text){
    std::vector<std::uint8_t> canvas(std::size_t(kLevelInfoWidth)*kLevelInfoHeight*4,0);
    for(std::size_t i=3;i<canvas.size();i+=4)canvas[i]=255;
    for(unsigned t=0;t<6;++t){
        if(tiles[t].size()!=256*256*4)continue;
        const unsigned ox=t%3*256,oy=t/3*256;
        for(unsigned y=0;y<256&&oy+y<kLevelInfoHeight;++y)for(unsigned x=0;x<256&&ox+x<kLevelInfoWidth;++x){
            const auto src=(std::size_t(y)*256+x)*4,dst=(std::size_t(oy+y)*kLevelInfoWidth+ox+x)*4;
            std::copy_n(tiles[t].begin()+static_cast<std::ptrdiff_t>(src),3,canvas.begin()+static_cast<std::ptrdiff_t>(dst));
            canvas[dst+3]=255;
        }
    }
    // OrgX = 0.15 * FrameX, ClipX = 0.7 * FrameX, bCenter: centred in [96, 544].
    constexpr int left=96,width=448;
    const auto block=[&](const std::string& s,int y,int scale,int line_height){
        const auto columns=static_cast<std::size_t>(width/(6*scale));
        for(const auto& line:WrapGlyphText(s,columns)){
            const int w=int(line.size())*6*scale-scale;
            Raster(canvas,line,left+(width-w)/2,y,scale,{0,0,0});
            y+=line_height;
        }
        return y;
    };
    if(!text.title.empty())block(text.title,int(0.25F*kLevelInfoHeight),3,26);
    if(!text.objective.empty())block(text.objective,int(0.5F*kLevelInfoHeight),2,20);
    int y=int(0.7F*kLevelInfoHeight);
    if(!text.cards.empty()){block(text.cards,y,2,20);y=int(0.75F*kLevelInfoHeight);}
    if(!text.secrets.empty())block(text.secrets,y,2,20);
    return canvas;
}
bool LoadLevelInfoTiles(const std::filesystem::path& root,std::array<std::vector<std::uint8_t>,6>* out,std::string* error){
    if(!out)return false;
    const auto package=root/"system/HPMenu.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    if(table.status!=wand::Hp1ProfileStatus::ok){if(error)*error="Missing owned HPMenu.u: "+table.error;return false;}
    std::array<std::vector<std::uint8_t>,6> tiles;
    for(unsigned i=0;i<6;++i){
        const auto name="HPLevelInfoBackground"+std::to_string(i+1);
        const auto reference=ExportReference(table,name,"Engine.Texture");
        if(!reference){if(error)*error="Missing owned loading art: "+name;return false;}
        if(!Tile256(package,reference,false,&tiles[i],error))return false;
    }
    *out=std::move(tiles);return true;
}
std::vector<std::uint8_t> BuildLevelInfoScreen(const std::filesystem::path& root,std::string_view url,bool hub_flow,std::string* error){
    LevelInfoStrings strings;std::array<std::vector<std::uint8_t>,6> tiles;
    if(!LoadLevelInfoStrings(root,&strings,error)||!LoadLevelInfoTiles(root,&tiles,error))return {};
    return ComposeLevelInfoScreen(tiles,ResolveLevelInfo(strings,url,hub_flow));
}

// ---------------------------------------------------------------------------
bool LoadStoryBookNames(const std::filesystem::path& root,unsigned book,std::vector<StoryBookPageName>* out,std::string* error){
    if(!out)return false;
    if(!IsStoryBookUsed(book)){if(error)*error="Story book "+std::to_string(book)+" is not used";return false;}
    const auto package=root/"system/HPMenu.u";
    const auto table=wand::inspect_hp1_package_link_table(package);
    const auto cls=table.status==wand::Hp1ProfileStatus::ok?ExportReference(table,"FEStoryBookPage","Core.Class"):0;
    if(!cls){if(error)*error="Missing owned FEStoryBookPage";return false;}
    const auto defaults=wand::inspect_hp1_class_visual_defaults(package,cls);
    const auto key="bookpages"+std::to_string(book);
    std::map<std::int64_t,StoryBookPageName> pages;
    for(const auto& p:defaults.serialized_properties){
        if(Fold(p.name)!=key)continue;
        StoryBookPageName page;std::size_t at=0;
        if(!CompactString(p.value,at,&page.graphic)||!CompactString(p.value,at,&page.dialog)||at!=p.value.size()){
            if(error)*error="Malformed owned story page in "+key;return false;
        }
        pages.emplace(std::max<std::int64_t>(0,p.array_index),std::move(page));
    }
    if(pages.size()!=kRetailStoryPageCounts[book]){
        if(error)*error="Story book "+std::to_string(book)+" has "+std::to_string(pages.size())+" pages, expected "+
            std::to_string(kRetailStoryPageCounts[book]);
        return false;
    }
    std::vector<StoryBookPageName> names;
    for(auto& [index,page]:pages){
        if(index!=static_cast<std::int64_t>(names.size())){if(error)*error="Story page index gap in "+key;return false;}
        names.push_back(std::move(page));
    }
    *out=std::move(names);return true;
}
bool LoadStoryBook(const std::filesystem::path& root,unsigned book,FrontAssets* assets,std::vector<StoryPage>* pages,std::string* error){
    if(!assets||!pages)return false;
    if(book==kCreditsStoryBook){if(error)*error="Book 16 is the end game, not a story book";return false;}
    std::vector<StoryBookPageName> names;
    if(!LoadStoryBookNames(root,book,&names,error))return false;
    try{
        IniSections dialog;
        if(!LoadIniStrings(root/"system/hpdialog.int",&dialog,error))return false;
        const auto subtitle=[&](const std::string& name)->std::string{
            for(const auto& [section,keys]:dialog)if(const auto k=keys.find(Fold(name));k!=keys.end())return k->second;
            throw std::runtime_error("Missing owned story subtitle: "+name);
        };
        const auto story=root/"Textures/StoryBookTest.utx";
        const auto voices=root/"Sounds/AllDialog.uax";
        const auto story_table=wand::inspect_hp1_package_link_table(story);
        const auto voice_table=wand::inspect_hp1_package_link_table(voices);
        if(story_table.status!=wand::Hp1ProfileStatus::ok||voice_table.status!=wand::Hp1ProfileStatus::ok)
            throw std::runtime_error("Missing owned story packages");
        auto textures=assets->textures;
        std::vector<StoryPage> result;
        for(const auto& name:names){
            StoryPage page;page.dialogue_name=name.dialog;page.subtitle=subtitle(name.dialog);
            for(unsigned i=0;i<4;++i){
                const auto tile=name.graphic+"00"+std::to_string(i+1);
                // Same key as LoadFrontAssets, so book-3 tiles are shared.
                const auto key="Textures/StoryBookTest.utx:"+Fold(tile);
                const auto found=std::ranges::find_if(textures,[&](const auto& t){return t.name==key;});
                if(found!=textures.end()){page.tiles[i]=static_cast<std::uint32_t>(found-textures.begin());continue;}
                const auto reference=ExportReference(story_table,tile,"Engine.Texture");
                // Retail DynamicLoadObject returns None and the page shows only
                // paper and text: StoryBookTest.utx carries books 3 and 6 only.
                if(!reference){page.tiles[i]=kMissingStoryTile;continue;}
                FrontTexture texture{key,{}};std::string tile_error;
                if(!Tile256(story,reference,true,&texture.rgba,&tile_error))throw std::runtime_error("Owned story tile "+tile+": "+tile_error);
                page.tiles[i]=static_cast<std::uint32_t>(textures.size());textures.push_back(std::move(texture));
            }
            const auto voice=ExportReference(voice_table,name.dialog,"Engine.Sound");
            if(!voice)throw std::runtime_error("Missing owned story voice: "+name.dialog);
            page.voice=wand::load_hp1_mpeg_sound(voices,voice);
            if(page.voice.status!=wand::Hp1ProfileStatus::ok)throw std::runtime_error("Owned story voice "+name.dialog+": "+page.voice.error);
            result.push_back(std::move(page));
        }
        assets->textures=std::move(textures);*pages=std::move(result);return true;
    }catch(const std::exception& e){if(error)*error=e.what();return false;}
}

StoryBookOutcome StoryBookInterlude::Begin(unsigned book,std::vector<std::string> dialogs,std::vector<float> voice_seconds,
                                           std::string done_event,bool from_chapter_menu){
    *this={};
    if(book==kCreditsStoryBook)return StoryBookOutcome::end_game; // DoStoryBookInterlude(16): OpenBook("ENDGAME").
    if(!IsStoryBookUsed(book)||dialogs.empty())return StoryBookOutcome::none;
    voice_seconds.resize(dialogs.size(),0.0F);
    book_=book;dialogs_=std::move(dialogs);voices_=std::move(voice_seconds);
    done_=Fold(done_event=="None"||done_event=="none"?std::string{}:done_event);
    chapter_=from_chapter_menu;active_=true;OpenPage(0);
    return StoryBookOutcome::none;
}
void StoryBookInterlude::OpenPage(unsigned page){
    page_=std::min(page,page_count()-1);time_=0;
    const float voice=voices_[page_];
    const bool has_voice=std::isfinite(voice)&&voice>0;
    // _PageTimer = _MinTimeOnPage + delay + 1.0 with a sound, else 6.
    timer_=has_voice?kStoryMinTimeOnPage+voice+1.0F:kStoryDefaultPageTime;
    voice_pending_=has_voice;
    voice_countdown_=kStoryVoiceDelay; // _StartSoundTimer = _MinTimeOnPage - 0.1.
}
StoryBookOutcome StoryBookInterlude::Finish(){
    active_=false;
    if(chapter_)return StoryBookOutcome::chapter_menu;
    return done_.empty()?StoryBookOutcome::resume_game:StoryBookOutcome::send_event;
}
StoryBookOutcome StoryBookInterlude::NextPage(const StoryBookInventory& inventory){
    unsigned next=page_+1;
    // FEStoryBookPage.GotoNextPage: book 6 past StoryBook31.
    if(book_==kEndOfYearStoryBook&&Fold(dialogs_[page_])=="storybook31"){
        if(inventory.beans<kSecretCardBeans||inventory.cards<kSecretCardCards)next=page_+4;
        else award_secret_card=true;
    }
    if(next>=page_count())return Finish();
    OpenPage(next);return StoryBookOutcome::page_turned;
}
StoryBookOutcome StoryBookInterlude::Tick(float seconds,const StoryBookInventory& inventory){
    if(!active_||!std::isfinite(seconds)||seconds<0)return StoryBookOutcome::none;
    // FEStoryBookPage.tick: the page clock is real level time
    // (TimeSeconds - _TimeSecondsSave) and is checked first.
    time_+=seconds;
    if(time_>=timer_)return NextPage(inventory);
    // dtime = fmin(0.1, TimeSeconds - _LastLevelTime), but _LastLevelTime is
    // never assigned in HPMenu, so the sound countdown loses a fixed 0.1 per
    // tick whatever the frame time: the voice starts on the 19th-20th tick.
    if(voice_pending_&&voice_countdown_>0)voice_countdown_-=kStoryVoiceTickStep;
    return StoryBookOutcome::none;
}
bool StoryBookInterlude::SkipPage(){
    if(!active_||time_<kStoryMinTimeOnPage)return false;
    timer_=time_;return true;
}
StoryBookOutcome StoryBookInterlude::SkipBook(const StoryBookInventory& inventory){
    if(!active_)return StoryBookOutcome::none;
    if(book_==kEndOfYearStoryBook&&page_<=2&&inventory.beans>=kSecretCardBeans&&inventory.cards>=kSecretCardCards)award_secret_card=true;
    return Finish();
}
bool StoryBookInterlude::ConsumeVoiceStart(){
    if(!active_||!voice_pending_||voice_countdown_>0)return false;
    voice_pending_=false;return true;
}
std::vector<FrontQuad> StoryBookQuads(const FrontAssets& assets,const std::vector<StoryPage>& pages,const StoryBookInterlude& book){
    std::vector<FrontQuad> out;
    if(!book.active()||book.page()>=pages.size())return out;
    for(unsigned i=0;i<6;++i)QuadTile(out,float(i%3*256),float(i/3*256),256,256,assets.paper[i]);
    const auto& p=pages[book.page()];
    for(unsigned i=0;i<4;++i)if(p.tiles[i]!=kMissingStoryTile)QuadTile(out,92+float(i%2*256),42+float(i/2*256),256,256,p.tiles[i]);
    QuadTile(out,89,373,470,76,assets.white,0xcfe2e8);
    float y=379;
    for(const auto& line:WrapGlyphText(p.subtitle,58)){QuadText(out,assets,line,100,y,1.25F,0x302820);y+=11;}
    QuadText(out,assets,book.page_time()>=kStoryMinTimeOnPage?"TRIGGER: NEXT PAGE   B: PAUSE / SKIP STORY":"B: PAUSE / SKIP STORY",86,457,1.4F,0xffffff);
    QuadText(out,assets,std::to_string(book.page()+1)+" / "+std::to_string(book.page_count()),538,12,1.5F,0xffffff);
    return out;
}
std::vector<StoryBookRelay> FindStoryBookRelays(const wand::Hp1ActorVisualCensus& census){
    std::vector<StoryBookRelay> relays;
    for(const auto& actor:census.actors){
        if(Fold(actor.qualified_class_name)!="harrypotter.triggergotostorybook")continue;
        StoryBookRelay r;r.actor_reference=actor.actor_reference;
        r.tag=Fold(actor.tag.empty()?std::string("TriggerGotoStoryBook"):actor.tag);
        r.done_event=Fold(Text(actor,"TriggerToSendWhenDone"));
        if(r.done_event=="none")r.done_event.clear();
        r.book=Bits(Property(actor,"StoryBookIdx"),0);
        r.touch=actor.collide_actors_serialized?actor.collide_actors:Boolean(actor,"bCollideActors",true);
        relays.push_back(std::move(r));
    }
    return relays;
}

// ---------------------------------------------------------------------------
EndingMapPlan InspectEndingMap(const wand::Hp1ActorVisualCensus& census){
    EndingMapPlan plan;
    if(census.status!=wand::Hp1ProfileStatus::ok){plan.error="census";return plan;}
    unsigned entries=0;
    for(const auto& a:census.actors)
        if(Fold(a.qualified_class_name)=="hpbase.cutscene"&&Boolean(a,"bLevelLoadStarts",false)){++entries;plan.entry_cutscene=a.actor_reference;}
    if(entries!=1){plan.error="expected one level-load cutscene, found "+std::to_string(entries);return plan;}
    const auto relays=FindStoryBookRelays(census);
    const auto credits=std::ranges::find_if(relays,[](const auto& r){return r.book==kCreditsStoryBook;});
    if(credits==relays.end()||std::ranges::count_if(relays,[](const auto& r){return r.book==kCreditsStoryBook;})!=1){
        plan.error="expected one book-16 TriggerGotoStoryBook";return plan;
    }
    plan.credits_relay=credits->actor_reference;plan.credits_tag=credits->tag;
    for(const auto& a:census.actors){
        if(Fold(a.qualified_class_name)!="hpbase.triggerchangelevel")continue;
        const auto tag=Fold(a.tag.empty()?std::string("TriggerChangeLevel"):a.tag);
        if(tag==credits->done_event&&ClassifyTravelStem(Text(a,"NewMapName")).destination==TravelDestination::front_end)
            plan.front_end_exit=a.actor_reference;
    }
    if(!plan.front_end_exit){plan.error="the credits relay does not lead to the front end";return plan;}
    // A cutscene must start the credits relay (Snapes_Office CutScene2 "Trigger GotoCreditsStoryBook").
    bool fired=false;
    for(const auto& a:census.actors){
        if(Fold(a.qualified_class_name)!="hpbase.cutscene")continue;
        for(const auto& p:a.serialized_properties){
            if(!p.text_value_serialized)continue;
            const auto line=Fold(Trim(p.text_value));
            if(line=="trigger "+plan.credits_tag)fired=true;
        }
    }
    if(!fired){plan.error="no cutscene triggers the credits relay";return plan;}
    plan.ok=true;return plan;
}
bool IsFrontEndBackdrop(const wand::Hp1ActorVisualCensus& census){
    if(census.status!=wand::Hp1ProfileStatus::ok)return false;
    unsigned scenes=0;
    for(const auto& a:census.actors){
        const auto cls=Fold(a.qualified_class_name);
        if(cls=="hpbase.triggerchangelevel"||cls=="harrypotter.triggergotostorybook"||cls=="engine.trigger"||cls=="engine.dispatcher")return false;
        if(cls!="hpbase.cutscene")continue;
        ++scenes;
        if(!Boolean(a,"bLevelLoadStarts",false))return false;
        for(const auto& p:a.serialized_properties){
            const auto name=Fold(p.name);
            if(!name.starts_with("cast")||!name.ends_with("script")||!p.text_value_serialized)continue;
            const auto line=Fold(Trim(p.text_value));
            if(!line.empty()&&line!="capture")return false;
        }
    }
    return scenes==1;
}

// ---------------------------------------------------------------------------
std::vector<CreditLine> ParseCredits(const IniSections& strings,std::string* error){
    std::vector<CreditLine> lines;
    for(unsigned i=0;i<4096;++i){
        const auto key="credits_"+std::to_string(i);
        const auto section=strings.find("all");
        if(section==strings.end()||!section->second.contains(key)){
            // Localize would return a "<?...?>" placeholder and HPCreditsControl
            // would draw it forever; treat a missing terminator as damaged data.
            if(error)*error="Owned credits end without /Q at "+key;
            return {};
        }
        std::string s=section->second.at(key);
        CreditLine line;
        if(!s.empty()&&s.front()=='/'){
            const char control=s.size()>1?static_cast<char>(s[1]|0x20):'\0';
            if(control=='q')return lines;
            if(control=='b'){line.bold=true;s.erase(0,2);}
        }
        line.text=std::move(s);lines.push_back(std::move(line));
    }
    if(error)*error="Owned credits are too long";
    return {};
}
bool LoadCredits(const std::filesystem::path& root,std::vector<CreditLine>* out,std::string* error){
    IniSections strings;
    if(!out||!LoadIniStrings(root/"system/hpcredits.int",&strings,error))return false;
    auto lines=ParseCredits(strings,error);
    if(lines.empty())return false;
    *out=std::move(lines);return true;
}
namespace {
float LineHeight(const CreditLine& line,const CreditsLayout& layout){
    // An empty line advances by the height of "A" in the normal font.
    return line.bold&&!line.text.empty()?layout.bold_line_height:layout.line_height;
}
}
float CreditsPassSeconds(const std::vector<CreditLine>& lines,const CreditsLayout& layout){
    float total=0;for(const auto& line:lines)total+=LineHeight(line,layout);
    return layout.speed>0?(layout.height+total)/layout.speed:0.0F;
}
std::vector<PlacedCredit> VisibleCredits(const std::vector<CreditLine>& lines,float seconds,const CreditsLayout& layout){
    std::vector<PlacedCredit> placed;
    if(!std::isfinite(seconds)||seconds<0)seconds=0;
    // Y = WinHeight - (TimeSeconds - _StartTime) * 30.
    float y=layout.height-seconds*layout.speed;
    for(std::size_t i=0;i<lines.size();++i){
        const float h=LineHeight(lines[i],layout);
        if(y+h>0&&y<layout.height&&!lines[i].text.empty())placed.push_back({i,y});
        y+=h;
        if(y>layout.height)break;
    }
    return placed;
}
std::vector<FrontQuad> CreditsQuads(const FrontAssets& assets,const std::vector<CreditLine>& lines,float seconds,const CreditsLayout& layout){
    std::vector<FrontQuad> out;
    QuadTile(out,0,0,640,480,assets.white,0x000000);
    for(const auto& p:VisibleCredits(lines,seconds,layout)){
        const auto& line=lines[p.line];
        const float scale=line.bold?layout.bold_scale:layout.scale;
        const auto text=GlyphText(line.text);
        const float w=float(text.size())*6*scale-scale;
        const float y=layout.y+p.y;
        // ClipText: glyphs outside the control window are not drawn.
        if(y<layout.y||y+7*scale>layout.y+layout.height)continue;
        QuadText(out,assets,text,layout.x+std::max(0.0F,(layout.width-w)/2),y,scale,0xffffff);  // HPCreditsControl draws every line in TextColor; bold only changes the font
    }
    return out;
}

void EndGameFlow::Begin(std::uint32_t earned_cards){
    *this={};stage_=EndGameStage::folio;
    // harry.getNumCards() == ArrayCount(harry.WizardCards): all 25.
    secret_=campaign::CardCount(earned_cards)==campaign::kCardIds.size();
}
EndGameStage EndGameFlow::Input(bool confirm,bool back){
    if(stage_==EndGameStage::folio&&(confirm||back)){stage_=EndGameStage::credits;credits_time_=0;}
    else if(stage_==EndGameStage::credits&&(confirm||back))stage_=EndGameStage::finished;
    return stage_;
}
EndGameStage EndGameFlow::Tick(float seconds,float credits_pass_seconds){
    if(stage_==EndGameStage::credits&&std::isfinite(seconds)&&seconds>0){
        credits_time_+=seconds;
        if(credits_pass_seconds>0&&credits_time_>=credits_pass_seconds)stage_=EndGameStage::finished;
    }
    return stage_;
}

StoryBookInventory InventoryOf(const ProgressSave& progress,unsigned beans_collected_on_this_map){
    const auto earned=std::uint64_t(progress.banked_beans)+beans_collected_on_this_map;
    const auto beans=earned>progress.spent_beans?earned-progress.spent_beans:0U;
    return {static_cast<unsigned>(std::min<std::uint64_t>(beans,1000000U)),campaign::CardCount(progress.earned_cards)};
}
void FrontendFlow::BeginEndGame(std::uint32_t earned_cards,std::vector<FlowCommand>& out){
    end_.Begin(earned_cards);mode_=Mode::end_game;
    out.push_back({FlowAction::begin_end_game,relay_,kCreditsStoryBook,0});
}
std::vector<FlowCommand> FrontendFlow::OnStoryBook(std::int32_t relay,unsigned book,std::vector<std::string> dialogs,
                                                   std::vector<float> voice_seconds,const ProgressSave& progress){
    std::vector<FlowCommand> out;
    if(mode_!=Mode::idle)return out; // One interlude at a time.
    relay_=relay;cards_=progress.earned_cards;
    const auto outcome=book_.Begin(book,std::move(dialogs),std::move(voice_seconds),"",false);
    if(outcome==StoryBookOutcome::end_game){
        // CompleteStoryBook drops book 16's event; calling it keeps the graph uniform.
        out.push_back({FlowAction::complete_relay,relay_,book,0});
        BeginEndGame(cards_,out);return out;
    }
    if(!book_.active()){out.push_back({FlowAction::complete_relay,relay_,book,0});relay_=0;return out;} // Unused book: relay on.
    mode_=Mode::story_book;
    out.push_back({FlowAction::page_turned,relay_,book,0});
    return out;
}
std::vector<FlowCommand> FrontendFlow::Close(StoryBookOutcome outcome){
    std::vector<FlowCommand> out;
    if(book_.award_secret_card){
        out.push_back({FlowAction::award_secret_card,relay_,book_.book(),book_.page()});
        cards_|=campaign::CardMask(kSecretCardId);book_.award_secret_card=false;
    }
    if(outcome==StoryBookOutcome::end_game){BeginEndGame(cards_,out);return out;}
    mode_=Mode::idle;
    // The graph owns TriggerToSendWhenDone, so every map interlude completes its relay.
    out.push_back({FlowAction::complete_relay,relay_,book_.book(),book_.page()});
    out.push_back({FlowAction::resume_game,relay_,book_.book(),book_.page()});
    relay_=0;
    return out;
}
std::vector<FlowCommand> FrontendFlow::AfterStoryStep(StoryBookOutcome outcome){
    std::vector<FlowCommand> out;
    if(outcome==StoryBookOutcome::page_turned)out.push_back({FlowAction::page_turned,relay_,book_.book(),book_.page()});
    else if(outcome!=StoryBookOutcome::none)return Close(outcome);
    if(book_.ConsumeVoiceStart())out.push_back({FlowAction::start_page_voice,relay_,book_.book(),book_.page()});
    return out;
}
std::vector<FlowCommand> FrontendFlow::Tick(float seconds,const StoryBookInventory& inventory,float credits_pass_seconds){
    if(mode_==Mode::story_book)return AfterStoryStep(book_.Tick(seconds,inventory));
    std::vector<FlowCommand> out;
    if(mode_==Mode::end_game&&end_.stage()==EndGameStage::credits&&
       end_.Tick(seconds,credits_pass_seconds)==EndGameStage::finished){
        mode_=Mode::idle;end_.Reset();out.push_back({FlowAction::return_to_main_menu,0,kCreditsStoryBook,0});
    }
    return out;
}
std::vector<FlowCommand> FrontendFlow::Input(bool confirm,bool back,const StoryBookInventory& inventory){
    std::vector<FlowCommand> out;
    if(mode_==Mode::story_book){
        if(back)return Close(book_.SkipBook(inventory));
        if(confirm&&book_.SkipPage())return AfterStoryStep(book_.Tick(0,inventory));
        return out;
    }
    if(mode_==Mode::end_game&&(confirm||back)){
        const auto before=end_.stage();
        const auto after=end_.Input(confirm,back);
        if(before==EndGameStage::folio&&after==EndGameStage::credits)out.push_back({FlowAction::show_credits,0,kCreditsStoryBook,0});
        if(after==EndGameStage::finished){mode_=Mode::idle;end_.Reset();out.push_back({FlowAction::return_to_main_menu,0,kCreditsStoryBook,0});}
    }
    return out;
}
std::vector<FlowCommand> FrontendFlow::OnTravel(std::string_view stem){
    std::vector<FlowCommand> out;
    const auto target=ClassifyTravelStem(stem);
    if(target.destination==TravelDestination::front_end){
        // Retail never sends this after book 16 (EndGame drops the event); an
        // authored front-end exit still lands on MAIN without loading a map.
        mode_=Mode::idle;book_={};end_.Reset();relay_=0;
        out.push_back({FlowAction::return_to_main_menu,0,0,0});
    }else if(target.destination==TravelDestination::missing)out.push_back({FlowAction::reject_travel,0,0,0});
    return out;
}

} // namespace hpvr::quest::flow
