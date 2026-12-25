#include "hpvr/quest_cutscene_reachability.h"

#include <algorithm>

namespace hpvr::quest::cutscene {
namespace {
std::string Fold(std::string_view text){
    std::string result(text);
    for(auto& c:result)if(c>='A'&&c<='Z')c=static_cast<char>(c+32);
    return result;
}
std::string Trim(std::string_view text){
    const auto first=text.find_first_not_of(" \t\r\n");
    if(first==std::string_view::npos)return {};
    const auto last=text.find_last_not_of(" \t\r\n");
    return std::string(text.substr(first,last-first+1));
}
void Split(std::string_view line,std::string& op,std::string& argument){
    const auto text=Trim(line);
    const auto separator=text.find_first_of(" \t");
    op=Fold(text.substr(0,separator));
    argument=separator==std::string::npos?std::string{}:Fold(Trim(std::string_view(text).substr(separator+1)));
}
} // namespace

bool Reachability::AllLive(const std::vector<TrackScript>& tracks) const{
    for(std::size_t i=0;i<tracks.size();++i)
        if(tracks[i].bound&&(i>=live_until.size()||live_until[i]<tracks[i].commands.size()))return false;
    return true;
}

Reachability Analyze(const std::vector<TrackScript>& tracks){
    Reachability result;
    result.live_until.assign(tracks.size(),0);
    // Each pass either advances some track or ends; positions only grow.
    bool progressed=true;
    while(progressed){
        progressed=false;
        for(std::size_t t=0;t<tracks.size();++t){
            if(!tracks[t].bound)continue;
            auto& position=result.live_until[t];
            while(position<tracks[t].commands.size()){
                std::string op,argument;
                Split(tracks[t].commands[position],op,argument);
                if(op=="waitfor"&&!result.cues.contains(argument))break;
                if(op=="cue")result.cues.insert(argument);
                if(op=="changelevel")result.cues.insert("cutend");
                ++position;progressed=true;
            }
        }
    }
    // A track blocked at WAITFOR still "runs" the WAITFOR itself; the lines it
    // guards are the dead ones. Keep the blocked WAITFOR inside the live range
    // only when nothing follows it, so live_until marks real dead commands.
    for(std::size_t t=0;t<tracks.size();++t){
        if(!tracks[t].bound)continue;
        auto& position=result.live_until[t];
        const auto& commands=tracks[t].commands;
        if(position>=commands.size())continue;
        const bool content_after=std::any_of(commands.begin()+static_cast<std::ptrdiff_t>(position)+1,commands.end(),
            [](const std::string& line){return !Trim(line).empty();});
        if(!content_after)position=commands.size();
    }
    return result;
}

int ScriptTrackIndex(std::string_view property_name){
    const auto name=Fold(property_name);
    if(name.size()!=11||!name.starts_with("cast")||!name.ends_with("script"))return -1;
    const char digit=name[4];
    return digit>='0'&&digit<='9'?digit-'0':-1;
}

std::vector<TrackScript> TracksFromActor(const wand::Hp1ActorVisual& actor){
    if(Fold(actor.qualified_class_name)!="hpbase.cutscene")return {};
    std::vector<TrackScript> tracks(kMaximumCastTracks);
    for(const auto& property:actor.serialized_properties){
        const auto index=static_cast<std::size_t>(std::max<std::int64_t>(0,property.array_index));
        if(Fold(property.name)=="cast"&&property.object_reference_serialized){
            if(index<tracks.size())tracks[index].bound=property.object_reference!=0;
            continue;
        }
        const int track=ScriptTrackIndex(property.name);
        if(track<0||!property.text_value_serialized)continue;
        auto& commands=tracks[static_cast<std::size_t>(track)].commands;
        if(commands.size()<=index)commands.resize(index+1);
        commands[index]=property.text_value;
    }
    return tracks;
}

bool IsDeadScriptLine(const std::vector<TrackScript>& tracks,const Reachability& reachability,
    const wand::Hp1ClassDefaultProperty& property){
    const int track=ScriptTrackIndex(property.name);
    if(track<0||static_cast<std::size_t>(track)>=tracks.size())return false;
    const auto index=static_cast<std::size_t>(std::max<std::int64_t>(0,property.array_index));
    return !reachability.Live(static_cast<std::size_t>(track),index);
}

} // namespace hpvr::quest::cutscene
