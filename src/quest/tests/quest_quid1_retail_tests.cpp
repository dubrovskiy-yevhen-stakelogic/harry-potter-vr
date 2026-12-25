// Lev2_Quid1 (map 13) against retail: scene glue checks. Portable: the shared Ring particle
// builder used by the Lev_Tut2 lesson hoops and the snitch's BroomHoopTrail (map-2 output pinned
// to a golden), the authored-ambient fallback rule, cook revisions. Owned (argv[1] = game root,
// read only): the Quidditch balls (Snitch, two Bludgers, Quaffle) resolve their Hub2
// class-default meshes and load, the BroomHoop trail visuals load, and an owned match's hoop
// trail builds ring particles around the laid hoops.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_ambient_audio_plan.h"
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

BroomVisuals SyntheticVisuals(){
    BroomVisuals v;v.valid=true;v.trail_play_scale=1;
    for(auto& s:v.styles){s.lifetime={1,0};s.width={10,0};s.length={10,0};s.speed={0,0};s.end_scale={1,0};
        s.color_start={1,1,1};s.color_end={1,1,1};s.rate=40;}
    for(int i=0;i<16;++i){const float a=float(i)*kTau/16;
        v.target_points.push_back({0,60*std::cos(a),60*std::sin(a)});v.standby_points.push_back({0,40*std::cos(a),40*std::sin(a)});}
    return v;
}

