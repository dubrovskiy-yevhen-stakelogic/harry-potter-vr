// Lev2_fire1 (row 12) patrol snails on the grounds walker
// controller: snails-only load, patrol, slime trail damage, touch damage and
// stun, Flipendo-only stun, the trailing GROUNDS field of the row's
// CHALLENGE_WORLD bank, and the scene wiring. Portable checks always; owned
// checks (argv[1] = install root) read the real Lev2_fire1 census.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

CollisionTriangle Tri(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle t;t.vertices={a,b,c};t.minimum=t.maximum=a;
    for(auto p:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal);return t;
}
// A level floor square of half-size `h` at height y around (x, z).
void Floor(std::vector<CollisionTriangle>& out,float x,float y,float z,float h){
    out.push_back(Tri({x-h,y,z-h},{x+h,y,z+h},{x+h,y,z-h}));out.push_back(Tri({x-h,y,z-h},{x-h,y,z+h},{x+h,y,z+h}));
}
hpvr::wand::Hp1ClassDefaultProperty Name(std::string name,std::string value){
    hpvr::wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.text_value=std::move(value);p.text_value_serialized=true;return p;
}
hpvr::wand::Hp1ClassDefaultProperty Bool(std::string name,bool value){
    hpvr::wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.boolean_value=value;p.boolean_value_serialized=true;return p;
}
hpvr::wand::Hp1ActorVisual Actor(std::int32_t ref,std::string cls,std::string object,float x_uu,float y_uu){
    hpvr::wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=std::move(cls);a.object_name=std::move(object);
    a.location_unreal={x_uu,y_uu,0};a.location_serialized=true;return a;
}
CharacterDraw Cast(const hpvr::wand::Hp1ActorVisual& a,const hpvr_hp1_player_start_report& start,bool snail){
    CharacterDraw d;d.actor_reference=a.actor_reference;d.class_name=a.qualified_class_name;d.base_origin=ActorLocalPosition(a,start,0);
    d.enabled=true;
    for(const auto* clip:{"breathe","walk","idlefast","idle2stun","stun2idle","idleslow"}){
        if(!snail&&std::string_view(clip)!="breathe"&&std::string_view(clip)!="walk")continue;
        d.clips[clip].duration=.5F;}
    return d;
}
struct Fixture {
    hpvr::wand::Hp1ActorVisualCensus census;hpvr_hp1_player_start_report start{};
    std::vector<CharacterDraw> cast;std::vector<CollisionTriangle> floor;
};
// Nine snails (row 12's count) on a two-point loop over one floor, plus a
// tentacula and a Hub2 walker the snails-only load must leave alone.
Fixture SnailFixture(){
    Fixture f;f.census.status=hpvr::wand::Hp1ProfileStatus::ok;
    auto harry=Actor(1076,"HarryPotter.Harry","Harry0",0,0);f.census.actors.push_back(harry);
    auto p1=Actor(10,"Engine.PatrolPoint","PatrolPoint0",0,0);p1.serialized_properties.push_back(Name("Nextpatrol_ObjectName","PatrolPoint1"));
    auto p2=Actor(11,"Engine.PatrolPoint","PatrolPoint1",0,200);p2.serialized_properties.push_back(Name("Nextpatrol_ObjectName","PatrolPoint0"));
    f.census.actors.push_back(p1);f.census.actors.push_back(p2);
    for(int i=0;i<9;++i){
        auto s=Actor(100+i,"Hog2.Snail","Snail"+std::to_string(i),-300-50.F*i,100);
        s.serialized_properties.push_back(Name("FirstPatrolPointObjectName","PatrolPoint0"));
        s.serialized_properties.push_back(Bool("bFollowPatrolPoints",i==0));
        f.census.actors.push_back(s);f.cast.push_back(Cast(s,f.start,true));
    }
    auto vt=Actor(200,"Hog2.VenomousTent1","VenomousTent10",400,400);f.census.actors.push_back(vt);f.cast.push_back(Cast(vt,f.start,false));
    auto hagrid=Actor(201,"Hub2.H2Hagrid","H2Hagrid0",600,600);f.census.actors.push_back(hagrid);f.cast.push_back(Cast(hagrid,f.start,false));
    Floor(f.floor,0,0,0,30);
    return f;
}

