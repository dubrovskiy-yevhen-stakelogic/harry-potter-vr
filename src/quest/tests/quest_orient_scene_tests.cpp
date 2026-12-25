// The authored transform end to end, inside the real scene TU: saved cast yaws, creature heights,
// cutscene grounding, and (with an owned install, argv[1]) the props and rewards LoadChallengeProps and
// LoadOwnedBeans bake at several start yaws, checked against UE1's own transform.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& message){++checks;if(!value)throw std::runtime_error(message);}
using V=std::array<double,3>;
constexpr double kRadians=3.14159265358979323846/32768;
bool Near(const std::array<float,3>& a,const std::array<float,3>& b,float tolerance=.002F){
    return std::abs(a[0]-b[0])<tolerance&&std::abs(a[1]-b[1])<tolerance&&std::abs(a[2]-b[2])<tolerance;}

// Reference: UE1 GMath.UnitCoords / FRotator for a level actor, then the scene axes (y, z, -x) turned by the start yaw.
// Nothing here uses quest_authored_pose.h.
struct Reference{
    hpvr_hp1_player_start_report start{};double yaw=0;
    std::array<float,3> Scene(const V& world)const{
        const double x=world[1]*.02-start.position_m[0],y=world[2]*.02-start.position_m[1],z=-world[0]*.02-start.position_m[2];
        const double c=std::cos(yaw),s=std::sin(yaw);
        return {float(c*x+s*z),float(y),float(-s*x+c*z)};}
    static V Turn(const V& v,double units){const double c=std::cos(units*kRadians),s=std::sin(units*kRadians);return {c*v[0]-s*v[1],s*v[0]+c*v[1],v[2]};}
    // A point of the actor's own space (Unreal units, X forward, Y right, Z up).
    std::array<float,3> Of(const wand::Hp1ActorVisual& actor,const V& local,double extra_units=0)const{
        const auto turned=Turn(local,actor.rotation_units[1]+extra_units);
        return Scene({actor.location_unreal.x+turned[0],actor.location_unreal.y+turned[1],actor.location_unreal.z+turned[2]});}
};

void SavedCastYaw(){
    for(const float start:{-2.9F,0.4F,1.7F})for(const float units:{-32576.0F,3000.0F,16704.0F}){
        CharacterDraw actor;actor.base_yaw=authored_pose::MeshYaw(start,units);
        const float old_rest=start+units*float(kRadians);  // what an old map 0 save holds
        RestoreSavedYaw(actor,old_rest,start);
        Check(std::abs(std::remainder(actor.yaw-actor.base_yaw,kTau))<1e-4F&&actor.desired_yaw==actor.yaw,"an old save faces the authored way");
        RestoreSavedYaw(actor,actor.base_yaw+.7F,start);
        Check(std::abs(actor.yaw-actor.base_yaw-.7F)<1e-5F,"a cast member that had turned keeps the saved yaw");
    }
}
void CreatureHeights(){
    CreatureFrame frame;frame.placed_z.emplace(7,100.0F);
    std::vector<CharacterDraw> draws(1);draws[0].actor_reference=7;draws[0].class_name="Hub2.SpikyBush";
    draws[0].base_origin={0,.8F,0};  // the floor under it, or its Location: the pose only adds its own movement
    creature_sys::Pose pose;pose.actor=7;pose.position={0,0,100};pose.visible=true;
    (void)ApplyCreaturePoses(frame,{pose},draws);
    Check(std::abs(draws[0].cutscene_offset[1])<1e-6F,"a creature at rest stays at its cooked height");
    pose.position[2]=150;(void)ApplyCreaturePoses(frame,{pose},draws);
    Check(std::abs(draws[0].cutscene_offset[1]-1)<1e-5F,"a creature that climbs 50 units rises 1 m");
}
void CutsceneGround(){
    CollisionTriangle floor;floor.vertices={{{-9,0,-9},{9,0,9},{9,0,-9}}};floor.minimum={-9,0,-9};floor.maximum={9,0,9};floor.normal={0,1,0};
    auto other=floor;other.vertices={{{-9,0,-9},{-9,0,9},{9,0,9}}};
    IntroCutscene scene;std::vector<CharacterDraw> cast;
    for(const auto& [reference,name,flying]:std::vector<std::tuple<std::int32_t,const char*,bool>>{{1,"HarryPotter.NHNick",true},
            {2,"Hog2.Doxie1",false},{3,"Tut3.tut3Peeves",true},{4,"Tut1.Tut1Ron",false}}){
        CutsceneTrack track;track.actor_reference=reference;track.position={0,1,0};scene.tracks.push_back(track);
        CharacterDraw draw;draw.actor_reference=reference;draw.class_name=name;draw.flying=flying;cast.push_back(draw);
    }
    GroundCutsceneCast(scene,cast,{floor,other});
    Check(std::abs(scene.tracks[0].position[1])<1e-4F,"Nick walks: his marks go to the floor");
    Check(scene.tracks[1].position[1]==1&&scene.tracks[2].position[1]==1,"fliers keep their marks");
    Check(std::abs(scene.tracks[3].position[1])<1e-4F,"Ron stands on the floor");
}

