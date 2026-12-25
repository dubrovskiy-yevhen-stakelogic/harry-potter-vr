// Retail CutScene "Teleport <mark>" is Actor.SetLocation(mark): the
// cast member always leaves its old spot, then baseChar physFalling drops it to
// the first floor below (ZoneGravity), however deep. The port's script grounding
// searches only 3 m (FindPropGroundBelow). Lev3_Intro CutScene1 parks the twins in a sealed
// holding room (FredOut/GeorgeOut, floor 4.2 m below the marks); left at FredEnd/GeorgeEnd they
// would wall Harry off from the common room and Fred0's card sale. Lev_Tut1 CutScene5/6
// FredGone/GeorgeGone take the same path.
inline std::array<float,3> RetailTeleportSpot(const std::vector<CollisionTriangle>& triangles,
                                              const std::array<float,3>& mark){
    float floor=0;
    if(SnareCastFloorBelow(triangles,mark,&floor))return {mark[0],floor,mark[2]};
    return mark;  // no floor at all: SetLocation leaves it at the mark
}
// True when the grounded placement did not reach the mark (the 3 m search failed).
inline bool TeleportFellShort(const std::array<float,3>& placed,const std::array<float,3>& mark){
    return std::hypot(placed[0]-mark[0],placed[2]-mark[2])>.05F;
}
// Retail CutScene "Capture" on Harry calls baseHarry.CutDoIdle: state CutIdleing begins with
// SetPhysics(PHYS_Rotating) and MoveSmooth(vect(0,0,-100)) "make sure on ground" (HPBase baseHarry). A cutscene
// that captures Harry in mid-jump (Lev3_PreDungeon Tut1Fred0's sale fires on the jump onto the table) puts him
// on the floor at most 100 uu below his feet. Freezing the jump would leave him hanging in the air until the
// cutscene releases him. No floor within 100 uu: MoveSmooth would leave him lower but still airborne, and here
// the fall resumes on release.
inline bool RetailCutIdleGround(const std::vector<CollisionTriangle>& triangles,const std::array<float,3>& center,
                                std::array<float,3>* landed){
    constexpr float kMoveSmoothDown=100.0F*kMetersPerUnrealUnit;
    const float feet=center[1]-kPlayerCapsuleHalfHeightMeters;float floor=0;
    // Surfaces from feet-100 uu up to the feet (never one above them).
    if(!FindCollisionGroundHeight(triangles,center[0],center[2],feet-kMoveSmoothDown+kStageGroundSearchDownMeters,&floor,
                                  kMoveSmoothDown-kStageGroundSearchDownMeters))return false;
    *landed={center[0],floor+kPlayerCapsuleHalfHeightMeters,center[2]};
    return true;
}
template<class State> void RetailCutIdleCapture(State& state){
    if(!state.jump.active||state.climb.active||state.restoring||state.restore_pending||!state.player_capsule_valid)return;
    std::array<float,3> at{};
    if(!RetailCutIdleGround(state.collision_triangles,state.player_capsule,&at)){
        HPVR_LOGI("[hpvr.quest.jump] status=CUT_IDLE_NO_FLOOR center=%.2f,%.2f,%.2f",state.player_capsule[0],state.player_capsule[1],state.player_capsule[2]);
        return;
    }
    HPVR_LOGI("[hpvr.quest.jump] status=CUT_IDLE_GROUND from=%.2f,%.2f,%.2f floor=%.2f",state.player_capsule[0],state.player_capsule[1],
              state.player_capsule[2],at[1]-kPlayerCapsuleHalfHeightMeters);
    state.jump={};state.jump_pending=false;
    state.placement=state.frontend.progress;state.placement.player=at;state.placement.player[1]+=kPlayerEyeHeightMeters;
    state.placement.yaw=state.last_yaw;state.restore_pending=true;
}
