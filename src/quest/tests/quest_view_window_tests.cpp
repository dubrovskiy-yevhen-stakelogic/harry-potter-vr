// The culling of the mirror captures and of the sky passes must never drop a visible point.
#include "hpvr/quest_view_window.h"

#include <cmath>
#include <iostream>
#include <random>
#include <stdexcept>

using namespace hpvr::quest;
using view_window::Mat4;
using view_window::Vec3;

namespace {
void Check(bool ok,const char* text){if(!ok)throw std::runtime_error(text);}
std::mt19937 random_bits(7);
float Random(float low,float high){return std::uniform_real_distribution<float>(low,high)(random_bits);}

Mat4 Multiply(const Mat4& a,const Mat4& b){
    Mat4 r{};
    for(unsigned c=0;c<4;++c)for(unsigned row=0;row<4;++row)for(unsigned k=0;k<4;++k)r[c*4+row]+=a[k*4+row]*b[c*4+k];
    return r;
}
// Asymmetric eye frustum, 0<=z<=w, looking along -z, then yaw and pitch.
Mat4 Camera(const Vec3& eye,float yaw,float pitch){
    const float left=-1.19F,right=.93F,bottom=-1.28F,top=1.0F,near_m=.05F,far_m=250;
    Mat4 p{};
    p[0]=2/(right-left);p[8]=(right+left)/(right-left);p[5]=2/(top-bottom);p[9]=(top+bottom)/(top-bottom);
    p[10]=-far_m/(far_m-near_m);p[11]=-1;p[14]=-far_m*near_m/(far_m-near_m);
    const float cy=std::cos(yaw),sy=std::sin(yaw),cp=std::cos(pitch),sp=std::sin(pitch);
    const Mat4 turn{cy,0,sy,0, 0,1,0,0, -sy,0,cy,0, 0,0,0,1};
    const Mat4 nod{1,0,0,0, 0,cp,sp,0, 0,-sp,cp,0, 0,0,0,1};
    Mat4 move{1,0,0,0,0,1,0,0,0,0,1,0,-eye[0],-eye[1],-eye[2],1};
    return Multiply(p,Multiply(nod,Multiply(turn,move)));
}
std::array<float,4> Clip(const Mat4& m,const Vec3& p){
    std::array<float,4> r{};
    for(unsigned i=0;i<4;++i)r[i]=m[i]*p[0]+m[4+i]*p[1]+m[8+i]*p[2]+m[12+i];
    return r;
}
Vec3 Point(float size){return {Random(-size,size),Random(-size,size),Random(-size,size)};}

void TestTriangleRect(){
    unsigned inside=0,cut=0,empty=0,boxed=0;
    for(unsigned round=0;round<20000;++round){
        const auto camera=Camera(Point(4),Random(-3.2F,3.2F),Random(-1.4F,1.4F));
        const float size=Random(.1F,12);
        const Vec3 at=Point(10);view_window::Triangle t{};
        for(auto& corner:t){corner=Point(size);for(unsigned a=0;a<3;++a)corner[a]+=at[a];}
        const auto rect=view_window::TriangleRect(camera,t);
        const auto pixels=view_window::ToPixels(rect,1680,1760,0);
        view_window::Bounds box;for(const auto& corner:t)box.Add(corner);
        const auto around=view_window::BoundsRect(camera,box);
        if(around.x0>-1||around.x1<1||around.y0>-1||around.y1<1)++boxed;
        Check(rect.empty()||(around.x0<=rect.x0+1e-5F&&around.x1>=rect.x1-1e-5F&&around.y0<=rect.y0+1e-5F&&around.y1>=rect.y1-1e-5F),
            "the rectangle of a box holds that of a triangle in it");
        if(rect.empty())++empty;
        else if(rect.x0>-1||rect.x1<1||rect.y0>-1||rect.y1<1)++cut;
        for(unsigned sample=0;sample<200;++sample){
            float u=Random(0,1),v=Random(0,1);if(u+v>1){u=1-u;v=1-v;}
            Vec3 p{};for(unsigned a=0;a<3;++a)p[a]=t[0][a]+u*(t[1][a]-t[0][a])+v*(t[2][a]-t[0][a]);
            const auto c=Clip(camera,p);
            if(c[3]<=0||c[2]<0||c[2]>c[3]||std::abs(c[0])>=c[3]||std::abs(c[1])>=c[3])continue;
            ++inside;
            const float x=c[0]/c[3],y=c[1]/c[3];
            Check(x>=rect.x0&&x<=rect.x1&&y>=rect.y0&&y<=rect.y1,"a visible point of the triangle lies in its rectangle");
            const int px=static_cast<int>((x+1)*.5F*1680),py=static_cast<int>((1-y)*.5F*1760);
            Check(px>=pixels.x0&&px<pixels.x1&&py>=pixels.y0&&py<pixels.y1,"and in its pixels");
        }
    }
    Check(inside>200000&&cut>1000&&empty>1000&&boxed>1000,"the samples cover visible, cut and hidden triangles");
}

void TestPixelSet(){
    for(unsigned round=0;round<20000;++round){
        view_window::PixelSet set;std::vector<view_window::Pixels> added;
        const auto count=static_cast<unsigned>(Random(0,14));
        for(unsigned i=0;i<count;++i){
            const int x=static_cast<int>(Random(0,900)),y=static_cast<int>(Random(0,900));
            added.push_back({x,y,x+static_cast<int>(Random(0,200)),y+static_cast<int>(Random(0,200))});
            set.Add(added.back());
        }
        const auto view=set.view();
        for(const auto& p:added)if(!p.empty())Check(set.Covers(p),"what was added is covered");
        Check(!set.Covers({-1,-1,2000,2000}),"what was not is not");
        Check(view.size()<=view_window::PixelSet::kMaximum,"few rectangles");
        for(std::size_t i=0;i<view.size();++i)for(std::size_t j=i+1;j<view.size();++j)Check(!view[i].overlaps(view[j]),"no pixel twice");
        for(const auto& p:added)if(!p.empty())Check(std::ranges::any_of(view,[&](const auto& r){
            return r.x0<=p.x0&&r.y0<=p.y0&&r.x1>=p.x1&&r.y1>=p.y1;}),"every opening is covered");
    }
}

void TestMirrorView(){
    unsigned seen=0,dropped=0;
    for(unsigned round=0;round<4000;++round){
        const Vec3 eye=Point(6);
        const auto camera=Camera(eye,Random(-3.2F,3.2F),Random(-1.2F,1.2F));
        Vec3 n=Point(1);const float length=std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(length<.1F)continue;
        for(auto& v:n)v/=length;
        const Vec3 on=Point(8);std::array<float,4> plane{n[0],n[1],n[2],-(n[0]*on[0]+n[1]*on[1]+n[2]*on[2])};
        if(plane[0]*eye[0]+plane[1]*eye[1]+plane[2]*eye[2]+plane[3]<0)for(auto& v:plane)v=-v;
        view_window::Rect cut{Random(-1,.8F),Random(-1,.8F),0,0};
        cut.x1=std::min(1.0F,cut.x0+Random(.05F,1));cut.y1=std::min(1.0F,cut.y0+Random(.05F,1));
        const Vec3 offset=Point(20);
        const auto view=view_window::MirrorViewOf(camera,plane,cut);
        const auto moved=view_window::Moved(view,offset);
        Check(view.valid,"a usable view");
        for(unsigned sample=0;sample<400;++sample){
            const Vec3 p=Point(25);
            const float side=plane[0]*p[0]+plane[1]*p[1]+plane[2]*p[2]+plane[3];
            Vec3 mirrored{},source{};
            for(unsigned a=0;a<3;++a){mirrored[a]=p[a]-2*side*plane[a];source[a]=p[a]-offset[a];}
            const auto c=Clip(camera,mirrored);
            const bool visible=side>=.005F&&c[3]>0&&c[2]>=0&&c[2]<=c[3]&&c[0]>=cut.x0*c[3]&&c[0]<=cut.x1*c[3]&&c[1]>=cut.y0*c[3]&&c[1]<=cut.y1*c[3];
            view_window::Bounds box,source_box;
            for(unsigned k=0;k<2;++k){const auto e=Point(.5F);Vec3 a=p,b=source;for(unsigned axis=0;axis<3;++axis){a[axis]+=e[axis];b[axis]+=e[axis];}box.Add(a);source_box.Add(b);}
            box.Add(p);source_box.Add(source);
            const bool kept=view_window::Visible(view,box);
            if(visible){
                ++seen;
                Check(kept&&view_window::Visible(moved,source_box),"the box of a reflected point stays");
                Check(view_window::Visible(view,perf::Sphere{p,0}),"and its sphere");
            }else if(!kept)++dropped;
        }
    }
    Check(seen>5000&&dropped>500000,"the samples cover both sides");
}

void TestClusters(){
    std::vector<view_window::Cluster> clusters;
    for(unsigned i=0;i<10;++i){
        view_window::Cluster c;c.first=i*300;c.count=300;
        c.bounds.Add({float(i)*10,0,0});c.bounds.Add({float(i)*10+1,1,1});clusters.push_back(c);
    }
    view_window::MirrorView view;view.valid=true;
    for(auto& p:view.planes)p={0,0,0,1};
    view.planes[0]={1,0,0,-35};view.planes[1]={-1,0,0,65};
    std::vector<perf::DrawRange> out;
    view_window::VisibleClusters(clusters,view,out);
    Check(out.size()==1&&out[0].first==1200&&out[0].count==900,"neighbours join into one range");
    clusters.erase(clusters.begin()+5);
    view_window::VisibleClusters(clusters,view,out);
    Check(out.size()==2&&out[0].count==300&&out[1].first==1800,"a long gap splits");
    view_window::VisibleClusters(clusters,view,out,300);
    Check(out.size()==1&&out[0].count==900,"a short gap is drawn through");
}
}

int main(){
    try{TestTriangleRect();TestPixelSet();TestMirrorView();TestClusters();}
    catch(const std::exception& error){std::cerr<<"FAIL: "<<error.what()<<'\n';return 1;}
    std::cout<<"quest view window tests passed\n";return 0;
}
