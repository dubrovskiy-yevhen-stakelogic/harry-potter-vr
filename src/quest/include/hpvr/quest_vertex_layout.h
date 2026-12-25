#pragma once
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>

#include "hpvr/quest_chest.h"

namespace hpvr::quest {
// Prepared files keep their original strict layout. At runtime, recovered
// animation clips may follow the pickups; all ranges must still cover the
// same contiguous interval without gaps, overlaps or out-of-bounds vertices.
template<class Actors, class Pickups>
bool ValidateAnimatedVertexLayout(const Actors& actors, const Pickups& pickups,
                                 std::uint64_t begin, std::uint64_t end) {
    if(begin>end)return false;
    std::map<std::uint64_t,std::uint64_t> ranges;
    const auto add=[&](std::uint64_t first,std::uint64_t count){
        return first>=begin&&first<=end&&count&&count<=end-first&&ranges.emplace(first,count).second;
    };
    for(const auto& actor:actors){
        if(!actor.clips.contains(actor.active_clip))return false;
        for(const auto& [name,clip]:actor.clips){
            (void)name;
            if(!std::isfinite(clip.duration)||clip.duration<=0||
               !add(clip.first_vertex,std::uint64_t(actor.vertex_count)*clip.frame_count))return false;
        }
    }
    // Animated pickups of one class (Chocolate Frogs) may draw one shared range.
    std::map<std::uint64_t,std::uint64_t> animated;
    // A SpawnThingy triggered again draws its own first bean's range (RestoreSpawnRepeats). A save with
    // such a bean could not be loaded: CreateGpu checks the layout after the restore has added it.
    std::map<std::int32_t,std::pair<std::uint64_t,std::uint64_t>> spawned;
    for(const auto& pickup:pickups){
        const auto count=std::uint64_t(pickup.count)*pickup.frames;
        if constexpr(requires{pickup.actor_reference;}){
            const int repeat=chest::SpawnRepeat(pickup.actor_reference);
            const auto base=pickup.actor_reference-repeat*chest::kSpawnRepeatStride;
            if(repeat==0)spawned.emplace(base,std::pair{std::uint64_t(pickup.first),count});
            else if(repeat>0)if(const auto own=spawned.find(base);own!=spawned.end()&&own->second==std::pair{std::uint64_t(pickup.first),count})continue;
        }
        if(const auto shared=animated.find(pickup.first);pickup.frames>1&&shared!=animated.end()&&shared->second==count)continue;
        if(!add(pickup.first,count))return false;
        if(pickup.frames>1)animated.emplace(pickup.first,count);
    }
    for(const auto& [first,count]:ranges){if(first!=begin)return false;begin+=count;}
    return begin==end;
}

template<class Actors, class Pickups, class Mirrors>
bool ValidateRuntimeVertexLayout(const Actors& actors, const Pickups& pickups,
                                const Mirrors& mirrors, std::uint64_t begin,
                                std::uint64_t end) {
    // Water tessellation follows animated geometry and precedes the UI.
    for(auto it=mirrors.rbegin();it!=mirrors.rend();++it){
        const auto [first,count]=it->water_draw;
        if(!count)continue;
        if(first<begin||first>end||count%3||std::uint64_t(count)!=end-first)return false;
        end=first;
    }
    return ValidateAnimatedVertexLayout(actors,pickups,begin,end);
}
} // namespace hpvr::quest
