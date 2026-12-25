// Scene side of the wizard chess board (Lev5_Chess, campaign id
// 27). CPU-shared: the cook verify and the host tests load the same metadata.
// The rules, VR selector and piece presentation are portable
// (hpvr/quest_chess*.h); this file only binds them to the scene's cast and
// converts between scene metres and Unreal units.
// hpvr/quest_chess_map.h, _session.h and _space.h are included at the top of quest_scene.cpp.

// Engine.BlockAll / BlockPlayer volume as a yaw-oriented box in scene metres.
// CT_Box: CollisionRadius along the actor's local X, CollisionWidth along its
// local Y (as SpatialContainsXZ). CT_OrientedCylinder and the default aligned
// cylinder are approximated by a square of side 2*CollisionRadius (oriented by
// the actor yaw, or by the world axes). Lev5_Chess authors yaw only.
struct ChessBlocker {
    std::int32_t actor=0;
    std::array<float,3> center{},axis_x{1,0,0},axis_y{0,0,1};
    float half_x=0,half_y=0,half_height=0;
};

struct ChessRuntime {
    bool loaded=false,locked=false,finished=false;
    std::vector<ChessBlocker> blockers;           // static player colliders (BlockAll/BlockPlayer)
    chess::Session session;
    chess::SceneFrame frame;
    std::int32_t board_reference=0;
    std::vector<std::int32_t> piece_references;   // CharacterDraw refs, chess slot order
    // Wand input captured by UpdateBasicCast for the next board update.
    bool wand_valid=false,trigger=false;
    std::array<float,3> wand_origin{},wand_direction{};
    // Last frame, kept for the HUD/diagnostics (highlights are not drawn yet).
    std::vector<chess::Highlight> highlights;
    std::optional<int> hovered;
    bool hovered_valid=false;
    std::string popup;float popup_time=0;
};

// Clips the cook keeps for the Hub5 chess pieces (sk*_white/black Anims).
inline constexpr std::array<const char*,4> kChessPieceClips{"gesture_left","gesture_right","advance","attack"};

// Every census Engine.BlockAll / Engine.BlockPlayer that blocks players.
std::vector<ChessBlocker> LoadChessBlockers(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    std::vector<ChessBlocker> out;
    for(const auto& a:census.actors){
        const auto cls=AsciiFold(a.qualified_class_name);
        if(cls!="engine.blockall"&&cls!="engine.blockplayer")continue;
        if(a.block_players_serialized&&!a.block_players)continue;
        if(a.collide_actors_serialized&&!a.collide_actors)continue;
        int shape=0;float radius=a.collision_radius_serialized?a.collision_radius:40,width=-1;
        const float height=a.collision_height_serialized?a.collision_height:40;
        for(const auto& p:a.serialized_properties){
            const auto name=AsciiFold(p.name);
            if(name=="collidetype"&&p.value.size()==1)shape=p.value[0];
            if(name=="collisionwidth"&&p.value.size()==4){float v=0;std::memcpy(&v,p.value.data(),4);if(std::isfinite(v))width=v;}
        }
        if(shape!=2||width<=0)width=radius;
        if(!(radius>0&&radius<100000&&width>0&&width<100000&&height>0&&height<100000))continue;
        // Unreal local X/Y converted as ActorLocalPosition converts points.
        const float theta=shape==0?0.0F:static_cast<float>(a.rotation_units[1])*kTau/65536.0F;
        const float c=std::cos(theta),sn=std::sin(theta);
        ChessBlocker b;b.actor=a.actor_reference;b.center=ActorLocalPosition(a,start,yaw);
        b.axis_x=RotateYaw({sn,0,-c},yaw);b.axis_y=RotateYaw({c,0,sn},yaw);
        b.half_x=radius*kMetersPerUnrealUnit;b.half_y=width*kMetersPerUnrealUnit;b.half_height=height*kMetersPerUnrealUnit;
        out.push_back(b);
    }
    return out;
}
inline bool ChessBlockerContains(const ChessBlocker& b,const std::array<float,3>& p,float margin=0){
    const auto d=SubtractVector(p,b.center);
    return std::abs(DotVector(d,b.axis_x))<=b.half_x+margin&&std::abs(DotVector(d,b.axis_y))<=b.half_y+margin&&std::abs(d[1])<=b.half_height+margin;
}
// The blockers as closed boxes for the walking collision (RebuildChallengeCollision).
void AppendChessBlockers(const ChessRuntime& k,std::vector<CollisionTriangle>& triangles){
    for(const auto& b:k.blockers){
        std::vector<CollisionTriangle> box;
        charms_block::AppendBox(box,{{-b.half_x,-b.half_height,-b.half_y},{b.half_x,b.half_height,b.half_y}});
        // (x, up, x cross up) is a proper rotation, so the box winding survives.
        const auto side=CrossVector(b.axis_x,{0,1,0});
        for(auto t:box){
            for(auto& v:t.vertices)v=AddVector(b.center,AddVector(ScaleVector(b.axis_x,v[0]),AddVector(ScaleVector({0,1,0},v[1]),ScaleVector(side,v[2]))));
            if(!NormalizeVector(CrossVector(SubtractVector(t.vertices[1],t.vertices[0]),SubtractVector(t.vertices[2],t.vertices[0])),&t.normal))continue;
            t.minimum=t.maximum=t.vertices[0];
            for(unsigned j=1;j<3;++j)for(unsigned axis=0;axis<3;++axis){
                t.minimum[axis]=std::min(t.minimum[axis],t.vertices[j][axis]);t.maximum[axis]=std::max(t.maximum[axis],t.vertices[j][axis]);}
            triangles.push_back(t);
        }
    }
}

