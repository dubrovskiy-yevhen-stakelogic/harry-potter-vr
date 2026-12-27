// SpellLearnTrigger.TeacherDrawsSpell: a spellIncendio lesson
// plays the teacher's 'Incendio' anim (H2Sprout on Lev2_Inc_A) facing Harry;
// other spells keep their teacher pose. finished=true returns to breathe.
template<class SceneState>
void PoseLessonTeacher(SceneState& s,const charms::LessonMetadata& lesson,bool finished){
    if(!UsesChapterOneRules(s.map_id))return;  // rows 6+ run npcs::TeacherPose (PoseRetailTeacher)
    // TeacherDrawsSpell clip by spell class: Lev3_Intro's Quirrell plays 'Lumos'; the shipped
    // Lev_Tut3 teacher keeps its pose.
    // Lev3_Intro (row 14) is a row 6+ lesson, so its Quirrell runs on TeacherPose, whose
    // npcs::TeacherSpellClip maps spellLumas to the same 'lumos' clip.
    const auto clip=charms::TeacherDemonstrationClip(lesson.spell_class);
    if(clip.empty())return;
    for(auto& a:s.character_draws)if(a.actor_reference==lesson.teacher_reference){
        if(finished){if(a.active_clip==clip){a.active_clip=a.clips.contains("breathe")?"breathe":a.active_clip;a.animation_loop=true;a.animation_time=0;}break;}
        if(!a.clips.contains(clip))break;
        const auto to=SubtractVector(s.last_player,AddVector(a.base_origin,a.cutscene_offset));
        if(std::hypot(to[0],to[2])>.01F)a.desired_yaw=std::atan2(to[0],to[2]);
        a.active_clip=clip;a.animation_time=0;a.animation_loop=false;
        HPVR_LOGI("[hpvr.quest.charms.lesson] teacher=%d anim=%s",a.actor_reference,clip.c_str());
        break;
    }
}
// SpellLearnTrigger teacher on rows 6+ (Sprout on Lev2_Inc_A, Quirrell on Lev3_Intro):
// Template = TeacherSpeaks + TeacherDrawsSpell until the line ends, Draw = talk_pos/talk_neg
// for 3 s, then breathe; a lesson that goes on demonstrates again (GotoState('Template')).
enum class TeacherEvent:std::uint8_t{demonstrate,judge_pass,judge_fail,judge_pass_last};
template<class SceneState>
void PoseRetailTeacher(SceneState& s,const charms::LessonMetadata& lesson,TeacherEvent event){
    if((UsesChapterOneRules(s.map_id)&&s.map_id!=kCharmsTrainingMapId)||!lesson.teacher_reference)return;
    auto& pose=s.npcs.teachers[lesson.teacher_reference];
    pose.spell_clip=std::string(npcs::TeacherSpellClip(AsciiFold(lesson.spell_class)));
    const bool has_clip=TeacherHasClip(s,lesson.teacher_reference,pose.spell_clip);
    const auto command=event==TeacherEvent::demonstrate?npcs::TeacherDemonstrate(pose,has_clip):
        npcs::TeacherJudge(pose,event!=TeacherEvent::judge_fail,event!=TeacherEvent::judge_pass_last);
    ApplyTeacherCommand(s,lesson.teacher_reference,command,event==TeacherEvent::demonstrate);
}
template<class SceneState>
void AdvanceRetailTeachers(SceneState& s,float step,bool speech_busy){
    for(auto& [teacher,pose]:s.npcs.teachers){
        const auto command=npcs::AdvanceTeacher(pose,step,speech_busy,TeacherHasClip(s,teacher,pose.spell_clip));
        ApplyTeacherCommand(s,teacher,command,command.clip==pose.spell_clip);
    }
}
void QuestScene::StartCharmsLesson(std::int32_t reference){
    auto& s=*state_;auto& c=s.charms;
    if(!HasWalkingSpellLesson(s.map_id))return;
    for(unsigned i=0;i<c.lessons.size();++i)if(c.lessons[i].actor_reference==reference){
        if(ChallengeActivated(s.frontend.progress,reference)){(void)s.challenge.graph.Signal(reference);return;}
        if(c.active_lesson>=0)return;
        c.active_lesson=static_cast<int>(i);c.lesson.Begin();c.finish_pending=false;c.lesson_wait=.25F;
        c.lesson_attempt=0;c.lesson_speech.Reset({charms::LessonLine(c.lessons[i],"LessonIntro")});
        c.held_block=0;s.wand_lock_valid=false;s.projectile={};s.basic_cast={};
        HPVR_LOGI("[hpvr.quest.charms.lesson] status=START spell=%s",c.lessons[i].spell_class.c_str());
        PoseLessonTeacher(s,c.lessons[i],false);
        PoseRetailTeacher(s,c.lessons[i],TeacherEvent::demonstrate);
    }
}
void QuestScene::SubmitCharmsLesson(float score){
    auto& s=*state_;auto& c=s.charms;
    if(c.active_lesson<0||c.lesson_wait>0||s.audio.DialogueBusy()||c.finish_pending)return;
    const auto& metadata=c.lessons[static_cast<unsigned>(c.active_lesson)];
    const auto previous=c.lesson.round;
    if(s.frontend.vr.relaxed_lesson&&score>0&&previous<metadata.pass_marks.size())
        score=std::max(score,metadata.pass_marks[previous]);
    auto result=c.lesson.Submit(metadata,score);
    if(result==charms::AttemptResult::ignored)return;
    if(c.lesson.round>previous){
        const auto slot=1U+static_cast<unsigned>(c.active_lesson);
        auto& p=s.frontend.progress;
        p.lesson_best[slot]=std::max(p.lesson_best[slot],static_cast<unsigned>(std::clamp(score*100.0F,0.0F,100.0F)));
        campaign::RaiseLessonPoints(p.lesson_points,p.house_points,slot,c.lesson.points,
            static_cast<std::uint32_t>(p.generation));
    }
    c.finish_pending=result==charms::AttemptResult::complete;
    PoseLessonTeacher(s,metadata,c.finish_pending);  // next round's demonstration
    PoseRetailTeacher(s,metadata,c.finish_pending?TeacherEvent::judge_pass_last:
        c.lesson.round>previous?TeacherEvent::judge_pass:TeacherEvent::judge_fail);
    c.lesson_speech.Reset(charms::LessonFeedback(metadata,previous,c.lesson.round,c.finish_pending,score,c.lesson_attempt++));
    c.lesson_wait=.25F;
    HPVR_LOGI("[hpvr.quest.charms.lesson] round=%u points=%u score=%.3f finish=%d",c.lesson.round,c.lesson.points,score,c.finish_pending);
}
GestureSpell QuestScene::ActiveGestureSpell() const{
    const auto& s=*state_;
    // A locked/aimed eVulnerableToSpell=4 spellTrigger asks for Lumos on any map
    // with Lumos reveals. Retail ChooseSpell has no spellList check; level select seeds it.
    if(s.lumos.active&&s.charms.active_lesson<0){
        const auto lumos_ref=s.wand_lock_valid?s.wand_lock_actor:s.aim_actor;
        for(const auto& zone:s.challenge.spatial)
            if(zone.reference==lumos_ref&&lumos::IsLumosSpellName(zone.spell_name))return GestureSpell::Lumos;
    }
    if(!HasCharmsSpellProfiles(s.map_id))return GestureSpell::Flipendo;
    if(s.troll.chase&&s.troll.chapter.force_fast_flipendo())return GestureSpell::Flipendo;  // ForceSpellType=13
    if(s.charms.active_lesson>=0){
        const auto spell=s.charms.lessons[static_cast<unsigned>(s.charms.active_lesson)].spell;
        return spell==charms::Spell::lumos?GestureSpell::Lumos:
            spell==charms::Spell::incendio?GestureSpell::Incendio:spell==charms::Spell::alohomora?GestureSpell::Alohomora:GestureSpell::Wingardium;
    }
    const auto ref=s.wand_lock_valid?s.wand_lock_actor:s.aim_actor;
    if(IncendioCastable(s.map_id,s.frontend.progress.lesson_best)){
        for(const auto& zone:s.challenge.spatial)if(zone.reference==ref&&zone.spell_name=="spellincendio")return GestureSpell::Incendio;
        for(const auto& actor:s.character_draws)if(actor.actor_reference==ref){
            const auto cls=AsciiFold(actor.class_name);
            if(IsIncendioCharacterTarget(cls,ActorVulnerability(cls,actor.vulnerability)))return GestureSpell::Incendio;}
    }
    if(s.charms.blocks.contains(ref))return GestureSpell::Wingardium;
    for(const auto& prop:s.challenge.props)if(prop.reference==ref&&chest::IsChest(prop.name))return GestureSpell::Alohomora;
    for(const auto& zone:s.challenge.spatial)if(zone.reference==ref&&zone.spell_name=="spellaloho")return GestureSpell::Alohomora;
    return GestureSpell::Flipendo;
}
void QuestScene::UpdateCharmsWand(const std::array<float,3>& tip,const std::array<float,3>& direction,bool tracked,bool held){
    auto& s=*state_;auto& c=s.charms;c.wand_tip=tip;c.wand_direction=direction;
    if(!c.held_block)return;
    if(!tracked||IsCutscenePlaying()||IsFrontEndVisible())c.held_block=0;
    else if(held)c.hold_release_armed=true;
    else if(c.hold_release_armed)c.held_block=0;
}
void QuestScene::AdvanceCharms(float seconds){
    auto& s=*state_;auto& c=s.charms;const float step=std::clamp(seconds,0.0F,.05F);
    AdvanceChallenge(step);
    if(s.death_time>=0||s.frontend.PausesWorld())return;
    if(c.active_lesson>=0&&!IsCutscenePlaying()){
        const auto speech=c.lesson_speech.Advance(step,false,s.audio.DialogueBusy());
        if(speech.stop)s.audio.StopDialogue();
        if(speech.timed_out)HPVR_LOGI("[hpvr.quest.charms.lesson] speech=WAIT_TIMEOUT");
        if(!speech.line.empty())if(const auto audio=GameplayDialogueIndex(s.frontend.assets,speech.line))
            if(s.audio.PlayDialogue(*audio))c.lesson_speech.Started(s.audio.DialogueDurationSeconds(*audio));
        c.lesson_wait=c.lesson_speech.Pending()?.01F:0;
        if(c.finish_pending&&c.lesson_wait==0&&!s.audio.DialogueBusy()){
            const auto ref=c.lessons[static_cast<unsigned>(c.active_lesson)].actor_reference;
            RememberChallengeEvent(s.frontend.progress,ref);c.active_lesson=-1;c.finish_pending=false;
            (void)s.challenge.graph.Signal(ref);s.wand_lock_valid=false;s.wand_cast_consumed=true;
            HPVR_LOGI("[hpvr.quest.charms.lesson] status=LEARNED ref=%d",ref);
        }
    }
    if(!s.npcs.teachers.empty())AdvanceRetailTeachers(s,step,s.audio.DialogueBusy()||c.lesson_speech.Pending());
    const auto body=s.player_capsule_valid?s.player_capsule:s.last_player;
    UpdateReflectedPlayerAnimation(c,s.character_draws,body,step,IsCutscenePlaying());
    if(IsCutscenePlaying())return;
    // Lev3_Dungeon's students patrol and speak through the challenge bump
    // loop (AdvanceChallenge); this seated-classroom loop would pin them to breathe.
    if(!HasDungeonRuntime(s.map_id)){
    s.bump_cooldown=std::max(0.0F,s.bump_cooldown-step);
    if(s.bump_actor&&!s.audio.DialogueBusy()){
        for(auto& actor:s.character_draws)if(actor.actor_reference==s.bump_actor){
            actor.active_clip="breathe";actor.desired_yaw=s.bump_restore_yaw;actor.animation_time=0;
        }
        s.bump_actor=0;
    }
    for(auto& actor:s.character_draws){
        const auto cls=AsciiFold(actor.class_name);
        if(!actor.enabled||(!cls.starts_with("harrypotter.gen_fem_")&&!cls.starts_with("harrypotter.gen_male_")))continue;
        CharmsStudentIdle(actor,s.bump_actor,s.lumos_patrol);  // patrol walkers own their clip
        const auto profile=std::ranges::find_if(s.frontend.assets.bump_speech,[&](const auto& p){return p.actor_reference==actor.actor_reference;});
        if(profile==s.frontend.assets.bump_speech.end()||profile->lines.empty())continue;
        auto& contact=s.bump_states[actor.actor_reference];
        auto position=AddVector(actor.base_origin,actor.cutscene_offset);position[1]+=1.2F;
        const auto delta=SubtractVector(position,s.last_player);const float distance=std::sqrt(DotVector(delta,delta));
        if(distance>2.3F)contact.near=false;
        if(c.active_lesson>=0||c.lesson_speech.Pending()||s.audio.DialogueBusy()||s.bump_cooldown>0||
            contact.near||distance>1.9F||distance<.01F)continue;
        if(BasicRayDistance(s.collision_triangles,s.last_player,ScaleVector(delta,1/distance))<distance-.1F)continue;
        const auto index=GameplayDialogueIndex(s.frontend.assets,profile->lines[contact.next%profile->lines.size()]);
        if(!index||!s.audio.PlayDialogue(*index))continue;
        contact.near=true;++contact.next;s.bump_cooldown=.25F;
        s.bump_actor=actor.actor_reference;s.bump_restore_yaw=actor.desired_yaw;
        actor.desired_yaw=std::atan2(-delta[0],-delta[2]);
        actor.active_clip=actor.clips.contains("talk2")?"talk2":actor.clips.contains("talk1")?"talk1":"breathe";
        actor.animation_time=0;actor.animation_loop=true;
        HPVR_LOGI("[hpvr.quest.charms.student] status=SPEAK actor=%d clip=%zu",actor.actor_reference,*index);
    }
    }
    bool moved=false;
    for(auto& [ref,block]:c.blocks){
        const auto old=block.offset;
        const auto bounds=CharmsBlockBounds(block);
        const auto desired=AddVector(AddVector(c.wand_tip,ScaleVector(c.wand_direction,c.hold_distance)),c.hold_offset);
        const float falling=-block.motion.falling.vertical_velocity;
        const auto physics=charms_block::Advance(block.motion,bounds,RotateYaw(desired,-block.collision_yaw),c.held_block==ref&&!block.plate,
            step,block.maximum_hold_seconds,s.collision_triangles,s.challenge.collision_base,
            block.collision_first,block.collision_count,block.collision_yaw);
        block.offset=AddVector(block.offset,RotateYaw(physics.offset,block.collision_yaw));
        if(physics.released&&c.held_block==ref)c.held_block=0;
        if(physics.landed&&falling>.5F)PlayBlockLanding(ref,AddVector(ScaleVector(AddVector(block.minimum,block.maximum),.5F),block.offset));
        if(!block.plate){
            const auto current=grid_motion::Translate({block.minimum,block.maximum},block.offset);
            for(const auto& plate:s.challenge.spatial){
                if(plate.proximity_class!="wingardiumblock")continue;
                const auto* node=s.challenge.graph.Find(plate.reference);
                if(!node||!node->active||node->consumed||ChallengeActivated(s.frontend.progress,plate.reference)||
                   !charms_block::TouchesPlate(current,plate.position,plate.radius,plate.height))continue;
                std::array<float,3> alignment{};
                if(!charms_block::SettleOnPlate(s.collision_triangles,CharmsBlockBounds(block),RotateYaw(plate.position,-block.collision_yaw),
                    block.collision_first,block.collision_count,&alignment,block.collision_yaw))continue;
                block.offset=AddVector(block.offset,RotateYaw(alignment,block.collision_yaw));block.plate=plate.reference;
                block.motion={};if(c.held_block==ref)c.held_block=0;
                RememberChallengeEvent(s.frontend.progress,plate.reference);
                (void)s.challenge.graph.Touch(plate.reference);break;
            }
            if(!block.plate&&charms_block::NeedsReset(block.offset,kMetersPerUnrealUnit)){
                block.offset={};block.motion={};if(c.held_block==ref)c.held_block=0;
            }
        }
        const auto translation=SubtractVector(block.offset,old);
        if(block.offset!=old){
            // Later blocks in this frame see the current shape, not last frame's
            // pose. The range remains available for exact self-exclusion.
            s.collision_grid.DropTail();
            for(std::size_t index=block.collision_first;index<s.collision_triangles.size()&&
                index-block.collision_first<block.collision_count;++index){
                auto& triangle=s.collision_triangles[index];
                for(auto& point:triangle.vertices)point=AddVector(point,translation);
                triangle.minimum=AddVector(triangle.minimum,translation);
                triangle.maximum=AddVector(triangle.maximum,translation);
            }
            moved=true;
        }
    }
    if(moved)s.challenge.collision_dirty=true;
    if(s.map_id==kCharmsTrainingMapId&&s.challenge.complete&&!s.intro_cutscene.playing){
        auto& progress=s.frontend.progress;
        if((progress.completed_maps&(1U<<kCharmsTrainingMapId))==0){
            if(!ChallengeActivated(progress,ExitStarsTrigger(kCharmsTrainingMapId)))campaign::AddHousePoints(progress.house_points,progress.challenge_stars>=6?20U:progress.challenge_stars>=3?10U:5U,
                static_cast<std::uint32_t>(progress.generation));
            progress.completed_maps|=1U<<kCharmsTrainingMapId;
        }
        SaveCheckpoint(true);RequestLevelTravel({});
    }
}
