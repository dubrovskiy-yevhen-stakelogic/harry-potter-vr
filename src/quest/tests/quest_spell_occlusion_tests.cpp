// The knight lock stand-in for baseHarry.ExtendTarget needs the retail VisibleActors line:
// Harry's Location to the knight's Location must not meet level geometry before the knight (Lev4_Sneak
// Knight0 behind its niche wall, map 22). Synthetic world, no owned data needed.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}
std::string Read(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);std::stringstream s;s<<in.rdbuf();return s.str();}
// A square wall in the plane z=`z`, 10 m wide and high, as two triangles.
void Wall(std::vector<CollisionTriangle>& out,float z){
    const std::array<float,3> a{-5,-5,z},b{5,-5,z},c{5,5,z},d{-5,5,z};
    CollisionTriangle t;t.vertices={a,b,c};out.push_back(t);t.vertices={a,c,d};out.push_back(t);
}

void Portable(){
    // Ray box entry.
    const auto e=SpellRayBoxEntry({0,0,-5},{0,0,1},{-1,-1,-1},{1,1,1},24);
    Check(e&&std::abs(*e-4)<1e-4F,"entry distance into the box");
    Check(!SpellRayBoxEntry({0,0,-5},{0,0,1},{-1,-1,-1},{1,1,1},3.9F),"a box beyond the limit is not entered");
    Check(!SpellRayBoxEntry({3,0,-5},{0,0,1},{-1,-1,-1},{1,1,1},24),"a ray beside the box misses it");
    Check(!SpellRayBoxEntry({0,0,5},{0,0,1},{-1,-1,-1},{1,1,1},24),"a box behind the origin is not entered");
    const auto inside=SpellRayBoxEntry({0,0,0},{0,0,1},{-1,-1,-1},{1,1,1},24);
    Check(inside&&*inside==0,"an origin inside the box enters at 0");

    // Knight: collision cylinder (Location +- radius / height) and a wider drawn box.
    SpellAbsorber knight;knight.reference=2973;
    knight.minimum={-.3F,.4F,-.3F};knight.maximum={.3F,1.6F,.3F};        // centre (0,1,0)
    knight.draw_minimum={-.5F,0,-.4F};knight.draw_maximum={.5F,2.6F,.4F};
    std::vector<CollisionTriangle> world;

    Check(SpellAbsorberVisible(knight,{0,1,-4},world),"open floor: the knight is visible");
    Wall(world,-1);
    Check(!SpellAbsorberVisible(knight,{0,1,-4},world),"a wall between Harry and the knight hides it (VisibleActors)");
    Check(SpellAbsorberVisible(knight,{0,1,4},world),"from the room side the wall behind the knight does not hide it");
    Check(!SpellAbsorberVisible(knight,{0,-2,-4},world),"from below and behind the wall the knight stays hidden");

    // Lev4_Sneak Knight0: the niche wall touches the collision cylinder (z=-0.3); the cylinder and wall faces tie.
    world.clear();Wall(world,-.3F);
    Check(!SpellAbsorberVisible(knight,{0,1,-4},world),"a wall touching the cylinder hides the knight from behind");
    Check(!SpellAbsorberVisible(knight,{0,-4,-3},world),"and from below behind it");
    Check(SpellAbsorberVisible(knight,{0,1,4},world),"but not from the front");
    Check(SpellAbsorberVisible(knight,{2,1,1},world),"nor from the side in the room");
    world.clear();Wall(world,-.4F);Wall(world,-.7F);
    Check(!SpellAbsorberVisible(knight,{0,1,-4},world),"a thick wall flush with the drawn box hides the knight from behind");
    Check(SpellAbsorberVisible(knight,{0,1,4},world),"and does not hide it from the front");

    // The knight's own mesh in the collision set lies inside its drawn box and never hides it.
    world.clear();
    {CollisionTriangle t;t.vertices={std::array<float,3>{-.35F,.2F,.35F},std::array<float,3>{.35F,.2F,.35F},std::array<float,3>{0,2,.35F}};world.push_back(t);}
    Check(SpellAbsorberVisible(knight,{0,1,4},world),"the knight's own surface does not hide the knight");
    Wall(world,2);
    Check(!SpellAbsorberVisible(knight,{0,1,4},world),"a wall in the room in front of the knight still hides it");
    // Harry at the knight's centre.
    Check(SpellAbsorberVisible(knight,{0,1,.01F},world),"Harry touching the knight's centre always sees it");
    // A wall off to the side of the line (outside the segment's bounds) never hides the knight.
    world.clear();
    {CollisionTriangle t;t.vertices={std::array<float,3>{3,-5,-2},std::array<float,3>{3,5,-2},std::array<float,3>{3,5,2}};world.push_back(t);}
    Check(SpellAbsorberVisible(knight,{0,1,-4},world),"a wall beside the line does not hide the knight");

    // Retail VisibleActors checks the level BSP only: the static collision before collision_base. Mover and prop
    // triangles appended after it do not hide a knight.
    world.clear();Wall(world,-8);Wall(world,-1);
    const auto level=SpellLevelTriangles(world,2);
    Check(level.size()==2&&level.data()==world.data(),"level triangles end at collision_base");
    Check(SpellAbsorberVisible(knight,{0,1,-4},level),"a mover/prop wall after collision_base does not hide the knight");
    Check(!SpellAbsorberVisible(knight,{0,1,-4},world),"the same wall as level geometry hides it");
    Check(SpellLevelTriangles(world,0).size()==4&&SpellLevelTriangles(world,9).size()==4,"an unset or stale base keeps every triangle");
}

