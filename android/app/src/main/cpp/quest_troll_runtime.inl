// QuestScene side of the troll chapter (quest_troll_scene.inl).
// Lev3_PreTroll: Ron's touch scenes start in authored order (deferred, not
// dropped). Lev3_Troll: chase + washroom fight ticks, graph dispatch, sounds,
// damage and death. Returns false when Harry died this tick.
bool QuestScene::AdvanceTrollChapter(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;auto& t=s.troll;
    if(t.pre){
        // A Ron step touched out of order waits for the previous one (VR soft
        // gate); retail has no gate, but the scene must never be lost.
        if(!IsCutscenePlaying())for(auto it=t.deferred_scenes.begin();it!=t.deferred_scenes.end();++it){
            const auto scene=c.scenes.find(*it);
            if(scene==c.scenes.end()){t.deferred_scenes.erase(it);break;}
            if(!t.gate.CanStart(scene->second.object_name))continue;
            const auto reference=*it;t.deferred_scenes.erase(it);StartChallengeScene(reference);
            if(c.active_scene!=reference)t.deferred_scenes.push_back(reference);  // not started yet: keep it
            break;
        }
        return true;
    }
    if(!t.chase)return true;
    for(const auto reference:std::exchange(t.pending_spells,{})){
        const auto hit=ApplyTrollSpell(t,reference);
        for(const auto& name:hit.sounds)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.85F);
        if(hit.checkpoint)c.checkpoint_pending=true;
    }
    auto tick=AdvanceTrollChapterRuntime(t,s.character_draws,body,step,s.death_time>=0,c.authored_checkpoint_pending,&c.zones);
    if(const auto n=SyncPropCollision(s.breakable_collision,s.collision_triangles,[&](std::int32_t ref){return t.chapter.SinkDestroyed(ref);}))
        HPVR_LOGI("[hpvr.quest.troll] status=SINK_COLLISION changed=%u",n);
    GroundTrollChase(t,s.collision_triangles,s.character_draws);
    AdvanceTrollChaseAnimation(step);  // rate and TRO_foot steps
    // a scene may carry Harry over a pit: no ZonePain while one plays (the 1 s timer asks again)
    if(IsCutscenePlaying()&&tick.damage_reason==std::string_view("TROLL_PIT"))tick.damage=0;
    // BathroomHermione shivers unless a cutscene track (CutScene3/5) drives her.
    AdvanceTrollHermione(t,s.character_draws,!(IsCutscenePlaying()&&std::ranges::any_of(s.intro_cutscene.tracks,
        [&](const auto& track){return track.actor_reference==t.hermione_actor;})));
    for(const auto& tag:tick.dispatch){(void)c.graph.Dispatch(tag);
        HPVR_LOGI("[hpvr.quest.troll] status=DISPATCH tag=%s phase=%u",tag.c_str(),static_cast<unsigned>(t.chapter.phase()));}
    if(tick.checkpoint)c.checkpoint_pending=true;
    for(const auto& name:tick.sounds){
        // Chase cues come from the troll; washroom cues from the arena.
        const auto& troll=t.chapter.chase_troll();
        const auto at=t.chapter.fight().started?TrollToLocal(t,t.chapter.fight().layout.troll.center):TrollToLocal(t,troll.position);
        const auto d=SubtractVector(at,s.last_player);const float distance=std::sqrt(DotVector(d,d));
        if(distance<40)if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,.9F/(1+distance*.08F));
    }
    for(const auto& line:tick.dialogue)if(!s.audio.DialogueBusy())
        if(const auto index=GameplayDialogueIndex(s.frontend.assets,line))(void)s.audio.PlayDialogue(*index);
    if(tick.killed){BeginChallengeDeath("TROLL_CLUB");return false;}
    if(tick.damage&&s.death_time<0){
        p.health-=std::min(p.health,campaign_flow::HealthLoss(tick.damage));s.health_flash_time=1;c.checkpoint_pending=true;
        if(!p.health){BeginChallengeDeath(tick.damage_reason);return false;}
    }
    return true;
}

