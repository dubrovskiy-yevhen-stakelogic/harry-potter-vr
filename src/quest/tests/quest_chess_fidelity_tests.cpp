// Lev5_Chess (campaign id 27) against the retail map, compiled from the real CPU-only
// quest_scene.cpp: ChessSelectFlaredSquare marker glows, the runtime ChessExplo/ChessTrail
// world-fx classes, baseChar Cut*Anim binding (Tut1Ron0 hurt on the ground), the LevelInfo entry
// song, the Tut1Hermione bump line, the CutScene1 DUMMY music relay and the ZoneInfo1 kill zone.
// argv[1] = owned game root.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

hpvr::wand::Hp1ClassDefaultProperty Text(std::string name,std::string value){
    hpvr::wand::Hp1ClassDefaultProperty p;p.name=std::move(name);p.text_value=std::move(value);p.text_value_serialized=true;return p;
}

void TestMarkers(){
    const chess::BoardGeometry board{2,3455,-374,510,510};
    const auto at=[&](chess::Square q){const auto c=board.Centre(q);return std::array<float,3>{c[0],c[1],board.centre_z+15};};
    std::vector<chess::PieceSetup> pieces{{{chess::PieceKind::pawn,true},"PawnWhite0",at({3,5}),0},{{chess::PieceKind::king,false},"KingBlack0",at({6,1}),0}};
    ChessRuntime k;k.loaded=true;k.session=chess::Session(board,pieces,"ExitCutscene");
    Check(k.session.healthy(),"synthetic board");
    Check(ChessMarkerGlows(k,board.centre_z).empty(),"no marker outside Harry's turn");
    k.highlights=chess::NeighbourHighlights(board,k.session.controller().slots(),{3,6});
    Check(k.highlights.size()==8,"eight neighbours of an inner square");
    k.hovered=6;
    const auto glows=ChessMarkerGlows(k,board.centre_z);
    Check(glows.size()==8&&glows.size()<=world_fx::kMaximumMarkers,"one marker per on-board neighbour");
    int bright=0,red=0;
    for(std::size_t i=0;i<glows.size();++i){
        const auto& h=k.highlights[i];const auto& g=glows[i];
        const auto at=k.frame.PointToScene({h.centre[0],h.centre[1],board.centre_z+1});
        Check(std::abs(g.position[0]-at[0])<1e-4F&&std::abs(g.position[2]-at[2])<1e-4F,"marker on its square centre");
        if(g.strength>.9F)++bright;
        if(!h.valid){++red;Check(g.color[1]<.5F,"a blocked square is red");}
        else Check(g.color[1]>.5F,"a free square keeps the skin colour");
    }
    Check(bright==1&&red==1,"only the pointed square is bright; the pawn's square is the blocked one");
    k.highlights=chess::NeighbourHighlights(board,k.session.controller().slots(),{0,7});
    Check(ChessMarkerGlows(k,board.centre_z).size()==3,"a corner shows only its on-board neighbours");
    // The device/PCVR path (particle_render::BuildDrawList) draws the markers: four
    // alpha-blended walls each, with no light glows or emitters present.
    world_fx::World w;w.draw_enabled=true;w.markers=ChessMarkerGlows(k,board.centre_z);
    auto atlas=particle_render::MakeAtlas(64,64,10,2,4);
    Check(particle_render::AddTile(atlas,"#glow",8,8,std::vector<std::uint8_t>(8*8*4,255))==0,"fake atlas glow tile");
    atlas.fallback_tile=0;atlas.has_fallback=true;
    Check(particle_render::AddTile(atlas,"hprops.skins.chessselectflaredsquaretex0#masked",8,8,std::vector<std::uint8_t>(8*8*4,255))==1,"fake skin tile");
    particle_render::Camera camera;camera.head=w.markers[0].position;camera.head[1]+=1.5F;camera.right={1,0,0};camera.up={0,1,0};
    std::vector<particle_render::Vertex> vertices(6*64);std::array<particle_render::Batch,8> batches{};
    const auto draw=[&]{return particle_render::BuildDrawList(w,atlas,camera,{},vertices.data(),vertices.size(),batches.data(),batches.size());};
    auto stats=draw();
    Check(stats.particles==3&&stats.vertices==72&&stats.batches==1&&batches[0].blend==particle_render::Blend::alpha&&
          batches[0].layer==atlas.tiles[1].layer&&batches[0].vertex_count==72,"markers draw on the device path");
    {   // 100 units on the floor, 120 units at 30 units of height
        const auto& m=w.markers[0];const auto walls=particle_render::SquareMarkerVertices(m,{0,0,1,1});float low=0,high=0,top=0;
        for(const auto& v:walls){const float dx=std::abs(v.position[0]-m.position[0]),dz=std::abs(v.position[2]-m.position[2]),dy=v.position[1]-m.position[1];
            top=std::max(top,dy);(dy>.01F?high:low)=std::max(dy>.01F?high:low,std::max(dx,dz));}
        Check(std::abs(low-50*kMetersPerUnrealUnit)<1e-3F&&std::abs(high-60*kMetersPerUnrealUnit)<1e-3F&&std::abs(top-30*kMetersPerUnrealUnit)<1e-3F,"retail mesh size");
    }
    Check(std::abs(vertices[0].color[3]-std::clamp(w.markers[0].strength,0.F,1.F))<1e-5F||std::abs(vertices[0].color[3]-std::clamp(w.markers[1].strength,0.F,1.F))<1e-5F||
          std::abs(vertices[0].color[3]-std::clamp(w.markers[2].strength,0.F,1.F))<1e-5F,"marker alpha is its strength (no light brightness)");
    w.draw_light_glows=false;
    Check(draw().particles==3,"markers do not depend on the light-glow switch");
    {const auto one=w.markers[0];w.markers.assign(world_fx::kMaximumMarkers+4,one);}
    Check(draw().particles==world_fx::kMaximumMarkers,"markers are capped at kMaximumMarkers");
    {auto bare=atlas;bare.tile_by_texture.clear();std::swap(bare,atlas);Check(draw().particles==0,"no skin tile, no markers");std::swap(bare,atlas);}
    w.draw_enabled=false;
    Check(draw().particles==0,"markers obey the world-fx draw gate");
    // world_fx::BuildParticles (CPU list) stays consistent with the draw list.
    w.draw_enabled=true;std::vector<ambient::Particle> out(world_fx::ParticleCapacity(w));
    Check(world_fx::BuildParticles(w,{0,0,0},out.data(),out.size())==world_fx::kMaximumMarkers,"CPU particle list carries the same markers");
}

