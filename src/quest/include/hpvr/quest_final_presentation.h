#pragma once

// Lev5_Final presentation data. Every sound, speech line and emote the Lev5_Final controllers raise
// from code (FinaleFrame sounds/speech/emotes, burst sounds, the column-wobble
// narrator line). Retail loads these through the class defaults and
// FindDialog, so no cutscene Say line collects them for the gameplay cache.
// Names are "group.name" (HPSounds.<group>) or bare dialog/emote ids.
#include "hpvr/quest_final_boss.h"
#include "hpvr/quest_final_potion.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

namespace hpvr::quest::finale {

inline constexpr std::string_view kWobbleNarration="harry_159";   // Harry.VoldColumnGotWobbled
inline constexpr std::string_view kMirrorRotateSound="Hub5_sfx.mirror_rotate";

// The bare object name of a "group.name" identity (the gameplay cache key).
inline std::string FinaleSoundObject(std::string_view id){
    const auto dot=id.find_last_of('.');return std::string(dot==std::string_view::npos?id:id.substr(dot+1));
}

inline std::vector<std::string> FinaleGameplaySounds(){
    std::vector<std::string> out;
    const auto add=[&](std::string_view s){
        if(s.empty())return;
        for(const auto& o:out)if(o.size()==s.size()&&std::equal(o.begin(),o.end(),s.begin(),[](char a,char b){
            return (a>='A'&&a<='Z'?a-'A'+'a':a)==(b>='A'&&b<='Z'?b-'A'+'a':b);}))return;
        out.emplace_back(s);
    };
    // PotionPuzzleControler: flash, round start, 4 swap variants per tempo, correct pick.
    add("magic_sfx.spawn_flash");add("Hub5_sfx.potion_start1");add("magic_sfx.spell_trace_correct");
    for(int level:{1,2,3})for(int n=1;n<=4;++n)add(std::string("Hub5_sfx.")+ShuffleSoundStem(level)+std::to_string(n));
    // Column / Hub5Gargoyle / Mirror.
    for(int n=1;n<=6;++n)add("Hub5_sfx.Vold_Pillar_Thump_0"+std::to_string(n));
    add("Hub5_sfx.voldemorts_pillars_explode");add("critters_sfx.norbert_puff");
    add("hub5_sfx.norbert_egg_hatching");add("hub5_sfx.rock_breaking");add("hub5_sfx.troll_smasher");
    add(kMirrorRotateSound);
    // BossQuirrel attack, taunt and death scripts.
    add("hub3_sfx.wind_violent_burst1");add("hub2_sfx.fireplace_flare");add("hub5_sfx.voldemart_fire2");
    for(const auto* s:kCastSpeech)add(s);
    for(const auto* s:kCastEmotes)add(s);
    for(const auto* s:kHurtHarryEmotes)add(s);
    for(const auto* s:kGetsHurtSfx)add(s);
    for(const auto* s:kGetsHurtSpeech)add(s);
    add(kFirstTalk);add(kDieSpeech);
    add(kWobbleNarration);
    return out;
}

// Owned packages to try, in order: HPSounds.u holds every group, then the
// group's own Sounds/<group>.uax; dialog and emote ids live in AllDialog/AllEmote.
inline std::vector<std::string> FinaleSoundPackages(std::string_view id){
    const auto dot=id.find_last_of('.');
    if(dot!=std::string_view::npos)return {"system/HPSounds.u","Sounds/"+std::string(id.substr(0,dot))+".uax"};
    return {"Sounds/AllDialog.uax","Sounds/AllEmote.uax","system/HPSounds.u"};
}

} // namespace hpvr::quest::finale