hpvr::wand::Hp1ClassDefaultProperty BoolP(std::string n,bool v){
    hpvr::wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.boolean_value=v;p.boolean_value_serialized=true;return p;
}
hpvr::wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls){
    hpvr::wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);return a;
}
bool Near(float a,float b){return std::abs(a-b)<1e-4F;}

// Tentacula heads: the aim stops at the retail TraceActors cylinder (bBlockActors || bProjTarget), not the drawn box.
void AimCylinders(){
    Check(UsesRetailAimCylinder("hog2.venomoustent2")&&!UsesRetailAimCylinder("hog2.venomoustent1")&&
        !UsesRetailAimCylinder("hprops.knight"),"only tentacula heads take the retail aim cylinder");
    hpvr::wand::Hp1ActorVisualCensus census;
    auto head=Actor(40,"Hog2.VenomousTent2");head.serialized_properties.push_back(BoolP("bBlockActors",true));
    head.collision_radius=16;head.collision_radius_serialized=true;                    // Lev2_Fire2 instance: R 16, H from the class
    head.location_unreal.x=-100;head.location_unreal.y=50;head.location_unreal.z=10;
    census.actors.push_back(head);
    census.actors.push_back(Actor(30,"Hog2.VenomousTent2"));                           // class defaults only: no blocker
    census.actors.push_back(Actor(20,"Hog2.VenomousTent1"));                           // roots keep their target box
    hpvr_hp1_player_start_report start{};
    unsigned reads=0;
    const auto class_default=[&](const std::string&,std::string_view property)->RetailClassValue{++reads;
        if(property=="collisionradius"||property=="collisionheight")return {std::nullopt,5.0F};
        return {false,std::nullopt};};                                                 // VenomousTent2 / baseChar: R 5, H 5, both flags False
    const auto c=RetailAimCylinders(census,start,0,class_default);
    Check(c.size()==2&&c[0].reference==30&&c[1].reference==40,"one cylinder per head, sorted");
    Check(!c[0].blocks,"a head that is neither bBlockActors nor bProjTarget does not stop the aim (retail TraceActors)");
    Check(c[1].blocks,"a bBlockActors head stops the aim");
    // Location package (y,z,-x) = (1.0, 0.2, 2.0) m; R 16 uu = 0.32 m, H 5 uu = 0.1 m.
    Check(Near(c[1].minimum[0],.68F)&&Near(c[1].maximum[0],1.32F)&&Near(c[1].minimum[1],.1F)&&Near(c[1].maximum[1],.3F)&&
        Near(c[1].minimum[2],1.68F)&&Near(c[1].maximum[2],2.32F),"the cylinder is CollisionRadius x CollisionHeight around the Location");
    Check(FindRetailAimCylinder(c,40)==&c[1]&&FindRetailAimCylinder(c,30)==&c[0]&&!FindRetailAimCylinder(c,20),"lookup by reference");
}

