#include "hpvr/quest_mesh_cache.h"

#include <iostream>

using namespace hpvr::quest;
namespace {
struct Vertex { float position[3]{};float texture_uv[2]{};float lightmap_uv[2]{};std::uint32_t texture_layer=0,polygon_flags=0,has_lightmap=0,packed_light=0; };
int failures=0;
void Check(bool ok,const char* what){if(!ok){++failures;std::cerr<<"FAIL: "<<what<<'\n';}}

// A bent n x n sheet per frame, two faces per cell, all corners spelled out.
std::vector<Vertex> Sheet(unsigned n,unsigned frames){
    std::vector<Vertex> out;
    for(unsigned f=0;f<frames;++f)for(unsigned y=0;y<n;++y)for(unsigned x=0;x<n;++x)
        for(const auto& [a,b]:{std::pair{0U,0U},{0U,1U},{1U,1U},{0U,0U},{1U,1U},{1U,0U}}){
            Vertex v;v.position[0]=float(x+a);v.position[1]=.1F*float((x+a)*(x+a))+float(f)*.25F*float(y+b);v.position[2]=float(y+b);
            v.texture_uv[0]=float(x+a);v.texture_uv[1]=float(y+b);v.texture_layer=7;v.packed_light=(x+a)*256U+(y+b);out.push_back(v);
        }
    return out;
}
mesh_cache::Cache Make(const std::vector<Vertex>& v,std::vector<mesh_cache::Source> sources){
    return mesh_cache::Build(std::span<const Vertex>(v),std::span<const mesh_cache::Source>(sources),[&](std::uint32_t i){return v[i].polygon_flags;});}
using Triangle=std::array<std::array<float,3>,3>;
// Faces of one frame as the GPU reads them; `ordered` as the opaque passes draw them.
std::vector<Triangle> Expand(const mesh_cache::Cache& c,const mesh_cache::Range& r,unsigned frame,bool ordered){
    const auto& m=c.meshes[r.mesh];std::vector<Triangle> out;
    const auto first=m.first_index+(ordered?m.corners:0U),count=ordered?m.ordered:m.corners;
    for(unsigned i=0;i<count;i+=3){Triangle t{};
        for(unsigned k=0;k<3;++k){const auto& p=c.frame_vertices[r.first_vertex+frame*m.vertices+c.indices[first+i+k]].position;t[k]={p[0],p[1],p[2]};}
        out.push_back(t);}
    return out;
}
std::vector<Triangle> Cooked(const std::vector<Vertex>& v,unsigned first,unsigned count){
    std::vector<Triangle> out(count/3);
    for(unsigned i=0;i<count;++i)out[i/3][i%3]={v[first+i].position[0],v[first+i].position[1],v[first+i].position[2]};
    return out;
}

void SharedCorners(){
    const unsigned n=12,frames=5,corners=n*n*6;
    const auto v=Sheet(n,frames);const auto c=Make(v,{{{{0,corners,frames}}}});
    Check(c.meshes.size()==1&&c.rejected==0,"one mesh");
    Check(c.meshes[0].vertices==(n+1)*(n+1),"a grid keeps one vertex per point");
    Check(c.meshes[0].ordered==corners,"all faces are visible");
    for(unsigned f=0;f<frames;++f){
        const auto cooked=Cooked(v,f*corners,corners);
        Check(Expand(c,c.ranges[0],f,false)==cooked,"cooked list gives the cooked faces in order");
        auto sorted=cooked,drawn=Expand(c,c.ranges[0],f,true);std::ranges::sort(sorted);std::ranges::sort(drawn);
        Check(sorted==drawn,"ordered list gives the same faces");
    }
    const std::span<const std::uint16_t> all(c.indices);
    Check(mesh_cache::Transformed(all.subspan(corners,corners))<=mesh_cache::Transformed(all.first(corners)),"the order does not cost vertex work");
}
void SplitWhenAnyFrameDiffers(){
    auto v=Sheet(1,4);const unsigned corners=6;
    Check(Make(v,{{{{0,corners,4}}}}).meshes[0].vertices==4,"quad");
    v[2*corners+3].position[1]+=1;  // the twin of corner 0 leaves it in frame 2 only
    const auto c=Make(v,{{{{0,corners,4}}}});
    Check(c.meshes[0].vertices==5,"corners that part in one frame stay two vertices");
    Check(Expand(c,c.ranges[0],2,false)==Cooked(v,2*corners,corners),"frame 2 is exact");
    v[3*corners+3].packed_light^=1;v[2*corners+3].position[1]-=1;
    Check(Make(v,{{{{0,corners,4}}}}).meshes[0].vertices==5,"light counts too");
}
void OtherFacesPerFrame(){
    auto v=Sheet(2,2);const unsigned corners=24;
    v[corners+4].texture_uv[0]+=.5F;  // block 2 is another skin
    const auto c=Make(v,{{{{0,corners,1},{corners,corners,1}}}});
    Check(c.meshes.size()==2&&c.ranges.size()==2&&c.rejected==0,"blocks with other faces become their own meshes");
    Check(Expand(c,c.ranges[1],0,false)==Cooked(v,corners,corners),"second skin is exact");
}
void Rejected(){
    auto v=Sheet(2,1);v[3].has_lightmap=1;
    auto c=Make(v,{{{{0,24,1}}}});
    Check(c.empty()&&c.rejected==1&&!c.Covers(0,24),"a light-mapped mesh stays with the cooked vertices");
    v[3].has_lightmap=0;v[0].polygon_flags=v[1].polygon_flags=v[2].polygon_flags=0x08000000U;
    Check(Make(v,{{{{0,24,1}}}}).rejected==1,"sky faces stay with the cooked vertices");
    v=Sheet(105,1);  // 105*105*6 corners, none shared
    for(std::size_t i=0;i<v.size();++i)v[i].packed_light=static_cast<std::uint32_t>(i);
    Check(Make(v,{{{{0,105*105*6,1}}}}).rejected==1,"more than 16 bits of vertices");
    Check(Make(v,{{{{0,24,1},{24,12,1}}}}).rejected==1,"blocks of two sizes");
    Check(Make(v,{{{{std::uint32_t(v.size()),24,1}}}}).rejected==1,"out of range");
}
void RangesAndPieces(){
    const auto v=Sheet(4,6);const unsigned corners=96;
    // Frames 0-1 one mesh, 2 another (shared by two pickups), 3-5 a third.
    const auto c=Make(v,{{{{0,corners,2}}},{{{2*corners,corners,1}}},{{{2*corners,corners,1}}},{{{3*corners,corners,3}}}});
    Check(c.meshes.size()==3&&c.rejected==0,"a shared range is stored once");
    Check(c.Covers(0,6*corners)&&!c.Covers(0,6*corners+3)&&!c.Covers(1,3),"coverage");
    std::vector<Triangle> drawn;unsigned pieces=0;
    mesh_cache::Pieces(c,corners-6,2*corners+12,[&](const mesh_cache::Piece& p){
        ++pieces;const auto whole=Expand(c,*p.range,p.frame,false);
        drawn.insert(drawn.end(),whole.begin()+p.corner/3,whole.begin()+(p.corner+p.count)/3);});
    Check(pieces==4&&drawn==Cooked(v,corners-6,2*corners+12),"a range over several frames and meshes");
}
void HiddenFacesAndTies(){
    // Three copies of one face, one hidden, and a fourth beside them: the visible twins keep their order.
    auto v=Sheet(8,1);
    const auto add=[&](std::uint32_t flags,std::uint32_t light){for(unsigned k=0;k<3;++k){auto a=v[k];a.polygon_flags=flags;a.packed_light=light;v.push_back(a);}};
    add(1,1U<<24);add(2,2U<<24);add(0,3U<<24);
    const auto count=static_cast<std::uint32_t>(v.size());const auto c=Make(v,{{{{0,count,1}}}});const auto& m=c.meshes[0];
    Check(m.ordered==count-3&&(m.flags&3U)==3U,"a hidden face is not in the ordered list");
    std::vector<std::uint32_t> lights;
    for(unsigned i=0;i<m.ordered;i+=3){const auto l=c.frame_vertices[c.indices[m.first_index+m.corners+i]].packed_light;
        const auto& p=c.frame_vertices[c.indices[m.first_index+m.corners+i]].position;
        if(l>=(1U<<24)||(l==0&&p[0]==0&&p[2]==0&&Expand(c,c.ranges[0],0,true)[i/3]==Cooked(v,0,3)[0]))lights.push_back(l);}
    Check(lights==std::vector<std::uint32_t>{0,2U<<24,3U<<24},"coincident faces keep the cooked order");
}
void Ties(){
    using mesh_cache::detail::MakeFace;using mesh_cache::detail::CanTie;
    const auto a=MakeFace({0,0,0},{1,0,0},{0,1,0});
    Check(CanTie(a,MakeFace({.1F,.1F,.001F},{.4F,.1F,.001F},{.1F,.4F,.001F})),"a decal on a face");
    Check(!CanTie(a,MakeFace({.1F,.1F,.02F},{.4F,.1F,.02F},{.1F,.4F,.02F})),"2 cm above it");
    Check(!CanTie(a,MakeFace({1,0,0},{1,1,0},{0,1,0})),"neighbours in one plane share an edge only");
    Check(CanTie(a,MakeFace({1,0,0},{0,0,1},{0,1,0})),"neighbours folded along their edge");
    Check(!CanTie(a,MakeFace({.2F,.2F,-1},{.2F,.2F,1},{.3F,.2F,1})),"a face that cuts through");
}
void Boxes(){
    // Projection with 90 degrees field of view, looking along -z, depth 0..1.
    const float n=.1F,f=100;
    const perf::Mat4 m{1,0,0,0, 0,1,0,0, 0,0,f/(n-f),-1, 0,0,n*f/(n-f),0};
    const auto box=[](perf::Vec3 at,float r){perf::Bounds b;b.Add({at[0]-r,at[1]-r,at[2]-r});b.Add({at[0]+r,at[1]+r,at[2]+r});return b;};
    Check(!mesh_cache::Outside(m,box({0,0,-5},1)),"in front");
    Check(mesh_cache::Outside(m,box({0,0,5},1)),"behind");
    Check(!mesh_cache::Outside(m,box({0,0,0},1)),"around the eye");
    Check(mesh_cache::Outside(m,box({9,0,-5},1)),"right of the view");
    Check(!mesh_cache::Outside(m,box({6,0,-5},1.1F)),"reaches in from the right");
    Check(mesh_cache::Outside(m,box({0,0,-150},10)),"beyond the far plane");
    Check(!mesh_cache::Outside(m,perf::Bounds{}),"an empty box is never culled");
    // No point in view may lie in a culled box.
    unsigned wrong=0;
    for(int x=-20;x<=20;++x)for(int y=-20;y<=20;++y)for(int z=-20;z<=4;++z){
        const perf::Vec3 p{float(x)*.7F,float(y)*.7F,float(z)*.7F};const float w=-p[2],depth=m[10]*p[2]+m[14];
        if(std::abs(p[0])<=w&&std::abs(p[1])<=w&&depth>=0&&depth<=w&&mesh_cache::Outside(m,box({p[0]+.4F,p[1]-.4F,p[2]+.4F},.41F)))++wrong;
    }
    Check(!wrong,"a box with a visible point is drawn");
}
}  // namespace

int main(){
    SharedCorners();SplitWhenAnyFrameDiffers();OtherFacesPerFrame();Rejected();RangesAndPieces();HiddenFacesAndTies();Ties();Boxes();
    std::cout<<(failures?"MESH_CACHE_TESTS=FAIL ":"MESH_CACHE_TESTS=PASS ")<<failures<<'\n';
    return failures?1:0;
}
