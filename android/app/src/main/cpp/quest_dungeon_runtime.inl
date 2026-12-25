// QuestScene side of the Lev3_Dungeon layer (quest_dungeon_scene.inl,
// hpvr/quest_dungeon.h): runs once per challenge tick before the event graph.
// Applies house-point deductions, ingredient pickups and their travel flags,
// Baron/pain-zone damage and the ZonePain pit death, the grid reset, the bridge landing and the exit
// ChangeLevel. Returns false when the damage killed Harry (death started).
bool QuestScene::AdvanceChallengeDungeon(float step,const std::array<float,3>& body){
    auto& s=*state_;auto& c=s.challenge;auto& p=s.frontend.progress;
    if(!s.dungeon.active)return true;
    const bool cutscene=IsCutscenePlaying();
    // The persistent copy of bHasMoly/Bark/Dittany/Mucus is the travel inventory.
    s.dungeon.runtime.SetTravel(dungeon::TravelFlagsFromItems(p.item_flags));
    const auto frame=AdvanceDungeonScene(s.dungeon,c,p,s.doors,s.charms,s.character_draws,body,step,cutscene,cutscene?c.active_scene:0,
        cutscene?0:s.bump_actor);  // the bump speaker holds (baseChar Emoting)
    p.item_flags=dungeon::MergeTravelFlags(p.item_flags,s.dungeon.runtime.travel());
    if(frame.house_delta){
        const auto applied=campaign::ApplyHousePointDelta(p.house_points,frame.house_delta,static_cast<std::uint32_t>(p.generation));
        c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.dungeon] house_points=%d applied=%d gryffindor=%u",frame.house_delta,applied,p.house_points[campaign::kGryffindor]);
    }
    for(const auto& got:frame.collected){
        if(const auto sound=GameplayDialogueIndex(s.frontend.assets,std::string(dungeon::kIngredientPickupSound)))(void)s.audio.PlayWorldEffect(*sound,.85F);
        c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.dungeon] collected=%s event=%s",std::string(dungeon::TravelFlagName(got.kind)).c_str(),got.event.c_str());
    }
    if(frame.grid_reset)c.collision_dirty=true;
    if(frame.relocation)s.dungeon_relocation=frame.relocation;
    // The bridge landing is applied once the cutscene has handed control back,
    // so the release placement (Harry's track) cannot overwrite it.
    if(s.dungeon_relocation&&!cutscene){
        s.last_player=AddVector(*s.dungeon_relocation,{0,kPlayerEyeHeightMeters,0});
        s.placement=p;s.placement.player=s.last_player;s.placement.yaw=s.last_yaw;s.restore_pending=true;
        s.dungeon_relocation.reset();c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.dungeon] relocation=%.2f,%.2f,%.2f",s.last_player[0],s.last_player[1],s.last_player[2]);
    }
    // CutScene5 ChangeLevel Lev3_DungeonB: the interpreter's ChangeLevel normally
    // set this already; the shared exit then calls RequestLevelTravel.
    if(frame.travel&&!c.complete){c.complete=true;c.next_level=*frame.travel;}
    // ZoneInfo1 is an untyped pain zone ('ZonePain'): an instant pit death in retail.
    const auto hurt=ApplyDungeonDamage(frame,c,p,cutscene);
    if(hurt==DungeonHurt::pit_death){HPVR_LOGI("[hpvr.quest.dungeon] pit_death health=%u",p.health);BeginChallengeDeath("DUNGEON_PIT");return false;}
    if(hurt!=DungeonHurt::none){
        s.health_flash_time=1;
        HPVR_LOGI("[hpvr.quest.dungeon] damage=%u zone=%u health=%u",frame.damage,frame.zone_damage,p.health);
        if(hurt==DungeonHurt::dead){BeginChallengeDeath("DUNGEON_HAZARD");return false;}
    }
    return true;
}
