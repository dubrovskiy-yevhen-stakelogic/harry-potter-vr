// Preview-row draw culling: frustum, world runs, merge, torch cap,
// route sampling, and that culling never loses a triangle that shows.
// With an owned install root: the world runs of every preview map 6-28
// partition the BSP exactly and the culled draw never exceeds the full draw.
// Eye-relative sky (kEyeRelativeSkyFlag, rows 8/10 kMapGrounds) is never culled.
#include "hpvr/quest_perf_budget.h"
#include "hpvr/quest_view.h"
#include "hpvr/hp1_package_linker.h"
#include "hpvr/hp1_gesture_c.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <string>

namespace {
using namespace hpvr::quest;
unsigned checks=0;
void Check(bool ok,const char* what){++checks;if(!ok)throw std::runtime_error(what);}
struct V { float position[3]; };

Matrix4 View(const perf::Vec3& eye,float yaw){
    ViewPose pose;pose.position=eye;pose.orientation={0,std::sin(yaw*.5F),0,std::cos(yaw*.5F)};
    const ViewFov fov{-.87F,.87F,-.87F,.78F};
    Matrix4 m{};if(!BuildViewProjection(pose,fov,0,.05F,250,&m))throw std::runtime_error("view");
    return m;
}

void TestFrustum(){
    const auto f=perf::FrustumFromMatrix(View({0,0,0},0));  // looking down -Z
    Check(f.valid,"frustum from a view projection");
    Check(perf::Visible(f,perf::Sphere{{0,0,-5},.5F}),"ahead is visible");
    Check(!perf::Visible(f,perf::Sphere{{0,0,5},.5F}),"behind is culled");
    Check(perf::Visible(f,perf::Sphere{{0,0,.3F},.5F}),"a sphere around the eye is visible");
    Check(!perf::Visible(f,perf::Sphere{{0,0,-300},1}),"past the 250 m far plane is culled");
    Check(!perf::Visible(f,perf::Sphere{{-50,0,-5},1}),"far left is culled");
    perf::Bounds b;b.Add({-1,-1,-10});b.Add({1,1,-9});
    Check(perf::Visible(f,b),"box ahead is visible");
    perf::Bounds behind;behind.Add({-1,-1,9});behind.Add({1,1,10});
    Check(!perf::Visible(f,behind),"box behind is culled");
    perf::Bounds straddle;straddle.Add({-100,-1,-2});straddle.Add({100,1,2});
    Check(perf::Visible(f,straddle),"box straddling the eye is visible");
    Check(perf::Visible(perf::Frustum{},behind)&&perf::Visible(f,perf::Bounds{})&&perf::Visible(f,perf::Sphere{}),
          "invalid frustum or bounds never cull");
    const auto turned=perf::FrustumFromMatrix(View({0,0,0},3.14159265F));
    Check(perf::Visible(turned,behind)&&!perf::Visible(turned,b),"yaw turns the frustum");
    // Model transform: a sphere at the origin moved 5 m ahead.
    const Matrix4 ahead{1,0,0,0,0,1,0,0,0,0,1,0,0,0,-5,1};
    Check(perf::Visible(f,perf::TransformSphere(ahead,{{0,0,0},.2F}))&&!perf::Visible(f,perf::Sphere{{0,0,5},.2F}),"model translation");
    const Matrix4 scaled{3,0,0,0,0,3,0,0,0,0,3,0,0,0,0,1};
    Check(std::abs(perf::TransformSphere(scaled,{{0,0,0},1}).radius-3)<1e-5F,"model scale grows the radius");
}

void TestChunks(){
    std::vector<V> v;
    // Two rooms 40 m apart, 600 triangles each, then 10 back in the first room.
    const auto tri=[&](float x,float z){v.push_back({{x,0,z}});v.push_back({{x+.5F,0,z}});v.push_back({{x,1,z}});};
    for(int i=0;i<600;++i)tri(float(i%10)*.5F,-10-float(i/100));
    for(int i=0;i<600;++i)tri(40+float(i%10)*.5F,-10-float(i/100));
    for(int i=0;i<10;++i)tri(float(i)*.5F,-10);
    const auto n=std::uint32_t(v.size());
    const auto chunks=perf::BuildWorldChunks(std::span<const V>(v),n);
    Check(!chunks.empty()&&chunks.front().first==0,"chunks start at 0");
    std::uint32_t next=0;for(const auto& c:chunks){Check(c.first==next&&c.count%3==0&&c.count,"chunks are contiguous whole triangles");next+=c.count;
        Check(c.count/3<=perf::ChunkOptions{}.max_triangles&&c.bounds.extent()<=perf::ChunkOptions{}.max_extent_m,"chunk limits");}
    Check(next==n,"chunks cover the world exactly");
    Check(chunks.size()>=4,"the jump between rooms and the triangle cap split runs");
    Check(perf::BuildWorldChunks(std::span<const V>(v),n+3).empty()&&perf::BuildWorldChunks(std::span<const V>(v),4).empty(),"bad counts rejected");
    // Standing in room one looking at it: room two is culled, the late room-one run is drawn.
    std::vector<perf::DrawRange> ranges;
    const auto f=perf::FrustumFromMatrix(View({2,.5F,0},0));
    const auto stats=perf::VisibleWorldRanges(chunks,f,{2,.5F,0},ranges);
    std::uint64_t room_two=0;for(const auto& r:ranges)for(auto i=r.first;i<r.first+r.count;++i)room_two+=v[i].position[0]>=40;
    Check(room_two==0&&stats.vertices>=600*3&&stats.vertices<n,"room two is culled, room one drawn");
    Check(ranges.size()==2,"room one's two runs stay separate draws");
    // Facing away: nothing.
    (void)perf::VisibleWorldRanges(chunks,perf::FrustumFromMatrix(View({2,.5F,0},3.14159265F)),{2,.5F,0},ranges);
    Check(ranges.empty(),"nothing behind the eye is drawn");
    // Clusters: interleaved rooms regroup by cell; mirrors are left out.
    std::vector<V> mixed;
    for(int i=0;i<400;++i){const float x=(i%2)?40.F:0.F;mixed.push_back({{x,0,-10}});mixed.push_back({{x+.5F,0,-10}});mixed.push_back({{x,1,-10}});}
    const std::vector<std::pair<unsigned,unsigned>> mirror{{30,6}};
    const auto clusters=perf::BuildWorldClusters(std::span<const V>(mixed),std::uint32_t(mixed.size()),mirror);
    Check(clusters.indices.size()==mixed.size()-6,"every triangle but the mirror's is indexed once");
    std::vector<int> seen(mixed.size(),0);for(const auto i:clusters.indices)++seen[i];
    bool once=true;for(std::size_t i=0;i<seen.size();++i)once=once&&(seen[i]==((i>=30&&i<36)?0:1));
    Check(once,"cluster indices are a permutation of the non-mirror world");
    Check(clusters.chunks.size()==2&&clusters.chunks[0].count==597&&clusters.chunks[1].count==597,"two cells, one cluster each");
    (void)perf::VisibleWorldRanges(clusters.chunks,perf::FrustumFromMatrix(View({0,.5F,0},0)),{0,.5F,0},ranges);
    Check(ranges.size()==1&&ranges[0].count==597,"one indexed draw for the room in view");
    // Range cap merges the smallest gaps.
    std::vector<perf::WorldChunk> many;
    for(std::uint32_t i=0;i<100;++i){perf::WorldChunk c{i*30,3,{}};c.bounds.Add({0,0,-5});c.bounds.Add({1,1,-4});
        if(i%2==0||i==51)many.push_back(c);}  // gaps of 57 vertices, one of 27 around 51
    perf::VisibleWorldRanges(many,f,{0,0,0},ranges,10);
    Check(ranges.size()==10,"at most max_ranges draws");
    std::uint64_t covered=0;for(const auto& r:ranges)covered+=r.count;
    Check(ranges.front().first==0&&ranges.back().first+ranges.back().count==98*30+3&&covered>=many.size()*3,"merged ranges cover every visible run");
    // Mirrors: their ranges are cut out.
    ranges={{0,30},{60,30}};
    const std::vector<std::pair<unsigned,unsigned>> skip{{3,6},{25,40}};
    perf::SubtractRanges(ranges,skip);
    Check(ranges.size()==3&&ranges[0].first==0&&ranges[0].count==3&&ranges[1].first==9&&ranges[1].count==16&&
          ranges[2].first==65&&ranges[2].count==25,"mirror skip ranges are subtracted");
    // Far detail.
    perf::Bounds tiny;tiny.Add({0,0,-1000});tiny.Add({.1F,.1F,-1000});
    perf::Bounds near_box;near_box.Add({0,0,-10});near_box.Add({.1F,.1F,-10});
    Check(perf::Negligible(tiny,{0,0,0})&&!perf::Negligible(near_box,{0,0,0}),"sub-pixel far runs are skipped");
}

// The kMapGrounds rows (8 Lev2_HogFront_2, 10 Lev2_HogFront_3) cook
// their 36 sky vertices sky-local near the origin and hogwarts.vert draws them
// at in_position+eye. Culling them at the cooked position lost the sky once
// Harry walked away from PlayerStart and looked away from the origin.
struct FV { float position[3]; std::uint32_t polygon_flags; };
constexpr std::uint32_t kSkyFirst=600,kSkyEnd=636;  // the sky triangles' cooked vertex range below
std::uint64_t SkyVerticesDrawn(const perf::WorldClusters& clusters,const std::vector<perf::DrawRange>& ranges){
    std::uint64_t n=0;
    for(const auto& r:ranges)for(auto i=r.first;i<r.first+r.count;++i)n+=clusters.indices[i]>=kSkyFirst&&clusters.indices[i]<kSkyEnd;
    return n;
}
void TestEyeRelativeSky(){
    std::vector<FV> v;
    const auto tri=[&](float x,float y,float z,std::uint32_t flags){
        v.push_back({{x,y,z},flags});v.push_back({{x+.5F,y,z},flags});v.push_back({{x,y+1,z},flags});};
    for(int i=0;i<200;++i)tri(-52+float(i%10)*.5F,4,-18-float(i/10)*.5F,0);  // the far route room on map 8
    // 12 sky triangles (36 vertices) in sky-local coordinates around the origin, mid cook order;
    // one carries the flag on a single vertex (the shader tests per vertex).
    for(int i=0;i<12;++i)tri(float(i%3)-1,float(i/3)-1,-1,i==11?0U:perf::kEyeRelativeSkyFlag|1U);
    v[v.size()-1].polygon_flags|=perf::kEyeRelativeSkyFlag;
    for(int i=0;i<200;++i)tri(float(i%10)*.5F,0,-10-float(i/10)*.5F,0);  // a room near PlayerStart
    const auto n=std::uint32_t(v.size());
    const auto clusters=perf::BuildWorldClusters(std::span<const FV>(v),n);
    Check(!clusters.chunks.empty()&&clusters.chunks.front().always&&clusters.chunks.front().first==0&&clusters.chunks.front().count==36,
          "sky triangles form the first, always-drawn cluster");
    Check(!clusters.chunks.front().bounds.valid(),"the sky cluster has no cooked-position bounds");
    for(std::uint32_t i=0;i<36;++i)Check(clusters.indices[i]==kSkyFirst+i,"sky keeps its cook order");
    std::size_t always=0;for(const auto& c:clusters.chunks)always+=c.always;
    Check(always==1&&clusters.indices.size()==n,"only the sky is always drawn; every triangle indexed once");
    // Harry at the far end of the map 8 route, every head yaw: the sky is always drawn.
    std::vector<perf::DrawRange> ranges;
    const perf::Vec3 far_eye{-51.9F,4.2F+.9F,-17.5F};
    bool some_culled=false;
    for(int k=0;k<8;++k){
        const auto f=perf::FrustumFromMatrix(View(far_eye,float(k)*.785398F));
        const auto stats=perf::VisibleWorldRanges(clusters.chunks,f,far_eye,ranges);
        Check(SkyVerticesDrawn(clusters,ranges)==36,"eye-relative sky is drawn at every yaw away from the origin");
        some_culled=some_culled||stats.vertices<n;
        // Range cap at its tightest: the sky survives the gap merge.
        (void)perf::VisibleWorldRanges(clusters.chunks,f,far_eye,ranges,1);
        Check(SkyVerticesDrawn(clusters,ranges)==36&&ranges.size()<=1,"sky survives the draw cap");
    }
    Check(some_culled,"the rest of the world is still culled");
    // Sub-pixel far skip: 1 km from the cooked sky position, still drawn.
    const perf::Vec3 very_far{1000,0,1000};
    (void)perf::VisibleWorldRanges(clusters.chunks,perf::FrustumFromMatrix(View(very_far,0)),very_far,ranges);
    Check(SkyVerticesDrawn(clusters,ranges)==36,"sky is never sub-pixel skipped");
    // Without the flag the same triangles are culled at their cooked position when looking away from
    // the origin.
    std::vector<V> plain;plain.reserve(v.size());for(const auto& x:v)plain.push_back({{x.position[0],x.position[1],x.position[2]}});
    const auto unflagged=perf::BuildWorldClusters(std::span<const V>(plain),n);
    bool lost=false;
    for(int k=0;k<8;++k){
        (void)perf::VisibleWorldRanges(unflagged.chunks,perf::FrustumFromMatrix(View(far_eye,float(k)*.785398F)),far_eye,ranges);
        lost=lost||SkyVerticesDrawn(unflagged,ranges)<36;
    }
    Check(lost,"cooked-position culling would drop the sky (the bug the always cluster fixes)");
    // Mirrors still win over the sky flag.
    const std::vector<std::pair<unsigned,unsigned>> mirror{{600,3}};
    const auto mirrored=perf::BuildWorldClusters(std::span<const FV>(v),n,mirror);
    Check(mirrored.chunks.front().always&&mirrored.chunks.front().count==33&&mirrored.indices.size()==n-3,"mirror ranges are left out of the sky cluster");
}

void TestTorches(){
    std::vector<perf::Vec3> p;std::vector<float> s;
    for(int i=0;i<60;++i){p.push_back({float(i),0,0});s.push_back(1);}
    p.push_back({.5F,0,0});s.push_back(.2F);  // a candle: never a torch
    std::vector<std::uint32_t> keep;
    const auto dropped=perf::SelectTorchFlames(p,s,{0,0,0},8,32,keep);
    Check(keep.size()==8&&dropped==33-8,"cap keeps 8 of the 33 torches within 32 m");
    for(std::uint32_t i=0;i<8;++i)Check(keep[i]==i,"nearest first, cooked order");
    const auto capped=perf::SelectTorchFlames(p,s,{50,0,0},32,32,keep);
    Check(keep.size()==32&&keep.front()==28&&keep.back()==59&&capped==42-32,"distance cull, then the nearest 32");
    Check(perf::SelectTorchFlames(p,std::vector<float>{},{0,0,0},8,32,keep)==0&&keep.empty(),"mismatched spans draw nothing");
    Check(perf::kTorchVerticesPerFlame==60,"10 quads of 6 vertices per torch");
}

void TestRoute(){
    const std::vector<perf::Vec3> pts{{0,0,0},{10,0,0},{10,0,0},{10,0,3}};
    const auto s=perf::SampleRoute(pts,4);
    Check(s.size()==1+2+1+1+1&&s.front()==pts.front()&&s.back()==pts.back(),"samples every 4 m with both ends");
    Check(perf::SampleRoute(std::vector<perf::Vec3>{}).empty(),"empty route");
}

void TestRows(){
    for(unsigned id=0;id<=5;++id)Check(!perf::UsesPreviewDrawCulling(id),"maps 0-5 never cull");
    for(unsigned id=6;id<=28;++id)Check(perf::UsesPreviewDrawCulling(id),"preview rows 6-28 cull");
    Check(perf::kQuestDrawReductions,"the host and Android builds are the Quest build");
    for(unsigned id=0;id<=28;++id)Check(perf::RendererCullsRow(id)==(id>=6)&&!perf::RendererCullsRow(id,false),
        "the PCVR build never culls, so PCVR visuals stay unchanged");
}

// What the renderer promises, over many rooms, heads and draw caps: a triangle that shows in the picture is
// drawn, none is drawn twice, mirror surfaces stay out and the eye-relative sky stays in.
void TestNothingVisibleIsLost(){
    std::mt19937 random(16);
    const auto pick=[&](float low,float high){return low+(high-low)*float(random()%10000U)/9999.F;};
    std::uint64_t shown=0,left_out=0;
    for(int room=0;room<6;++room){
        std::vector<FV> v;
        for(int i=0;i<3000;++i){
            const std::uint32_t flags=i%250==0?perf::kEyeRelativeSkyFlag:0U;
            const float size=i%40==0?12.F:.8F;  // some walls are longer than a cluster cell
            const perf::Vec3 at{pick(-60,60),pick(-4,8),pick(-60,60)};
            for(int k=0;k<3;++k)v.push_back({{at[0]+pick(-size,size),at[1]+pick(-size,size),at[2]+pick(-size,size)},flags});
        }
        const auto n=std::uint32_t(v.size());
        const std::vector<std::pair<unsigned,unsigned>> mirror{{300,60},{6000,3}};
        const auto in_mirror=[&](std::uint32_t i){return (i>=300&&i<360)||(i>=6000&&i<6003);};
        const auto clusters=perf::BuildWorldClusters(std::span<const FV>(v),n,mirror);
        for(int head=0;head<12;++head){
            const perf::Vec3 eye{pick(-50,50),pick(0,3),pick(-50,50)};
            const auto view=View(eye,pick(-3.14F,3.14F));
            std::vector<perf::DrawRange> ranges;
            // No far skip here: it may drop what is smaller than a pixel.
            const auto stats=perf::VisibleWorldRanges(clusters.chunks,perf::FrustumFromMatrix(view),eye,ranges,head%3?perf::kMaximumWorldDraws:3,0);
            std::vector<int> drawn(n,0);
            for(const auto& r:ranges)for(auto i=r.first;i<r.first+r.count;++i)++drawn[clusters.indices[i]];
            Check(ranges.size()<=(head%3?perf::kMaximumWorldDraws:3)&&stats.vertices<=n,"draw cap");
            for(std::uint32_t i=0;i<n;i+=3){
                Check(drawn[i]==drawn[i+1]&&drawn[i]==drawn[i+2]&&drawn[i]<=1,"whole triangles, each at most once");
                if(in_mirror(i)){Check(!drawn[i],"a mirror surface is not part of the world draw");continue;}
                if(v[i].polygon_flags){Check(drawn[i]==1,"the sky is always drawn");continue;}
                bool inside=false;
                for(unsigned k=0;k<3;++k){
                    const auto& p=v[i+k].position;std::array<float,4> c{};
                    for(unsigned a=0;a<4;++a)c[a]=view[a]*p[0]+view[4+a]*p[1]+view[8+a]*p[2]+view[12+a];
                    inside=inside||(c[3]>0&&std::abs(c[0])<c[3]&&std::abs(c[1])<c[3]&&c[2]>0&&c[2]<c[3]);
                }
                if(inside){Check(drawn[i]==1,"a triangle in the picture is drawn");++shown;}
                left_out+=!drawn[i];
            }
        }
    }
    Check(shown>1000&&left_out>1000,"the rooms show something and hide something");
}

// The one contract that no compiler sees: the shader moves vertices with this flag to the eye.
void TestSkyFlagInShader(){
    std::ifstream vertex(std::filesystem::path(__FILE__).parent_path()/"../../../android/app/src/main/cpp/shaders/hogwarts.vert");
    Check(vertex.good(),"vertex shader source available");
    std::string shader{std::istreambuf_iterator<char>(vertex),{}};
    std::ranges::transform(shader,shader.begin(),[](unsigned char c){return char(std::tolower(c));});
    static_assert(perf::kEyeRelativeSkyFlag==0x08000000U);
    Check(shader.find("0x08000000u")!=std::string::npos,"hogwarts.vert knows the sky flag");
}

void TestOwned(const std::filesystem::path& root){
    for(unsigned id=6;id<=28;++id){
        const auto* row=FindQuestMap(id);
        const auto bsp=hpvr::wand::build_hp1_textured_bsp_scene(root,root/row->package_path,.02F,HPVR_HP1_BSP_MAX_SLICE_TRIANGLES);
        Check(bsp.status==hpvr::wand::Hp1ProfileStatus::ok&&!bsp.vertices.empty(),"owned preview BSP builds");
        std::vector<V> v;v.reserve(bsp.vertices.size());
        for(const auto& s:bsp.vertices)v.push_back({{s.position_m.x,s.position_m.y,s.position_m.z}});
        const auto n=std::uint32_t(v.size());
        const auto clusters=perf::BuildWorldClusters(std::span<const V>(v),n);
        const auto& chunks=clusters.chunks;
        std::uint32_t next=0;for(const auto& c:chunks){Check(c.first==next,"owned clusters are contiguous in the index buffer");next+=c.count;}
        Check(next==n&&clusters.indices.size()==n,"owned clusters index the whole world");
        perf::Bounds all;for(const auto& c:chunks)all.Merge(c.bounds);
        std::uint64_t worst=0;std::size_t worst_ranges=0;
        std::vector<perf::DrawRange> ranges;
        for(int k=0;k<8;++k){
            const auto eye=all.center();
            const auto stats=perf::VisibleWorldRanges(chunks,perf::FrustumFromMatrix(View(eye,float(k)*.785398F)),eye,ranges);
            Check(stats.vertices<=n&&stats.ranges<=perf::kMaximumWorldDraws,"culled world never exceeds the full draw or 48 draws");
            worst=std::max(worst,stats.vertices);worst_ranges=std::max(worst_ranges,stats.ranges);
        }
        std::cout<<"PERF_OWNED_WORLD map="<<id<<" triangles="<<n/3<<" clusters="<<chunks.size()
                  <<" worst_center_triangles="<<worst/3<<" worst_ranges="<<worst_ranges<<'\n';
    }
}
}  // namespace

int main(int argc,char** argv){
    try{
        TestFrustum();TestChunks();TestEyeRelativeSky();TestTorches();TestRoute();TestRows();TestNothingVisibleIsLost();TestSkyFlagInShader();
        if(argc==2)TestOwned(argv[1]);
        std::cout<<"PERF_BUDGET_TESTS=PASS checks="<<checks<<'\n';
        return 0;
    }catch(const std::exception& e){std::cerr<<"PERF_BUDGET_TESTS=FAIL "<<e.what()<<" after "<<checks<<" checks\n";return 1;}
}
