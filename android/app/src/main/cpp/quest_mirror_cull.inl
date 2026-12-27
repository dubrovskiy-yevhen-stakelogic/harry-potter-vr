// Load-time half of the mirror capture culling (hpvr/quest_view_window.h). The capture reads the static
// world as a list of {bounds, range}. The ranges cut the cooked vertices without sorting them: where two
// faces meet at equal depth the first one drawn stays, so any other order shows in single pixels.
struct MirrorCulling {
    std::vector<view_window::Cluster> world;                 // ranges of the scene vertex buffer
    std::vector<std::vector<view_window::Triangle>> glass;   // the drawn faces of each mirror
};
MirrorCulling BuildMirrorCulling(const std::vector<MirrorSurface>& mirrors,const std::vector<GpuVertex>& vertices,unsigned world_count){
    MirrorCulling result;
    if(mirrors.empty())return result;
    const auto point=[&](std::size_t i){const auto& p=vertices[i].position;return perf::Vec3{p[0],p[1],p[2]};};
    // mirror.vert leaves even the eye-relative sky at its cooked place, so every chunk has true bounds.
    for(const auto& chunk:perf::BuildWorldChunks(std::span<const GpuVertex>(vertices),world_count))
        result.world.push_back({chunk.bounds,chunk.first,chunk.count});
    for(const auto& mirror:mirrors){
        auto& glass=result.glass.emplace_back();
        for(const auto& range:mirror.ranges)for(unsigned i=range.first;i+2<range.first+range.second;i+=3)
            glass.push_back({point(i),point(i+1),point(i+2)});
        HPVR_LOGI("[hpvr.quest.mirror] glass=%zu center=%.2f,%.2f,%.2f normal=%.2f,%.2f,%.2f size=%.2f,%.2f,%.2f mover=%d",glass.size(),
            mirror.center[0],mirror.center[1],mirror.center[2],mirror.normal[0],mirror.normal[1],mirror.normal[2],mirror.maximum[0]-mirror.minimum[0],
            mirror.maximum[1]-mirror.minimum[1],mirror.maximum[2]-mirror.minimum[2],mirror.mover_reference);
    }
    return result;
}