void TestCutAnims(){
    hpvr::wand::Hp1ActorVisualCensus census;census.status=hpvr::wand::Hp1ProfileStatus::ok;
    hpvr::wand::Hp1ActorVisual ron;ron.actor_reference=41;ron.qualified_class_name="Tut1.Tut1Ron";
    ron.serialized_properties={Text("CutIdleAnim","ongrounddizzy"),Text("CutTalkAnim","ongroundtalk"),Text("CutWalkAnim","crawl")};
    census.actors.push_back(ron);
    CharacterDraw draw;draw.actor_reference=41;draw.clips["ongrounddizzy"].duration=1;draw.clips["ongroundtalk"].duration=1;draw.clips["breathe"].duration=1;
    IntroCutscene scene;CutsceneTrack t;t.actor_reference=41;scene.tracks.push_back(t);CutsceneTrack cam;cam.camera=true;cam.actor_reference=41;scene.tracks.push_back(cam);
    Check(BindChessCutAnims(scene,census,{draw})==2,"idle and talk bind; the uncooked walk does not");
    Check(scene.tracks[0].idle_clip=="ongrounddizzy"&&scene.tracks[0].talk_clip=="ongroundtalk"&&scene.tracks[0].walk_clip.empty(),"Ron's track takes his Cut*Anim loops");
    Check(scene.tracks[1].idle_clip=="breathe","camera tracks are untouched");
}

