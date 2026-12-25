// Lev2_Inc_B (campaign row 7) against retail:
//  - Hub2.SpikyBush KillMaimDestroy shows SpikyBushNoThorns ('wither' once, no
//    collision, no target) instead of hiding the bush (kMapBushWitherMesh);
//  - the gameplay audio plan carries the director's 36 creature cues, so the
//    tentacula ouch/wilt, large-head attack and bush wilt cues are heard.
// Without arguments: table, reference and wiring checks. With the owned
// install (argv[1] or HPVR_TEST_HP1_DATA_ROOT): the owned census through the
// creature director, PoseCreatures and the row-7 front-end audio plan.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_creature_sounds.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace hpvr::quest;
namespace wand=hpvr::wand;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

std::string ReadSource(const char* name){
    for(const auto* dir:{"android/app/src/main/cpp/","../android/app/src/main/cpp/","../../android/app/src/main/cpp/","../../../android/app/src/main/cpp/"}){
        std::ifstream in(std::string(dir)+name,std::ios::binary);
        if(in){std::ostringstream s;s<<in.rdbuf();return s.str();}
    }
    const std::filesystem::path here=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp"/name;
    std::ifstream in(here,std::ios::binary);if(!in)throw std::runtime_error(std::string("source missing: ")+name);
    std::ostringstream s;s<<in.rdbuf();return s.str();
}

void TestTable(){
    // Only row 7 opts in; shipped rows 0-5 and row 6 keep their cooks.
    for(unsigned id=0;id<kQuestMaps.size();++id){
        Check(CooksBushWitherMesh(id)==(id==kLev2IncAMapId||id==kLev2IncBMapId||id==kLev2Fire2MapId),"the three rows with spiky bushes cook the SpikyBushNoThorns draws");
        // The 36 director cues are planned on every creature row (no per-row flag).
        if(id==kLev2IncBMapId)Check(HasCreatureRuntime(id)&&HasIncendioSpellProfile(id),"Lev2_Inc_B plans the 36 creature cues (creature row)");
    }
    Check(cache::CookRevision(kLev2IncBMapId)==59,"row 7 cook revision bumped for the new cook");
    Check(cache::CookRevision(0)==49&&cache::CookRevision(5)==98/*foliage*/&&cache::CookRevision(6)==57/*foliage*/,"shipped rows and row 6 keep their revisions");
    // References: a wither draw is never a placed actor, a cutscene child
    // prototype (0x10000000+n) or a SpawnThingy pickup (0x30000000+n).
    using namespace bush_wither;
    Check(VariantReference(2701)==0x38000000+2701*8&&VariantActor(VariantReference(2701))==2701,"variant reference round trip");
    Check(IsVariantReference(VariantReference(1))&&!IsVariantReference(0x10000005)&&!IsVariantReference(0x30000000+748)&&!IsVariantReference(2911),
          "variant references are their own range");
    Check(WitherStartTime(false,2.5F)==0&&WitherStartTime(true,2.5F)==2.5F,"fresh wither plays from 0; a restore shows the end");
    Check(std::ranges::find(creature_sys::kCreatureSounds,std::string_view("vt_big_ouch1"))!=creature_sys::kCreatureSounds.end()&&
          std::ranges::find(creature_sys::kBaseCreatureSounds,std::string_view("vt_big_ouch1"))==creature_sys::kBaseCreatureSounds.end(),
          "the large-head ouch is only in the director's list");
    const auto scene=ReadSource("quest_scene.cpp");
    Check(scene.find("row&&CooksBushWitherMesh(row->id)")!=std::string::npos&&
          scene.find("actor.actor_reference >= 0x10000000&&!bush_wither::IsVariantReference(actor.actor_reference)")!=std::string::npos,
          "the cast cooks the NoThorns draws and never as child templates");
}

