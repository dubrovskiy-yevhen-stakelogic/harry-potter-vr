// quest_eye_size.h: how large the eye images are and when they are made again.
#include "hpvr/quest_eye_size.h"

#include <cstdio>
#include <cstdlib>

using namespace hpvr::quest;

namespace {
void Check(bool ok,const char* text){
    if(!ok){std::fprintf(stderr,"FAILED: %s\n",text);std::exit(1);}
}
}

int main(){
    Check(EyeAllocationPercent(50,1)==100&&EyeAllocationPercent(100,1)==100,"a scale below 100 draws into a part of the images");
    Check(EyeAllocationPercent(140,1)==140&&EyeAllocationPercent(300,1)==175,"a scale above 100 gets images of its size");
    Check(EyeAllocationPercent(100,0)==175&&EyeAllocationPercent(50,175)==175&&EyeAllocationPercent(150,100)==100,"one fixed size");
    for(int scale=50;scale<=175;++scale){
        const unsigned allocated=VrRenderExtent(1680,EyeAllocationPercent(scale,1),4096);
        Check(VrRenderExtent(1680,scale,allocated)==VrRenderExtent(1680,scale,4096),"images made for a scale never reduce it");
    }
    EyeSizeKeeper keeper;
    Check(!keeper.Due(1680,1680,0)&&!keeper.Due(1680,1680,5000),"the right size stays");
    Check(!keeper.Due(1680,1848,5000)&&!keeper.Due(1680,2016,5400)&&!keeper.Due(1680,2016,5800),"steps through the menu wait");
    Check(keeper.Due(1680,2016,5900),"a settled size is made");
    Check(!keeper.Due(2016,2016,6000),"and is then the present one");
    Check(!keeper.Due(2016,1680,6100)&&keeper.Due(2016,1680,6600),"a smaller size too");
    keeper.Failed(2940);
    Check(!keeper.Due(1680,2940,7000)&&!keeper.Due(1680,2940,9000),"a failed size is not tried again");
    Check(!keeper.Due(1680,2016,9100)&&keeper.Due(1680,2016,9700),"another one is");
    std::puts("eye size: PASS");
}