void TestLoad(){
    auto f=SnailFixture();GroundsRuntime g;
    Check(LoadGroundsSnails(12,f.census,f.start,0,f.cast,f.floor,g,1076),"row 12 snails-only load");
    Check(g.walkers.size()==9&&std::ranges::all_of(g.walkers,[](const auto& w){return w.snail;}),"nine snail walkers, no Hub2 walker");
    Check(g.plants.empty()&&!g.sale.merchant&&g.speech_clips.empty(),"no tentacula, merchant or speakers");
    Check(g.points.size()==2&&g.walkers[0].active&&!g.walkers[1].active&&g.walkers[0].target==10,"patrol graph and bFollowPatrolPoints");
    Check(std::abs(g.walkers[0].speed-110*kMetersPerUnrealUnit)<1e-5F&&std::abs(g.walkers[0].stun_time-1.5F)<1e-5F&&
          std::abs(g.walkers[0].trail_life-2)<1e-5F,"Snail class defaults: GroundSpeed 110, fStunTime 1.5, fSnailTrailLife 2");
    GroundsRuntime other;
    Check(!LoadGroundsSnails(5,f.census,f.start,0,f.cast,f.floor,other,1076)&&!LoadGroundsSnails(11,f.census,f.start,0,f.cast,f.floor,other,1076),
          "rows without kMapGroundsSnails never take the snails-only load");
    auto eight=f;eight.census.actors.pop_back();eight.census.actors.pop_back();eight.census.actors.pop_back();  // drop Hagrid, VT and Snail8
    Check(!LoadGroundsSnails(12,eight.census,eight.start,0,eight.cast,eight.floor,other,1076),"row 12 demands its 9 snails");
    auto clipless=f;clipless.cast[0].clips.erase("idle2stun");
    Check(!LoadGroundsSnails(12,clipless.census,clipless.start,0,clipless.cast,clipless.floor,other,1076),"a snail without its stun clips rejects");
    // The full grounds load would take the tentacula and Hagrid: the snails-only switch is what keeps them out.
    GroundsRuntime full;
    Check(LoadGroundsMetadata(f.census,f.start,0,f.cast,f.floor,full,QuestMapCounts(12),1076,false)&&full.plants.size()==1&&full.walkers.size()==10,
          "without snails_only the grounds loader also claims the tentacula and Hagrid");
}