void TestWorldFxRuntime(){
    world_fx::World w;w.draw_enabled=true;
    particle_fx::Params p;p.particles_per_sec={40,0};p.lifetime={.5F,0};p.particles_max=12;p.speed={50,0};
    w.runtime_classes["hpparticle.chessexplo"]=p;w.runtime_classes["hpparticle.chesstrail"]=p;
    Check(!world_fx::SpawnClassBurst(w,"hpparticle.nothing",{0,0,0}),"unknown class does not spawn");
    Check(world_fx::SpawnClassBurst(w,"HPParticle.ChessExplo",{1,0,1})&&w.bursts.size()==1,"burst by (unfolded) class name");
    Check(world_fx::AddClassEmitter(w,"hpparticle.chesstrail",77,{0,0,0})&&!world_fx::AddClassEmitter(w,"hpparticle.chesstrail",77,{0,0,0}),
          "one trail per actor");
    Check(w.emitters.back().params.particles_max==0&&!w.emitters.back().emitting,"a trailer is persistent and starts off");
    world_fx::Advance(w,.1F);
    std::vector<ambient::Particle> out(world_fx::ParticleCapacity(w));
    const auto burst_only=world_fx::BuildParticles(w,{0,0,0},out.data(),out.size());
    Check(burst_only>0,"the explosion burst draws");
    world_fx::SetEmitterEmission(w,77,true);world_fx::SetEmitterPosition(w,77,{2,0,2});world_fx::Advance(w,.2F);
    Check(world_fx::BuildParticles(w,{0,0,0},out.data(),out.size())>0&&w.emitters.back().position[0]==2,"the trail follows and emits");
    world_fx::Advance(w,5);
    Check(w.bursts.empty(),"the burst expires");
    world_fx::SetEmitterEmission(w,77,false);world_fx::Advance(w,5);
    Check(world_fx::BuildParticles(w,{0,0,0},out.data(),out.size())==0,"a switched-off trail fades out");
}

