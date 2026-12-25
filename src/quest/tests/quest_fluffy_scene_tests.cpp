#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"

#include <bit>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}
bool Near(float a,float b,float e){return std::abs(a-b)<=e;}
wand::Hp1ActorVisual Actor(std::int32_t ref,const char* cls,float x,float y,float z,const char* tag="",std::int32_t yaw=0){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.location_unreal={x,y,z};a.rotation_units={0,yaw,0};a.tag=tag;
    a.location_serialized=true;return a;
}
void Text(wand::Hp1ActorVisual& a,const char* name,std::int64_t index,const char* value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.array_index=index;p.text_value=value;p.text_value_serialized=true;a.serialized_properties.push_back(p);
}
void Number(wand::Hp1ActorVisual& a,const char* name,float value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.value.resize(4);const auto bits=std::bit_cast<std::uint32_t>(value);
    std::memcpy(p.value.data(),&bits,4);a.serialized_properties.push_back(p);
}
// Owned map 24: WoodChest0 ejects WCPlumpton + 2 ChocolateFrogs (no inherited default
// beans), and the map-24 front-end bakes every Fluffy HUD bar draw the HUD pass looks up.
void Owned(const std::filesystem::path& root){
    const auto map=root/"Maps/Lev5_fluffy.unr";
    hpvr::wand::Hp1PackageReadScope read_cache;
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned map-24 player start");
    const float yaw=start.rotation_units[1]*kTau/65536;
    std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;
    std::vector<CollisionTriangle> collision;std::vector<ChallengeProp> props;
    std::vector<FlameEmitter> flames;std::vector<GlowEmitter> glows;
    Check(LoadChallengeProps(root,map,start,yaw,{},vertices,pixels,layers,collision,props,flames,glows),"owned map-24 props load");
    const auto chest=std::ranges::find_if(props,[](const auto& p){return chest::IsChest(p.name);});
    Check(chest!=props.end()&&chest->name=="hprops.woodchest","WoodChest0 is a chest prop");
    std::vector<BeanDraw> beans;
    Check(LoadOwnedBeans(root,map,start,yaw,vertices,pixels,layers,beans),"owned map-24 rewards load");
    unsigned cards=0,frogs=0,other=0;
    for(const auto& b:beans){
        if(b.source_actor!=chest->reference){other+=b.kind==1;continue;}
        Check(b.actor_reference>=0x20000000,"chest reward has a persistent spawned id");
        if(b.kind==4){++cards;Check(b.actor_reference==chest::RewardActor(chest->reference,0),"WCPlumpton is EjectedObjects[0]");}
        else if(b.kind==1){++frogs;
            Check(b.actor_reference==chest::RewardActor(chest->reference,1)||b.actor_reference==chest::RewardActor(chest->reference,2),"frogs are EjectedObjects[1..2]");
            Check(b.frames>1&&b.count>0,"chest frog is the animated ChocolateFrog");}
        else Check(false,"no jelly bean leaks from the bronzechest class defaults");
    }
    Check(cards==1&&frogs==2&&other==0,"WoodChest0 gives 1 card and 2 Chocolate Frogs; no placed frogs");
    std::cout<<"OWNED_FLUFFY_CHEST=PASS cards="<<cards<<" frogs="<<frogs<<'\n';
    QuestFrontEnd front;Check(LoadFrontAssets(root,&front.assets,24),"owned map-24 front-end");
    std::vector<GpuVertex> hud;std::vector<std::uint8_t> textures;std::uint32_t hud_layers=0,count=0;std::map<std::string,FrontDrawRange> ranges;
    Check(AppendFrontGeometry(front,hud,textures,hud_layers,ranges,count),"map-24 front geometry");
    const unsigned span=FluffyBarPixelSpan(front.assets.fluffy_bar_size);
    Check(span==90,"128 px bar minus the 38 px head cap");
    for(unsigned slot=0;slot<fluffy::kHeads;++slot){
        Check(ranges.contains(FluffyBarEmptyKey(slot))&&ranges.at(FluffyBarEmptyKey(slot)).count==6,"bar backing baked");
        for(bool asleep:{false,true})for(unsigned px=0;px<=span;++px)
            Check(ranges.contains(FluffyBarKey(slot,asleep,px))&&ranges.at(FluffyBarKey(slot,asleep,px)).count==6,"every bar fill baked");
    }
    Check(!ranges.contains(FluffyBarKey(0,false,span+1))&&!ranges.contains(FluffyBarEmptyKey(3)),"no out-of-range bar draws");
    QuestFrontEnd previous;Check(LoadFrontAssets(root,&previous.assets,23),"owned map-23 front-end");
    hud.clear();textures.clear();hud_layers=0;ranges.clear();
    Check(AppendFrontGeometry(previous,hud,textures,hud_layers,ranges,count)&&!ranges.contains(FluffyBarEmptyKey(0)),"other rows bake no Fluffy bars");
    std::cout<<"OWNED_FLUFFY_HUD_DRAWS=PASS span="<<span<<'\n';
}
// The posed heads and the cooked whole-body clips stand on one place.
void HeadsStandOnTheCook(const std::filesystem::path& root){
    const auto map=root/"Maps/Lev5_fluffy.unr";
    hpvr::wand::Hp1PackageReadScope read_cache;
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"player start");
    const float yaw=start.rotation_units[1]*kTau/65536;
    const auto scene=hpvr::wand::build_hp1_textured_bsp_scene(root,map,kMetersPerUnrealUnit,kMaximumTriangles);
    Check(scene.status==hpvr::wand::Hp1ProfileStatus::ok,"BSP decode");
    std::vector<GpuVertex> vertices;
    for(const auto& v:scene.vertices){const auto p=RotateYaw({v.position_m.x-start.position_m[0],v.position_m.y-start.position_m[1],v.position_m.z-start.position_m[2]},yaw);
        vertices.push_back({{p[0],p[1],p[2]},{0,0},{0,0},0,v.polygon_flags,0,0xffffff});}
    const auto map_count=static_cast<std::uint32_t>(vertices.size());
    std::vector<std::uint8_t> pixels(std::size_t(scene.texture_layer_count)*256*256*4);std::uint32_t layers=scene.texture_layer_count,frame_vertices=0,frames=0;
    std::vector<CharacterDraw> cast;QuestSpellTargets targets;
    Check(LoadOwnedCharacters(root,map,start,yaw,layers,vertices,map_count,{},&vertices,&pixels,&layers,&frame_vertices,&frames,&cast,&targets),"map 24 cast");
    const auto dog=std::ranges::find_if(cast,[](const auto& d){return AsciiFold(d.class_name)=="hub5.fluffy";});
    Check(dog!=cast.end()&&dog->clips.contains("bodybreath"),"Fluffy is in the cast");
    FluffyPoser poser;
    Check(LoadFluffyPoser(poser,root,cast,vertices,dog->actor_reference),"the head poser finds the cooked mesh");
    Check(std::abs(poser.scale-2*kMetersPerUnrealUnit)<1e-4F,"Hub5.Fluffy DrawScale 2");
    // Every cooked body clip, sampled like the cook, lands on the cooked vertices.
    float worst=0;unsigned compared=0;
    for(const auto& [name,clip]:dog->clips){
        const auto sequence=poser.sequences.find(name);if(sequence==poser.sequences.end())continue;
        for(const std::uint32_t frame:{0U,clip.frame_count/2}){
            const auto pose=hpvr::wand::sample_hp1_skeletal_animation(poser.skin,poser.animation,sequence->second,clip.duration*float(frame)/float(clip.frame_count),true);
            for(std::size_t i=0;i<poser.point_of.size();++i){
                const auto& cooked=vertices[clip.first_vertex+std::size_t(frame)*dog->vertex_count+i].position;
                const auto at=AddVector(poser.origin,poser.Local(pose.points.at(poser.point_of[i])));
                worst=std::max(worst,std::hypot(at[0]-cooked[0],at[1]-cooked[1],at[2]-cooked[2]));
            }
            ++compared;
        }
    }
    Check(compared>=10&&worst<.002F,("posed and cooked vertices agree, worst "+std::to_string(worst)).c_str());
    std::cout<<"OWNED_FLUFFY_HEAD_PLACE=PASS frames="<<compared<<" worst_m="<<worst<<'\n';
    // A sleeping head channel (fullsleep on bone_headX01, AT_Replace) is drawn, not only
    // shown on the HUD: its head moves and drops, and the other two heads stay where they were.
    const auto pose=[&](const fluffy::Step& step){for(int i=0;i<3;++i)PoseFluffyHeads(poser,step,true,1.F);
        Check(poser.active,"the head poser draws this step");return poser.frame;};
    const fluffy::Step awake;const auto base=pose(awake);
    std::array<std::vector<bool>,fluffy::kHeads> moved_by{};
    for(unsigned h=0;h<fluffy::kHeads;++h){
        auto step=awake;step.heads[h]={"fullsleep",.5F,true};const auto asleep=pose(step);
        float most=0,drop=0;unsigned moved=0;moved_by[h].assign(base.size(),false);
        for(std::size_t i=0;i<base.size();++i){
            const auto& a=base[i].position;const auto& b=asleep[i].position;const float d=std::hypot(b[0]-a[0],b[1]-a[1],b[2]-a[2]);
            most=std::max(most,d);if(d>.02F){++moved;drop+=b[1]-a[1];moved_by[h][i]=true;}
        }
        drop/=float(std::max(1U,moved));
        std::cout<<"OWNED_FLUFFY_SLEEP_HEAD head="<<h<<" moved="<<moved<<'/'<<base.size()<<" max_m="<<most<<" mean_dy_m="<<drop<<'\n';
        Check(most>.15F&&moved>40&&moved<base.size()/3,("a sleeping head is drawn in its own pose: head "+std::to_string(h)).c_str());
        Check(drop<-.05F,("the sleeping head hangs down: head "+std::to_string(h)).c_str());
        (void)pose(awake);
    }
    for(unsigned a=0;a<fluffy::kHeads;++a)for(unsigned b=a+1;b<fluffy::kHeads;++b){unsigned both=0;
        for(std::size_t i=0;i<base.size();++i)both+=moved_by[a][i]&&moved_by[b][i];
        Check(both==0,"one head's sleep moves no vertex of another head");}
    std::cout<<"OWNED_FLUFFY_SLEEP_HEADS=PASS\n";
}
}  // namespace