void OwnedFire2(const std::filesystem::path& root){
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/"Maps"/"Lev2_Fire2.unr");
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"Lev2_Fire2 census");
    hpvr_hp1_player_start_report start{};
    const auto c=RetailAimCylinders(census,start,0,[&](const std::string& cls,std::string_view property){
        return RetailClassDefault(root,cls,property);});
    Check(c.size()==5,"Lev2_Fire2 places 5 VenomousTent2 heads");
    for(const auto& h:c){
        const float r=(h.maximum[0]-h.minimum[0])*.5F,half=(h.maximum[1]-h.minimum[1])*.5F;
        std::cout<<"Lev2_Fire2 head "<<h.reference<<" blocks="<<h.blocks<<" r="<<r<<" h="<<half<<"\n";
        Check(h.blocks&&Near(r,.32F)&&Near(half,.1F),"Lev2_Fire2 heads: instance bBlockActors True, CollisionRadius 16, class CollisionHeight 5");
    }
    const auto front=hpvr::wand::inspect_hp1_actor_visuals(root/"Maps"/"Lev2_HogFront.unr");
    Check(front.status==hpvr::wand::Hp1ProfileStatus::ok,"Lev2_HogFront census");
    const auto g=RetailAimCylinders(front,start,0,[&](const std::string& cls,std::string_view property){
        return RetailClassDefault(root,cls,property);});
    std::size_t blocking=0;for(const auto& h:g)blocking+=h.blocks?1:0;
    std::cout<<"Lev2_HogFront heads="<<g.size()<<" blocking="<<blocking<<"\n";
    Check(!g.empty(),"Lev2_HogFront has tentacula heads");
}

void Wiring(){
    const std::filesystem::path dir=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
    const auto scene=Read(dir/"quest_scene.cpp");
    const auto find=scene.find("std::int32_t QuestScene::FindChallengeSpellTarget(");
    const auto end=scene.find("*distance=nearest;return target;",find);
    const auto vis=scene.find("const auto visible=[&](const SpellAbsorber& k){return SpellAbsorberVisible(k,state.player_capsule_valid?state.player_capsule:origin,\n"
        "        SpellLevelTriangles(state.collision_triangles,state.challenge.collision_base));};",find);
    const auto seen=scene.find("return e&&(*e<nearest-.05F||visible(k));};",find);
    const auto first=scene.find("if(!SpellAbsorberYieldsToTrigger(k,state.challenge.spatial,live_spell)&&seen(k,k.minimum,k.maximum))test(k.reference,k.minimum,k.maximum);",find);
    const auto late=scene.find("!SpellAbsorberOwnsTarget(k,state.challenge.spatial,target)&&seen(k,k.minimum,k.maximum))test(k.reference,k.minimum,k.maximum);",find);
    const auto lock=scene.find("if(target==0)for(const auto& k:absorbers)if(SpellRayBoxEntry(origin,direction,",find);
    const auto visible=scene.find("k.draw_minimum,k.draw_maximum,nearest+.025F)&&visible(k))\n        test(k.reference,k.draw_minimum,k.draw_maximum);",find);
    Check(find!=std::string::npos&&vis!=std::string::npos&&seen!=std::string::npos&&first!=std::string::npos&&late!=std::string::npos&&
        vis<seen&&seen<first&&first<late&&late<end,"a knight cylinder level with the world hit is locked only when Harry can see the knight");
    Check(vis!=std::string::npos,"VisibleActors starts at Harry's live capsule (else the aim origin) and checks the level geometry only");
    Check(lock!=std::string::npos&&visible!=std::string::npos&&lock<visible&&visible<end,
        "the drawn-box lock runs only for a knight on the aim ray that Harry can see");
    Check(scene.find("#include \"quest_spell_occlusion.inl\"")!=std::string::npos,"the occlusion helpers are compiled in");
    const auto cast=scene.find("void QuestScene::UpdateBasicCast(");
    const auto hook=scene.find("if(const auto* c=FindRetailAimCylinder(state.retail_aim_cylinders,actor.actor_reference)){",cast);
    const auto use=scene.find("if(!c->blocks)continue;low=AddVector(c->minimum,actor.cutscene_offset);high=AddVector(c->maximum,actor.cutscene_offset);}",hook);
    const auto pick=scene.find("const auto target=FindChallengeSpellTarget(tip,direction,&target_distance,&state.aim_minimum,&state.aim_maximum,\n            HPVR_PERF_SWITCH(\"cpu1\",1)?world_hit:std::nullopt);",cast);
    Check(cast!=std::string::npos&&hook!=std::string::npos&&use!=std::string::npos&&pick!=std::string::npos&&hook<use&&use<pick,
        "the aim's character blockers use the retail cylinder of a tentacula head");
    Check(scene.find("state.retail_aim_cylinders=RetailAimCylinders(quest_census,player_start,player_start_yaw,")!=std::string::npos,
        "the cylinders are read from the census at load");
}
}  // namespace

int main(int argc,char** argv){
    try{
        Portable();AimCylinders();Wiring();
        std::filesystem::path root;
        if(argc>1&&argv[1][0])root=argv[1];
        else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT"))root=env;
        if(!root.empty())OwnedFire2(root);
        std::cout<<"hpvr_quest_spell_occlusion_tests: "<<checks<<" checks passed"<<(root.empty()?" (portable)":" (owned)")<<"\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAILED: "<<e.what()<<" after "<<checks<<" checks\n";return 1;
    }
}
