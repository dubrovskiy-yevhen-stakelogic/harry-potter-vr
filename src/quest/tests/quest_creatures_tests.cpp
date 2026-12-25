// One owner per creature actor class (hpvr/quest_creature_owners.h).
// Portable: the row x class table, the director census filter and the
// single-owner spell dispatch. Owned (argv[1] = install root): every creature
// actor of rows 5-28 is loaded by exactly the controller the table names, and
// by no other (director, grounds, Fire2Runtime, fire1::Level, SnareRoom).
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_creature_sounds.h"
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}
using creature_sys::CreatureOwner;
using creature_sys::CreatureOwnerOf;

void TestTable(){
    // Shipped rows 0-4 run no creature controller; row 5 (grounds) keeps its
    // snails and tentacula on the grounds runtime, as shipped.
    for(unsigned id=0;id<5;++id)for(const auto cls:creature_sys::kCreatureOwnerClasses)
        Check(CreatureOwnerOf(id,cls)==CreatureOwner::none,"maps 0-4 own no creature class");
    Check(CreatureOwnerOf(5,"hog2.venomoustent1")==CreatureOwner::grounds&&CreatureOwnerOf(5,"hog2.snail")==CreatureOwner::grounds&&
          CreatureOwnerOf(5,"hog2.doxie1")==CreatureOwner::none,"map 5: grounds tentacula and snails");
    // Director rows.
    for(const unsigned id:{6U,7U,15U}){
        for(const auto* cls:{"hog2.devilssnare","hog2.devilssnareencounter","hub2.spikybush","hog2.doxie1","hog2.venomoustent1",
                             "hog2.venomoustent2","hog2.firecrab","engine.zoneinfo","engine.lavazone"})
            Check(CreatureOwnerOf(id,cls)==CreatureOwner::director,"rows 6, 7, 15: the director owns its classes");
        Check(CreatureOwnerOf(id,"hog2.snail")==CreatureOwner::none&&CreatureOwnerOf(id,"hog2.devilssnarenew")==CreatureOwner::none,
              "the director has no snail or DevilsSnareNew");
    }
    // Row 12: fire1::Level takes FireCrabs and every pain zone; the rest is the director's.
    Check(CreatureOwnerOf(12,"hog2.firecrab")==CreatureOwner::fire1&&CreatureOwnerOf(12,"engine.zoneinfo")==CreatureOwner::fire1&&
          CreatureOwnerOf(12,"engine.waterzone")==CreatureOwner::fire1,"row 12: fire1 owns crabs and pain zones");
    Check(CreatureOwnerOf(12,"hog2.doxie1")==CreatureOwner::director&&CreatureOwnerOf(12,"hog2.venomoustent2")==CreatureOwner::director,
          "row 12: the director keeps doxies and tentacula");
    // Row 11: Fire2Runtime plus the grounds snails/tentacula; no director.
    for(const auto* cls:{"hub2.spikybush","hog2.doxie1","hog2.firecrab","harrypotter.rolllog","engine.zoneinfo"})
        Check(CreatureOwnerOf(11,cls)==CreatureOwner::fire2,"row 11: Fire2Runtime classes");
    for(const auto* cls:{"hog2.venomoustent1","hog2.venomoustent2","hog2.snail"})
        Check(CreatureOwnerOf(11,cls)==CreatureOwner::grounds,"row 11: grounds snails and tentacula");
    for(const auto cls:creature_sys::kCreatureOwnerClasses)
        Check((CreatureOwnerOf(11,cls)==CreatureOwner::fire2)==(IsFire2RuntimeClass(cls)||cls==creature_sys::kPainZoneClass),
              "the Fire2 loader's classes are exactly row 11's fire2 owners");
    Check(!HasCreatureRuntime(11)&&!HasGroundsRuntime(11)&&!HasFire1Runtime(11),"row 11 has no second creature runtime flag");
    // Row 25: the snare room owns DevilsSnareNew only.
    Check(CreatureOwnerOf(25,"hog2.devilssnarenew")==CreatureOwner::snare_room&&CreatureOwnerOf(25,"hog2.devilssnare")==CreatureOwner::none,
          "row 25: SnareRoom owns DevilsSnareNew");
    Check(!HasCreatureRuntime(kSnareMapId),"the snare room row runs no director");
    // Row 12: the snails-only grounds walkers own the 9 patrol snails.
    Check(CreatureOwnerOf(12,"hog2.snail")==CreatureOwner::grounds&&HasGroundsSnails(12)&&!HasGroundsRuntime(12),"row 12: grounds owns the patrol snails");
    Check(CreatureOwnerOf(12,"hog2.venomoustent1")==CreatureOwner::director&&CreatureOwnerOf(12,"hog2.venomoustent2")==CreatureOwner::director,
          "row 12: the snails-only grounds load leaves the tentacula to the director");
    for(unsigned id=0;id<=kLastCampaignMapId;++id)
        Check(!HasGroundsSnails(id)||(id==12&&!HasGroundsRuntime(id)),"only row 12 runs snails-only grounds walkers");
    // Lev3_Troll's Endgame alcove: the creatures-only director owns Doxie1, FireCrab and
    // VenomousTent1, the standalone snail controller owns the Snail, and TrollChapter keeps the pain zones.
    for(const auto* cls:{"hog2.doxie1","hog2.firecrab","hog2.venomoustent1","hog2.venomoustent2","hub2.spikybush","hog2.devilssnare"})
        Check(CreatureOwnerOf(20,cls)==CreatureOwner::director,"row 20: the alcove creatures run on the director");
    Check(CreatureOwnerOf(20,"hog2.snail")==CreatureOwner::grounds&&CreatureOwnerOf(20,"engine.zoneinfo")==CreatureOwner::none&&
          CreatureOwnerOf(20,"engine.waterzone")==CreatureOwner::none,"row 20: standalone snail; TrollChapter keeps its pain zones");
    Check(HasDirectorCreaturesOnly(20)&&HasStandaloneSnails(20)&&!HasGroundsRuntime(20)&&ChallengeWorldVersion(20)==8&&AcceptsChallengeWorldVersion(20,3),
          "row 20: no grounds runtime or bank (CHALLENGE_WORLD 8 = TROLL_WORLD bank; v3 banks still load)");
    for(unsigned id=0;id<=kLastCampaignMapId;++id)
        Check(HasDirectorCreaturesOnly(id)==(id==20)&&HasStandaloneSnails(id)==(id==20),"only row 20 has the alcove flags");
    // A class that is no creature class is never owned (gnomes keep the castle gnome AI).
    for(unsigned id=0;id<=kLastCampaignMapId;++id)
        Check(CreatureOwnerOf(id,"tut1.tut1gnome")==CreatureOwner::none&&CreatureOwnerOf(id,"engine.specialevent")==CreatureOwner::none,
              "gnomes and SpecialEvents are not creature-owned");
    Check(IsCreatureDirectorClass("hog2.doxie1")&&IsCreatureDirectorClass("hog2.firecrab")&&!IsCreatureDirectorClass("engine.zoneinfo")&&
          !IsCreatureDirectorClass("tut1.tut1gnome")&&!IsCreatureDirectorClass("hog2.devilssnarenew"),"scene director draw classes");
}