int main(int argc,char** argv){try{
    hpvr_hp1_player_start_report start{};start.position_m[0]=12.F;start.position_m[1]=3.F;start.position_m[2]=-40.F;
    const float yaw=.7F;
    const std::array<float,3> unreal{769.6F,2107.3F,86.1F};
    const auto local=FluffyLocalFromUnreal(unreal,start,yaw);
    const auto back=FluffyUnrealFromLocal(local,start,yaw);
    for(unsigned i=0;i<3;++i)Check(Near(back[i],unreal[i],.01F),"unreal/local round trip");
    wand::Hp1ActorVisual probe=Actor(1,"x.y",unreal[0],unreal[1],unreal[2]);
    const auto reference=ActorLocalPosition(probe,start,yaw);
    for(unsigned i=0;i<3;++i)Check(Near(reference[i],local[i],1e-4F),"matches ActorLocalPosition");

    Check(fluffy_level::IsCastClass("hub5.fluffy")&&fluffy_level::IsPlayerClass("hub5.harryl502"),"cast hooks");

    wand::Hp1ActorVisualCensus census;census.status=wand::Hp1ProfileStatus::ok;
    census.actors.push_back(Actor(10,"Hub5.fluffy",769.6F,2107.3F,86.1F,"",-136));
    census.actors.push_back(Actor(11,"Hub5.HarryL502",2082,-871,128,"HarryL502"));
    auto bp=Actor(20,"Engine.BlockPlayer",912.8F,2114.1F,147.6F,"BlockPlayerFluffyTag");
    bp.collision_radius=20;bp.collision_radius_serialized=true;bp.collision_height=200;bp.collision_height_serialized=true;
    Number(bp,"CollisionWidth",320);
    {wand::Hp1ClassDefaultProperty p;p.name="CollideType";p.value={2};bp.serialized_properties.push_back(p);}
    census.actors.push_back(bp);
    census.actors.push_back(Actor(30,"HPBase.BossEncounterTrigger",1200,2344,0,"BossEncounterTrigger",-32816));
    auto win=Actor(51,"HPBase.CutScene",0,0,0,"FluffySleep");Text(win,"Cast1Script",35,"ChangeLevel Lev5_snare.unr");census.actors.push_back(win);

    CharacterDraw dog;dog.actor_reference=10;dog.class_name="Hub5.fluffy";
    for(const auto* name:{"bodybreath","fullatttackmid","fullfall","fullonground","fullblink"})dog.clips[name].duration=1.F;
    { // heads come from the cooked Dummy18/09/22 sockets, never from constants.
        std::vector<CharacterDraw> bare{dog};FluffySceneRuntime rejected;
        Check(!ConfigureFluffyScene(census,start,yaw,bare,7,rejected)&&!rejected.configured,"missing bone sockets reject the encounter");
    }
    const std::array<std::array<float,3>,3> socket_offsets{{{150,80,37},{168,2,58},{140,-75,34}}};
    for(unsigned h=0;h<3;++h)dog.bone_sockets.emplace_back(std::array<const char*,3>{"dummy18","dummy09","dummy22"}[h],socket_offsets[h]);
    { // PrePivot (world axes) shifts BonePos; yaw 16384 puts world +Y on the dog's forward.
        auto turned=census;turned.actors[0].rotation_units={0,16384,0};
        wand::Hp1ClassDefaultProperty pre;pre.name="PrePivot";pre.value.resize(12);const float v[3]{0,7,-4};std::memcpy(pre.value.data(),v,12);
        turned.actors[0].serialized_properties.push_back(pre);
        std::vector<CharacterDraw> one{dog};FluffySceneRuntime pivoted;
        Check(ConfigureFluffyScene(turned,start,yaw,one,7,pivoted)&&pivoted.heads_from_bones,"PrePivot fluffy configures");
        const auto& o=pivoted.level.level.boss.head_offsets[0];
        Check(Near(o[0],150+7,.05F)&&Near(o[1],80,.05F)&&Near(o[2],37-4,.05F),"PrePivot joins the bone sockets in body axes");
        auto renamed=dog;renamed.bone_sockets[1].first="dummy10";std::vector<CharacterDraw> bad{renamed};FluffySceneRuntime wrong;
        Check(!ConfigureFluffyScene(census,start,yaw,bad,7,wrong),"sockets must be Dummy18/09/22 in head order");
    }
    std::vector<CharacterDraw> actors{dog};
    FluffySceneRuntime scene;
    Check(ConfigureFluffyScene(census,start,yaw,actors,7,scene)&&scene.configured&&scene.heads_from_bones,"scene configures from census");
    for(unsigned h=0;h<3;++h)for(unsigned a=0;a<3;++a)
        Check(Near(scene.level.level.boss.head_offsets[h][a],socket_offsets[h][a],.05F),"head offsets come from the bone sockets");
    // Cues: positional and silent from far away (the load cutscene's library).
    Check(FluffyCueGain({0,0,0},{0,0,0})>.8F&&FluffyCueGain({0,0,0},{0,0,10})<FluffyCueGain({0,0,0},{0,0,2})&&
        FluffyCueGain({0,0,0},{0,0,kFluffyCueRangeMeters+1})==0,"fluffy cue attenuation");
    Check(scene.level.timings.attack_rear==1.F&&scene.level.timings.fall==1.F,"timings from owned clip lengths");
    MapEventGraph graph;Check(graph.Load(census),"graph");
    Check(graph.Dispatch("bossencountertrigger"),"dispatch encounter");
    bool started=false;
    for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::actor_trigger)started=FluffySceneActorTrigger(scene,e.actor_reference)||started;
    Check(started&&scene.level.encounter,"event-less encounter reaches the scene runtime");

    // Walking into BP1 pushes the player back out.
    const auto inside=FluffyLocalFromUnreal({915,2114,100},start,yaw);
    { // the fence also joins the walking collision until the win.
        std::vector<CollisionTriangle> fence;
        Check(AppendFluffyBlockers(scene,fence)==scene.level.level.blockers.size()&&fence.size()==12*scene.level.level.blockers.size(),"BlockPlayers become collision boxes");
        bool contains=false;
        for(std::size_t i=0;i+12<=fence.size();i+=12){
            std::array<float,3> lo=fence[i].minimum,hi=fence[i].maximum;
            for(std::size_t j=i;j<i+12;++j)for(unsigned a=0;a<3;++a){lo[a]=std::min(lo[a],fence[j].minimum[a]);hi[a]=std::max(hi[a],fence[j].maximum[a]);}
            contains=contains||(inside[0]>=lo[0]&&inside[0]<=hi[0]&&inside[1]>=lo[1]&&inside[1]<=hi[1]&&inside[2]>=lo[2]&&inside[2]<=hi[2]);
        }
        Check(contains,"BP1 collision box covers the fenced point");
    }
    auto step=AdvanceFluffyScene(scene,actors,graph,.05F,inside,false,false,false,true);
    Check(step.frame.sound_sources.size()==step.frame.sounds.size(),"every fluffy cue carries a source");
    const auto pushed=FluffyUnrealFromLocal(step.player,start,yaw);
    Check(pushed[0]>912.8F+20&&step.frame.flute==flute::Change::Equipped&&step.frame.wand_hidden,"BlockPlayer push-out and flute swap");
    Check(actors[0].active_clip=="fullatttackmid"||actors[0].active_clip=="bodybreath","fluffy draw follows the body clip");
    // Between attacks the looping body clip must keep advancing.
    scene.level.boss.body=fluffy::BodyPhase::Awake;scene.level.boss.attacker=-1;scene.level.boss.attack_timer=1000;
    step=AdvanceFluffyScene(scene,actors,graph,.05F,step.player,false,false,false,true);
    const float breath0=actors[0].animation_time;
    step=AdvanceFluffyScene(scene,actors,graph,.05F,step.player,false,false,false,true);
    Check(actors[0].active_clip=="bodybreath"&&actors[0].animation_loop&&actors[0].animation_time>breath0+.04F,"awake bodybreath advances across frames");

    // Force a win and make sure FluffySleep reaches the exit cutscene through the graph.
    for(auto& h:scene.level.boss.heads){h.phase=fluffy::HeadPhase::Sleeping;h.timer=0;}
    scene.level.boss.body=fluffy::BodyPhase::Awake;scene.level.boss.attacker=-1;
    bool exit_started=false;
    for(unsigned i=0;i<20&&!exit_started;++i){
        step=AdvanceFluffyScene(scene,actors,graph,.25F,step.player,false,false,false,false);
        for(const auto& e:graph.DrainEffects())exit_started=exit_started||(e.kind==MapEventKind::cutscene_start&&e.actor_reference==51);
    }
    Check(exit_started&&actors[0].collision_disabled&&scene.level.level.blockers[0].destroyed,"win opens the fence and starts CutScene3");
    {std::vector<CollisionTriangle> fence;Check(AppendFluffyBlockers(scene,fence)==0&&fence.empty(),"destroyed BlockPlayers leave the collision");}
    {auto copy=scene;Check(fluffy_level::Restore(copy.level,fluffy_level::Serialize(scene.level))&&
        fluffy_level::Serialize(copy.level)==fluffy_level::Serialize(scene.level),"won fight checkpoint round trip");}
    Check(actors[0].active_clip=="fullfall"||actors[0].active_clip=="fullonground","fall clip shown");
    { // both CHALLENGE_WORLD writers (authored SaveCheckpoint and the initial
      // snapshot) must append the same optional fields in the same order as the reader expects.
        const auto dir=std::filesystem::path(__FILE__).parent_path()/".."/".."/".."/"android"/"app"/"src"/"main"/"cpp";
        const auto read=[](const std::filesystem::path& path){std::ifstream in(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(in),{});};
        const auto scene_source=read(dir/"quest_scene.cpp"),runtime_source=read(dir/"quest_challenge_runtime.inl");
        const auto region=[](const std::string& text,const std::string& from,const std::string& to){
            const auto a=text.find(from);if(a==std::string::npos)return std::string{};
            const auto b=text.find(to,a);return b==std::string::npos?std::string{}:text.substr(a,b-a);};
        const auto authored=region(scene_source,"physical<<\"CHALLENGE_WORLD \"","saved.world_state=physical.str();");
        const auto snapshot=region(runtime_source,"std::string InitialChallengeWorldSnapshot","return physical.str();");
        const auto fields=[](const std::string& text){std::vector<std::pair<std::size_t,std::string>> order;
            for(const auto* token:{"SaveReturnBattle(","SaveReturnDuel(","SaveGrounds(","fluffy_level::Serialize("}){
                const auto at=text.find(token);if(at!=std::string::npos)order.emplace_back(at,token);}
            std::ranges::sort(order);std::string out;for(const auto& [at,token]:order)out+=token+" ";
            return out;};
        Check(!authored.empty()&&!snapshot.empty(),"CHALLENGE_WORLD writers found");
        Check(authored.find("fluffy_level::Serialize(state.fluffy.level)")!=std::string::npos,"authored checkpoint writes the fluffy field");
        Check(fields(authored)==fields(snapshot),"CHALLENGE_WORLD writers append the same fields");
    }
    if(argc==2){if(std::filesystem::exists(std::filesystem::path(argv[1])/"Maps"/"Lev5_fluffy.unr")){Owned(argv[1]);HeadsStandOnTheCook(argv[1]);}else std::cout<<"FLUFFY_SCENE_OWNED=SKIPPED\n";}
    std::cout<<"FLUFFY_SCENE_TESTS=PASS checks="<<checks<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<"FLUFFY_SCENE_TESTS=FAIL "<<e.what()<<'\n';return 1;}}
