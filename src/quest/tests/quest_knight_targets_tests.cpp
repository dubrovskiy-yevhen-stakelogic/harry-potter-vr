// Knights as retail Flipendo targets that absorb the bolt (Knight.TakeSpellEffect returns
// super before its wobble code), the per-instance bProjTarget / eVulnerableToSpell gate, the yield to a
// live spellTrigger inside a reward knight, and the wiring in target search and impact.
// Without arguments: synthetic census and wiring checks. With the owned install (argv[1] or
// HPVR_TEST_HP1_DATA_ROOT): the placed knights of Lev_Tut1 / Lev_Tut3 / Lev_Tut3b / Lev3_Intro (none lockable)
// and Lev3_PreDungeon / Lev3_PreTroll / Lev3_Troll / Lev4_Sneak, with their collision cylinders, read only.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <cstdlib>
#include <set>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}
wand::Hp1ClassDefaultProperty BoolP(std::string n,bool v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.boolean_value=v;p.boolean_value_serialized=true;return p;
}
wand::Hp1ClassDefaultProperty ByteP(std::string n,std::uint8_t v){
    wand::Hp1ClassDefaultProperty p;p.name=std::move(n);p.kind=1;p.value={v};return p;
}
wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls){
    wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);return a;
}
ChallengeProp Prop(std::int32_t ref,std::string name){
    ChallengeProp p;p.reference=ref;p.name=std::move(name);p.minimum={-.5F,0,-.3F};p.maximum={.5F,2.7F,.3F};return p;
}
ChallengeSpatial Zone(std::int32_t ref,std::array<float,3> position,bool spell=true){
    ChallengeSpatial z;z.reference=ref;z.position=position;z.spell=spell;return z;
}
std::string Read(const std::filesystem::path& p){std::ifstream in(p,std::ios::binary);std::stringstream s;s<<in.rdbuf();return s.str();}
bool Near(float a,float b){return std::abs(a-b)<1e-4F;}

