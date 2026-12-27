#pragma once
#include "hpvr/quest_vr_settings.h"

namespace hpvr::quest {
inline constexpr int kLargestRenderScale=175;
// How large the eye images are, in percent of the recommended size. The picture fills them at scale 100 and above;
// a lower scale draws into a part of them and stays a live change.
// fixed: 1 follows the scale; 50..175 is one size for every scale, anything else the largest one.
inline int EyeAllocationPercent(int render_scale,int fixed){
    if(fixed==1)return std::clamp(render_scale,100,kLargestRenderScale);
    return fixed<50||fixed>kLargestRenderScale?kLargestRenderScale:fixed;
}
// New eye images cost a visible hitch. The menu steps through the scales, so they are made only after the wanted size
// has stood still; until then the picture is drawn as large as the present images allow. A size that failed is not tried again.
class EyeSizeKeeper {
public:
    static constexpr double kSettleMs=500;
    bool Due(unsigned current,unsigned wanted,double now_ms){
        if(wanted!=wanted_){wanted_=wanted;since_=now_ms;}
        return wanted!=current&&wanted!=failed_&&now_ms-since_>=kSettleMs;
    }
    void Failed(unsigned wanted){failed_=wanted;}
private:
    unsigned wanted_=0,failed_=0;
    double since_=0;
};
}