void TestBehaviour(){
    auto f=SnailFixture();GroundsRuntime g;Check(LoadGroundsSnails(12,f.census,f.start,0,f.cast,f.floor,g,1076),"fixture loads");
    MapEventGraph graph;
    const std::array<float,3> away{20,kPlayerCapsuleHalfHeightMeters,20};
    const auto start=f.cast[0].base_origin;
    unsigned damage=0;
    for(unsigned i=0;i<90*3;++i)damage+=AdvanceGrounds(g,f.cast,graph,f.floor,away,1/90.F,false,0);
    const auto moved=SubtractVector(AddVector(f.cast[0].base_origin,f.cast[0].cutscene_offset),start);
    Check(damage==0&&std::hypot(moved[0],moved[2])>1,"the patrolling snail walks its PatrolPoints");
    Check(!g.trails.empty()&&std::ranges::all_of(g.trails,[&](const auto& t){return t.remaining>0&&t.remaining<=g.walkers[0].trail_life;}),
          "the snail leaves SnailTrailColObj slime");
    Check(f.cast[1].cutscene_offset==std::array<float,3>{0,0,0},"a snail with bFollowPatrolPoints=False stays put");
    // Harry standing on the slime: 5 damage and the snail_hit cue (the caller plays it).
    auto slime=g;auto draws=f.cast;slime.walkers[0].active=false;
    const auto trail=slime.trails.front().position;
    const auto on_trail=AdvanceGrounds(slime,draws,graph,f.floor,{trail[0],kPlayerCapsuleHalfHeightMeters,trail[2]},1/90.F,false,0);
    Check(on_trail==5&&slime.hurt_sound.starts_with("snail_hit_0"),"slime trail does 5 and plays snail_hit");
    // Touching a snail: 5 damage, snail_ouch, and the snail stuns (idlefast spin first).
    auto touch=g;auto touched=f.cast;
    const auto at=AddVector(touched[2].base_origin,touched[2].cutscene_offset);
    const auto hurt=AdvanceGrounds(touch,touched,graph,f.floor,{at[0],at[1]+kPlayerCapsuleHalfHeightMeters,at[2]},1/90.F,false,0);
    Check(hurt==5&&touch.walkers[2].phase==1&&std::ranges::any_of(touch.sounds,[](const auto& s){return s.first.starts_with("snail_ouch");}),
          "touching Harry does 5 and stuns the snail");
    // A cutscene freezes the patrol and the damage.
    auto frozen=g;auto still=f.cast;const auto bank=SaveGrounds(frozen);
    Check(AdvanceGrounds(frozen,still,graph,f.floor,{trail[0],kPlayerCapsuleHalfHeightMeters,trail[2]},1/90.F,true,0)==0&&SaveGrounds(frozen)==bank,
          "cutscenes freeze the snails");
    // Flipendo stuns through StunGroundsSnail; other spells are consumed first.
    for(const auto spell:{GestureSpell::Incendio,GestureSpell::Alohomora,GestureSpell::Wingardium,GestureSpell::Lumos})
        Check(GroundsSnailIgnoresSpell(g,100,spell),"only Flipendo reacts on a snail");
    Check(!GroundsSnailIgnoresSpell(g,100,GestureSpell::Flipendo)&&!GroundsSnailIgnoresSpell(g,200,GestureSpell::Incendio),
          "Flipendo reaches the stun; non-snails are not filtered");
    Check(fire2::SpellAffects("hog2.snail",fire2::TargetSpell::flipendo)&&!fire2::SpellAffects("hog2.snail",fire2::TargetSpell::incendio),
          "the Fire2 class table agrees (eVulnerableToSpell 13)");
    auto stun=g;Check(StunGroundsSnail(stun,101)&&stun.walkers[1].phase==1&&!StunGroundsSnail(stun,200),"Flipendo stun enters stateStunned");
    // The stun runs idlefast -> idle2stun -> hold fStunTime -> stun2idle and ends.
    auto draws2=f.cast;for(unsigned i=0;i<90*4;++i)(void)AdvanceGrounds(stun,draws2,graph,f.floor,away,1/90.F,false,0);
    Check(stun.walkers[1].phase==0,"the stun ends after fStunTime");
}

