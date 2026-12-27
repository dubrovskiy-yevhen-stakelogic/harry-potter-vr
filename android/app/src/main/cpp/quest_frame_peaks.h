#pragma once
// Longest wall time of each part of a frame since the last [hpvr.quest.perf] line. The smoothed values of that line
// hide a single long frame; these do not.
#include "quest_draw_count.h"

#include <algorithm>
#include <array>

namespace hpvr::quest {
struct FramePeaks {
    double frame=0,step=0,fence=0,record=0,submit=0;  // milliseconds
    std::array<unsigned,2> draws{};                   // most draws per eye, mirror capture and overlay included
    double last_frame=0;                              // not cleared by the perf line: start of the previous frame

    void Frame(double now){if(last_frame>0)frame=std::max(frame,now-last_frame);last_frame=now;}
    void Draws(const std::array<DrawCount,2>& eyes){for(unsigned e=0;e<2;++e)draws[e]=std::max(draws[e],eyes[e].draws);}
    void Clear(){const double last=last_frame;*this={};last_frame=last;}
};
}
