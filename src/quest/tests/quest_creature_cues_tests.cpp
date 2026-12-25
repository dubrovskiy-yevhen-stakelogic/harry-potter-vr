// Every creature cue a campaign row can play is in that row's
// gameplay audio plan (the bank the scene loads with LoadFrontAssets and
// GameplayDialogueIndex resolves by name).
//
// Portable: the per-field cue lists in quest_creature_sounds.h equal the
// "HPSounds.<group>.<name>" literals of each Director field header, the fire1
// list equals the fire1::Level sources, and the frontend plans the full set.
// Owned (argv[1] = install root): for every row 6-28, the cues of each
// creature controller the row runs (the Director from its filtered census,
// fire1::Level, Fire2Runtime, the grounds walkers, SnareRoom) are all in the
// row's planned gameplay audio with MPEG bytes.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_creature_sounds.h"
#include <fstream>
#include <iostream>
#include <map>
#include <regex>
#include <set>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const std::string& why){++checks;if(!value)throw std::runtime_error(why);}

std::string Read(const std::filesystem::path& relative){
    const auto path=std::filesystem::path(__FILE__).parent_path()/".."/relative;
    std::ifstream input(path);Check(input.good(),"source available: "+relative.generic_string());
    return std::string{std::istreambuf_iterator<char>(input),{}};
}
std::string Lower(std::string_view text){return AsciiFold(std::string(text));}
// Object names (folded) of every "<prefix><group>.<name>" literal in `source`.
std::set<std::string> Literals(const std::string& source,const std::string& prefix_pattern){
    std::set<std::string> out;
    const std::regex pattern("\""+prefix_pattern+"[A-Za-z0-9]+_sfx\\.([A-Za-z0-9_]+)\"");
    for(auto it=std::sregex_iterator(source.begin(),source.end(),pattern);it!=std::sregex_iterator();++it)out.insert(Lower((*it)[1].str()));
    return out;
}
template<class List>std::set<std::string> Folded(const List& list){
    std::set<std::string> out;for(const auto& name:list)out.insert(Lower(name));return out;
}
std::string Join(const std::set<std::string>& names){std::string s;for(const auto& n:names)s+=(s.empty()?"":",")+n;return s;}

void TestSources(){
    using namespace creature_sys;
    const auto field=[&](const char* header,const auto& list){
        const auto found=Literals(Read(std::string("include/hpvr/")+header),"HPSounds\\.");
        Check(!found.empty()&&found==Folded(list),std::string("cue list matches the PushSound literals of ")+header+": "+Join(found));
    };
    field("quest_tentacula.h",kDirectorTentaculaSounds);
    field("quest_devils_snare.h",kDirectorSnareSounds);
    field("quest_spiky_bush.h",kDirectorSpikyBushSounds);
    field("quest_doxie.h",kDirectorDoxieSounds);
    field("quest_creature_fire_crab.h",kDirectorFireCrabSounds);
    std::set<std::string> fire1;
    for(const char* name:{"src/quest_fire_seeds.cpp","src/quest_boulders.cpp","src/quest_fire1_fire_crab.cpp"}){
        const auto found=Literals(Read(name),"");fire1.insert(found.begin(),found.end());
    }
    Check(fire1==Folded(kFire1Sounds),"kFire1Sounds matches the fire1::Level sources: "+Join(fire1));
    // The full set the frontend plans covers every Director field but the FireCrab
    // (no Director row places one; the owned scan fails if a row ever does).
    const auto full=Folded(kCreatureSounds);
    for(const auto& list:{Folded(kDirectorTentaculaSounds),Folded(kDirectorSnareSounds),Folded(kDirectorSpikyBushSounds),Folded(kDirectorDoxieSounds)})
        for(const auto& name:list)Check(full.contains(name),"kCreatureSounds holds "+name);
    const auto frontend=Read("src/quest_frontend.cpp");
    Check(frontend.find("if(HasCreatureRuntime(map_id))names.insert(names.end(),creature_sys::kCreatureSounds.begin(),creature_sys::kCreatureSounds.end());")!=std::string::npos&&
          frontend.find("if(HasFire1Runtime(map_id))names.insert(names.end(),creature_sys::kFire1Sounds.begin(),creature_sys::kFire1Sounds.end());")!=std::string::npos&&
          frontend.find("kBaseCreatureSounds")==std::string::npos,
          "every creature row plans the full Director set, fire1 rows plan fire1's cues");
    // The grounds walkers' cues (quest_grounds_scene.inl) are fixed names.
    const auto grounds=Read("../../android/app/src/main/cpp/quest_grounds_scene.inl");
    for(const char* name:{"\"snail_hit_02\"","\"snail_hit_01\"","\"snail_slither1\"","\"snail_slither2\"","\"snail_ouch2\"","\"snail_ouch1\"","\"vt_small_attack\"+std::to_string(1+(p.actor+p.timing)%5)"})
        Check(grounds.find(name)!=std::string::npos,std::string("grounds cue source ")+name);
    // Cook revisions of the re-cooked rows (quest_asset_cache.h).
    Check(cache::CookRevision(7)==59/*foliage 58, sealed chests 59*/&&cache::CookRevision(12)==59/*foliage*/&&cache::CookRevision(15)==9,  // bMasked: +1, light defaults: +1, backdrop sky: +1
         "cue rows 7, 12, 15 moved up by one");
    Check(cache::CookRevision(9)==9&&cache::CookRevision(13)==55&&cache::CookRevision(17)==56&&cache::CookRevision(18)==55/* statue yaw; ghost Barons */&&  // light defaults: +1 (9 unchanged); backdrop sky: 9 +1
          cache::CookRevision(21)==57&&cache::CookRevision(24)==54/* chest */&&cache::CookRevision(26)==7&&cache::CookRevision(28)==53/* finale cook */,
          "first-R6 rows 9, 13, 17, 18, 21, 24, 26, 28 moved up by one");
}