// Snail.touch on Harry while following patrol points sets bGoBackToLastNavPoint:
// after stateStunned, baseChar moveLoop sets navP=LastNavP, so the snail heads
// back to the PatrolPoint it came from, then continues its loop normally.
void TestTouchReverse(){
    auto f=SnailFixture();GroundsRuntime g;Check(LoadGroundsSnails(12,f.census,f.start,0,f.cast,f.floor,g,1076),"fixture loads");
    Check(g.touch_reverses,"the row-12 snails-only load turns the touch reversal on");
    MapEventGraph graph;const std::array<float,3> away{20,kPlayerCapsuleHalfHeightMeters,20};
    const auto where=[&](const std::vector<CharacterDraw>& d){return AddVector(d[0].base_origin,d[0].cutscene_offset);};
    const auto flat=[](std::array<float,3> a,std::array<float,3> b){return std::hypot(a[0]-b[0],a[2]-b[2]);};
    unsigned frames=0;
    while(!(g.walkers[0].last==10&&g.walkers[0].target==11)&&frames<90*20){(void)AdvanceGrounds(g,f.cast,graph,f.floor,away,1/90.F,false,0);++frames;}
    Check(g.walkers[0].last==10&&g.walkers[0].target==11,"the snail reaches PatrolPoint0 and heads for PatrolPoint1");
    for(unsigned i=0;i<90;++i)(void)AdvanceGrounds(g,f.cast,graph,f.floor,away,1/90.F,false,0);
    const auto p0=g.points.at(10).position,p1=g.points.at(11).position;
    Check(g.walkers[0].target==11&&flat(where(f.cast),p0)>.3F&&flat(where(f.cast),p1)>.3F,"the snail is between the two points");
    // Shipped-map behaviour (no touch_reverses) and Flipendo both keep the target.
    auto shipped=g;shipped.touch_reverses=false;auto shipped_draws=f.cast;
    auto flip=g;auto flip_draws=f.cast;Check(StunGroundsSnail(flip,100),"Flipendo stun");
    auto touched=g;auto draws=f.cast;
    const auto at=where(draws);const std::array<float,3> harry{at[0],at[1]+kPlayerCapsuleHalfHeightMeters,at[2]};
    Check(AdvanceGrounds(touched,draws,graph,f.floor,harry,1/90.F,false,0)==5&&touched.walkers[0].phase==1,"touching Harry does 5 and stuns");
    Check(touched.walkers[0].target==10&&touched.walkers[0].last==10,"bGoBackToLastNavPoint: navP=LastNavP, LastNavP unchanged");
    Check(AdvanceGrounds(shipped,shipped_draws,graph,f.floor,harry,1/90.F,false,0)==5&&shipped.walkers[0].phase==1&&shipped.walkers[0].target==11,
          "without touch_reverses (shipped map 5) the stunned snail keeps its target");
    // Run the stun out with Harry gone; the snail then crawls back towards PatrolPoint0.
    // Run each stun out, then 0.3 s of crawling (short of either point).
    for(auto* run:{&touched,&flip}){auto& d=run==&touched?draws:flip_draws;frames=0;
        while(run->walkers[0].phase&&frames<90*6){(void)AdvanceGrounds(*run,d,graph,f.floor,away,1/90.F,false,0);++frames;}
        for(unsigned i=0;i<27;++i)(void)AdvanceGrounds(*run,d,graph,f.floor,away,1/90.F,false,0);}
    Check(touched.walkers[0].phase==0&&flip.walkers[0].phase==0,"both stuns end");
    Check(flip.walkers[0].target==11,"Flipendo (HandleFlipSpell) never sets bGoBackToLastNavPoint");
    Check(touched.walkers[0].target==10&&flat(where(draws),p0)<flat(at,p0)-.1F,"after the stun the snail heads back to its previous PatrolPoint");
    Check(flat(where(flip_draws),p1)<flat(at,p1)-.1F,"the Flipendo-stunned snail carries on to PatrolPoint1");
    // Back at PatrolPoint0 it continues its loop normally (NextPatrolPoint).
    frames=0;while(touched.walkers[0].target==10&&frames<90*20){(void)AdvanceGrounds(touched,draws,graph,f.floor,away,1/90.F,false,0);++frames;}
    Check(touched.walkers[0].target==11&&touched.walkers[0].last==10,"at LastNavP it turns around and resumes the loop");
    // The reversed target survives the GROUNDS bank.
    auto mid=g;auto mid_draws=f.cast;(void)AdvanceGrounds(mid,mid_draws,graph,f.floor,harry,1/90.F,false,0);
    auto fresh=SnailFixture();GroundsRuntime copy;Check(LoadGroundsSnails(12,fresh.census,fresh.start,0,fresh.cast,fresh.floor,copy,1076),"fresh load");
    Check(RestoreGrounds(copy,SaveGrounds(mid))&&copy.walkers[0].target==10&&copy.touch_reverses,"save and restore keep the reversed target");
}

