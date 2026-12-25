#include "hpvr/quest_final_level.h"

#include <cstring>

namespace hpvr::quest::finale {
namespace {

std::string Fold(std::string_view s){
    std::string out(s);
    for(auto& c:out)c=static_cast<char>(c>='A'&&c<='Z'?c-'A'+'a':c);
    return out;
}
const wand::Hp1ClassDefaultProperty* Find(const wand::Hp1ActorVisual& a,std::string_view name,std::int64_t index=0){
    for(const auto& p:a.serialized_properties)
        if(Fold(p.name)==name&&std::max<std::int64_t>(0,p.array_index)==index)return &p;
    return nullptr;
}
int Int(const wand::Hp1ActorVisual& a,std::string_view name,int fallback){
    const auto* p=Find(a,name);if(!p||p->value.size()!=4)return fallback;
    std::int32_t v=0;std::memcpy(&v,p->value.data(),4);return v;
}
float Float(const wand::Hp1ActorVisual& a,std::string_view name,float fallback){
    const auto* p=Find(a,name);if(!p||p->value.size()!=4)return fallback;
    float v=0;std::memcpy(&v,p->value.data(),4);return std::isfinite(v)?v:fallback;
}
bool Bool(const wand::Hp1ActorVisual& a,std::string_view name,bool fallback){
    const auto* p=Find(a,name);return p&&p->boolean_value_serialized?p->boolean_value:fallback;
}
std::string Name(const wand::Hp1ActorVisual& a,std::string_view name,std::int64_t index=0){
    const auto* p=Find(a,name,index);return p&&p->text_value_serialized?Fold(p->text_value):std::string{};
}
std::string Object(const wand::Hp1ActorVisual& a,std::string_view name){
    const auto* p=Find(a,name);return p&&!p->object_path.empty()?p->object_path.back():std::string{};
}
Vec3 Location(const wand::Hp1ActorVisual& a){return {a.location_unreal.x,a.location_unreal.y,a.location_unreal.z};}
bool Fail(std::string* error,std::string why){if(error)*error=std::move(why);return false;}

} // namespace

bool LoadStoryBooks(const std::vector<wand::Hp1ClassDefaultProperty>& defaults,StoryBooks& out,std::string* error){
    StoryBooks books;std::map<int,int> counts;
    for(const auto& p:defaults){
        const auto name=Fold(p.name);
        const int index=static_cast<int>(std::max<std::int64_t>(0,p.array_index));
        if(name=="numstorypages"&&p.value.size()==4){std::int32_t n=0;std::memcpy(&n,p.value.data(),4);counts[index]=n;}
        if(!name.starts_with("bookpages"))continue;
        int book=0;
        for(char c:name.substr(9)){if(c<'0'||c>'9')return Fail(error,"story book property has a bad index");book=book*10+(c-'0');}
        StoryBookPage page;
        if(!DecodeStoryPage(p.value,page))return Fail(error,"story book "+std::to_string(book)+" page "+std::to_string(index)+" does not decode");
        auto& pages=books[book];
        if(pages.size()<=static_cast<std::size_t>(index))pages.resize(static_cast<std::size_t>(index)+1);
        pages[static_cast<std::size_t>(index)]=std::move(page);
    }
    for(const auto& [book,pages]:books){
        for(const auto& page:pages)if(page.graphic.empty())return Fail(error,"story book "+std::to_string(book)+" has a page gap");
        const auto n=counts.find(book);
        if(n!=counts.end()&&n->second!=static_cast<int>(pages.size()))
            return Fail(error,"story book "+std::to_string(book)+" page count disagrees with NumStoryPages");
    }
    out=std::move(books);return true;
}

bool LoadFinaleLevel(const wand::Hp1ActorVisualCensus& census,std::string_view stem_view,FinaleLevel& out,std::string* error){
    if(census.status!=wand::Hp1ProfileStatus::ok)return Fail(error,"actor census failed: "+census.error);
    const auto stem=FinaleTravelStem(stem_view);
    if(stem!=kLev5FinalStem&&stem!=kSnapesOfficeStem)return Fail(error,"not a finale map: "+stem);
    FinaleLevel level;level.stem=stem;
    std::map<std::string,Vec3> nav_points;
    std::map<std::string,std::vector<Vec3>> tagged_grid_movers;
    std::array<bool,kBottleCount> bottles{};
    const wand::Hp1ActorVisual* boss=nullptr;const wand::Hp1ActorVisual* flip=nullptr;
    std::vector<Column> columns;std::vector<Gargoyle> gargoyles;
    unsigned mirrors=0,bosses=0,flips=0,controllers=0;
    for(const auto& a:census.actors){
        const auto cls=Fold(a.qualified_class_name),tag=Fold(a.tag),object=Fold(a.object_name);
        if(cls=="engine.navigationpoint"&&!tag.empty())nav_points.emplace(tag,Location(a));
        if(cls=="engine.gridmover")tagged_grid_movers[tag].push_back(Location(a));
        if(cls=="hub4.dummypotionbottle"||cls=="hub4.magicpotionbottle"){
            unsigned index=kBottleCount;
            if(cls=="hub4.magicpotionbottle")index=BottleIndex(Bottle::Magic);
            else if(object.size()==18&&object.starts_with("dummypotionbottle")&&object[17]>='0'&&object[17]<='4')index=static_cast<unsigned>(object[17]-'0');
            if(index>=kBottleCount||bottles[index])return Fail(error,"unexpected potion bottle "+a.object_name);
            bottles[index]=true;level.potion.bottle_start[index]=Location(a);
            level.potion.ground_speed=Float(a,"groundspeed",level.potion.ground_speed);
        }
        if(cls=="hub4.potionpuzzlecontroler"){++controllers;level.potion_controller_tag=tag;}
        if(cls=="hub5.mirror"){
            ++mirrors;level.mirror.position=Location(a);level.mirror.yaw=WrapYaw(a.rotation_units[1]);
            level.mirror.accel=Int(a,"rotateaccelaration",level.mirror.accel);
        }
        if(cls=="hub5.bossquirrel"){++bosses;boss=&a;}
        if(cls=="hub5.bossquirrelflip"){++flips;flip=&a;}
        if(cls=="hub5.hub5column"){
            Column c;c.position=Location(a);c.yaw=WrapYaw(a.rotation_units[1]);
            if(a.collision_radius_serialized)c.radius=a.collision_radius;
            if(a.collision_height_serialized)c.half_height=a.collision_height;
            c.shards=Int(a,"_numshards",c.shards);columns.push_back(c);
        }
        if(cls=="hub5.hub5gargoyle"){
            Gargoyle g;g.position=Location(a);
            if(a.collision_radius_serialized)g.radius=a.collision_radius;
            if(a.collision_height_serialized)g.half_height=a.collision_height;
            g.shards=Int(a,"numshards",g.shards);gargoyles.push_back(g);
        }
        if(cls=="hpbase.triggerchangeactormesh")
            level.mesh_swaps.push_back({tag,Fold(a.event),Object(a,"newmesh"),Object(a,"newskelanim")});
        if(cls=="hpbase.triggeredviewflash")level.view_flash_tags.push_back(tag);
        if(cls=="hpbase.triggershakecamera")level.shake_tags.push_back(tag);
        if(cls=="hpbase.destroytrigger"){
            auto& events=level.destroy_triggers[tag];
            for(std::int64_t i=0;i<8;++i){auto e=Name(a,"events",i);if(!e.empty())events.push_back(std::move(e));}
        }
        if(cls=="hpbase.bossencountertrigger")
            level.encounters.push_back({tag,Fold(a.event),Bool(a,"bcancast",false),Bool(a,"binitiallyactive",true),Bool(a,"btriggeronceonly",false)});
        if(cls=="harrypotter.triggergotostorybook")
            level.storybooks.push_back({tag,Int(a,"storybookidx",-1),Name(a,"triggertosendwhendone")});
        if(cls=="hpbase.triggerchangelevel"){
            const auto* p=Find(a,"newmapname");
            if(!p||!p->text_value_serialized)return Fail(error,"TriggerChangeLevel without NewMapName");
            level.change_levels.push_back({tag,FinaleTravelStem(p->text_value)});
        }
        if(cls=="hpbase.spawnthingy"){
            BeanSpawner s;s.tag=tag;s.spawn_class=Fold(Object(a,"spawnclass"));s.spawn_tag=Name(a,"spawntag");
            s.position=Location(a);s.pitch=a.rotation_units[0];s.yaw=a.rotation_units[1];s.roll=a.rotation_units[2];
            s.velocity_modifier=Float(a,"fvelocitymodifier",1);s.directional=Bool(a,"bdirectional",false);
            level.spawners.push_back(std::move(s));
        }
    }
    const auto chain_ok=[&](int book,std::string_view next)->bool{
        for(const auto& s:level.storybooks)if(s.book==book){
            if(s.event_when_done.empty())return false;
            for(const auto& c:level.change_levels)if(c.tag==s.event_when_done&&c.stem==next)return true;
        }
        return false;
    };
    if(stem==kSnapesOfficeStem){
        if(!chain_ok(kCreditsStoryBook,kStartupStem))return Fail(error,"Snapes_Office does not end in StoryBook 16 -> startup");
        const auto beans=std::ranges::count_if(level.spawners,[](const BeanSpawner& s){return s.spawn_class.ends_with("bean");});
        if(beans!=40)return Fail(error,"Snapes_Office should own 40 jelly bean spawners, found "+std::to_string(beans));
        out=std::move(level);return true;
    }
    if(!std::ranges::all_of(bottles,[](bool b){return b;})||controllers!=1)return Fail(error,"potion puzzle needs one controller and six named bottles");
    if(mirrors!=1||bosses!=1||flips!=1)return Fail(error,"finale needs one Mirror, one BossQuirrel and one BossQuirrelFlip");
    // BossQuirrel
    BossConfig& bc=level.boss;
    bc.mirror=level.mirror.position;bc.start=Location(*boss);
    bc.num_columns=Int(*boss,"numcolumns",4);bc.points_between_columns=Int(*boss,"numpointsbetweencolumns",2);
    bc.ground_speed=Float(*boss,"groundspeed",150);bc.health=Int(*boss,"health",80);
    bc.walk_anim_rate=Float(*boss,"fwalkanimmultiplier",1.6F);
    bc.defeated_event=Name(*boss,"trigeventwhendefeated");bc.midgame_event=Name(*boss,"eventtosendatmidgametag");
    level.boss_tag=Fold(boss->tag);
    auto radius_tag=Name(*boss,"bossradiusnavpointtag");if(radius_tag.empty())radius_tag="bossradiustag";
    const auto nav=nav_points.find(radius_tag);
    if(nav==nav_points.end())return Fail(error,"BossQuirrel radius nav point missing: "+radius_tag);
    bc.radius_nav=nav->second;
    // Columns and gargoyles split by distance to the mirror ring.
    for(const auto& c:columns)(Length2d(Sub(c.position,bc.mirror))<900?level.arena_columns:level.other_columns).push_back(c);
    for(const auto& g:gargoyles)(Length2d(Sub(g.position,bc.mirror))<900?level.arena_gargoyles:level.other_gargoyles).push_back(g);
    if(static_cast<int>(level.arena_columns.size())!=bc.num_columns)return Fail(error,"arena column count does not match NumColumns");
    // BossQuirrelFlip
    level.flip_tag=Fold(flip->tag);level.flip.position=Location(*flip);
    const auto blocks=tagged_grid_movers.find(Name(*flip,"blockstag"));
    const auto end=nav_points.find(Name(*flip,"closestblockposnavpointtag"));
    if(blocks==tagged_grid_movers.end()||end==nav_points.end())return Fail(error,"block corridor blocks or nav point missing");
    level.flip_blocks=blocks->second;level.flip.block_end_y=end->second[1];level.flip.block_start_y=level.flip_blocks.front()[1];
    if(static_cast<int>(level.flip_blocks.size())!=Int(*flip,"numblocks",4))return Fail(error,"block corridor block count mismatch");
    if(!chain_ok(kAfterBossStoryBook,kSnapesOfficeStem))return Fail(error,"Lev5_Final does not chain StoryBook 6 -> snapes_office");
    out=std::move(level);return true;
}

std::optional<FinaleExit> ResolveStoryBookExit(const FinaleLevel& level,std::string_view storybook_tag){
    const auto tag=Fold(storybook_tag);
    for(const auto& s:level.storybooks){
        if(s.tag!=tag)continue;
        FinaleExit exit;exit.book=s.book;exit.end_game=s.book==kCreditsStoryBook;
        // Book 16 drops its done-event (FEBook.DoStoryBookInterlude), so the
        // authored ChangeLevel to startup.unr is never reached.
        if(!exit.end_game)for(const auto& c:level.change_levels)if(c.tag==s.event_when_done)exit.next_stem=c.stem;
        return exit;
    }
    return std::nullopt;
}

} // namespace hpvr::quest::finale
