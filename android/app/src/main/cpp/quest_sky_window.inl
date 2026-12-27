// The sky room, its sheets and the backdrop windows (hpvr/quest_view_window.h). The sky passes run
// without depth over the whole eye, but only the pixels of a backdrop window keep them: everywhere else
// the room draw paints the same sky again or covers it. So they are cut to the windows in view.
struct SkyWindows {
    std::vector<view_window::Triangle> triangles;  // by 8 m cell
    std::vector<view_window::Cluster> cells;       // ranges of triangles
};
SkyWindows SkyWindowsOf(const SkyBackdropPrepass& prepass){
    SkyWindows windows;
    const std::span<const GpuVertex> backdrop(prepass.vertices.data()+prepass.sky_vertices,prepass.backdrop_vertices);
    const auto clusters=perf::BuildWorldClusters(backdrop,prepass.backdrop_vertices);
    const auto point=[&](std::size_t i){const auto& p=backdrop[clusters.indices[i]].position;return perf::Vec3{p[0],p[1],p[2]};};
    for(std::size_t i=0;i+2<clusters.indices.size();i+=3)windows.triangles.push_back({point(i),point(i+1),point(i+2)});
    for(const auto& chunk:clusters.chunks){
        view_window::Cluster cell{chunk.bounds,chunk.first/3,chunk.count/3};
        for(unsigned axis=0;axis<3;++axis){cell.bounds.minimum[axis]-=.01F;cell.bounds.maximum[axis]+=.01F;}  // rounding of the planes
        windows.cells.push_back(cell);
    }
    return windows;
}
view_window::PixelSet VisibleSkyWindows(const SkyWindows& windows,const Matrix4& view_projection,unsigned width,unsigned height){
    view_window::PixelSet pixels;
    const auto frustum=perf::FrustumFromMatrix(view_projection);
    for(const auto& cell:windows.cells){
        if(!perf::Visible(frustum,cell.bounds))continue;
        if(!pixels.view().empty()&&pixels.Covers(view_window::ToPixels(view_window::BoundsRect(view_projection,cell.bounds),width,height,2)))continue;
        for(auto i=cell.first;i<cell.first+cell.count;++i)
            pixels.Add(view_window::ToPixels(view_window::TriangleRect(view_projection,windows.triangles[i]),width,height,2));
        if(pixels.view().size()==1&&pixels.view()[0].area()==static_cast<long long>(width)*height)break;
    }
    return pixels;
}