void TestOwned(const std::filesystem::path& root){
    const auto package=root/"Maps/Lev5_Chess.unr";
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev5_Chess census");
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==HPVR_HP1_PROFILE_OK,"owned player start");
    const float yaw=static_cast<float>(start.rotation_units[1])*kTau/65536.0F;
    // 1. Runtime particle classes from the owned HPParticle.u.
    world_fx::World fx;
    LoadSceneWorldFx(fx,root,census,start,yaw);
    (void)AppendSceneChessWorldFx(fx,root,census,start,yaw);
    Check(fx.runtime_classes.size()==2&&fx.runtime_classes.contains("hpparticle.chessexplo")&&fx.runtime_classes.contains("hpparticle.chesstrail"),
          "owned ChessExplo and ChessTrail decode");
    unsigned trails=0;
    for(const auto& a:census.actors)if(chess::PieceClass(AsciiFold(a.qualified_class_name)))trails+=fx.emitter_by_reference.contains(a.actor_reference);
    Check(trails==8,"every placed piece has a trail emitter");
    for(const auto& [name,params]:fx.runtime_classes)Check((params.particles_per_sec.base>0||params.particles_max>0)&&params.lifetime.base>0&&!params.texture.empty(),"runtime classes emit a textured effect");
    Check(std::ranges::count_if(particle_render::WorldTextures(fx),[](const auto&){return true;})>=1,"their textures join the atlas list");
    fx.draw_enabled=true;
    const auto& board_actor=*std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hub5.chessboard";});
    const auto board_scene=ActorLocalPosition(board_actor,start,yaw);
    Check(world_fx::SpawnClassBurst(fx,"hpparticle.chessexplo",board_scene),"owned explosion spawns");
    world_fx::Advance(fx,.15F);
    std::vector<ambient::Particle> out(world_fx::ParticleCapacity(fx));
    Check(world_fx::BuildParticles(fx,board_scene,out.data(),out.size())>0,"owned explosion draws near the board");
    // 2. Cast Cut*Anim binding on the owned scenes (Tut1Ron0 / Tut1Hermione0 authored values).
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census,start,yaw,challenge,FindQuestMap(27)->counts.challenge_scenes,true,true,UsesRetailDispatcherDelays(27)),"owned scenes load");
    std::vector<CharacterDraw> draws;
    std::int32_t ron=0,hermione=0,cutscene1=0;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(cls=="tut1.tut1ron")ron=a.actor_reference;
        if(cls=="tut1.tut1hermione")hermione=a.actor_reference;
        if(cls=="hpbase.cutscene"&&AsciiFold(a.object_name)=="cutscene1")cutscene1=a.actor_reference;
        if(cls!="tut1.tut1ron")continue;
        CharacterDraw d;d.actor_reference=a.actor_reference;
        for(const auto key:{"cutidleanim","cuttalkanim","cutwalkanim"})if(const auto n=SerializedName(a,key);!n.empty())d.clips[n].duration=1;
        Check(d.clips.contains("ongrounddizzy")&&d.clips.contains("ongroundtalk"),"owned Tut1Ron0 authors the on-ground cutscene loops");
        draws.push_back(d);
    }
    Check(ron&&hermione&&cutscene1,"owned Ron, Hermione and CutScene1");
    unsigned bound=0,ron_tracks=0;
    for(auto& [ref,scene]:challenge.scenes){bound+=BindChessCutAnims(scene,census,draws);
        for(const auto& t:scene.tracks)if(t.actor_reference==ron&&!t.camera){++ron_tracks;Check(t.idle_clip=="ongrounddizzy"&&t.talk_clip=="ongroundtalk","Ron's tracks idle dizzy and talk on the ground");}}
    Check(bound>=2&&ron_tracks>=2,"Ron's cut anims bind in the owned scenes");
    // 3. CutScene1 DUMMY track relays MusicStart -> Trigger ChessStartMusic (MusicEvent1).
    bool relay=false,cue=false;
    for(const auto& [ref,scene]:challenge.scenes)for(const auto& t:scene.tracks)for(const auto& line:t.commands){
        const auto l=AsciiFold(line);
        if(t.actor_reference==cutscene1&&l=="trigger chessstartmusic")relay=true;
        if(t.actor_reference==hermione&&l.starts_with("cue")&&l.find("musicstart")!=std::string::npos)cue=true;
    }
    Check(relay&&cue,"the DUMMY relay and Hermione's MusicStart cue are loaded");
    {auto graph=challenge.graph;(void)graph.DrainEffects();
     Check(graph.Dispatch("ChessStartMusic")&&std::ranges::any_of(graph.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::music;}),
           "Trigger ChessStartMusic reaches a MusicEvent");}
    // 4. ZoneInfo1 is the authored kill zone; the board and the start hall are not.
    zones::Query query;
    Check(query.Load(hpvr::wand::load_hp1_bsp_topology(package),census),"owned zones load");
    const auto& zone1=*std::ranges::find_if(census.actors,[](const auto& a){return AsciiFold(a.object_name)=="zoneinfo1";});
    Check(query.IsLethal({zone1.location_unreal.x,zone1.location_unreal.y,zone1.location_unreal.z}),"ZoneInfo1 kills");
    Check(!query.IsLethal({board_actor.location_unreal.x,board_actor.location_unreal.y,board_actor.location_unreal.z+40}),"the board is safe");
    // 5. Front assets: entry song, ChessStart/End music cues, Hermione's bump line.
    FrontAssets assets;
    Check(LoadFrontAssets(root,&assets,27),"owned map-27 front assets");
    Check(assets.level_music_index<assets.music.size()&&AsciiFold(assets.music[assets.level_music_index].object_name)=="js_quirrell2_mx",
          "the level opens on its LevelInfo.Song JS_Quirrell2_mx");
    std::set<std::string> songs;
    for(const auto& c:assets.music_cues)if(c.music_index>=0)songs.insert(AsciiFold(assets.music[static_cast<std::size_t>(c.music_index)].object_name));
    Check(songs.contains("js_chess_v3_mx")&&songs.contains("js_chess_end_mx"),"ChessStartMusic and ChessEndMusic resolve");
    const auto bump=std::ranges::find(assets.bump_speech,hermione,&FrontAssets::BumpSpeech::actor_reference);
    Check(bump!=assets.bump_speech.end()&&bump->lines.size()==1&&AsciiFold(bump->lines[0])=="146herm_ronchess27","Hermione's bump line is loaded");
    for(const auto* name:{"146Herm_RonTroll4","146Herm_RonChess1","146Herm_RonChess23","146Herm_RonChess24","146Herm_RonChess25",
        "146Herm_RonChess26","146Herm_RonChess27","BlankHermione3","EmotiveRon7"})
        Check(GameplayDialogueIndex(assets,name).has_value(),"every cutscene line of the map is loaded");
    for(const auto* name:{"chess_piece_move","chess_piece_explode","sword1","swordswipe6"})
        Check(GameplayDialogueIndex(assets,name).has_value(),"board sounds are loaded");
    std::cout<<"OWNED_CHESS_FIDELITY=PASS fx_classes="<<fx.runtime_classes.size()<<" trails="<<trails<<" cut_anims="<<bound
             <<" song="<<assets.music[assets.level_music_index].object_name<<" bump="<<bump->lines[0]<<'\n';
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestMarkers();
        TestCutAnims();
        TestWorldFxRuntime();
        if(argc>1)TestOwned(argv[1]);
        std::cout<<"CHESS_FIDELITY_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"CHESS_FIDELITY_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";
        return 1;
    }
}
