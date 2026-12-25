#include "hpvr/quest_final_runtime.h"

#include <iostream>
#include <stdexcept>

using namespace hpvr::quest::finale;
namespace wand=hpvr::wand;

namespace {
unsigned checks=0;
void Check(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error(message);}
bool Has(const std::vector<std::string>& v,const std::string& s){return std::ranges::find(v,s)!=v.end();}
std::string Lower(std::string s){for(auto& c:s)c=static_cast<char>(c>='A'&&c<='Z'?c-'A'+'a':c);return s;}

FinaleLevel Synthetic(){
    FinaleLevel l;l.stem=std::string(kLev5FinalStem);
    for(unsigned i=0;i<kBottleCount;++i)l.potion.bottle_start[i]={-1100.F+48.F*static_cast<float>(i),1817,0};
    l.potion_controller_tag="potionpuzzlecontroler";
    l.boss.mirror={768,-3264,80};l.boss.radius_nav={562.3F,-3262.2F,17};l.boss.start={769.8F,-3054.8F,15.3F};
    l.boss.defeated_event="gotostorybook";l.boss_tag="finalquirrel";
    l.mirror.position=l.boss.mirror;l.mirror.yaw=16384;
    for(int i=0;i<6;++i){Column c;const int yaw=WrapYaw(32768+i*10923);c.position=Add({768,-3264,128},Scale(YawVector(yaw),432));
        c.yaw=WrapYaw(yaw+16384);l.arena_columns.push_back(c);}
    l.flip.position={-1535.6F,-1836,73.9F};l.flip.block_end_y=-1407.7F;l.flip.block_start_y=-560;l.flip_tag="bossquirrelflip";
    l.encounters.push_back({"finalquirreltrig","finalquirrel",true,false,true});
    l.storybooks.push_back({"reallygotostorybook",6,"changelevel"});
    l.change_levels.push_back({"changelevel","snapes_office"});
    l.mesh_swaps.push_back({"changeactormeshtovoldemort","bossquirrelflip","skvoldemort_alMesh","skvoldemort_alAnims"});
    l.view_flash_tags.push_back("viewflashred");
    l.destroy_triggers["destroystone"]={"sorcerersstone"};
    return l;
}
StoryBooks Books(){StoryBooks b;b[6].assign(13,StoryBookPage{"6_1_","StoryBook29"});return b;}

void Scenario(FinaleRuntime& r,const char* label){
    const std::string at=std::string(label)+": ";
    FinaleFrame f;
    Check(FinaleEvent(r,"PotionPuzzleControler",f)&&Has(f.triggers,"PotionShuffeStart1"),at+"cutscene trigger starts the potion puzzle");
    f={};Check(FinaleEvent(r,"ChangeActorMeshToVoldemort",f)&&f.mesh_swaps.size()==1&&f.mesh_swaps[0].target_tag=="bossquirrelflip",at+"mesh swap request");
    f={};Check(FinaleEvent(r,"viewflashRed",f)&&f.view_flashes==1,at+"red flash request");
    f={};Check(FinaleEvent(r,"DestroyStone",f)&&f.destroy_tags==std::vector<std::string>{"sorcerersstone"},at+"stone destroy request");
    f={};Check(FinaleEvent(r,"FinalQuirrelTrig",f)&&f.encounter_started&&r.boss.state==BossState::Pause,at+"encounter trigger starts the fight");
    Check(BossHealthBar(r)==1,at+"full health bar");
    // Harry far to the east; wait until Voldemort plants himself to attack.
    FinaleInput in;in.harry={1500,-3264,0};
    unsigned harry_damage=0;int frames=0;
    while(r.boss.state!=BossState::Attack&&frames<90*20){FinaleFrame g;AdvanceFinale(r,1/90.F,in,g);harry_damage+=g.harry_damage;++frames;}
    Check(r.boss.state==BossState::Attack,at+"boss reaches an attack");
    // Harry's Flipendo turns the mirror to face Voldemort.
    FinaleFrame m;FinaleHarryHit(r,HarryTarget::Mirror,0,true,m);
    Check(Has(m.sounds,"Hub5_sfx.mirror_rotate")&&r.mirror.rotating,at+"Flipendo rotates the mirror");
    for(int i=0;i<90*5&&r.mirror.rotating;++i){FinaleFrame g;AdvanceFinale(r,1/90.F,in,g);}
    Check(!r.mirror.rotating,at+"mirror settles");
    // A bolt aimed into the mirror's face comes back and hurts him. Wait for
    // the next attack so he stands still, then face the mirror at him.
    frames=0;while(r.boss.state!=BossState::Attack&&frames<90*20){FinaleFrame g;AdvanceFinale(r,1/90.F,in,g);++frames;}
    r.mirror.yaw=YawOf(Sub(r.boss.position,r.mirror.position));
    const int before=r.boss.health;
    const Vec3 muzzle=r.boss.position;
    r.spells.push_back(CastStraight(muzzle,Flat(Sub(r.mirror.position,muzzle)),false));
    bool hurt=false;
    for(int i=0;i<90*2&&!hurt;++i){FinaleFrame g;AdvanceFinale(r,1/90.F,in,g);hurt=r.boss.health<before;}
    Check(hurt&&r.boss.health==before-10,at+"reflected bolt costs 10 health");
    // Columns falling onto him finish the fight.
    for(int i=0;i<10&&r.boss.state!=BossState::Dead;++i){
        BossEvents be;BossHitByColumn(r.boss,be);
        for(int k=0;k<90*4;++k){FinaleFrame g;AdvanceFinale(r,1/90.F,in,g);}
    }
    Check(r.boss.state==BossState::Dead,at+"boss dies");
    // Defeat already fired GotoStoryBook; let the death burst finish.
    std::vector<std::string> triggers;unsigned points=0;
    for(int k=0;k<90*12;++k){FinaleFrame g;AdvanceFinale(r,1/90.F,in,g);triggers.insert(triggers.end(),g.triggers.begin(),g.triggers.end());points+=g.house_points;}
    Check(std::ranges::count_if(r.columns,[](const Column& c){return c.state==ColumnState::Destroyed;})==static_cast<long long>(r.columns.size()),at+"phase two shattered every column");
    // CutScene17 ends with `trigger ReallyGotoStoryBook`.
    f={};Check(FinaleEvent(r,"ReallyGotoStoryBook",f)&&f.interlude&&f.interlude->book==6&&f.interlude->pages.size()==13&&
        f.exit&&f.exit->next_stem=="snapes_office",at+"StoryBook 6 then travel to Snape's office");
    (void)harry_damage;(void)points;
}
}

