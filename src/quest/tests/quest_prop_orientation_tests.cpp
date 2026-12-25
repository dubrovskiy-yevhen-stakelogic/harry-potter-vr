#include "hpvr/hp1_gesture.h"
#include "hpvr/hp1_gesture_c.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
namespace wand=hpvr::wand;
constexpr float kTau=6.28318530717958647692F;
constexpr std::uint32_t kPolyNotSolid=8;
using Point=std::array<float,3>;
Point SubtractVector(Point a,Point b){for(unsigned i=0;i<3;++i)a[i]-=b[i];return a;}
Point CrossVector(Point a,Point b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
bool NormalizeVector(Point p,Point* out){const float n=std::sqrt(p[0]*p[0]+p[1]*p[1]+p[2]*p[2]);if(!std::isfinite(n)||n<1e-5F)return false;for(auto& x:p)x/=n;*out=p;return true;}
struct GpuVertex{float position[3]{},texture_uv[2]{},lightmap_uv[2]{};std::uint32_t texture_layer=2,polygon_flags=0,has_lightmap=0,packed_light=0x234567;};
struct ChallengeProp{
 std::int32_t reference=0;std::string name;std::uint32_t first=0,count=3;Point minimum{},maximum{};
 bool cauldron=false;std::uint32_t animation_first=0,animation_frames=0,settled_first=0,settled_frames=0;
 bool cauldron_tip_valid=false;Point cauldron_mouth{},cauldron_direction{};
};
struct PreparedGeometry{
 bool prop_orientation_restored=false;
 std::vector<GpuVertex> vertices;std::vector<ChallengeProp> challenge_props;
 std::uint32_t map_vertices=0,fixture_vertices=0;
};
#include "../../../android/app/src/main/cpp/quest_prop_orientation_restore.inl"
void Check(bool b,const char* text){if(!b)throw std::runtime_error(text);}
void Near(Point a,Point b){for(unsigned i=0;i<3;++i)Check(std::abs(a[i]-b[i])<.00003F,"position mismatch");}
// The cook bakes the authored rotation; the load pass must not move anything.
PreparedGeometry Make(){
 PreparedGeometry g;g.map_vertices=3;g.fixture_vertices=15;
 for(unsigned i=0;i<18;++i){GpuVertex v;v.position[0]=float(i);v.position[1]=float(i%3)*.4F;v.position[2]=float(i%2);g.vertices.push_back(v);}
 ChallengeProp pot;pot.reference=1;pot.name="hprops.bronzecauldron";pot.cauldron=true;pot.first=3;pot.count=3;
 pot.animation_first=6;pot.animation_frames=2;pot.settled_first=12;pot.settled_frames=1;g.challenge_props.push_back(pot);
 ChallengeProp vase;vase.reference=2;vase.name="hprops.flipendovasebronze";vase.first=15;g.challenge_props.push_back(vase);
 return g;
}
void Tests(){
 auto g=Make();const auto before=g;const auto result=RestorePreparedPropOrientations(g);
 Check(result.valid,result.error);Check(result.props==1&&result.vertices==12,"wrong cauldron extent");
 Check(g.prop_orientation_restored,"pass not recorded");
 Check(std::memcmp(before.vertices.data(),g.vertices.data(),before.vertices.size()*sizeof(GpuVertex))==0,"cooked vertices moved at load");
 const auto again=RestorePreparedPropOrientations(g);Check(again.valid&&again.already_applied,"repeat guard missing");
 const auto reject=[](auto mutate){auto f=Make();mutate(f);const auto r=RestorePreparedPropOrientations(f);Check(!r.valid&&!f.prop_orientation_restored,"invalid input accepted");};
 reject([](auto& f){f.challenge_props[0].animation_frames=257;});
 reject([](auto& f){f.challenge_props[0].settled_frames=0;});
 reject([](auto& f){f.challenge_props[0].first=0;});
 reject([](auto& f){f.challenge_props[0].settled_first=16;});
 reject([](auto& f){f.challenge_props[0].cauldron=false;});
 reject([](auto& f){f.fixture_vertices=999999;});
 auto empty=Make();empty.challenge_props.clear();const auto r=RestorePreparedPropOrientations(empty);Check(r.valid&&r.props==0,"unaffected map rejected");
}
void TipTopologyTests(){
 PreparedGeometry geometry;geometry.prop_orientation_restored=true;
 ChallengeProp prop;prop.cauldron=true;prop.first=0;prop.count=6;prop.settled_first=6;prop.settled_frames=1;
 for(bool posed:{false,true})for(unsigned band=0;band<2;++band)for(Point p:std::array<Point,3>{{{-.3F,0,0},{.3F,0,0},{0,0,.3F}}}){
  p[1]=band?0.F:1.F;if(posed){p[0]+=band?0.F:2.F;p[1]=.5F;}
  GpuVertex v;std::copy(p.begin(),p.end(),v.position);geometry.vertices.push_back(v);
 }
 const auto tip=PreparedCauldronTip(geometry,prop);Check(tip.valid,"actual rim topology not found");Near(tip.mouth,{2,.5F,.1F});Near(tip.direction,{1,0,0});
 prop.settled_first=10;Check(!PreparedCauldronTip(geometry,prop).valid,"out-of-bounds settled topology accepted");prop.settled_first=6;
 geometry.vertices[6].position[0]=std::numeric_limits<float>::quiet_NaN();Check(!PreparedCauldronTip(geometry,prop).valid,"nonfinite rim accepted");
}
int main(){try{Tests();TipTopologyTests();std::cout<<"PASS: cooked prop orientation is left alone at load, cauldron ranges checked, actual rim topology, repeat guard, fail-closed inputs\n";}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