void TestFilter(){
    creature_sys::CreatureCensus census;
    census.crabs.push_back({});census.crabs.back().actor=10;census.class_of[10]="hog2.firecrab";
    census.pain_zones.push_back({});census.pain_zones.back().actor=11;census.class_of[11]="engine.lavazone";
    census.doxies.push_back({});census.doxies.back().actor=12;census.class_of[12]="hog2.doxie1";
    census.special_damage.push_back({});census.special_damage.back().actor=13;census.class_of[13]="engine.specialevent";
    census.blockers.push_back({});census.blockers.back().actor=14;census.class_of[14]="engine.blockall";
    auto row6=census;
    Check(creature_sys::FilterCreatureCensusForMap(row6,6).empty()&&row6.class_of==census.class_of&&row6.crabs.size()==1&&
          row6.pain_zones.size()==1,"row 6 keeps its whole census (fingerprint unchanged)");
    auto row12=census;
    const auto removed=creature_sys::FilterCreatureCensusForMap(row12,12);
    Check(removed==std::set<std::int32_t>{10,11}&&row12.crabs.empty()&&row12.pain_zones.empty()&&row12.doxies.size()==1&&
          row12.special_damage.size()==1&&row12.blockers.size()==1&&!row12.class_of.contains(10)&&!row12.class_of.contains(11)&&
          row12.class_of.contains(12)&&row12.class_of.contains(13)&&row12.class_of.contains(14),
          "row 12 hands crabs and pain zones to fire1, keeps doxies, SpecialEvent and BlockAll");
    // Row 20 keeps only the creatures: pain zones, SpecialEvent damage, blockers and
    // patrol triggers belong to TrollChapter.
    census.patrol_triggers.push_back({});census.patrol_triggers.back().actor=15;census.class_of[15]="hpbase.triggersetbasecharonpatrolpath";
    census.patrol_points.push_back({});census.patrol_points.back().actor=16;
    auto row20=census;
    const auto alcove=creature_sys::FilterCreatureCensusForMap(row20,20);
    Check(alcove==std::set<std::int32_t>{11,13,14,15}&&row20.crabs.size()==1&&row20.doxies.size()==1&&row20.pain_zones.empty()&&
          row20.special_damage.empty()&&row20.blockers.empty()&&row20.patrol_triggers.empty()&&row20.patrol_points.size()==1&&
          row20.class_of==std::map<std::int32_t,std::string>{{10,"hog2.firecrab"},{12,"hog2.doxie1"}},
          "row 20 keeps only its creatures in the director");
    auto row6b=census;
    Check(creature_sys::FilterCreatureCensusForMap(row6b,6).empty()&&row6b.patrol_triggers.size()==1,"row 6 keeps its patrol triggers");
}