// The normal VR walk speed the locomotion request is made at (quest_view.cpp
// kMoveSpeed, Harry GroundSpeed 200 uu/s); the chase rescales it to the map's.
constexpr float kTrollVrWalkMetersPerSecond=4.0F;
// Pushes the move out of every blocking BlockAll/BlockPlayer (Unreal space).
void ConstrainTrollMove(const TrollChapterRuntime& t,const std::vector<troll::Fence>& fences,
    const std::array<float,3>& capsule,std::array<float,3>& request){
    if(fences.empty())return;
    const auto target=LocalToTroll(t,AddVector(capsule,request));
    const auto fenced=troll::ConstrainToFences(fences,target,
        kPlayerCapsuleRadiusMeters/kMetersPerUnrealUnit,kPlayerCapsuleHalfHeightMeters/kMetersPerUnrealUnit);
    if(fenced==target)return;  // untouched: keep the request bit-exact
    const auto moved=SubtractVector(TrollToLocal(t,fenced),capsule);
    request[0]=moved[0];request[2]=moved[2];
}

// Lands the vault on the first safe floor past the pit (see
// troll::SettleVaultLanding): walkable collision from 0.35 m below to 0.55 m
// above the route's landing floor (a ditch beside the route is no landing),
// feet and centre outside every pain zone.
// Runs once per vault start. The walkable triangles are
// first cut down to the XZ band the search can reach (one pass over the
// map), so each failing probe scans only that band, not the whole map
// (map 20: 26689 triangles x 5 offsets per probe cost 25-43 ms at gap 8).
std::vector<CollisionTriangle> TrollVaultBand(const TrollChapterRuntime& t,const std::vector<CollisionTriangle>& collision,
    const troll::Gap& gap,float from_y,float floor_uu){
    constexpr float kBack=30,kPad=20;  // SettleVaultLanding back-probe + slack (uu)
    const float x0=gap.end_x+20-kBack-kPad,x1=std::max(gap.end_x+20,gap.limit_x)+kPad;
    const float y0=std::min(from_y,gap.lateral_y)-kPad,y1=std::max(from_y,gap.lateral_y)+kPad;
    std::array<float,2> lo{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::infinity()};
    std::array<float,2> hi{-lo[0],-lo[1]};
    for(const float x:{x0,x1})for(const float y:{y0,y1}){
        const auto c=TrollToLocal(t,{x,y,floor_uu});
        lo[0]=std::min(lo[0],c[0]);lo[1]=std::min(lo[1],c[2]);hi[0]=std::max(hi[0],c[0]);hi[1]=std::max(hi[1],c[2]);
    }
    constexpr float kOffsetPad=.25F;  // FindPropGroundBelowWithin's 0.10 m offsets + contact epsilon
    std::vector<CollisionTriangle> band;
    for(const auto& tri:collision){
        if(std::abs(tri.normal[1])<kWalkableNormalY)continue;
        if(tri.maximum[0]<lo[0]-kOffsetPad||tri.minimum[0]>hi[0]+kOffsetPad||
           tri.maximum[2]<lo[1]-kOffsetPad||tri.minimum[2]>hi[1]+kOffsetPad)continue;
        band.push_back(tri);
    }
    return band;
}
void SettleTrollVaultLanding(TrollChapterRuntime& t,const std::vector<CollisionTriangle>& collision,
    const zones::Query& zones,const troll::Vec& harry){
    const auto& gaps=t.chapter.gaps();
    if(!t.vault.active||t.vault.gap>=gaps.size())return;
    const auto& gap=gaps[t.vault.gap];
    const float half=kPlayerCapsuleHalfHeightMeters/kMetersPerUnrealUnit;
    const float floor_uu=harry[2]-half+(gap.landing_z-gap.takeoff_z);
    const auto started=std::chrono::steady_clock::now();
    const auto band=TrollVaultBand(t,collision,gap,t.vault.from[1],floor_uu);
    const auto probe=[&](float x,float y)->std::optional<float>{
        const auto local=TrollToLocal(t,{x,y,floor_uu});float floor=0;
        if(!FindPropGroundBelowWithin(band,AddVector(local,{0,.25F,0}),.6F,&floor))return std::nullopt;
        auto stand=local;stand[1]=floor+kPlayerCapsuleHalfHeightMeters;
        const auto u=LocalToTroll(t,stand);
        if(zones.pain_count()&&(zones.PainAt({u[0],u[1],u[2]-half+2}).pain||zones.PainAt({u[0],u[1],u[2]}).pain))return std::nullopt;
        return u[2];
    };
    const auto before=t.vault.to;
    const bool moved=troll::SettleVaultLanding(t.vault,gaps,probe);
    const auto cpu_us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-started).count();
    HPVR_LOGI("[hpvr.quest.troll] status=VAULT_LANDING gap=%zu settled=%d from_x=%.0f to=%.0f,%.0f,%.0f old_x=%.0f limit_x=%.0f band=%zu/%zu us=%lld",
        t.vault.gap,moved?1:0,harry[0],t.vault.to[0],t.vault.to[1],t.vault.to[2],before[0],gap.limit_x,band.size(),collision.size(),static_cast<long long>(cpu_us));
}

