#pragma once
// baseChar Emotes[] resolution.
//
// baseChar.DoEmoteLine resolves the "(Name)" of an EMOTE cutscene command or a
// BumpLines entry against the actor's Emotes[] table by EmoteName, then plays
// that entry's Start, Loop and Stop animations. The name is not a clip:
// Lev2_HogFront_3 McGonagall's "Emote (TalkNEG)<121McGonogal2>" plays
// Emotes[TALKNEG].LoopAnim = talk_neg, and the prefect's "(standard)" bump
// line plays talk1.
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hpvr/hp1_gesture.h"

namespace hpvr::quest::emotes {

struct Emote {
    std::string name,start,loop,stop; // all ASCII-folded; empty = None
};

struct EmoteLine {
    std::string name; // folded "(Name)"; empty when the line has none
    std::string line; // folded "<id>"; empty when the line has none
};

inline std::string Fold(std::string_view text){
    std::string result(text);
    for(auto& c:result)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);
    return result;
}

// "(TalkNEG)<121McGonogal2>", "Emote (TalkNEG)<id>" and "(standard) <id>".
inline EmoteLine ParseEmoteLine(std::string_view text){
    EmoteLine result;
    if(Fold(text.substr(0,std::min<std::size_t>(5,text.size())))=="emote")text.remove_prefix(5);
    const auto left=text.find('('),right=text.find(')');
    if(left!=std::string_view::npos&&right!=std::string_view::npos&&right>left+1)
        result.name=Fold(text.substr(left+1,right-left-1));
    const auto open=text.find('<'),close=text.find('>');
    if(open!=std::string_view::npos&&close!=std::string_view::npos&&close>open+1)
        result.line=Fold(text.substr(open+1,close-open-1));
    return result;
}

inline std::vector<Emote> CollectEmotes(const wand::Hp1ActorVisual& actor){
    std::vector<Emote> result;
    for(const auto& property:actor.serialized_properties){
        if(Fold(property.name)!="emotes"||!property.emote.has_value())continue;
        result.push_back({Fold(property.text_value),Fold(property.emote->start_anim),
            Fold(property.emote->loop_anim),Fold(property.emote->stop_anim)});
    }
    return result;
}

inline const Emote* FindEmote(const std::vector<Emote>& table,std::string_view name){
    const auto key=Fold(name);
    for(const auto& emote:table)if(emote.name==key)return &emote;
    return nullptr;
}

// The clip a speaking actor loops for "(name)": Emotes[name].LoopAnim, else
// StartAnim, else the folded name itself (older maps use clip names directly).
inline std::string TalkClip(const std::vector<Emote>& table,std::string_view name){
    if(const auto* emote=FindEmote(table,name)){
        if(!emote->loop.empty())return emote->loop;
        if(!emote->start.empty())return emote->start;
    }
    return Fold(name);
}

} // namespace hpvr::quest::emotes