// The standalone snail: a standing Hog2.Snail bites (5) on touch,
// runs stateStunned (idlefast spin, idle2stun, fStunTime, stun2idle) and loops
// its idle again; it never moves, lays slime or needs patrol points.
void TestStandaloneSnail(){
    CharacterDraw snail;snail.actor_reference=40;snail.class_name="Hog2.Snail";snail.base_origin={2,0,3};snail.active_clip="breathe";
    for(const auto* clip:{"idleslow","idlefast","idle2stun","stun2idle","breathe"}){CharacterClip c;c.duration=.5F;snail.clips.emplace(clip,c);}
    GroundsRuntime grounds;GroundsWalker w;w.actor=40;w.snail=true;w.walk="breathe";w.stun_time=1.5F;
    grounds.walkers.push_back(w);grounds.idle_clips.emplace(40,"idleslow");
    std::vector<CharacterDraw> actors{snail};
    ResetStandaloneSnailPoses(grounds,actors);
    Check(actors[0].active_clip=="idleslow"&&actors[0].animation_loop,"standalone snail loops idleslow");
    MapEventGraph graph;const std::vector<CollisionTriangle> open;
    const std::array<float,3> touching{2,kPlayerCapsuleHalfHeightMeters,3},away{40,kPlayerCapsuleHalfHeightMeters,40};
    Check(AdvanceStandaloneSnails(grounds,actors,graph,open,touching,1.F/90,false,0)==5&&grounds.walkers[0].phase==1&&
          !grounds.sounds.empty(),"touching the snail does 5 damage and stuns it (snail_ouch)");
    bool stunned_clip=false;
    for(unsigned frame=0;frame<90*5;++frame){
        (void)AdvanceStandaloneSnails(grounds,actors,graph,open,away,1.F/90,false,0);
        stunned_clip|=actors[0].active_clip=="idle2stun";
    }
    Check(stunned_clip&&grounds.walkers[0].phase==0&&actors[0].active_clip=="idleslow"&&actors[0].animation_loop,
          "the stun plays idle2stun and returns to the idleslow loop");
    Check(actors[0].cutscene_offset==std::array<float,3>{}&&grounds.trails.empty(),"a standing snail never moves or lays slime");
    Check(StunGroundsSnail(grounds,40)&&grounds.walkers[0].phase==1,"Flipendo stuns the standalone snail");
    unsigned slithers=0;GroundsRuntime fresh;fresh.walkers.push_back(w);fresh.idle_clips=grounds.idle_clips;
    for(unsigned frame=0;frame<90*10;++frame){(void)AdvanceStandaloneSnails(fresh,actors,graph,open,away,1.F/90,false,0);slithers+=static_cast<unsigned>(fresh.sounds.size());}
    Check(slithers>=2,"Snail.Timer slither cues play while idle");
}

