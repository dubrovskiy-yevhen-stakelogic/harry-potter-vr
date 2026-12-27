#pragma once
// Live switches for speed tests and picture tests.
// PC developer build: environment variable HPVR_SW_<NAME>, read once per process; every value found is logged.
// Everywhere else a switch is its default, known at compile time.
#if defined(HPVR_PCVR)&&defined(HPVR_DEVELOPER_MAPS)
#define HPVR_PERF_SWITCH_LIVE 1
#include <cstdlib>
#include <android/log.h>
#include <string>

namespace hpvr::quest {
inline void PerfSwitchFrame(){}
class PerfSwitch {
public:
    explicit PerfSwitch(const char* name){
        std::string key="HPVR_SW_";
        for(const char* c=name;*c;++c)key+=*c>='a'&&*c<='z'?char(*c-'a'+'A'):*c;
        if(const char* text=std::getenv(key.c_str());text&&*text){
            set_=true;value_=std::atoi(text);
            __android_log_print(ANDROID_LOG_INFO,"HPVR.Quest","[hpvr.bench.switch] %s=%d",key.c_str(),value_);
        }
    }
    int operator()(int fallback)const{return set_?value_:fallback;}
private:
    int value_=0;bool set_=false;
};
#define HPVR_PERF_SWITCH_KEY(name) name
}
#define HPVR_PERF_SWITCH(name,fallback) ([]()->::hpvr::quest::PerfSwitch&{static ::hpvr::quest::PerfSwitch s(HPVR_PERF_SWITCH_KEY(name));return s;}()(fallback))
#else
namespace hpvr::quest {inline void PerfSwitchFrame(){}}
#define HPVR_PERF_SWITCH(name,fallback) (fallback)
#endif