std::vector<CharacterDraw> CreatureCast(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,bool withers){
    std::vector<CharacterDraw> cast;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(!IsCreatureDirectorClass(cls)||cls=="hog2.devilssnareencounter")continue;
        CharacterDraw draw;draw.actor_reference=a.actor_reference;draw.class_name=a.qualified_class_name;draw.object_name=a.object_name;
        draw.base_origin=ActorLocalPosition(a,start,yaw);
        for(const auto* clip:{"attack","idle","stun","stunned","wakeup","breathe"})draw.clips.emplace(clip,CharacterClip{0,1.0F,2});
        if(withers&&cls==bush_wither::kBushClass){
            CharacterDraw v;v.actor_reference=bush_wither::VariantReference(a.actor_reference);v.class_name=std::string(bush_wither::kNoThornsClass);
            v.object_name=a.object_name+"_nothorns";v.base_origin=draw.base_origin;v.enabled=false;
            v.clips.emplace("breathe",CharacterClip{0,2.4F,2});v.clips.emplace("wither",CharacterClip{0,2.4F,2});v.active_clip="wither";
            cast.push_back(std::move(v));
        }
        cast.push_back(std::move(draw));
    }
    return cast;
}

void TestOwnedBushes(const std::filesystem::path& root){
    const auto package=root/"Maps/Lev2_Inc_B.unr";
    const auto census=wand::inspect_hp1_actor_visuals(package);
    Check(census.status==wand::Hp1ProfileStatus::ok,"owned Lev2_Inc_B census");
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==HPVR_HP1_PROFILE_OK,"player start");
    const float yaw=start.rotation_units[1]*kTau/65536;
    // Without the NoThorns draws (rows that do not opt in) a burnt bush still hides.
    {
        auto cast=CreatureCast(census,start,yaw,false);CreatureRuntime k;
        Check(LoadCreatureMetadata(census,start,yaw,cast,LoadMoverAttachments(census),k,nullptr,creature_sys::CreatureOwnerRow{kLev2IncBMapId}),"row 7 director loads");
        Check(k.census.bushes.size()==6&&k.tentacula()==39,"6 bushes, 14 VT1 + 25 VT2");
        const auto bush=k.census.bushes.front().actor;
        creature_sys::Context ctx;ctx.harry={1e6F,1e6F,1e6F};
        Check(k.director.ApplySpell(bush,creature_sys::Spell::Incendio,ctx),"Incendio reaches the bush");
        for(unsigned i=0;i<40;++i)k.director.Advance(.05F,ctx);
        PoseCreatures(k,cast,{});
        const auto o=std::ranges::find(cast,bush,&CharacterDraw::actor_reference);
        Check(!o->enabled&&o->collision_disabled,"fallback: a withered bush without its NoThorns draw hides");
    }
    auto cast=CreatureCast(census,start,yaw,true);CreatureRuntime k;
    Check(LoadCreatureMetadata(census,start,yaw,cast,LoadMoverAttachments(census),k,nullptr,creature_sys::CreatureOwnerRow{kLev2IncBMapId}),"row 7 director loads with withers");
    Check(k.clips.at(std::string(bush_wither::kBushClass)).Get("wither",0)==2.4F,"the NoThorns 'wither' times the Withering phase");
    creature_sys::Context ctx;ctx.harry={1e6F,1e6F,1e6F};
    PoseCreatures(k,cast,{});
    for(const auto& b:k.census.bushes){
        const auto v=std::ranges::find(cast,bush_wither::VariantReference(b.actor),&CharacterDraw::actor_reference);
        Check(v!=cast.end()&&!v->enabled,"armed bushes keep their NoThorns draw hidden");
    }
    const auto first=k.census.bushes.front().actor,second=k.census.bushes[1].actor;
    const auto find=[&](std::int32_t ref){return std::ranges::find(cast,ref,&CharacterDraw::actor_reference);};
    Check(k.director.ApplySpell(first,creature_sys::Spell::Incendio,ctx),"burn bush 1");
    k.director.Advance(.05F,ctx);(void)k.director.DrainEffects();
    PoseCreatures(k,cast,{});
    {
        const auto o=find(first);const auto v=find(bush_wither::VariantReference(first));
        Check(!o->enabled&&o->collision_disabled&&!CreatureSpellTarget(k,first),"the thorned bush goes: no draw, no collision, no target");
        Check(v->enabled&&v->collision_disabled&&v->active_clip=="wither"&&!v->animation_loop&&v->animation_time==0,
              "SpikyBushNoThorns plays 'wither' once from the start, without collision");
        Check(v->cutscene_offset==o->cutscene_offset&&v->desired_yaw==o->desired_yaw,"the replacement keeps the bush placement");
        v->animation_time=1.0F;PoseCreatures(k,cast,{});
        Check(v->animation_time==1.0F&&v->enabled,"later poses do not restart the wither");
    }
    // Withering -> Withered: still the NoThorns draw, and spiky_bush_wilt at 1 s.
    bool wilt=false;
    for(unsigned i=0;i<80;++i){k.director.Advance(.05F,ctx);
        for(const auto& e:k.director.DrainEffects())wilt|=e.kind==creature_sys::EffectKind::Sound&&AsciiFold(e.name).ends_with("spiky_bush_wilt");}
    PoseCreatures(k,cast,{});
    Check(wilt&&find(bush_wither::VariantReference(first))->enabled&&!find(first)->enabled,"withered: NoThorns stays, the wilt cue fired");
    Check(!find(bush_wither::VariantReference(second))->enabled&&find(second)->enabled,"other bushes are untouched");
    // Checkpoint: the remembered burn shows the finished wither; a restore to
    // before the burn brings the thorned bush back.
    auto remembered=CreatureSavedActors(k,k.director.Serialize());std::ranges::sort(remembered);
    Check(std::ranges::binary_search(remembered,first),"the burn is remembered");
    find(bush_wither::VariantReference(first))->enabled=false;
    Check(RestoreCreatures(k,remembered),"restore");
    PoseCreatures(k,cast,{});
    {
        const auto v=find(bush_wither::VariantReference(first));
        Check(v->enabled&&v->animation_time==2.4F&&!find(first)->enabled,"a restored burnt bush shows the last wither frame");
    }
    Check(k.director.ApplySpell(second,creature_sys::Spell::Incendio,ctx),"burn bush 2 after the restore");
    k.director.Advance(.05F,ctx);PoseCreatures(k,cast,{});
    Check(find(bush_wither::VariantReference(second))->animation_time==0,"a burn after the restore plays from the start");
    Check(RestoreCreatures(k,{}),"restore to before both burns");
    PoseCreatures(k,cast,{});
    Check(find(first)->enabled&&!find(bush_wither::VariantReference(first))->enabled&&
          find(second)->enabled&&!find(bush_wither::VariantReference(second))->enabled,"an earlier checkpoint regrows the thorns");
    std::cout<<"OWNED_INC_B_WITHER=PASS bushes="<<k.census.bushes.size()<<'\n';
}

