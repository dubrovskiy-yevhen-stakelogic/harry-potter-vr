// Lev3_Intro (campaign id 14) scene adapter. Included inside the anonymous
// namespace of quest_scene.cpp, after quest_grounds_scene.inl. Story decisions live in the
// portable hpvr::quest::lev3_intro::Flow; this file only loads the authored scenes through the
// existing interpreter loader and reports what the map needs from the cook (clips) and the
// interpreter (ops).

struct Lev3IntroScenes {
    lev3_intro::Census census;
    std::map<std::string,IntroCutscene> scenes;     // folded object name -> scene
    std::set<std::string> clips;                    // Animate and CutWalk/Idle/Talk clips
    std::set<std::string> unsupported_ops;          // ops the interpreter would log as UNSUPPORTED
    std::size_t camera_tracks=0;
};

inline bool Lev3IntroInterpreterOp(std::string_view op){
    static constexpr std::array<std::string_view,26> kOps{
        "none","preface","capture","release","trigger","changelevel","face","turnto","animate","setidle",
        "setwalk","fadein","fadeout","emote","camprox","camrestore","camspeed","cue","waitfor","goto",
        "moveto","sleep","teleport","say","talk",""};
    return dialogue::SpeechCommand(op)||std::ranges::find(kOps,op)!=kOps.end();
}

inline bool LoadLev3IntroScenes(const wand::Hp1ActorVisualCensus& census,
                                const hpvr_hp1_player_start_report& player_start,
                                float player_start_yaw,Lev3IntroScenes* output){
    if(output==nullptr)return false;
    Lev3IntroScenes result;
    result.census=lev3_intro::LoadCensus(census);
    if(!result.census.valid){
        HPVR_LOGE("[hpvr.quest.lev3_intro] status=CENSUS_REJECTED error=%s",result.census.error.c_str());
        return false;
    }
    std::set<std::int32_t> cast;
    for(const auto& info:result.census.scenes){
        IntroCutscene scene;
        if(!LoadIntroCutscene(census,player_start,player_start_yaw,&scene,info.object_name,false)){
            HPVR_LOGE("[hpvr.quest.lev3_intro] status=SCENE_REJECTED object=%s",info.object_name.c_str());
            return false;
        }
        // The loader marks a scene as playing; the Flow decides when it starts.
        scene.playing=false;
        scene.play_on_load=info.level_load;
        for(const auto& track:scene.tracks){
            cast.insert(track.actor_reference);
            if(track.camera)++result.camera_tracks;
            for(const auto& line:track.commands){
                if(line.empty())continue;
                const auto separator=line.find(' ');
                const auto op=AsciiFold(line.substr(0,separator));
                if(!Lev3IntroInterpreterOp(op))result.unsupported_ops.insert(op);
                if(op=="animate"&&separator!=std::string::npos){
                    auto clip=AsciiFold(line.substr(separator+1));
                    while(!clip.empty()&&clip.back()==' ')clip.pop_back();
                    if(!clip.empty())result.clips.insert(clip);
                }
            }
        }
        result.scenes.emplace(info.object_name,std::move(scene));
    }
    for(const auto& actor:census.actors){
        if(!cast.contains(actor.actor_reference))continue;
        for(const auto& p:actor.serialized_properties){
            const auto name=AsciiFold(p.name);
            if((name=="cutwalkanim"||name=="cutidleanim"||name=="cuttalkanim")&&p.text_value_serialized&&!p.text_value.empty()){
                auto clip=AsciiFold(p.text_value);if(clip=="breath")clip="breathe";
                result.clips.insert(clip);
            }
        }
    }
    HPVR_LOGI("[hpvr.quest.lev3_intro] status=READY scenes=%zu clips=%zu unsupported_ops=%zu camera_tracks=%zu",
        result.scenes.size(),result.clips.size(),result.unsupported_ops.size(),result.camera_tracks);
    *output=std::move(result);
    return true;
}

// ---------------------------------------------------------------------------
// Runtime glue. Map 14 runs on the generic walking-map
// path exactly like map 6 (MapEventGraph cutscenes, the generalised spell
// lesson, CHALLENGE_WORLD checkpoints, RequestLevelTravel). The census decides
// the few Lev3_Intro rules the generic graph does not express:
//   - CutScene4 (exit) and CutScene3 (card sale) never start from their touch
//     volumes: the exit only from the lesson's CUTFLIPBEGIN Event, the sale
//     only from a merchant purchase.
//   - Mover58 (DADA1) is serialized at KeyNum 1: it starts open and the
//     first DADA1 TriggerToggle closes it.
//   - Engine.Dispatcher FireplaceFire ignores triggers for its OutDelays
//     sequence (2.5 s), so a second cutscene fire inside it is dropped.
//   - Engine.Trigger actors serialized bCollideActors=False lose their touch
//     zones (only events reach them, as in retail).
//   - Fred0 (the one merchant the sale scene casts) sells the card scene for
//     its authored price.
struct Lev3IntroRuntime {
    bool active=false;
    lev3_intro::Census census;
    lev3_intro::DispatcherLockout fireplace;
    double map_seconds=0;
    std::int32_t merchant=0;
    unsigned price=0;
    std::string sale_tag;
    std::vector<std::int32_t> touch_suppressed;  // cutscene and inert trigger refs whose touch zones were removed
    bool door_keyed=false;
};

