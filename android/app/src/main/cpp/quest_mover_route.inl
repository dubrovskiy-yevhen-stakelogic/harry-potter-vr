// Retail Engine.Mover KeyNum, PadLock Event relay and camera-only scenes. Included by quest_scene.cpp
// before quest_challenge_scene.inl. Runtime only: nothing here is cooked.
#pragma once

// Engine.Mover.BeginPlay places a mover at BasePos+KeyPos[KeyNum] and the editor saves Location there, so the
// cooked brush (port pose 0) is retail key KeyNum, and the port keys (raw KeyPos/KeyRot) are offsets from key 0.
// Re-based, port pose i is retail key i: KeyPos[i]-KeyPos[KeyNum], KeyRot[i]-KeyRot[KeyNum].
inline void RebaseMoverKeys(movers::Motion& m,std::uint32_t key){
    const auto base=m.keys[key];
    for(std::uint32_t i=0;i<m.count;++i)for(unsigned axis=0;axis<3;++axis){
        m.keys[i].offset_unreal[axis]-=base.offset_unreal[axis];
        m.keys[i].rotation_units[axis]-=base.rotation_units[axis];
    }
}

// Retail KeyNum rules the cooked keys do not carry (scan of all 40 retail maps: only Lev2_Inc_A matches either rule).
//  - Engine.LoopMover.BeginPlay sets KeyNum=0 before Mover.BeginPlay: it starts at key 0 whatever was saved
//    (Lev2_Inc_A LoopMover0, the tree elevator, saved at key 1 = 7.70 m; retail starts at the bottom, 2.58 m).
//  - A 2-key TriggerOpenTimed mover saved at KeyNum 1 (Lev2_Inc_A DoubleDoors Mover3/Mover4): DoOpen InterpolateTo(1)
//    is a MoveTime no-op, DoClose InterpolateTo(Max(0,KeyNum-1)) then swings it to key 0, where it stays; a later
//    Trigger goes to key 1 and back to key 0. Port pose 0 stays the saved (closed) key 1 and port pose 1 is retail
//    key 0; keyed_open_timed keeps it there (quest_challenge_runtime.inl), and the no-op open is a MoveTime delay.
template<class Actor>
void BindRetailMoverKey(DoorDraw& door,const Actor& actor){
    if(door.retail_key_bound||door.grid)return;
    door.retail_key_bound=true;
    std::uint32_t key=0;
    for(const auto& p:actor.serialized_properties)if(AsciiFold(p.name)=="keynum"&&p.value.size()==1)key=p.value[0];
    auto& m=door.motion;
    if(key==0||key>=m.count||m.count>m.keys.size())return;
    const auto cls=AsciiFold(actor.qualified_class_name);
    if(cls=="engine.loopmover"&&door.looping){
        RebaseMoverKeys(m,key);
        (void)movers::Settle(m,0);
        HPVR_LOGI("[hpvr.quest.doors] status=RETAIL_KEYNUM actor=%d class=loopmover saved_key=%u start_key=0",door.actor_reference,key);
    }else if(cls=="engine.mover"&&door.initial_state=="triggeropentimed"&&m.count==2&&key==1){
        RebaseMoverKeys(m,key);
        std::swap(m.keys[0],m.keys[1]);
        (void)movers::Settle(m,0);
        door.keyed_open_timed=true;
        door.delay+=door.open_seconds;  // DoOpen InterpolateTo(1) at key 1: MoveTime without motion
        HPVR_LOGI("[hpvr.quest.doors] status=RETAIL_KEYNUM actor=%d class=mover saved_key=%u open_key=0 state=%s",door.actor_reference,key,door.initial_state.c_str());
    }
}

// HProps.PadLock.Trigger: SetTimer(timetoUnlock 0.1 s) -> Timer: destroy() -> Decoration.Destroyed triggers Event.
// Only Lev2_Inc_A PadLock0 (Event DoubleDoors) authors one. The port has no timer: the lock is gone at once and the
// Event fires with it (0.1 s early). A bHidden lock's first Trigger only shows it, so it relays on the second.
// Returns true when the Event was relayed.
template<class Props,class Progress>
bool RelayPadlockEvent(MapEventGraph& graph,std::int32_t ref,const Props& props,const Progress& progress,bool shown_before){
    const auto* node=graph.Find(ref);
    if(!node||node->class_name!="hprops.padlock"||node->event.empty()||node->signaled)return false;
    const bool hidden=std::ranges::any_of(props,[&](const auto& prop){return prop.reference==ref&&prop.name==kHiddenPadlock;});
    if(hidden&&!shown_before)return false;
    (void)progress;
    if(!graph.Signal(ref))return false;
    HPVR_LOGI("[hpvr.quest.challenge] status=PADLOCK_EVENT ref=%d event=%s",ref,node->event.c_str());
    return true;
}

// A save made before the relay existed can hold a destroyed PadLock0 whose DoubleDoors never fired (spellTrigger4
// is once only, so that save was stuck at closed doors). The lock being gone means retail fired its Event: do it now.
template<class Props,class Progress,class Activated>
void RepairPadlockEvents(MapEventGraph& graph,const Props& props,const Progress& progress,Activated activated){
    for(const auto& prop:props){
        if(prop.name!="hprops.padlock"&&prop.name!=kHiddenPadlock)continue;
        const bool gone=prop.name==kHiddenPadlock?activated(progress,prop.reference+kPadlockOpened):activated(progress,prop.reference);
        if(gone&&RelayPadlockEvent(graph,prop.reference,props,progress,true))
            HPVR_LOGI("[hpvr.quest.challenge] status=PADLOCK_EVENT_RESTORED ref=%d",prop.reference);
    }
}

// A scene without a Harry track (Lev3_Lumos CutScene3 BridgeCam moves only the camera) never re-seats
// the cast Harry, and its release then put the player back where that actor was left by an earlier scene (or at the
// map start). Retail CutScene/BaseCam never sets the player's Location for such a scene: Harry stays where he stands.
// Seat the cast Harry at the player now, as a Harry track would, so the release finds him there. Retail does not turn
// him either: he keeps the player's heading (`head` is the world head transform, forward = -Z). Without it the
// first-person eye of the scene's last frames (after the camera's Restore) and the release took the cast Harry's stale
// yaw, a forced turn of about 70 deg at the Lev3_Lumos bridges switch.
template<class Scene,class Actors,class Matrix>
void SeatUntrackedHarry(const Scene& scene,Actors& actors,const std::array<float,3>& player_head,const Matrix& head){
    const float fx=-head[8],fz=-head[10];const bool facing=std::hypot(fx,fz)>1e-3F;
    for(auto& a:actors){
        if(!a.player||std::ranges::any_of(scene.tracks,[&](const auto& t){return t.actor_reference==a.actor_reference;}))continue;
        auto feet=player_head;feet[1]-=kPlayerCapsuleHalfHeightMeters+kPlayerEyeHeightMeters;
        a.cutscene_offset=SubtractVector(feet,a.base_origin);
        if(facing)a.yaw=a.desired_yaw=std::atan2(fx,fz);
    }
}

// An idle (never triggered) LoopMover rests at its key. A save from before the KeyNum re-base holds Lev2_Inc_A
// LoopMover0 at the old pose 0 (7.70 m, retail key 1); settling it at its key puts it back at the retail bottom.
// For any other saved idle loop mover the pose already is its key, so this changes nothing.
inline void SettleIdleLoopMover(DoorDraw& d){
    if(d.looping&&!d.loop_started&&!d.motion.moving&&d.motion.current<d.motion.count)(void)movers::Settle(d.motion,d.motion.current);
}
