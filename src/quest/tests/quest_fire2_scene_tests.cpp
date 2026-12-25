// Lev2_Fire2 scene glue (A/quest_fire2_scene.inl) and zone pain.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
using namespace hpvr;
using namespace hpvr::quest;
namespace {
CollisionTriangle Tri(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle t;t.vertices={a,b,c};t.minimum=t.maximum=a;
    for(auto p:t.vertices)for(unsigned i=0;i<3;++i){t.minimum[i]=std::min(t.minimum[i],p[i]);t.maximum[i]=std::max(t.maximum[i],p[i]);}
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&t.normal);return t;
}
wand::Hp1ClassDefaultProperty FloatProperty(const char* name,float value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.value.resize(4);std::memcpy(p.value.data(),&value,4);return p;
}
wand::Hp1ClassDefaultProperty TextProperty(const char* name,const char* value){
    wand::Hp1ClassDefaultProperty p;p.name=name;p.text_value=value;p.text_value_serialized=true;return p;
}
struct Fixture {
    wand::Hp1ActorVisualCensus census;
    std::vector<CharacterDraw> cast;
    hpvr_hp1_player_start_report start{};
    std::vector<CollisionTriangle> floor;
    Fixture(){
        census.status=wand::Hp1ProfileStatus::ok;
        floor={Tri({-40,0,-40},{40,0,40},{40,0,-40}),Tri({-40,0,-40},{-40,0,40},{40,0,40})};
        const auto add=[&](std::int32_t ref,const char* cls,const char* name,std::array<float,3> unreal,std::array<float,3> scene){
            wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.object_name=name;
            a.location_unreal={unreal[0],unreal[1],unreal[2]};census.actors.push_back(a);
            CharacterDraw d;d.actor_reference=ref;d.class_name=cls;d.base_origin=scene;
            for(const auto* clip:{"idle","wither","hover","hover_to_fly","fly","hover_to_spin","spin","breath","walk","attack","throwobject2",
                "flipover","idleonback","flipback","roll","stop"})d.clips[clip].duration=.2F;
            cast.push_back(d);return &census.actors.back();
        };
        add(10,"Hub2.SpikyBush","SpikyBush0",{0,0,0},{0,0,3});
        auto* dox=add(20,"Hog2.Doxie1","Doxie0",{0,0,0},{0,2,-12});
        dox->tag="DoxF";dox->serialized_properties.push_back(FloatProperty("nDoxieDamage",2.5F));
        dox->serialized_properties.push_back(FloatProperty("AirSpeed",175));
        add(30,"Hog2.FireCrab","FireCrab0",{0,0,0},{8,0,0});
        auto* log=add(40,"HarryPotter.rolllog","rolllog1",{0,0,0},{-6,.5F,0});
        log->serialized_properties.push_back(TextProperty("firstPath","HPath_A1"));
        log->serialized_properties.push_back(TextProperty("stationDestination","baseStation5"));
        // HPath/baseStation are navigation points: census only, no cast entry.
        wand::Hp1ActorVisual path;path.actor_reference=41;path.qualified_class_name="HarryPotter.HPath_A";path.object_name="HPath_A1";
        path.location_unreal={0,-300,40};census.actors.push_back(path);  // scene x=-6
        wand::Hp1ActorVisual station=path;station.actor_reference=42;station.qualified_class_name="HPBase.baseStation";station.object_name="baseStation5";
        station.location_unreal={0,-300,40};station.location_unreal.x=200;station.rotation_units={0,16384,0};
        wand::Hp1ClassDefaultProperty ai;ai.name="aiData";ai.station_route=wand::Hp1StationRoute{};ai.station_route->behavior=2;
        station.serialized_properties.push_back(ai);census.actors.push_back(station);
    }
};
}
int main(int argc,char** argv){try{
    unsigned checks=0;auto check=[&](bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);};
    Fixture f;Fire2Runtime s;
    check(LoadFire2Metadata(f.census,f.start,0,f.cast,f.floor,s),"fixture loads");
    check(s.bushes.size()==1&&s.doxies.size()==1&&s.crabs.size()==1&&s.logs.size()==1,"one controller per creature");
    // The runtime passes the cast spell, not the class table.
    check(Fire2CastSpell(GestureSpell::Flipendo)==fire2::TargetSpell::flipendo&&Fire2CastSpell(GestureSpell::Incendio)==fire2::TargetSpell::incendio&&
        Fire2CastSpell(GestureSpell::Alohomora)==fire2::TargetSpell::none,"cast spell maps onto Fire2 spells");
    check(kFire2GroundsExpectations.grounds_snails==12&&kFire2GroundsExpectations.grounds_plants==10&&!kFire2GroundsExpectations.merchant_price,"grounds counts come from campaign row 11");
    check(s.doxies[0].config.damage==2&&std::abs(s.doxies[0].config.air_speed-3.5F)<1e-4F,"int(nDoxieDamage) and AirSpeed in metres");
    check(s.logs[0].route.points.size()==2&&s.logs[0].route.behavior==roll_log::StationBehavior::idle3,"log route from HPath + station aiData");
    check(std::abs(s.logs[0].route.points[0][1]-.5F)<1e-4F,"route keeps the log's height above ground");
    auto missing=f;missing.cast.pop_back();Fire2Runtime rejected;
    check(!LoadFire2Metadata(missing.census,missing.start,0,missing.cast,missing.floor,rejected),"missing cast entry rejects the level");
    const auto initial=SaveFire2(s);
    {auto copy=s;check(RestoreFire2(copy,initial)&&SaveFire2(copy)==initial,"checkpoint round trip");}
    check(!RestoreFire2(s,"FIRE2 1 2")&&!RestoreFire2(s,initial+" 7"),"malformed bank rejected");
    // Far from everything: no damage while the doxie sleeps and the crab idles out of range.
    std::array<float,3> body{0,kPlayerCapsuleHalfHeightMeters,30};
    unsigned damage=0;
    for(unsigned i=0;i<90*3;++i)damage+=AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr).damage;
    check(damage==0,"distant Harry is safe");
    // Walk into the bush: bump destroys it and fires the last volley.
    body={0,kPlayerCapsuleHalfHeightMeters,3.5F};
    (void)AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr);
    check(!spiky_bush::Alive(s.bushes[0].state)&&!s.shots.empty(),"bump wilts the bush and shoots");
    for(unsigned i=0;i<90;++i)damage+=AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr).damage;
    check(damage>=1,"a spike from the bump hits Harry");
    for(unsigned i=0;i<90;++i)(void)AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr);
    check(f.cast[0].collision_disabled&&f.cast[0].active_clip=="wither","withered bush drops collision");
    // DoxF wakes the doxie; Flipendo removes it.
    check(TriggerFire2(s,20)&&!TriggerFire2(s,999),"trigger routes by actor");
    check(Fire2Targetable(s,20)&&Fire2Spell(s,20,fire2::TargetSpell::flipendo,body),"Flipendo hits the doxie");
    for(unsigned i=0;i<90*3;++i)(void)AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr);
    check(!f.cast[1].enabled&&s.doxies[0].state.phase==doxie::Phase::gone,"defeated doxie disappears");
    // Incendio does nothing to the log; Flipendo rolls it to its station.
    check(Fire2Spell(s,40,fire2::TargetSpell::incendio,body)&&s.logs[0].state.phase==roll_log::Phase::waiting,"Incendio ignored by rolllog");
    check(Fire2Spell(s,40,fire2::TargetSpell::flipendo,body),"Flipendo rolls the log");
    for(unsigned i=0;i<90*4;++i)(void)AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr);
    check(s.logs[0].state.phase==roll_log::Phase::resting&&std::abs(f.cast[3].cutscene_offset[2]-(-4))<.05F,"log rests on the station as a bridge");
    // A pain zone destroys the crab and hurts Harry once per second.
    const Fire2PainAt pit=[](const std::array<float,3>& p){return p[0]>5?pain_zone::Normalize({500,true,false}):pain_zone::Zone{};};
    unsigned zone=0;body={7,kPlayerCapsuleHalfHeightMeters,0};
    for(unsigned i=0;i<90*2+5;++i)zone+=AdvanceFire2(s,f.cast,f.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,pit).zone_damage;
    check(!fire_crab::Alive(s.crabs[0].state)&&!f.cast[2].enabled,"ZonePain destroys the FireCrab");
    check(zone==3*500,"Harry fully inside a 500/s pit takes 500 per tick (0.01 s, 1 s, 2 s)");
    const auto later=SaveFire2(s);auto copy=s;
    check(RestoreFire2(copy,later)&&SaveFire2(copy)==later,"mid-level checkpoint round trip");
    // Zones query: pain fields decode from ZoneInfo properties.
    wand::Hp1BspTopology topology;topology.status=wand::Hp1ProfileStatus::ok;topology.zone_count=2;topology.zone_actor_references={500,501};
    wand::Hp1BspNode node;node.plane={1,0,0,0};node.front_node_index=-1;node.back_node_index=-1;node.zone_indices={0,1};topology.nodes.push_back(node);
    wand::Hp1ActorVisualCensus zones;zones.status=wand::Hp1ProfileStatus::ok;
    wand::Hp1ActorVisual z0;z0.actor_reference=500;z0.qualified_class_name="Engine.ZoneInfo";zones.actors.push_back(z0);
    wand::Hp1ActorVisual z1=z0;z1.actor_reference=501;
    wand::Hp1ClassDefaultProperty dps;dps.name="DamagePerSec";dps.value={0xf4,0x01,0,0};z1.serialized_properties.push_back(dps);zones.actors.push_back(z1);
    zones::Query query;check(query.Load(topology,zones),"zone query loads");
    check(query.PainAt({10,0,0}).pain&&query.PainAt({10,0,0}).damage_per_second==500&&!query.PainAt({-10,0,0}).pain&&query.pain_count()==1,
        "DamagePerSec decodes and implies bPainZone");
    check(!query.IsLethal({10,0,0}),"pain zone is not a kill zone");
    // Challenge tick helper: zone lookup goes through the challenge frame (Unreal X = -scene z).
    {
        Fixture g;Fire2Runtime creatures;GroundsRuntime walkers;ChallengeRuntime challenge;
        check(LoadFire2Metadata(g.census,g.start,0,g.cast,g.floor,creatures),"helper fixture loads");
        check(challenge.zones.Load(topology,zones),"challenge zones load");
        std::array<float,3> safe{0,kPlayerCapsuleHalfHeightMeters,30},pit{0,kPlayerCapsuleHalfHeightMeters,-30};
        unsigned hurt=0;
        for(unsigned i=0;i<30;++i)hurt+=AdvanceFire2Challenge(creatures,walkers,g.cast,challenge,g.floor,safe,AddVector(safe,{0,.7F,0}),1/90.F,false,0).zone_damage;
        check(hurt==0,"scene +z maps to Unreal -X: outside the pain zone");
        for(unsigned i=0;i<30;++i)hurt+=AdvanceFire2Challenge(creatures,walkers,g.cast,challenge,g.floor,pit,AddVector(pit,{0,.7F,0}),1/90.F,false,0).zone_damage;
        check(hurt==500,"scene -z maps to Unreal +X: pain zone ticks");
    }
    // Grounds loader expectations: map 5 keeps its hard checks, map 11 relaxes them.
    {
        wand::Hp1ActorVisualCensus plain;plain.status=wand::Hp1ProfileStatus::ok;
        wand::Hp1ActorVisual harry;harry.actor_reference=397;harry.qualified_class_name="HarryPotter.Harry";plain.actors.push_back(harry);
        GroundsRuntime out;hpvr_hp1_player_start_report st{};
        check(!LoadGroundsMetadata(plain,st,0,{},{},out),"map 5 defaults still require merchant, scene and 6/28 creatures");
        check(LoadGroundsMetadata(plain,st,0,{},{},out,QuestMapCensusCounts{},0,false)&&out.sale.harry_actor==397,"relaxed expectations load");
        check(!LoadGroundsMetadata(plain,st,0,{},{},out,kFire2GroundsExpectations,0,false),"Fire2 still demands 12 snails and 10 tentacula");
    }
    // Owned data: real Lev2_Fire2 census, cast placed at the authored
    // locations over one flat floor at UU z=0 (geometry is not loaded here;
    // the probe accepts floors up to 3 m below each log, path and station).
    if(argc==2){
        const auto census=wand::inspect_hp1_actor_visuals(std::filesystem::path(argv[1])/fire2::kPackagePath);
        check(census.status==wand::Hp1ProfileStatus::ok,"owned census");
        hpvr_hp1_player_start_report st{};std::vector<CharacterDraw> cast;
        for(const auto& a:census.actors){const auto cls=AsciiFold(a.qualified_class_name);if(!fire2::IsCreatureClass(cls))continue;
            CharacterDraw d;d.actor_reference=a.actor_reference;d.class_name=a.qualified_class_name;d.base_origin=ActorLocalPosition(a,st,0);
            d.base_yaw=float(a.rotation_units[1])*kTau/65536.F;cast.push_back(d);}
        const std::vector<CollisionTriangle> ground{Tri({-500,0,-500},{500,0,500},{500,0,-500}),Tri({-500,0,-500},{-500,0,500},{500,0,500})};
        Fire2Runtime owned;
        check(LoadFire2Metadata(census,st,0,cast,ground,owned),"owned Fire2 creatures load");
        check(owned.bushes.size()==16&&owned.doxies.size()==5&&owned.crabs.size()==1&&owned.logs.size()==2,"owned creature counts");
        for(const auto& l:owned.logs)check(l.route.behavior==roll_log::StationBehavior::idle3&&l.route.points.size()==2&&
            std::abs(l.route.speed-4.F)<1e-4F,"baseStation5/9 aiData is BH_Idle3; GroundSpeed 200");
        float speeds=0;for(const auto& d:owned.doxies){check(d.config.damage==2,"nDoxieDamage 2/2.5 truncates to 2");speeds+=d.config.air_speed;}
        check(std::abs(speeds-15.5F)<1e-3F,"AirSpeed 175/150/150/100 + Doxie4 default 200 UU/s");
        for(const auto& b:owned.bushes)check(std::abs(b.radius-1.1F)<1e-4F||std::abs(b.radius-.96F)<1e-4F,"bush radius 55 UU instance or 48 default");
        std::cout<<"owned Fire2 creatures loaded\n";
    }
    // Playthrough sim map 11: the reducer hands Fire2 the spell that was cast
    // (not the target's vulnerability) and only Flipendo stuns a gcount1 snail.
    {const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
     const auto read=[&](const char* name){std::ifstream in(directory/name);check(in.good(),"runtime source available");
        return std::string{std::istreambuf_iterator<char>(in),{}};};
     const auto runtime=read("quest_challenge_runtime.inl"),scene=read("quest_scene.cpp");
     const auto hook=runtime.find("const auto cast=fire2::CastTargetSpell(c.impact_spell);");
     const auto stun=hook==std::string::npos?hook:runtime.find("StunGroundsSnail(s.grounds,ref)",hook);
     check(hook!=std::string::npos&&stun!=std::string::npos,"actor_spell derives the Fire2 reaction from the cast spell");
     const auto block=runtime.substr(hook,stun-hook);
     check(block.find("if(cls==\"hog2.snail\"&&!fire2::SpellAffects(cls,cast)){handled=true;break;}")!=std::string::npos&&
           block.find("Fire2Spell(s.fire2,ref,cast,body)")!=std::string::npos&&block.find("TargetSpellFor")==std::string::npos,
           "a non-Flipendo hit on a snail is consumed before the snail stun signals gcount1");
     check(scene.find("state.challenge.impact_spell=ActiveGestureSpell();")!=std::string::npos,"the launch records the cast spell");}
    {Fixture g;Fire2Runtime fresh;check(LoadFire2Metadata(g.census,g.start,0,g.cast,g.floor,fresh),"fresh fixture loads");
     const std::array<float,3> caster{0,kPlayerCapsuleHalfHeightMeters,0};
     for(const auto spell:{GestureSpell::Incendio,GestureSpell::Wingardium,GestureSpell::Alohomora})
        check(Fire2Spell(fresh,40,fire2::CastTargetSpell(spell),caster)&&fresh.logs[0].state.phase==roll_log::Phase::waiting,
              "only a Flipendo cast rolls the log");
     check(Fire2Spell(fresh,10,fire2::CastTargetSpell(GestureSpell::Alohomora),caster)&&!spiky_bush::Alive(fresh.bushes[0].state),
           "any cast spell wilts a spiky bush (SpikyBush.TakeSpellEffect)");
     check(Fire2Spell(fresh,40,fire2::CastTargetSpell(GestureSpell::Flipendo),caster)&&fresh.logs[0].state.phase!=roll_log::Phase::waiting,
           "a Flipendo cast rolls it");}
    // retail-fidelity glue: pigs, Hagrid's idle, wilted bushes without the
    // NoThorns mesh, projectile sprites, Lev2_Fire2 slime, mesh-actor cook flag.
    {Fixture g;
     const auto npc=[&](std::int32_t ref,const char* cls,std::initializer_list<const char*> clips){
        wand::Hp1ActorVisual a;a.actor_reference=ref;a.qualified_class_name=cls;a.object_name=cls;g.census.actors.push_back(a);
        CharacterDraw d;d.actor_reference=ref;d.class_name=cls;d.base_origin={2,0,30};d.active_clip="breath";
        for(const auto* c:clips)d.clips[c].duration=.5F;g.cast.push_back(d);return &g.census.actors.back();};
     (void)npc(50,"HarryPotter.pig",{"breath","lookup"});
     npc(60,"Hub2.H2Hagrid",{"breathe","walk","lookaround"})->serialized_properties.push_back(TextProperty("idleAnimName","lookaround"));
     g.cast[0].clips.erase("wither");  // SpikyBushNoThorns' clip is not cooked
     Fire2Runtime r;check(LoadFire2Metadata(g.census,g.start,0,g.cast,g.floor,r)&&r.pigs.size()==1&&r.idles.size()==1&&r.bushes.size()==1,
        "pigs and Hagrid's idleAnimName load next to the creatures");
     const auto start=SaveFire2(r);
     std::array<float,3> body{0,kPlayerCapsuleHalfHeightMeters,30};
     unsigned lookups=0,squeals=0;std::string last;
     for(unsigned i=0;i<90*60;++i){(void)AdvanceFire2(r,g.cast,g.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr);
        const auto& pig=g.cast[4];if(pig.active_clip=="lookup"&&last!="lookup")++lookups;last=pig.active_clip;
        for(const auto& [name,at]:r.sounds)squeals+=name=="pig_squeal1";}
     check(lookups>=10&&lookups<=30,"pig: breath for 2..5 s, then lookup");
     check(squeals>=3&&squeals<lookups,"pig: FRand()>=0.5 squeals after a lookup");
     check(g.cast[5].active_clip=="lookaround"&&g.cast[5].animation_loop,"H2Hagrid loops his idleAnimName");
     body={0,kPlayerCapsuleHalfHeightMeters,3.5F};
     for(unsigned i=0;i<90*3;++i)(void)AdvanceFire2(r,g.cast,g.floor,body,AddVector(body,{0,.7F,0}),1/90.F,false,nullptr);
     check(!g.cast[0].enabled&&r.bushes[0].hidden,"a wilted bush without a cooked 'wither' disappears (as map 6)");
     check(RestoreFire2(r,start),"restore to the start bank");
     (void)AdvanceFire2(r,g.cast,g.floor,{0,kPlayerCapsuleHalfHeightMeters,30},{0,1.6F,30},1/90.F,false,nullptr);
     check(g.cast[0].enabled&&!r.bushes[0].hidden&&spiky_bush::Alive(r.bushes[0].state),"a restored bush is drawn again");
     check(DrawsSnailTrails(11)&&DrawsSnailTrails(kHogwartsGroundsMapId)&&!DrawsSnailTrails(6)&&!DrawsSnailTrails(0),"Lev2_Fire2 draws its snail slime");
     bool only=true;for(unsigned id=0;id<kQuestMaps.size();++id)only=only&&CooksAuthoredMeshActors(id)==(id==11||id==12||id==20||id==23);
     check(only,"kMapAuthoredMeshActors: Lev2_Fire2, Lev2_fire1, Lev3_Troll and Lev4_Sneak2");
     {wand::Hp1ActorVisual v;check(!AuthoredMeshActorBlocks(v),"class defaults: a mesh actor does not block");
      v.collide_actors_serialized=v.collide_actors=true;check(!AuthoredMeshActorBlocks(v),"bCollideActors alone does not block Harry");
      v.block_players_serialized=v.block_players=true;check(AuthoredMeshActorBlocks(v),"bCollideActors + bBlockPlayers True is solid");
      v.block_players=false;check(!AuthoredMeshActorBlocks(v),"serialized bBlockPlayers False stays walk-through");}
     const auto directory=std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp";
     const auto read=[&](const char* name){std::ifstream in(directory/name);return std::string{std::istreambuf_iterator<char>(in),{}};};
     const auto scene=read("quest_scene.cpp"),runtime=read("quest_challenge_runtime.inl");
     check(scene.find("if(DrawsSnailTrails(map_id)&&!LoadWingFeatherTexture(")!=std::string::npos,"render hook: the slime texture");
     // One owner for the row 11 shots: the presenter (retail classes) and the thorn mesh.
     {const auto visuals=read("quest_gameplay_visuals_runtime.inl");const auto feed=visuals.find("if(s.fire2.loaded){");
      check(feed!=std::string::npos&&feed<visuals.find("Kind::spike:Kind::crab_blast,shot.visual_id",feed)&&
            visuals.find("endings.push_back({end.spike",feed)!=std::string::npos&&visuals.find("Kind::doxie,static_cast<std::uint64_t>(d.actor)",feed)!=std::string::npos&&
            scene.find("AppendFire2Sprites")==std::string::npos,"the presenter owns the Fire2 spikes and crab blasts, no colour stand-ins");}
     const auto fire2_block=runtime.find("const auto tick=AdvanceFire2Challenge(");
     check(fire2_block!=std::string::npos&&runtime.find("s.grounds.hurt_sound",fire2_block)<runtime.find("FOREST_EDGE_CREATURE",fire2_block),
           "the snail-trail hit cue plays on map 11");
     // With the cooked SpikyBushNoThorns the wilting bush is replaced in place and plays 'wither' once.
     {CharacterDraw bare=g.cast[0];bare.actor_reference=bush_wither::VariantReference(r.bushes[0].actor);bare.enabled=false;
      bare.clips["wither"].duration=2;g.cast.push_back(bare);
      const auto alive=SaveFire2(r);r.bushes[0].state.phase=spiky_bush::Phase::sleeping;
      (void)spiky_bush::Destroy(r.bushes[0].state);r.bushes[0].pending_volley=true;r.bushes[0].config.wither_seconds=2;
      const std::array<float,3> far_body{0,kPlayerCapsuleHalfHeightMeters,30};
      (void)AdvanceFire2(r,g.cast,g.floor,far_body,{0,1.6F,30},1/90.F,false,nullptr);
      check(!g.cast[0].enabled&&g.cast.back().enabled&&g.cast.back().active_clip=="wither"&&g.cast.back().collision_disabled&&r.shots.size()==8,
            "the bare bush takes over on the hit, after the last volley");
      for(unsigned i=0;i<90*3;++i)(void)AdvanceFire2(r,g.cast,g.floor,far_body,{0,1.6F,30},1/90.F,false,nullptr);
      check(g.cast.back().enabled&&g.cast.back().animation_time==2&&r.bushes[0].state.phase==spiky_bush::Phase::withered,"it stays on the last 'wither' frame");
      // LOAD GAME in a new process: a fresh runtime and draws, only the banks survive.
      {std::ostringstream bank;bank<<g.cast.size();
       for(const auto& a:g.cast)bank<<' '<<a.actor_reference<<' '<<a.enabled<<" 0 0 0 0";
       auto cast=g.cast;cast[0].enabled=true;cast[0].collision_disabled=false;cast.back().enabled=false;
       cast.back().active_clip.clear();cast.back().animation_time=0;
       Fire2Runtime fresh_run;check(LoadFire2Metadata(g.census,g.start,0,cast,g.floor,fresh_run),"fresh runtime");
       const auto old_cast=cast;
       std::istringstream in(bank.str());check(ReadCheckpointCharacters(in,cast,false)&&RestoreFire2(fresh_run,SaveFire2(r)),"the withered bank loads");
       (void)AdvanceFire2(fresh_run,cast,g.floor,far_body,{0,1.6F,30},1/90.F,false,nullptr);
       check(!cast[0].enabled&&cast[0].collision_disabled&&cast.back().enabled&&cast.back().collision_disabled&&cast.back().active_clip=="wither"&&
             cast.back().animation_time==fresh_run.bushes[0].config.wither_seconds&&fresh_run.bushes[0].config.wither_seconds>0,"a loaded withered bush stays withered");
       // A bank from before the NoThorns draws: accepted, the bush state shows the draw.
       cast=old_cast;cast.back().enabled=true;std::ostringstream old;old<<g.cast.size()-1;
       for(std::size_t i=0;i+1<g.cast.size();++i)old<<' '<<g.cast[i].actor_reference<<' '<<g.cast[i].enabled<<" 0 0 0 0";
       std::istringstream old_in(old.str());check(ReadCheckpointCharacters(old_in,cast,false)&&!cast.back().enabled,"a bank without the variant rows loads");
       Fire2Runtime old_run;check(LoadFire2Metadata(g.census,g.start,0,cast,g.floor,old_run)&&RestoreFire2(old_run,SaveFire2(r)),"old creature bank");
       (void)AdvanceFire2(old_run,cast,g.floor,far_body,{0,1.6F,30},1/90.F,false,nullptr);
       check(!cast[0].enabled&&cast.back().enabled&&cast.back().animation_time>0,"the old save shows the withered bush too");
       std::ostringstream cut;cut<<1<<' '<<g.cast[1].actor_reference<<" 1 0 0 0 0";
       std::istringstream cut_in(cut.str());check(!ReadCheckpointCharacters(cut_in,cast,false),"any other missing actor is still refused");}
      check(RestoreFire2(r,alive),"restore the live bush");
      (void)AdvanceFire2(r,g.cast,g.floor,far_body,{0,1.6F,30},1/90.F,false,nullptr);
      check(g.cast[0].enabled&&!g.cast.back().enabled,"a restored bush gets its thorns back");g.cast.pop_back();}
     // VenomousTent2 HandleIncendioSpell: vt_small_wilt only when the plant was not wilting yet.
     GroundsRuntime plants;GroundsPlant vt;vt.actor=70;vt.head=true;vt.wilt_time=2;vt.wilt_max=6;plants.plants.push_back(vt);
     std::vector<CharacterDraw> vt_cast(1);vt_cast[0].actor_reference=70;vt_cast[0].enabled=true;
     const auto first=BurnGroundsPlant(plants,vt_cast,70),again=BurnGroundsPlant(plants,vt_cast,70);
     check(first.wilt&&!again.wilt&&!first.sound.empty()&&!again.sound.empty(),"ouch on every burn, wilt cue on the first");
     check(read("quest_incendio_runtime.inl").find("if(burn.wilt)play(\"vt_small_wilt\",.8F);")!=std::string::npos,"the Incendio reducer plays the wilt cue");}
    if(argc==2){  // owned: 7 HagridHutRock + 7 visible sklogMesh Light actors become props.
        std::set<std::int32_t> solid;
        const auto actors=AuthoredMeshActors(argv[1],std::filesystem::path(argv[1])/fire2::kPackagePath,&solid);
        unsigned rocks=0,logs=0,eggs=0;
        for(const auto& a:actors){const auto cls=AsciiFold(a.qualified_class_name);rocks+=cls=="hpmodels.hagridhutrock";eggs+=cls=="hpmodels.sknorberteggshake";  // hut interior
            logs+=cls=="engine.light";
            check(a.mesh_reference>0&&std::filesystem::exists(a.mesh_package),"mesh actor resolves an owned skeletal mesh");
            // Retail instances: all seven sklogMesh Lights and HagridHutRock6 serialize CollideType 3 with
            // bCollideActors/bBlockPlayers True; HagridHutRock0-5 keep the non-blocking Actor defaults.
            const bool blocks=cls=="engine.light"||AsciiFold(a.object_name)=="hagridhutrock6";
            if(solid.contains(a.actor_reference)!=blocks)std::cerr<<"mesh actor collision mismatch: "<<a.object_name<<"\n";
            check(solid.contains(a.actor_reference)==blocks,"mesh actor collision follows its serialized bCollideActors/bBlockPlayers");}
        check(rocks==7&&logs==7&&eggs==1&&actors.size()==15&&solid.size()==8,"Lev2_Fire2 authored mesh actors: 7 rocks, 7 logs and the hut's egg, 8 solid");
    }
    std::cout<<"quest_fire2_scene_tests passed "<<checks<<" checks\n";
    return 0;
}catch(const std::exception& e){std::cerr<<"FAILED: "<<e.what()<<'\n';return 1;}}
