// HandleIncendioSpell: baseChar.TakeSpellEffect routes every spellIncendio
// hit here without testing eVulnerableToSpell; targeting is the gate
// (IncendioCastable plus IsIncendioCharacterTarget). Reactions exist for the
// actors that already have a runtime: grounds tentacula (wilt/stun with
// VT1 -> VT2 forwarding) and spiky bushes (wither, as KillMaimDestroy swaps
// in SpikyBushNoThorns). Other Incendio targets only take the hit.
constexpr const char* kSpikyBushClass="hub2.spikybush";
void WitherSpikyBush(CharacterDraw& actor,bool finished){
    // SpikyBushNoThorns plays wither once; collision goes to zero.
    actor.collision_disabled=true;actor.animation_loop=false;
    if(actor.clips.contains("wither")){
        actor.active_clip="wither";actor.animation_time=finished?actor.clips.at("wither").duration:0;
    }
}
// True when no creature controller owns hub2.spikybush on the row.
constexpr bool SpikyBushIncendioFallback(unsigned map_id){
    return creature_sys::IsUnownedCreatureClass(map_id,kSpikyBushClass);
}
template<class SceneState>
bool HandleIncendioSpell(SceneState& s,std::int32_t reference){
    auto& p=s.frontend.progress;auto& c=s.challenge;
    if(HasSnareRoom(s.map_id)&&HandleSnareIncendio(s,reference))return true;
    const auto play=[&](const std::string& name,float gain){
        if(const auto sound=GameplayDialogueIndex(s.frontend.assets,name))(void)s.audio.PlayWorldEffect(*sound,gain);};
    // Creature maps route Incendio through the creature
    // director before this handler (ApplyCreatureSpell); only grounds remain.
    // Lev2_Fire2 tentacula live in s.grounds (row 11 is not kMapGrounds).
    if(HasGroundsRuntime(s.map_id)||s.fire2.loaded){
        const auto burn=BurnGroundsPlant(s.grounds,s.character_draws,reference);
        if(!burn.plants.empty()){
            for(const auto& event:burn.events)(void)c.graph.Dispatch(event);
            if(!burn.sound.empty())play(burn.sound,.8F);
            if(burn.wilt)play("vt_small_wilt",.8F);  // retail plays it for small and large VTs
            c.checkpoint_pending=true;
            HPVR_LOGI("[hpvr.quest.incendio] target=%d class=tentacula burnt=%zu events=%zu",reference,burn.plants.size(),burn.events.size());
            return true;
        }
    }
    // Fire2Runtime withers its bushes from the actor_spell that follows.
    if(s.fire2.loaded){HPVR_LOGI("[hpvr.quest.incendio] target=%d status=FIRE2_RUNTIME",reference);return false;}
    // The simple bush withering is the fallback for a SpikyBush no controller owns
    // (creature_sys::CreatureOwnerOf); the director (rows 6, 7) and Fire2Runtime (row 11) own theirs.
    if(!SpikyBushIncendioFallback(s.map_id)){HPVR_LOGI("[hpvr.quest.incendio] target=%d status=NO_REACTION",reference);return false;}
    for(auto& actor:s.character_draws)if(actor.actor_reference==reference&&actor.enabled){
        if(AsciiFold(actor.class_name)!=kSpikyBushClass)break;
        if(ChallengeActivated(p,reference))return false;
        RememberChallengeEvent(p,reference);WitherSpikyBush(actor,false);
        play("spiky_bush_wilt",.8F);c.checkpoint_pending=true;
        HPVR_LOGI("[hpvr.quest.incendio] target=%d class=spikybush status=WITHERED",reference);
        return true;
    }
    HPVR_LOGI("[hpvr.quest.incendio] target=%d status=NO_REACTION",reference);
    return false;
}
// A restored checkpoint keeps withered bushes withered.
template<class SceneState>
void RestoreIncendioTargets(SceneState& s){
    if(!HasIncendioSpellProfile(s.map_id)||!SpikyBushIncendioFallback(s.map_id))return;  // owned bushes restore in their controller
    for(auto& actor:s.character_draws){
        if(AsciiFold(actor.class_name)!=kSpikyBushClass)continue;
        if(ChallengeActivated(s.frontend.progress,actor.actor_reference)){WitherSpikyBush(actor,true);continue;}
        if(actor.active_clip!="wither")continue;
        // Rewound past the burn (level restart): the thorns grow back.
        actor.collision_disabled=false;actor.active_clip=actor.clips.contains("idle")?"idle":"breathe";
        actor.animation_time=0;actor.animation_loop=true;
    }
}
