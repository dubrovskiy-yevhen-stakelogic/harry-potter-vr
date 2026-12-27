#pragma once
// Draw calls and vertices recorded by the render thread, for the [hpvr.quest.perf] and [hpvr.bench.count] lines.
// Include it after vulkan.h in every file that records draws: from there on vkCmdDraw counts, then draws.
#include "quest_perf_switch.h"

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <cstdio>

namespace hpvr::quest {
struct DrawCount {
    unsigned draws=0;std::uint64_t vertices=0;
    DrawCount operator-(const DrawCount& b)const{return {draws-b.draws,vertices-b.vertices};}
    DrawCount& operator+=(const DrawCount& b){draws+=b.draws;vertices+=b.vertices;return *this;}
};
inline DrawCount recorded_draws;
inline bool CountDraw(std::uint64_t vertices){recorded_draws+={1,vertices};return true;}
#define HPVR_DRAW_GROUP(n) ((void)0)
#define HPVR_LOG_DRAWS() ((void)0)
inline void CountedDraw(VkCommandBuffer command,std::uint32_t vertices,std::uint32_t instances,std::uint32_t first,std::uint32_t first_instance){
    if(CountDraw(std::uint64_t(vertices)*instances))vkCmdDraw(command,vertices,instances,first,first_instance);
}
inline void CountedDrawIndexed(VkCommandBuffer command,std::uint32_t indices,std::uint32_t instances,std::uint32_t first,std::int32_t offset,std::uint32_t first_instance){
    if(CountDraw(std::uint64_t(indices)*instances))vkCmdDrawIndexed(command,indices,instances,first,offset,first_instance);
}
}
#define vkCmdDraw ::hpvr::quest::CountedDraw
#define vkCmdDrawIndexed ::hpvr::quest::CountedDrawIndexed
