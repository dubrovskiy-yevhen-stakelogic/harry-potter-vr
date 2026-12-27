// Which cooked vertices belong to one mesh: the input of hpvr/quest_mesh_cache.h. CPU part, shared with the host test.

// `extra`: meshes appended after the cook (heads, thrown objects, effects).
std::vector<mesh_cache::Source> MeshSources(const std::vector<GpuVertex>& vertices,std::uint32_t map_vertices,std::uint32_t fixture_vertices,
    const std::vector<ChallengeProp>& props,const std::vector<KnightDraw>& knights,const std::vector<DoorDraw>& doors,
    const std::vector<CharacterDraw>& characters,const std::vector<BeanDraw>& beans,const std::vector<mesh_cache::Source>& extra){
    std::vector<mesh_cache::Source> out;
    if(props.empty()&&fixture_vertices){
        // Map 0 draws all its furniture at once: pieces of one place each, so that what is out of view can be left out.
        const auto count=knights.empty()?fixture_vertices:knights.front().first-map_vertices;
        if(std::uint64_t(map_vertices)+count<=vertices.size())
            for(const auto& piece:perf::BuildWorldChunks(std::span<const GpuVertex>(vertices).subspan(map_vertices,count),count,{1024,8.0F}))
                out.push_back({{{map_vertices+piece.first,piece.count,1}}});
    }
    for(const auto& p:props){
        out.push_back({{{p.first,p.count,1},{p.animation_first,p.count,p.animation_frames},{p.settled_first,p.count,p.settled_frames}}});
        out.push_back({{{p.broken_first,p.broken_count,1}}});
    }
    for(const auto& k:knights)out.push_back({{{k.first,k.count,k.frames}}});
    for(const auto& d:doors)if(!d.collision_only)out.push_back({{{d.first_vertex,d.vertex_count,1}}});
    for(const auto& c:characters){
        mesh_cache::Source source;
        for(const auto& [name,clip]:c.clips)source.blocks.push_back({clip.first_vertex,c.vertex_count,clip.frame_count});
        out.push_back(std::move(source));
    }
    for(const auto& b:beans)out.push_back({{{b.first,b.count,b.frames}}});
    out.insert(out.end(),extra.begin(),extra.end());
    return out;
}

// Polygon flags of a mesh vertex after PatchSurfaceVertices (quest_surface_pass.inl).
std::uint32_t UploadedMeshFlags(const GpuVertex& v,bool mover){
    using namespace surface_pass;
    const auto plain=GpuFlags(v.polygon_flags,false,false,v.has_lightmap!=0)&~kTranslucent;
    if(!mover)return plain;
    auto flags=GpuFlags(v.polygon_flags,false,true,v.has_lightmap!=0);
    if(BlendOf(v.polygon_flags)!=Blend::opaque)flags|=kInvisible;else flags&=~kTranslucent;
    // A mover face whose flags need no change there keeps what the pass for ordinary meshes wrote before.
    return flags!=v.polygon_flags?flags:plain;
}

// The same by vertex index of the scene.
auto MeshFlags(const std::vector<GpuVertex>& vertices,const std::vector<DoorDraw>& doors){
    std::vector<std::pair<std::uint32_t,std::uint32_t>> movers;
    for(const auto& d:doors)if(!d.collision_only)movers.push_back({d.first_vertex,d.first_vertex+d.vertex_count});
    std::ranges::sort(movers);
    return [&vertices,movers=std::move(movers)](std::uint32_t i){
        const auto next=std::ranges::upper_bound(movers,i,{},[](const auto& m){return m.first;});
        return UploadedMeshFlags(vertices[i],next!=movers.begin()&&i<std::prev(next)->second);};
}

mesh_cache::Cache BuildMeshCache(const std::vector<GpuVertex>& vertices,std::uint32_t map_vertices,std::uint32_t fixture_vertices,
    const std::vector<ChallengeProp>& props,const std::vector<KnightDraw>& knights,const std::vector<DoorDraw>& doors,
    const std::vector<CharacterDraw>& characters,const std::vector<BeanDraw>& beans,const std::vector<mesh_cache::Source>& extra){
    const auto sources=MeshSources(vertices,map_vertices,fixture_vertices,props,knights,doors,characters,beans,extra);
    return mesh_cache::Build(std::span<const GpuVertex>(vertices),std::span<const mesh_cache::Source>(sources),MeshFlags(vertices,doors));
}

