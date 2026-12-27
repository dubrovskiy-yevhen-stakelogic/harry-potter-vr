// Static world cache: classes, welding, sidedness, order of faces in one plane, clusters, draw list.
#include "hpvr/quest_static_world.h"

#include <cstdint>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <tuple>
#include <vector>

namespace {
namespace sw=hpvr::quest::static_world;
namespace perf=hpvr::quest::perf;
unsigned checks=0;
void Check(bool ok,const char* what){++checks;if(!ok)throw std::runtime_error(what);}

struct V { float position[3];float uv[2];std::uint32_t texture_layer;std::uint32_t polygon_flags;std::uint32_t has_lightmap; };
using P=std::array<float,3>;
void Add(std::vector<V>& v,const P& a,const P& b,const P& c,std::uint32_t layer=0,std::uint32_t flags=0,bool lit=true){
    for(const auto& p:{a,b,c})v.push_back({{p[0],p[1],p[2]},{p[0],p[2]},layer,flags,lit?1U:0U});
}
void Quad(std::vector<V>& v,float x,float y,float z,float size,std::uint32_t layer=0,std::uint32_t flags=0){  // faces up
    Add(v,{x,y,z},{x,y,z+size},{x+size,y,z+size},layer,flags);
    Add(v,{x,y,z},{x+size,y,z+size},{x+size,y,z},layer,flags);
}
sw::World<V> Build(const std::vector<V>& v,const std::vector<std::pair<unsigned,unsigned>>& skip={},const sw::Options& o={}){
    return sw::Build(std::span<const V>(v),std::span<const std::pair<unsigned,unsigned>>(skip),o);
}
using Triangle=std::tuple<std::vector<float>,std::uint32_t,std::uint32_t>;
Triangle Read(const std::vector<V>& v,std::array<std::uint32_t,3> i){
    std::vector<float> f;for(auto k:i){const auto& x=v.at(k);f.insert(f.end(),{x.position[0],x.position[1],x.position[2],x.uv[0],x.uv[1]});}
    return {f,v[i[0]].texture_layer,v[i[0]].polygon_flags};
}
std::vector<Triangle> Drawn(const sw::World<V>& w,std::uint32_t first,std::uint32_t count){
    std::vector<Triangle> out;
    for(auto i=first;i<first+count;i+=3)out.push_back(Read(w.vertices,{w.indices[i],w.indices[i+1],w.indices[i+2]}));
    return out;
}

void TestClasses(){
    using namespace hpvr::quest::surface_pass;
    Check(sw::ClassOf(0,true)==sw::kPlain,"light map only");
    Check(sw::ClassOf(kTwoSided,true)==sw::kPlain,"two-sided is no class of its own");
    Check(sw::ClassOf(2,true)==sw::kMasked,"masked");
    Check(sw::ClassOf(0x10000000U,true)==sw::kWood,"wood");
    Check(sw::ClassOf(0x10000000U|2U,true)==sw::kSpecial,"masked wood needs the full shader");
    Check(sw::ClassOf(0x10000000U|kRawTexel,false)==sw::kSpecial,"wood without a light map returns before the reflection");
    Check(sw::ClassOf(0,false)==sw::kSpecial,"no light map");
    for(const auto f:{kRawTexel,kWet,kFlipbook,kAutoPan,kTranslucent})Check(sw::ClassOf(f|2U,true)==sw::kSpecial,"every other style");
    Check(sw::ClassOf(kInvisible|kSky,true)==sw::kHidden&&sw::ClassOf(kSky|2U,true)==sw::kSky,"hidden and sky");
}

void TestContent(){
    // Every visible triangle once, with its back, nothing hidden, skipped or changed.
    std::mt19937 random(5);std::uniform_real_distribution<float> at(-60,60),size(.2F,3);
    std::vector<V> v;
    const std::uint32_t kinds[]{0,2,0x10000000U,0x80000000U,0x100,1,0x08000000U,0x102};
    for(unsigned i=0;i<4000;++i){
        const P a{at(random),at(random),at(random)},b{a[0]+size(random),a[1]+size(random),a[2]},c{a[0],a[1]+size(random),a[2]+size(random)};
        Add(v,a,b,c,i%7,kinds[i%8]);
    }
    const std::vector<std::pair<unsigned,unsigned>> skip{{0,3},{300,6}};
    const auto w=Build(v,skip);
    std::map<Triangle,int> expected,front;
    std::size_t visible=0;
    for(std::uint32_t i=0;i<v.size();i+=3){
        const auto flags=v[i].polygon_flags;
        if((flags&1U)||i<3||(i>=300&&i<306))continue;
        ++visible;++expected[Read(v,{i,i+1,i+2})];++front[Read(v,{i,i+1,i+2})];
        if(!(flags&0x08000000U))++expected[Read(v,{i,i+2,i+1})];
    }
    Check(w.source_triangles==visible,"visible triangles counted");
    auto count=w.ordered.count+w.sky.count;
    for(const auto& t:Drawn(w,0,w.ordered.count))Check(--expected.at(t)>=0,"ordered faces come from the level");
    for(const auto& t:Drawn(w,w.sky.first,w.sky.count))
        Check(--expected.at(t)>=0&&(std::get<2>(t)&0x08000000U),"sky faces in the sky range");
    for(unsigned c=0;c<sw::kClasses;++c)for(const auto& chunk:w.clusters[c]){
        Check(chunk.first==count,"clusters lie one after another");count+=chunk.count;
        Check(chunk.count/3<=2*sw::Options{}.max_triangles,"cluster size");
        for(const auto& t:Drawn(w,chunk.first,chunk.count)){
            Check(--expected.at(t)>=0,"cluster faces come from the level");
            Check(sw::ClassOf(std::get<2>(t),true)==(c==sw::kPlainBack?sw::kPlain:c==sw::kWoodBack?sw::kWood:c),"one class per cluster");
            if(c==sw::kPlainBack||c==sw::kWoodBack)Check(!front.contains(t),"backs are turned over");
            const auto& f=std::get<0>(t);
            for(unsigned k=0;k<15;k+=5)for(unsigned a=0;a<3;++a)
                Check(f[k+a]>=chunk.bounds.minimum[a]&&f[k+a]<=chunk.bounds.maximum[a],"bounds hold the faces");
        }
    }
    Check(count==w.indices.size(),"ranges cover the index list");
    for(const auto& [t,number]:front)Check(expected.at(t)==0,"no face lost");
    Check(w.vertices.size()<=v.size(),"never more vertices");
}

void TestWeld(){
    std::vector<V> v;for(int x=0;x<20;++x)for(int z=0;z<20;++z)Quad(v,float(x),0,float(z),1);
    const auto w=Build(v);
    Check(w.vertices.size()==21*21,"a grid keeps one vertex per corner");
    v[0].uv[0]+=1;
    Check(Build(v).vertices.size()==21*21+1,"any other byte keeps the vertex apart");
    Check(w.ordered.count==0,"neighbours in a plane are no overlap");
    std::uint32_t fronts=0,backs=0;
    for(const auto& c:w.clusters[sw::kPlain])fronts+=c.count;
    for(const auto& c:w.clusters[sw::kPlainBack])backs+=c.count;
    std::vector<V> line;Add(line,{0,0,0},{0,0,2},{0,0,1},1);Add(line,{0,0,0},{0,0,0},{0,0,1},1);
    Check(Build(line).source_triangles==1,"a triangle flat on a line stays, one with equal corners goes");
    Check(fronts==2400&&backs==2400&&w.indices.size()==4800,"the backs lie apart");
}

void TestOnePlane(){
    // A small face on a large one, in different clusters: the first in cooked order must be drawn first.
    for(const bool small_first:{false,true}){
        std::vector<V> v;Quad(v,100,5,100,2,9);
        if(small_first)Quad(v,9,0,1,1,2);
        Quad(v,0,0,0,30,1);
        if(!small_first)Quad(v,9,0,1,1,2);
        const auto w=Build(v);
        const auto first=Drawn(w,w.ordered.first,w.ordered.count);
        Check(first.size()==3,"the small face and the triangle under it are ordered, nothing else");
        Check(std::get<1>(first.front())==(small_first?2U:1U)&&std::get<1>(first.back())==(small_first?1U:2U),"cooked order kept");
    }
    std::vector<V> near_miss;Quad(near_miss,0,0,0,30,1);Quad(near_miss,9,.05F,1,1,2);
    Check(Build(near_miss).ordered.count==0,"5 cm apart is no tie");
    // Back to back in one plane: the first one was seen from both sides.
    std::vector<V> back;Quad(back,0,0,0,1,1);
    Add(back,{0,0,0},{1,0,1},{0,0,1},2);
    Check(Build(back).ordered.count==6,"opposite faces are ordered (and drawn without culling)");
    // Same class and cluster: the cooked order holds inside the cluster.
    std::vector<V> same;Quad(same,1,0,1,2,1);Quad(same,1.5F,0,1.5F,1,2);
    const auto w=Build(same);
    Check(w.ordered.count==0&&w.clusters[sw::kPlain].size()==1&&std::get<1>(Drawn(w,0,12).front())==1,"no extra work inside a cluster");
    // Cell order, as the preview rows drew: the lower cell first.
    std::vector<V> cells;Quad(cells,17,0,1,6,1);Quad(cells,1,0,1,20,2);
    sw::Options o;o.cell_order=true;
    const auto c=Build(cells,{},o);
    Check(c.ordered.count&&std::get<1>(Drawn(c,0,c.ordered.count).front())==2,"cell order kept");
}

void TestRuns(){
    std::vector<perf::WorldChunk> chunks;
    for(std::uint32_t i=0;i<100;++i){perf::Bounds b;b.Add({float(i),0,0});b.Add({float(i)+1,1,1});chunks.push_back({i*30,30,b});}
    const perf::Frustum all;  // invalid: everything is visible
    std::vector<sw::Run> runs;
    auto stats=sw::VisibleRuns(chunks,all,{90,0,0},{},runs);
    Check(stats.visible==100&&stats.vertices==3000&&runs.size()==7,"16 clusters to a run");
    Check(runs.front().first==80*30&&runs.back().first==0,"nearest run first");
    for(std::size_t i=1;i<runs.size();++i)Check(runs[i-1].distance<=runs[i].distance,"sorted by distance");
    sw::RunOptions cooked;cooked.near_first=false;
    (void)sw::VisibleRuns(chunks,all,{90,0,0},cooked,runs);
    Check(runs.front().first==0,"cooked order without sorting");
    // Holes: more runs than allowed close the smallest gaps, nothing visible is lost.
    std::vector<perf::WorldChunk> holes;std::uint32_t first=0;std::set<std::uint32_t> wanted;
    for(std::uint32_t i=0;i<60;++i){auto c=chunks[i];c.first=first;first+=c.count+30*(i%5+1);holes.push_back(c);wanted.insert(c.first);}
    sw::RunOptions few;few.max_draws=10;
    stats=sw::VisibleRuns(holes,all,{0,0,0},few,runs);
    Check(runs.size()==10&&stats.ranges==10,"draw limit");
    for(const auto at:wanted){bool drawn=false;for(const auto& r:runs)drawn=drawn||(at>=r.first&&at+30<=r.first+r.count);Check(drawn,"limit keeps every visible cluster");}
}

// Symmetric 90 degree view, column-major, 0<=z<=w.
perf::Mat4 View(const perf::Vec3& eye,float yaw){
    const float c=std::cos(yaw),s=std::sin(yaw),near_m=.05F,far_m=250;
    const perf::Vec3 right{c,0,s},up{0,1,0},back{-s,0,c};
    const auto dot=[&](const perf::Vec3& a){return a[0]*eye[0]+a[1]*eye[1]+a[2]*eye[2];};
    const float z=far_m/(near_m-far_m),w=near_m*far_m/(near_m-far_m);
    perf::Mat4 m{};
    for(unsigned a=0;a<3;++a){m[a*4]=right[a];m[a*4+1]=up[a];m[a*4+2]=z*back[a];m[a*4+3]=-back[a];}
    m[12]=-dot(right);m[13]=-dot(up);m[14]=-z*dot(back)+w;m[15]=dot(back);
    return m;
}

// Over many heads and draw caps: a face with a corner in the picture is drawn, none is drawn twice.
void TestNothingVisibleIsLost(){
    std::mt19937 random(16);
    const auto pick=[&](float low,float high){return low+(high-low)*float(random()%10000U)/9999.F;};
    std::vector<V> v;
    const std::uint32_t kinds[]{0,0,0,2,0x10000000U,0x80000000U};
    for(int i=0;i<4000;++i){
        const float size=i%40==0?12.F:.8F;  // some walls are longer than a cluster cell
        const P at{pick(-60,60),pick(-4,8),pick(-60,60)};P p[3];
        for(auto& q:p)q={at[0]+pick(-size,size),at[1]+pick(-size,size),at[2]+pick(-size,size)};
        Add(v,p[0],p[1],p[2],std::uint32_t(i),kinds[i%6]);
    }
    const auto w=Build(v);
    std::uint64_t shown=0,left_out=0;std::vector<sw::Run> runs;
    for(int head=0;head<40;++head){
        const perf::Vec3 eye{pick(-50,50),pick(0,3),pick(-50,50)};
        const auto view=View(eye,pick(-3.14F,3.14F));const auto frustum=perf::FrustumFromMatrix(view);
        sw::RunOptions options;options.max_draws=head%3?128:4;
        std::vector<int> drawn(w.indices.size(),0);
        for(auto i=0U;i<w.ordered.count;++i)++drawn[i];
        for(const auto& clusters:w.clusters){
            (void)sw::VisibleRuns(clusters,frustum,eye,options,runs);
            Check(runs.size()<=options.max_draws,"draw cap");
            for(const auto& r:runs)for(auto i=r.first;i<r.first+r.count;++i)++drawn[i];
        }
        for(std::size_t i=0;i<drawn.size();i+=3){
            Check(drawn[i]==drawn[i+1]&&drawn[i]==drawn[i+2]&&drawn[i]<=1,"whole triangles, each at most once");
            bool inside=false;
            for(unsigned k=0;k<3;++k){
                const auto& p=w.vertices[w.indices[i+k]].position;std::array<float,4> c{};
                for(unsigned a=0;a<4;++a)c[a]=view[a]*p[0]+view[4+a]*p[1]+view[8+a]*p[2]+view[12+a];
                inside=inside||(c[3]>0&&std::abs(c[0])<c[3]&&std::abs(c[1])<c[3]&&c[2]>0&&c[2]<c[3]);
            }
            if(inside){Check(drawn[i]==1,"a face in the picture is drawn");++shown;}
            left_out+=!drawn[i];
        }
    }
    Check(shown>1000&&left_out>1000,"the heads saw something and something was culled");
}
}  // namespace

int main(){
    try{
        TestClasses();TestContent();TestWeld();TestOnePlane();TestRuns();TestNothingVisibleIsLost();
        std::cout<<"STATIC_WORLD_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"STATIC_WORLD_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}
}