// Binds the census board and pieces to the cast. Every piece must have been
// admitted to the cast with its idle and motion clips.
bool LoadChessMetadata(const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw,
                       std::vector<CharacterDraw>& draws,ChessRuntime& out,std::string* error=nullptr){
    out=ChessRuntime{};
    std::string why;
    const auto setup=chess::LoadMapSetup(census,&why);
    if(!setup){if(error)*error=why;return false;}
    for(const auto ref:setup->piece_references){
        const auto draw=std::ranges::find(draws,ref,&CharacterDraw::actor_reference);
        if(draw==draws.end()){if(error)*error="chess piece is not in the cast";return false;}
        for(const auto* clip:kChessPieceClips)if(!draw->clips.contains(clip)){if(error)*error=std::string("chess piece clip missing: ")+clip;return false;}
        // The board session owns piece placement; the pieces never block Harry.
        draw->collision_disabled=true;draw->active_clip="gesture_left";draw->animation_loop=false;
    }
    out.frame=chess::SceneFrame{{start.position_m[0],start.position_m[1],start.position_m[2]},yaw};
    out.session=chess::Session(setup->board,setup->pieces,setup->exit_event);
    if(!out.session.healthy()){if(error)*error="chess board rejected";return false;}
    // Retail BlockAll leaves only the north-edge gap open: the game starts on
    // the authored entry squares only, and the blockers collide like walls.
    out.session.SetEntrySquares(chess::kLev5ChessEntrySquares);
    out.blockers=LoadChessBlockers(census,start,yaw);
    out.board_reference=setup->board_reference;
    out.piece_references=setup->piece_references;
    out.loaded=true;
    return true;
}

// After a death reload or a checkpoint restore the board is authored again.
void ResetChessRuntime(ChessRuntime& k,std::vector<CharacterDraw>& draws){
    if(!k.loaded)return;
    k.session.Reset();k.locked=k.finished=false;k.wand_valid=k.trigger=false;
    k.highlights.clear();k.hovered.reset();k.hovered_valid=false;k.popup.clear();k.popup_time=0;
    for(const auto ref:k.piece_references)for(auto& a:draws)if(a.actor_reference==ref){
        a.enabled=true;a.cutscene_offset={};a.yaw=a.desired_yaw=a.base_yaw;a.active_clip="gesture_left";a.animation_time=0;
    }
}

// Places the living pieces from the board frame; destroyed pieces are hidden.
// Returns the slots whose one-shot idle gesture ended this frame.
std::vector<int> ApplyChessPieces(const ChessRuntime& k,const std::vector<chess::PieceDraw>& pieces,std::vector<CharacterDraw>& draws){
    std::vector<int> idle_ended;
    std::vector<bool> alive(k.piece_references.size(),false);
    for(const auto& piece:pieces){
        if(piece.slot<0||static_cast<std::size_t>(piece.slot)>=k.piece_references.size())continue;
        alive[static_cast<std::size_t>(piece.slot)]=true;
        const auto ref=k.piece_references[static_cast<std::size_t>(piece.slot)];
        for(auto& a:draws)if(a.actor_reference==ref){
            auto offset=SubtractVector(k.frame.PointToScene(piece.position),a.base_origin);
            offset[1]=0;  // pieces stay on the authored floor of the board
            a.cutscene_offset=offset;a.enabled=true;
            a.yaw=a.desired_yaw=k.frame.YawToScene(piece.yaw_units);
            const auto clip=AsciiFold(std::string(piece.animation));
            if(a.active_clip!=clip&&a.clips.contains(clip)){a.active_clip=clip;a.animation_time=0;}
            const bool idle=clip=="gesture_left"||clip=="gesture_right";
            a.animation_loop=!idle;
            if(idle)if(const auto c=a.clips.find(clip);c!=a.clips.end()&&a.animation_time>=c->second.duration)idle_ended.push_back(piece.slot);
        }
    }
    for(std::size_t i=0;i<alive.size();++i)if(!alive[i])for(auto& a:draws)if(a.actor_reference==k.piece_references[i])a.enabled=false;
    return idle_ended;
}