std::string ReadSource(const char* name){
    const auto path=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp"/name;
    std::ifstream input(path);Check(input.good(),"Android source available");
    return std::string{std::istreambuf_iterator<char>(input),{}};
}
void TestWiring(){
    const auto challenge=ReadSource("quest_challenge_runtime.inl");
    // A director-consumed projectile hit must not fall through to the generic
    // branch (second PlaySpellHit, Spell(0), Incendio(0)).
    const auto director=challenge.find("if(ApplyCreatureSpell(c.impact_actor,s.projectile.spell,body)){s.audio.PlaySpellHit();c.impact_actor=0;}");
    const auto fire1=challenge.find("HitFire1Actor(s,c.impact_actor,body)){s.audio.PlaySpellHit();c.impact_actor=0;}");
    const std::string_view chained="else if(s.projectile.spell==GestureSpell::Flipendo&&";
    Check(director!=std::string::npos&&fire1!=std::string::npos&&fire1>director+chained.size()&&
          challenge.compare(fire1-chained.size(),chained.size(),chained)==0,
          "director, fire1 and the generic spell path are exclusive");
    const auto scene=ReadSource("quest_scene.cpp");
    Check(scene.find("state.creatures,&challenge_topology,creature_sys::CreatureOwnerRow{map_id}))")!=std::string::npos,"the scene loads the director with its row filter");
    Check(scene.find("castle_creatures")==std::string::npos&&scene.find("hpvr/quest_creatures.h")==std::string::npos,
          "the unused castle_creatures controllers are gone");
    const auto incendio=ReadSource("quest_incendio_runtime.inl");
    Check(incendio.find("if(!SpikyBushIncendioFallback(s.map_id))")!=std::string::npos&&
          incendio.find("!SpikyBushIncendioFallback(s.map_id))return;")!=std::string::npos,
          "the generic Incendio bush withering only runs for unowned bushes");
    Check(incendio.find("return creature_sys::IsUnownedCreatureClass(map_id,kSpikyBushClass);")!=std::string::npos&&
          !creature_sys::IsUnownedCreatureClass(6,"hub2.spikybush")&&!creature_sys::IsUnownedCreatureClass(7,"hub2.spikybush")&&
          !creature_sys::IsUnownedCreatureClass(11,"hub2.spikybush")&&creature_sys::IsUnownedCreatureClass(19,"hub2.spikybush"),  // row 20 has a director
          "rows 6, 7 and 11 own their bushes");
    Check(creature_sys::kBaseCreatureSounds.size()==20&&std::string_view(creature_sys::kBaseCreatureSounds.front())=="spiky_bush_shootlots1"&&
          std::string_view(creature_sys::kBaseCreatureSounds.back())=="wizardcard_rotate","the 20-cue record is kept (no row plans it)");
    // Row 20 wiring: load, tick, restore, Flipendo-only stun, crab targeting, cues, crab clips.
    Check(scene.find("if(HasStandaloneSnails(map_id)){\n                if(!LoadStandaloneSnails(quest_census,state.character_draws,state.grounds))")!=std::string::npos,
          "the scene loads the standalone snails");
    Check(challenge.find("const auto damage=AdvanceStandaloneSnails(s.grounds,")!=std::string::npos&&
          challenge.find("if(HasStandaloneSnails(s.map_id)&&c.impact_spell!=GestureSpell::Flipendo&&")<challenge.find("if(StunGroundsSnail(s.grounds,ref)){")&&
          challenge.find("if(HasStandaloneSnails(s.map_id)){s.grounds=s.initial_grounds;ResetStandaloneSnailPoses(s.grounds,s.character_draws);}  // no bank")!=std::string::npos,
          "standalone snails tick, stun only on Flipendo and restart on restore");
    Check(challenge.find("HasStandaloneSnails(state.map_id))physical")==std::string::npos&&
          scene.find("HasStandaloneSnails(state.map_id))physical")==std::string::npos,"standalone snails write no bank");
    Check(scene.find("!(HasDirectorCreaturesOnly(state.map_id)&&cls==\"hog2.firecrab\"&&CreatureSpellTarget(state.creatures,a.actor_reference))")!=std::string::npos&&
          scene.find("if(package_map&&HasDirectorCreaturesOnly(package_map->id))for(const auto* name:{\"attack\",\"flipover\",\"idleonback\",\"flipback\"})")!=std::string::npos,
          "the director crab is a spell target and its clips are cooked");
    const auto creature_scene=ReadSource("quest_creature_scene.inl");
    Check(creature_scene.find("const bool hazards=!owner_row||!HasDirectorCreaturesOnly(owner_row->map_id);")!=std::string::npos&&
          creature_scene.find("if(hazards&&cls==\"engine.trigger\")")!=std::string::npos&&
          ReadSource("quest_gameplay_visuals_runtime.inl").find("projectile_visuals::Samples(director.crabs().shots())")!=std::string::npos,  // presenter draws them
          "creatures-only rows leave Trigger repeats alone; crab shots are drawn");
    Check(creature_sys::kFireCrabSounds.size()==15&&creature_sys::kSnailSounds.size()==6,"row 20 cue lists");
    Check(scene.find("!(HasStandaloneSnails(state.map_id)&&cls==\"hog2.snail\")")!=std::string::npos,"row-20 standalone snails are spell targets");
}

