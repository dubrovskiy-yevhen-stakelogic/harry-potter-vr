#pragma once
// The VR menu as a test drives it: choose a row, then press with everything let go before.
#include "hpvr/quest_frontend.h"
#include <stdexcept>
namespace hpvr::quest::vrmenu_test {
inline void SelectRow(QuestFrontEnd& front,vrmenu::Row row){
    for(unsigned page=0;page<vrmenu::kPageCount;++page){
        const auto rows=vrmenu::Rows(static_cast<vrmenu::Page>(page));
        const auto found=std::ranges::find(rows,row);
        if(found==rows.end())continue;
        front.screen=FrontScreen::Vr;front.vr_page=static_cast<vrmenu::Page>(page);
        front.selection=static_cast<unsigned>(found-rows.begin());return;
    }
    throw std::runtime_error("no page shows this setting");
}
inline vrmenu::Row SelectedRow(const QuestFrontEnd& front){return vrmenu::Rows(front.vr_page)[front.selection];}
inline FrontAction Press(QuestFrontEnd& front,const vrmenu::Input& input){front.VrInput({});return front.VrInput(input);}
inline FrontAction A(QuestFrontEnd& front){return Press(front,{.a=true});}
inline FrontAction B(QuestFrontEnd& front){return Press(front,{.b=true});}
inline FrontAction Next(QuestFrontEnd& front){return Press(front,{.right_trigger=1});}
inline FrontAction Previous(QuestFrontEnd& front){return Press(front,{.left_trigger=1});}
}
