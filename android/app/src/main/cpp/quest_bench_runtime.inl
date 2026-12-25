// Desk bench hooks. Developer builds only: quest_scene.cpp includes this under HPVR_DEVELOPER_MAPS.
//   [hpvr.bench.event] every authored event-graph step: which trigger was touched / hit by a spell / triggered
//                      by tag, whether it fired or why not, and the effect that came out of it.
//   [hpvr.bench.hit]   where each spell projectile ended and on which actor.
//   [hpvr.bench.cast]  result of the input-script command `cast`.
namespace {
std::string BenchActorLabel(const std::int32_t reference,const MapEventGraph& graph,
    const std::vector<CharacterDraw>& characters,const std::vector<ChallengeProp>& props){
    if(reference==0)return "none";
    if(const auto* node=graph.Find(reference))return node->class_name+"/"+node->object_name;
    for(const auto& actor:characters)if(actor.actor_reference==reference)return AsciiFold(actor.class_name)+"/"+actor.object_name;
    for(const auto& prop:props)if(prop.reference==reference)return prop.name+"/ref";
    return "unknown";
}
const char* BenchSpellName(const GestureSpell spell){
    switch(spell){
    case GestureSpell::Flipendo:return "flipendo";
    case GestureSpell::Alohomora:return "alohomora";
    case GestureSpell::Wingardium:return "wingardium";
    case GestureSpell::Incendio:return "incendio";
    case GestureSpell::Lumos:return "lumos";
    }
    return "unknown";
}
void LogBenchGraphStep(const MapEventTraceStep& step){
    if(!step.node){
        HPVR_LOGI("[hpvr.bench.event] op=%s result=%s tag=%s",step.op,step.result,step.tag.c_str());return;
    }
    const auto& n=*step.node;
    HPVR_LOGI("[hpvr.bench.event] op=%s result=%s ref=%d class=%s name=%s tag=%s event=%s",step.op,step.result,
        n.actor_reference,n.class_name.c_str(),n.object_name.c_str(),n.tag.c_str(),n.event.c_str());
}
struct BenchTraceInstaller{BenchTraceInstaller(){map_event_trace_sink=&LogBenchGraphStep;}} bench_trace_installer;
}  // namespace

void QuestScene::BenchLogImpact(std::int32_t target,const char* status) const{
    const auto& s=*state_;const auto& p=s.projectile.impact_position;
    HPVR_LOGI("[hpvr.bench.hit] status=%s target=%d actor=%s spell=%s at=%.2f,%.2f,%.2f",status,target,
        BenchActorLabel(target,s.challenge.graph,s.character_draws,s.challenge.props).c_str(),
        BenchSpellName(s.projectile.spell),p[0],p[1],p[2]);
}

// `skip`: the menu's own SKIP SCENE on the cutscene that plays now.
void QuestScene::BenchSkip(){
    const bool playing=IsCutscenePlaying();
    if(playing)SkipOpening();
    HPVR_LOGI("[hpvr.bench.skip] status=%s",playing?"SKIPPED":"NO_CUTSCENE");
}

// `event <name>`: starts the cutscene actor with that object name, or sends the Tag to the event
// graph, so a scene behind a chase, a fight or a puzzle can be captured without playing up to it.
void QuestScene::BenchEvent(const std::string& name){
    auto& c=state_->challenge;const auto folded=AsciiFold(name);
    if(folded.starts_with('@')){  // "@800": that actor's event counts as done and the game is saved, to test a restore from there
        const int ref=std::atoi(folded.c_str()+1);RememberChallengeEvent(state_->frontend.progress,ref);c.authored_checkpoint_pending=true;
        HPVR_LOGI("[hpvr.bench.command] event=%s status=REMEMBERED",folded.c_str());return;}
    if(IsFlyKeysMap(state_->map_id)&&folded=="win"){  // the referee owns the Win scene there: same steps as its PlayWinScene
        state_->broom.active=false;broom::ResetFlight(state_->broom.motion);state_->flykeys.win_started=true;
        StartBroomScene("win",4);HPVR_LOGI("[hpvr.bench.command] event=win status=REFEREE");return;}
    for(const auto& [ref,scene]:c.scenes)if(scene.object_name==folded){
        c.pending_scenes.push_back(ref);HPVR_LOGI("[hpvr.bench.command] event=%s status=SCENE_QUEUED ref=%d",folded.c_str(),ref);return;}
    HPVR_LOGI("[hpvr.bench.command] event=%s status=%s",folded.c_str(),c.graph.Dispatch(folded)?"SENT":"GRAPH_REFUSED");
}