// Empty when every cached frame draws exactly the cooked triangles: same corners, bytes and corner order, no visible face
// lost or added, and faces that can tie in the depth test in their cooked order.
template<class FlagsOf>
std::string MeshCacheError(const std::vector<GpuVertex>& vertices,const mesh_cache::Cache& cache,FlagsOf flags_of){
    std::vector<std::uint32_t> first_block(cache.meshes.size(),std::numeric_limits<std::uint32_t>::max());
    for(const auto& range:cache.ranges)first_block[range.mesh]=std::min(first_block[range.mesh],range.first_vertex);
    for(std::size_t r=0;r<cache.ranges.size();++r){
        const auto& range=cache.ranges[r];const auto& mesh=cache.meshes[range.mesh];
        const auto where=[&](const char* what){return std::string(what)+" at vertex "+std::to_string(range.first);};
        if(r&&cache.ranges[r-1].end()>range.first)return where("overlap");
        if(mesh.corners!=range.corners||mesh.first_index+mesh.corners+mesh.ordered>cache.indices.size()||
            range.first_vertex+std::uint64_t(range.frames)*mesh.vertices>cache.frame_vertices.size()||mesh.first_face+mesh.vertices>cache.faces.size())return where("range");
        const auto* cooked=cache.indices.data()+mesh.first_index;const auto* ordered=cooked+mesh.corners;
        for(std::uint32_t c=0;c<mesh.corners+mesh.ordered;++c)if(cooked[c]>=mesh.vertices)return where("index");
        // The ordered list is a permutation of the visible cooked triangles.
        std::map<std::array<std::uint16_t,3>,int> count;std::size_t hidden=0;
        for(std::uint32_t c=0;c<mesh.corners;c+=3){
            if(cache.faces[mesh.first_face+cooked[c]].polygon_flags&1U){++hidden;continue;}
            ++count[{cooked[c],cooked[c+1],cooked[c+2]}];
        }
        for(std::uint32_t c=0;c<mesh.ordered;c+=3)if(--count[{ordered[c],ordered[c+1],ordered[c+2]}]<0)return where("foreign triangle");
        if(mesh.ordered+hidden*3!=mesh.corners)return where("triangle count");
        if(range.first_vertex==first_block[range.mesh]){  // the frame that is always searched for ties
            std::map<std::array<std::uint16_t,3>,std::vector<std::uint32_t>> places;std::vector<std::uint32_t> visible,place;
            for(std::uint32_t c=mesh.ordered;c>0;c-=3)places[{ordered[c-3],ordered[c-2],ordered[c-1]}].push_back(c/3-1);
            for(std::uint32_t c=0;c<mesh.corners;c+=3)if(!(cache.faces[mesh.first_face+cooked[c]].polygon_flags&1U)){
                auto& left=places[{cooked[c],cooked[c+1],cooked[c+2]}];visible.push_back(c);place.push_back(left.back());left.pop_back();}
            std::vector<std::vector<std::uint32_t>> after(visible.size());
            mesh_cache::AddTies(static_cast<std::uint32_t>(visible.size()),[&](std::uint32_t i){
                const auto& p=vertices[range.first+visible[i/3]+i%3].position;return perf::Vec3{p[0],p[1],p[2]};},after);
            for(std::size_t a=0;a<after.size();++a)for(const auto b:after[a])if(place[a]>place[b])return where("tie order");
        }
        for(std::uint32_t f=0;f<range.frames;++f){
            const auto* source=vertices.data()+range.first+std::size_t(f)*range.corners;
            const auto* frame=cache.frame_vertices.data()+range.first_vertex+std::size_t(f)*mesh.vertices;
            const auto& box=cache.boxes[range.first_box+f];
            for(std::uint32_t c=0;c<mesh.corners;++c){
                const auto& v=source[c];const auto& a=frame[cooked[c]];const auto& b=cache.faces[mesh.first_face+cooked[c]];
                if(std::memcmp(a.position,v.position,12)||a.packed_light!=v.packed_light||std::memcmp(b.texture_uv,v.texture_uv,8)||
                    b.polygon_flags!=flags_of(range.first+c)||b.texture_layer!=v.texture_layer||b.has_lightmap!=v.has_lightmap)return where("vertex");
                for(unsigned x=0;x<3;++x)if(v.position[x]<box.minimum[x]||v.position[x]>box.maximum[x])return where("box");
            }
        }
    }
    return {};
}
