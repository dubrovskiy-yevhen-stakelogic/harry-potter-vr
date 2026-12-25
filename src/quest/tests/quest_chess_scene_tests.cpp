// Lev5_Chess (campaign id 27) bring-up: campaign row and
// developer switch, and the scene-side chess glue (quest_chess_scene.inl:
// LoadChessMetadata, ApplyChessPieces, ResetChessRuntime) compiled from the
// real CPU-only quest_scene.cpp. argv[1] = owned game root for the census run.
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <iostream>
#include <stdexcept>
using namespace hpvr::quest;
namespace {
unsigned checks=0;
void Check(bool value,const char* why){++checks;if(!value)throw std::runtime_error(why);}

void TestTable(){
    const auto* row=FindQuestMap(27);
    Check(row&&row->package_path=="Maps/Lev5_Chess.unr"&&row->next_stem=="lev5_final"&&row->dobby_index==34&&
          row->objective_key=="objective_34="&&row->shipped==kShipFullCampaign,"row 27 is Lev5_Chess, exit lev5_final");
    for(const auto& map:kQuestMaps)Check(HasChessBoard(map.id)==(map.id==27),"only Lev5_Chess runs the chess board");
    Check(HasDeveloperPreviewRules(27)&&IsWalkingSpellMap(27)&&UsesGenericCast(27)&&UsesSharedLevelExit(27)&&AutosavesOnArrival(27)&&
          !HasCreatureRuntime(27)&&!HasCharmsScene(27)&&!PlaysAuthoredMoverSounds(27),"chess row flags");
    Check(FindQuestMapByStem("Lev5_chess")==row&&FindQuestMapByStem("lev5_final")->id==28&&IsShippedQuestMap(28)==kShipFullCampaign,
          "retail ChangeLevel names resolve; the exit target is declared");
    Check(IsReachableQuestMap(27)==kShipFullCampaign,"release flows reach map 27 with the campaign");
    SetDeveloperQuestMaps(true);
    // Neighbouring rows 26 (FlyKeys) and 28 (Final) are developer previews of their own; the switch
    // reaches exactly the preview rows.
    Check(IsReachableQuestMap(27)&&IsReachableQuestMap(26)&&IsReachableQuestMap(28),"the developer switch reaches map 27 and its neighbours");
    SetDeveloperQuestMaps(false);
    Check(world_fx::DrawEnabledForMap(5)&&world_fx::DrawEnabledForMap(27),"world fx draw on the chess map");
}

CharacterDraw PieceDraw(std::int32_t ref,const std::array<float,3>& origin,float yaw){
    CharacterDraw d;d.actor_reference=ref;d.base_origin=origin;d.base_yaw=d.yaw=d.desired_yaw=yaw;
    for(const auto* clip:kChessPieceClips)d.clips[clip].duration=1.0F;
    d.clips["breathe"].duration=1.0F;
    return d;
}

// Drives the shortest win through the scene glue: frame conversion, wand
// rays in Unreal units, piece draws following the board, exit dispatch once.
void DriveWin(ChessRuntime& k,std::vector<CharacterDraw>& draws,const std::array<float,3>& entry){
    chess::FrameInput in;in.seconds=1.0F/72.0F;in.harry=entry;
    auto f=k.session.Update(in);
    Check(f.player_locked&&f.anchor,"stepping on the board locks and anchors Harry");
    const auto& board=k.session.controller().board();
    std::size_t next=0;int deaths=0,disabled_max=0;std::vector<std::string> dispatched;bool finished=false;
    for(int frame=0;frame<72*240&&!finished;++frame){
        in.wand.reset();in.trigger=false;
        const auto plan=k.session.controller().phase()==chess::Phase::harry_turn?
            chess::ShortestWin(k.session.controller().slots(),k.session.controller().harry_square()):std::nullopt;
        if(plan&&!plan->empty()&&f.anchor){
            const auto h=*f.anchor;
            const auto target=chess::Step(k.session.controller().harry_square(),plan->front());
            const auto at=board.Centre(target);
            // The scene hands the session a scene-space ray; round-trip it like the runtime.
            const auto origin_scene=k.frame.PointToScene({h[0],h[1],h[2]+120});
            const auto toward_scene=k.frame.PointToScene({at[0],at[1],board.centre_z});
            const auto ray=k.frame.RayToUnreal(origin_scene,SubtractVector(toward_scene,origin_scene));
            in.wand=ray;in.trigger=(frame&1)==0;
        }
        const auto before=k.session.controller().harry_square();
        f=k.session.Update(in);
        if(k.session.controller().harry_square()!=before)++next;
        if(f.anchor){const auto back=k.frame.PointToUnreal(k.frame.PointToScene(*f.anchor));
            Check(std::abs(back[0]-(*f.anchor)[0])<.05F&&std::abs(back[1]-(*f.anchor)[1])<.05F,"anchor survives the scene round trip");}
        for(const auto slot:ApplyChessPieces(k,f.pieces,draws)){k.session.OnIdleAnimationEnd(slot);}
        int disabled=0;for(const auto& d:draws)disabled+=!d.enabled;disabled_max=std::max(disabled_max,disabled);
        deaths+=f.request_death;for(auto& d:f.dispatch)dispatched.push_back(d);finished=f.finished;
    }
    Check(finished&&deaths==0&&next==3,"the scene glue wins the board with wand rays");
    Check(dispatched==std::vector<std::string>{"ExitCutscene"},"ExitCutscene reaches the event graph once");
    Check(disabled_max==8,"every exploded piece is hidden");
    ResetChessRuntime(k,draws);
    Check(std::ranges::all_of(draws,[](const auto& d){return d.enabled&&d.cutscene_offset==std::array<float,3>{}&&d.active_clip=="gesture_left";}),
          "reset re-authors every piece");
}

void TestSynthetic(){
    ChessRuntime k;k.loaded=true;
    k.frame=chess::SceneFrame{{1.5F,-.25F,3.0F},.7F};
    k.session=chess::Session(chess::kLev5ChessBoard,chess::Lev5ChessPieceSetups(),std::string(chess::kLev5ChessExitEvent));
    k.session.SetEntrySquares(chess::kLev5ChessEntrySquares);
    {auto probe=k.session;const auto five=chess::kLev5ChessBoard.Centre({5,7});
     chess::FrameInput in;in.seconds=1.0F/72.0F;in.harry={five[0],five[1],-359};
     Check(!probe.Update(in).player_locked&&probe.controller().phase()==chess::Phase::inactive,"stepping on (5,7) does not start the game");}
    std::vector<CharacterDraw> draws;
    const auto setups=chess::Lev5ChessPieceSetups();
    for(std::size_t i=0;i<setups.size();++i){
        k.piece_references.push_back(static_cast<std::int32_t>(100+i));
        auto origin=k.frame.PointToScene(setups[i].location);
        draws.push_back(PieceDraw(k.piece_references.back(),origin,k.frame.YawToScene(setups[i].yaw_units)));
    }
    chess::FrameInput idle;idle.seconds=1.0F/72.0F;idle.harry={-13,4100,-359};
    const auto f=k.session.Update(idle);
    (void)ApplyChessPieces(k,f.pieces,draws);
    for(std::size_t i=0;i<draws.size();++i){
        const auto& d=draws[i];
        Check(std::hypot(d.cutscene_offset[0],d.cutscene_offset[2])<1e-3F&&d.cutscene_offset[1]==0,"idle pieces stay on their authored squares");
        Check(std::abs(d.yaw-k.frame.YawToScene(setups[i].yaw_units))<1e-5F,"piece yaw uses the authored rotation convention");
    }
    DriveWin(k,draws,{-13,3940,-359});
}

// The 45 census BlockAll volumes collide like walls: the
// north edge is open only on the entry columns (3 and 4), the long sides are
// closed, and no blocker stands on the board.
void TestOwnedBlockers(const ChessRuntime& k){
    Check(k.blockers.size()==45,"owned Lev5_Chess loads 45 BlockAll colliders");
    const auto& board=k.session.controller().board();
    for(const auto& b:k.blockers)for(int x=0;x<chess::kBoardSize;++x)for(int y=0;y<chess::kBoardSize;++y){
        const auto c=board.Centre({x,y});
        Check(!ChessBlockerContains(b,k.frame.PointToScene({c[0],c[1],board.centre_z+20})),"no blocker stands on a board square");}
    for(const float floor_uu:{-400.0F,-376.0F}){
        // Synthetic flat floor at the board; the real BSP is not loaded here.
        std::vector<CollisionTriangle> tris;
        const float fy=k.frame.PointToScene({0,0,floor_uu})[1];
        charms_block::AppendBox(tris,{{-200,fy-1,-200},{200,fy,200}});
        AppendChessBlockers(k,tris);
        const auto capsule=[&](float x,float y){auto p=k.frame.PointToScene({x,y,floor_uu});p[1]=fy+kPlayerCapsuleHalfHeightMeters;return p;};
        std::vector<chess::Square> open;
        for(int x=0;x<chess::kBoardSize;++x){
            const auto c=board.Centre({x,7});
            float start_y=4112;while(start_y<4400&&OverlapsCollisionWall(tris,capsule(c[0],start_y)))start_y+=4;
            Check(start_y<4400,"a free start north of the board edge");
            const auto from=capsule(c[0],start_y),to=capsule(c[0],c[1]);
            LocomotionMove move;Check(ResolveCollisionMovement(tris,from,SubtractVector(to,from),&move),"walk resolves");
            const auto end=k.frame.PointToUnreal(AddVector(from,move.displacement));
            if(board.Contains(end[0],end[1]))open.push_back(board.SquareAt(end[0],end[1]));
        }
        Check(open==std::vector<chess::Square>(chess::kLev5ChessEntrySquares.begin(),chess::kLev5ChessEntrySquares.end()),
              "BlockAll admits Harry on the entry squares only");
        for(const float side:{-1.0F,1.0F}){
            const auto c=board.Centre({side<0?0:7,4});
            const auto from=capsule(c[0],c[1]),to=capsule(c[0]+side*300,c[1]);
            LocomotionMove move;Check(ResolveCollisionMovement(tris,from,SubtractVector(to,from),&move),"side walk resolves");
            const auto end=k.frame.PointToUnreal(AddVector(from,move.displacement));
            Check(std::abs(end[0]-board.centre_x)<board.width+80,"the long sides are walled off");
        }
    }
    std::cout<<"OWNED_CHESS_BLOCKERS=PASS blockers="<<k.blockers.size()<<" entry=3,4\n";
}

void TestOwned(const std::filesystem::path& root){
    const auto package=root/"Maps/Lev5_Chess.unr";
    const auto census=hpvr::wand::inspect_hp1_actor_visuals(package);
    Check(census.status==hpvr::wand::Hp1ProfileStatus::ok,"owned Lev5_Chess census");
    hpvr_hp1_player_start_report start{};
    Check(hpvr_hp1_load_player_start_utf8(package.string().c_str(),kMetersPerUnrealUnit,0,&start)==HPVR_HP1_PROFILE_OK&&UprightPlayerStart(start),
          "owned Lev5_Chess player start is upright");
    const float yaw=static_cast<float>(start.rotation_units[1])*kTau/65536.0F;
    std::vector<CharacterDraw> draws;
    for(const auto& a:census.actors)if(chess::PieceClass(a.qualified_class_name))
        draws.push_back(PieceDraw(a.actor_reference,ActorLocalPosition(a,start,yaw),static_cast<float>(a.rotation_units[1])*kTau/65536.0F+yaw));
    auto missing=draws;missing.back().clips.erase("advance");
    ChessRuntime k;std::string error;
    Check(!LoadChessMetadata(census,start,yaw,missing,k,&error)&&error.find("advance")!=std::string::npos,"a piece without its clips is rejected");
    Check(LoadChessMetadata(census,start,yaw,draws,k,&error)&&k.loaded&&k.piece_references.size()==8,"owned board binds 8 pieces");
    Check(std::ranges::all_of(draws,[](const auto& d){return d.collision_disabled;}),"pieces never block Harry");
    TestOwnedBlockers(k);
    // Piece placement through the scene frame matches ActorLocalPosition.
    const auto off=k.session.controller().board().Centre({3,7});
    chess::FrameInput idle;idle.seconds=1.0F/72.0F;idle.harry={off[0],off[1]+1200,k.session.controller().board().centre_z+15};
    const auto f=k.session.Update(idle);
    (void)ApplyChessPieces(k,f.pieces,draws);
    for(const auto& d:draws)Check(std::hypot(d.cutscene_offset[0],d.cutscene_offset[2])<.02F,"owned pieces stay on their squares");
    for(const auto entry:chess::kLev5ChessEntrySquares){
        ChessRuntime run;auto copy=draws;
        Check(LoadChessMetadata(census,start,yaw,copy,run),"owned board reloads");
        auto at=run.session.controller().board().Centre(entry);
        DriveWin(run,copy,{at[0],at[1],run.session.controller().board().centre_z+15});
    }
    // Exit chain as the runtime loads it: ChessBoard0 Event ExitCutscene starts
    // CutScene2, whose script leaves through `changelevel lev5_final` (id 28).
    ChallengeRuntime challenge;
    Check(LoadChallengeMetadata(census,start,yaw,challenge,FindQuestMap(27)->counts.challenge_scenes,true,true,UsesRetailDispatcherDelays(27)),
          "owned Lev5_Chess scenes and event graph load");
    bool exit=false;
    for(const auto& [ref,scene]:challenge.scenes)for(const auto& track:scene.tracks)for(const auto& line:track.commands)
        exit|=AsciiFold(line).starts_with("changelevel")&&QuestLevelStem(line.substr(line.find(' ')+1))=="lev5_final";
    Check(exit&&FindQuestMapByStem("lev5_final")->id==28,"CutScene2 leaves through changelevel lev5_final");
    {auto graph=challenge.graph;(void)graph.DrainEffects();
     Check(!graph.Touch(k.board_reference)||std::ranges::none_of(graph.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::cutscene_start;}),
           "touching the board does not start the exit cutscene");
     Check(graph.Dispatch("ExitCutscene")&&std::ranges::count_if(graph.DrainEffects(),[](const auto& e){return e.kind==MapEventKind::cutscene_start;})==1,
           "ExitCutscene starts exactly one cutscene");}
    std::cout<<"OWNED_CHESS_SCENE=PASS board="<<k.board_reference<<" pieces="<<k.piece_references.size()
             <<" exit="<<k.session.controller().exit_event()<<'\n';
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestTable();
        TestSynthetic();
        if(argc>1)TestOwned(argv[1]);
        std::cout<<"CHESS_SCENE_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){
        std::cerr<<"CHESS_SCENE_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";
        return 1;
    }
}