void Portable(){
    Check(IsSpellAbsorbingPropClass("hprops.knight"),"HProps.Knight takes spells");
    Check(!IsSpellAbsorbingPropClass("hprops.flipendovasebronze")&&!IsSpellAbsorbingPropClass("hprops.bronzechest"),
        "vases and chests keep their own reactions");

    wand::Hp1ActorVisualCensus census;
    census.actors.push_back(Actor(30,"HProps.Knight"));                          // class defaults: bProjTarget, Flipendo
    auto off=Actor(10,"HProps.Knight");off.serialized_properties.push_back(BoolP("bProjTarget",false));
    census.actors.push_back(off);                                                // Lev3_Intro / Lev_Tut*: no lock
    auto none=Actor(11,"HProps.Knight");none.serialized_properties.push_back(ByteP("eVulnerableToSpell",0));
    census.actors.push_back(none);                                               // SPELL_None
    auto on=Actor(20,"HProps.Knight");on.serialized_properties.push_back(BoolP("bProjTarget",true));
    on.collision_radius=28;on.collision_radius_serialized=true;on.collision_height=70;on.collision_height_serialized=true;
    on.location_unreal.x=-100;on.location_unreal.y=50;on.location_unreal.z=10;  // Lev3_PreDungeon-style instance cylinder
    census.actors.push_back(on);
    census.actors.push_back(Actor(40,"HProps.FlipendoVaseBronze"));
    hpvr_hp1_player_start_report start{};
    unsigned class_reads=0;
    const auto class_default=[&](std::string_view,float fallback){++class_reads;return fallback;};
    auto absorbers=SpellAbsorberActors(census,start,0,class_default);
    Check(absorbers.size()==2&&absorbers[0].reference==20&&absorbers[1].reference==30,"only knights the retail reticle locks, sorted");
    Check(class_reads==2,"the class chain is read once per property, only for a knight without its own collision");
    // Instance cylinder R28 H70 at package (y,z,-x) = (1.0, 0.2, 2.0) m: 0.56 m radius, 1.4 m half height.
    Check(Near(absorbers[0].minimum[0],.44F)&&Near(absorbers[0].maximum[0],1.56F)&&Near(absorbers[0].minimum[1],-1.2F)&&
        Near(absorbers[0].maximum[1],1.6F)&&Near(absorbers[0].minimum[2],1.44F)&&Near(absorbers[0].maximum[2],2.56F),
        "the absorber body is the instance collision cylinder, not the drawn box");
    Check(Near(absorbers[1].maximum[0]-absorbers[1].minimum[0],1.2F)&&Near(absorbers[1].maximum[1]-absorbers[1].minimum[1],1.2F),
        "without an instance override the class chain (baseProps 30 / 30) gives the cylinder; DrawScale does not scale it");

    const std::vector<ChallengeProp> props{Prop(30,"hprops.knight"),Prop(10,"hprops.knight"),Prop(40,"hprops.flipendovasebronze")};
    AttachSpellAbsorberDraws(absorbers,props);
    Check(absorbers.size()==1&&absorbers[0].reference==30&&absorbers[0].draw_maximum[1]==2.7F,
        "only knights drawn as challenge props stay, with their drawn box as the lock stand-in");
    Check(FindSpellAbsorber(absorbers,30)&&!FindSpellAbsorber(absorbers,10)&&!FindSpellAbsorber(absorbers,40),"lookup by reference");

    SpellAbsorber knight;knight.reference=30;knight.minimum={-.6F,-.6F,-.6F};knight.maximum={.6F,.6F,.6F};
    std::set<std::int32_t> live_refs{100};
    const auto live=[&](std::int32_t r){return live_refs.contains(r);};
    std::vector<ChallengeSpatial> zones{Zone(100,{0,.2F,0})};
    Check(SpellAbsorberYieldsToTrigger(knight,zones,live),"a live spellTrigger inside the knight owns the aim");
    Check(SpellAbsorberOwnsTarget(knight,zones,100)&&!SpellAbsorberOwnsTarget(knight,zones,0)&&!SpellAbsorberOwnsTarget(knight,zones,7),
        "the aim that found the inner trigger keeps it; any other target does not");
    live_refs.clear();
    Check(!SpellAbsorberYieldsToTrigger(knight,zones,live),"once the trigger is used the knight takes the hit");
    live_refs.insert(100);zones={Zone(100,{3,.2F,0})};
    Check(!SpellAbsorberYieldsToTrigger(knight,zones,live)&&!SpellAbsorberOwnsTarget(knight,zones,100),"a trigger 2.4 m away does not hide the knight");
    zones={Zone(100,{1.5F,.2F,0})};
    Check(SpellAbsorberYieldsToTrigger(knight,zones,live),"a trigger within 1 m of the cylinder still owns it");
    zones={Zone(100,{0,.2F,0},false)};
    Check(!SpellAbsorberYieldsToTrigger(knight,zones,live),"a touch trigger is no spell target");

    Check(SpellAbsorbedBy(absorbers,30)==30,"the bolt that reached knight 30 is absorbed");
    Check(SpellAbsorbedBy(absorbers,10)==0&&SpellAbsorbedBy(absorbers,40)==0&&SpellAbsorbedBy(absorbers,0)==0,
        "other actors keep the normal hit path");
}

