// Host check that the Lev5_Final scene glue compiles against the real scene
// types and converts coordinates consistently with ActorLocalPosition.
#define HPVR_QUEST_CPU_ONLY
#include "hpvr/quest_final_runtime.h"
#include "hpvr/quest_final_presentation.h"
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
// quest_scene.cpp includes quest_final_scene.inl itself.
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error(message);}
bool Near3(const std::array<float,3>& a,const std::array<float,3>& b,float e){
    return std::abs(a[0]-b[0])<=e&&std::abs(a[1]-b[1])<=e&&std::abs(a[2]-b[2])<=e;
}
bool Listed(const std::vector<std::string>& list,const std::string& id){
    const auto name=AsciiFold(finale::FinaleSoundObject(id));
    return std::ranges::any_of(list,[&](const std::string& l){return AsciiFold(finale::FinaleSoundObject(l))==name;});
}
void Collect(std::set<std::string>& heard,const finale::FinaleFrame& f){
    for(const auto* v:{&f.sounds,&f.speech,&f.emotes})heard.insert(v->begin(),v->end());
    for(const auto& b:f.bursts)if(!b.sound.empty())heard.insert(b.sound);
    if(f.narrator_wobble)heard.emplace(finale::kWobbleNarration);
}
// Every cue the owned finale controllers raise in a full potion game, a long
// fight (wobbles, topples, mirror turns, reflected hits, death) and the
// Harry-dead taunt loop is in the gameplay cue list the frontend loads.
void TestOwnedSoundCoverage(FinaleScene scene,const std::filesystem::path& root){
    auto& r=scene.runtime;const auto list=finale::FinaleGameplaySounds();std::set<std::string> heard;
    finale::FinaleInput in;in.harry={1100,-3264,30};
    finale::FinaleFrame f;Check(finale::FinaleEvent(r,r.level.potion_controller_tag,f),"owned puzzle start");Collect(heard,f);
    for(int i=0;i<90*600&&r.potion.phase!=finale::PotionPhase::Won;++i){
        f={};finale::AdvanceFinale(r,1/90.F,in,f);Collect(heard,f);
        if(r.potion.phase==finale::PotionPhase::Idle&&r.potion.level>1){f={};finale::FinaleHarryHit(r,finale::HarryTarget::Bottle,finale::BottleIndex(finale::Bottle::Magic),true,f);Collect(heard,f);}
    }
    Check(r.potion.phase==finale::PotionPhase::Won,"owned potion game is won");
    f={};Check(finale::FinaleEvent(r,"FinalQuirrelTrig",f)&&f.encounter_started,"owned encounter");Collect(heard,f);
    for(int i=0;i<90*240&&r.boss.state!=finale::BossState::Dead;++i){
        f={};finale::AdvanceFinale(r,1/90.F,in,f);Collect(heard,f);
        if(i%45==0)for(unsigned c=0;c<r.columns.size();++c)if(r.columns[c].state==finale::ColumnState::Wobbling){
            finale::FinaleFrame g;finale::FinaleHarryHit(r,finale::HarryTarget::Column,c,true,g);Collect(heard,g);}
        if(i%270==0){finale::FinaleFrame g;finale::FinaleHarryHit(r,finale::HarryTarget::Mirror,0,true,g);Collect(heard,g);}
        // Reflected bolts: a straight bolt the scene sees leaving the mirror toward the boss.
        if(i%180==90&&r.boss.state!=finale::BossState::HitByColumn){finale::BossEvents be;finale::BossHitByColumn(r.boss,be);finale::MergeBoss(r,f,be);Collect(heard,f);}
    }
    for(int i=0;i<90*12;++i){f={};finale::AdvanceFinale(r,1/90.F,in,f);Collect(heard,f);}
    auto taunt=scene.runtime;in.harry_dead=true;f={};(void)finale::FinaleEvent(taunt,"FinalQuirrelTrig",f);
    for(int i=0;i<90*20;++i){f={};finale::AdvanceFinale(taunt,1/90.F,in,f);Collect(heard,f);}
    std::string missing;
    for(const auto& id:heard)if(!Listed(list,id))missing+=" "+id;
    Check(missing.empty(),"finale cues missing from FinaleGameplaySounds:"+missing);
    Check(heard.size()>=30,"the owned run raises the finale cues: "+std::to_string(heard.size()));
    // Each listed cue is an owned Engine.Sound in one of its candidate packages.
    std::map<std::string,wand::Hp1PackageLinkTable> tables;std::string absent,silent;unsigned decoded=0;
    for(const auto& id:list){
        const auto name=AsciiFold(finale::FinaleSoundObject(id));bool found=false,ok=false;
        for(const auto& package:finale::FinaleSoundPackages(id)){
            if(!tables.contains(package))tables[package]=wand::inspect_hp1_package_link_table(root/package);
            for(const auto& e:tables.at(package).exports)
                if(e.qualified_class_name=="Engine.Sound"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==name){
                    found=true;ok=wand::load_hp1_mpeg_sound(root/package,e.reference).status==wand::Hp1ProfileStatus::ok;break;}
            if(ok)break;
        }
        if(!found)absent+=" "+id;else if(!ok)silent+=" "+id;else ++decoded;
    }
    std::cout<<"finale cues listed="<<list.size()<<" heard="<<heard.size()<<" decoded="<<decoded<<" absent=["<<absent<<" ] not_mpeg=["<<silent<<" ]\n";
    Check(absent.empty(),"every finale cue exists in the owned packages:"+absent);
    Check(decoded*10>=list.size()*9,"at least 90% of the finale cues decode as MPEG");
}
// Bottles, columns and gargoyles are drawn as challenge props; their pose and
// presence follow the runtime; the Mirror mover is bound and turns with it.
void TestOwnedPresentation(const std::filesystem::path& root,const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    const auto map=root/"Maps/Lev5_Final.unr";
    std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;
    std::vector<CollisionTriangle> collision;std::vector<ChallengeProp> props;std::vector<FlameEmitter> flames;std::vector<GlowEmitter> glows;
    Check(LoadChallengeProps(root,map,start,yaw,{},vertices,pixels,layers,collision,props,flames,glows,true),"owned Lev5_Final props load");
    const auto count=[&](std::string_view cls){return std::ranges::count_if(props,[&](const ChallengeProp& p){return p.name==cls&&p.count>0;});};
    std::cout<<"finale props bottles="<<count("hub4.dummypotionbottle")+count("hub4.magicpotionbottle")<<" columns="<<count("hub5.hub5column")
             <<" gargoyles="<<count("hub5.hub5gargoyle")<<" layers="<<layers<<'\n';
    Check(count("hub4.dummypotionbottle")==5&&count("hub4.magicpotionbottle")==1,"the six potion bottles are drawn");
    Check(count("hub5.hub5column")==21&&count("hub5.hub5gargoyle")==17,"all 21 columns and 17 gargoyles are drawn");
    std::vector<DoorDraw> doors;
    Check(LoadIntroDoors(root,map,start,yaw,{},256,256,&vertices,&pixels,&layers,&doors),"owned Lev5_Final movers load");
    std::int32_t mirror_ref=0;for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hub5.mirror")mirror_ref=a.actor_reference;
    Check(mirror_ref&&std::ranges::any_of(doors,[&](const DoorDraw& d){return d.actor_reference==mirror_ref&&!d.collision_only&&d.vertex_count>0;}),"the Mirror of Erised brush is a drawn mover");
    FinaleScene scene;std::string error;
    Check(LoadFinaleScene(root,map,census,"lev5_final",start,yaw,scene,&error)&&BindFinaleActors(scene,census,doors,&error),"owned finale binds: "+error);
    Check(scene.gargoyle_refs.size()==17&&scene.mirror_door>=0,"gargoyles and the mirror mover bind");
    const auto prop_of=[&](finale::HarryTarget kind,unsigned index)->const ChallengeProp*{
        for(const auto& t:scene.targets)if(t.kind==kind&&t.index==index)
            for(const auto& p:props)if(p.reference==t.reference)return &p;
        return nullptr;};
    // Bottles slide with the shuffle.
    const auto* magic=prop_of(finale::HarryTarget::Bottle,finale::BottleIndex(finale::Bottle::Magic));Check(magic,"magic bottle prop");
    Matrix4 model{};Check(FinalePropModel(scene,magic->reference,{},magic->minimum,magic->maximum,model)&&model[12]==0&&model[14]==0,"a resting bottle is not moved");
    scene.runtime.potion.position[finale::BottleIndex(finale::Bottle::Magic)]=finale::Add(scene.runtime.potion.config.bottle_start[finale::BottleIndex(finale::Bottle::Magic)],{0,100,0});
    Check(FinalePropModel(scene,magic->reference,{},magic->minimum,magic->maximum,model)&&std::abs(std::hypot(model[12],model[14])-100*kMetersPerUnrealUnit)<1e-3F,"a shuffled bottle draws at its live slot");
    // Bottleflash: 1 s after the first PotionShuffeStart every dummy draws
    // PotionBottleBlueMesh, the magic bottle's mesh, so all six look the same.
    {
        const auto drawn=[&](const ChallengeProp& p){return FinalePropDrawRange(scene,p,ChallengePropDrawRange(p,false,0));};
        const auto same_mesh=[&](std::pair<std::uint32_t,std::uint32_t> a,std::pair<std::uint32_t,std::uint32_t> b){
            if(!a.second||a.second!=b.second||a.first+a.second>vertices.size()||b.first+b.second>vertices.size())return false;
            for(std::uint32_t i=0;i<a.second;++i){const auto& u=vertices[a.first+i];const auto& v=vertices[b.first+i];
                if(u.texture_layer!=v.texture_layer||u.texture_uv[0]!=v.texture_uv[0]||u.texture_uv[1]!=v.texture_uv[1])return false;}
            return true;};
        std::vector<const ChallengeProp*> dummies;
        for(unsigned i=0;i<finale::BottleIndex(finale::Bottle::Magic);++i){
            const auto* d=prop_of(finale::HarryTarget::Bottle,i);Check(d&&d->broken_count>0&&!d->breakable,"dummy bottle cooks the blue range");dummies.push_back(d);}
        const auto all_blue=[&]{return std::ranges::all_of(dummies,[&](const ChallengeProp* d){return same_mesh(drawn(*d),drawn(*magic));});};
        Check(std::ranges::none_of(dummies,[&](const ChallengeProp* d){return same_mesh(drawn(*d),drawn(*magic));}),"before the first shuffle the dummies keep their colours");
        const auto pristine=scene;finale::FinaleInput in;in.harry={1100,-3264,30};finale::FinaleFrame f;
        Check(finale::FinaleEvent(scene.runtime,scene.runtime.level.potion_controller_tag,f),"first PotionShuffeStart");
        for(int i=0;i<81;++i){f={};finale::AdvanceFinale(scene.runtime,1/90.F,in,f);}
        Check(!all_blue(),"0.9 s into the flash the dummies are not yet blue");
        for(int i=0;i<10;++i){f={};finale::AdvanceFinale(scene.runtime,1/90.F,in,f);}
        Check(all_blue(),"1 s after PotionShuffeStart all six bottles draw the same mesh");
        for(int i=0;i<90*3;++i){f={};finale::AdvanceFinale(scene.runtime,1/90.F,in,f);}
        Check(scene.runtime.potion.blue&&all_blue(),"the blue mesh persists through the shuffles");
        MapEventGraph g;Check(g.Load(census),"restore graph");
        RestoreFinaleMilestones(scene,pristine,g,false,false,false);Check(!all_blue(),"a fresh restore resets the colours");
        RestoreFinaleMilestones(scene,pristine,g,true,false,false);Check(all_blue(),"a restore past the won puzzle keeps the dummies blue");
        std::cout<<"finale potion blue dummies="<<dummies.size()<<" blue_vertices="<<dummies.front()->broken_count<<'\n';
        scene=pristine;
    }
    // Columns tip while falling and vanish once shattered; gargoyles vanish when broken.
    const auto* column=prop_of(finale::HarryTarget::Column,0);Check(column,"arena column prop");
    auto& c=scene.runtime.columns[0];c.state=finale::ColumnState::Falling;c.clock=scene.runtime.column_timing.fall_seconds*.9F;
    Check(FinalePropModel(scene,column->reference,{},column->minimum,column->maximum,model)&&model[5]<.5F,"a falling column tips over");
    // The authored clips: `fall` lays the column along yaw+90, `teeter` rocks it and returns.
    {
        Check(scene.column_teeter.frames.size()==60&&scene.column_fall.frames.size()==15,"the two column clips load");
        const std::array<float,3> top{(column->minimum[0]+column->maximum[0])*.5F,column->maximum[1],(column->minimum[2]+column->maximum[2])*.5F};
        const auto image=[&]{FinalePropModel(scene,column->reference,{},column->minimum,column->maximum,model);std::array<float,3> r{};
            for(unsigned i=0;i<3;++i)r[i]=model[i]*top[0]+model[4+i]*top[1]+model[8+i]*top[2]+model[12+i];return r;};
        c.clock=scene.runtime.column_timing.fall_seconds;
        const auto lying=image();
        auto along=SubtractVector(FinaleToLocal(finale::Add(c.position,finale::ColumnFallDirection(c)),scene.start,scene.yaw),FinaleToLocal(c.position,scene.start,scene.yaw));
        const auto moved=SubtractVector(lying,top);std::array<float,3> unit{};Check(NormalizeVector(along,&unit),"fall direction");
        std::cout<<"finale column fall along="<<DotVector(moved,unit)<<" drop="<<-moved[1]<<" height="<<column->maximum[1]-column->minimum[1]<<'\n';
        Check(DotVector(moved,unit)>3.5F&&moved[1]<-3.F,"the fall clip lays the column along yaw+90");
        c.state=finale::ColumnState::Wobbling;float sway=0;
        for(int i=0;i<=40;++i){c.clock=scene.runtime.column_timing.teeter_seconds*i/40;const auto p=image();sway=std::max(sway,std::hypot(p[0]-top[0],p[2]-top[2]));}
        c.clock=0;const auto rest=image();
        std::cout<<"finale column teeter sway="<<sway<<" start_offset="<<std::hypot(rest[0]-top[0],rest[2]-top[2])<<'\n';
        Check(sway>.05F&&sway<2.F,"the teeter clip rocks the column");
        c.state=finale::ColumnState::Falling;
        const auto broken=std::ranges::find_if(props,[](const ChallengeProp& p){return p.name=="hub5.hub5gargoyle";});
        const auto at=scene.gargoyle_refs.at(broken->reference);auto& gargoyle=scene.runtime.gargoyles[at];
        const auto shape=[&]{const auto r=FinalePropDrawRange(scene,*broken,ChallengePropDrawRange(*broken,false,0));float high=-1e9F;
            for(std::uint32_t i=0;i<r.second;++i)high=std::max(high,vertices[r.first+i].position[1]);return high-broken->minimum[1];};
        const float whole=shape();gargoyle.life=1;const float second=shape();gargoyle.life=2;const float third=shape();gargoyle.life=0;
        std::cout<<"finale gargoyle heights "<<whole<<' '<<second<<' '<<third<<'\n';
        Check(whole>second&&second>third&&third>1.F,"a gargoyle erodes through Broke2 and Broke3");
    }
    const auto blockers=[&]{std::vector<CollisionTriangle> t;AppendFinaleBlockers(scene,t);return t.size();};
    const auto standing=blockers();const auto signature=FinaleBlockerSignature(scene);
    c.state=finale::ColumnState::Destroyed;
    Check(!FinalePropModel(scene,column->reference,{},column->minimum,column->maximum,model),"a shattered column is not drawn");
    Check(standing==(20+17)*charms_block::kBoxTriangleCount&&FinaleBlockerSignature(scene)==signature,"falling columns stop blocking, the rest block");
    scene.runtime.gargoyles[0].alive=false;
    const auto gone=std::ranges::find_if(scene.gargoyle_refs,[](const auto& g){return g.second==0;});
    Check(gone!=scene.gargoyle_refs.end()&&!FinalePropModel(scene,gone->first,{},{},{},model),"a destroyed gargoyle is not drawn");
    Check(blockers()==(20+16)*charms_block::kBoxTriangleCount&&FinaleBlockerSignature(scene)!=signature,"a broken gargoyle leaves the collision");
    // The Mirror mover follows the runtime yaw.
    Check(!SyncFinaleMirror(scene,doors),"the mirror starts at its authored yaw");
    scene.runtime.mirror.yaw=finale::WrapYaw(scene.mirror_base_yaw-8192);
    Check(SyncFinaleMirror(scene,doors)&&doors[static_cast<std::size_t>(scene.mirror_door)].motion.pose.rotation_units[1]==-8192,"the mirror mover turns with the runtime");
    std::cout<<"OWNED_FINALE_PRESENTATION=PASS props="<<props.size()<<" movers="<<doors.size()<<'\n';
}
void TestSoundCoverage(){
    const auto list=finale::FinaleGameplaySounds();
    for(const auto* s:finale::kCastSpeech)Check(Listed(list,s),std::string("cast speech listed ")+s);
    Check(Listed(list,"Hub5_sfx.potion_shuffle_faster4")&&Listed(list,std::string(finale::kMirrorRotateSound))&&Listed(list,"harry_159"),"potion, mirror and narration cues listed");
    Check(finale::FinaleSoundPackages("Hub5_sfx.mirror_rotate").back()=="Sounds/Hub5_sfx.uax"&&finale::FinaleSoundPackages("147Voldermort22").front()=="Sounds/AllDialog.uax","cue packages");
}
// CutScene17 `fadeout 2.0` then `trigger ReallyGotoStoryBook`: without a shipped Snapes_Office
// the Lev5_Final shared exit ends on the RELEASE_END notice and Harry stays on the map. The exit
// must clear the fade, or the view stays black after the notice (RequestLevelTravel and
// AbortMapTransition clear the shared cutscene fade on every path that queues no travel;
// quest_cutscene_presentation_tests covers Clear()).
void TestReleaseEndClearsFade(){
    const auto* row=FindQuestMap(kLev5FinalMapId);
    Check(row&&UsesSharedLevelExit(row->id)&&HasFinaleRuntime(row->id),"Lev5_Final leaves through the shared exit with the finale runtime");
    // Row 29 is a developer preview (kMapDeveloperPreview): the exit travels with --developer and
    // stays a RELEASE_END without it until Snapes_Office ships.
    const bool office_ships=IsShippedQuestMap(kSnapesOfficeMapId);
    const bool office_preview=HasDeveloperPreviewRules(kSnapesOfficeMapId);
    Check(office_ships||office_preview,"Snapes_Office ships or is a developer preview");
    for(const bool developer:{false,true}){
        SetDeveloperQuestMaps(developer);
        for(const std::string_view stem:{std::string_view("snapes_office"),std::string_view()})
            Check((campaign::ReachableTravelTarget(*row,stem)!=nullptr)==(office_ships||(developer&&office_preview)),
                "the CutScene17 exit queues travel when Snapes_Office ships or under --developer (else RELEASE_END)");
    }
    SetDeveloperQuestMaps(false);
}
}

