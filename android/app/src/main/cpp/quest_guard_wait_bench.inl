// Desk bench: sneak guard positions for `waitguard` and `guardlog` (xr_vulkan_smoke.cpp). A player watches
// Filch and Mrs Norris on screen and moves when they look away or have passed; the bench reads the same thing here.
// Read only: nothing in the sneak world changes. Developer PCVR bench builds only: quest_scene.cpp includes this under
// HPVR_DEVELOPER_MAPS && HPVR_PCVR.
std::vector<QuestScene::BenchGuardInfo> QuestScene::BenchGuards() const{
    std::vector<BenchGuardInfo> out;const auto& s=*state_;
    // Grounds walkers (Hog2 snails, map 5 Snail Garden; Lev2_Fire2) as guards, named by object name in lower case
    // (snail1): a player sees where the snail is before stepping into its lane. Read only, like the guards.
    if(!s.sneak.loaded){
        for(const auto& w:s.grounds.walkers){
            const auto a=std::ranges::find(s.character_draws,w.actor,&CharacterDraw::actor_reference);
            if(a==s.character_draws.end())continue;
            BenchGuardInfo info;info.name=AsciiFold(a->object_name);info.scene=AddVector(a->base_origin,a->cutscene_offset);
            info.mode=w.phase?"Stunned":w.wait>0?"Pause":w.active?"Patrol":"Idle";info.active=a->enabled;out.push_back(std::move(info));
        }
        // Venomous tentacula (heads lunge on their retail timings; a player waits for the lunge, then passes): Lunge while
        // the attack plays up to its one bite check, Recoil after the bite (the head draws back), Stunned after Incendio, Idle once triggered idle, else Ready.
        for(const auto& p:s.grounds.plants){
            const auto a=std::ranges::find(s.character_draws,p.actor,&CharacterDraw::actor_reference);
            if(a==s.character_draws.end())continue;
            BenchGuardInfo info;info.name=AsciiFold(a->object_name);info.scene=AddVector(a->base_origin,a->cutscene_offset);
            info.mode=p.burnt>0?"Stunned":p.lunging?(p.hit_checked?"Recoil":"Lunge"):p.idle?"Idle":p.head?"Ready":"Static";info.active=a->enabled;out.push_back(std::move(info));
        }
        return out;
    }
    for(const auto& g:s.sneak.session.world().guards()){
        BenchGuardInfo info;info.name=g.name;info.scene=s.sneak.ToScene(g.location);
        info.mode=std::string(hpvr::quest::sneak::ModeName(g.mode));info.active=g.active;out.push_back(std::move(info));
    }
    return out;
}

// Harry's health now (the bench logs every change as [hpvr.bench.hurt]: which hazard took it is read from the place).
unsigned QuestScene::BenchHealthNow() const{return state_->frontend.progress.health;}
// Seconds until a tentacula head's next bite check (the moment AdvanceGrounds tests the mouth), from its own
// clock, timing row and attack clip: a player who watched the head knows its rhythm. Same stepping as AdvanceGrounds (no
// cutscene pauses). <0: no such head. 99: no bite in the next 20 s (stunned for good, idle).
float QuestScene::BenchPlantQuiet(const std::string& name) const{
    const auto& s=*state_;
    for(const auto& p0:s.grounds.plants){
        if(!p0.head)continue;
        const auto a=std::ranges::find(s.character_draws,p0.actor,&CharacterDraw::actor_reference);
        if(a==s.character_draws.end()||AsciiFold(a->object_name)!=name)continue;
        auto p=p0;constexpr float dt=1.F/90;
        for(float t=0;t<20;t+=dt){
            if(p.burnt>0){p.burnt=std::max(0.F,p.burnt-dt);continue;}
            p.clock+=dt;
            if(p.idle&&!p.lunging)continue;
            if(!p.lunging&&p.clock>p.timings[p.timing][0]){p.clock-=p.timings[p.timing][0];p.lunging=true;p.elapsed=0;p.hit_checked=false;}
            if(p.lunging){
                const float speed=p.timings[p.timing][1]>0?p.timings[p.timing][1]:1;
                p.elapsed+=dt;
                if(!p.hit_checked&&p.elapsed*speed>=p.extend)return t;
                if(p.elapsed*speed>=p.attack_time){p.lunging=false;p.elapsed=0;p.timing=(p.timing+1)%6;if(p.timing&&p.timings[p.timing][1]==0)p.timing=0;}
            }
        }
        return 99;
    }
    return -1;
}
