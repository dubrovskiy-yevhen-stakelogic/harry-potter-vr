#include "hpvr/quest_final_level.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

using namespace hpvr::quest::finale;
namespace wand=hpvr::wand;

namespace {
unsigned checks=0;
void Check(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error(message);}
bool Near(float a,float b,float e){return std::abs(a-b)<=e;}
std::vector<std::uint8_t> Page(std::string_view graphic,std::string_view dialog){
    std::vector<std::uint8_t> out;
    for(auto s:{graphic,dialog}){out.push_back(static_cast<std::uint8_t>(s.size()+1));out.insert(out.end(),s.begin(),s.end());out.push_back(0);}
    return out;
}
std::string Fold(std::string s){for(auto& c:s)c=static_cast<char>(c>='A'&&c<='Z'?c-'A'+'a':c);return s;}

std::vector<wand::Hp1ClassDefaultProperty> ClassDefaults(const std::filesystem::path& package,std::string_view name){
    const auto table=wand::inspect_hp1_package_link_table(package);
    Check(table.status==wand::Hp1ProfileStatus::ok,"owned class table loads");
    const auto found=std::ranges::find_if(table.exports,[&](const auto& e){
        return e.qualified_class_name=="Core.Class"&&e.object_path.size()==1&&Fold(e.object_path[0])==Fold(std::string(name));});
    Check(found!=table.exports.end(),"owned class exists");
    const auto d=wand::inspect_hp1_class_visual_defaults(package,found->reference);
    Check(d.status==wand::Hp1ProfileStatus::ok,"owned class defaults load: "+d.error);
    return d.serialized_properties;
}

void OwnedData(const std::filesystem::path& root){
    // Lev5_Final layout.
    FinaleLevel final_level;std::string error;
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev5_Final.unr");
    const bool final_ok=LoadFinaleLevel(census,"Lev5_Final.unr",final_level,&error);
    Check(final_ok,"owned Lev5_Final loads: "+error);
    Check(final_level.arena_columns.size()==6&&final_level.other_columns.size()==15,"21 Hub5Columns: 6 in the arena");
    Check(final_level.arena_gargoyles.size()==5&&final_level.other_gargoyles.size()==12,"17 Hub5Gargoyles: 5 in the arena");
    Check(Near(final_level.mirror.position[0],768,.5F)&&Near(final_level.mirror.position[1],-3264,.5F)&&final_level.mirror.yaw==16384,"Mirror0 placement");
    Check(final_level.boss.num_columns==6&&final_level.boss.points_between_columns==1&&final_level.boss.defeated_event=="gotostorybook"&&
        final_level.boss.midgame_event.empty()&&final_level.boss_tag=="finalquirrel","BossQuirrel0 properties");
    Check(final_level.flip_blocks.size()==4&&Near(final_level.flip.block_end_y,-1407.7F,.5F)&&final_level.flip_tag=="bossquirrelflip","block corridor");
    Check(final_level.mesh_swaps.size()==3&&std::ranges::all_of(final_level.mesh_swaps,[](const MeshSwap& m){return m.target_tag=="bossquirrelflip";}),
        "three mesh swaps target BossQuirrelFlip");
    Check(std::ranges::any_of(final_level.mesh_swaps,[](const MeshSwap& m){return Fold(m.mesh)=="skvoldemort_almesh";}),"turban reveal mesh");
    Check(final_level.view_flash_tags.size()==1&&final_level.view_flash_tags[0]=="viewflashred","red view flash");
    Check(final_level.destroy_triggers.contains("destroystone")&&final_level.destroy_triggers["destroystone"]==std::vector<std::string>{"sorcerersstone"},"stone destroy trigger");
    Check(final_level.encounters.size()==1&&final_level.encounters[0].event=="finalquirrel"&&final_level.encounters[0].can_cast&&
        !final_level.encounters[0].initially_active,"boss encounter trigger");
    const auto exit=ResolveStoryBookExit(final_level,"ReallyGotoStoryBook");
    Check(exit&&exit->book==6&&exit->next_stem=="snapes_office"&&!exit->end_game,"boss exit: StoryBook 6 then Snape's office");
    const auto credits_exit=ResolveStoryBookExit(final_level,"GotoCreditsStoryBook");
    Check(credits_exit&&credits_exit->end_game&&credits_exit->next_stem.empty(),"unused credits book in Lev5_Final ends the game");
    // Potion table from the owned positions.
    PotionPuzzle potion;Check(InitializePotion(potion,final_level.potion),"owned bottles initialize");
    Check(Near(potion.slot_location[4][0],-972.8F,.5F)&&Near(potion.slot_location[0][0],-1094.1F,.5F),"slot 5 is the magic bottle, slot 1 Dummy4");
    // A scripted fight on owned geometry: Harry reflects every bolt.
    Boss boss;Check(InitializeBoss(boss,final_level.boss),"owned boss initializes");
    Check(Near(boss.run_radius,205.7F,.5F)&&boss.slots==12,"run radius 206, 12 slots");
    for(const auto& c:final_level.arena_columns){
        Check(Near(Length2d(Sub(c.position,boss.config.mirror)),432,2),"arena columns sit at radius 432");
        Check(Dot(ColumnFallDirection(c),Normal(Flat(Sub(boss.config.mirror,c.position))))>.99F,"arena columns fall toward the mirror");
        Check(c.shards==13,"column shard default");
    }
    // Snapes_Office.
    FinaleLevel office;
    const bool office_ok=LoadFinaleLevel(wand::inspect_hp1_actor_visuals(root/"Maps/Snapes_Office.unr"),"snapes_office",office,&error);
    Check(office_ok,"owned Snapes_Office loads: "+error);
    const auto end=ResolveStoryBookExit(office,"GotoCreditsStoryBook");
    Check(end&&end->end_game&&end->book==16,"Snape's office ends in the end game");
    for(const auto& s:office.spawners)if(s.spawn_class.ends_with("bean")){
        Check(s.velocity_modifier>=1&&s.velocity_modifier<=4.5F,"bean velocity modifier range");
        const auto v=BeanLaunchVelocity(s.pitch,s.yaw,s.roll,32,s.velocity_modifier);
        Check(Near(Length(v),std::sqrt(96.F*96+40*40)*s.velocity_modifier,.1F),"bean launch speed");
    }
    // Story books.
    StoryBooks books;
    const bool books_ok=LoadStoryBooks(ClassDefaults(root/"System/HPMenu.u","FEStoryBookPage"),books,&error);
    Check(books_ok,"owned story books decode: "+error);
    Check(books[3].size()==14&&books[6].size()==13,"book 3 has 14 pages and book 6 has 13");
    Check(books[6][0].graphic=="6_1_"&&Fold(books[6][0].dialog)=="storybook29"&&Fold(books[6][12].dialog)=="storybook41","book 6 pages");
    const auto interlude=StoryBookInterlude(books,6,"changelevel");
    Check(interlude&&interlude->kind==InterludeKind::Story&&interlude->pages.size()==13&&interlude->event_when_done=="changelevel","book 6 interlude");
    std::ifstream dialog(root/"System/hpdialog.int");std::stringstream dialog_text;dialog_text<<dialog.rdbuf();
    const auto subtitles=Fold(dialog_text.str());
    for(const auto& p:books[6])Check(subtitles.find(Fold(p.dialog)+"=")!=std::string::npos,"book 6 dialog has an owned subtitle");
    // Credits.
    std::ifstream credits(root/"System/hpcredits.int",std::ios::binary);std::stringstream text;text<<credits.rdbuf();
    const auto lines=ParseCredits(text.str());
    Check(lines&&lines->size()==269,"credits roll has 269 lines before /Q");
    Check(std::ranges::count_if(*lines,[](const CreditLine& l){return l.bold;})==41,"41 heading lines");
    std::cout<<"owned finale data verified\n";
}
}

