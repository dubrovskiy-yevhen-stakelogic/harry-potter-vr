#pragma once
#include <array>
#include <cstdint>
namespace hpvr::quest {
struct PerformanceSnapshot {
    float fps=-1,frame_ms=-1,cpu_ms=-1,gpu_ms=-1,copy_ms=-1;
    std::array<float,2> cpu_eye{-1,-1},gpu_eye{-1,-1};
    float cpu_util=-1,gpu_util=-1,app_cpu_ms=-1,app_gpu_ms=-1;
    unsigned width=0,height=0;int scale=100;
};
inline double TimestampMilliseconds(std::uint64_t a,std::uint64_t b,unsigned bits,double period){
    if(!bits||bits>64||period<=0)return -1;
    const auto mask=bits==64?~std::uint64_t(0):(std::uint64_t(1)<<bits)-1;
    return double((b-a)&mask)*period*1e-6;
}
}