// Owned: load every controller a row runs and count how many claim each
// creature actor. Each must equal the table: 1 for an owned class, 0 for none.
void TestOwned(const std::filesystem::path& root){
    std::map<std::string,unsigned> unowned;   // "row class" -> actors
    std::map<CreatureOwner,unsigned> owned;
    for(unsigned id=5;id<=28;++id){
        const auto* row=FindQuestMap(id);Check(row,"campaign row");
        const auto map=root/std::string(row->package_path);
        const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
        Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned census");
        const auto topology=hpvr::wand::load_hp1_bsp_topology(map);
        const auto zones=CreatureZoneIndex(topology);
        creature_sys::CreatureCensus raw;
        Check(creature_sys::LoadCreatureCensus(census,raw,&zones),"director census reads every row");
        std::set<std::int32_t> pain_zones;for(const auto& z:raw.pain_zones)pain_zones.insert(z.actor);
        auto director=raw;
        if(HasCreatureRuntime(id))(void)creature_sys::FilterCreatureCensusForMap(director,id);
        fire1::Level fire1;
        if(HasFire1Runtime(id))Check(fire1.Load(census,topology.zone_actor_references),"fire1::Level loads");
        snare::SnareRoomCensus snare;
        if(HasSnareRoom(id))Check(snare::LoadSnareRoomCensus(census,snare),"snare room census loads");
        for(const auto& a:census.actors){
            const auto cls=AsciiFold(a.qualified_class_name);
            if(!creature_sys::IsOwnedCreatureClass(cls))continue;
            const bool zone=creature_sys::CreatureOwnerClass(cls)==creature_sys::kPainZoneClass;
            if(zone&&!pain_zones.contains(a.actor_reference))continue;  // only PainTimer zones are hazards
            // The table assigns pain zones on creature rows only; the dungeon
            // runtimes (rows 17, 18) and the finale keep their own PainTimer.
            if(zone&&CreatureOwnerOf(id,cls)==CreatureOwner::none)continue;
            const auto ref=a.actor_reference;
            std::vector<CreatureOwner> claims;
            if(HasCreatureRuntime(id)&&director.class_of.contains(ref))claims.push_back(CreatureOwner::director);
            if((HasGroundsRuntime(id)||id==fire2::kMapId)&&(cls=="hog2.venomoustent1"||cls=="hog2.venomoustent2"||cls=="hog2.snail"))
                claims.push_back(CreatureOwner::grounds);
            if(HasGroundsSnails(id)&&cls=="hog2.snail")claims.push_back(CreatureOwner::grounds);  // LoadGroundsSnails class gate
            if(HasStandaloneSnails(id)&&cls=="hog2.snail")claims.push_back(CreatureOwner::grounds);  // LoadStandaloneSnails' class
            if(id==fire2::kMapId&&(IsFire2RuntimeClass(cls)||zone))claims.push_back(CreatureOwner::fire2);
            if(HasFire1Runtime(id)){
                const auto z=zones.find(ref);
                if(fire1.crabs.IsCrab(ref)||(zone&&z!=zones.end()&&fire1.pain_zones.IsPain(z->second)))claims.push_back(CreatureOwner::fire1);
            }
            if(HasSnareRoom(id)&&snare.class_of.contains(ref))claims.push_back(CreatureOwner::snare_room);
            const auto expected=CreatureOwnerOf(id,cls);
            if(claims.size()>1){
                std::cerr<<"DOUBLE_OWNER row="<<id<<" actor="<<a.object_name<<" class="<<cls<<'\n';
                Check(false,"no creature actor has two controllers");
            }
            if(expected==CreatureOwner::none){
                if(!claims.empty())std::cerr<<"UNEXPECTED_OWNER row="<<id<<" actor="<<a.object_name<<" class="<<cls<<'\n';
                Check(claims.empty(),"an unowned class has no controller");
                ++unowned[std::to_string(id)+' '+cls];
                continue;
            }
            if(claims.size()!=1||claims.front()!=expected)
                std::cerr<<"OWNER_MISMATCH row="<<id<<" actor="<<a.object_name<<" class="<<cls<<" expected="<<
                    creature_sys::CreatureOwnerName(expected)<<" claims="<<claims.size()<<'\n';
            Check(claims.size()==1&&claims.front()==expected,"the table's owner loads the actor");
            ++owned[expected];
        }
        // Row-level: fire1 rows keep no crab or pain zone in the director.
        if(HasFire1Runtime(id))Check(director.crabs.empty()&&director.pain_zones.empty(),"fire1 rows: the director has no crab or pain zone");
        // Row 20: the director holds exactly the alcove's three creatures, no TrollChapter hazard.
        if(HasDirectorCreaturesOnly(id)){
            Check(director.class_of.size()==3&&director.doxies.size()==1&&director.crabs.size()==1&&director.roots.size()==1&&
                  director.pain_zones.empty()&&director.blockers.empty()&&director.special_damage.empty()&&director.patrol_triggers.empty()&&
                  !raw.pain_zones.empty()&&!raw.blockers.empty(),"row 20: the director keeps only the alcove creatures");
            std::cout<<"OWNED_ALCOVE_DIRECTOR row="<<id<<" director="<<director.class_of.size()<<" raw_pain_zones="<<raw.pain_zones.size()
                <<" raw_blockers="<<raw.blockers.size()<<'\n';
        }
        // Rows 6, 7 and 15 keep the whole director census (save fingerprints unchanged).
        if(HasCreatureRuntime(id)&&!HasFire1Runtime(id)&&!HasDirectorCreaturesOnly(id)){
            creature_sys::CreatureDirector a,b;
            Check(a.Load(raw)&&b.Load(director)&&a.Serialize()==b.Serialize(),"director rows without a map controller keep their fingerprint");
        }
    }
    std::cout<<"OWNED_CREATURE_OWNERS=PASS";
    for(const auto& [owner,count]:owned)std::cout<<' '<<creature_sys::CreatureOwnerName(owner)<<'='<<count;
    std::cout<<" unowned=";
    bool first=true;for(const auto& [key,count]:unowned){std::cout<<(first?"":",")<<'['<<key<<" x"<<count<<']';first=false;}
    std::cout<<'\n';
    // Lev2_fire1's 9 patrol snails are grounds-owned and Lev3_Troll's Endgame alcove is owned.
    // Anything unowned is a regression.
    const std::map<std::string,unsigned> expected_unowned{};
    Check(unowned==expected_unowned,"no creature is unowned on rows 5-28");
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestTable();TestFilter();TestStandaloneSnail();TestWiring();
        if(argc==2)TestOwned(argv[1]);
        std::cout<<"CREATURE_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"CREATURE_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}
}