void TestBank(){
    auto f=SnailFixture();GroundsRuntime g;Check(LoadGroundsSnails(12,f.census,f.start,0,f.cast,f.floor,g,1076),"fixture loads");
    MapEventGraph graph;const std::array<float,3> away{20,kPlayerCapsuleHalfHeightMeters,20};
    for(unsigned i=0;i<90*2;++i)(void)AdvanceGrounds(g,f.cast,graph,f.floor,away,1/90.F,false,0);
    (void)StunGroundsSnail(g,103);
    const auto saved=SaveGrounds(g);
    Check(saved.starts_with("GROUNDS 2 9 "),"version-2 bank (no plant was burnt) with nine walkers");
    // The field rides quoted at the end of CHALLENGE_WORLD; an old bank simply ends earlier.
    std::ostringstream bank;bank<<"CHALLENGE_WORLD 3 tail "<<std::quoted(saved);
    std::istringstream in(bank.str());std::string a,b,c,field;in>>a>>b>>c>>std::ws;
    Check(!in.eof()&&bool(in>>std::quoted(field))&&field==saved,"the quoted GROUNDS field round-trips");
    auto restored=SnailFixture();GroundsRuntime fresh;Check(LoadGroundsSnails(12,restored.census,restored.start,0,restored.cast,restored.floor,fresh,1076),"fresh load");
    auto copy=fresh;Check(RestoreGrounds(copy,field)&&SaveGrounds(copy)==saved&&copy.walkers[3].phase==1,"restore keeps patrol, trails and stun");
    std::istringstream old("CHALLENGE_WORLD 3 tail");old>>a>>b>>c>>std::ws;Check(old.eof(),"a bank written before the field ends at the fire1 field");
    auto broken=fresh;Check(!RestoreGrounds(broken,saved+" junk")&&SaveGrounds(broken)==SaveGrounds(fresh),"a corrupt field rejects transactionally");
}