// Lev5_Chess effects. HPParticle classes Hub5.ChessPiece spawns at runtime: explode() ChessExplo
// and the PieceMoving ChessTrail (PHYS_Trailer, attached to the moving piece).
inline const std::array<std::string,2> kChessRuntimeParticles{"hpparticle.chessexplo","hpparticle.chesstrail"};
// Called from LoadSceneWorldFx before the particle atlas is built: on a map that
// places a Hub5.ChessBoard, load both classes and give every placed piece its
// (switched-off) trail emitter keyed by the piece's actor reference.
std::size_t AppendChessWorldFx(world_fx::World& world,const wand::Hp1ActorVisualCensus& census,
                               const std::filesystem::path& particle_package,const particle_fx::Frame& frame){
    if(std::ranges::none_of(census.actors,[](const auto& a){return AsciiFold(a.qualified_class_name)=="hub5.chessboard";}))return 0;
    if(world_fx::LoadRuntimeClasses(world,particle_package,kChessRuntimeParticles)==0)return 0;
    std::size_t trails=0;
    for(const auto& a:census.actors)if(a.location_serialized&&chess::PieceClass(AsciiFold(a.qualified_class_name)))
        trails+=world_fx::AddClassEmitter(world,kChessRuntimeParticles[1],a.actor_reference,
            particle_fx::ToLocalPosition(frame,{a.location_unreal.x,a.location_unreal.y,a.location_unreal.z}));
    return trails;
}
// Scene form: the owned HPParticle.u and the player-start frame, as LoadSceneWorldFx.
std::size_t AppendSceneChessWorldFx(world_fx::World& world,const std::filesystem::path& data_root,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    particle_fx::Frame frame;frame.origin_m={start.position_m[0],start.position_m[1],start.position_m[2]};frame.yaw=yaw;frame.meters_per_unit=kMetersPerUnrealUnit;
    std::filesystem::path package=data_root/"system/HPParticle.u";
    if(!std::filesystem::exists(package))package=data_root/"System/HPParticle.u";
    if(!std::filesystem::exists(package))return 0;
    const auto trails=AppendChessWorldFx(world,census,package,frame);
    if(trails)HPVR_LOGI("[hpvr.quest.worldfx] chess_classes=%zu chess_trails=%zu",world.runtime_classes.size(),trails);
    return trails;
}
// baseChar CutWalkAnim / CutTalkAnim / CutIdleAnim: a cast actor's cutscene
// loops (Tut1Ron0 lies hurt: ongrounddizzy idle, ongroundtalk while speaking).
// Only clips the cook baked are bound; a missing one keeps the generic loop.
unsigned BindChessCutAnims(IntroCutscene& scene,const wand::Hp1ActorVisualCensus& census,const std::vector<CharacterDraw>& draws){
    unsigned bound=0;
    for(auto& track:scene.tracks){
        if(track.camera)continue;
        const auto actor=std::ranges::find(census.actors,track.actor_reference,&wand::Hp1ActorVisual::actor_reference);
        const auto draw=std::ranges::find(draws,track.actor_reference,&CharacterDraw::actor_reference);
        if(actor==census.actors.end()||draw==draws.end())continue;
        const auto clip=[&](std::string_view key){const auto name=AsciiFold(SerializedName(*actor,key));return draw->clips.contains(name)?name:std::string{};};
        if(auto c=clip("cutwalkanim");!c.empty()){track.walk_clip=c;++bound;}
        if(auto c=clip("cuttalkanim");!c.empty()){track.talk_clip=c;++bound;}
        if(auto c=clip("cutidleanim");!c.empty()){track.idle_clip=c;++bound;}
    }
    return bound;
}
// HProps.ChessSelectFlaredSquare (its own mesh shape and skin): solid on the pointed
// square as in retail, red when a piece blocks it. VR aid: every other on-board neighbour faintly.
std::vector<world_fx::SquareMarker> ChessMarkerGlows(const ChessRuntime& k,float floor_z){
    std::vector<world_fx::SquareMarker> out;
    const auto origin=k.frame.PointToScene({0,0,0});
    const auto axis=[&](const std::array<float,3>& unreal){return ScaleVector(SubtractVector(k.frame.PointToScene(unreal),origin),1/(100*kMetersPerUnrealUnit));};
    const auto side=axis({100,0,0}),ahead=axis({0,100,0});
    for(const auto& h:k.highlights){
        if(out.size()>=world_fx::kMaximumMarkers)break;
        const bool hovered=k.hovered&&*k.hovered==h.direction;
        world_fx::SquareMarker g;g.side=side;g.ahead=ahead;
        g.position=k.frame.PointToScene({h.centre[0],h.centre[1],floor_z+1});
        if(!h.valid)g.color={1.0F,.3F,.2F};
        g.size_m=100*kMetersPerUnrealUnit;g.strength=hovered?1.F:.3F;
        out.push_back(g);
    }
    return out;
}