int main(int argc,char** argv){try{
    Check(FinaleTravelStem("snapes_office.unr")=="snapes_office"&&FinaleTravelStem("Maps/Lev5_Final.unr")=="lev5_final"&&FinaleTravelStem("startup")=="startup","stems");
    StoryBookPage page;Check(DecodeStoryPage(Page("6_1_","StoryBook29"),page)&&page.graphic=="6_1_"&&page.dialog=="StoryBook29","page decode");
    auto bad=Page("6_1_","StoryBook29");bad.push_back(0);Check(!DecodeStoryPage(bad,page),"trailing bytes rejected");
    Check(!DecodeStoryPage({3,'a','b'},page),"truncated text rejected");
    std::vector<wand::Hp1ClassDefaultProperty> props;
    for(int i=0;i<2;++i){wand::Hp1ClassDefaultProperty p;p.name="BookPages6";p.array_index=i;p.value=Page(i?"6_2_":"6_1_","StoryBook"+std::to_string(29+i));props.push_back(p);}
    wand::Hp1ClassDefaultProperty count;count.name="NumStoryPages";count.array_index=6;count.value={2,0,0,0};props.push_back(count);
    StoryBooks books;std::string error;Check(LoadStoryBooks(props,books,&error)&&books[6].size()==2,"synthetic book loads");
    props.back().value={3,0,0,0};Check(!LoadStoryBooks(props,books,&error),"page count mismatch rejected");
    const auto end=StoryBookInterlude(books,16,"ChangeLevel");
    Check(end&&end->kind==InterludeKind::EndGame&&end->event_when_done.empty(),"book 16 is the end game and drops its event");
    Check(!StoryBookInterlude(books,9,"x"),"missing book reports nothing");
    Check(EndGame(25,25).secret_card==kSecretCardId&&!EndGame(24,25).secret_card&&EndGame(0,25).saves_disabled&&EndGame(0,25).folio_page==6,"end game folio");
    Check(NextEndPage(EndPage::Folio)==EndPage::Credits&&NextEndPage(EndPage::Credits)==EndPage::MainMenu,"end page flow");
    const auto credits=ParseCredits("[all]\r\nCREDITS_0=/bDirector\r\nCREDITS_1=Someone\r\nCREDITS_2=\r\nCREDITS_3=/Q\r\n");
    Check(credits&&credits->size()==3&&(*credits)[0].bold&&(*credits)[0].text=="Director"&&(*credits)[2].text.empty(),"credits markup");
    Check(!ParseCredits("[all]\nCREDITS_0=a\nCREDITS_2=/Q\n"),"credit index gap rejected");
    const auto v0=CreditsAt(0,480,20,3),v1=CreditsAt(1,480,20,3),wrap=CreditsAt((480+60)/30.F+.5F,480,20,3);
    Check(v0.first_line_y==480&&Near(v1.first_line_y,450,1e-3F)&&wrap.wrapped&&wrap.passes==1,"credits rise 30 px/s and loop");
    const auto bean=BeanLaunchVelocity(0,0,0,0,2);Check(Near(bean[0],128,1e-3F)&&Near(bean[2],80,1e-3F),"bean velocity at yaw 0");
    const auto turned=BeanLaunchVelocity(0,16384,0,63,1);Check(Near(turned[0],0,1e-3F)&&Near(turned[1],127,1e-3F),"bean velocity follows the spawner yaw");
    {
        // Add60HousePointsToGryffindor: Gryffindor wins the cup after the boss.
        std::array<unsigned,4> h{120,90,400,310};AddFinaleHousePoints(h,60);
        Check(h[3]==370&&h[2]==369&&h[2]<h[3]&&h[0]==120&&h[1]==90,"boss award puts Slytherin one behind Gryffindor");
        std::array<unsigned,4> k{10,10,200,300};AddFinaleHousePoints(k,60);
        Check(k[3]==360&&k[2]==200,"a trailing Slytherin keeps its points");
    }
    if(argc==2)OwnedData(argv[1]);else Check(argc==1,"usage: test [owned-data-root]");
    std::cout<<"FINAL_ENDING_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<"FINAL_ENDING_TESTS=FAIL "<<error.what()<<'\n';return 1;}}