std::string ReadSource(const char* name){
    const auto path=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp"/name;
    std::ifstream input(path);Check(input.good(),"Android source available");
    return std::string{std::istreambuf_iterator<char>(input),{}};
}
std::string Between(const std::string& text,std::string_view from,std::string_view to){
    const auto a=text.find(from);if(a==std::string::npos)return {};
    const auto b=text.find(to,a);return b==std::string::npos?std::string{}:text.substr(a,b-a);
}
void TestWiring(){
    const auto scene=ReadSource("quest_scene.cpp"),runtime=ReadSource("quest_challenge_runtime.inl");
    Check(scene.find("if(HasGroundsSnails(map_id)){\n                if(!LoadGroundsSnails(map_id,quest_census,player_start,player_start_yaw,state.character_draws,state.collision_triangles,")!=std::string::npos&&
          scene.find("state.initial_grounds=state.grounds;\n                HPVR_LOGI(\"[hpvr.quest.grounds.snails]")!=std::string::npos,
          "the scene loads the row-12 snails and keeps their initial state");
    // Both CHALLENGE_WORLD writers end with the snail field, after every other bank.
    const auto authored=Between(scene,"physical<<\"CHALLENGE_WORLD \"","saved.world_state=physical.str();");
    const auto snapshot=Between(runtime,"std::string InitialChallengeWorldSnapshot(","return physical.str();");
    const auto tail=[](const std::string& text,std::string_view field){const auto at=text.find(field);
        return at!=std::string::npos&&text.find("std::quoted(",at+field.size())==std::string::npos&&at>text.find("HasSnareRoom(state.map_id)");};
    Check(tail(authored,"if(HasGroundsSnails(state.map_id))physical<<' '<<std::quoted(SaveGrounds(state.grounds));")&&
          tail(snapshot,"if(HasGroundsSnails(state.map_id))physical<<' '<<std::quoted(SaveGrounds(state.initial_grounds));"),
          "both writers append the GROUNDS field last");
    const auto restore=Between(runtime,"if(HasSnareRoom(s.map_id)){std::string saved;in>>std::quoted(saved)","in>>std::ws;valid=valid&&in.eof();");
    Check(restore.find("if(HasGroundsSnails(s.map_id)&&valid&&in){")!=std::string::npos&&
          restore.find("if(HasOptionalCheckpointField(in)){std::string saved;in>>std::quoted(saved);valid=bool(in)&&RestoreGrounds(grounds,saved);}")!=std::string::npos,
          "the reader takes the field when present and accepts banks without it");
    Check(runtime.find("if(HasGroundsSnails(s.map_id))s.grounds=std::move(grounds);")!=std::string::npos&&
          runtime.find("if(HasGroundsSnails(s.map_id))s.grounds=s.initial_grounds;")!=std::string::npos,"restore commits and a fresh start resets");
    // Tick and spell.
    const auto tick=runtime.find("if(HasGroundsSnails(s.map_id)){\n        const auto damage=AdvanceGrounds(s.grounds,s.character_draws,c.graph,s.collision_triangles,body,step,IsCutscenePlaying(),s.bump_actor);");
    Check(tick!=std::string::npos&&tick<runtime.find("if(HasCreatureRuntime(s.map_id)&&!AdvanceChallengeCreatures(step,body))return;"),"the snails advance every challenge frame");
    const auto guard=runtime.find("if(HasGroundsSnails(s.map_id)&&GroundsSnailIgnoresSpell(s.grounds,ref,c.impact_spell))break;");
    Check(guard!=std::string::npos&&guard<runtime.find("if(StunGroundsSnail(s.grounds,ref)){c.graph.Signal(ref);"),"non-Flipendo hits stop before the stun and its Event");
    Check(scene.find("!((HasGroundsRuntime(state.map_id)||HasGroundsSnails(state.map_id))&&cls==\"hog2.snail\")")!=std::string::npos,
          "row-12 snails are spell targets");
    // The texture gate is DrawsSnailTrails (quest_fire2_scene.inl), with the HasGroundsSnails term for row
    // 12.
    const auto fire2_scene=ReadSource("quest_fire2_scene.inl");
    Check(scene.find("if(DrawsSnailTrails(map_id)&&!LoadWingFeatherTexture(")!=std::string::npos&&
          fire2_scene.find("constexpr bool DrawsSnailTrails(unsigned map_id){return HasGroundsRuntime(map_id)||HasGroundsSnails(map_id)||")!=std::string::npos,
          "row 12 loads the SnailTrailFX texture");
    // Shipped rows and every other row: untouched.
    for(unsigned id=0;id<=kLastCampaignMapId;++id)Check(HasGroundsSnails(id)==(id==kLev2Fire1MapId),"kMapGroundsSnails is row 12 only");
    Check(ChallengeWorldVersion(12)==3&&creature_sys::CreatureOwnerOf(12,"hog2.snail")==creature_sys::CreatureOwner::grounds,
          "row 12 keeps CHALLENGE_WORLD 3 and grounds owns its snails");
}

