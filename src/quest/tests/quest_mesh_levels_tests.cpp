// Indexed meshes (quest_mesh_cache.h) of every prepared level against the cooked triangles, frame by frame.
//   hpvr_quest_mesh_levels_tests <data root with Cache/Scenes> [first map [last map]]
#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
#include <chrono>
#include <iostream>

namespace {
using namespace hpvr::quest;
double Mb(std::size_t bytes){return double(bytes)/(1024.0*1024.0);}

struct Count { std::size_t cooked=0,welded=0,transformed=0,cooked_order=0; };
// One frame of everything: what a view of the whole level hands to the vertex shader.
Count OneFrame(const mesh_cache::Cache& cache){
    Count n;std::vector<char> seen(cache.meshes.size(),0);
    for(const auto& range:cache.ranges){
        if(seen[range.mesh]++)continue;
        const auto& m=cache.meshes[range.mesh];const std::span<const std::uint16_t> all(cache.indices);
        n.cooked+=m.corners;n.welded+=m.vertices;
        n.cooked_order+=mesh_cache::Transformed(all.subspan(m.first_index,m.corners));
        n.transformed+=mesh_cache::Transformed(all.subspan(m.first_index+m.corners,m.ordered));
    }
    return n;
}

int Map(const std::filesystem::path& root,unsigned id,Count* total,std::size_t* before,std::size_t* after){
    const auto path=root/"Cache/Scenes"/("map-"+std::to_string(id)+".hpvc");
    if(!std::filesystem::is_regular_file(path)){std::printf("MESH_LEVEL map=%u status=NOT_PREPARED\n",id);return 1;}
    cache::Reader reader(path,id,cache::ComputeSourceFingerprint(root,id));
    const auto g=ReadPreparedGeometry(reader,0);reader.Finish();
    const auto begin=std::chrono::steady_clock::now();
    const auto cache=BuildMeshCache(g.vertices,g.map_vertices,g.fixture_vertices,g.challenge_props,g.knights,g.doors,g.characters,g.beans,{});
    const auto ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    // Flags from the pass itself, not from the function the cache was built with.
    std::vector<std::uint32_t> uploaded(g.vertices.size());
    for(std::size_t i=0;i<uploaded.size();++i)uploaded[i]=surface_pass::GpuFlags(g.vertices[i].polygon_flags,false,false,g.vertices[i].has_lightmap!=0)&~surface_pass::kTranslucent;
    for(const auto& d:g.doors)if(!d.collision_only)for(auto i=d.first_vertex;i<d.first_vertex+d.vertex_count;++i){
        const auto old=g.vertices[i].polygon_flags;auto flags=surface_pass::GpuFlags(old,false,true,g.vertices[i].has_lightmap!=0);
        if(surface_pass::BlendOf(old)!=surface_pass::Blend::opaque)flags|=surface_pass::kInvisible;else flags&=~surface_pass::kTranslucent;
        if(flags!=old)uploaded[i]=flags;
    }
    const auto error=MeshCacheError(g.vertices,cache,[&](std::uint32_t i){return uploaded[i];});
    std::size_t covered=0;for(const auto& r:cache.ranges)covered+=std::size_t(r.corners)*r.frames;
    std::size_t moved=0;for(const auto& d:g.doors)if(d.collision_only)moved+=d.vertex_count;
    const auto n=OneFrame(cache);
    const std::size_t bytes_before=(g.vertices.size()-g.map_vertices)*sizeof(GpuVertex);
    const std::size_t bytes_after=cache.frame_vertices.size()*16+cache.faces.size()*16+cache.indices.size()*2;
    const bool ok=error.empty()&&!cache.rejected&&covered+moved==g.vertices.size()-g.map_vertices;
    std::printf("MESH_LEVEL map=%u status=%s meshes=%zu frames=%zu vertices_one_frame=%zu welded=%zu transformed_fifo16=%zu (cooked order %zu) mb=%.1f->%.1f build_ms=%.0f%s%s\n",
        id,ok?"PASS":"FAIL",cache.meshes.size(),cache.boxes.size(),n.cooked,n.welded,n.transformed,n.cooked_order,Mb(bytes_before),Mb(bytes_after),ms,
        error.empty()?"":" error=",error.c_str());
    if(!ok)std::printf("  rejected=%zu covered=%zu of %zu\n",cache.rejected,covered+moved,g.vertices.size()-g.map_vertices);
    std::fflush(stdout);
    total->cooked+=n.cooked;total->welded+=n.welded;total->transformed+=n.transformed;total->cooked_order+=n.cooked_order;*before+=bytes_before;*after+=bytes_after;
    return ok?0:1;
}
}  // namespace

int main(int argc,char** argv){
    if(argc<2){std::cerr<<"usage: hpvr_quest_mesh_levels_tests <data root> [first [last]]\n";return 2;}
    int failed=0;Count total;std::size_t before=0,after=0;
    const unsigned first=argc>2?unsigned(std::atoi(argv[2])):0U,last=argc>3?unsigned(std::atoi(argv[3])):argc>2?first:29U;
    for(unsigned id=first;id<=last;++id)try{failed+=Map(argv[1],id,&total,&before,&after);}
        catch(const std::exception& e){std::printf("MESH_LEVEL map=%u status=FAIL error=%s\n",id,e.what());++failed;}
    std::printf("MESH_LEVELS=%s failed=%d vertices_one_frame=%zu welded=%zu transformed_fifo16=%zu (cooked order %zu) mb=%.0f->%.0f\n",failed?"FAIL":"PASS",failed,
        total.cooked,total.welded,total.transformed,total.cooked_order,Mb(before),Mb(after));
    return failed?1:0;
}