void Wiring(){
    const std::filesystem::path dir=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
    const auto scene=Read(dir/"quest_scene.cpp");
    const auto find=scene.find("std::int32_t QuestScene::FindChallengeSpellTarget(");
    Check(find!=std::string::npos,"target search present");
    const auto end=scene.find("*distance=nearest;return target;",find);
    const auto first=scene.find("if(!SpellAbsorberYieldsToTrigger(k,state.challenge.spatial,live_spell)&&seen(k,k.minimum,k.maximum))test(k.reference,k.minimum,k.maximum);",find);  // VisibleActors
    const auto zones=scene.find("for(const auto& zone:state.challenge.spatial)if(zone.spell){",find);
    Check(first!=std::string::npos&&zones!=std::string::npos&&first<zones,
        "knight cylinders are tested before every other target, so equal-distance ties go to the rest");
    const auto reward=scene.find("!SpellAbsorberOwnsTarget(k,state.challenge.spatial,target)&&seen(k,k.minimum,k.maximum))test(k.reference,k.minimum,k.maximum);",find);
    const auto lock=scene.find("if(target==0)for(const auto& k:absorbers)if(SpellRayBoxEntry(origin,direction,k.draw_minimum,k.draw_maximum,nearest+.025F)&&",find);  // VisibleActors
    Check(reward!=std::string::npos&&lock!=std::string::npos&&zones<reward&&reward<lock&&lock<end,
        "after every other target: a reward knight's cylinder unless its trigger was found, then the drawn-box lock");
    Check(scene.find("state.challenge.spell_absorbers=SpellAbsorberActors(quest_census,player_start,player_start_yaw,")!=std::string::npos&&
        scene.find("AttachSpellAbsorberDraws(state.challenge.spell_absorbers,state.challenge.props);")!=std::string::npos,
        "the absorber list comes from the placed actors after the prepared cache");
    Check(scene.find("BuildOriginalSpellParticles(cast.origin,cast.direction,elapsed,flight,cast.impacting&&cast.hit_effects")!=std::string::npos,
        "the hit burst draws only when the target took the spell");
    const auto runtime=Read(dir/"quest_challenge_runtime.inl");
    const auto skip=runtime.find("if(SpellAbsorbedBy(c.spell_absorbers,c.impact_actor))c.impact_actor=0;");
    const auto effects=runtime.find("s.projectile.hit_effects=c.impact_actor!=0;");
    const auto hit=runtime.find("(void)c.graph.Spell(c.impact_actor);s.audio.PlaySpellHit();");
    Check(skip!=std::string::npos&&effects!=std::string::npos&&hit!=std::string::npos&&skip<effects&&effects<hit,
        "an absorbed bolt never reaches the graph, the hit sound or the hit burst");
    const auto visuals=Read(dir/"quest_gameplay_visuals_runtime.inl");
    Check(visuals.find("bolt.impacting&&bolt.hit_effects)endings.push_back(")!=std::string::npos,"Alohomora / Wingardium burst only on a hit");
}

void Owned(const std::filesystem::path& root){
    struct Row{const char* stem;std::size_t knights,absorbers;};
    for(const auto& row:{Row{"Lev_Tut1",6,0},Row{"Lev_Tut3",4,0},Row{"Lev_Tut3b",6,0},Row{"Lev3_Intro",7,0},
                         Row{"Lev3_PreDungeon",6,6},Row{"Lev3_PreTroll",6,6},Row{"Lev3_Troll",4,4},Row{"Lev4_Sneak",1,1}}){
        const auto census=wand::inspect_hp1_actor_visuals(root/"Maps"/(std::string(row.stem)+".unr"));
        Check(census.status==wand::Hp1ProfileStatus::ok,std::string(row.stem)+" census");
        const auto knights=std::ranges::count_if(census.actors,[](const auto& a){return IsSpellAbsorbingPropClass(AsciiFold(a.qualified_class_name));});
        hpvr_hp1_player_start_report start{};
        const auto absorbers=SpellAbsorberActors(census,start,0,[&](std::string_view property,float fallback){
            return ClassDefaultFloat(root,"HProps.Knight",property,fallback);});
        std::cout<<row.stem<<" knights="<<knights<<" absorbers="<<absorbers.size();
        for(const auto& k:absorbers)std::cout<<" "<<k.reference<<":r="<<(k.maximum[0]-k.minimum[0])*.5F<<",h="<<(k.maximum[1]-k.minimum[1])*.5F;
        std::cout<<"\n";
        Check(static_cast<std::size_t>(knights)==row.knights,std::string(row.stem)+" placed knights");
        Check(absorbers.size()==row.absorbers,std::string(row.stem)+" lockable knights");
        for(const auto& k:absorbers){
            const float r=(k.maximum[0]-k.minimum[0])*.5F,h=(k.maximum[1]-k.minimum[1])*.5F;
            Check(r>.1F&&r<2&&h>.1F&&h<3,std::string(row.stem)+" knight cylinder in a sane range");
            if(std::string_view(row.stem)=="Lev3_PreDungeon")
                Check(Near(r,.56F)&&Near(h,1.4F),"Lev3_PreDungeon knights: instance CollisionRadius 28 / CollisionHeight 70");
        }
    }
}
}  // namespace

int main(int argc,char** argv){
    try{
        Portable();Wiring();
        std::filesystem::path root;
        if(argc>1&&argv[1][0])root=argv[1];
        else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT"))root=env;
        if(!root.empty())Owned(root);
        std::cout<<"hpvr_quest_knight_targets_tests: "<<checks<<" checks passed"<<(root.empty()?" (portable)":" (owned)")<<"\n";
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"FAILED: "<<e.what()<<" after "<<checks<<" checks\n";return 1;
    }
}
