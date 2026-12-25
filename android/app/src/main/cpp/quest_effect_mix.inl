// Scene glue for the pooled effect mixer
// (Q/include/hpvr/quest_effect_mixer.h).
//
// The existing PlayWorldEffect(index, gain) call sites stay unchanged; each
// gameplay clip gets a default priority from its HPSounds object name once the
// clips are loaded. Everything above the HPVR_QUEST_CPU_ONLY fence compiles in
// the host tests.

// Gameplay clip index (the GameplayDialogueIndex space) -> mixer priority, for
// every clip whose name classifies as something other than plain gameplay.
std::vector<std::pair<std::size_t,effect_mix::Priority>> GameplayEffectPriorities(const FrontAssets& assets){
    std::vector<std::pair<std::size_t,effect_mix::Priority>> result;
    std::set<std::size_t> seen;
    for(const auto& clip:assets.gameplay_audio){
        const auto priority=effect_mix::ClassifyEffectName(clip.object_name);
        if(priority==effect_mix::Priority::gameplay)continue;
        if(const auto index=GameplayDialogueIndex(assets,clip.object_name);index&&seen.insert(*index).second)
            result.emplace_back(*index,priority);
    }
    return result;
}

#ifndef HPVR_QUEST_CPU_ONLY
void ConfigureEffectPriorities(const FrontAssets& assets,QuestAudio& audio){
    const auto priorities=GameplayEffectPriorities(assets);
    std::array<std::size_t,5> counts{};
    for(const auto& [index,priority]:priorities){
        audio.SetEffectPriority(index,priority);
        ++counts[static_cast<std::size_t>(priority)];
    }
    HPVR_LOGI("[hpvr.quest.audio.effects] status=READY voices=%zu ambient=%zu mover=%zu creature=%zu interface=%zu",
        effect_mix::kVoiceCount,counts[0],counts[1],counts[2],counts[4]);
}
#endif
