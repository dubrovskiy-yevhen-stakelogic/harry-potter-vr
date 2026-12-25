#include "hpvr/quest_prop_motion.h"
#include <iostream>
#include <stdexcept>

namespace {
using namespace hpvr::quest::props;
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
bool Near(float a,float b){return std::abs(a-b)<.00001F;}
}
int main(){try{
    const Point start{0,.5F,0},landing{2,.18F,0};
    const auto clear=BuildEmissionPath(start,landing,[](const Point&,const Point&){return 1.0F;},[](const Point& p){return p;});
    Check(clear.front()==start&&clear.back()==landing,"clear arc preserves endpoints");
    Check(clear[8][1]>.9F,"clear arc has an upward flight");
    Check(SampleEmissionPath(clear,0)==start&&SampleEmissionPath(clear,1)==landing,"path interpolation preserves endpoints");
    unsigned sweeps=0;
    const auto wall=[&](const Point& from,const Point& to){
        ++sweeps;
        if(to[0]>.9F&&to[0]>from[0])return std::max(0.0F,(.9F-from[0])/(to[0]-from[0]));
        if(to[1]<.18F&&to[1]<from[1])return (.18F-from[1])/(to[1]-from[1]);
        return 1.0F;
    };
    const auto blocked=BuildEmissionPath(start,landing,wall,[](const Point& p){return Point{20,.18F,p[2]};});
    Check(sweeps==16,"path construction has bounded sweep count");
    for(const auto& p:blocked)Check(p[0]<=.90001F&&p[1]>=.17999F,"all blocked-arc samples remain on reachable side");
    Check(Near(blocked.back()[0],.9F)&&Near(blocked.back()[1],.18F),"blocked reward settles near wall");
    for(unsigned index=0;index<=100;++index)Check(SampleEmissionPath(blocked,float(index)/100)[0]<=.90001F,"interpolated path never crosses wall");
    // A wall met on the very last step of the arc; the bean still falls to the floor beside it.
    for(const float at:{1.99F,1.95F,1.9F,1.8F}){
        const auto late_wall=[&](const Point& from,const Point& to){
            if(to[0]>at&&to[0]>from[0])return std::max(0.0F,(at-from[0])/(to[0]-from[0]));
            return 1.0F;};
        const auto late=BuildEmissionPath(start,landing,late_wall,[](const Point& p){return Point{20,.18F,p[2]};});
        Check(Near(late.back()[0],at)&&Near(late.back()[1],.18F),"a wall on the last step does not hold the reward up");
        for(std::size_t i=1;i<late.size();++i)Check(late[i][0]<=at+.00001F&&late[i][0]>=late[i-1][0]-.00001F&&late[i][1]>=.17999F,"the late arc keeps to its side and never goes back");
    }
    {   // A ledge under the contact still catches it.
        const auto ledge=BuildEmissionPath(start,landing,[](const Point& from,const Point& to){
            if(to[0]>1.99F&&to[0]>from[0])return std::max(0.0F,(1.99F-from[0])/(to[0]-from[0]));
            if(to[1]<.186F&&to[0]==from[0]&&to[1]<from[1])return std::max(0.0F,(.186F-from[1])/(to[1]-from[1]));
            return 1.0F;},[](const Point& p){return Point{p[0],.18F,p[2]};});
        Check(ledge.back()[1]>=.1859F&&ledge.back()[1]<.1861F,"the last fall is swept too");
    }
    const auto stopped=BuildEmissionPath(start,landing,[](const Point&,const Point&){return 0.0F;},[](const Point& p){return p;});
    for(const auto& p:stopped)Check(p==start,"fully obstructed path remains accessible at source");
    std::cout<<"PROP_MOTION_TESTS=PASS\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
