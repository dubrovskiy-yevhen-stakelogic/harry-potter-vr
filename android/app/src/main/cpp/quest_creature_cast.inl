// The doxie of Lev2_Inc_A CutScene6. Included by quest_scene.cpp after quest_mover_riders.inl.
//
// (Lev2_Inc_A CutScene6, Doxie0). Retail Cast3Script "Dox": WaitFor DoxAttack / Teleport DoxTel / Trigger
// TriggerSetBaseCharOnPatrolPath / Sleep / Cue Run! / WaitFor CutEnd / Trigger Doxie1. CutScene.uc CUT_GOTO is
// actor.SetLocation(mark), and the script never captures the doxie, so Doxie1's own states (patrol, PreMovePrep ...)
// go on from the mark. The port moved only the draw: the director's Doxie stayed in its sealed off-stage cell, and once
// the scene ended the draw went back there. It is the only CutScene of the campaign with a director creature in its cast.
namespace creature_cast {
// A cast doxie without Capture / Moveto lines runs its own state code through the scene: the director keeps posing it.
inline bool CastRunsItself(const CreatureRuntime& c,const CutsceneTrack& track){
    const auto cls=c.census.class_of.find(track.actor_reference);
    if(track.camera||cls==c.census.class_of.end()||cls->second!="hog2.doxie1")return false;
    return std::ranges::none_of(track.commands,[](const std::string& line){
        const auto op=AsciiFold(line.substr(0,line.find(' ')));return op=="capture"||op=="moveto";});
}
// CUT_GOTO on such an actor. True when the director took the move (the script grounding must not drop a flyer to the floor).
inline bool TeleportCreature(CreatureRuntime& c,std::vector<CharacterDraw>& draws,CutsceneTrack& track,const std::array<float,3>& mark){
    if(!CastRunsItself(c,track)||!c.director.doxies().Place(track.actor_reference,c.frame.ToUnreal(mark)))return false;
    track.position=mark;
    auto poses=c.director.Poses();
    std::erase_if(poses,[&](const auto& pose){return pose.actor!=track.actor_reference;});
    (void)ApplyCreaturePoses(c.frame,poses,draws);
    HPVR_LOGI("[hpvr.quest.creatures.scene] status=TELEPORTED actor=%d pos=%.2f,%.2f,%.2f",track.actor_reference,mark[0],mark[1],mark[2]);
    return true;
}
// RestoreCreatures puts every creature at its placement. A retail save holds the doxie where the scene left it, not in the
// cell, so a scene that has already run (and is not about to be replayed) puts it at its last Teleport mark again.
inline void PlaceCreaturesAfterScenes(CreatureRuntime& c,const std::map<std::int32_t,IntroCutscene>& scenes,
    const std::vector<std::int32_t>& activated,std::int32_t resume_scene){
    for(const auto& [reference,scene]:scenes){
        if(reference==resume_scene||!std::ranges::binary_search(activated,reference))continue;
        for(const auto& track:scene.tracks){
            if(!CastRunsItself(c,track))continue;
            const CutsceneLocation* last=nullptr;
            for(const auto& line:track.commands){
                const auto space=line.find(' ');const auto op=AsciiFold(line.substr(0,space));
                if(space==std::string::npos||(op!="teleport"&&op!="goto"))continue;
                const auto alias=AsciiFold(line.substr(space+1));
                for(const auto& mark:scene.locations)if(AsciiFold(mark.alias)==alias){last=&mark;break;}
            }
            if(last&&c.director.doxies().Place(track.actor_reference,c.frame.ToUnreal(last->position)))
                HPVR_LOGI("[hpvr.quest.creatures.scene] status=RESTORED_AT_MARK actor=%d mark=%s",track.actor_reference,last->alias.c_str());
        }
    }
}
}  // namespace creature_cast