// `learn <spell>`: the lesson counts as passed, so a script can test what that spell opens without playing it.
void QuestScene::BenchLearn(GestureSpell spell){
    const auto slot=static_cast<unsigned>(spell);  // same order as campaign::kFlipendoLesson..kLumosLesson
    static_assert(static_cast<unsigned>(GestureSpell::Lumos)==campaign::kLumosLesson&&
        static_cast<unsigned>(GestureSpell::Wingardium)==campaign::kWingardiumLesson);
    auto& best=state_->frontend.progress.lesson_best[slot];best=std::max(best,100U);
    HPVR_LOGI("[hpvr.bench.learn] status=DONE spell=%s lesson_best=%u",BenchSpellName(spell),best);
}

// `cast <spell>`: what a recognised gesture (score 1) does with the wand where it points now. Aim, target
// choice, the spell the target asks for, projectile and hit are the shipped code; only the stroke is skipped.
bool QuestScene::BenchCast(GestureSpell spell,const ViewPose& wand,bool tracked){
    auto& s=*state_;Matrix4 model{};
    const auto reject=[&](const char* reason){
        HPVR_LOGI("[hpvr.bench.cast] status=REJECTED spell=%s reason=%s",BenchSpellName(spell),reason);return false;
    };
    if(IsFrontEndVisible())return reject("MENU_OR_PANEL_OPEN");
    if(IsCutscenePlaying())return reject("CUTSCENE_PLAYING");
    if(!tracked||!BuildRigidTransform(wand,&model))return reject("WAND_NOT_TRACKED");
    if(s.death_time>=0)return reject("HARRY_FAINTED");
    if(!CanCast())return reject(s.challenge.complete?"LEVEL_COMPLETE":IsGestureLesson()?"LESSON_TEACHER_BUSY":"CASTING_LOCKED_HERE");
    const std::array<float,3> direction{-model[8],-model[9],-model[10]};
    const auto tip=AddVector({model[12],model[13],model[14]},ScaleVector(direction,.34F));
    static std::uint64_t serial=1000000;  // above every serial the gesture matcher hands out in a bench run
    FlipendoEvent event{};
    event.serial=++serial;event.release_tip=event.locked_origin=tip;event.locked_direction=direction;
    event.score=1.0F;event.threshold=.5F;event.spell=spell;
    if(IsGestureLesson()){
        if(spell!=ActiveGestureSpell()){
            HPVR_LOGI("[hpvr.bench.cast] status=REJECTED spell=%s reason=LESSON_WANTS_%s",BenchSpellName(spell),BenchSpellName(ActiveGestureSpell()));
            return false;
        }
        HPVR_LOGI("[hpvr.bench.cast] status=LESSON_STROKE spell=%s score=1.000",BenchSpellName(spell));
        return DispatchFlipendo(event);
    }
    if(!IsWalkingSpellMap(s.map_id)){  // Lev_Tut1 practice targets
        if(spell!=GestureSpell::Flipendo)return reject("MAP_KNOWS_ONLY_FLIPENDO");
        HPVR_LOGI("[hpvr.bench.cast] status=LAUNCHED spell=flipendo path=PRACTICE_TARGETS");
        return DispatchFlipendo(event);
    }
    // Press the trigger for one update: the shipped aim code (blockers, target boxes) picks the target.
    UpdateBasicCast(wand,true,false,0);
    UpdateBasicCast(wand,true,true,0);
    s.basic_cast.charging=false;s.wand_was_held=false;
    const auto aimed=s.wand_lock_valid?s.wand_lock_actor:s.aim_actor;const auto asked=ActiveGestureSpell();
    const auto label=BenchActorLabel(aimed,s.challenge.graph,s.character_draws,s.challenge.props);
    if(asked!=spell){
        const auto& learned=s.frontend.progress.lesson_best;  // an unlearned spell has no targets
        HPVR_LOGI("[hpvr.bench.cast] status=REJECTED spell=%s reason=%s target=%d actor=%s target_asks=%s aim_hit=%.2f,%.2f,%.2f learned=%u,%u,%u,%u,%u",
            BenchSpellName(spell),aimed?"WRONG_SPELL_FOR_TARGET":"NO_TARGET_UNDER_AIM",aimed,label.c_str(),BenchSpellName(asked),
            s.basic_cast.aim[0],s.basic_cast.aim[1],s.basic_cast.aim[2],learned[0],learned[1],learned[2],learned[3],learned[4]);
        s.wand_lock_valid=false;return false;
    }
    s.projectile={};
    LaunchChallengeSpell(tip,direction,tip,event.serial);
    const char* status=s.charms.held_block?"GRABBED":s.projectile.flying?(s.challenge.impact_actor?"LAUNCHED":"LAUNCHED_NO_TARGET"):"NOT_LAUNCHED";
    HPVR_LOGI("[hpvr.bench.cast] status=%s spell=%s target=%d actor=%s distance=%.2f tip=%.2f,%.2f,%.2f dir=%.3f,%.3f,%.3f",status,
        BenchSpellName(spell),aimed,label.c_str(),s.projectile.terminal_distance_m,tip[0],tip[1],tip[2],direction[0],direction[1],direction[2]);
    return true;
}
