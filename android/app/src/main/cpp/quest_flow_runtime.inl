// Story-book interludes in the running campaign (FEBook.DoStoryBookInterlude):
// Lev5_Final CutScene17 -> TriggerGotoStoryBook (book 6, 13 narrated pages, the card-100
// branch) -> TriggerToSendWhenDone -> TriggerChangeLevel. The page rules live in
// flow::FrontendFlow; this shows them on the theatre panel (FrontScreen::Story, whose
// pages are baked from assets.story). Templated on the state like quest_ending_runtime.inl.
template<class Transform>
inline float GridUnderside(const Transform& transform,const std::vector<CollisionTriangle>& triangles){
    float low=std::numeric_limits<float>::infinity();
    for(const auto& t:triangles)for(const auto& v:t.vertices)low=std::min(low,movers::TransformPoint(transform,v)[1]);
    return low;
}
template<class SceneState>
flow::StoryBookInventory InterludeInventory(const SceneState& s){return {s.frontend.ReportValue(0),s.frontend.ReportValue(1)};}

template<class SceneState>
void ApplyInterludeCommands(SceneState& s,const std::vector<flow::FlowCommand>& commands){
    auto& front=s.frontend;
    for(const auto& command:commands)switch(command.action){
    case flow::FlowAction::start_page_voice:
        (void)s.audio.PlayDialogue(5U+command.page);break;  // assets.story follows the five opening lines
    case flow::FlowAction::page_turned:
        s.audio.StopDialogue();front.ShowInterludePage(command.page);
        HPVR_LOGI("[hpvr.quest.storybook] book=%u page=%u",command.book,command.page+1);break;
    case flow::FlowAction::award_secret_card:
        front.progress.earned_cards|=cards::SlotMask(flow::kSecretCardId);s.challenge.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.storybook] status=SECRET_CARD id=%u",flow::kSecretCardId);break;
    case flow::FlowAction::complete_relay:
        s.audio.StopDialogue();s.audio.SelectMusic(~0U);front.BeginGame();s.front_anchor_valid=false;
        (void)s.challenge.graph.CompleteStoryBook(command.relay);
        HPVR_LOGI("[hpvr.quest.storybook] status=CLOSED relay=%d",command.relay);break;
    case flow::FlowAction::resume_game:
        s.audio.StopDialogue();front.BeginGame();s.front_anchor_valid=false;break;
    default:break;
    }
}
// MapEventKind::story_book on a row that carries its book's pages.
template<class SceneState>
bool BeginStoryInterlude(SceneState& s,std::int32_t relay,const std::string& book_text){
    unsigned book=0;for(const char ch:book_text){if(ch<'0'||ch>'9')return false;book=book*10+static_cast<unsigned>(ch-'0');}
    auto& front=s.frontend;
    if(book!=InterludeStoryBook(s.map_id)||front.assets.story.empty())return false;
    std::vector<std::string> dialogs;std::vector<float> voices;
    for(std::size_t i=0;i<front.assets.story.size();++i){
        dialogs.push_back(front.assets.story[i].dialogue_name);
        voices.push_back(s.audio.DialogueDurationSeconds(5U+i));
    }
    s.story_flow={};
    const auto commands=s.story_flow.OnStoryBook(relay,book,std::move(dialogs),std::move(voices),front.progress);
    if(s.story_flow.mode()!=flow::FrontendFlow::Mode::story_book)return false;
    // FEStoryBookPage: ClientSetMusic(JS_StoryBook_v2_mx, MTRAN_Instant), and None when the book is done.
    s.audio.StopDialogue();s.audio.SelectMusic(1);front.ShowInterludePage(0);s.front_anchor_valid=false;
    HPVR_LOGI("[hpvr.quest.storybook] status=OPEN book=%u pages=%u relay=%d",book,s.story_flow.book().page_count(),relay);
    ApplyInterludeCommands(s,commands);
    return true;
}
// While the panel is up (the world is paused behind it).
template<class SceneState>
void TickStoryInterlude(SceneState& s,float seconds){
    if(s.story_flow.mode()==flow::FrontendFlow::Mode::story_book&&s.frontend.story_interlude&&s.frontend.screen==FrontScreen::Story)
        ApplyInterludeCommands(s,s.story_flow.Tick(seconds,InterludeInventory(s),0));
}
// Trigger: next page after the 2 s minimum. skip: the pause menu's SKIP STORY.
template<class SceneState>
void InterludeInput(SceneState& s,bool skip){
    ApplyInterludeCommands(s,s.story_flow.Input(!skip,skip,InterludeInventory(s)));
}

// Lev_Tut1 CutScene2 (touch, once): the twins plot together while Harry comes down the hall.
template<class SceneState>
void AdvanceTwinsPlot(SceneState& s){
    const auto twin=[](const CharacterDraw& a){return a.actor_reference==1329||a.actor_reference==1326;};
    if(!s.twins_plot_seen){
        const auto d=SubtractVector(s.last_player,s.twins_plot.position);
        if(std::hypot(d[0],d[2])>=s.twins_plot.radius+kPlayerCapsuleRadiusMeters||std::abs(d[1]-kPlayerEyeHeightMeters)>=2)return;
        s.twins_plot_seen=true;
        HPVR_LOGI("[hpvr.quest.flow] status=TWINS_PLOT scene=cutscene2");
        for(auto& a:s.character_draws)if(twin(a)&&a.clips.contains("plot")){a.active_clip="plot";a.animation_time=0;a.animation_loop=false;}
        return;
    }
    for(auto& a:s.character_draws)if(twin(a)&&a.active_clip=="plot")
        if(const auto clip=a.clips.find("plot");clip==a.clips.end()||a.animation_time>=clip->second.duration){
            a.active_clip="breathe";a.animation_time=0;a.animation_loop=true;}
}

// Engine.Trigger.UnTouch -> Mover.UnTrigger on TriggerControl movers (Lev_Tut2 Trigger1 / Mover0).
template<class Doors,class Triggers>
void CloseControlMovers(Doors& doors,const Triggers& triggers,std::int32_t trigger){
    const auto source=std::ranges::find_if(triggers,[&](const auto& t){return t.actor_reference==trigger;});
    if(source==triggers.end()||source->event.empty())return;
    for(auto& door:doors)if(AsciiFold(door.tag)==AsciiFold(source->event)&&AsciiFold(door.initial_state)=="triggercontrol"){
        door.opening=false;door.hold=0;door.motion.seconds=door.close_seconds;
        if(movers::Start(door.motion,false))door.completion_sent=true;
    }
}