// Chase locomotion (BossEncounterTrigger0 bReverseInput): any deflection on
// the course axis runs Harry toward +X at his map GroundSpeed (retail
// aForward=abs(aForward*2)), free head yaw; auto-vault across the troll's jump
// gaps; CutIdleing freeze. Both troll maps keep Harry out of the BlockAll
// route guides and the BlockPlayers (BlockPlayerBRoomTroll once the arena
// fence is on). Returns true when it produced the whole move; otherwise it may
// rewrite `request` for the normal path.
bool QuestScene::ResolveTrollChaseMovement(const std::array<float,3>& capsule,std::array<float,3>& request,LocomotionMove* output) const{
    State& state=*state_;auto& t=state.troll;
    if(t.pre){ConstrainTrollMove(t,t.pre_layout.fences,capsule,request);return false;}
    if(!t.chase)return false;
    if(t.freeze){*output={};return true;}
    const auto step=std::clamp(state.physics_step,1.0F/240,.05F);
    if(t.vault.active){
        const auto next=troll::AdvanceVault(t.vault,step);
        *output={};output->displacement=SubtractVector(TrollToLocal(t,next),capsule);return true;
    }
    const auto harry=LocalToTroll(t,capsule);
    if(t.chapter.chase_input()){
        auto forward=SubtractVector(TrollToLocal(t,{harry[0]+1,harry[1],harry[2]}),capsule);forward[1]=0;
        const float length=std::hypot(forward[0],forward[2]);
        if(length>1e-6F){
            forward=ScaleVector(forward,1/length);
            const std::array<float,3> across{-forward[2],0,forward[0]};
            const auto chase=troll::ChaseRequest(request[0]*forward[0]+request[2]*forward[2],
                request[0]*across[0]+request[2]*across[2],kTrollVrWalkMetersPerSecond,step,t.chapter.layout().harry_ground_speed);
            request[0]=forward[0]*chase[0]+across[0]*chase[1];request[2]=forward[2]*chase[0]+across[2]*chase[1];
            const float speed=std::max(0.0F,chase[0])/kMetersPerUnrealUnit/step;
            if(troll::MaybeStartVault(t.vault,t.chapter.gaps(),harry,speed)){
                HPVR_LOGI("[hpvr.quest.troll] status=VAULT gap=%zu",t.vault.gap);
                SettleTrollVaultLanding(t,state.collision_triangles,state.challenge.zones,harry);
                const auto next=troll::AdvanceVault(t.vault,step);
                *output={};output->displacement=SubtractVector(TrollToLocal(t,next),capsule);return true;
            }
        }
    }
    ConstrainTrollMove(t,t.chapter.layout().fences,capsule,request);
    return false;
}