void TestOwnedAudio(const std::filesystem::path& root){
    FrontAssets assets;
    Check(LoadFrontAssets(root,&assets,kLev2IncBMapId),assets.error.empty()?"owned row-7 front-end assets":assets.error.c_str());
    const auto has=[&](std::string_view name){return std::ranges::any_of(assets.gameplay_audio,[&](const auto& s){return AsciiFold(s.object_name)==AsciiFold(std::string(name));});};
    // Cues the row-7 director emits (Hog2.VenomousTent1/2 and Hub2.SpikyBush scripts).
    unsigned present=0;
    for(const auto* name:{"vt_small_ouch1","vt_small_ouch2","vt_small_wilt","vt_big_ouch1","vt_big_ouch2","vt_big_ouch3",
        "vt_big_attack1","vt_big_attack2","vt_big_attack3","vt_small_attack1","spiky_bush_shootlots1","spiky_bush_wilt"}){
        Check(has(name),(std::string("row 7 plays ")+name).c_str());++present;
    }
    std::cout<<"OWNED_INC_B_CREATURE_CUES=PASS present="<<present<<" gameplay_audio="<<assets.gameplay_audio.size()<<'\n';
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestTable();
        std::filesystem::path root;
        if(argc>1)root=argv[1];
        else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT"))root=env;
        const bool owned=!root.empty()&&std::filesystem::exists(root/"Maps/Lev2_Inc_B.unr");
        if(owned){TestOwnedBushes(root);TestOwnedAudio(root);}
        std::cout<<"INC_B_FIDELITY_TESTS=PASS checks="<<checks<<" owned="<<(owned?"YES":"NO")<<'\n';
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"INC_B_FIDELITY_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";
        return 1;
    }
}
