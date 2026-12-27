// Pictures of every page of the VR menu, without game files, and what drawing them costs.
//   hpvr_quest_vr_menu_probe <output directory>
#include "hpvr/quest_frontend.h"
#include <chrono>
#include <fstream>
#include <iostream>
using namespace hpvr::quest;
int main(int argc,char** argv){
    if(argc!=2){std::cerr<<"usage: hpvr_quest_vr_menu_probe <output>\n";return 2;}
    const std::filesystem::path output(argv[1]);std::filesystem::create_directories(output);
    const auto now=[]{return std::chrono::steady_clock::now();};
    const auto ms=[](auto a,auto b){return std::chrono::duration<double,std::milli>(b-a).count();};
    const auto start=now();vrpanel::Background();
    std::cout<<"BACKGROUND_MS="<<ms(start,now())<<'\n';
    vrpanel::Image image;QuestFrontEnd f;f.saves=output/"saves"/"x";
    f.refresh_rates={0,72,80,90,120};f.screen=FrontScreen::Game;
    bool fits=true;
    const auto shot=[&](const std::string& name){
        image.Update(f.VrView());
        if(!image.fits){fits=false;std::cout<<"TEXT DOES NOT FIT: "<<name<<'\n';}
        std::ofstream out(output/(name+".ppm"),std::ios::binary);
        out<<"P6\n"<<vrpanel::kWidth<<' '<<vrpanel::kHeight<<"\n255\n";
        std::vector<char> rgb;rgb.reserve(image.pixels.size()*3);
        for(std::size_t i=0;i<image.pixels.size();++i){ // over a room of warm stone
            const auto p=image.pixels[i];const auto a=p>>24;
            const int block=((i/vrpanel::kWidth/90)+(i%vrpanel::kWidth/150))%2?96:120;
            const auto linear=[](float v){return std::pow(v/255,2.2F);}; // as the headset blends it
            for(int c=0;c<3;++c)rgb.push_back(static_cast<char>(std::lround(255*std::pow(std::min(1.F,
                linear(float(p>>(8*c)&255U))+linear(float(block-c*18))*(1-float(a)/255)),1/2.2F))));
        }
        out.write(rgb.data(),static_cast<std::streamsize>(rgb.size()));
    };
    f.ToggleVrMenu();
    for(unsigned page=0;page<vrmenu::kPageCount;++page){
        f.screen=FrontScreen::Vr;f.vr_page=static_cast<vrmenu::Page>(page);
        const auto rows=vrmenu::Rows(f.vr_page);
        for(f.selection=0;f.selection<rows.size();++f.selection)
            shot("page-"+std::to_string(page)+"-row-"+std::to_string(f.selection));
    }
    f.vr_page=vrmenu::Page::Graphics;f.selection=0;f.vr.render_scale=175;f.vr.ssr=0;f.vr_save_failed=true;shot("save-failed");f.vr_save_failed=false;
    f.vr_page=vrmenu::Page::Comfort;f.selection=1;f.vr.turning_mode=TurningMode::Smooth;shot("smooth-turning");
    f.vr_page=vrmenu::Page::Spells;f.selection=1;f.vr.voice_cast=f.vr.voice_hints=true;f.voice_status=6;f.vr.casting_mode=CastingMode::VisibleGesture;shot("voice-on");
    f.screen=FrontScreen::Controls;
    for(f.controls_page=0;f.controls_page<vrmenu::kHelpPageCount;++f.controls_page)shot("controls-"+std::to_string(f.controls_page));
    f.screen=FrontScreen::Debug;shot("debugger-empty");
    // Sample numbers for the layout, not measurements.
    f.performance.fps=89.9F;f.performance.frame_ms=11.1F;f.performance.cpu_ms=6.4F;f.performance.gpu_ms=8.9F;f.performance.copy_ms=.6F;
    f.performance.cpu_eye={1.4F,1.3F};f.performance.gpu_eye={4.2F,4.1F};f.performance.cpu_util=61;f.performance.gpu_util=84;
    f.performance.app_cpu_ms=7.2F;f.performance.app_gpu_ms=9.4F;f.performance.width=1680;f.performance.height=1760;
    shot("debugger");f.screen=FrontScreen::Game;f.debug_pinned=true;shot("debugger-pinned");
    // Cost: the whole panel, one step of the selection, one step of a number.
    f.screen=FrontScreen::Vr;f.vr_page=vrmenu::Page::Root;f.selection=0;
    double whole=0,step=0,number=0;std::size_t bytes=0;
    constexpr int kRuns=60;
    for(int i=0;i<kRuns;++i){image.pixels.clear();const auto a=now();image.Update(f.VrView());whole+=ms(a,now());}
    for(int i=0;i<kRuns;++i){f.selection=unsigned(i+1)%8;const auto a=now();const auto r=image.Update(f.VrView());step+=ms(a,now());
        bytes=0;for(const auto& q:r)bytes+=std::size_t(q.x1-q.x0)*std::size_t(q.y1-q.y0)*4;}
    f.vr_page=vrmenu::Page::Graphics;f.selection=0;image.Update(f.VrView());
    for(int i=0;i<kRuns;++i){f.vr.render_scale=50+5*(i%26);const auto a=now();image.Update(f.VrView());number+=ms(a,now());}
    // The pinned debugger: every number changes, drawn in the parts the game uses while playing.
    f.screen=FrontScreen::Game;image.Update(f.VrView());
    double second=0,frame=0;int frames=0;
    for(int i=0;i<kRuns;++i){
        const float n=float(i)*.1F;auto& p=f.performance;p.fps=80+n;p.frame_ms=11+n;p.cpu_util=60+n;p.gpu_util=70+n;p.app_cpu_ms=7+n;p.app_gpu_ms=9+n;
        p.cpu_ms=6+n;p.gpu_ms=8+n;p.cpu_eye={1+n,2+n};p.gpu_eye={3+n,4+n};p.copy_ms=.1F+n;
        do{const auto a=now();image.Update(f.VrView(),50000);const auto spent=ms(a,now());second+=spent;frame=std::max(frame,spent);++frames;}while(!image.complete);
    }
    std::cout<<"DEBUGGER_ALL_NUMBERS_MS="<<second/kRuns<<" FRAMES="<<double(frames)/kRuns<<" WORST_FRAME_MS="<<frame<<'\n';
    std::cout<<"WHOLE_MS="<<whole/kRuns<<" SELECTION_MS="<<step/kRuns<<" SELECTION_BYTES="<<bytes<<" NUMBER_MS="<<number/kRuns<<'\n';
    std::cout<<(fits?"VR_MENU=PASS\n":"VR_MENU=FAIL\n");
    return fits?0:1;
}