std::vector<std::string_view> GroundsCues(bool snails,bool tentacula){
    std::vector<std::string_view> out;
    if(snails)for(const char* n:{"snail_slither1","snail_slither2","snail_ouch1","snail_ouch2","snail_hit_01","snail_hit_02"})out.emplace_back(n);
    if(tentacula)for(const char* n:{"vt_small_attack1","vt_small_attack2","vt_small_attack3","vt_small_attack4","vt_small_attack5"})out.emplace_back(n);
    return out;
}

void TestOwned(const std::filesystem::path& root){
    using namespace creature_sys;
    unsigned rows=0,cues=0;
    for(unsigned id=6;id<=28;++id){
        const auto* row=FindQuestMap(id);Check(row,"campaign row");
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/std::string(row->package_path));
        Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned census");
        std::map<std::string,std::string> required;   // folded name -> controller
        const auto need=[&](const auto& list,const char* owner){for(const auto& name:list)required.emplace(Lower(name),owner);};
        if(HasCreatureRuntime(id)){
            // The scene's director load (LoadCreatureMetadata): census, gnomes back
            // to the castle gnome AI, then the row's owner filter.
            CreatureCensus director;
            Check(LoadCreatureCensus(census,director),"director census");
            for(const auto& g:director.gnomes)director.class_of.erase(g.actor);
            director.gnomes.clear();
            (void)FilterCreatureCensusForMap(director,id);
            need(DirectorCuesFor({director.heads.size(),director.snares.size()+director.encounters.size(),director.bushes.size(),
                                  director.doxies.size(),director.crabs.size()}),"director");
        }
        if(HasFire1Runtime(id))need(kFire1Sounds,"fire1");
        if(id==fire2::kMapId)need(fire2::kGameplaySounds,"fire2");
        if(HasSnareRoom(id)){
            std::vector<std::string> names;
            for(const auto full:creature_sys::kSnareRoomSounds){const auto dot=full.find_last_of('.');names.emplace_back(full.substr(dot+1));}
            need(names,"snare_room");
        }
        bool snails=false,tentacula=false;
        for(const auto& a:census.actors){
            const auto cls=AsciiFold(a.qualified_class_name);
            if(CreatureOwnerOf(id,cls)!=CreatureOwner::grounds)continue;
            snails|=cls=="hog2.snail";tentacula|=cls=="hog2.venomoustent1"||cls=="hog2.venomoustent2";
        }
        need(GroundsCues(snails,tentacula),"grounds");
        if(required.empty())continue;
        FrontAssets assets;
        Check(LoadFrontAssets(root,&assets,id),"owned frontend assets for row "+std::to_string(id)+": "+assets.error);
        std::set<std::string> planned;
        for(const auto& sound:assets.gameplay_audio)if(!sound.encoded_bytes.empty())planned.insert(Lower(sound.object_name));
        std::set<std::string> missing;
        for(const auto& [name,owner]:required)if(!planned.contains(name)){
            std::cerr<<"MISSING_CUE row="<<id<<" owner="<<owner<<" cue="<<name<<'\n';missing.insert(name);
        }
        std::cout<<"CREATURE_CUES row="<<id<<" required="<<required.size()<<" gameplay_audio="<<assets.gameplay_audio.size()
                 <<" missing="<<missing.size()<<'\n';
        Check(missing.empty(),"row "+std::to_string(id)+" plans every creature cue it can play: missing "+Join(missing));
        ++rows;cues+=static_cast<unsigned>(required.size());
    }
    Check(rows>=6,"creature rows 6, 7, 11, 12, 15 and 25 at least were scanned");
    std::cout<<"OWNED_CREATURE_CUES=PASS rows="<<rows<<" cues="<<cues<<'\n';
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestSources();
        if(argc==2)TestOwned(argv[1]);
        std::cout<<"CREATURE_CUES_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"CREATURE_CUES_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}
}