int main(int argc,char** argv){try{
    {
        FinaleRuntime r;Check(InitializeFinale(r,Synthetic(),Books(),17),"synthetic finale initializes");
        Scenario(r,"synthetic");
        // Bolts kill Harry when he stands in the open.
        FinaleRuntime h;InitializeFinale(h,Synthetic(),Books(),3);FinaleFrame f;FinaleEvent(h,"finalquirreltrig",f);
        FinaleInput in;in.harry={1100,-3264,0};unsigned dmg=0;
        for(int i=0;i<90*20;++i){FinaleFrame g;AdvanceFinale(h,1/90.F,in,g);dmg+=g.harry_damage;}
        Check(dmg>=10&&dmg%5==0,"straight bolts damage an exposed Harry");
        in.harry_dead=true;for(int i=0;i<10;++i){FinaleFrame g;AdvanceFinale(h,1/90.F,in,g);}
        Check(h.boss.state==BossState::HarryDead,"Voldemort taunts once Harry falls");
        // The bolt leaves 5 uu below his centre (EyeHeight 45 + FireOffset -50): it reaches
        // the columns and gargoyles on the rim (base z=0), and Harry standing there.
        Check(BossMuzzle(h.boss)[2]==h.boss.position[2]-5&&FlipConfig{}.muzzle_offset[2]==-5,"the bolt leaves at eye height less FireOffset");
        FinaleRuntime o;InitializeFinale(o,Synthetic(),Books(),3);FinaleFrame of;FinaleEvent(o,"finalquirreltrig",of);
        const auto column=o.columns[0].position;FinaleInput behind;behind.harry=Add(Flat(column),Add(Scale(Normal(Flat(Sub(column,o.boss.config.mirror))),130),{0,0,44}));
        bool wobbled=false;unsigned rim=0;
        for(int i=0;i<90*20&&!wobbled;++i){FinaleFrame g;AdvanceFinale(o,1/90.F,behind,g);rim+=g.harry_damage;wobbled=o.columns[0].state==ColumnState::Wobbling;}
        Check(wobbled&&rim==0,"a bolt at Harry behind a column wobbles it and he is covered");
        FinaleFrame topple;FinaleHarryHit(o,HarryTarget::Column,0,true,topple);Check(o.columns[0].state==ColumnState::Falling,"his Flipendo topples it");
        for(int i=0;i<90*20;++i){FinaleFrame g;AdvanceFinale(o,1/90.F,behind,g);rim+=g.harry_damage;}
        Check(o.columns[0].state==ColumnState::Destroyed&&rim>=10,"without the column he is hit on the rim");
        // Potion hits route through the runtime.
        FinaleRuntime p;InitializeFinale(p,Synthetic(),Books(),5);FinaleFrame s;FinaleEvent(p,"potionpuzzlecontroler",s);
        for(int i=0;i<90*20;++i){FinaleFrame g;AdvanceFinale(p,1/90.F,in,g);}
        FinaleFrame hit;FinaleHarryHit(p,HarryTarget::Bottle,BottleIndex(Bottle::Dummy0),true,hit);
        Check(hit.potion_lost&&Has(hit.triggers,"PotionLose"),"wrong bottle through the runtime");
    }
    {
        // Corridor bolts hit Harry before StartBossEncounter: no BossTarget, no taunts.
        FinaleRuntime c;InitializeFinale(c,Synthetic(),Books(),9);
        FinaleInput in;in.harry={-1535,-700,-164};
        unsigned dmg=0;std::size_t emotes=0;
        for(int k=0;k<20;++k){
            c.spells.push_back(CastStraight({-1535,-1000,-164},{0,1,0},true));
            for(int i=0;i<270;++i){FinaleFrame g;AdvanceFinale(c,1/90.F,in,g);dmg+=g.harry_damage;emotes+=g.emotes.size();}
        }
        Check(dmg==200&&emotes==0&&c.boss.last_harry_hurt==-1000,"pre-encounter flip bolts hurt Harry without Voldemort taunts");
        FinaleFrame e;FinaleEvent(c,"finalquirreltrig",e);
        in.harry={1500,-3264,0};const Vec3 near=Add(in.harry,{0,-200,0});
        for(int k=0;k<20;++k){
            c.spells.push_back(CastStraight(near,{0,1,0},false));
            for(int i=0;i<270;++i){FinaleFrame g;AdvanceFinale(c,1/90.F,in,g);}
        }
        Check(c.boss.last_harry_hurt>-1000,"after the encounter starts Harry's hurts reach the boss");
    }
    {
        // Columns only take Flipendo (eVulnerableToSpell = SPELL_Flipendo).
        FinaleRuntime c;InitializeFinale(c,Synthetic(),Books(),4);
        c.columns[0].state=ColumnState::Wobbling;
        FinaleFrame g;FinaleHarryHit(c,HarryTarget::Column,0,false,g);
        Check(c.columns[0].state==ColumnState::Wobbling,"non-Flipendo spell leaves a wobbling column standing");
        FinaleHarryHit(c,HarryTarget::Column,0,true,g);
        Check(c.columns[0].state==ColumnState::Falling,"Flipendo topples a wobbling column");
    }
    {
        // A VoldGridMover between Quirrell and Harry stops the bolt.
        FinaleRuntime c;InitializeFinale(c,Synthetic(),Books(),6);
        FinaleInput in;in.harry={-1535,-500,-164};in.blocks={{-1535,-700,-176}};
        c.spells.push_back(CastStraight({-1535,-1000,-164},{0,1,0},false));
        unsigned dmg=0;for(int i=0;i<180;++i){FinaleFrame g;AdvanceFinale(c,1/90.F,in,g);dmg+=g.harry_damage;}
        Check(dmg==0&&c.spells.empty(),"grid block shields Harry from a bolt");
        in.blocks.clear();c.spells.push_back(CastStraight({-1535,-1000,-164},{0,1,0},false));
        for(int i=0;i<180;++i){FinaleFrame g;AdvanceFinale(c,1/90.F,in,g);dmg+=g.harry_damage;}
        Check(dmg==10,"without the block the bolt lands");
        Check(SegmentHitsBox({0,-100,0},{0,100,0},15,{-48,-48,-48},{48,48,48})&&!SegmentHitsBox({0,-100,70},{0,100,70},15,{-48,-48,-48},{48,48,48}),
            "swept segment-box test");
    }
    if(argc==2){
        const std::filesystem::path root=argv[1];
        FinaleLevel level;std::string error;
        const bool ok=LoadFinaleLevel(wand::inspect_hp1_actor_visuals(root/"Maps/Lev5_Final.unr"),"lev5_final",level,&error);
        Check(ok,"owned level: "+error);
        FinaleRuntime r;Check(InitializeFinale(r,level,Books(),17),"owned finale initializes");
        Scenario(r,"owned");
        {
            // Authored VoldGridMovers brushes: 96 u square, two 96 u and two 192 u tall, all resting at Z -272.
            const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev5_Final.unr");
            unsigned movers=0;
            for(const auto& actor:census.actors){
                if(Lower(actor.qualified_class_name)!="engine.gridmover"||Lower(actor.tag)!="voldgridmovers")continue;
                std::int32_t brush=0;for(const auto& p:actor.serialized_properties)if(Lower(p.name)=="brush")brush=p.object_reference;
                const auto topology=wand::load_hp1_brush_topology(root/"Maps/Lev5_Final.unr",brush);
                Check(topology.status==wand::Hp1ProfileStatus::ok&&!topology.points.empty(),"owned grid mover brush loads");
                Vec3 lo{1e9F,1e9F,1e9F},hi{-1e9F,-1e9F,-1e9F};
                // Only node-referenced vertices: the point pool also holds unused entries.
                for(const auto& vx:topology.vertices){const auto& q=topology.points.at(static_cast<std::size_t>(vx.point_index));const Vec3 v{q.x,q.y,q.z};for(int i=0;i<3;++i){lo[i]=std::min(lo[i],v[i]);hi[i]=std::max(hi[i],v[i]);}}
                std::cout<<"grid mover brush "<<brush<<" at "<<actor.location_unreal.x<<','<<actor.location_unreal.y<<','<<actor.location_unreal.z<<" min "<<lo[0]<<','<<lo[1]<<','<<lo[2]<<" max "<<hi[0]<<','<<hi[1]<<','<<hi[2]<<'\n';
                for(int i=0;i<2;++i)Check(std::abs(lo[i]+48)<1&&std::abs(hi[i]-48)<1,"grid block is 96 u square");
                Check(std::abs(actor.location_unreal.z+lo[2]+272)<1&&(std::abs(hi[2]-48)<1||std::abs(hi[2]-96)<1),"grid block rests on the corridor floor");
                ++movers;
            }
            Check(movers==4,"four owned VoldGridMovers");
        }
        FinaleLevel office;
        const bool office_ok=LoadFinaleLevel(wand::inspect_hp1_actor_visuals(root/"Maps/Snapes_Office.unr"),"snapes_office",office,&error);
        Check(office_ok,"owned office: "+error);
        FinaleRuntime o;InitializeFinale(o,office,Books(),1);FinaleFrame f;
        Check(FinaleEvent(o,"GotoCreditsStoryBook",f)&&f.interlude&&f.interlude->kind==InterludeKind::EndGame&&f.exit&&f.exit->end_game,
            "Snape's office hands over to the end game");
        std::cout<<"owned finale runtime verified\n";
    }else Check(argc==1,"usage: test [owned-data-root]");
    std::cout<<"FINAL_RUNTIME_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<"FINAL_RUNTIME_TESTS=FAIL "<<error.what()<<'\n';return 1;}}
