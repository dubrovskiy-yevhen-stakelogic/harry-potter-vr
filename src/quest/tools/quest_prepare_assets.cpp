// Installer-only CPU preparation. Input game files are always read-only.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include "hpvr/quest_lumos_challenge.h"
#include <iostream>
#include <iomanip>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "quest_prepare_inc_b.inl"
#include "quest_prepare_snare.inl"

namespace {
using namespace hpvr::quest;
namespace fs=std::filesystem;
bool Within(const fs::path& child,const fs::path& parent){
    auto c=child.begin();
    for(auto p=parent.begin();p!=parent.end();++p,++c)
        if(c==child.end()||AsciiFold(c->generic_string())!=AsciiFold(p->generic_string()))return false;
    return true;
}
void RejectRedirects(const fs::path& path){
    fs::path current;
    for(const auto& part:fs::absolute(path).lexically_normal()){
        current/=part;
#ifdef _WIN32
        const auto attributes=GetFileAttributesW(current.c_str());
        if(attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("preparation paths must not contain junctions or symbolic links");
#else
        if(fs::is_symlink(fs::symlink_status(current)))
            throw std::runtime_error("preparation paths must not contain symbolic links");
#endif
    }
}
#include "quest_prepare_hogfront2.inl"
#include "quest_prepare_hogfront3.inl"
// Lev3_DungeonB verify, kept out of Run() so its locals do not
// grow Run()'s stack frame (the frontend layout pass below runs deep).
#ifdef _MSC_VER
__declspec(noinline)
#endif
void VerifyDungeonB(const fs::path& root,const QuestMapDescriptor* map,unsigned map_id,const PreparedGeometry& candidate){
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
    hpvr_hp1_player_start_report start{};
    if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
        throw std::runtime_error("dungeon map player start is invalid");
    const float yaw=start.rotation_units[1]*kTau/65536;
    ChallengeRuntime challenge;
    if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,
        HasReturnBattle(map_id)||HasGroundsRuntime(map_id)||UsesSharedLevelExit(map_id),UsesSharedLevelExit(map_id),UsesRetailDispatcherDelays(map_id)))
        throw std::runtime_error("dungeon map scenes or event graph are incomplete");
    const auto layout=dungeonb::BuildLayout(census);
    dungeonb::Director director;
    if(!layout.ok||!director.Load(layout))throw std::runtime_error("dungeon map Baron layout rejected: "+layout.error);
    director.SetStunSeconds(BaronStunSeconds(candidate.characters));
    const auto count_class=[&](std::string_view cls){return std::ranges::count_if(candidate.characters,[&](const auto& a){return AsciiFold(a.class_name)==cls;});};
    const auto barons=count_class("hub3.bloodybaron"),snapes=count_class("tut1.cutsnape"),gargoyles=count_class("harrypotter.gargoyle");
    const auto stars=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==3;});
    // Baron draws take the Director's poses (CharacterDraw offset, never colliding).
    auto cast=candidate.characters;
    const auto posed=ApplyBaronPoses(DungeonBFrame{start,yaw},director.Poses(),cast);
    bool exit_scene=false;
    for(const auto& [ref,scene]:challenge.scenes)if(ref==layout.exit.cutscene)exit_scene=true;
    if(layout.barons.size()!=2||barons!=2||posed!=2||layout.exit.next_stem!=map->next_stem||!exit_scene||
       stars!=static_cast<std::ptrdiff_t>(PlacedStarCount(map_id))||layout.pickups.size()!=2)
        throw std::runtime_error("dungeon map census differs from Lev3_DungeonB");
    auto graph=challenge.graph;
    if(!graph.Dispatch("removehousepoints"))throw std::runtime_error("dungeon exit points trigger rejected");
    bool points=false;for(const auto& e:graph.DrainEffects())points=director.Apply(e)||points;
    if(!points||director.Drain().house_points!=layout.exit.house_points)throw std::runtime_error("dungeon exit points do not reach the Director");
    std::cout<<"PREPARED_DUNGEONB=PASS scenes="<<challenge.scenes.size()<<" barons="<<barons<<" snape="<<snapes
        <<" gargoyles="<<gargoyles<<" stars="<<stars<<" pickups="<<layout.pickups.size()<<" proximity="<<layout.proximity_triggers.size()
        <<" pain_zones="<<layout.pain_zones.size()<<" movers="<<candidate.doors.size()<<" exit="<<layout.exit.next_stem
        <<" exit_points="<<layout.exit.house_points<<" stun="<<BaronStunSeconds(candidate.characters)<<'\n';
}
int Run(std::vector<fs::path> args){
    std::cout<<std::unitbuf;  // keep verify lines when a check crashes
    // Release contract probe: the maps this tool build cooks without
    // --developer. The player packager declares exactly these as release mapIds and the
    // installer refuses a manifest that claims more (tools/release/INSTALL-HPVR.ps1).
    if(args.size()==2&&args[1]=="--shipped-maps"){
        std::string list;
        for(const auto& map:kQuestMaps)if(map.shipped)list+=(list.empty()?"":",")+std::to_string(map.id);
        std::cout<<"SHIPPED_MAPS="<<list<<"\nCAMPAIGN_SHIPPED="<<(kShipFullCampaign?1:0)<<'\n';
        return 0;
    }
    // --developer admits kMapDeveloperPreview rows (Lev2_Inc_A) for development
    // cooks; release installers never pass it, so they keep the shipped set.
    if(const auto developer=std::ranges::find(args,fs::path("--developer"));developer!=args.end()){
        args.erase(developer);SetDeveloperQuestMaps(true);
    }
    if(args.size()!=6&&args.size()!=7){
        std::cerr<<"usage: hpvr_quest_prepare_assets <owned-root> --output <private-output-outside-root> --map <id> [--verify] [--developer]\n";
        return 2;
    }
    try{
        const auto map_argument=args[5].string();
        const auto map=std::ranges::find_if(kQuestMaps,[&](const auto& item){return std::to_string(item.id)==map_argument;});
        if(args[2]!="--output"||args[4]!="--map"||
            map==kQuestMaps.end()||!IsReachableQuestMap(map->id)||(args.size()==7&&args[6]!="--verify"))
            throw std::runtime_error("invalid preparation arguments");
        RejectRedirects(args[1]);RejectRedirects(args[3]);
        const auto root=fs::canonical(args[1]);
        const auto output=fs::weakly_canonical(fs::absolute(args[3]));
        if(!fs::is_directory(root)||output==output.root_path()||Within(output,root)||Within(root,output))
            throw std::runtime_error("output must be a dedicated private folder outside the input game tree");
        const unsigned map_id=map->id;
        const auto path=output/("map-"+std::to_string(map_id)+".hpvc");
        RejectRedirects(path);
        const bool verify=args.size()==7;
        if(!verify&&fs::exists(path))throw std::runtime_error("prepared file already exists; use a new output folder");
        const auto began=std::chrono::steady_clock::now();
        std::uint64_t payload_digest=0; // compact payload must decode bit-identically
        const auto elapsed=[&]{return std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();};
        hpvr::wand::Hp1PackageReadScope package_reads;
        const auto fingerprint=cache::ComputeSourceFingerprint(root,map_id);
        const auto fingerprint_seconds=elapsed();
        if(!verify){
            const auto package=root/map->package_path;
            hpvr_hp1_player_start_report start{};
            if(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)!=HPVR_HP1_PROFILE_OK||
                start.status!=HPVR_HP1_PROFILE_OK||start.abi_version!=HPVR_HP1_PLAYER_START_ABI_VERSION||
                !start.location_serialized||!UprightPlayerStart(start))
                throw std::runtime_error("owned player start is invalid");
            const float yaw=static_cast<float>(start.rotation_units[1])*kTau/65536.0F;
            WorldMetadata world;
            if(!LoadWorldMetadata(root,package,start,yaw,&world))throw std::runtime_error("owned scene metadata could not be loaded");
            PreparedGeometry geometry;
            if(!PrepareGeometryFromOwnedData(root,map_id,start,yaw,world,geometry,[&](const char* stage){
                std::cout<<"PREPARE_STAGE="<<stage<<" map="<<map_id<<" seconds="<<elapsed()<<std::endl;
            }))throw std::runtime_error("owned scene preparation failed");
            std::string layout_error;
            if(!ValidatePreparedGeometry(geometry,&layout_error))
                throw std::runtime_error("prepared scene layout is invalid: "+layout_error);
            if(cache::ComputeSourceFingerprint(root,map_id)!=fingerprint)
                throw std::runtime_error("input game files changed during preparation");
            const auto prepared_at=elapsed();
            cache::Writer writer(path,map_id,fingerprint);
            WritePreparedGeometry(writer,geometry);writer.Finish();
            payload_digest=PreparedPayloadDigest(geometry);
            std::cout<<"PREPARE_WRITE=PASS map="<<map_id<<" vertices="<<geometry.vertices.size()
                <<" layers="<<geometry.texture_layers<<" prepare_seconds="<<prepared_at
                <<" write_seconds="<<elapsed()-prepared_at<<std::endl;
        }
        // Free preparation arrays before the independent streamed read-back.
        const auto read_at=elapsed();
        cache::Reader reader(path,map_id,fingerprint);
        auto candidate=ReadPreparedGeometry(reader,verify?prepared_codec::kMaxFrontendVertexReserve+((HasGnomes(map_id)||HasGroundsRuntime(map_id))?kPreparedGnomeVertexReserve:0):0);reader.Finish();
        if(!ValidatePreparedGeometry(candidate))throw std::runtime_error("prepared read-back layout is invalid");
        if(!verify){ // lossless proof for every fresh cook
            if(PreparedPayloadDigest(candidate)!=payload_digest)throw std::runtime_error("compact cook payload did not decode bit-identically");
            std::cout<<"PREPARED_COMPACT=PASS map="<<map_id<<" bytes="<<fs::file_size(path)<<" lossless=YES"<<std::endl;
        }
        const auto read_seconds=elapsed()-read_at;
        if(verify){
            {
                const auto actors=hpvr::wand::build_hp1_character_manifest(root,root/map->package_path,0,{},true);
                if(actors.status!=hpvr::wand::Hp1ProfileStatus::ok)throw std::runtime_error("prop style manifest rejected");
                unsigned masked_props=0,foliage=0;std::set<std::uint32_t> checked_layers;
                std::size_t transparent=0,opaque=0;
                for(const auto& actor:actors.actors)if(actor.render_style==2){
                    const auto prop=std::ranges::find(candidate.challenge_props,actor.actor_reference,&ChallengeProp::reference);
                    if(prop==candidate.challenge_props.end())continue;
                    ++masked_props;const bool plant=prop->name.find("treesprite")!=std::string::npos||prop->name.find("bushsprite")!=std::string::npos||prop->name=="hprops.firtree";
                    if(plant)++foliage;
                    for(std::size_t i=prop->first;i<prop->first+prop->count;++i){
                        const auto& v=candidate.vertices[i];
                        if(!(v.polygon_flags&2U))throw std::runtime_error("authored masked prop is opaque: "+prop->name+" actor="+std::to_string(actor.actor_reference));
                        if(!checked_layers.insert(v.texture_layer).second)continue;
                        std::size_t holes=0,solid=0;
                        for(std::size_t p=0;p<256*256;++p){const auto alpha=candidate.textures[(std::size_t(v.texture_layer)*256*256+p)*4+3];holes+=alpha==0;solid+=alpha==255;}
                        if(plant&&(!holes||!solid))throw std::runtime_error("foliage texture has no cutout or no solid pixels");
                        transparent+=holes;opaque+=solid;
                    }
                }
                if(map_id==kHogwartsGroundsMapId&&foliage<30)throw std::runtime_error("grounds foliage regression census incomplete");
                // 13 BushSprite01 + 11 TreeSprite01 + 5 FirTree.
                if(map_id==kHogwartsFront2MapId&&foliage<29)throw std::runtime_error("hogfront2 foliage census incomplete");
                if(map_id==kHogwartsFront3MapId&&foliage<kHogFront3Foliage)throw std::runtime_error("hogfront3 foliage census incomplete");
                std::cout<<"PREPARED_PROP_MASKS=PASS actors="<<masked_props<<" foliage="<<foliage<<" layers="<<checked_layers.size()<<" transparent="<<transparent<<" opaque="<<opaque<<'\n';
            }
            if(!RestorePickupCardIds(hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path),candidate.beans))
                throw std::runtime_error("wizard card collection IDs could not be restored");
            std::uint32_t card_mask=0;
            for(const auto& pickup:candidate.beans)if(pickup.kind==4)card_mask|=campaign::CardMask(pickup.card_id);
            // The cooked collectible cards are exactly the database's pickups for this map.
            // Every row must match exactly.
            const auto database_mask=cards::MapPickupCardMask(map_id);
            if(card_mask!=database_mask)
                throw std::runtime_error("wizard card collection differs from the card database for map "+std::to_string(map_id)+
                    " (cooked mask "+std::to_string(card_mask)+", database "+std::to_string(cards::MapPickupCardMask(map_id))+")");
            std::cout<<"PREPARED_CARD_IDS=PASS mask="<<card_mask<<'\n';
            std::cout<<"PREPARED_BEAN_TOTAL="<<std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==0;})<<'\n';
            if(map_id==kHogwartsGroundsMapId){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0)
                    throw std::runtime_error("grounds player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                GridVisualRestoreStats grids;
                if(!RestorePreparedGridVisuals(candidate,root,root/map->package_path,census,&grids))throw std::runtime_error("grounds grid visuals rejected");
                const auto gnomes=RestorePreparedGnomeClips(candidate,root);
                if(!gnomes.valid||gnomes.actors!=3)throw std::runtime_error("grounds gnome clips rejected");
                const auto dark=hpvr::wand::repair_hp1_bsp_dark_lightmaps(root/map->package_path,kMaximumTriangles,candidate.decoded_lightmaps,
                    candidate.lightmap_width,candidate.lightmap_height,candidate.lightmaps);
                const auto orientation=RestorePreparedPropOrientations(candidate);
                if(dark.status!=hpvr::wand::Hp1ProfileStatus::ok||!orientation.valid)throw std::runtime_error("grounds lighting or prop orientation rejected");
                if(!RestoreCardGroundClearance(candidate.vertices,candidate.beans,candidate.collision))throw std::runtime_error("grounds card clearance rejected");
                std::cout<<"PREPARED_GROUNDS_RUNTIME=PASS gnomes="<<gnomes.actors<<" restored_clips="<<gnomes.clips<<" oriented_props="<<orientation.props<<'\n';
                ChallengeRuntime challenge;GroundsRuntime grounds;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,6,true)||
                   !LoadGroundsMetadata(census,start,yaw,candidate.characters,candidate.collision,grounds))
                    throw std::runtime_error("grounds scenes, patrols or enemies are incomplete");
                // No CheckGroundsPauseClips on shipped map 5: PatrolPoint8's talk_neg is not
                // on walker 2733's mesh and the runtime falls back to breathe (VerifyHogFront2/3 check maps 8/10).
                if(candidate.doors.size()!=65||grounds.sale.harry_actor!=277||grounds.sale.opening_scene!=2272||
                   grounds.sale.merchant!=751||grounds.sale.sale_scene!="wizardcardcut"||
                   card_mask!=cards::MapPickupCardMask(kHogwartsGroundsMapId))
                    throw std::runtime_error("grounds actors or rewards differ from owned map");
                BindGroundsScripts(challenge,census);
                CharmsRuntime charms;
                if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices,false)||charms.blocks.size()!=1)
                    throw std::runtime_error("grounds Wingardium block is incomplete");
                for(const auto& [tag,ref]:std::array<std::pair<const char*,int>,2>{{{"ssdplat",2185},{"opendamnyou",3224}}}){
                    auto event_graph=challenge.graph;if(!event_graph.Dispatch(tag))throw std::runtime_error("grounds platform trigger rejected");
                    const auto effects=event_graph.DrainEffects();
                    if(std::ranges::none_of(effects,[&](const auto& e){return e.actor_reference==ref&&e.kind==MapEventKind::mover_trigger;}))
                        throw std::runtime_error("grounds gradual platform does not receive its authored alias");
                    auto doors=candidate.doors;auto door=std::ranges::find(doors,ref,&DoorDraw::actor_reference);
                    if(door==doors.end()||door->motion.count!=2)throw std::runtime_error("grounds platform keys differ");
                    door->opening=true;door->motion.seconds=door->open_seconds;
                    if(!movers::Start(door->motion,true))throw std::runtime_error("grounds platform cannot open");
                    const auto& scene=challenge.scenes.at(ref==2185?1713:3696);
                    CutsceneTrack fred;fred.actor_reference=751;
                    if(GroundsCrossingDelay(scene,fred,doors)<door->open_seconds)throw std::runtime_error("twins cross before platform opens");
                    (void)movers::Advance(door->motion,door->open_seconds+.1F);
                    if(GroundsCrossingDelay(scene,fred,doors)!=0)throw std::runtime_error("twins remain blocked after platform opens");
                    door->opening=false;door->motion.seconds=door->close_seconds;
                    if(!movers::Start(door->motion,false))throw std::runtime_error("grounds platform cannot close");
                    (void)movers::Advance(door->motion,door->close_seconds+.1F);
                    if(door->motion.current!=0||door->motion.moving)throw std::runtime_error("grounds platform fails to return");
                }
                std::cout<<"PREPARED_GROUNDS_PLATFORMS=PASS aliases=2 open_before_crossing=YES close_after_exit=YES\n";
                {
                    auto actors=candidate.characters;auto scene=challenge.scenes.at(1713);auto collision=candidate.collision;
                    auto platform=*std::ranges::find(candidate.doors,2185,&DoorDraw::actor_reference);
                    std::vector<GpuVertex> mesh(candidate.vertices.begin()+platform.first_vertex,candidate.vertices.begin()+platform.first_vertex+platform.vertex_count);
                    const auto solid=BuildCollisionTriangles(mesh,mesh.size());collision.insert(collision.end(),solid.begin(),solid.end());
                    for(auto& track:scene.tracks)for(const auto& actor:actors)if(actor.actor_reference==track.actor_reference)track.position=actor.base_origin;
                    GroundCutsceneCast(scene,actors,collision);const auto initial=actors;
                    platform.opening=true;platform.motion.seconds=platform.open_seconds;(void)movers::Start(platform.motion,true);
                    unsigned carried=0;
                    for(unsigned step=0;step<900&&platform.motion.moving;++step){const auto old=platform.motion.pose;(void)movers::Advance(platform.motion,1.F/90);
                        carried+=TransportGroundsRiders(platform,old,solid,actors,scene);}
                    for(int ref:{751,762}){
                        const auto before=std::ranges::find(initial,ref,&CharacterDraw::actor_reference);const auto after=std::ranges::find(actors,ref,&CharacterDraw::actor_reference);
                        const float rise=after->cutscene_offset[1]-before->cutscene_offset[1];
                        if(std::abs(rise-3.68F)>.01F)throw std::runtime_error("grounds twin does not ride platform: "+std::to_string(ref)+" rise="+std::to_string(rise));
                    }
                    std::cout<<"PREPARED_GROUNDS_RIDERS=PASS twins=2 rise_m=3.68 contacts="<<carried<<'\n';
                }
                unsigned chests=0,rewards=0;
                for(const auto& prop:candidate.challenge_props)if(chest::IsChest(prop.name)){
                    ++chests;if(!prop.spell_target||!prop.animation_frames||!prop.settled_frames)throw std::runtime_error("grounds chest animation missing");
                    for(auto bean:candidate.beans)if(bean.source_actor==prop.reference){
                        ++rewards;PrepareChallengeBeanEmission(bean,prop,candidate.collision);
                        if(bean.emission_points<2||!std::ranges::all_of(bean.position,[](float f){return std::isfinite(f);}))
                            throw std::runtime_error("grounds chest reward has no valid flight path");
                        float floor=0;if(!FindPropGroundBelow(candidate.collision,bean.position,&floor))throw std::runtime_error("grounds chest reward has no supporting floor");
                        for(float scale:{0.F,1.F,2.F,3.F})if(bean.kind==4&&CardRenderHeight(bean,bean.position[1],scale)+scale*bean.card_min_y<floor+.11F)
                            throw std::runtime_error("grounds card sinks through floor during pickup");
                    }
                }
                // five placed frogs and one in each of the six chests that author a frog slot.
                if(chests!=11||std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==1;})!=11)
                    throw std::runtime_error("grounds chest or frog count differs");
                for(const auto& [ref,scene]:challenge.scenes){
                    std::set<std::string> cues,waits;
                    for(const auto& track:scene.tracks){
                        const auto actor=std::ranges::find(candidate.characters,track.actor_reference,&CharacterDraw::actor_reference);
                        for(const auto& line:track.commands){
                            std::istringstream in(line);std::string op,arg;in>>op;std::getline(in,arg);op=AsciiFold(op);
                            const auto first=arg.find_first_not_of(' ');arg=first==std::string::npos?"":AsciiFold(arg.substr(first));
                            if(op=="cue")cues.insert(arg);if(op=="waitfor")waits.insert(arg);
                            if(op=="animate"&&actor!=candidate.characters.end()&&!actor->clips.contains(arg))
                                throw std::runtime_error("grounds missing animation "+line+" actor="+std::to_string(track.actor_reference));
                            if(op=="moveto"&&!track.camera&&actor!=candidate.characters.end()&&!track.walk_clip.empty()&&!actor->clips.contains(track.walk_clip))
                                throw std::runtime_error("grounds instance walk clip missing");
                        }
                    }
                    for(const auto& wait:waits)if(!cues.contains(wait))throw std::runtime_error("grounds wait has no cue: "+wait);
                }
                auto patrol=grounds;auto cast=candidate.characters;auto graph=challenge.graph;
                for(unsigned frame=0;frame<900;++frame)(void)AdvanceGrounds(patrol,cast,graph,candidate.collision,{1000,1000,1000},1.F/90,false,0);
                unsigned moving=0;
                for(const auto& walker:grounds.walkers)if(walker.initial_active){
                    const auto before=std::ranges::find(candidate.characters,walker.actor,&CharacterDraw::actor_reference);
                    const auto after=std::ranges::find(cast,walker.actor,&CharacterDraw::actor_reference);
                    const auto delta=SubtractVector(after->cutscene_offset,before->cutscene_offset);
                    std::cout<<"GROUNDS_PATROL actor="<<walker.actor<<" distance="<<std::sqrt(DotVector(delta,delta))<<'\n';
                    if(DotVector(delta,delta)<.0001F)throw std::runtime_error("grounds initial patrol cannot leave its spawn");++moving;
                }
                for(const auto& [ref,route]:grounds.reroutes){
                    auto g=challenge.graph;if(!g.Dispatch("snailgate1"))throw std::runtime_error("snail gate event rejected");
                    bool delivered=false;for(const auto& event:g.DrainEffects())if(event.actor_reference==ref&&event.kind==MapEventKind::actor_trigger)delivered=TriggerGroundsPatrol(patrol,ref);
                    if(!delivered||patrol.points.at(route.first).next!=route.second)throw std::runtime_error("snail gate does not update patrol graph");
                }
                std::cout<<"PREPARED_GROUNDS_GAMEPLAY=PASS chests="<<chests<<" chest_rewards="<<rewards<<" blocks=1 initial_patrols="<<moving<<" script_cues=RESOLVED\n";
                auto restored=grounds;
                if(!RestoreGrounds(restored,SaveGrounds(grounds))||SaveGrounds(restored)!=SaveGrounds(grounds))
                    throw std::runtime_error("grounds checkpoint round trip failed");
                std::cout<<"PREPARED_GROUNDS=PASS scenes="<<challenge.scenes.size()<<" movers="<<candidate.doors.size()
                    <<" walkers="<<grounds.walkers.size()<<" plants="<<grounds.plants.size()<<" points="<<grounds.points.size()<<'\n';
            }
            if(HasFluffyBoss(map_id)){ // Lev5_fluffy campaign row
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("fluffy map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,UsesSharedLevelExit(map_id),
                    UsesSharedLevelExit(map_id),UsesRetailDispatcherDelays(map_id)))
                    throw std::runtime_error("fluffy map scenes or event graph are incomplete");
                FluffySceneRuntime fluffy;
                if(!ConfigureFluffyScene(census,start,yaw,candidate.characters,1,fluffy)){
                    std::size_t sockets=0;for(const auto& c:candidate.characters)if(AsciiFold(c.class_name)=="hub5.fluffy")sockets=c.bone_sockets.size();
                    throw std::runtime_error("fluffy encounter rejected (head sockets="+std::to_string(sockets)+")");
                }
                const auto& level=fluffy.level.level;
                const auto draw=std::ranges::find(candidate.characters,level.fluffy_actor,&CharacterDraw::actor_reference);
                const auto harry=std::ranges::find(candidate.characters,level.harry_actor,&CharacterDraw::actor_reference);
                if(draw==candidate.characters.end()||harry==candidate.characters.end()||!harry->player||level.harry_actor!=QuestHarryActor(map_id))
                    throw std::runtime_error("fluffy or HarryL502 is not cooked as cast/player");
                for(const auto* clip:{"bodybreath","fullatttackmid","fullfall","fullonground","fullblink"})
                    if(!draw->clips.contains(clip))throw std::runtime_error(std::string("Fluffy clip missing: ")+clip);
                std::vector<CollisionTriangle> fence;
                const auto blockers=AppendFluffyBlockers(fluffy,fence);
                bool exit_found=false;
                for(const auto& [ref,scene]:challenge.scenes)for(const auto& track:scene.tracks)for(const auto& command:track.commands)
                    if(AsciiFold(command).starts_with("changelevel")&&QuestLevelStem(command.substr(command.find(' ')+1))==map->next_stem)exit_found=true;
                const auto sleep=challenge.graph.Find(level.sleep_cutscene);
                const auto encounter=challenge.graph.Find(level.encounter.actor);
                if(challenge.scenes.size()!=7||blockers!=5||fence.size()!=60||!exit_found||!sleep||!encounter||
                   level.exit_stem!=map->next_stem||level.trapdoors.size()!=2||level.doors.size()!=2)
                    throw std::runtime_error("fluffy map census differs from Lev5_fluffy");
                auto restored=fluffy;
                if(!fluffy_level::Restore(restored.level,fluffy_level::Serialize(fluffy.level))||
                   fluffy_level::Serialize(restored.level)!=fluffy_level::Serialize(fluffy.level))
                    throw std::runtime_error("fluffy checkpoint round trip failed");
                if(!fluffy.heads_from_bones)throw std::runtime_error("fluffy head sockets Dummy18/09/22 missing");
                for(unsigned h=0;h<fluffy::kHeads;++h){ // the real fence must leave each bone-placed head lullable
                    const auto& boss=level.boss;const auto p=fluffy::ProjectedHead(boss,h);const auto fw=fluffy::Forward(boss);
                    const auto spot=fluffy_level::ResolvePlayer(level.blockers,{p[0]+fw[0]*200,p[1]+fw[1]*200,boss.location[2]},15,40);
                    if(fluffy::ClosestHead(boss,spot)!=h||!fluffy::AttackableByHead(boss,h,spot))
                        throw std::runtime_error("fluffy head "+std::to_string(h)+" is not lullable from behind the fence");
                }
                // Head channels from the cooked load-pose bones (body local forward/right/up uu): evidence, not constants.
                std::cout<<"PREPARED_FLUFFY_HEADS=PASS source=BonePos(Dummy18,Dummy09,Dummy22)";
                for(unsigned h=0;h<fluffy::kHeads;++h){const auto& o=level.boss.head_offsets[h];
                    std::cout<<' '<<"LMR"[h]<<'='<<std::fixed<<std::setprecision(1)<<o[0]<<','<<o[1]<<','<<o[2];}
                std::cout<<std::defaultfloat<<std::setprecision(6)<<'\n';
                { // WoodChest0 iNumberOfBeans=3: EjectedObjects WCPlumpton, ChocolateFrog, ChocolateFrog (no beans).
                    std::int32_t chest=0;for(const auto& a:census.actors)if(AsciiFold(a.qualified_class_name)=="hprops.woodchest")chest=a.actor_reference;
                    unsigned cards=0,frogs=0,beans=0;
                    for(const auto& b:candidate.beans)if(chest&&b.source_actor==chest){cards+=b.kind==4;frogs+=b.kind==1;beans+=b.kind==0;}
                    if(!chest||cards!=1||frogs!=2||beans!=0)throw std::runtime_error("fluffy WoodChest0 rewards differ from retail (cards="+
                        std::to_string(cards)+" frogs="+std::to_string(frogs)+" beans="+std::to_string(beans)+")");
                    std::cout<<"PREPARED_FLUFFY_CHEST=PASS chest="<<chest<<" cards="<<cards<<" frogs="<<frogs<<" beans="<<beans<<'\n';
                }
                std::cout<<"PREPARED_FLUFFY=PASS scenes="<<challenge.scenes.size()<<" fluffy="<<level.fluffy_actor<<" harry="<<level.harry_actor
                    <<" fluffy_clips="<<draw->clips.size()<<" blockers="<<blockers<<" trapdoors="<<level.trapdoors.size()<<" doors="<<level.doors.size()
                    <<" exit="<<level.exit_stem<<" movers="<<candidate.doors.size()<<" characters="<<candidate.characters.size()<<std::endl;
            }
            if(HasSnareRoom(map_id))VerifyPreparedSnare(root,*map,candidate); // row 25 read-back
            // row 7 has its own read-back; the block below stays Lev2_Inc_A's.
            if(QuestLevelStem(map->package_path)==inc_b::kStem)VerifyPreparedIncB(root,*map,candidate,card_mask);
            else if(HasCreatureRuntime(map_id)&&!HasFire1Runtime(map_id)&&!HasLumosSpell(map_id)){  // Inc_A checks only; Lev3_Lumos has its own block below
                // Lev2_Inc_A campaign row: the runtime metadata the Quest loader builds from this cook and the
                // owned level.
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("creature map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                const auto gnomes=RestorePreparedGnomeClips(candidate,root);
                if(!gnomes.valid)throw std::runtime_error(std::string("creature map gnome clips rejected: ")+gnomes.error);
                ChallengeRuntime challenge;CharmsRuntime charms;CreatureRuntime creatures;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,false,true,true))
                    throw std::runtime_error("creature map scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices,HasWalkingSpellLesson(map_id),
                    map->counts.charms_blocks,charms::RequiredLessons(false))||!charms.lessons[static_cast<unsigned>(charms::Spell::incendio)].valid)
                    throw std::runtime_error("creature map Wingardium blocks or Incendio lesson are incomplete");
                if(!LoadCreatureMetadata(census,start,yaw,candidate.characters,LoadMoverAttachments(census),creatures))
                    throw std::runtime_error("creature map plants or creatures are incomplete");
                const auto stars=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==3;});
                const auto pounding=std::ranges::count_if(candidate.doors,[](const auto& d){return IsPoundingMover(d);});
                // Director census and the classmates.
                const auto& cc=creatures.census;
                const auto classmates=std::ranges::count_if(candidate.characters,[](const auto& a){const auto cls=AsciiFold(a.class_name);
                    return cls=="harrypotter.ronclass"||cls=="harrypotter.hermioneclass"||cls=="harrypotter.nevilleclass";});
                if(stars!=PlacedStarCount(map_id)||cc.snares.size()!=5||cc.bushes.size()!=30||cc.doxies.size()!=3||
                   creatures.tentacula()!=map->counts.grounds_plants||pounding!=3||classmates!=3)  // all three classmates cook
                    throw std::runtime_error("creature map census differs from Lev2_Inc_A");
                for(const auto& s:cc.snares){
                    const auto a=std::ranges::find(candidate.characters,s.actor,&CharacterDraw::actor_reference);
                    for(const auto* clip:{"extend","retract","hold","idle"})if(!a->clips.contains(clip))throw std::runtime_error("Devil's Snare clip missing");
                }
                for(const auto& d:cc.doxies){
                    const auto a=std::ranges::find(candidate.characters,d.actor,&CharacterDraw::actor_reference);
                    for(const auto* clip:{"hover","fly","spin"})if(!a->clips.contains(clip))throw std::runtime_error("doxie clip missing");
                }
                // 'wither' belongs to SpikyBushNoThorns' mesh, which is not cooked yet.
                const auto withers=std::ranges::count_if(cc.bushes,[&](const auto& b){
                    const auto a=std::ranges::find(candidate.characters,b.actor,&CharacterDraw::actor_reference);return a->clips.contains("wither");});
                std::cout<<"PREPARED_INC_A=PASS scenes="<<challenge.scenes.size()<<" blocks="<<charms.blocks.size()<<" lesson=INCENDIO stars="<<stars
                    <<" gnomes="<<gnomes.actors<<" snares=5 bushes=30 doxies=3 tentacula="<<creatures.tentacula()
                    <<" bush_wither_clips="<<withers<<" blockers="<<cc.blockers.size()<<" pound_movers="<<pounding<<" classmates="<<classmates<<" movers="<<candidate.doors.size()<<'\n';
            }
            if(map_id==kHogwartsFront2MapId)VerifyHogFront2(root,*map,candidate);
            if(map_id==kHogwartsFront3MapId)VerifyHogFront3(root,*map,candidate);
            // Lev2_Fire2 campaign row. Rebuilds what the Quest loader builds from this cook: census checks,
            // scenes/event graph, grounds snails/tentacula, Fire2Runtime creatures, chest cards, exit.
            if(map_id==fire2::kMapId){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                const auto audit=fire2::AuditCensus(census);
                if(!audit.ok)throw std::runtime_error("Forest Edge census audit failed: "+(audit.problems.empty()?std::string("?"):audit.problems.front()));
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("Forest Edge player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;GroundsRuntime grounds;Fire2Runtime creatures;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,false,true,true))
                    throw std::runtime_error("Forest Edge scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                if(!LoadGroundsMetadata(census,start,yaw,candidate.characters,candidate.collision,grounds,kFire2GroundsExpectations,map->harry_actor,false))
                    throw std::runtime_error("Forest Edge snails or tentacula are incomplete");
                if(!LoadFire2Metadata(census,start,yaw,candidate.characters,candidate.collision,creatures))
                    throw std::runtime_error("Forest Edge creatures are incomplete");
                const auto snails=std::ranges::count_if(grounds.walkers,[](const auto& w){return w.snail;});
                if(grounds.sale.harry_actor!=map->harry_actor||audit.exit_stem!=map->next_stem||
                   creatures.bushes.size()!=audit.spiky_bushes||creatures.doxies.size()!=audit.doxies||
                   creatures.crabs.size()!=audit.fire_crabs||creatures.logs.size()!=audit.roll_logs||
                   card_mask!=(campaign::CardMask(fire2::kCardBowmanWright)|campaign::CardMask(fire2::kCardHerpo)))
                    throw std::runtime_error("Forest Edge runtime differs from the census audit");
                for(const auto& d:creatures.doxies){
                    const auto a=std::ranges::find(candidate.characters,d.actor,&CharacterDraw::actor_reference);
                    for(const auto* clip:{"hover","hover_to_fly","fly"})if(!a->clips.contains(clip))throw std::runtime_error("Forest Edge doxie clip missing");
                }
                // kMapAuthoredMeshActors: the 7 HagridHutRock and 7 sklogMesh Light actors are cooked props.
                const auto mesh_actors=std::ranges::count_if(candidate.challenge_props,[](const auto& p){return p.name=="engine.light"||p.name=="hpmodels.hagridhutrock";});
                if(mesh_actors!=14)throw std::runtime_error("Forest Edge authored mesh actors are incomplete");
                std::cout<<"PREPARED_FIRE2=PASS scenes="<<challenge.scenes.size()<<" snails="<<snails<<" tentacula="<<grounds.plants.size()
                    <<" bushes="<<creatures.bushes.size()<<" doxies="<<creatures.doxies.size()<<" crabs="<<creatures.crabs.size()
                    <<" logs="<<creatures.logs.size()<<" card_mask="<<card_mask<<" exit="<<audit.exit_stem<<" harry="<<grounds.sale.harry_actor
                    <<" movers="<<candidate.doors.size()<<" mesh_actors="<<mesh_actors<<'\n';
            }
            // Lev2_fire1 campaign row: the metadata the Quest loader builds from this cook (challenge graph,
            // creature runtime, fire1::Level).
            if(HasFire1Runtime(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("fire1 player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;CreatureRuntime creatures;Fire1SceneRuntime fire1;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,true))
                    throw std::runtime_error("fire1 scenes or event graph are incomplete");
                const auto topology=hpvr::wand::load_hp1_bsp_topology(root/map->package_path);
                if(!challenge.zones.Load(topology,census))throw std::runtime_error("fire1 BSP zones rejected");
                if(!LoadCreatureMetadata(census,start,yaw,candidate.characters,LoadMoverAttachments(census),creatures))
                    throw std::runtime_error("fire1 tentacula, doxies or blockers are incomplete");
                if(!LoadFire1Scene(fire1,census,topology.zone_actor_references,{start.position_m[0],start.position_m[1],start.position_m[2]},yaw))
                    throw std::runtime_error("fire1 seeds, boulders, crabs or pain zones are incomplete");
                const auto& level=fire1.level;
                unsigned boulder_draws=0,crab_draws=0;
                for(const auto& b:level.boulders.boulders())
                    boulder_draws+=std::ranges::any_of(candidate.characters,[&](const auto& a){return a.actor_reference==b.actor;})?1U:0U;
                for(const auto& k:level.crabs.crabs()){
                    const auto a=std::ranges::find(candidate.characters,k.actor,&CharacterDraw::actor_reference);
                    if(a==candidate.characters.end())continue;
                    ++crab_draws;
                    for(const auto* clip:{"attack","flipover","idleonback","flipback"})if(!a->clips.contains(clip))
                        throw std::runtime_error(std::string("fire crab clip missing: ")+clip);
                }
                const auto exits=fire1::FindLevelExits(census);
                const bool exit_ok=exits.size()==1&&exits[0].stem==map->next_stem&&FindQuestMapByStem(exits[0].stem)!=nullptr;
                if(level.seeds.plants().size()!=7||level.boulders.boulders().size()!=6||level.crabs.crabs().size()!=2||
                   level.pain_zones.pain_count()<12||boulder_draws!=6||crab_draws!=2||!exit_ok||
                   creatures.tentacula()==0||creatures.census.doxies.size()!=3)
                    throw std::runtime_error("fire1 census differs from Lev2_fire1");
                // The bank carries the fire1 state as one quoted CHALLENGE_WORLD field.
                const auto saved=level.Save();auto restored=fire1;
                if(!restored.level.Restore(saved)||restored.level.Save()!=saved)throw std::runtime_error("fire1 checkpoint round trip failed");
                std::ostringstream bank;bank<<std::quoted(saved);std::istringstream back(bank.str());std::string field;back>>std::quoted(field);
                if(field!=saved)throw std::runtime_error("fire1 bank field does not round-trip");
                std::cout<<"PREPARED_FIRE1=PASS scenes="<<challenge.scenes.size()<<" plants="<<level.seeds.plants().size()
                    <<" seed_triggers="<<level.seeds.triggers().size()<<" boulders="<<level.boulders.boulders().size()<<" boulder_draws="<<boulder_draws
                    <<" crabs="<<level.crabs.crabs().size()<<" crab_draws="<<crab_draws<<" pain_zones="<<level.pain_zones.pain_count()
                    <<" mesh_swaps="<<level.meshes.swaps().size()<<" tentacula="<<creatures.tentacula()<<" doxies="<<creatures.census.doxies.size()
                    <<" blockers="<<creatures.census.blockers.size()<<" movers="<<candidate.doors.size()<<" exit="<<exits[0].stem<<'\n';
                // retail-visible actors: the 7 plants and the Norbert egg (single-frame
                // HPModels poses), the hut animals (pigs, goat), and Hagrid's EMOTE/SETIDLE clips.
                const auto drawn=[&](std::int32_t ref){return std::ranges::any_of(candidate.characters,[&](const auto& a){return a.actor_reference==ref;});};
                unsigned plant_draws=0,props=0,emote_clips=0;
                for(const auto& p:level.seeds.plants())plant_draws+=drawn(p.actor)?1U:0U;
                const CharacterDraw* hagrid=nullptr;
                for(const auto& a:candidate.characters)if(AsciiFold(a.class_name)=="hub2.h2hagrid")hagrid=&a;
                std::set<std::string> wanted;
                for(const auto& a:census.actors){
                    const auto cls=AsciiFold(a.qualified_class_name);
                    if((cls=="hub2.cutnorberteggshake"||cls=="hprops.flute"||cls=="harrypotter.pig"||cls=="harrypotter.goat")&&drawn(a.actor_reference))++props;
                    if(cls!="hpbase.cutscene")continue;
                    for(const auto& p:a.serialized_properties)if(p.text_value_serialized&&AsciiFold(p.name).starts_with("cast")){
                        const auto line=AsciiFold(p.text_value);const auto l=line.find('('),r=line.find(')');
                        if(line.starts_with("emote ")&&l!=std::string::npos&&r>l+1)wanted.insert(line.substr(l+1,r-l-1));
                    }
                }
                const auto hagrid_actor=hagrid?std::ranges::find(census.actors,hagrid->actor_reference,&hpvr::wand::Hp1ActorVisual::actor_reference):census.actors.end();
                if(hagrid_actor!=census.actors.end()){const auto table=emotes::CollectEmotes(*hagrid_actor);
                    for(const auto& name:wanted){const auto clip=emotes::TalkClip(table,name);
                        if(hagrid->clips.contains(GroundsClip(clip))||hagrid->clips.contains(GroundsClip(name)))++emote_clips;else std::cout<<"PREPARED_FIRE1_EMOTE_UNCOOKED emote="<<name<<" clip="<<clip<<'\n';}}
                if(plant_draws!=7||props<4||!hagrid||emote_clips<4||!hagrid->clips.contains("breathebento"))
                    throw std::runtime_error("fire1 plants, egg, animals or Hagrid emote clips are not drawn: plants="+std::to_string(plant_draws)+
                        " props="+std::to_string(props)+" emote_clips="+std::to_string(emote_clips)+"/"+std::to_string(wanted.size())+
                        " bento="+std::to_string(hagrid&&hagrid->clips.contains("breathebento")));
                std::cout<<"PREPARED_FIRE1_VISUALS=PASS plant_draws="<<plant_draws<<" props="<<props<<" hagrid_emote_clips="<<emote_clips<<"/"<<wanted.size()<<'\n';
            }
            // Snails-only grounds rows: the walkers the Quest loader builds
            // from this cook (cooked snail clips, PatrolPoint floors) and their bank field.
            if(HasGroundsSnails(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("snail row player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                GroundsRuntime grounds;
                if(!LoadGroundsSnails(map_id,census,start,yaw,candidate.characters,candidate.collision,grounds,map->harry_actor))
                    throw std::runtime_error("snail patrols are incomplete");
                unsigned patrolling=0;
                for(const auto& w:grounds.walkers){
                    const auto a=std::ranges::find(candidate.characters,w.actor,&CharacterDraw::actor_reference);
                    if(a==candidate.characters.end()||!a->clips.contains(w.walk))throw std::runtime_error("snail walk clip missing");
                    patrolling+=w.active?1U:0U;
                }
                const auto saved=SaveGrounds(grounds);auto restored=grounds;
                if(!RestoreGrounds(restored,saved)||SaveGrounds(restored)!=saved)throw std::runtime_error("snail checkpoint round trip failed");
                std::cout<<"PREPARED_GROUNDS_SNAILS=PASS map="<<map_id<<" snails="<<grounds.walkers.size()<<" patrolling="<<patrolling
                    <<" points="<<grounds.points.size()<<" plants="<<grounds.plants.size()<<'\n';
            }
            // Lev2_Quid1 campaign row. The match the Quest loader builds from this cook and the owned level,
            // plus a headless ideal-player run to the End cutscene.
            if(HasQuidditchMatch(map_id)&&map_id==quidditch::kQuidditchOneMapId){  // Lev2_Quid1 only; map 21 has its block below
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("quidditch map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                QuidditchRuntime quid;ChallengeRuntime challenge;
                if(!LoadQuidditchMatch(root,census,start,yaw,quid,map_id))throw std::runtime_error("quidditch match metadata rejected");
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,false,false,UsesRetailDispatcherDelays(map_id)))
                    throw std::runtime_error("quidditch cutscenes or event graph are incomplete");
                const auto intro=std::ranges::count_if(challenge.scenes,[](const auto& scene){return scene.second.play_on_load;});
                if(intro!=1)throw std::runtime_error("quidditch map must start exactly one level-load cutscene");
                const auto& m=*quid.metadata;
                if(m.players.size()!=8||m.bludgers.size()!=2||m.blockers.size()!=33||m.crowds.size()!=26||!m.comments.decoded_from_class)
                    throw std::runtime_error("quidditch census differs from Lev2_Quid1");
                // Draws the match poses: Snitch, both Bludgers, the Quaffle(s) and the 8 players.
                std::vector<std::int32_t> pawns{m.snitch.actor_reference};
                for(const auto& b:m.bludgers)pawns.push_back(b.actor_reference);
                for(const auto& q:m.quaffles)pawns.push_back(q.actor_reference);
                for(const auto& pl:m.players)pawns.push_back(pl.actor_reference);
                const auto drawn=std::ranges::count_if(pawns,[&](std::int32_t ref){
                    return std::ranges::any_of(candidate.characters,[&](const auto& draw){return draw.actor_reference==ref;});});
                // Headless ideal player (same as the owned quid_match test).
                quidditch::Match match(m,quid.duration);
                (void)match.Begin();
                for(int i=0;i<3;++i)(void)match.OnEvent("GameReferee");
                bool ended=false;
                quidditch::MatchInput input;input.delta_seconds=1.0F/72.0F;
                while(match.level_time()<300&&!ended){
                    input.head_position=match.harry_position();
                    const auto to=quidditch::Sub(match.snitch().position(),match.harry_position());
                    input.head_forward=quidditch::Normalize(to);input.aim_forward=input.head_forward;
                    const float distance=quidditch::Length(to);
                    input.boost=distance>200;input.brake=distance<100;
                    input.palm_valid=true;input.palm_position=match.snitch_render_position();
                    input.grab_pressed=match.referee().state()==quidditch::RefereeState::Catch&&match.catch_bar().target<40;
                    for(const auto& e:match.Tick(input)){
                        if(e.kind==quidditch::MatchEventKind::TriggerEvent&&e.name=="End")ended=true;
                        if(e.kind==quidditch::MatchEventKind::RestartMatch)throw std::runtime_error("headless ideal quidditch match restarted");
                    }
                }
                if(!ended)throw std::runtime_error("headless ideal quidditch match did not reach the End cutscene");
                // The match's TriggerEvent End must reach CutScene1 through the
                // event graph (AdvanceQuidditch drains it), and that scene must
                // carry the ChangeLevel that ends the map.
                if(!challenge.graph.Dispatch("end"))throw std::runtime_error("quidditch event graph has no End receiver");
                std::int32_t end_scene=0;
                for(unsigned pass=0;pass<16&&!end_scene;++pass){
                    const auto effects=challenge.graph.DrainEffects();if(effects.empty())break;
                    for(const auto& e:effects)if(e.kind==MapEventKind::cutscene_start){
                        const auto found=challenge.scenes.find(e.actor_reference);
                        if(found!=challenge.scenes.end()&&!found->second.play_on_load)end_scene=e.actor_reference;
                    }
                }
                if(!end_scene)throw std::runtime_error("quidditch End does not start a non-intro cutscene");
                const auto& end_tracks=challenge.scenes.at(end_scene).tracks;
                const bool change_level=std::ranges::any_of(end_tracks,[](const auto& track){
                    return std::ranges::any_of(track.commands,[](const std::string& line){
                        return AsciiFold(line.substr(0,line.find(' ')))=="changelevel";});});
                if(!change_level)throw std::runtime_error("quidditch End cutscene has no ChangeLevel");
                std::cout<<"PREPARED_QUID1=PASS scenes="<<challenge.scenes.size()<<" intro=1 paths="<<m.paths.size()<<" players="<<m.players.size()
                    <<" bludgers="<<m.bludgers.size()<<" quaffles="<<m.quaffles.size()<<" blockers="<<m.blockers.size()<<" crowds="<<m.crowds.size()
                    <<" goals="<<m.goals.size()<<" comments=DECODED pawn_draws="<<drawn<<"/"<<pawns.size()<<" movers="<<candidate.doors.size()
                    <<" ideal_match=END end_scene="<<end_scene<<" end_changelevel=1\n";
            }
            // Lev3_Intro campaign row. Rebuilds what the Quest loader builds from this cook and the owned
            // level, the way map 6's block does.
            if(map_id==kLev3IntroMapId){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("Lev3_Intro player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                const auto gnomes=RestorePreparedGnomeClips(candidate,root);
                if(!gnomes.valid)throw std::runtime_error(std::string("Lev3_Intro gnome clips rejected: ")+gnomes.error);
                ChallengeRuntime challenge;CharmsRuntime charms;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,true))
                    throw std::runtime_error("Lev3_Intro scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices,HasWalkingSpellLesson(map_id),
                    map->counts.charms_blocks,charms::kLumosLessons)||!charms.lessons[static_cast<unsigned>(charms::Spell::lumos)].valid)
                    throw std::runtime_error("Lev3_Intro Lumos lesson is incomplete");
                const auto& lesson=charms.lessons[static_cast<unsigned>(charms::Spell::lumos)];
                const auto zones_before=challenge.spatial.size();
                Lev3IntroRuntime runtime;
                if(!LoadLev3IntroRuntime(census,challenge,candidate.doors,&runtime))
                    throw std::runtime_error("Lev3_Intro story census is incomplete");
                if(runtime.touch_suppressed.size()<6||std::ranges::any_of(challenge.spatial,[](const auto& z){return z.name=="engine.trigger"&&z.event=="dada1";}))
                    throw std::runtime_error("Lev3_Intro inert triggers keep touch volumes");
                const auto* exit=runtime.census.Scene(runtime.census.exit);
                if(!exit||exit->change_level!=QuestLevelStem(map->next_stem)||exit->tag!=AsciiFold(lesson.event))
                    throw std::runtime_error("Lev3_Intro exit is not the lesson Event's ChangeLevel to the table exit");
                const auto teacher=std::ranges::find(candidate.characters,lesson.teacher_reference,&CharacterDraw::actor_reference);
                if(teacher==candidate.characters.end())throw std::runtime_error("Lev3_Intro lesson teacher is not cooked");
                const auto merchant=std::ranges::find(candidate.characters,runtime.merchant,&CharacterDraw::actor_reference);
                if(merchant==candidate.characters.end())throw std::runtime_error("Lev3_Intro merchant is not cooked");
                // CutScene5's CutSnape (limp walk, Look_Around) and Quirrell's
                // TeacherDrawsSpell 'Lumos' are cooked; harry0 is the arrival spawn.
                const auto snape=std::ranges::find_if(candidate.characters,[](const auto& c){return AsciiFold(c.class_name)=="tut1.cutsnape";});
                if(snape==candidate.characters.end()||!snape->clips.contains("look_around")||!snape->clips.contains("limp"))
                    throw std::runtime_error("Lev3_Intro CutScene5 Snape is not cooked with limp and look_around");
                if(!teacher->clips.contains("lumos"))throw std::runtime_error("Lev3_Intro Quirrell has no Lumos demonstration clip");
                if(!Lev3IntroPlacedSpawn(runtime.census,candidate.characters,yaw).valid)throw std::runtime_error("Lev3_Intro harry0 spawn is not cooked");
                std::cout<<"PREPARED_LEV3_INTRO_W7=PASS snape="<<snape->object_name<<" snape_clips="<<snape->clips.size()
                    <<" teacher_clip=lumos spawn=harry0\n";
                std::cout<<"PREPARED_LEV3_INTRO=PASS scenes="<<challenge.scenes.size()<<" lesson=LUMOS draw="<<lesson.draw_seconds
                    <<" marks="<<lesson.pass_marks[0]<<'/'<<lesson.pass_marks[1]<<'/'<<lesson.pass_marks[2]<<'/'<<lesson.pass_marks[3]
                    <<" points="<<lesson.house_points[0]<<'/'<<lesson.house_points[1]<<'/'<<lesson.house_points[2]<<'/'<<lesson.house_points[3]
                    <<" teacher="<<teacher->class_name<<" exit="<<runtime.census.exit<<"->"<<exit->change_level
                    <<" sale="<<runtime.census.card_sale<<" price="<<runtime.price<<" touch_removed="<<zones_before-challenge.spatial.size()
                    <<" door="<<runtime.census.door<<" key="<<unsigned(runtime.census.door_key_num)<<" fireplace_s="<<runtime.census.fireplace_sequence_seconds
                    <<" gnomes="<<gnomes.actors<<" characters="<<candidate.characters.size()<<" movers="<<candidate.doors.size()
                    <<" beans="<<std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==0;})<<'\n';
            }
            // Lev3_Lumos campaign row. Rebuilds the runtime metadata the Quest loader derives from this cook
            // and the owned level.
            if(HasLumosSpell(map_id)&&QuestLevelStem(map->package_path)=="lev3_lumos"){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("Lumos map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;CharmsRuntime charms;CreatureRuntime creatures;LumosScene lumos_scene;world_fx::World fx;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,
                    UsesSharedLevelExit(map_id),UsesSharedLevelExit(map_id),UsesRetailDispatcherDelays(map_id)))
                    throw std::runtime_error("Lumos map scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                auto vertices=candidate.vertices;
                if(!LoadLumosScene(census,start,yaw,candidate.doors,vertices,lumos_scene)||!lumos_scene.active)
                    throw std::runtime_error("Lumos map reveals are incomplete");
                if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&vertices,HasWalkingSpellLesson(map_id),
                    map->counts.charms_blocks,charms::RequiredLessons(false)))
                    throw std::runtime_error("Lumos map Wingardium blocks are incomplete");
                if(!LoadCreatureMetadata(census,start,yaw,candidate.characters,LoadMoverAttachments(census),creatures))
                    throw std::runtime_error("Lumos map creatures are incomplete");
                LoadSceneWorldFx(fx,root,census,start,yaw);
                const auto layout=lumos_challenge::BuildLayout(census);
                if(!layout.ok)throw std::runtime_error("Lumos challenge layout rejected: "+layout.error);
                // Gargoyles are cooked with their reveal clips.
                unsigned gargoyle_draws=0;
                for(const auto& g:lumos_scene.gargoyles){
                    const auto a=std::ranges::find(candidate.characters,g.actor_reference,&CharacterDraw::actor_reference);
                    if(a==candidate.characters.end())throw std::runtime_error("gargoyle is not cooked: "+std::to_string(g.actor_reference));
                    for(const auto clip:{gargoyle::kRedClip,gargoyle::kChangeClip,gargoyle::kGreenClip})
                        if(!a->clips.contains(std::string(clip)))throw std::runtime_error("gargoyle clip missing: "+std::string(clip));
                    ++gargoyle_draws;
                }
                // Lumos spellTriggers resolve to spelllumas on the cooked zones.
                const auto lumos_zones=std::ranges::count_if(challenge.spatial,[](const auto& z){return z.spell&&lumos::IsLumosSpellName(z.spell_name);});
                // Every platform mover is cooked with collision (PF_Invisible stays solid).
                unsigned platform_movers=0;
                for(const auto ref:layout.PlatformMovers()){
                    const auto d=std::ranges::find(candidate.doors,ref,&DoorDraw::actor_reference);
                    if(d==candidate.doors.end())throw std::runtime_error("Lumos platform mover is not cooked: "+std::to_string(ref));
                    std::vector<GpuVertex> mesh(vertices.begin()+d->first_vertex,vertices.begin()+d->first_vertex+d->vertex_count);
                    if(BuildCollisionTriangles(mesh,d->vertex_count).empty())
                        throw std::runtime_error("Lumos platform mover has no collision: "+std::to_string(ref));
                    ++platform_movers;
                }
                // Exit: TriggerReportCard -> TriggerChangeLevel0 -> lev3_predungeon, and StarsTrigger1 6/5.
                bool exit_found=false;unsigned stars_triggers=0;
                for(const auto& node:challenge.graph.nodes()){
                    if(node.kind==MapEventNodeKind::change_level&&node.asset_path==map->next_stem)exit_found=true;
                    if(node.kind==MapEventNodeKind::stars_trigger&&node.all_stars==6&&node.average_stars==5)++stars_triggers;
                }
                const auto stars=static_cast<unsigned>(std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==3;}));
                const auto platform_emitters=std::ranges::count_if(fx.emitters,[](const auto& e){return e.class_name=="hpparticle.lumosplatform";});
                if(lumos_scene.gargoyles.size()!=10||gargoyle_draws!=10||lumos_zones<10||layout.groups.size()!=10||
                   platform_movers!=15||!exit_found||stars_triggers!=1||stars!=PlacedStarCount(map_id)||creatures.census.doxies.size()!=2||
                   fx.lights.size()!=10||platform_emitters!=15)
                    throw std::runtime_error("Lumos map census differs from Lev3_Lumos: gargoyles="+std::to_string(lumos_scene.gargoyles.size())+
                        " draws="+std::to_string(gargoyle_draws)+" zones="+std::to_string(lumos_zones)+" groups="+std::to_string(layout.groups.size())+
                        " platforms="+std::to_string(platform_movers)+" exit="+std::to_string(exit_found)+" stars_triggers="+std::to_string(stars_triggers)+
                        " stars="+std::to_string(stars)+" doxies="+std::to_string(creatures.census.doxies.size())+" lights="+std::to_string(fx.lights.size())+
                        " platform_emitters="+std::to_string(platform_emitters));
                std::cout<<"PREPARED_LUMOS=PASS scenes="<<challenge.scenes.size()<<" gargoyles="<<gargoyle_draws<<" lumos_zones="<<lumos_zones
                    <<" groups="<<layout.groups.size()<<" lights="<<fx.lights.size()<<" emitters="<<fx.emitters.size()
                    <<" platform_emitters="<<platform_emitters<<" platform_movers="<<platform_movers
                    <<" blocks="<<charms.blocks.size()<<" stars="<<stars<<" doxies="<<creatures.census.doxies.size()<<" exit="<<map->next_stem
                    <<" movers="<<candidate.doors.size()<<'\n';
                // The arena tut3peeves2 is cooked with the peeves::Battle clips and
                // its flight legs resolve exactly as the Quest loader builds them.
                if(HasLumosChallengeRules(map_id)){
                    ReturnMetadata peeves_metadata;ReturnRuntime peeves_runtime;
                    const auto navigation=hpvr::wand::inspect_hp1_navigation(root/map->package_path);
                    if(!LoadReturnMetadata(census,start,yaw,peeves_metadata,true)||
                       !ResolveReturnRoutes(census,navigation,start,yaw,peeves_metadata)||
                       !ConfigureReturnPeeves(peeves_runtime,peeves_metadata,candidate.characters))
                        throw std::runtime_error("Lumos arena Peeves is not cooked or has no flight legs");
                    const auto flat=CountMoverEditorPolyFlags(candidate.doors,vertices);
                    if(flat)throw std::runtime_error("Lumos mover vertices carry the editor PF_FlatShaded / shader UI bit");
                    std::cout<<"PREPARED_LUMOS_PEEVES=PASS actor="<<peeves_metadata.peeves_actor<<" tag="<<peeves_metadata.peeves_trigger
                        <<" event="<<peeves_metadata.peeves_defeated<<" patrol_legs="<<peeves_runtime.route.patrol.size()
                        <<" entrance="<<peeves_runtime.route.entrance.size()<<" departure="<<peeves_runtime.route.departure.size()
                        <<" editor_flat_shaded_vertices="<<flat<<'\n';
                }
            }
            // Lev3_PreDungeon campaign row, the runtime metadata the Quest loader builds from this cook and
            // the owned level.
            if(IsPreDungeonQuestMap(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("predungeon player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                const auto gnomes=RestorePreparedGnomeClips(candidate,root);
                if(!gnomes.valid)throw std::runtime_error(std::string("predungeon gnome clips rejected: ")+gnomes.error);
                ChallengeRuntime challenge;PreDungeonRuntime predungeon;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,true))
                    throw std::runtime_error("predungeon scenes or event graph are incomplete");
                if(!LoadPreDungeonRuntime(census,start,yaw,predungeon))
                    throw std::runtime_error("predungeon patrol, gnome, merchant or exit chain differs from the verified layout");
                const auto& m=predungeon.metadata;
                if(predungeon.walkers.size()!=3||predungeon.gnomes.size()!=2||m.sale.price!=25||m.sale_reward.card_id!=predungeon::kWildsmithCard||
                   m.exit.stem!=map->next_stem)
                    throw std::runtime_error("predungeon census differs from Lev3_PreDungeon");
                for(const auto& g:predungeon.gnomes){
                    const auto a=std::ranges::find(candidate.characters,g.actor,&CharacterDraw::actor_reference);
                    if(a==candidate.characters.end())throw std::runtime_error("predungeon gnome is not cooked");
                    for(const auto* clip:{"runattack","knockback","downdizzy","tauntjump"/*cook 47*/})if(!a->clips.contains(clip))throw std::runtime_error("predungeon gnome clip missing");
                }
                for(const auto& w:predungeon.walkers)
                    if(std::ranges::find(candidate.characters,w.actor,&CharacterDraw::actor_reference)==candidate.characters.end())
                        throw std::runtime_error("predungeon patrol student is not cooked");
                for(const auto parked:predungeon.parked)
                    if(std::ranges::find(candidate.characters,parked,&CharacterDraw::actor_reference)!=candidate.characters.end())
                        throw std::runtime_error("predungeon parked pawn was cooked");
                const bool merchant=std::ranges::find(candidate.characters,m.sale.merchant,&CharacterDraw::actor_reference)!=candidate.characters.end();
                if(!merchant)throw std::runtime_error("predungeon merchant is not cooked");
                const auto cards=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==4;});
                auto restored=predungeon;
                if(!RestorePreDungeon(restored,SavePreDungeon(predungeon))||SavePreDungeon(restored)!=SavePreDungeon(predungeon))
                    throw std::runtime_error("predungeon checkpoint round trip failed");
                std::cout<<"PREPARED_PREDUNGEON=PASS scenes="<<challenge.scenes.size()<<" walkers="<<predungeon.walkers.size()
                    <<" gnomes="<<predungeon.gnomes.size()<<" gnome_clips="<<gnomes.actors<<" parked="<<predungeon.parked.size()
                    <<" sale="<<m.sale.price<<" card="<<m.sale_reward.card_id<<" cooked_cards="<<cards<<" exit="<<m.exit.stem
                    <<" movers="<<candidate.doors.size()<<" characters="<<candidate.characters.size()<<'\n';
            }
            // Lev3_Dungeon campaign row: everything the Quest loader builds for map 17 from this cook and the
            // owned level.
            if(HasDungeonRuntime(map_id)){
                const auto package=root/map->package_path;
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("dungeon player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                const auto gnomes=RestorePreparedGnomeClips(candidate,root);
                if(!gnomes.valid)throw std::runtime_error(std::string("dungeon gnome clips rejected: ")+gnomes.error);
                // The scene loader's restore passes, in its order.
                GridVisualRestoreStats grid_visuals;
                if(!RestorePreparedGridVisuals(candidate,root,package,census,&grid_visuals))throw std::runtime_error("dungeon grid visuals rejected");
                const auto dark=hpvr::wand::repair_hp1_bsp_dark_lightmaps(package,kMaximumTriangles,candidate.decoded_lightmaps,
                    candidate.lightmap_width,candidate.lightmap_height,candidate.lightmaps);
                const auto orientation=RestorePreparedPropOrientations(candidate);
                if(dark.status!=hpvr::wand::Hp1ProfileStatus::ok||!orientation.valid)throw std::runtime_error("dungeon lighting or prop orientation rejected");
                // Front assets of the map: cutscene dialogue, gameplay cues, music.
                FrontAssets front;
                if(!LoadFrontAssets(root,&front,map_id))throw std::runtime_error("dungeon front assets rejected: "+front.error);
                const bool squish=std::ranges::any_of(front.gameplay_audio,[](const auto& clip){return AsciiFold(clip.object_name)=="troll_booger_squish";});
                std::cout<<"PREPARED_DUNGEON_LOAD=PASS grid_visual_movers="<<grid_visuals.movers<<" oriented_props="<<orientation.props
                    <<" gameplay_audio="<<front.gameplay_audio.size()<<" squish="<<(squish?1:0)<<'\n';
                ChallengeRuntime challenge;CharmsRuntime charms;DungeonScene dungeon;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,UsesSharedLevelExit(map_id),
                    UsesRetailDispatcherDelays(map_id)))throw std::runtime_error("dungeon scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                const auto topology=hpvr::wand::load_hp1_bsp_topology(package);
                if(!challenge.zones.Load(topology,census))throw std::runtime_error("dungeon zones rejected");
                if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices,HasWalkingSpellLesson(map_id),
                    map->counts.charms_blocks,charms::RequiredLessons(false)))throw std::runtime_error("dungeon Wingardium blocks are incomplete");
                if(!LoadDungeonScene(census,topology,start,yaw,dungeon)||!dungeon.active)throw std::runtime_error("dungeon layout rejected");
                const auto& layout=dungeon.layout;
                // Row 18 (Lev3_DungeonB) belongs to its own bring-up: until it lands the
                // shared exit ends the preview with the end notice.
                if(layout.exit.next_stem!=map->next_stem||!layout.bridge.cutscene||!layout.lesson.cutscene)
                    throw std::runtime_error("dungeon lesson, bridge or exit scene missing");
                // Cast the runtime drives must be cooked; missing clips are reported.
                const auto draw_of=[&](std::string_view cls)->const CharacterDraw*{
                    for(const auto& a:candidate.characters)if(AsciiFold(a.class_name)==cls)return &a;
                    return nullptr;};
                std::string missing;
                const std::pair<const char*,std::vector<const char*>> cast[]={
                    {"tut1.cutsnape",{"walk","talk_loop","talk_negative","look_around"}},
                    {"hog1.h202ron",{"walk"}},
                    {"hub3.bloodybaron",{"float","reaction2harry"}},
                    {"harrypotter.harry",{"look3","onground","getup"}}};
                for(const auto& [cls,clips]:cast){
                    const auto* a=draw_of(cls);
                    if(!a)throw std::runtime_error(std::string("dungeon cast not cooked: ")+cls);
                    for(const auto* clip:clips)if(!a->clips.contains(clip))missing+=std::string(missing.empty()?"":",")+cls+":"+clip;
                    std::cout<<"PREPARED_DUNGEON_CAST class="<<cls<<" clips=";
                    for(const auto& entry:a->clips)std::cout<<entry.first<<' ';
                    std::cout<<'\n';
                }
                if(!draw_of("hub3.bloodybaron")->flying)throw std::runtime_error("Bloody Baron is not drawn as a ghost");
                for(const auto& walker:layout.characters)
                    if(std::ranges::none_of(candidate.characters,[&](const auto& a){return a.actor_reference==walker.actor;}))
                        throw std::runtime_error("dungeon walker not cooked: "+std::to_string(walker.actor));
                const auto grids=std::ranges::count_if(candidate.doors,[](const auto& d){return d.grid;});
                for(const auto& block:layout.grid_blocks)if(std::ranges::none_of(candidate.doors,[&](const auto& d){return d.grid&&d.actor_reference==block.actor;}))
                    throw std::runtime_error("dungeon grid block is not a cooked grid mover: "+std::to_string(block.actor));
                for(const auto& block:layout.levitation_blocks)if(!charms.blocks.contains(block.actor))
                    throw std::runtime_error("dungeon Wingardium block missing from the charms scene");
                for(const auto& ingredient:layout.ingredients)if(ingredient.collectable&&
                    std::ranges::none_of(candidate.challenge_props,[&](const auto& prop){return prop.reference==ingredient.actor;}))
                    throw std::runtime_error("dungeon ingredient prop not cooked: "+std::to_string(ingredient.actor));
                std::uint32_t cards=0;
                for(const auto& pickup:candidate.beans)if(pickup.kind==4)cards|=campaign::CardMask(pickup.card_id);
                // Star2 (-2801,-1741,-928) and Star3 (-1629,-3918,-926), HProps.Star pickups.
                const auto stars=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==3;});
                if(stars!=PlacedStarCount(map_id)||PlacedStarCount(map_id)!=2)throw std::runtime_error("dungeon stars differ from Lev3_Dungeon");
                // ZoneInfo1 (3blockroom) is an untyped pain zone: retail 'ZonePain' pit death.
                const auto lethal_pain=std::ranges::count_if(layout.pain_zones,[](const auto& z){return !z.kill&&z.lethal;});
                if(lethal_pain!=1)throw std::runtime_error("dungeon ZoneInfo1 is not a ZonePain pit");
                // Save bank: transactional round trip and the CHALLENGE_WORLD version.
                auto restored=dungeon.initial;
                if(ChallengeWorldVersion(map_id)!=7||!restored.Restore(dungeon.runtime.Serialize())||restored.Serialize()!=dungeon.runtime.Serialize())
                    throw std::runtime_error("dungeon checkpoint round trip failed");
                // A short headless run: walkers leave their spawns, nothing hurts at the start.
                auto run=dungeon;auto actors=candidate.characters;auto doors=candidate.doors;ProgressSave progress;
                const std::array<float,3> body{0,kPlayerCapsuleHalfHeightMeters,0};
                unsigned damage=0;
                for(unsigned frame=0;frame<450;++frame){
                    const auto f=AdvanceDungeonScene(run,challenge,progress,doors,charms,actors,body,1.F/90,false,0);
                    damage+=f.damage+f.zone_damage+(f.pit_death?1U:0U);}
                unsigned moving=0;
                for(std::size_t i=0;i<actors.size();++i){
                    const auto d=SubtractVector(actors[i].cutscene_offset,candidate.characters[i].cutscene_offset);moving+=DotVector(d,d)>.01F;}
                if(!moving||damage)throw std::runtime_error("dungeon patrols do not start or the spawn hurts");
                // baseChar speech: every bump profile the frontend cooked belongs to a dungeon
                // speaker, and Snape's (Talk)/(TalkNeg) lines resolve to cooked clips.
                const auto* snape=draw_of("tut1.cutsnape");
                const auto snape_talk=DungeonBumpClip(dungeon,snape->actor_reference,"snape_new_2"),snape_neg=DungeonBumpClip(dungeon,snape->actor_reference,"snape_new_3");
                if(!snape->clips.contains(snape_talk)||!snape->clips.contains(snape_neg)||!snape->clips.contains(DungeonSpeechClip(dungeon,snape->actor_reference,"")))
                    throw std::runtime_error("Snape's talk clips are not cooked: "+snape_talk+","+snape_neg);
                unsigned bump_speakers=0;
                for(const auto& profile:front.bump_speech){
                    if(profile.lines.empty())continue;
                    if(!dungeon.speakers.contains(profile.actor_reference)||std::ranges::none_of(candidate.characters,[&](const auto& a){return a.actor_reference==profile.actor_reference;}))
                        throw std::runtime_error("dungeon bump speaker is not cooked: "+std::to_string(profile.actor_reference));
                    ++bump_speakers;
                }
                // baseProps.attachedParticleClass: Cauldron_Blue/Green/Orange/Violet over the five cauldrons.
                world_fx::World cauldron_fx;LoadSceneWorldFx(cauldron_fx,root,census,start,yaw,true);
                const auto cauldron_emitters=std::ranges::count_if(cauldron_fx.emitters,[](const auto& e){return e.class_name.starts_with("hpparticle.cauldron_");});
                if(bump_speakers!=6||cauldron_emitters!=5)throw std::runtime_error("dungeon bump speakers or cauldron particles differ from Lev3_Dungeon");
                std::cout<<"PREPARED_DUNGEON=PASS scenes="<<challenge.scenes.size()<<" movers="<<candidate.doors.size()<<" grid_movers="<<grids
                    <<" wingardium_blocks="<<charms.blocks.size()<<" walkers="<<layout.characters.size()<<" moving="<<moving
                    <<" plates="<<layout.proximity.size()<<" ingredients="<<layout.ingredients.size()
                    <<" gnomes="<<std::ranges::count_if(candidate.characters,[](const auto& g){return AsciiFold(g.class_name)=="tut1.tut1gnome";})
                    <<" stars="<<stars<<" pain_pits="<<lethal_pain<<" cards_mask="<<cards<<" ketteridge="<<((cards&campaign::CardMask(49))?1:0)
                    <<" exit="<<layout.exit.next_stem<<" next_row="<<(FindQuestMapByStem(layout.exit.next_stem)?1:0)<<" world_bank=7 bump_speakers="<<bump_speakers<<" cauldron_fx="<<cauldron_emitters<<" missing_clips="<<(missing.empty()?"none":missing)<<'\n';  // speakers, fx
            }
            // Lev3_DungeonB campaign row. The runtime metadata the Quest loader builds from this cook and the
            // owned level.
            if(map_id==dungeonb::kLev3DungeonBMapId)VerifyDungeonB(root,&*map,map_id,candidate);
            // Troll chapter campaign rows (Lev3_PreTroll, Lev3_Troll).
            if(HasTrollChapter(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("troll chapter player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,UsesRetailDispatcherDelays(map_id)))
                    throw std::runtime_error("troll chapter scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                TrollChapterRuntime chapter;std::string error;
                if(!LoadTrollChapterRuntime(map_id,census,start,yaw,chapter,&error,&candidate.characters))throw std::runtime_error("troll chapter layout rejected: "+error);  // cooked clip lengths
                const auto cast=[&](std::int32_t ref)->const CharacterDraw*{
                    const auto a=std::ranges::find(candidate.characters,ref,&CharacterDraw::actor_reference);
                    return a==candidate.characters.end()?nullptr:&*a;};
                const auto require_clips=[&](std::int32_t ref,std::initializer_list<const char*> clips,const char* who){
                    const auto* a=cast(ref);if(!a)throw std::runtime_error(std::string("troll chapter cast missing: ")+who);
                    for(const auto* clip:clips)if(!a->clips.contains(clip))throw std::runtime_error(std::string("troll chapter clip missing: ")+who+" "+clip);
                };
                if(chapter.pre){
                    const auto& pre=chapter.pre_layout;
                    if(pre.exit_stem!=map->next_stem||pre.ron_steps.size()<3)throw std::runtime_error("PreTroll exit or Ron steps differ");
                    require_clips(pre.ron_reference,{"run","breathe"},"Tut1Ron");
                    unsigned scenes_with_ron=0;
                    for(const auto& [ref,scene]:challenge.scenes)for(const auto& track:scene.tracks)if(track.actor_reference==pre.ron_reference){++scenes_with_ron;break;}
                    if(std::ranges::count_if(pre.fences,&troll::Fence::block_all)!=31)throw std::runtime_error("PreTroll BlockAll blockers differ from the 31 authored");
                    // The runtime's placed-Harry spawn and captured-walk/pawn triggers resolve on this cook.
                    const auto spawn=PreTrollPlacedSpawn(chapter,candidate.characters,yaw);
                    const auto marked=MarkPreTrollTriggers(challenge,census,chapter,yaw,spawn.feet);
                    const auto walk_zones=std::ranges::count_if(challenge.spatial,&ChallengeSpatial::captured_walk);
                    if(marked!=pre.harry_triggers.size()||!spawn.valid||walk_zones==0||walk_zones==marked)
                        throw std::runtime_error("PreTroll Harry spawn or Harry triggers do not resolve");
                    const auto pawn_zones=std::ranges::count_if(challenge.spatial,[](const auto& z){return z.pawn_touch;});
                    const auto box_zones=std::ranges::count_if(challenge.spatial,[](const auto& z){return z.captured_walk&&z.box;});
                    std::cout<<"PREPARED_PRETROLL=PASS scenes="<<challenge.scenes.size()<<" ron_steps="<<pre.ron_steps.size()
                        <<" ron_scenes="<<scenes_with_ron<<" intro="<<pre.intro_scene<<" exit="<<pre.exit_scene<<"->"<<pre.exit_stem
                        <<" inert_doors="<<pre.inert_door_tags.size()<<" blockers="<<pre.fences.size()
                        <<" movers="<<candidate.doors.size()<<" harry_triggers="<<marked<<" walk_triggers="<<walk_zones<<" pawn_triggers="<<pawn_zones
                        <<" box_triggers="<<box_zones<<" spawn=harry1\n";
                }else{
                    const auto& layout=chapter.layout;
                    if(layout.exit_stem!=map->next_stem)throw std::runtime_error("Troll exit stem differs from the campaign row");
                    require_clips(chapter.chase_actor,{"breathe","run","walk","swing","roar","jumpleftstart","jumpleft","jumprightstart","jumpright"},"BossTrollChase");
                    require_clips(chapter.boss_actor,{"breathe","throw","roar","knockout","knockedout"},"BathroomTroll");
                    require_clips(chapter.ron_actor,{"breathe","levitate","panic"},"BathroomRon");
                    if(!cast(chapter.hermione_actor))throw std::runtime_error("troll chapter cast missing: BathroomHermione");
                    if(std::ranges::find(candidate.challenge_props,chapter.club_actor,&ChallengeProp::reference)==candidate.challenge_props.end())
                        throw std::runtime_error("BathroomClub prop was not cooked");
                    // CutScene0 leaves the chase troll at CutMark11 (TrollRoar) before EricSezRUN.
                    if(!layout.chase_start_from_cutscene||std::abs(layout.chase_start[0]+3069.F)>2||std::abs(layout.chase_start[1]+2171.F)>2)
                        throw std::runtime_error("troll chase does not start from CutScene0's TrollRoar mark");
                    // Invisible collision: 89 BlockAll route guides plus the always-on BlockPlayer0/4.
                    const auto always_blockplayers=std::ranges::count_if(layout.fences,[](const troll::Fence& f){return !f.block_all&&f.blocking;});
                    if(layout.blockall_fences!=89||always_blockplayers!=2)throw std::runtime_error("troll BlockAll/BlockPlayer fences differ");
                    if(std::abs(layout.harry_ground_speed-300)>.01F)throw std::runtime_error("Harry1 GroundSpeed is not 300");
                    // Continue after an app restart: a slot with CutScene0 played resumes the chase.
                    {
                        auto fresh=chapter;ProgressSave saved;saved.world_state="troll";
                        for(const auto& [ref,scene]:challenge.scenes)if(AsciiFold(scene.object_name)==layout.chase_cutscene)RememberChallengeEvent(saved,ref);
                        RestoreTrollChapterAfterCheckpoint(fresh,map_id,challenge.scenes,saved);
                        if(layout.chase_cutscene!="cutscene0"||fresh.chapter.phase()!=troll::ChapterPhase::chase||!fresh.chapter.chase_input())
                            throw std::runtime_error("a CutScene0 checkpoint does not resume the troll chase");
                    }
                    // Every class-proximity door trigger reaches a mover through the graph.
                    unsigned doors=0;std::set<std::string> door_events;
                    for(const auto& trigger:layout.course.triggers)if(!trigger.event.empty())door_events.insert(trigger.event);
                    for(const auto& event:door_events){
                        auto graph=challenge.graph;if(!graph.Dispatch(event))throw std::runtime_error("troll door event rejected: "+event);
                        (void)graph.Advance(.1F);
                        if(std::ranges::any_of(graph.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::mover_trigger;}))++doors;
                    }
                    if(doors!=door_events.size()||doors<11)throw std::runtime_error("troll doors do not all reach their movers");
                    // The loaded runtime runs: the chase leaves its spawn and poses the troll draw.
                    auto run=chapter;auto draws=candidate.characters;
                    auto ahead=layout.chase_start;ahead[0]+=600;ahead[2]+=40;
                    const auto chase=SimulateTrollChapter(run,draws,TrollToLocal(run,ahead),{"ericsezrun"},4);
                    const auto* troll_draw=std::ranges::find(draws,chapter.chase_actor,&CharacterDraw::actor_reference).operator->();
                    const float moved=std::sqrt(DotVector(troll_draw->cutscene_offset,troll_draw->cutscene_offset));
                    if(run.chapter.phase()!=troll::ChapterPhase::chase||moved<.5F)throw std::runtime_error("troll chase does not start from its runtime");
                    // The fight starts from CutScene1's tags and exposes Flipendo targets.
                    auto fight=chapter;auto fight_draws=candidate.characters;
                    const auto washroom=TrollToLocal(fight,layout.washroom.ron.center);
                    (void)SimulateTrollChapter(fight,fight_draws,washroom,{"bathroomron","btrollencountertrigger"},6);
                    const auto boxes=TrollSpellBoxes(fight);
                    if(fight.chapter.phase()!=troll::ChapterPhase::fight||!fight.chapter.force_fast_flipendo()||boxes.empty())
                        throw std::runtime_error("troll fight does not start or has no spell targets");
                    const auto hit=ApplyTrollSpell(fight,boxes.front().reference);
                    if(hit.sounds.empty()&&!hit.checkpoint)throw std::runtime_error("Flipendo on a troll throwable does nothing");
                    // retail-fidelity checks. The five spawned BaseToiletObject meshes are cooked and drawn by the
                    // throwable pass.
                    unsigned throw_meshes=0;
                    for(std::size_t kind=0;kind<troll::kThrowMeshes.size();++kind){
                        const auto prop=std::ranges::find(candidate.challenge_props,troll::kThrowMeshReference+static_cast<std::int32_t>(kind),&ChallengeProp::reference);
                        if(prop!=candidate.challenge_props.end()&&prop->count&&!prop->spell_target)++throw_meshes;
                    }
                    if(throw_meshes!=troll::kThrowMeshes.size())throw std::runtime_error("troll throwable meshes were not cooked");
                    {
                        auto drawn=chapter;auto drawn_draws=candidate.characters;
                        (void)SimulateTrollChapter(drawn,drawn_draws,washroom,{"bathroomron","btrollencountertrigger"},6);
                        if(drawn.chapter.fight().objects.empty()||TrollThrowableDraws(drawn,candidate.challenge_props).size()!=drawn.chapter.fight().objects.size())
                            throw std::runtime_error("troll throwables have no draw");
                    }
                    // Clip lengths from the cooked cast replace the BossConfig placeholders.
                    require_clips(chapter.ron_actor,{"cast","release","land1"},"BathroomRon");
                    require_clips(chapter.hermione_actor,{"shiver1","trans2shiver2","shiver2"},"BathroomHermione");
                    if(chapter.clip_lengths<7)throw std::runtime_error("troll clip lengths were not all read from the cook");
                    if(!troll::SameClipLengths(chapter.boss_config,troll::CookedClipConfig()))  // host tests and the simulator fight on these
                        throw std::runtime_error("troll cooked clip lengths differ from troll::CookedClipConfig");
                    // The controller alone owns the 11 BossTrollChase class-proximity triggers.
                    unsigned owned=0;
                    for(const auto& zone:challenge.spatial)if(!zone.proximity_class.empty()&&zone.proximity_class!="harry"&&chapter.chapter.OwnsTrigger(zone.reference))++owned;
                    if(owned!=layout.course.triggers.size())throw std::runtime_error("troll door triggers are not all owned by the controller");
                    // CutScene3 (bTouchStarts default) is touch-gated until VictoryCutscene.
                    if(!layout.victory_scene_reference||!chapter.chapter.BlocksTouchStart(layout.victory_scene_reference)||
                       !challenge.scenes.contains(layout.victory_scene_reference))
                        throw std::runtime_error("troll victory cutscene is not touch-gated");
                    if(layout.sink_references.size()!=layout.washroom.sinks.size())throw std::runtime_error("troll sink references differ");
                    // The whole fight runs to VictoryCutscene on the cooked clip lengths (the Quest
                    // rhythm), Harry at Ron's spot fast-Flipendoing the first object in flight.
                    float fight_s=0;
                    {
                        auto boss=chapter.chapter;(void)boss.OnEvent("bathroomron");(void)boss.OnEvent("btrollencountertrigger");
                        const auto& ron=layout.washroom.ron.center;const troll::Vec harry{ron[0],ron[1],ron[2]};bool won=false;
                        for(int i=0;i<4000&&!won;++i){
                            const auto out=boss.Advance(.05F,harry,false);fight_s+=.05F;
                            won=std::ranges::find(out.dispatch,layout.washroom.victory_event)!=out.dispatch.end();
                            for(const auto& object:boss.fight().objects)if(object.flying){(void)boss.Flipendo(object.position,5);break;}
                        }
                        if(!won||boss.phase()!=troll::ChapterPhase::victory||boss.BlocksTouchStart(layout.victory_scene_reference))
                            throw std::runtime_error("troll fight on the cooked clip lengths does not reach VictoryCutscene");
                    }
                    std::cout<<"PREPARED_TROLL=PASS scenes="<<challenge.scenes.size()<<" chain="<<layout.course.chain.size()
                        <<" jumps="<<layout.jump_points<<" door_events="<<doors<<" pain_zones="<<layout.pain_zones.size()
                        <<" sinks="<<layout.washroom.sinks.size()<<" chase_moved_m="<<moved<<" fight_targets="<<boxes.size()
                        <<" exit="<<layout.exit_stem<<" movers="<<candidate.doors.size()
                        <<" chase_start="<<layout.chase_start[0]<<","<<layout.chase_start[1]<<" blockall="<<layout.blockall_fences
                        <<" blockplayers="<<(layout.fences.size()-layout.blockall_fences)<<" restore_chase=1"
                        <<" throw_meshes="<<throw_meshes<<" clip_lengths="<<chapter.clip_lengths<<" owned_triggers="<<owned
                        <<" throw_s="<<chapter.boss_config.throw_seconds<<" knockout_s="<<chapter.boss_config.knockout_seconds
                        <<" roar_s="<<chapter.boss_config.roar_seconds<<" breathe_s="<<chapter.boss_config.breathe_seconds
                        <<" ron_cast_s="<<chapter.boss_config.ron_cast_seconds<<" ron_land1_s="<<chapter.boss_config.ron_hurt_seconds
                        <<" ron_release_s="<<chapter.boss_config.ron_release_seconds<<" fight_s="<<fight_s<<"\n";
                }
            }
            // Lev3_Troll's Endgame alcove: Doxie1, FireCrab and VenomousTent1 on a
            // creatures-only director, Snail0 on the standalone snail controller. Every alcove creature
            // must run from this cook (clips, cues), and nothing of TrollChapter's may reach the director.
            if(HasDirectorCreaturesOnly(map_id)||HasStandaloneSnails(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("alcove creature map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                const auto topology=hpvr::wand::load_hp1_bsp_topology(root/map->package_path);
                const auto draw=[&](std::string_view cls)->const CharacterDraw*{
                    const auto a=std::ranges::find_if(candidate.characters,[&](const auto& d){return AsciiFold(d.class_name)==cls;});
                    return a==candidate.characters.end()?nullptr:&*a;};
                const auto require_clips=[&](std::string_view cls,std::initializer_list<const char*> clips){
                    const auto* a=draw(cls);if(!a)throw std::runtime_error("alcove creature not cooked: "+std::string(cls));
                    for(const auto* clip:clips)if(!a->clips.contains(clip)){
                        std::string have;for(const auto& [name,c]:a->clips)have+=" "+name;
                        throw std::runtime_error("alcove creature clip missing: "+std::string(cls)+" "+clip+" (cooked:"+have+")");}};
                std::size_t director_actors=0,shots=0,crab_sounds=0;float doxie_moved=0;bool crab_flipped=false,doxie_gone=false,tentacula_burnt=false;
                if(HasDirectorCreaturesOnly(map_id)){
                    CreatureRuntime creatures;
                    if(!LoadCreatureMetadata(census,start,yaw,candidate.characters,LoadMoverAttachments(census),creatures,&topology,
                        creature_sys::CreatureOwnerRow{map_id}))throw std::runtime_error("alcove director rejected the census");
                    const auto& cc=creatures.census;
                    director_actors=cc.class_of.size();
                    if(cc.doxies.size()!=1||cc.crabs.size()!=1||cc.roots.size()!=1||!cc.heads.empty()||!cc.snares.empty()||!cc.bushes.empty()||
                       !cc.encounters.empty()||director_actors!=3)throw std::runtime_error("alcove director census is not Doxie1, FireCrab and VenomousTent1");
                    if(!cc.pain_zones.empty()||!cc.special_damage.empty()||!cc.blockers.empty()||!cc.patrol_triggers.empty()||!cc.reroutes.empty()||
                       !creatures.repeat_triggers.empty()||!creatures.blocker_movers.empty())
                        throw std::runtime_error("the alcove director took TrollChapter hazards");
                    require_clips("hog2.firecrab",{"attack","walk","flipover","idleonback","flipback"});  // the mesh has no throwobject2
                    require_clips("hog2.doxie1",{"hover","fly"});
                    if(!draw("hog2.venomoustent1"))throw std::runtime_error("alcove VenomousTent1 not cooked");
                    // Harry 250 uu from the crab: it throws spellFire, and two Flipendo hits flip it (eCrabSize 1).
                    // The doxie (no bAttackOnSight) hovers in place like retail's patrol state; Flipendo costs
                    // its one strength (KillDoxie). Incendio wilts the VenomousTent1.
                    auto& director=creatures.director;
                    const auto doxie_start=cc.doxies.front().position;
                    creature_sys::Context context;context.harry=creature_sys::Plus(cc.crabs.front().position,{0,250,0});
                    for(unsigned frame=0;frame<90*12;++frame){
                        director.Advance(1.F/90,context);
                        shots=std::max(shots,director.crabs().shots().size());
                        for(const auto& e:director.DrainEffects())if(e.kind==creature_sys::EffectKind::Sound&&e.name.find("Fire_Crab")!=std::string::npos)++crab_sounds;
                    }
                    for(const auto& d:director.doxies().doxies())if(d.config.actor==cc.doxies.front().actor)
                        doxie_moved=creature_sys::Distance(d.position,doxie_start);
                    for(int hit=0;hit<3&&!crab_flipped;++hit){
                        (void)director.ApplySpell(cc.crabs.front().actor,creature_sys::Spell::Flipendo,context);
                        for(const auto& c:director.crabs().crabs())crab_flipped|=c.phase==creature_sys::CrabPhase::FlipOver;}
                    if(!shots||!crab_sounds||!crab_flipped)throw std::runtime_error("the alcove FireCrab does not attack or flip");
                    const auto doxie=cc.doxies.front().actor;
                    if(!director.ApplySpell(doxie,creature_sys::Spell::Flipendo,context))throw std::runtime_error("Flipendo misses the alcove doxie");
                    for(unsigned frame=0;frame<90*4;++frame){director.Advance(1.F/90,context);(void)director.DrainEffects();}
                    for(const auto& d:director.doxies().doxies())if(d.config.actor==doxie)doxie_gone=d.phase==creature_sys::DoxiePhase::Gone;
                    tentacula_burnt=director.ApplySpell(cc.roots.front().actor,creature_sys::Spell::Incendio,context);
                    if(!doxie_gone||!tentacula_burnt)throw std::runtime_error("the alcove doxie or VenomousTent1 ignores its spell");
                }
                std::size_t snails=0;unsigned snail_damage=0;bool snail_idle=false;
                if(HasStandaloneSnails(map_id)){
                    GroundsRuntime grounds;auto actors=candidate.characters;
                    if(!LoadStandaloneSnails(census,actors,grounds))throw std::runtime_error("standalone snails rejected");
                    snails=grounds.walkers.size();
                    if(snails!=1)throw std::runtime_error("Lev3_Troll places one standalone snail");
                    require_clips("hog2.snail",{"idleslow","idlefast","idle2stun","stun2idle"});
                    ResetStandaloneSnailPoses(grounds,actors);
                    MapEventGraph graph;const auto* snail=&*std::ranges::find(actors,grounds.walkers.front().actor,&CharacterDraw::actor_reference);
                    const auto body=AddVector(AddVector(snail->base_origin,snail->cutscene_offset),{0,kPlayerCapsuleHalfHeightMeters,0});
                    snail_damage=AdvanceStandaloneSnails(grounds,actors,graph,{},body,1.F/90,false,0);
                    const std::array<float,3> away{1000,0,1000};
                    for(unsigned frame=0;frame<90*6;++frame)(void)AdvanceStandaloneSnails(grounds,actors,graph,{},away,1.F/90,false,0);
                    snail_idle=grounds.walkers.front().phase==0&&snail->active_clip=="idleslow"&&snail->animation_loop;
                    if(snail_damage!=5||!snail_idle)throw std::runtime_error("the standalone snail does not bite, stun and idle again");
                }
                FrontAssets front;
                if(!LoadFrontAssets(root,&front,map_id))throw std::runtime_error("alcove front assets rejected: "+front.error);
                for(const auto* cue:{"Fire_Crab_Blast_07","Fire_Crab_Hit_01","doxy_attack3","vt_small_ouch1","snail_ouch1","snail_slither1"})
                    if(!GameplayDialogueIndex(front,cue))throw std::runtime_error(std::string("alcove creature cue not cooked: ")+cue);
                std::cout<<"PREPARED_ALCOVE=PASS director="<<director_actors<<" crab_shots="<<shots<<" crab_sounds="<<crab_sounds
                    <<" crab_flipped="<<crab_flipped<<" doxie_moved_uu="<<doxie_moved<<" doxie_gone="<<doxie_gone<<" vt1_incendio="<<tentacula_burnt<<" snails="<<snails<<" snail_damage="<<snail_damage
                    <<" snail_idle="<<snail_idle<<" gameplay_audio="<<front.gameplay_audio.size()<<'\n';
            }
            // Quidditch maps (Lev3_Quid2 campaign row): the scene loader's own match/chapter build and the
            // cutscene table. One cast rule on every Quidditch row, so the cast check also runs on Lev2_Quid1
            // (after its PREPARED_QUID1 match check above).
            if(IsQuidditchMap(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("quidditch player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                const auto harry=QuestHarryActor(map_id)?QuestHarryActor(map_id):campaign::CensusHarryActor(census);
                if(harry<=0)throw std::runtime_error("quidditch map has no placed Harry");
                QuidditchRuntime quid;ChallengeRuntime challenge;
                if(!LoadQuidditchMatch(root,census,start,yaw,quid,map_id))throw std::runtime_error("quidditch match or chapter rejected");
                if(!LoadChallengeMetadata(census,start,yaw,challenge,quidditch::QuidditchCutsceneCount(map_id)))
                    throw std::runtime_error("quidditch cutscenes or event graph are incomplete");
                unsigned chapter_scenes=0,fades=0;std::string exit="none";
                if(quid.chapter){
                    for(const auto& scene:quid.chapter->scenes){
                        if(!challenge.scenes.contains(scene.actor_reference))throw std::runtime_error("chapter scene missing from the cutscene table: "+scene.object_name);
                        ++chapter_scenes;fades+=scene.fades;
                    }
                    exit=quid.chapter->exit_stem;
                    const auto* next=FindQuestMapByStem(exit);
                    if(exit!=map->next_stem||!next||next->id!=map_id+1)throw std::runtime_error("quidditch chapter exit differs from the campaign row");
                }
                const auto& m=*quid.metadata;
                // Every quidditch player the runtime poses needs its cooked draw.
                // So does every ball: the snitch, bludgers and quaffle are
                // cooked from their Hub2 class-default meshes (AppendQuidditchBallActors).
                // The six HPModels.QuidGoal hoops are cooked from their class default.
                const auto drawn=[&](std::int32_t ref){return std::ranges::any_of(candidate.characters,[&](const auto& d){return d.actor_reference==ref;});};
                unsigned player_draws=0,ball_draws=0,balls=1+static_cast<unsigned>(m.bludgers.size()+m.quaffles.size());
                for(const auto& p:m.players)player_draws+=drawn(p.actor_reference)?1U:0U;
                ball_draws+=drawn(m.snitch.actor_reference)?1U:0U;
                for(const auto& p:m.bludgers)ball_draws+=drawn(p.actor_reference)?1U:0U;
                for(const auto& p:m.quaffles)ball_draws+=drawn(p.actor_reference)?1U:0U;
                unsigned goal_draws=0;for(const auto& g:m.goals)goal_draws+=drawn(g.actor_reference)?1U:0U; // QuidGoal hoops
                if(goal_draws!=m.goals.size())throw std::runtime_error("quidditch goals missing from the cooked cast: "+std::to_string(goal_draws)+"/"+std::to_string(m.goals.size()));
                if(ball_draws!=balls)throw std::runtime_error("quidditch balls missing from the cooked cast: "+std::to_string(ball_draws)+"/"+std::to_string(balls));
                {   // the snitch hoop trail draws the HProps.BroomHoop Ring1..Ring5 particles at load
                    BroomVisuals trail;std::vector<std::uint8_t> rgba;std::uint32_t trail_layers=0;
                    if(!LoadBroomVisuals(root,256,256,rgba,trail_layers,trail))throw std::runtime_error("quidditch hoop trail visuals: "+trail.error);
                    std::cout<<"PREPARED_QUID_HOOP_TRAIL=PASS map="<<map_id<<" rings="<<trail.styles.size()<<" play_scale="<<trail.trail_play_scale<<'\n';
                }  // hoop trail block; the riders/translucent block follows
                // Lev3_Quid2: the snitch is cooked from its Hub2 class default, and the
                // four camera movers' AttachTag marks are in the chapter's cutscene tables.
                std::string chapter_fidelity;
                if(quidditch::quid2::HasRetailPresentation(map_id)){
                    if(!drawn(m.snitch.actor_reference))throw std::runtime_error("quidditch snitch missing from the cooked cast");
                    const auto riders=quidditch::quid2::CollectMoverRiders(census);
                    unsigned rider_marks=0;
                    for(const auto& r:riders){
                        if(std::ranges::none_of(candidate.doors,[&](const auto& d){return d.actor_reference==r.mover_reference;}))
                            throw std::runtime_error("camera mover is not cooked: "+r.mover_tag);
                        rider_marks+=std::ranges::any_of(challenge.scenes,[&](const auto& kv){return std::ranges::any_of(kv.second.locations,
                            [&](const auto& l){return l.actor_reference==r.rider_reference;});})?1U:0U;
                    }
                    const auto translucent=quidditch::quid2::CollectActorOpacity(census);
                    unsigned translucent_draws=0;for(const auto& o:translucent)translucent_draws+=drawn(o.actor_reference)?1U:0U;
                    if(riders.size()!=4||rider_marks!=4||translucent.size()!=1||translucent_draws!=1)
                        throw std::runtime_error("Lev3_Quid2 camera riders or InvisHarry differ from the owned map");
                    chapter_fidelity=" riders="+std::to_string(rider_marks)+"/"+std::to_string(riders.size())+" translucent="+std::to_string(translucent_draws);
                }
                const unsigned pawn_draws=player_draws,pawns=static_cast<unsigned>(m.players.size());
                if(pawn_draws!=pawns)throw std::runtime_error("quidditch players missing from the cooked cast: "+std::to_string(pawn_draws)+"/"+std::to_string(pawns));
                std::cout<<"PREPARED_QUIDDITCH=PASS map="<<map_id<<" harry="<<harry<<" scenes="<<challenge.scenes.size()
                    <<" chapter_scenes="<<chapter_scenes<<" fades="<<fades<<" exit="<<exit<<" paths="<<m.paths.size()
                    <<" players="<<m.players.size()<<" bludgers="<<m.bludgers.size()<<" crowds="<<m.crowds.size()
                    <<" goals="<<m.goals.size()<<" blockers="<<m.blockers.size()<<" hoops_to_hit="<<m.referee.hoops_to_hit
                    <<" harry_mesh="<<m.harry_mesh_name<<" player_draws="<<player_draws<<"/"<<pawns<<" ball_draws="<<ball_draws<<"/"<<balls<<" goal_draws="<<goal_draws<<"/"<<m.goals.size()<<" movers="<<candidate.doors.size()<<" characters="<<candidate.characters.size()<<chapter_fidelity<<'\n';
            }
            // Lev4_Sneak / Lev4_Sneak2 campaign rows: the cloak player, the Filch/Mrs Norris guards, their
            // draws and clips, the Lumos reveals, the event-graph receivers and the sneak checkpoint bank,
            // built from this cook.
            if(IsSneakQuestMap(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("sneak map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,true))
                    throw std::runtime_error("sneak map scenes or event graph are incomplete");
                SneakRuntime sneak;
                if(!LoadSneakRuntime(sneak,census,candidate.characters,{start.position_m[0],start.position_m[1],start.position_m[2]},yaw))
                    throw std::runtime_error("sneak guards, stations or patrols are incomplete");
                const auto& guards=sneak.session.world().guards();
                const auto filch=std::ranges::count_if(guards,[](const auto& g){return g.kind==sneak::Kind::Filch;});
                const auto norris=std::ranges::count_if(guards,[](const auto& g){return g.kind==sneak::Kind::Norris;});
                const auto expected_filch=map_id==kLev4SneakMapId?8:6,expected_norris=map_id==kLev4SneakMapId?0:5;
                if(filch!=expected_filch||norris!=expected_norris)throw std::runtime_error("sneak guard census differs from the owned map");
                unsigned drawn=0,clipped=0;
                for(std::size_t i=0;i<guards.size();++i){
                    const auto index=sneak.draw_of_guard[i];if(index<0)continue;++drawn;
                    const auto& draw=candidate.characters[static_cast<std::size_t>(index)];
                    if(draw.clips.contains("walk")&&draw.clips.contains("breathe"))++clipped;
                }
                if(drawn!=guards.size())throw std::runtime_error("a sneak guard has no cooked draw");
                const auto player=std::ranges::count_if(candidate.characters,[](const auto& d){return d.player&&AsciiFold(d.class_name)=="hub4.invisibleharry";});
                if(player!=1||QuestHarryActor(map_id)!=std::ranges::find_if(candidate.characters,[](const auto& d){return d.player;})->actor_reference)
                    throw std::runtime_error("cloaked InvisibleHarry player pawn is not cooked");
                auto vertices=candidate.vertices;LumosScene lumos_scene;
                if(!LoadLumosScene(census,start,yaw,candidate.doors,vertices,lumos_scene))throw std::runtime_error("sneak map Lumos reveals rejected");
                // The first guard toggle reaches the AI through the event graph.
                const std::string first_tag=map_id==kLev4SneakMapId?"room1_filch":"";
                bool woke=first_tag.empty();
                if(!first_tag.empty()){
                    auto graph=challenge.graph;auto probe=sneak;
                    if(!graph.Dispatch(first_tag))throw std::runtime_error("sneak guard tag rejected");
                    for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::actor_trigger&&TriggerSneakActor(probe,e.actor_reference))woke=true;
                }
                if(!woke)throw std::runtime_error("room1_filch does not wake a sneak guard");
                auto restored=sneak;
                if(!RestoreSneakRuntime(restored,SaveSneakRuntime(sneak))||SaveSneakRuntime(restored)!=SaveSneakRuntime(sneak))
                    throw std::runtime_error("sneak checkpoint round trip failed");
                // Retail FlipendoVaseMing 'break' fires no Event: the authored vase
                // Event (tower_leftvase_base / StupidVases) reaches a SneakBaseStation,
                // but the port's Flipendo path must not lure Filch with it.
                const std::string vase_name=map_id==kLev4SneakMapId?"flipendovaseming1":"flipendovaseming0";
                const auto vase_actor=std::ranges::find_if(census.actors,[&](const auto& a){return AsciiFold(a.object_name)==vase_name;});
                if(vase_actor==census.actors.end())throw std::runtime_error("sneak lure vase is missing");
                const auto vase=std::ranges::find(candidate.challenge_props,vase_actor->actor_reference,&ChallengeProp::reference);
                if(vase==candidate.challenge_props.end()||!vase->breakable||!vase->spell_target)
                    throw std::runtime_error("sneak lure vase is not a breakable Flipendo target");
                const auto lures=[&](bool port_path){
                    auto graph=challenge.graph;auto probe=sneak;
                    if(!port_path||!SneakVaseBreaksSilently(true,vase->breakable))(void)graph.Signal(vase->reference);
                    (void)graph.Advance(1);bool lured=false;
                    for(const auto& e:graph.DrainEffects())if(e.kind==MapEventKind::actor_trigger&&TriggerSneakActor(probe,e.actor_reference))lured=true;
                    return lured;
                };
                // MapEventGraph clears the Event of HProps.FlipendoVase* after hashing, so even a raw Signal no
                // longer lures; the census still authors it.
                if(vase_actor->event.empty())throw std::runtime_error("sneak lure vase has no authored Event");
                if(const auto* node=challenge.graph.Find(vase->reference);node&&!node->event.empty())
                    throw std::runtime_error("the vase graph node still forwards its authored Event");
                if(lures(false))throw std::runtime_error("a signalled sneak vase lures Filch");
                if(lures(true))throw std::runtime_error("a broken sneak vase lures Filch");
                // Tower finale cast (Hub5.MirrorOuterCylObj puppets, QuidPlayer flyers) is cooked,
                // each flyer flies its ring with a 'fly' clip, and a Trigger on a vase Tag breaks it.
                const auto tower_cast=std::ranges::count_if(census.actors,[](const auto& a){return sneak_tower::IsTowerCastClass(AsciiFold(a.qualified_class_name));});
                const auto tower_drawn=std::ranges::count_if(census.actors,[&](const auto& a){return sneak_tower::IsTowerCastClass(AsciiFold(a.qualified_class_name))&&
                    std::ranges::any_of(candidate.characters,[&](const auto& d){return d.actor_reference==a.actor_reference;});});
                if(tower_drawn!=tower_cast)throw std::runtime_error("a sneak tower puppet or flyer has no cooked draw");
                const auto flyer_census=std::ranges::count_if(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)==sneak_tower::kFlyerClass;});
                if(std::cmp_not_equal(sneak.flyers.size(),flyer_census))throw std::runtime_error("a QuidPlayer flyer has no ring path");
                for(std::size_t i=0;i<sneak.flyers.size();++i){
                    const auto index=sneak.draw_of_flyer[i];
                    if(index<0)throw std::runtime_error("a QuidPlayer flyer has no draw");
                    if(const auto& d=candidate.characters[static_cast<std::size_t>(index)];!d.clips.contains("fly")&&!d.clips.contains("breathe")){  // the idle fallback keeps the first sequence
                        std::string names;for(const auto& [name,clip]:d.clips)names+=" "+name;
                        throw std::runtime_error("a QuidPlayer flyer has no fly or idle clip:"+names);}
                }
                unsigned vase_triggers=0;
                for(const auto& prop:candidate.challenge_props){
                    if(!prop.breakable)continue;
                    const auto actor=std::ranges::find(census.actors,prop.reference,&hpvr::wand::Hp1ActorVisual::actor_reference);
                    if(actor==census.actors.end()||!actor->tag_serialized||AsciiFold(actor->tag).starts_with("flipendovase"))continue;
                    auto graph=challenge.graph;bool reached=false;
                    if(graph.Dispatch(AsciiFold(actor->tag)))for(const auto& e:graph.DrainEffects())
                        reached=reached||(e.kind==MapEventKind::actor_trigger&&e.actor_reference==prop.reference&&SneakVaseBreaksOnTrigger(true,prop.breakable));
                    if(!reached)throw std::runtime_error("a tagged sneak vase does not receive its Trigger");
                    ++vase_triggers;
                }
                // Lev4_Sneak2: the room-4 weight puzzle (4 levitating blocks on 4 class-proximity
                // plates, 4 ElevatorTriggers raising 2 counterweights to keys +80/+176) and the story cast.
                std::string sneak2_report;
                if(map_id==kLev4Sneak2MapId){
                    CharmsRuntime charms;
                    if(!HasCharmsScene(map_id)||!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices,false,
                        map->counts.charms_blocks)||charms.blocks.size()!=4||charms.valid_plates.size()!=4)
                        throw std::runtime_error("Sneak2 Wingardium blocks or plates are incomplete");
                    auto doors=candidate.doors;ElevatorRuntime elevators;
                    if(!LoadElevatorRuntime(census,doors,elevators)||elevators.triggers.size()!=4||elevators.movers.size()!=2)
                        throw std::runtime_error("Sneak2 ElevatorTriggers or ElevatorMovers are not cooked");
                    const auto rise=[&](std::string_view tag)->float{
                        const auto t=std::ranges::find(elevators.triggers,std::string(tag),&sneak2::ElevatorTrigger::tag);
                        if(t==elevators.triggers.end()||!TriggerElevator(elevators,doors,t->actor_reference))throw std::runtime_error("Sneak2 elevator trigger missing");
                        DoorDraw* mover=nullptr;for(auto& d:doors)if(elevators.movers.contains(d.actor_reference)&&d.tag==t->event)mover=&d;
                        if(!mover)throw std::runtime_error("Sneak2 elevator mover missing");
                        for(unsigned i=0;i<600&&(mover->motion.moving||elevators.goals.contains(mover->actor_reference));++i){
                            (void)movers::Advance(mover->motion,1.F/60);(void)StepElevators(elevators,doors);}
                        return mover->motion.pose.offset_unreal[2];
                    };
                    const float w1=rise("room4_weight1_trig1"),w2=rise("room4_weight1_trig2");
                    if(std::abs(w1-80)>.01F||std::abs(w2-176)>.01F)throw std::runtime_error("Sneak2 counterweight keys differ from KeyPos 80/176: "+std::to_string(w1)+"/"+std::to_string(w2));
                    const auto cast=std::ranges::count_if(candidate.characters,[](const auto& d){const auto c=AsciiFold(d.class_name);
                        return c=="harrypotter.fred"||c=="harrypotter.george"||c=="tut1.tut1dumbledore";});
                    if(cast!=3)throw std::runtime_error("Sneak2 Fred, George or Dumbledore is not cooked");
                    sneak2_report=" wingardium_blocks=4 plates=4 elevators=4/2 weight1=80/176 story_cast=3";
                }
                std::cout<<"PREPARED_SNEAK=PASS map="<<map_id<<" scenes="<<challenge.scenes.size()<<" filch="<<filch<<" norris="<<norris
                    <<" guard_draws="<<drawn<<" guard_walk_clips="<<clipped<<" player=hub4.invisibleharry:"<<QuestHarryActor(map_id)
                    <<" gargoyles="<<lumos_scene.gargoyles.size()<<" lumos_platforms="<<lumos_scene.platforms.size()
                    <<" movers="<<candidate.doors.size()<<" first_toggle="<<(first_tag.empty()?"none":first_tag)<<" vase_lure=SILENT:"<<vase_name<<" tower_cast="<<tower_drawn<<" flyers="<<sneak.flyers.size()<<" vase_triggers="<<vase_triggers<<sneak2_report<<'\n';
            }
            // Lev5_FlyKeys campaign row. The metadata the Quest loader builds from this cook: referee roles,
            // three cutscenes, the key loop, 5 AngryKeys, Exitdoors/CamMover, torch blockers, the drawn
            // FlyingKey with its Fly clip and the mounted BroomHarry avatar.
            if(IsFlyKeysMap(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("winged keys player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                FlyKeysRuntime flykeys;BroomRuntime broom;ChallengeRuntime challenge;
                if(!LoadFlyKeysRuntime(census,start,yaw,flykeys,broom))
                    throw std::runtime_error("winged keys referee, keys or paths are incomplete: "+flykeys.metadata.error);
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes))
                    throw std::runtime_error("winged keys cutscenes or event graph are incomplete");
                const auto& m=flykeys.metadata;
                if(!challenge.scenes.contains(m.intro_scene)||!challenge.scenes.contains(m.fail_scene)||!challenge.scenes.contains(m.win_scene))
                    throw std::runtime_error("winged keys Intro/Fail/Win cutscenes are missing");
                if(m.angry_keys.size()!=5||m.exit_doors.size()!=2||!m.camera_crane||m.key_path.points.size()!=31)
                    throw std::runtime_error("winged keys census differs from Lev5_FlyKeys");
                for(const auto ref:m.exit_doors)if(std::ranges::find(candidate.doors,ref,&DoorDraw::actor_reference)==candidate.doors.end())
                    throw std::runtime_error("winged keys exit door is not cooked");
                if(std::ranges::find(candidate.doors,m.camera_crane,&DoorDraw::actor_reference)==candidate.doors.end())
                    throw std::runtime_error("winged keys camera crane mover is not cooked");
                const auto key=std::ranges::find(candidate.characters,m.key_reference,&CharacterDraw::actor_reference);
                if(key==candidate.characters.end())throw std::runtime_error("winged key mesh is not cooked");
                if(!key->clips.contains("fly")){std::string names;for(const auto& [name,clip]:key->clips)names+=name+" ";
                    throw std::runtime_error("winged key Fly clip is not cooked; clips: "+names);}
                const auto player=std::ranges::find_if(candidate.characters,[](const auto& d){return d.player;});
                BroomAvatar avatar;
                if(player==candidate.characters.end()||player->actor_reference!=m.player_reference||!BuildBroomAvatar(root,candidate.vertices,*player,avatar))
                    throw std::runtime_error("winged keys mounted BroomHarry avatar is incomplete");
                unsigned cast=0;
                for(const auto& d:candidate.characters){const auto cls=AsciiFold(d.class_name);
                    cast+=cls=="tut1.tut1ron"||cls=="tut1.tut1hermione"||cls=="hprops.rememberallbroom";}
                std::cout<<"PREPARED_FLYKEYS=PASS scenes="<<challenge.scenes.size()<<" key_points="<<m.key_path.points.size()
                    <<" angry_keys="<<m.angry_keys.size()<<" exit_doors="<<m.exit_doors.size()<<" crane_cameras="<<m.crane_cameras.size()
                    <<" blockers="<<m.blockers.blockers.size()<<" intro_cast="<<cast<<" movers="<<candidate.doors.size()
                    <<" characters="<<candidate.characters.size()<<'\n';
            }
            // Lev5_Chess campaign row.
            if(HasChessBoard(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("chess map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,UsesRetailDispatcherDelays(map_id)))
                    throw std::runtime_error("chess map scenes or event graph are incomplete");
                ChessRuntime chess;std::string chess_error;
                if(!LoadChessMetadata(census,start,yaw,candidate.characters,chess,&chess_error))
                    throw std::runtime_error("chess board rejected: "+chess_error);
                if(chess.blockers.empty())throw std::runtime_error("chess map has no BlockAll colliders");
                const auto& controller=chess.session.controller();
                // baseChar Cut*Anim loops (Tut1Ron0 on the ground) and the runtime ChessExplo/ChessTrail.
                unsigned cut_anims=0;
                for(auto& [ref,scene]:challenge.scenes)cut_anims+=BindChessCutAnims(scene,census,candidate.characters);
                for(const auto& d:candidate.characters)if(AsciiFold(d.class_name)=="tut1.tut1ron"&&(!d.clips.contains("ongrounddizzy")||!d.clips.contains("ongroundtalk"))){
                    std::string names;for(const auto& [name,clip]:d.clips)names+=name+" ";
                    throw std::runtime_error("chess Ron on-ground cutscene clips are not cooked; clips: "+names);}
                world_fx::World chess_fx;particle_fx::Frame fx_frame;fx_frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};
                fx_frame.yaw=yaw;fx_frame.meters_per_unit=kMetersPerUnrealUnit;
                const auto trails=AppendChessWorldFx(chess_fx,census,root/"System/HPParticle.u",fx_frame);
                if(chess_fx.runtime_classes.size()!=2||trails!=chess.piece_references.size())throw std::runtime_error("chess ChessExplo/ChessTrail classes did not load");
                std::cout<<"PREPARED_CHESS=PASS scenes="<<challenge.scenes.size()<<" pieces="<<chess.piece_references.size()
                    <<" board="<<chess.board_reference<<" exit="<<controller.exit_event()<<" movers="<<candidate.doors.size()
                    <<" cast="<<candidate.characters.size()<<" blockers="<<chess.blockers.size()
                    <<" cut_anims="<<cut_anims<<" fx_classes="<<chess_fx.runtime_classes.size()<<" trails="<<trails<<'\n';
            }
            // Lev5_Final campaign row, the finale runtime the Quest loader builds from this cook and the
            // owned level.
            if(HasFinaleRuntime(map_id)){
                const auto package=root/map->package_path;
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("finale map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,true))
                    throw std::runtime_error("finale map scenes or event graph are incomplete");
                BindMoverAuthoring(candidate.doors,census);
                FinaleScene finale;std::string error;
                if(!LoadFinaleScene(root,package,census,QuestLevelStem(map->package_path),start,yaw,finale,&error)||
                   !BindFinaleActors(finale,census,candidate.doors,&error))
                    throw std::runtime_error("finale level rejected: "+error);
                const auto& r=finale.runtime;
                const auto bound_blocks=std::ranges::count_if(finale.block_doors,[](int d){return d>=0;});
                if(r.level.flip_blocks.size()!=4||finale.block_boxes.size()!=4||bound_blocks!=4)
                    throw std::runtime_error("finale corridor GridMovers do not bind to cooked movers");
                std::optional<finale::FinaleExit> exit;
                for(const auto& book:r.level.storybooks)if(auto e=finale::ResolveStoryBookExit(r.level,book.tag);e&&!e->end_game)exit=e;
                if(!exit||exit->next_stem!=map->next_stem)throw std::runtime_error("finale storybook exit does not reach snapes_office");
                const auto cast=[&](std::int32_t ref){
                    const auto a=std::ranges::find(candidate.characters,ref,&CharacterDraw::actor_reference);
                    return a==candidate.characters.end()?std::size_t{0}:a->clips.size();};
                if(!cast(finale.boss_ref)||!cast(finale.flip_ref))throw std::runtime_error("BossQuirrel/BossQuirrelFlip cast is not cooked");
                // skvoldemortAnims: Walk, walk_b, strafe_r, strafe_l, Breathe, cast, cast2, hit, Die, mad.
                if(const auto boss=std::ranges::find(candidate.characters,finale.boss_ref,&CharacterDraw::actor_reference);
                   boss->clips.size()!=10||!std::ranges::all_of(std::array{"walk","walk_b","strafe_r","strafe_l","breathe","mad","cast"},
                       [&](const char* clip){return boss->clips.contains(clip);}))
                    throw std::runtime_error("BossQuirrel locomotion/taunt clips are not cooked");
                std::cout<<"PREPARED_FINAL=PASS scenes="<<challenge.scenes.size()<<" targets="<<finale.targets.size()
                    <<" columns="<<r.columns.size()<<" gargoyles="<<r.gargoyles.size()<<" blocks="<<bound_blocks
                    <<" storybooks="<<r.level.storybooks.size()<<" exit="<<exit->next_stem<<" book="<<exit->book
                    <<" boss_clips="<<cast(finale.boss_ref)<<" flip_clips="<<cast(finale.flip_ref)
                    <<" characters="<<candidate.characters.size()<<" movers="<<candidate.doors.size()<<'\n';
            }
            // Snapes_Office, the ending the Quest loader builds from this cook:
            // the cast, both cutscenes, a cooked bean mesh per spawner and the book-16 relay.
            if(HasEndingScene(map_id)){
                const auto package=root/map->package_path;
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("ending map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,true,true,true))
                    throw std::runtime_error("ending map scenes or event graph are incomplete");
                EndingScene ending;std::string error;
                if(!LoadEndingScene(census,start,yaw,candidate.beans,nullptr,ending,&error))throw std::runtime_error("ending level rejected: "+error);
                const auto clips=[&](std::int32_t ref){
                    const auto a=std::ranges::find(candidate.characters,ref,&CharacterDraw::actor_reference);
                    return a==candidate.characters.end()?std::size_t{0}:a->clips.size();};
                const auto has_clip=[&](std::int32_t ref,const char* clip){
                    const auto a=std::ranges::find(candidate.characters,ref,&CharacterDraw::actor_reference);
                    return a!=candidate.characters.end()&&a->clips.contains(clip);};
                if(!clips(ending.level.snape)||!clips(ending.level.fred)||!clips(ending.level.george))
                    throw std::runtime_error("CutSnape / Tut1Fred / george cast is not cooked");
                const auto clip_list=[&](std::int32_t ref){std::string list;
                    if(const auto a=std::ranges::find(candidate.characters,ref,&CharacterDraw::actor_reference);a!=candidate.characters.end())
                        for(const auto& [name,clip]:a->clips)list+=(list.empty()?"":",")+name;
                    return list;};
                // CutSnape's Walk has no sampleable track map (the reader skips it, as on maps 17/18).
                for(const char* clip:{"look_around","jellybeans","idlefromjellybeans"})
                    if(!has_clip(ending.level.snape,clip))throw std::runtime_error(std::string("CutSnape clip missing: ")+clip+" (cooked "+clip_list(ending.level.snape)+")");
                for(const auto ref:{ending.level.fred,ending.level.george})for(const char* clip:{"plot","laugh","run"})  // trot is not sampleable; Moveto uses run
                    if(!has_clip(ref,clip))throw std::runtime_error(std::string("twin clip missing: ")+clip+" (cooked "+clip_list(ref)+")");
                const auto credits=std::ranges::count_if(challenge.graph.nodes(),[&](const MapEventNode& n){return n.actor_reference==ending.level.plan.credits_relay;});
                std::cout<<"PREPARED_ENDING=PASS scenes="<<challenge.scenes.size()<<" bean_spawners="<<ending.level.beans.size()
                    <<" bean_meshes="<<ending.bean_mesh.size()<<" dispatchers="<<ending.level.dispatchers<<" cabinet_doors="<<ending.level.cabinet_doors
                    <<" music="<<ending.level.music_events<<" credits_relay="<<credits<<" snape_clips="<<clips(ending.level.snape)
                    <<" fred_clips="<<clips(ending.level.fred)<<" george_clips="<<clips(ending.level.george)
                    <<" characters="<<candidate.characters.size()<<" movers="<<candidate.doors.size()<<'\n';
            }
            if(map_id==kHogwartsReturnMapId){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0)
                    throw std::runtime_error("return map player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                ChallengeRuntime challenge;ReturnMetadata metadata;
                if(!LoadChallengeMetadata(census,start,yaw,challenge,16,true)||!LoadReturnMetadata(census,start,yaw,metadata)||
                   !ResolveReturnRoutes(census,hpvr::wand::inspect_hp1_navigation(root/map->package_path),start,yaw,metadata))
                    throw std::runtime_error("return map event graph or flight routes are incomplete");
                ReturnRuntime battle;
                if(!LoadReturnOwls(census,hpvr::wand::inspect_hp1_navigation(root/map->package_path),start,yaw,battle.owls)||battle.owls.size()!=2)
                    throw std::runtime_error("return map owl delivery routes are missing");
                auto delivery_cast=candidate.characters;
                for(const auto& owl:battle.owls)if(owl.departure.empty()||!LaunchReturnOwl(battle,delivery_cast,owl.tag))
                    throw std::runtime_error("owl departure path or trigger is missing");
                unsigned deliveries=0;
                for(unsigned frame=0;frame<6000;++frame){
                    AdvanceReturnOwls(battle,delivery_cast,.01F);
                    for(auto& owl:battle.owls)if(owl.drop_pending){++deliveries;owl.drop_pending=false;}
                }
                for(const auto& owl:battle.owls)if(!owl.arrived||owl.flying||!owl.scroll_visible)
                    throw std::runtime_error("owl failed to deliver and leave");
                if(deliveries!=2)throw std::runtime_error("owl delivery repeated or missing");
                const auto neville=std::ranges::find_if(candidate.characters,[](const auto& a){return a.actor_reference==1086;});
                if(neville==candidate.characters.end()||!neville->clips.contains("nevilleremeberallwalk"))
                    throw std::runtime_error("Neville walk animation missing");
                if(metadata.merchant!=1043||metadata.sale_price!=25||AsciiFold(metadata.sale_scene)!="beanscs")
                    throw std::runtime_error("Fred card sale differs from authored price or scene");
                {
                    const auto harry=std::ranges::find_if(candidate.characters,[](const auto& a){return a.player;});
                    if(harry==candidate.characters.end()||!harry->clips.contains("run")||!harry->clips.contains("breathe")||
                        harry->clips.at("run").frame_count<2)throw std::runtime_error("reflected Harry locomotion clip missing");
                    const auto& scene=challenge.scenes.at(2222);
                    auto actors=candidate.characters;
                    FaceReturnCinematicTarget(scene,actors);
                    const auto player=std::ranges::find_if(actors,[](const auto& a){return a.player;});
                    const auto exit=std::ranges::find_if(scene.locations,[](const auto& l){return AsciiFold(l.alias)=="locname1";});
                    if(exit==scene.locations.end())throw std::runtime_error("castle exit mark missing");
                    const auto delta=SubtractVector(exit->position,AddVector(player->base_origin,player->cutscene_offset));
                    if(std::cos(player->yaw-std::atan2(delta[0],delta[2]))<.999F)
                        throw std::runtime_error("castle exit faces away from final mark");
                    std::cout<<"PREPARED_PLAYER_PRESENTATION=PASS reflection_run=YES exit_facing=OUTWARD\n";
                }
                if(!RestoreCardGroundClearance(candidate.vertices,candidate.beans,candidate.collision))
                    throw std::runtime_error("card render bounds are invalid");
                unsigned grounded_cards=0;
                for(const auto& card:candidate.beans)if(card.kind==2||card.kind==4){
                    if(!std::isfinite(card.card_floor))throw std::runtime_error("card landing has no floor");
                    for(float scale:{0.F,1.F,2.F,3.F})
                        if(CardRenderHeight(card,card.position[1]-.06F,scale)+scale*card.card_min_y<card.card_floor+.119F)
                            throw std::runtime_error("card intersects floor during pickup");
                    ++grounded_cards;
                }
                if(!grounded_cards)throw std::runtime_error("return map cards missing");
                std::cout<<"PREPARED_CARD_CLEARANCE=PASS cards="<<grounded_cards<<" scales=0,1,2,3\n";
                std::cout<<"PREPARED_RETURN_DELIVERY=PASS owls=2 scrolls=2 departures=2 neville_walk=YES sale_price=25\n";
                {
                    auto girl=*std::ranges::find_if(candidate.characters,[](const auto& actor){return actor.actor_reference==962;});
                    const auto& scene=challenge.scenes.at(1883);
                    const auto mark=[&](std::string_view alias){
                        for(const auto& loc:scene.locations)if(AsciiFold(loc.alias)==alias)return loc.position;
                        throw std::runtime_error("student route mark missing");
                    };
                    auto graph=challenge.graph;auto zones=challenge.spatial;std::vector<int> contacts;
                    const auto from=mark("locname1"),to=mark("locname2");
                    for(unsigned step=0;step<=100;++step){
                        girl.cutscene_offset=SubtractVector(AddVector(from,ScaleVector(SubtractVector(to,from),float(step)/100)),girl.base_origin);
                        for(auto& zone:zones)if(zone.reference==1355||zone.reference==1789){
                            const bool inside=CharacterTouchesProximity(girl,zone);
                            if(inside&&!zone.inside){contacts.push_back(zone.reference);graph.Touch(zone.reference);}
                            zone.inside=inside;
                        }
                    }
                    if(contacts!=std::vector<int>{1355,1789})throw std::runtime_error("student door contacts are not open-then-close");
                    unsigned moves=0;for(const auto& event:graph.DrainEffects())
                        moves+=event.kind==MapEventKind::mover_trigger&&(event.actor_reference==2279||event.actor_reference==1603);
                    if(moves!=4)throw std::runtime_error("student door did not toggle both leaves twice");
                    auto doors=candidate.doors;OrientReturnStudentDoors(doors);unsigned leaves=0;
                    for(auto& door:doors)if(door.actor_reference==2279||door.actor_reference==1603){
                        std::array<float,3> center{};
                        for(std::size_t i=door.first_vertex;i<door.first_vertex+door.vertex_count;++i)
                            for(unsigned axis=0;axis<3;++axis)center[axis]+=candidate.vertices[i].position[axis]/float(door.vertex_count);
                        const auto opened=movers::TransformPoint(center,door.placement,door.motion.keys[1]);
                        if(DotVector(SubtractVector(opened,center),SubtractVector(to,from))<=0)
                            throw std::runtime_error("student door swings toward approaching pupil");
                        if(!movers::Start(door.motion,true))throw std::runtime_error("student door cannot open");
                        (void)movers::Advance(door.motion,door.open_seconds+1);
                        if(!movers::Start(door.motion,false))throw std::runtime_error("student door cannot close");
                        (void)movers::Advance(door.motion,door.close_seconds+door.open_seconds+1);
                        if(door.motion.current!=0||door.motion.moving)throw std::runtime_error("student door remains open");
                        ++leaves;
                    }
                    if(leaves!=2)throw std::runtime_error("student door leaves missing");
                    std::cout<<"PREPARED_STUDENT_DOOR=PASS contacts=2 leaves=2 order=OPEN_CLOSE swing=AWAY_FROM_PUPIL\n";
                }
                for(const auto& a:census.actors)if(a.actor_reference==1588){
                    const auto origin=ActorLocalPosition(a,start,yaw);
                    for(float rate:{72.F,90.F,120.F})for(float speed:{4.F,6.F}){
                        const float dt=1/rate;
                        auto position=AddVector(origin,{3,-2.56F+kPlayerCapsuleHalfHeightMeters,0});
                        const std::array<std::array<float,3>,4> offsets{{{3,0,2.58F},{3,0,-1.72F},{3,0,1.98F},{3,0,-1.72F}}};
                        for(unsigned ledge=0;ledge<offsets.size();++ledge){
                            auto dir=SubtractVector(AddVector(origin,offsets[ledge]),position);dir[1]=0;
                            const auto request=ScaleVector(dir,speed*dt/std::hypot(dir[0],dir[2]));
                            JumpMotion jump;ClimbMotion climb;
                            if(!StartJump(candidate.collision,position,jump))throw std::runtime_error("inner secret jump not on floor");
                            for(unsigned frame=0;frame<unsigned(rate*4)&&jump.active;++frame){
                                LocomotionMove move;StepJump(candidate.collision,jump,position,request,dt,&move);
                                position=AddVector(position,move.displacement);
                                if(jump.active&&BeginClimb(candidate.collision,position,request,&climb,.04F))jump={};
                            }
                            if(!climb.active)throw std::runtime_error("inner secret ledge "+std::to_string(ledge)+" not caught at "+std::to_string(rate)+" Hz");
                            for(unsigned frame=0;frame<unsigned(rate*4)&&climb.active;++frame){
                                LocomotionMove move;
                                if(!StepClimb(candidate.collision,climb,position,dt*1.6F,&move))throw std::runtime_error("inner secret mantle interrupted");
                                position=AddVector(position,move.displacement);
                            }
                            if(climb.active||OverlapsCollisionWall(candidate.collision,position))throw std::runtime_error("inner secret mantle has no clear landing");
                        }
                        if(position[1]-kPlayerCapsuleHalfHeightMeters<origin[1]+6.87F)
                            throw std::runtime_error("secret route did not reach the upper exit");
                    }
                    std::cout<<"PREPARED_SECRET_ROUTE=PASS jumps=4 rates=72,90,120 speeds=WALK_SPRINT upper_exit=YES\n";
                    for(float setback:{.46F,.8F,1.2F}){
                        auto position=AddVector(origin,{-setback,-2.56F+kPlayerCapsuleHalfHeightMeters,0});
                        JumpMotion jump;ClimbMotion climb;
                        if(!StartJump(candidate.collision,position,jump))throw std::runtime_error("mirror approach cannot jump from floor");
                        for(unsigned frame=0;frame<180&&jump.active;++frame){
                            LocomotionMove move;
                            StepJump(candidate.collision,jump,position,{.03F,0,0},.02F,&move);
                            position=AddVector(position,move.displacement);
                            if(jump.active&&BeginClimb(candidate.collision,position,{.03F,0,0},&climb,.04F))jump={};
                        }
                        std::cout<<"MIRROR_JUMP setback="<<setback<<" grabbed="<<climb.active<<" position="<<position[0]<<','<<position[1]<<','<<position[2]<<'\n';
                        if(!climb.active)throw std::runtime_error("mirror full jump did not catch ledge");
                    }
                    ClimbMotion airborne;
                    const auto near_edge=AddVector(origin,{-.46F,-2.56F+.95F+kPlayerCapsuleHalfHeightMeters,0});
                    if(!BeginClimb(candidate.collision,near_edge,{.03F,0,0},&airborne,.04F))
                        throw std::runtime_error("airborne mirror-secret ledge grab rejected");
                    auto position=near_edge;
                    for(unsigned frame=0;frame<200&&airborne.active;++frame){
                        LocomotionMove move;
                        if(!StepClimb(candidate.collision,airborne,position,.02F,&move))
                            throw std::runtime_error("mirror-secret mantle interrupted by geometry");
                        position=AddVector(position,move.displacement);
                    }
                    if(airborne.active)throw std::runtime_error("mirror-secret mantle never finishes");
                    std::cout<<"PREPARED_SECRET_MANTLE=PASS airborne_grab=YES landing_clearance=YES\n";
                }
                ReturnMalfoyRuntime malfoy_battle;
                if(!ConfigureReturnMalfoy(census,start,yaw,candidate.characters,malfoy_battle)||
                   malfoy_battle.actor!=572||malfoy_battle.rails!=std::array<std::int32_t,2>{635,641})
                    throw std::runtime_error("Malfoy arena or combat animations are incomplete");
                auto malfoy_cast=candidate.characters;auto malfoy_graph=challenge.graph;
                if(!malfoy::Activate(malfoy_battle.motion,malfoy_battle.config,malfoy_battle.config.rail_start))
                    throw std::runtime_error("Malfoy encounter rejected");
                unsigned cracker_throws=0,music_starts=0,malfoy_defeats=0;
                for(unsigned frame=0;frame<30000&&malfoy_battle.motion.phase!=malfoy::Phase::Complete;++frame){
                    if(cracker_throws>=3&&malfoy_battle.motion.phase==malfoy::Phase::Patrol)
                        (void)malfoy::Hit(malfoy_battle.motion,malfoy_battle.config);
                    const auto step=AdvanceReturnMalfoy(malfoy_battle,malfoy_cast,malfoy_graph,.01F,malfoy_battle.player_boundary);
                    if(step.throw_projectile){++cracker_throws;
                        if(step.projectile_fuse!=(cracker_throws%3==0?2.75F:4.5F))throw std::runtime_error("Malfoy cracker fuse sequence differs");}
                    for(const auto& effect:malfoy_graph.DrainEffects()){
                        music_starts+=effect.actor_reference==1173;
                        malfoy_defeats+=effect.kind==MapEventKind::cutscene_start&&effect.actor_reference==1552;
                    }
                }
                if(cracker_throws!=3||music_starts!=1||malfoy_defeats!=1||malfoy_battle.motion.phase!=malfoy::Phase::Complete)
                    throw std::runtime_error("Malfoy encounter events differ from authored sequence");
                std::cout<<"PREPARED_MALFOY=PASS rails=2 hits=3 throws=3 short_fuse=1 music=1 defeat_scene=1\n";
                std::vector<GpuVertex> apple_vertices;std::vector<std::uint8_t> apple_pixels;
                {
                    std::vector<GpuVertex> vertices;std::vector<std::uint8_t> pixels;std::uint32_t layers=0;ReturnCrackerVisual visual;
                    if(!LoadReturnCracker(root,vertices,pixels,layers,visual)||visual.clips.size()!=4||visual.total!=vertices.size())
                        throw std::runtime_error("original firecracker model or animations failed to load");
                    std::cout<<"PREPARED_FIRECRACKER=PASS vertices="<<visual.total<<" clips="<<visual.clips.size()<<'\n';
                }
                std::uint32_t apple_layers=0;ReturnAppleVisual apple_visual;
                if(!LoadReturnApple(root,apple_vertices,apple_pixels,apple_layers,apple_visual)||
                   !apple_visual.count||apple_visual.count!=apple_vertices.size()||
                   apple_pixels.size()!=static_cast<std::size_t>(apple_layers)*256*256*4)
                    throw std::runtime_error("Peeves original apple model or texture failed to load");
                std::cout<<"PREPARED_PEEVES_APPLE=PASS vertices="<<apple_visual.count<<" layers="<<apple_layers<<'\n';
                if(!ConfigureReturnPeeves(battle,metadata,candidate.characters))
                    throw std::runtime_error("Peeves battle animation or route data is incomplete");
                auto battle_cast=candidate.characters;
                if(!TriggerReturnPeeves(battle,battle_cast))throw std::runtime_error("Peeves battle trigger rejected");
                auto battle_graph=challenge.graph;
                unsigned victories=0,throws=0,victory_scenes=0,exit_doors=0;
                for(unsigned frame=0;frame<30000&&battle.battle.motion.phase!=peeves::Phase::Complete;++frame){
                    // Let the first station attack finish before testing all four hits.
                    if(throws&&battle.battle.motion.phase==peeves::Phase::Taunt)(void)peeves::Hit(battle.battle);
                    const auto step=AdvanceReturnPeeves(battle,battle_cast,battle_graph,.01F,{1000,1000,1000});
                    auto restored_battle=battle;
                    const auto bank=SaveReturnBattle(battle);
                    if(!RestoreReturnBattle(restored_battle,bank)||SaveReturnBattle(restored_battle)!=bank)
                        throw std::runtime_error("Peeves checkpoint round trip failed");
                    throws+=step.presentation.throw_projectile;victories+=step.presentation.completed;
                    (void)battle_graph.Advance(.01F);
                    for(const auto& effect:battle_graph.DrainEffects()){
                        victory_scenes+=effect.kind==MapEventKind::cutscene_start&&effect.actor_reference==1766;
                        exit_doors+=effect.kind==MapEventKind::mover_trigger&&effect.actor_reference==1456;
                    }
                }
                if(victories!=1||throws!=1||victory_scenes!=1||exit_doors!=1||battle.battle.motion.hits_left!=0||
                   battle.battle.motion.phase!=peeves::Phase::Complete||!battle_graph.healthy()||
                   !battle_graph.Find(metadata.peeves_actor)||!battle_graph.Find(metadata.peeves_actor)->signaled)
                    throw std::runtime_error("Peeves authored battle simulation failed");
                std::cout<<"PREPARED_PEEVES_BATTLE=PASS hits=4 throw_events=1 defeat_events=1 victory_scenes=1 exit_doors=1 departure=COMPLETE\n";
                if(metadata.opening_scene!=1550||metadata.peeves_actor!=1017||metadata.harry_actor!=448||
                    metadata.malfoy_actor!=572||metadata.entrance.first_path!=800||metadata.entrance.station!=510||
                    metadata.patrol.size()!=4||candidate.doors.size()!=22)
                    throw std::runtime_error("return map identities differ: opening="+std::to_string(metadata.opening_scene)+
                        " peeves="+std::to_string(metadata.peeves_actor)+" harry="+std::to_string(metadata.harry_actor)+
                        " malfoy="+std::to_string(metadata.malfoy_actor)+" patrol="+std::to_string(metadata.patrol.size())+
                        " movers="+std::to_string(candidate.doors.size()));
                const auto chest_count=std::ranges::count_if(candidate.challenge_props,[](const auto& p){return chest::IsChest(p.name);});
                const auto cards=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==4;});
                const auto frogs=std::ranges::count_if(candidate.beans,[](const auto& b){return b.kind==1;});
                if(chest_count!=5||cards!=3||frogs!=3)
                    throw std::runtime_error("return map rewards differ: chests="+std::to_string(chest_count)+
                        " cards="+std::to_string(cards)+" frogs="+std::to_string(frogs));
                for(const auto& prop:candidate.challenge_props)if(chest::IsChest(prop.name)&&
                    (!prop.spell_target||!prop.animation_frames||!prop.settled_frames))
                    throw std::runtime_error("return map chest animation missing");
                std::cout<<"PREPARED_RETURN=PASS scenes=16 movers=22 patrol_stations=4 chests=5 cards=3 frogs=3\n";
                for(const auto& leg:metadata.patrol)
                    std::cout<<"PEEVES_ROUTE first="<<leg.first_path<<" station="<<leg.station<<'\n';
                const std::array<std::pair<int,int>,4> expected_patrol{{{807,797},{820,849},{813,507},{771,510}}};
                for(unsigned i=0;i<expected_patrol.size();++i)if(metadata.patrol[i].first_path!=expected_patrol[i].first||
                    metadata.patrol[i].station!=expected_patrol[i].second)
                    throw std::runtime_error("Peeves patrol does not return through its authored final path");
            }
            if(map_id==kCharmsTrainingMapId){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0)
                    throw std::runtime_error("prepared charms player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                CharmsRuntime charms;ChallengeRuntime challenge;
                if(!LoadCharmsMetadata(root,census,start,yaw,candidate.challenge_props,charms,&candidate.vertices)||
                   !LoadChallengeMetadata(census,start,yaw,challenge,23)||
                   !ValidateCharmsSceneLayout(challenge,charms,candidate.doors.size(),candidate.fixture_actors,candidate.characters))
                    throw std::runtime_error("prepared charms runtime metadata mismatch");
                unsigned chests=0,rewards=0,cards=0;
                const auto mirrors=FindMirrorSurfaces(candidate.vertices,candidate.map_vertices);
                if(mirrors.size()!=3||std::ranges::count_if(mirrors,[](const auto& m){return std::abs(m.normal[1])>.99F;})!=1)
                    throw std::runtime_error("prepared charms must contain two wall mirrors and one reflecting pool");
                for(const auto& mirror:mirrors)std::cout<<"PREPARED_MIRROR normal="<<mirror.normal[0]<<','<<mirror.normal[1]<<','<<mirror.normal[2]
                    <<" center="<<mirror.center[0]<<','<<mirror.center[1]<<','<<mirror.center[2]<<'\n';
                for(const auto& prop:candidate.challenge_props)if(prop.name=="hprops.knight"){
                    auto center=ScaleVector(AddVector(prop.minimum,prop.maximum),.5F);center[1]=prop.minimum[1];
                    std::cout<<"PREPARED_KNIGHT ref="<<prop.reference<<" foot="<<center[0]<<','<<center[1]<<','<<center[2]<<'\n';
                    float visible_top=-1e9F;
                    for(unsigned i=0;i+2<candidate.map_vertices;i+=3){
                        if(candidate.vertices[i].polygon_flags&1U)continue;
                        std::vector<GpuVertex> tri(candidate.vertices.begin()+i,candidate.vertices.begin()+i+3);
                        const auto faces=BuildCollisionTriangles(tri,3);
                        for(const auto& face:faces){float h=0;if(CollisionTriangleHeightAtXZ(face,center[0],center[2],&h)&&
                            h<center[1]+.05F&&h>center[1]-.8F)visible_top=std::max(visible_top,h);}
                    }
                    if(std::abs(visible_top-center[1])>.015F) // authored: half a unit off the block
                        throw std::runtime_error("prepared knight is not grounded on its visible pedestal");
                }
                unsigned attached_stars=0;
                auto moving_doors=candidate.doors;auto moving_pickups=candidate.beans;
                for(auto& door:moving_doors)if(door.tag=="secretjumpledge"){
                    (void)movers::Start(door.motion,true);
                    for(unsigned i=0;i<100;++i)(void)movers::Advance(door.motion,.05F);
                }
                UpdateCharmsPickupAttachments(charms,moving_doors,moving_pickups);
                for(const auto& pickup:moving_pickups)if(pickup.kind==3&&charms.prop_attachments.contains(pickup.actor_reference)){
                    ++attached_stars;
                    if(std::abs(pickup.attachment_offset[1]-8.64F)>.005F||BeanWorldPosition(pickup)==pickup.position)
                        throw std::runtime_error("prepared final star does not follow the lifted platform");
                }
                if(attached_stars!=1)throw std::runtime_error("prepared final star attachment is missing");
                auto entry_doors=candidate.doors;
                if(OpenCharmsCutsceneDoors(1526,entry_doors)<=0)throw std::runtime_error("entry door does not open for Harry");
                for(auto& door:entry_doors)for(unsigned i=0;i<100;++i)(void)movers::Advance(door.motion,.05F);
                if(CloseCharmsEntryDoors(entry_doors)<=0)throw std::runtime_error("entry door does not close after Harry");
                for(auto& door:entry_doors)for(unsigned i=0;i<100;++i)(void)movers::Advance(door.motion,.05F);
                if(CloseCharmsEntryDoors(entry_doors)!=0)throw std::runtime_error("closed entry door would hold player control");
                std::cout<<"PREPARED_C70=PASS mirrors=3 grounded_knights=4 attached_stars=1 entry_door=OPEN_CLOSE\n";
                auto classroom_doors=candidate.doors;
                if(OpenCharmsCutsceneDoors(1878,classroom_doors)<=0)throw std::runtime_error("professor return door does not open");
                for(auto& door:classroom_doors)for(unsigned i=0;i<100;++i)(void)movers::Advance(door.motion,.05F);
                if(CloseCharmsDoors(classroom_doors,"aloroom2",true)<=0)throw std::runtime_error("professor return door does not close");
                for(auto& door:classroom_doors)for(unsigned i=0;i<100;++i)(void)movers::Advance(door.motion,.05F);
                if(CloseCharmsDoors(classroom_doors,"aloroom2",true)!=0)throw std::runtime_error("classroom door closure never finishes");
                std::cout<<"PREPARED_CLASSROOM_RETURN=PASS sequence=OPEN_CROSS_CLOSE\n";
                for(int ref:{1989,1990,2018,1979,1546,1547}){
                    auto scene=challenge.scenes.at(ref);scene.camera_target="locname1";
                    if(!CharmsFirstPersonFocus(scene,candidate.characters))throw std::runtime_error("charms reveal has no authored focus");
                }
                if(!CharmsFirstPersonFocus(challenge.scenes.at(1411),candidate.characters))
                    throw std::runtime_error("charms exit has no authored destination");
                std::cout<<"PREPARED_C71=PASS reveal_targets=6 exit_destination=VALID\n";
                auto collision=candidate.collision;const auto static_count=collision.size();
                for(const auto& door:candidate.doors){
                    std::vector<GpuVertex> vertices(candidate.vertices.begin()+door.first_vertex,candidate.vertices.begin()+door.first_vertex+door.vertex_count);
                    auto extra=BuildCollisionTriangles(vertices,vertices.size());collision.insert(collision.end(),extra.begin(),extra.end());
                }
                AppendCharmsCollision(charms,collision);
                for(auto& [ref,block]:charms.blocks){
                    const auto box=CharmsBlockBounds(block);
                    const auto center=ScaleVector(AddVector(box.minimum,box.maximum),.5F);
                    const auto lift=charms_block::Advance(block.motion,box,AddVector(center,{0,1,0}),true,.05F,15,
                        collision,static_count,block.collision_first,block.collision_count,block.collision_yaw);
                    std::cout<<"PREPARED_BLOCK_LIFT ref="<<ref<<" rise="<<lift.offset[1]<<'\n';
                    if(std::abs(lift.offset[1]-.2F)>.001F)
                        throw std::runtime_error("prepared levitation block is wedged in starting geometry");
                }
                const auto sky_count=std::count_if(candidate.vertices.begin(),candidate.vertices.begin()+candidate.map_vertices,
                    [](const auto& vertex){return (vertex.polygon_flags&kBroomSkyFlag)!=0;});
                if(sky_count!=36)throw std::runtime_error("prepared balcony sky must contain only its six authored faces");
                std::cout<<"PREPARED_BALCONY_SKY=PASS vertices="<<sky_count<<'\n';
                for(const auto& prop:candidate.challenge_props)if(chest::IsChest(prop.name)){
                    if(!prop.spell_target||prop.animation_frames!=74||prop.settled_frames!=6)
                        throw std::runtime_error("prepared chest animation is incomplete");
                    ++chests;
                    for(const auto& reward:candidate.beans)if(reward.source_actor==prop.reference){++rewards;cards+=reward.kind==4;}
                }
                if(chests!=11||rewards!=50||cards!=1||charms.valid_plates.size()!=9)
                    throw std::runtime_error("prepared charms rewards or plates are incomplete");
                std::cout<<"PREPARED_CHARMS=PASS scenes=23 blocks=7 plates=9 chests=11 rewards=50 chest_cards=1\n";
            }
            // Lev2_RemChase campaign row: the chase runtime the Quest loader builds.
            if(IsRemembrallChase(map_id)){
                const auto census=hpvr::wand::inspect_hp1_actor_visuals(root/map->package_path);
                hpvr_hp1_player_start_report start{};
                if(hpvr_hp1_load_player_start_utf8((root/map->package_path).string().c_str(),kMetersPerUnrealUnit,0,&start)!=0||!UprightPlayerStart(start))
                    throw std::runtime_error("chase player start is invalid");
                const float yaw=start.rotation_units[1]*kTau/65536;
                RemChaseRuntime chase;BroomRuntime flight;ChallengeRuntime challenge;
                if(!LoadRemChaseRuntime(census,start,yaw,chase,flight)||
                   !LoadChallengeMetadata(census,start,yaw,challenge,map->counts.challenge_scenes,false,false,UsesRetailDispatcherDelays(map_id)))
                    throw std::runtime_error("chase metadata or cutscenes are incomplete");
                const auto& m=chase.metadata;
                const auto draco=std::ranges::find(candidate.characters,m.draco_reference,&CharacterDraw::actor_reference);
                const auto harry=std::ranges::find(candidate.characters,m.player_reference,&CharacterDraw::actor_reference);
                if(draco==candidate.characters.end()||harry==candidate.characters.end())
                    throw std::runtime_error("chase BroomDraco or BroomHarry is not cooked");
                unsigned draco_clips=0;std::string missing;
                for(const auto* clip:{"fly_forward","look_back","throw_back","taunt","spin_out","bumped","hover_idle"}){
                    // The idle sequence (Fly_forward) is cooked as "breathe".
                    if(draco->clips.contains(clip)||(std::string_view(clip)=="fly_forward"&&draco->clips.contains("breathe")))++draco_clips;
                    else missing+=std::string(missing.empty()?"":",")+clip;
                }
                if(draco_clips!=7)throw std::runtime_error("chase BroomDraco clips are incomplete: "+missing);
                if(challenge.scenes.size()!=2||!challenge.scenes.contains(m.intro_scene)||!challenge.scenes.contains(m.win_scene)||
                   m.blockers.blockers.size()!=45||m.arrows.size()!=5||m.draco_main.points.size()!=46)
                    throw std::runtime_error("chase census differs from Lev2_RemChase");
                std::cout<<"PREPARED_REMCHASE=PASS scenes="<<challenge.scenes.size()<<" blockers="<<m.blockers.blockers.size()
                    <<" arrows="<<m.arrows.size()<<" draco_points="<<m.draco_main.points.size()<<" path_uu="<<static_cast<long>(m.draco_main.length)
                    <<" draco_clips="<<draco_clips<<"/7"<<(missing.empty()?"":" missing_clips=")<<missing
                    <<" characters="<<candidate.characters.size()<<" movers="<<candidate.doors.size()<<'\n';
                // The 5 RememberallChaseArrow signs are drawn (challenge props with geometry),
                // and the Bludger / Remembrall mesh pools are cooked hidden, never spell targets.
                const auto arrows=std::ranges::count_if(candidate.challenge_props,[](const ChallengeProp& p){
                    return p.name=="hprops.rememberallchasearrow"&&p.count>0;});
                if(arrows!=5)throw std::runtime_error("chase arrow signs are not drawn: "+std::to_string(arrows));
                const auto pools=gameplay_visuals::GameplayMeshesFor(map_id,census);
                std::size_t pooled=0;
                for(const auto& pool:pools){
                    const auto draw=std::ranges::find(candidate.characters,pool.reference,&CharacterDraw::actor_reference);
                    if(draw==candidate.characters.end()||draw->enabled||!draw->clips.contains("breathe")||draw->vertex_count==0)
                        throw std::runtime_error("chase gameplay mesh pool draw missing: "+std::to_string(pool.reference));
                    if(std::ranges::any_of(candidate.targets,[&](const auto& t){return t.actor_reference==pool.reference&&t.enabled;}))
                        throw std::runtime_error("chase gameplay mesh pool draw is a spell target");
                    ++pooled;
                }
                if(gameplay_visuals::CooksGameplayMeshes(map_id)&&pooled!=7)throw std::runtime_error("chase gameplay mesh pools incomplete");
                std::cout<<"PREPARED_REMCHASE_VISUALS=PASS arrows="<<arrows<<" mesh_pool_draws="<<pooled<<'\n';
            }
            if(map_id==2||IsRemembrallChase(map_id)){  // mounted avatar
                const auto player=std::ranges::find_if(candidate.characters,[](const auto& draw){return draw.player;});
                BroomAvatar avatar;
                if(player==candidate.characters.end()||!BuildBroomAvatar(root,candidate.vertices,*player,avatar))
                    throw std::runtime_error("prepared mounted avatar is incomplete");
                std::cout<<"PREPARED_BROOM_AVATAR=PASS vertices="<<avatar.vertex_count<<" frames="<<avatar.frame_count
                    <<" body="<<!avatar.broom_only<<" broom_triangles="<<avatar.broom_triangles<<'\n';
            }
            const auto* vertex_address=candidate.vertices.data();
            const auto* texture_address=candidate.textures.data();
            auto runtime_mirrors=FindMirrorSurfaces(candidate.vertices,candidate.map_vertices);
            if(map_id==kCharmsTrainingMapId||map_id==kHogwartsGroundsMapId){
                auto& mirrors=runtime_mirrors;
                const auto before=candidate.vertices.size();AppendWaterSurfaceGeometry(mirrors,candidate.vertices);
                if(map_id==kCharmsTrainingMapId&&std::ranges::count_if(mirrors,[](const auto& m){return m.water_draw.second>0;})!=1)
                    throw std::runtime_error("exactly one water surface must receive wave geometry");
                std::cout<<"PREPARED_WATER_WAVES=PASS added_vertices="<<candidate.vertices.size()-before<<'\n';
            }
            QuestFrontEnd front;
            if(!LoadFrontAssets(root,&front.assets,map_id))throw std::runtime_error("prepared scene frontend assets are incomplete: "+front.assets.error);
            if(IsRemembrallChase(map_id)){  // chase cues and Draco lines loaded by code
                for(const auto name:remchase::kChaseSounds)if(!GameplayDialogueIndex(front.assets,std::string(name)))
                    throw std::runtime_error("chase sound missing: "+std::string(name));
                for(const auto name:remchase::kChaseDialogue)if(!GameplayDialogueIndex(front.assets,std::string(name)))
                    throw std::runtime_error("chase Draco line missing: "+std::string(name));
                if(!front.assets.has_boss_art)throw std::runtime_error("chase Draco health art missing");
                std::cout<<"PREPARED_REMCHASE_AUDIO=PASS sounds="<<remchase::kChaseSounds.size()<<" lines="<<remchase::kChaseDialogue.size()<<" draco_bar=MALFOYHEAD\n";
            }
            if(HasQuidditchMatch(map_id)){ // match cues in the gameplay bank
                const auto count=[&](std::string_view prefix){return std::ranges::count_if(front.assets.gameplay_audio,[&](const auto& sound){
                    return AsciiFold(sound.object_name).starts_with(prefix);});};
                const auto commentary=count("127commentary")+count("quidcom"),hoops=count("q_through_hoop"),hits=count("q_bludger_hit")+count("q_collision");
                if(commentary<50||hoops<15)throw std::runtime_error("quidditch commentary or hoop cues are missing");
                std::cout<<"PREPARED_QUID1_AUDIO=PASS commentary="<<commentary<<" hoops="<<hoops<<" hits="<<hits<<"\n";
            }
            if(map_id==kHogwartsReturnMapId){
                if(front.assets.owl_letter.empty())throw std::runtime_error("owned Hermione letter is missing");
                for(int ref:{1043,1086})if(std::ranges::none_of(front.assets.bump_speech,[&](const auto& p){return p.actor_reference==ref&&!p.lines.empty();}))
                    throw std::runtime_error("Fred or Neville proximity dialogue is missing");
                std::cout<<"PREPARED_RETURN_DIALOGUE=PASS merchant=YES neville=YES letter=YES\n";
            }
            // Reserve the same two extra layers used by fire and the target
            // marker. This check does not render or alter the cooked file.
            // Lev4_Sneak2 needs 261 combined layers. 256 is the Vulkan minimum for
            // maxImageArrayLayers; the scene load still checks the device limit (Quest 3 reports 2048).
            // Only the sneak developer previews get the wider budget until their layers are trimmed.
            const std::size_t combined_layer_budget=kMaximumCombinedTextureLayers; // 512 for every row
            if(candidate.texture_layers+2+front.assets.textures.size()>combined_layer_budget)
                throw std::runtime_error("prepared scene leaves insufficient frontend texture layers");
            candidate.texture_layers+=2;
            candidate.textures.resize(std::uint64_t(candidate.texture_layers)*256*256*4);
            if(map_id==3||map_id==kHogwartsGroundsMapId){
                unsigned feather_layer=0;
                if(!LoadWingFeatherTexture(root,256,256,candidate.textures,candidate.texture_layers,feather_layer))
                    throw std::runtime_error("original Wingardium feather texture could not be loaded");
            }
            if(map_id==kHogwartsGroundsMapId){
                unsigned trail_layer=0;
                if(!LoadWingFeatherTexture(root,256,256,candidate.textures,candidate.texture_layers,trail_layer,true))
                    throw std::runtime_error("original snail trail texture missing");
                for(const auto* name:{"snail_ouch1","snail_hit_01","vt_small_attack1","wizardcard_rotate"})
                    if(!GameplayDialogueIndex(front.assets,name))throw std::runtime_error("grounds enemy or card sound missing");
                const auto hermione=std::ranges::find(front.assets.bump_speech,752,&FrontAssets::BumpSpeech::actor_reference);
                if(hermione==front.assets.bump_speech.end()||hermione->lines.size()!=4||hermione->lines[1]!="[sethermioneonpatrolpath]")
                    throw std::runtime_error("Hermione dialogue loses patrol action");
                std::cout<<"PREPARED_GROUNDS_AUDIO_FX=PASS trail=OWNED_TEXTURE speech_action=PRESERVED card_sounds=SEPARATE\n";
            }
            if(HasGroundsSnails(map_id)){  // the scene loads the trail layer at runtime, as on map 5
                unsigned trail_layer=0;
                if(!LoadWingFeatherTexture(root,256,256,candidate.textures,candidate.texture_layers,trail_layer,true))
                    throw std::runtime_error("original snail trail texture missing");
                for(const auto* name:{"snail_slither1","snail_slither2","snail_ouch1","snail_ouch2","snail_hit_01","snail_hit_02"})
                    if(!GameplayDialogueIndex(front.assets,name))throw std::runtime_error("snail sound missing");
                std::cout<<"PREPARED_GROUNDS_SNAILS_FX=PASS trail=OWNED_TEXTURE sounds=6\n";
            }
            std::map<std::string,FrontDrawRange> ranges;std::uint32_t front_vertices=0;
            std::uint64_t projectile_vertices=0;
            if(!AppendFrontGeometry(front,candidate.vertices,candidate.textures,candidate.texture_layers,ranges,front_vertices)||
                candidate.vertices.data()!=vertex_address||candidate.textures.data()!=texture_address)
                throw std::runtime_error("frontend exceeded prepared-scene allocation headroom");
            if(map_id==kHogwartsReturnMapId){
                if(!front.assets.has_boss_art)throw std::runtime_error("original Peeves health art missing");
                for(unsigned hits=0;hits<=4;++hits){
                    const auto draw=ranges.find("peeves_health_"+std::to_string(hits));
                    if(draw==ranges.end()||draw->second.count!=12)throw std::runtime_error("Peeves health geometry missing");
                }
                std::cout<<"PREPARED_PEEVES_HUD=PASS original_art=2 health_states=5\n";
                ReturnAppleVisual scroll;
                if(!LoadReturnScroll(root,candidate.vertices,candidate.textures,candidate.texture_layers,scroll)||!scroll.count)
                    throw std::runtime_error("owned Hedwig scroll mesh missing");
                front_vertices+=scroll.count;
                const auto base_end=candidate.vertices.size()-front_vertices;
                ReturnAppleVisual apple;ReturnCrackerVisual cracker;
                if(!LoadReturnApple(root,candidate.vertices,candidate.textures,candidate.texture_layers,apple)||
                   !LoadReturnCracker(root,candidate.vertices,candidate.textures,candidate.texture_layers,cracker)||
                   apple.first!=base_end+front_vertices||cracker.first!=apple.first+apple.count||
                   cracker.first+cracker.total!=candidate.vertices.size()||candidate.vertices.data()!=vertex_address||
                   candidate.textures.data()!=texture_address)
                    throw std::runtime_error("boss projectile vertex ranges exceed prepared allocation");
                std::cout<<"PREPARED_RETURN_VERTEX_LAYOUT=PASS apple="<<apple.count<<" cracker="<<cracker.total<<'\n';
                projectile_vertices=std::uint64_t(apple.count)+cracker.total;
            }
            {
                std::uint64_t animated_begin=std::uint64_t(candidate.map_vertices)+candidate.fixture_vertices;
                for(const auto& door:candidate.doors)animated_begin+=door.vertex_count;
                if(!ValidateRuntimeVertexLayout(candidate.characters,candidate.beans,runtime_mirrors,
                    animated_begin,candidate.vertices.size()-front_vertices-projectile_vertices))
                    throw std::runtime_error("runtime water and animation vertex layout rejected");
                std::cout<<"PREPARED_RUNTIME_VERTEX_LAYOUT=PASS map="<<map_id<<'\n';
            }
            std::cout<<"PREPARED_FRONTEND=PASS map="<<map_id<<" vertices="<<front_vertices
                <<" layers="<<candidate.texture_layers<<" scene_buffer_reallocated=NO\n";
        }
        std::cout<<std::fixed<<std::setprecision(3)<<"PREPARED_SCENE=PASS map="<<map_id
            <<" schema="<<cache::kSchema<<" cook="<<cache::CookRevision(map_id)<<" bytes="<<fs::file_size(path)
            <<" vertices="<<candidate.vertices.size()<<" fingerprint_seconds="<<fingerprint_seconds
            <<" read_seconds="<<read_seconds<<" total_seconds="<<elapsed()<<" mode="<<(verify?"VERIFY":"PREPARE")<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"PREPARED_SCENE=FAILED reason="<<e.what()<<'\n';return 1;}
}
}
#ifdef _WIN32
int wmain(int argc,wchar_t** argv){std::vector<std::filesystem::path> args;for(int i=0;i<argc;++i)args.emplace_back(argv[i]);return Run(args);}
#else
int main(int argc,char** argv){std::vector<std::filesystem::path> args;for(int i=0;i<argc;++i)args.emplace_back(argv[i]);return Run(args);}
#endif