void TestRingBuilder(){
    const auto visuals=SyntheticVisuals();
    const std::array<float,16> view{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    std::vector<ParticleGpuVertex> out(kBroomHoopVertexCapacity);
    quidditch::HoopTrailDraw live{{1,2,3},{0,0,-1},2,true,1,0},fading{{-5,2,3},{1,0,0},1,false,.5F,1};
    const auto both=BuildQuidditchHoopVertices({live,fading},visuals,1.25F,view,out.data(),out.size());
    Check(both>0&&both%6==0&&both<=kBroomHoopVertexCapacity,"trail hoops build particle quads");
    bool near_live=false,near_fading=false;float fading_alpha=0,live_alpha=0;
    for(std::size_t i=0;i<both;++i){
        const auto& p=out[i].position;
        const float dl=std::hypot(p[0]-1,p[1]-2,p[2]-3),df=std::hypot(p[0]+5,p[1]-2,p[2]-3);
        if(dl<1.5F){near_live=true;live_alpha=std::max(live_alpha,out[i].color[3]);}
        if(df<1.5F){near_fading=true;fading_alpha=std::max(fading_alpha,out[i].color[3]);}
    }
    Check(near_live&&near_fading,"particles sit on each hoop (PlayScale 1 ring of the BroomHoop mesh)");
    Check(fading_alpha>0&&fading_alpha<=.5F+1e-4F,"a HoopDisappearing hoop is scaled by its fade");
    const auto none=BuildQuidditchHoopVertices({},visuals,1,view,out.data(),out.size());
    auto bad=live;bad.stage=6;
    Check(none==0&&BuildQuidditchHoopVertices({bad},visuals,1,view,out.data(),out.size())==0,"no hoops or a bad stage build nothing");
}

// Map 2 (Lev_Tut2): a fixed lesson runtime (4 hoops, stages 1/2/3/5, mixed PlayScale, odd
// normals, a rotated head) must always build the same hoop vertices. The golden prints below are
// checked with a float-reorder tolerance.
BroomVisuals GoldenVisuals(){
    BroomVisuals v;v.valid=true;v.trail_play_scale=1;
    for(std::size_t i=0;i<v.styles.size();++i){auto& s=v.styles[i];const float k=float(i);
        s.lifetime={.6F+.1F*k,.3F};s.width={8+k,2};s.length={12-k,3};s.speed={1+k,.5F};s.end_scale={.4F+.1F*k,0};
        s.color_start={1,.8F-.1F*k,.2F*k};s.color_end={.3F,.2F,1-.1F*k};s.rate=30+12*k;}
    for(int i=0;i<24;++i){const float a=float(i)*kTau/24;
        v.target_points.push_back({3*std::sin(a),60*std::cos(a),60*std::sin(a)});v.standby_points.push_back({0,40*std::cos(a),40*std::sin(a)});}
    return v;
}
BroomRuntime GoldenLesson(std::size_t next){
    BroomRuntime r;r.active=true;r.path=0;r.stage=0;
    const std::array<std::array<float,3>,4> centers{{{0,1,-3},{2,1.5F,-6},{-1,2,-9},{0,1,-12}}};
    const std::array<std::array<float,3>,4> normals{{{0,0,1},{.3F,0,1},{0,.2F,1},{1,0,0}}};
    const std::array<unsigned,4> stages{1,2,3,5};const std::array<float,4> scales{1,.8F,1.2F,1};
    for(std::size_t i=0;i<4;++i){
        broom::Hoop h;h.id=std::int32_t(11+i);h.center=centers[i];h.normal=normals[i];h.radius=1;r.routes[0][0].push_back(h);
        broom::LessonHoop l;l.id=h.id;l.stage=stages[i];l.play_scale=scales[i];r.lesson.hoops.push_back(l);
        r.hoop_indices[h.id]=i;
    }
    r.route.next_index=next;
    return r;
}
struct RingPrint{std::size_t count=0;double position=0,uv=0,color=0;};
RingPrint Print(const ParticleGpuVertex* v,std::size_t n){
    RingPrint p;p.count=n;
    for(std::size_t i=0;i<n;++i){const double w=1+double(i%97)*.01;
        p.position+=w*(v[i].position[0]+2.0*v[i].position[1]+3.0*v[i].position[2]);
        p.uv+=w*(v[i].texture_uv[0]+2.0*v[i].texture_uv[1]);
        p.color+=w*(v[i].color[0]+v[i].color[1]+v[i].color[2]+4.0*v[i].color[3]);}
    return p;
}
bool Same(double a,double b){return std::abs(a-b)<=1e-3+1e-5*std::abs(b);}
void TestLessonGolden(){
    const auto visuals=GoldenVisuals();
    const float c=std::cos(.5F),s=std::sin(.5F);
    const std::array<float,16> view{c,0,-s,0, 0,1,0,0, s,0,c,0, .2F,-1.4F,.3F,1};
    struct Case{std::size_t next;float elapsed;RingPrint golden;};
    const std::array<Case,3> cases{{
        {0,0.0F,{474,-10508.2125,1044.25,2083.33513}},
        {0,.25F,{474,-10534.8258,1044.25,3188.37354}},
        {1,3.7F,{552,-18306.2067,1210.24,5068.73212}}}};
    std::vector<ParticleGpuVertex> out(kBroomHoopVertexCapacity);
    for(const auto& k:cases){
        const auto n=BuildBroomHoopVertices(GoldenLesson(k.next),visuals,k.elapsed,view,out.data(),out.size());
        const auto p=Print(out.data(),n);
        Check(n>0&&n==k.golden.count&&Same(p.position,k.golden.position)&&Same(p.uv,k.golden.uv)&&Same(p.color,k.golden.color),
            "map-2 lesson hoops build the 87aa949 vertices");
    }
}

void TestRules(){
    // Authored-ambient rows: loop 0 is audible only through its emitters.
    using E=AmbientLoopEmitter;
    Check(InitialAmbientLoopGain(13,{})==0,"map 13 with every crowd emitter dropped (missing PCM): the fallback loop is silent");
    const std::vector<E> crowds{E{1,{0,0,0},10,1},E{1,{5,0,0},10,1}};
    Check(InitialAmbientLoopGain(13,crowds)==1&&AmbientLoopGains<4>(crowds,{0,0,0})[0]==0&&AmbientLoopGains<4>(crowds,{0,0,0})[1]==1,
        "map 13 with crowd emitters: the per-frame gains own the loops and keep loop 0 at 0");
    Check(InitialAmbientLoopGain(3,{E{0,{0,0,0},10,1}})==0,"map 3 keeps its positional primary ambient at 0");
    for(const auto& row:kQuestMaps)Check(InitialAmbientLoopGain(row.id,{})==0,"no row plays the fallback loop without an authored emitter");
    Check(cache::CookRevision(13)==55&&cache::CookRevision(21)==57,"Quidditch rows re-cooked with the balls");
    for(unsigned id=0;id<6;++id)Check(!HasQuidditchMatch(id),"shipped rows have no Quidditch rules");
}

void TestOwned(const std::filesystem::path& root){
    for(const auto& [stem,expected]:std::array<std::pair<const char*,std::size_t>,2>{{{"Maps/Lev2_Quid1.unr",4},{"Maps/Lev3_Quid2.unr",4}}}){
        const auto census=wand::inspect_hp1_actor_visuals(root/stem);
        Check(census.status==wand::Hp1ProfileStatus::ok,"owned Quidditch census");
        std::vector<wand::Hp1CharacterActor> actors;
        Check(AppendQuidditchBallActors(root,census,&actors),"ball class defaults resolve");
        Check(actors.size()==expected,"Snitch, two Bludgers and the Quaffle");
        unsigned snitch=0,bludgers=0,quaffles=0;
        for(const auto& a:actors){
            const auto cls=AsciiFold(a.qualified_class_name),mesh=AsciiFold(a.mesh_object_path);
            if(cls=="hub2.snitch"){++snitch;Check(mesh=="hpmodels.sksnitchmesh","Snitch mesh is HPModels.sksnitchMesh");}
            if(cls=="hub2.bludger"){++bludgers;Check(mesh=="hprops.quidditchbludgermesh","Bludger mesh is HProps.QuidditchBludgerMesh");}
            if(cls=="hub2.quaffle"){++quaffles;Check(mesh=="hprops.quidditchquafflemesh","Quaffle mesh is HProps.QuidditchQuaffleMesh");}
            Check(a.draw_scale>0&&std::isfinite(a.draw_scale),"ball draw scale");
            LoadedCharacterMesh loaded;
            Check(LoadCharacterMesh(a.mesh_package.string(),a.mesh_reference,0,&loaded)||
                LoadCharacterMesh(a.mesh_package.string(),a.mesh_reference,0,&loaded,true),"ball skeletal mesh loads");
            const auto skin=wand::load_hp1_skeletal_skin(a.mesh_package.string(),a.mesh_reference);
            auto anim=wand::load_hp1_animation(a.mesh_package.string(),skin.census.animation_reference);
            Check(skin.status==wand::Hp1ProfileStatus::ok&&anim.status==wand::Hp1ProfileStatus::ok&&!anim.sequences.empty(),"ball animation");
            // The cook's rule: a sequence without tracks (QuidditchQuaffleAnims 'All') keeps the reference pose.
            for(auto& move:anim.moves)if(move.bone_indices.size()<skin.bones.size())move.bone_indices.resize(skin.bones.size(),-1);
            const auto pose=wand::sample_hp1_skeletal_animation(skin,anim,0,0);
            Check(pose.status==wand::Hp1ProfileStatus::ok&&pose.points.size()==skin.points.size(),"ball idle pose samples");
            if(cls=="hub2.snitch")Check(std::ranges::any_of(anim.sequences,[](const auto& s){return AsciiFold(s.name)=="flap";}),
                "Snitch.PostBeginPlay LoopAnim('Flap') exists");
        }
        Check(snitch==1&&bludgers==2&&quaffles==1,"one of each ball class");
        std::cout<<"OWNED_QUID_BALLS=PASS map="<<stem<<" balls="<<actors.size()<<'\n';
    }
    {   // Crowd audio: 26 positional AMB_crowd_loop1_mono emitters instead of the fire-loop fallback.
        const auto package=root/"Maps/Lev2_Quid1.unr";
        hpvr_hp1_player_start_report start{};
        Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned player start");
        WorldMetadata world;
        Check(LoadWorldMetadata(root,package,start,start.rotation_units[1]*kTau/65536,&world),"owned world metadata");
        std::size_t crowd_emitters=0;bool wide=false,near_only=false;
        for(const auto& e:world.ambient_loop_emitters)if(e.loop!=0){++crowd_emitters;
            wide=wide||std::abs(e.radius-200*25*kMetersPerUnrealUnit)<1e-3F;near_only=near_only||std::abs(e.radius-24*25*kMetersPerUnrealUnit)<1e-3F;}
        Check(world.ambient_loops.size()==1&&crowd_emitters==26,"one crowd loop with 26 emitters");
        Check(near_only&&wide,"crowd radii: class default 24 and the two centre crowds' 200");
        Check(std::ranges::none_of(world.ambient_loop_emitters,[](const auto& e){return e.loop==0;}),"the fallback loop has no emitter (silent)");
        // The load path's MISSING_PCM filter with no crowd PCM in Cache/Audio (AmbientLoopReady false for
        // every extra loop) leaves no emitter; loop 0 must stay silent.
        auto filtered=world.ambient_loop_emitters;
        const auto ready=[](std::size_t){return false;};
        std::erase_if(filtered,[&ready](const AmbientLoopEmitter& e){return e.loop!=0&&!ready(e.loop);});
        Check(filtered.empty()&&InitialAmbientLoopGain(13,filtered)==0,"no crowd PCM: the pitch is silent, never the fire loop");
        Check(AmbientLoopGains<4>(world.ambient_loop_emitters,world.ambient_loop_emitters.front().position)[0]==0,
            "with the crowd PCM the per-frame gains keep the fallback loop silent");
        const auto mpeg=AuthoredAmbientMpegLoops(root,13);
        Check(std::ranges::any_of(mpeg,[](const auto& m){return AsciiFold(m.object_name)=="amb_crowd_loop1_mono";}),
            "installer caches the crowd loop for map 13");
        std::cout<<"OWNED_QUID_CROWDS=PASS emitters="<<crowd_emitters<<" mpeg="<<mpeg.size()<<'\n';
    }
    {   // Shipped authored-ambient rows keep their load-time loop-0 gain when a loop-0 emitter exists.
        for(unsigned id=0;id<6;++id){
            if(!PlaysAuthoredAmbientLoops(id))continue;
            const auto package=root/std::filesystem::path(FindQuestMap(id)->package_path);
            hpvr_hp1_player_start_report start{};
            Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==0,"owned shipped player start");
            WorldMetadata world;
            Check(LoadWorldMetadata(root,package,start,start.rotation_units[1]*kTau/65536,&world),"owned shipped world metadata");
            const auto loop0=std::ranges::count_if(world.ambient_loop_emitters,[](const auto& e){return e.loop==0;});
            // Rows 0-5 keep the old load-time gain 1 whatever the Cache/Audio filter leaves.
            const auto pcm=std::ranges::count_if(world.ambient_loops,[](const auto& l){return l.status==wand::Hp1ProfileStatus::ok;});
            auto none=world.ambient_loop_emitters;std::erase_if(none,[](const auto& e){return e.loop!=0;});
            Check(InitialAmbientLoopGain(id,world.ambient_loop_emitters)==1&&InitialAmbientLoopGain(id,none)==(none.empty()?0:1),
                "shipped authored-ambient rows: the fallback needs an emitter");
            std::cout<<"OWNED_SHIPPED_AMBIENT=PASS map="<<id<<" loop0_emitters="<<loop0<<" emitters="<<world.ambient_loop_emitters.size()
                     <<" extra_loops="<<world.ambient_loops.size()<<" pcm="<<pcm<<" initial_gain=1\n";
        }
    }
    {   // every retail cutscene Talk line and match cue of Lev2_Quid1 is in the map's audio bank.
        FrontAssets assets;
        Check(LoadFrontAssets(root,&assets,13),"owned map-13 frontend assets");
        std::vector<std::string> missing;
        for(const auto* name:{"127LeeJordan1","127LeeJordan2","127LeeJordan3","127LeeJordan4","127LeeJordan8","127LeeJordan9",
            "127LeeJordan10","127LeeJordan14","127LeeJordan15","127Commentary65","harry_503","Storybook_new_5",
            "big_cheerstream","Q_Through_Hoop01","Q_Through_Hoop15","Q_Bludger_Hit1","Q_Bludger_Hit2","Q_Collision1","Q_Harry_Crash",
            "127Commentary84","127Commentary66"})
            if(!GameplayDialogueIndex(assets,name))missing.emplace_back(name);
        for(const auto& m:missing)std::cout<<"OWNED_QUID_AUDIO_MISSING="<<m<<'\n';
        Check(missing.empty(),"Lev2_Quid1 cutscene lines and match cues are cooked");
        std::cout<<"OWNED_QUID_AUDIO=PASS\n";
    }
    std::vector<std::uint8_t> textures;std::uint32_t layers=0;BroomVisuals visuals;
    Check(LoadBroomVisuals(root,256,256,textures,layers,visuals)&&visuals.valid&&layers==1,"BroomHoop Ring visuals load");
    Check(visuals.trail_play_scale==1.0F,"HProps.BroomHoop default PlayScale 1");
    // An owned match lays trail hoops; each builds Ring particles around it.
    const auto census=wand::inspect_hp1_actor_visuals(root/"Maps/Lev2_Quid1.unr");
    const auto meta=quidditch::LoadQuidMetadata(root,census,true);
    Check(meta.valid,"owned Quidditch metadata");
    quidditch::Match match(meta,[](std::string_view){return 1.0F;});
    (void)match.Begin();for(int i=0;i<3;++i)(void)match.OnEvent("gamereferee");
    quidditch::SceneFrame frame;frame.meters_per_uu=kMetersPerUnrealUnit;
    quidditch::MatchInput input;input.delta_seconds=1.0F/72;
    std::size_t drawn=0,frames=0;std::vector<ParticleGpuVertex> out(kBroomHoopVertexCapacity);
    const std::array<float,16> view{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    for(int i=0;i<72*20;++i){
        const auto to=quidditch::Sub(match.snitch().position(),match.harry_position());
        input.head_position=match.harry_position();input.head_forward=quidditch::Normalize(to);input.aim_forward=input.head_forward;
        input.boost=quidditch::Length(to)>900;input.brake=quidditch::Length(to)<300; // trail is hidden within 480 uu
        (void)match.Tick(input);
        const auto hoops=quidditch::CollectHoopTrailDraws(match,frame,meta.hoop_fade_seconds);
        if(hoops.empty())continue;
        ++frames;drawn=std::max(drawn,BuildQuidditchHoopVertices(hoops,visuals,float(i)/72,view,out.data(),out.size()));
    }
    Check(frames>0&&drawn>0,"owned match hoop trail builds ring particles");
    std::cout<<"OWNED_QUID_HOOP_TRAIL=PASS frames="<<frames<<" max_vertices="<<drawn<<" play_scale="<<visuals.trail_play_scale<<'\n';
}
} // namespace

int main(int argc,char** argv){
    try{
        TestRingBuilder();
        TestLessonGolden();
        TestRules();
        if(argc>1)TestOwned(argv[1]);
        std::cout<<"QUID1_RETAIL_TESTS=PASS checks="<<checks<<(argc>1?" owned=YES":" owned=NO")<<'\n';
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"QUID1_RETAIL_TESTS=FAIL "<<e.what()<<'\n';return 1;
    }
}