void TestOwned(const std::filesystem::path& root){
    const auto* row=FindQuestMap(kLev2Fire1MapId);Check(row,"row 12");
    const auto map=root/std::string(row->package_path);
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(map);
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev2_fire1 census");
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(map.string().c_str(),kMetersPerUnrealUnit,0,&start)==HPVR_HP1_PROFILE_OK,"owned player start");
    const float yaw=start.rotation_units[1]*kTau/65536.F;
    // Cast every snail at its authored place; a floor tile under each PatrolPoint
    // stands in for the cave BSP (the prepare tool checks the cooked collision).
    std::vector<CharacterDraw> cast;std::vector<CollisionTriangle> floor;unsigned points=0,patrol_triggers=0,reroutes=0;
    std::vector<std::string> tags;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(cls=="hog2.snail"){auto d=Cast(a,start,true);d.base_origin=ActorLocalPosition(a,start,yaw);cast.push_back(d);tags.push_back(AsciiFold(a.tag));}
        if(cls=="engine.patrolpoint"){const auto p=ActorLocalPosition(a,start,yaw);Floor(floor,p[0],p[1]-.5F,p[2],.4F);++points;}
        if(cls=="hpbase.triggersetbasecharonpatrolpath")++patrol_triggers;
        if(cls=="hpbase.reroutepatrolpointtrigger")++reroutes;
    }
    GroundsRuntime g;
    Check(LoadGroundsSnails(kLev2Fire1MapId,census,start,yaw,cast,floor,g,row->harry_actor),"owned row-12 snails load");
    Check(g.walkers.size()==9&&g.plants.empty()&&g.points.size()==points,"9 snails, every PatrolPoint, no tentacula");
    unsigned patrolling=0,stun5=0;std::set<int> speeds;std::set<int> trail_lives;
    for(const auto& w:g.walkers){patrolling+=w.active;stun5+=std::abs(w.stun_time-5)<1e-4F;
        speeds.insert(static_cast<int>(std::lround(w.speed/kMetersPerUnrealUnit)));trail_lives.insert(static_cast<int>(std::lround(w.trail_life)));}
    std::cout<<"OWNED_FIRE1_SNAILS snails="<<g.walkers.size()<<" patrolling="<<patrolling<<" points="<<g.points.size()
             <<" patrol_triggers="<<g.patrol_triggers.size()<<'/'<<patrol_triggers<<" reroutes="<<g.reroutes.size()<<'/'<<reroutes<<" stun5="<<stun5<<" speeds=";
    for(const auto s:speeds)std::cout<<s<<',';std::cout<<" trail_lives=";for(const auto t:trail_lives)std::cout<<t<<',';std::cout<<'\n';
    // Authored values: fStunTime 5 on 6 snails, trail life 1/3/4 overrides, GroundSpeed 70/100.
    Check(stun5==6,"six snails override fStunTime to 5");
    Check(speeds.contains(70)&&speeds.contains(100),"GroundSpeed 70 and 100 overrides");
    Check(trail_lives.contains(1)&&trail_lives.contains(3)&&trail_lives.contains(4),"fSnailTrailLife 1, 3 and 4 overrides");
    for(const auto& w:g.walkers)Check(!w.active||(w.target&&g.points.contains(w.target)),"each patrolling snail starts on a PatrolPoint");
    // The director keeps every other creature: its census never held a snail, so its
    // fingerprint is the same with or without the grounds walkers.
    const auto topology=hpvr::wand::load_hp1_bsp_topology(map);const auto zones=CreatureZoneIndex(topology);
    creature_sys::CreatureCensus director;Check(creature_sys::LoadCreatureCensus(census,director,&zones),"director census");
    (void)creature_sys::FilterCreatureCensusForMap(director,kLev2Fire1MapId);
    for(const auto& w:g.walkers)Check(!director.class_of.contains(w.actor),"no snail is in the director census");
    for(const auto& [trigger,route]:g.patrol_triggers){(void)route;Check(!director.class_of.contains(trigger),"no snail patrol trigger is a director creature");}
    // Save bank round trip on the real walkers.
    const auto saved=SaveGrounds(g);auto copy=g;Check(RestoreGrounds(copy,saved)&&SaveGrounds(copy)==saved,"owned GROUNDS bank round trip");
    // The row's audio plan carries the snail cues the walkers emit.
    FrontAssets assets;Check(LoadFrontAssets(root,&assets,kLev2Fire1MapId),"owned row-12 frontend loads");
    for(const auto* name:{"snail_slither1","snail_slither2","snail_ouch1","snail_ouch2","snail_hit_01","snail_hit_02"})
        Check(GameplayDialogueIndex(assets,name).has_value(),"row 12 audio plan has the snail cues");
    std::cout<<"OWNED_FIRE1_SNAILS=PASS bank_bytes="<<saved.size()<<'\n';
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestLoad();TestBehaviour();TestTouchReverse();TestBank();TestWiring();
        if(argc==2)TestOwned(argv[1]);
        std::cout<<"FIRE1_SNAILS_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"FIRE1_SNAILS_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}
}
