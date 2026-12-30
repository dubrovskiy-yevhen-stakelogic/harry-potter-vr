// Desk bench command `play chase`: a closed-loop pilot for the four broom maps (9 Lev2_RemChase, 13 Lev2_Quid1,
// 21 Lev3_Quid2, 26 Lev5_FlyKeys). It only produces controller input, as a player would: where to look (the head, and
// so the wand, points there), the left stick (forward), the right stick Y (climb / dive), sprint (broom boost), the
// trigger (Quidditch boost), B (Quidditch brake), the right grip (Quidditch hand catch) and the confirm button (the
// GameBump "hit Malfoy" / the retail key catch). Flight, collision, the referee, the trail, progress, the catch bar
// and every reward are the shipped code. The policy is the one of the owned playthrough sims
// (quest_playthrough_remchase.cpp, quest_playthrough_quid1.cpp, quest_playthrough_lev5_flykeys.cpp).
// The pilot reads where the snitch / Draco / the winged key is from the game, which a player sees on screen.
// Developer PCVR bench builds only: quest_scene.cpp includes this under HPVR_DEVELOPER_MAPS && HPVR_PCVR.
QuestScene::BenchChaseIntent QuestScene::BenchPlayChase(float step){
    auto& s=*state_;BenchChaseIntent out;
    static float report=0,pulse=0;static std::vector<std::array<float,3>> crumbs;static float crumb_clock=0;
    static bool backing=false;static int last_phase=-1;
    report-=step;pulse-=step;
    if(IsCutscenePlaying()||IsFrontEndVisible()||s.death_time>=0){crumbs.clear();return out;}
    const auto to_dir=[](const std::array<float,3>& from,const std::array<float,3>& to){
        auto d=SubtractVector(to,from);const float l=std::sqrt(DotVector(d,d));return l>1e-4F?ScaleVector(d,1.0F/l):std::array<float,3>{0,0,-1};};
    const auto climb=[](float dy){return std::clamp(dy/1.5F,-1.0F,1.0F);};
#if HPVR_ENABLE_QUIDDITCH_RUNTIME
    if(HasQuidditchMatch(s.map_id)&&s.quidditch.match){
        auto& q=s.quidditch;const auto& m=*q.match;
        const auto mode=m.harry_mode();const auto referee=m.referee().state();
        // EnterCatch puts Harry in Pursue while the catch bar runs (quest_quid_match.cpp).
        const bool flying=mode==quidditch::HarryMode::FreeFlight||mode==quidditch::HarryMode::Pursue||mode==quidditch::HarryMode::Catching;
        if(!flying)return out;
        const auto harry=q.frame.ToScene(m.harry_position());
        const bool catching=referee==quidditch::RefereeState::Catch;
        const auto snitch=q.frame.ToScene(catching?m.snitch_render_position():m.snitch().position());
        const float d_uu=quidditch::Length(quidditch::Sub(m.snitch().position(),m.harry_position()));
        out.active=true;out.from=harry;out.direction=to_dir(catching?s.last_player:harry,snitch);out.distance_m=d_uu*kMetersPerUnrealUnit;
        out.boost=!catching&&d_uu>200;out.brake=!catching&&d_uu<100;
        // Like a person: the hand rests where it is, and closes a quarter of a second after the snitch came to it.
        // Or, as at the desk where the hand cannot reach out, a quarter of a second after the bar was seen in its zone.
        const float palm_uu=q.palm_valid?quidditch::Length(quidditch::Sub(q.frame.FromScene({q.palm[0],q.palm[1],q.palm[2]}),m.snitch_render_position())):-1;
        static float near=0;near=catching&&palm_uu>=0&&palm_uu<=.75F*m.options().hand_reach_uu?near+step:0;
        static std::vector<float> bars;static float bar_clock=0;bar_clock=catching?bar_clock+step:0;
        if(!catching)bars.clear();
        const auto ticks=static_cast<std::size_t>(bar_clock*100); // the bar, one sample every 10 ms
        while(catching&&bars.size()<=ticks)bars.push_back(m.catch_bar().target);
        const bool bar_seen=bars.size()>25&&bars[bars.size()-26]<48;
        if((near>=.25F||bar_seen)&&pulse<=0){out.grip=true;pulse=.7F;}
        if(out.grip)HPVR_LOGI("[hpvr.bench.chase] map=%u grip bar=%.0f palm_to_snitch_uu=%.1f reach_uu=%.0f",s.map_id,m.catch_bar().target,palm_uu,m.options().hand_reach_uu);
        if(report<=0||static_cast<int>(referee)!=last_phase){
            report=2;last_phase=static_cast<int>(referee);
            HPVR_LOGI("[hpvr.bench.chase] map=%u referee=%u mode=%u harry=%.2f,%.2f,%.2f snitch=%.2f,%.2f,%.2f d_m=%.2f speed=%.0f bar=%.0f life=%.0f boost=%u brake=%u",
                s.map_id,static_cast<unsigned>(referee),static_cast<unsigned>(mode),harry[0],harry[1],harry[2],snitch[0],snitch[1],snitch[2],
                out.distance_m,m.harry_speed(),m.catch_bar().target,m.health().life,out.boost,out.brake);
        }
        return out;
    }
#endif
    std::array<float,3> body=s.last_player;body[1]-=kPlayerEyeHeightMeters;
    if(s.player_capsule_valid&&!s.restore_pending)body=s.player_capsule;
    if(IsRemChaseMap(s.map_id)&&s.remchase.loaded){
        auto& rc=s.remchase;const auto& c=rc.chase;const auto& tuning=rc.metadata.tuning;
        if(!s.broom.active||!remchase::HarryControllable(c)){crumbs.clear();return out;}
        const auto draco=rc.frame.ToScene(c.draco.location);
        crumb_clock-=step;
        if(crumb_clock<=0){crumb_clock=.2F;if(crumbs.empty()||std::sqrt(DotVector(SubtractVector(draco,crumbs.back()),SubtractVector(draco,crumbs.back())))>.5F)crumbs.push_back(draco);}
        const auto dist=[&](const std::array<float,3>& p){const auto d=SubtractVector(p,body);return std::sqrt(DotVector(d,d));};
        while(crumbs.size()>1&&dist(crumbs.front())<2.0F)crumbs.erase(crumbs.begin());
        const float to_draco=dist(draco);
        if(c.touching)backing=true;
        if(backing&&to_draco>tuning.touch_distance*1.4F*kMetersPerUnrealUnit)backing=false;
        const auto aim=to_draco<400*kMetersPerUnrealUnit||crumbs.empty()?draco:crumbs.front();
        auto direction=to_dir(body,aim);
        for(const auto& mine:c.mines){  // keep out of a mine's touch radius (the sim's rule)
            const auto at=rc.frame.ToScene(mine.location);const auto away=SubtractVector(body,at);const float d=std::sqrt(DotVector(away,away));
            if(d<tuning.mine_touch_distance*3*kMetersPerUnrealUnit&&d>.02F)direction=AddVector(direction,ScaleVector(away,1.5F/d));
        }
        direction=to_dir({0,0,0},direction);
        out.active=true;out.from=body;out.direction=direction;out.distance_m=to_draco;
        out.forward=backing?.5F:1.0F;out.vertical=climb(aim[1]-body[1]);out.boost=!backing&&to_draco>3.0F;
        if(remchase::BumpPromptVisible(c)&&c.phase_time>=1.0F&&pulse<=0){out.confirm=true;pulse=.5F;}
        if(report<=0||static_cast<int>(c.phase)!=last_phase){
            report=2;last_phase=static_cast<int>(c.phase);
            HPVR_LOGI("[hpvr.bench.chase] map=%u phase=%u body=%.2f,%.2f,%.2f draco=%.2f,%.2f,%.2f d_m=%.2f bumps=%u health=%d crumbs=%zu backing=%u",
                s.map_id,static_cast<unsigned>(c.phase),body[0],body[1],body[2],draco[0],draco[1],draco[2],to_draco,c.draco.bumps,c.health,crumbs.size(),backing);
        }
        return out;
    }
    if(IsFlyKeysMap(s.map_id)&&s.flykeys.loaded){
        auto& rt=s.flykeys;const auto& g=rt.game;const auto& m=rt.metadata;
        if(!s.broom.active||(g.phase!=flykeys::Phase::Play&&g.phase!=flykeys::Phase::Catch))return out;
        // The sim's pilot: fly at the key's path point, held back by the retail tracking offset (it shrinks as progress rises).
        const auto key=rt.frame.ToScene(g.key_location),path=rt.frame.ToScene(g.key_path_location);
        const auto forward=rt.frame.DirectionToScene(g.key_forward);
        const float offset=m.tuning.tracking_offset*(1.0F-flykeys::Progress01(g))*kMetersPerUnrealUnit;
        const auto goal=SubtractVector(path,ScaleVector(forward,offset));
        const auto to_goal=SubtractVector(goal,body);const float d_goal=std::sqrt(DotVector(to_goal,to_goal));
        out.active=true;out.from=body;out.direction=to_dir(body,g.phase==flykeys::Phase::Catch?key:(d_goal>.5F?goal:key));
        out.distance_m=d_goal;out.forward=std::clamp(d_goal/1.0F,0.0F,1.0F);out.vertical=climb(goal[1]-body[1]);out.boost=d_goal>3.0F;
        if(flykeys::CatchZone(g,m)&&g.catch_aim<m.tuning.catch_zone&&pulse<=0){out.confirm=true;pulse=.5F;}
        if(report<=0||static_cast<int>(g.phase)!=last_phase){
            report=2;last_phase=static_cast<int>(g.phase);
            HPVR_LOGI("[hpvr.bench.chase] map=%u phase=%u body=%.2f,%.2f,%.2f key=%.2f,%.2f,%.2f goal_d_m=%.2f progress=%.1f bar=%.0f health=%d",
                s.map_id,static_cast<unsigned>(g.phase),body[0],body[1],body[2],key[0],key[1],key[2],d_goal,g.progress,g.catch_bar,g.health);
        }
        return out;
    }
    return out;
}