// Re-bases a mover serialized at KeyNum k: the cooked brush sits at
// Location = BasePos + KeyPos[k], so key k becomes the identity pose and the
// mover is settled there with the TriggerToggle direction "open".
inline bool StartMoverAtKey(DoorDraw& door,std::uint32_t key){
    auto& m=door.motion;
    if(key==0||key>=m.count||m.count>m.keys.size())return false;
    const auto base=m.keys[key];
    for(std::uint32_t i=0;i<m.count;++i)for(unsigned axis=0;axis<3;++axis){
        m.keys[i].offset_unreal[axis]-=base.offset_unreal[axis];
        m.keys[i].rotation_units[axis]-=base.rotation_units[axis];
    }
    if(!movers::Settle(m,key))return false;
    door.opening=true;
    return true;
}

inline bool LoadLev3IntroRuntime(const wand::Hp1ActorVisualCensus& census,ChallengeRuntime& challenge,
                                 std::vector<DoorDraw>& doors,Lev3IntroRuntime* output){
    if(output==nullptr)return false;
    Lev3IntroRuntime result;
    result.census=lev3_intro::LoadCensus(census);
    if(!result.census.valid){
        HPVR_LOGE("[hpvr.quest.lev3_intro] status=CENSUS_REJECTED error=%s",result.census.error.c_str());
        return false;
    }
    const auto& cc=result.census;
    for(const auto& name:{cc.exit,cc.card_sale}){
        const auto* scene=cc.Scene(name);
        if(scene==nullptr||!challenge.scenes.contains(scene->actor_reference)){
            HPVR_LOGE("[hpvr.quest.lev3_intro] status=SCENE_MISSING object=%s",name.c_str());
            return false;
        }
        std::erase_if(challenge.spatial,[&](const ChallengeSpatial& zone){return zone.reference==scene->actor_reference;});
        result.touch_suppressed.push_back(scene->actor_reference);
    }
    // bCollideActors=False triggers are inert in retail (Trigger17 by the DADA
    // door would otherwise close Mover58 in the player's face); only events reach them.
    for(const auto ref:cc.inert_triggers){
        std::erase_if(challenge.spatial,[&](const ChallengeSpatial& zone){return zone.reference==ref;});
        result.touch_suppressed.push_back(ref);
    }
    result.fireplace.sequence_seconds=cc.fireplace_sequence_seconds;
    if(cc.door_key_num>0){
        for(auto& door:doors)if(door.actor_reference==cc.door)result.door_keyed=StartMoverAtKey(door,cc.door_key_num);
        if(!result.door_keyed){
            HPVR_LOGE("[hpvr.quest.lev3_intro] status=DOOR_KEY_REJECTED door=%d key=%u",cc.door,unsigned(cc.door_key_num));
            return false;
        }
    }
    const auto& seller=cc.merchants.front();
    const auto* sale=cc.Scene(cc.card_sale);
    result.merchant=seller.actor_reference;result.price=seller.price;result.sale_tag=sale?sale->tag:std::string{};
    if(result.sale_tag.empty()||!result.price)return false;
    result.active=true;
    HPVR_LOGI("[hpvr.quest.lev3_intro] status=RUNTIME_READY exit=%s sale=%s merchant=%d price=%u door=%d key=%u fireplace_s=%.2f",
        cc.exit.c_str(),cc.card_sale.c_str(),result.merchant,result.price,cc.door,unsigned(cc.door_key_num),cc.fireplace_sequence_seconds);
    *output=std::move(result);
    return true;
}

// A cast script "Trigger <tag>" on map 14. False drops the trigger (the
// FireplaceFire dispatcher is still running its OutDelays sequence).
inline bool AcceptLev3IntroTrigger(Lev3IntroRuntime& runtime,std::string_view tag){
    if(!runtime.active||AsciiFold(std::string(tag))!="fireplacefire")return true;
    const bool accepted=runtime.fireplace.Accept(runtime.map_seconds);
    if(!accepted)HPVR_LOGI("[hpvr.quest.lev3_intro] status=DISPATCHER_LOCKOUT tag=FireplaceFire t=%.2f",runtime.map_seconds);
    return accepted;
}
// Retail possesses the placed harry0 (beside CutScene0's HPLoc and inside
// Trigger6, the arrival MU1), not Engine.PlayerStart ordinal 0. A new game or arrival
// starts at harry0's grounded feet facing its Rotation.Yaw (the HF3 rule, quest_hogfront3.inl).
inline HogFront3Spawn Lev3IntroPlacedSpawn(const lev3_intro::Census& census,const std::vector<CharacterDraw>& cast,float player_start_yaw){
    HogFront3Spawn spawn;
    const auto harry=std::ranges::find(cast,census.harry,&CharacterDraw::actor_reference);
    if(!census.valid||!census.harry||harry==cast.end())return spawn;
    spawn.valid=true;spawn.feet=harry->base_origin;
    spawn.yaw=std::remainder(player_start_yaw-static_cast<float>(census.harry_yaw)*kTau/65536.0F,kTau);
    return spawn;
}
// A checkpoint restore rewinds the map clock; the lockout must not outlive it.
inline void ResetLev3IntroClock(Lev3IntroRuntime& runtime){runtime.map_seconds=0;runtime.fireplace.busy_until=-1;}