std::map<unsigned,V> StartPoints(const std::filesystem::path& package,const wand::Hp1PackageLinkTable& table,const wand::Hp1ActorVisual& actor,const char* key){
    std::map<unsigned,V> out;
    const auto leaf=AsciiFold(actor.qualified_class_name).substr(7);
    const auto cls=std::ranges::find_if(table.exports,[&](const auto& e){
        return e.qualified_class_name=="Core.Class"&&!e.object_path.empty()&&AsciiFold(e.object_path.back())==leaf;});
    Check(cls!=table.exports.end(),"class export");
    auto properties=wand::inspect_hp1_class_visual_defaults(package,cls->reference).serialized_properties;
    properties.insert(properties.end(),actor.serialized_properties.begin(),actor.serialized_properties.end());
    for(const auto& p:properties)if(AsciiFold(p.name)==key&&p.value.size()==12){
        float v[3];std::memcpy(v,p.value.data(),12);out[unsigned(std::max<std::int64_t>(0,p.array_index))]={v[0],v[1],v[2]};}
    return out;
}
// Lev_Tut1b places 7 cauldrons and 5 vases at 11 different yaws.
void BakedPropsAndRewards(const std::filesystem::path& root){
    const auto map=root/"Maps/Lev_Tut1b.unr";const auto package=root/"System/HProps.u";
    const auto census=wand::inspect_hp1_actor_visuals(map);Check(census.status==wand::Hp1ProfileStatus::ok,"map 1 census");
    const auto table=wand::inspect_hp1_package_link_table(package);
    std::map<std::pair<std::int32_t,std::string>,std::map<unsigned,V>> points_of;  // per cauldron and property
    const auto vectors=[&](const wand::Hp1ActorVisual& actor,const char* key)->const std::map<unsigned,V>&{
        const auto [at,added]=points_of.try_emplace({actor.actor_reference,key});
        if(added)at->second=StartPoints(package,table,actor,key);
        return at->second;};
    std::map<std::int32_t,wand::Hp1SkeletalMeshCensus> frames;
    std::map<std::string,LoadedStaticMesh> meshes;
    const auto mesh_of=[&](std::int32_t reference)->const LoadedStaticMesh&{
        auto& mesh=meshes[std::to_string(reference)];
        if(mesh.vertices.empty())Check(LoadStaticMesh(package.string(),reference,0,&mesh),"mesh "+std::to_string(reference));
        return mesh;};
    unsigned vases=0,cauldrons=0,beans_checked=0;std::set<std::int32_t> yaws;
    for(const float start_yaw:{-2.9F,1.7F}){
        Reference reference;reference.yaw=start_yaw;reference.start.position_m[0]=2;reference.start.position_m[1]=-3;reference.start.position_m[2]=5;
        std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;std::vector<CollisionTriangle> collision;
        std::vector<ChallengeProp> props;std::vector<FlameEmitter> flames;std::vector<GlowEmitter> glows;
        Check(LoadChallengeProps(root,map,reference.start,start_yaw,{},vertices,pixels,layers,collision,props,flames,glows),"props load");
        std::vector<GpuVertex> bean_vertices;std::vector<std::uint8_t> bean_pixels;std::uint32_t bean_layers=0;std::vector<BeanDraw> beans;
        Check(LoadOwnedBeans(root,map,reference.start,start_yaw,bean_vertices,bean_pixels,bean_layers,beans),"beans load");
        for(const auto& prop:props){
            if(!prop.breakable&&!prop.cauldron)continue;
            const auto& actor=*std::ranges::find(census.actors,prop.reference,&wand::Hp1ActorVisual::actor_reference);
            yaws.insert(actor.rotation_units[1]);
            // Retail draws mesh point p at (p.x, -p.y, p.z); the loader stores (p.y, p.z, p.x) in metres.
            const auto matches=[&](std::uint32_t first,std::int32_t mesh_reference,double extra){
                const auto& mesh=mesh_of(mesh_reference);
                auto& census_of=frames[mesh_reference];
                if(census_of.status!=wand::Hp1ProfileStatus::ok)census_of=wand::inspect_hp1_skeletal_mesh_census(package,mesh_reference);
                const auto& o=census_of.mesh_origin;const auto& k=census_of.mesh_scale;
                for(std::size_t i=0;i<mesh.vertices.size();++i){
                    const auto* p=mesh.vertices[i].position_m;const double d=actor.draw_scale;
                    const V local{(p[2]*50-o.x)*k.x*d,-(p[0]*50-o.y)*k.y*d,(p[1]*50-o.z)*k.z*d};
                    const auto& v=vertices[first+i].position;
                    if(!Near({v[0],v[1],v[2]},reference.Of(actor,local,extra)))return false;
                }
                return true;};
            if(prop.breakable){
                const std::int32_t broken=prop.name=="hprops.flipendovasebronze"?985:prop.name=="hprops.flipendovasegreen"?1007:1010;
                Check(prop.broken_count==mesh_of(broken).vertices.size()&&matches(prop.broken_first,broken,32000),"the broken vase stands on Location, turned by 32000");
                Check(!matches(prop.broken_first,broken,0),"the broken vase check is sensitive to its yaw");++vases;
            }else ++cauldrons;
            const auto points=prop.cauldron?vectors(actor,"objectstartpoint"):std::map<unsigned,V>{};
            const auto velocities=prop.cauldron?vectors(actor,"objectstartvelocity"):std::map<unsigned,V>{};
            for(const auto& bean:beans)if(bean.source_actor==prop.reference){
                const auto index=unsigned(bean.actor_reference-0x20000000-prop.reference*16);
                V point{20,0,0},velocity{80,0,0};double extra=0;  // FlipendoVase.generateobject: 20 units ahead, 80 units/s
                if(prop.cauldron){extra=5000;point=points.contains(index)?points.at(index):V{0,0,0};if(velocities.contains(index))velocity=velocities.at(index);}
                Check(Near(bean.emission,reference.Of(actor,point,extra)),prop.name+" emission point");
                const auto flown=reference.Of(actor,{point[0]+velocity[0]*.7,point[1]+velocity[1]*.7,point[2]+velocity[2]*.7},extra);
                Check(Near(bean.position,flown),prop.name+" launch direction");++beans_checked;
            }
        }
    }
    Check(vases==10&&cauldrons==14&&beans_checked>=24&&yaws.size()>=10,"map 1 coverage: vases "+std::to_string(vases)+" cauldrons "+
        std::to_string(cauldrons)+" beans "+std::to_string(beans_checked)+" yaws "+std::to_string(yaws.size()));
}
// HeightOf reads the placed actors' own values.
void PlacedPawns(const std::filesystem::path& root){
    const auto drop=[&](const char* map,const char* object)->std::optional<float>{
        const auto census=wand::inspect_hp1_actor_visuals(root/"Maps"/map);
        const auto actor=std::ranges::find_if(census.actors,[&](const auto& a){return AsciiFold(a.object_name)==object;});
        Check(actor!=census.actors.end(),std::string(map)+" "+object);
        const auto height=authored_pose::HeightOf(AsciiFold(actor->qualified_class_name),PlacedPawnOf(census,actor->actor_reference));
        return !height?std::nullopt:std::optional(height->aligned?height->drop_units:0.0F);};
    Check(drop("Lev2_Quid1.unr","quidgoal0")==302.5F&&drop("Lev2_Quid1.unr","quidgoal6")==0.0F,"flying and planted hoops");
    Check(drop("Lev5_Snare.unr","devilssnarenew3")==32.5F&&drop("Lev5_Snare.unr","sausagerollkidonastick0")==102.5F,"Devil's Snare room");
    Check(!drop("Lev2_Inc_A.unr","spikybush0")&&drop("Lev2_Inc_A.unr","spikybush9")==0.0F&&drop("Lev2_Inc_A.unr","doxie0")==24.5F,"map 6 bushes and doxie");
}
}
int main(int argc,char** argv){try{
    SavedCastYaw();CreatureHeights();CutsceneGround();
    if(argc>1){BakedPropsAndRewards(argv[1]);PlacedPawns(argv[1]);}
    std::cout<<"ORIENT_SCENE_TESTS=PASS checks="<<checks<<" owned="<<(argc>1?"YES":"NO")<<'\n';return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