// `jumpto`: the air state the bench jump pilot steers by (xr_vulkan_smoke.cpp). Read only.
QuestScene::BenchJumpInfo QuestScene::BenchJumpState() const{
    const auto& s=*state_;BenchJumpInfo out;
    out.jump=s.jump.active;out.climb=s.climb.active;out.air=s.jump.air;out.vy=s.jump.velocity;
    out.gravity=kJumpGravityMps2;out.air_accel=kJumpAirAccelMps2;out.air_max=kJumpAirMaxSpeedMps;out.half_height=kPlayerCapsuleHalfHeightMeters;
    return out;
}
bool QuestScene::BenchFloorAt(const std::array<float,3>& body,float* floor) const{
    return FindCollisionGroundHeight(state_->collision_triangles,body[0],body[2],body[1]-kPlayerCapsuleHalfHeightMeters,floor);
}
// `jumpto ... @ref` / `waitnear ref ...`: how far a mover (actor reference) has carried a point from its key 0
// (the bench coordinates of a pad are taken at key 0, as `dump` lists the movers). Read only.
bool QuestScene::BenchMoverAway(std::int32_t reference) const{
    for(const auto& door:state_->doors)if(door.actor_reference==reference)return door.phase>.02F;
    return false;
}
bool QuestScene::BenchMoverDelta(std::int32_t reference,std::array<float,3>* delta) const{
    for(const auto& door:state_->doors){
        if(door.actor_reference!=reference)continue;
        const auto now=movers::BuildTransform(door.placement,door.motion.pose),rest=movers::BuildTransform(door.placement,door.motion.keys[0]);
        const auto a=movers::TransformPoint(now,door.placement.pivot_scene),b=movers::TransformPoint(rest,door.placement.pivot_scene);
        *delta={a[0]-b[0],a[1]-b[1],a[2]-b[2]};return true;
    }
    return false;
}