int main(int argc,char** argv){try{
    hpvr_hp1_player_start_report start{};start.position_m[0]=-37.9F;start.position_m[1]=-3.4F;start.position_m[2]=37.9F;
    const float yaw=.7F;
    wand::Hp1ActorVisual a;a.location_unreal={768,-3264,80};
    const auto local=ActorLocalPosition(a,start,yaw);
    Check(Near3(local,FinaleToLocal({768,-3264,80},start,yaw),1e-4F),"finale local matches ActorLocalPosition");
    const auto back=FinaleToUnreal(local,start,yaw);
    Check(std::abs(back[0]-768)<.01F&&std::abs(back[1]+3264)<.01F&&std::abs(back[2]-80)<.01F,"unreal round trip");
    const auto dir=FinaleDirectionToUnreal(SubtractVector(FinaleToLocal({100,0,0},start,yaw),FinaleToLocal({0,0,0},start,yaw)),yaw);
    Check(std::abs(dir[0]-100)<.01F&&std::abs(dir[1])<.01F,"direction conversion ignores the start offset");
    const auto f=FinaleSceneForward(FinaleScene{{},start,yaw,true,0},16384);
    Check(Near3(f,SubtractVector(FinaleToLocal({0,1,0},start,yaw),FinaleToLocal({0,0,0},start,yaw)),1e-4F)||
        std::abs(std::sqrt(f[0]*f[0]+f[1]*f[1]+f[2]*f[2])-1)<1e-4F,"forward is a unit vector along +Y");
    Check(IsFinaleStem("Lev5_Final.unr")&&IsFinaleStem("snapes_office")&&!IsFinaleStem("lev2_hogfront"),"finale stems");
    if(argc==2){
        const std::filesystem::path root=argv[1];
        const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev5_Final.unr");
        FinaleScene scene;std::string error;
        const bool ok=LoadFinaleScene(root,root/"Maps/Lev5_Final.unr",census,"lev5_final",start,yaw,scene,&error);
        Check(ok,"owned finale scene loads: "+error);
        Check(scene.block_boxes.size()==4&&std::ranges::all_of(scene.block_boxes,[](const finale::BlockBox& b){return b.max[0]-b.min[0]>95&&b.max[2]-b.min[2]>95;}),
            "corridor block boxes come from the GridMover brushes");
        Check(scene.damage_events.size()==1&&scene.damage_events.begin()->second==200,"PotionsFireDamageSpecial (Damage 200) loads for KillHarry and the fire walls");
        MapEventGraph graph;const bool graph_ok=graph.Load(census);
        Check(graph_ok,"owned Lev5_Final event graph loads");
        {   // GradualMover0 (TriggerToggle, Tag door) takes Tags[0]: the scenes open the potion room.
            std::int32_t door=0;for(const auto& a:census.actors)if(AsciiFold(a.object_name)=="gradualmover0")door=a.actor_reference;
            const auto moved=[&](const char* tag){MapEventGraph g;Check(g.Load(census),"door graph");(void)g.DrainEffects();(void)g.Dispatch(tag);
                const auto effects=g.DrainEffects();
                return std::ranges::any_of(effects,[&](const MapEventEffect& e){return e.kind==MapEventKind::mover_trigger&&e.actor_reference==door;});};
            Check(door&&moved("potionsroomdoor")&&!moved("door"),"potionsroomdoor moves the potion room door");
            std::set<std::string> used{"cutscene2","cutscene3"};
            const auto is_used=[&](std::string_view name){return used.contains(std::string(name));};
            Check(PotionRoomRepair(is_used,false,false,true)=="potionpuzzlecontroler","a bank with the riddle scene used restarts the round");
            Check(PotionRoomRepair(is_used,true,false,true).empty()&&PotionRoomRepair(is_used,false,true,true).empty(),"not while the scene still waits, nor after a win");
            used.erase("cutscene3");
            Check(PotionRoomRepair(is_used,false,false,true)=="potionsroomdoor"&&PotionRoomRepair(is_used,false,false,false).empty(),"a shut door behind the opening scene is opened, an open one kept");
            used.clear();Check(PotionRoomRepair(is_used,false,false,true).empty(),"a fresh map is left alone");
        }
        {
            // Harry's spell hits reach the graph at once: the magic bottle on the
            // last round starts CutScene6 (PotionWin), a dummy CutScene10 (PotionLose).
            const auto cutscene_started=[&](MapEventGraph& g,const char* tag){
                std::int32_t ref=0;
                for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name).ends_with(".cutscene")&&AsciiFold(a.tag)==tag)ref=a.actor_reference;
                const auto effects=g.DrainEffects();
                return ref&&std::ranges::any_of(effects,[&](const MapEventEffect& e){return e.kind==MapEventKind::cutscene_start&&e.actor_reference==ref;});
            };
            for(const bool magic:{true,false}){
                FinaleScene probe=scene;MapEventGraph g;Check(g.Load(census),"probe graph");(void)g.DrainEffects();
                probe.runtime.potion.level=6;probe.runtime.potion.phase=finale::PotionPhase::Idle;probe.runtime.potion.collisions=true;
                probe.targets={{-77,finale::HarryTarget::Bottle,magic?5U:0U}};
                Check(FinaleSpellHit(probe,g,-77,true),"bottle is a finale target");
                (void)g.Advance(0);
                Check(magic?probe.runtime.potion.phase==finale::PotionPhase::Won&&cutscene_started(g,"potionwin")
                           :probe.runtime.potion.phase==finale::PotionPhase::Lost&&cutscene_started(g,"potionlose"),
                      magic?"Flipendo on the magic bottle starts CutScene6":"a dummy bottle starts CutScene10");
            }
        }
        finale::FinaleFrame frame;
        Check(FinaleSceneDispatch(scene,graph,"PotionPuzzleControler",frame)&&!frame.triggers.empty(),"puzzle start forwards PotionShuffeStart1 into the graph");
        {
            // One shared per-frame FinaleFrame: a later dispatch must not re-send earlier triggers.
            const auto first_effects=graph.DrainEffects().size();
            const auto before=frame.triggers.size();
            Check(FinaleSceneDispatch(scene,graph,"viewflashRed",frame)&&frame.view_flashes==1&&frame.triggers.size()==before,"flash adds no trigger");
            (void)graph.Advance(0);
            std::cout<<"puzzle start effects "<<first_effects<<'\n';
            Check(first_effects>0&&graph.DrainEffects().empty(),"earlier frame triggers are not re-dispatched");
        }
        frame={};Check(FinaleSceneDispatch(scene,graph,"FinalQuirrelTrig",frame)&&frame.encounter_started,"encounter starts");
        FinaleScenePose pose;pose.harry_local=FinaleToLocal({1500,-3264,0},start,yaw);
        unsigned spells=0;
        for(int i=0;i<90*10;++i){finale::FinaleFrame g;AdvanceFinaleScene(scene,graph,1/90.F,pose,g);spells=std::max<unsigned>(spells,static_cast<unsigned>(FinaleSpellPositions(scene).size()));}
        Check(spells>0&&graph.healthy(),"bolts fly in scene space and the graph stays healthy");
        const auto boss=FinaleBossPosition(scene),mirror=FinaleToLocal({768,-3264,80},start,yaw);
        const float dx=boss[0]-mirror[0],dz=boss[2]-mirror[2];
        Check(std::abs(std::sqrt(dx*dx+dz*dz)-205.7F*kMetersPerUnrealUnit)<.05F,"boss circles the mirror at 4.1 m in scene space");
        {
            FinaleScene fresh;Check(LoadFinaleScene(root,root/"Maps/Lev5_Final.unr",census,"lev5_final",start,yaw,fresh,&error),"fresh owned finale");
            TestOwnedSoundCoverage(std::move(fresh),root);
            TestOwnedPresentation(root,census,start,yaw);
        }
        std::cout<<"owned finale scene verified\n";
    }else Check(argc==1,"usage: test [owned-data-root]");
    TestSoundCoverage();
    TestReleaseEndClearsFade();
    std::cout<<"FINAL_SCENE_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<"FINAL_SCENE_TESTS=FAIL "<<error.what()<<'\n';return 1;}}
