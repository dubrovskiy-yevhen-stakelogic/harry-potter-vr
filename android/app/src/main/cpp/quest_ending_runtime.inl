// Snapes_Office runtime (State-level glue for quest_ending_scene.inl).
// Included after QuestScene::State; templated on the state so the host tests
// can drive it with the real scene TU.

inline constexpr float kEndingFallbackCreditsSeconds=10.0F;  // "THE END" panel when hpcredits.int is missing

// HPVR's "campaign complete" marker. Retail EndGame turns saves off
// (SetSelectedSlot(-1)), so the slot keeps the Snapes_Office arrival autosave
// and Continue replays the ending; only completed_maps bit 29 is added to it.
template<class SceneState>
void MarkEndingCampaignComplete(SceneState& s){
    auto& e=s.ending;auto& front=s.frontend;
    if(e.campaign_marked)return;
    e.campaign_marked=true;
    const auto bit=1U<<s.map_id;front.progress.completed_maps|=bit;
    ProgressSave stored;
    const bool marked=ReadProgress(front.saves,front.slot,&stored)&&stored.map_id==s.map_id&&
        ((stored.completed_maps|=bit),WriteProgress(front.saves,front.slot,&stored));
    HPVR_LOGI("[hpvr.quest.ending] campaign_complete=%s slot=%u completed_maps=0x%x",marked?"SAVED":"MEMORY_ONLY",front.slot+1,front.progress.completed_maps);
}
template<class SceneState>
void ApplyEndingCommands(SceneState& s,const std::vector<flow::FlowCommand>& commands){
    auto& e=s.ending;auto& front=s.frontend;
    for(const auto& command:commands)switch(command.action){
    case flow::FlowAction::complete_relay:
        // Book 16 drops TriggerToSendWhenDone (FEBook.DoStoryBookInterlude): no ChangeLevel.
        (void)s.challenge.graph.CompleteStoryBook(command.relay);break;
    case flow::FlowAction::begin_end_game:
        MarkEndingCampaignComplete(s);
        front.ShowEndGameFolio(e.flow.end_game().secret_card_selected());s.front_anchor_valid=false;
        HPVR_LOGI("[hpvr.quest.ending] end_game=FOLIO secret_card=%d beans_spawned=%u",e.flow.end_game().secret_card_selected()?1:0,e.barrage.spawned());
        break;
    case flow::FlowAction::show_credits:
        front.ShowCredits();s.front_anchor_valid=false;
        HPVR_LOGI("[hpvr.quest.ending] end_game=CREDITS lines=%zu",front.assets.credits.size());
        break;
    case flow::FlowAction::return_to_main_menu:
        front.FinishEndGame();s.front_anchor_valid=false;s.audio.StopDialogue();s.audio.SelectMusic(0);
        HPVR_LOGI("[hpvr.quest.ending] end_game=MAIN_MENU");
        break;
    default:break;
    }
}
// MapEventKind::story_book on the ending row (book 16 = FEBook.EndGame).
template<class SceneState>
void EndingStoryBook(SceneState& s,std::int32_t relay,const std::string& book){
    unsigned index=0;for(const char c:book){if(c<'0'||c>'9'){index=0;break;}index=index*10+static_cast<unsigned>(c-'0');}
    HPVR_LOGI("[hpvr.quest.ending] story_book=%u relay=%d",index,relay);
    ApplyEndingCommands(s,s.ending.flow.OnStoryBook(relay,index,{},{},s.frontend.progress));
}
// Every frame, also while the end-game panels pause the world.
template<class SceneState>
void TickEndingFlow(SceneState& s,float seconds){
    auto& e=s.ending;
    if(!e.active||e.flow.mode()!=flow::FrontendFlow::Mode::end_game)return;
    const auto& credits=s.frontend.assets.credits;
    const float pass=credits.empty()?kEndingFallbackCreditsSeconds:flow::CreditsPassSeconds(credits);
    const auto commands=e.flow.Tick(seconds,flow::InventoryOf(s.frontend.progress,0),pass);
    if(e.flow.mode()==flow::FrontendFlow::Mode::end_game)s.frontend.credits_time=e.flow.end_game().credits_time();
    ApplyEndingCommands(s,commands);
}
// FrontAction::EndGameNext (trigger or B on the folio / credits).
template<class SceneState>
void EndingInput(SceneState& s){
    if(s.ending.active)ApplyEndingCommands(s,s.ending.flow.Input(true,false,flow::InventoryOf(s.frontend.progress,0)));
}
// World step (challenge tick): beans fly and bounce.
template<class SceneState>
void AdvanceEndingWorld(SceneState& s,float step){
    auto& e=s.ending;if(!e.active)return;
    std::vector<ending::BeanBounce> bounces;
    e.barrage.Advance(step,&bounces);
    if(e.bounce_sound&&!s.restoring)for(const auto& b:bounces){
        const auto at=EndingToScene(e,b.position);
        (void)s.audio.PlayWorldEffectAt(*e.bounce_sound,.35F,at,12.0F,effect_mix::Priority::ambient);
    }
}
