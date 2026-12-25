// Lev3_Intro (campaign id 14) per-frame glue, included
// next to quest_creature_runtime.inl. Everything else on this map runs on the
// generic walking-map runtime; see quest_lev3_intro_scene.inl for the rules.

// Called from AdvanceChallenge on every tick of map 14, cutscenes included, so
// map_seconds is the monotonic map clock the FireplaceFire lockout needs.
void QuestScene::AdvanceLev3Intro(float seconds){
    auto& s=*state_;auto& m=s.lev3_intro;auto& c=s.challenge;auto& p=s.frontend.progress;
    if(!m.active||!std::isfinite(seconds)||seconds<=0)return;
    m.map_seconds+=seconds;
    // Fred0's sale: SaleScene is the card scene's Tag (CutScene3, WizardCardCut).
    // One purchase per save, remembered on the merchant like the map-5 sale.
    // Retail fred.uc sells on Bump only, so the sale is armed like maps 4/5
    // (merchant::UpdateApproach): disarmed while a cutscene or menu controls the
    // world, re-armed once the player is more than 2.3 m away. CutScene7 leaves
    // Harry about 2.25 m from Fred, so no sale without a fresh approach.
    if(!m.merchant||ChallengeActivated(p,m.merchant))return;
    auto& armed=s.bump_states[m.merchant].purchase_armed;
    const bool controlled=IsCutscenePlaying()||s.frontend.PausesWorld();
    for(const auto& actor:s.character_draws){
        if(actor.actor_reference!=m.merchant||!actor.enabled)continue;
        auto position=AddVector(actor.base_origin,actor.cutscene_offset);position[1]+=1.2F;
        const auto delta=SubtractVector(position,s.last_player);
        const float distance=std::sqrt(DotVector(delta,delta));
        // The gate is the portable merchant::DecideBumpSale the
        // map-14 playthrough proof drives (quest_playthrough_proofs.cpp).
        const merchant::BumpFrame frame{controlled,distance,s.frontend.ReportValue(0),false,
            s.charms.active_lesson>=0||s.audio.DialogueBusy()};
        if(merchant::DecideBumpSale(armed,m.price,m.sale_tag,frame,[&]{
               return BasicRayDistance(s.collision_triangles,s.last_player,ScaleVector(delta,1/distance))>=distance-.1F;})!=merchant::BumpSale::sell)return;
        if(c.graph.Dispatch(m.sale_tag)){
            armed=false;
            // Retail fred.bump returns after a sale: no super.bump, so no BumpLines speech on this contact.
            s.bump_states[m.merchant].near=true;
            const unsigned beans_before=s.frontend.ReportValue(0);
            p.spent_beans+=m.price;RememberChallengeEvent(p,m.merchant);c.checkpoint_pending=true;
            HPVR_LOGI("[hpvr.quest.lev3_intro] status=SALE merchant=%d price=%u scene_tag=%s beans_before=%u beans_after=%u",
                      m.merchant,m.price,m.sale_tag.c_str(),beans_before,s.frontend.ReportValue(0));
        }
        return;
    }
    if(controlled)armed=false;
}
