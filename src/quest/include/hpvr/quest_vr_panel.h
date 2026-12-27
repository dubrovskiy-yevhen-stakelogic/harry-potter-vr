#pragma once
// The picture of a VR panel (menu, help page, performance debugger), drawn on the CPU into one image.
// Only the parts that changed are drawn again; the result says which rectangles to upload.
#include "hpvr/quest_vr_menu.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace hpvr::quest::vrpanel {
inline constexpr int kWidth=1200,kHeight=860;
inline constexpr float kMetresWide=3.46F;     // before the .65 scale of a floating panel: 2.25 m at 2.5 m
inline constexpr unsigned kVisibleRows=8;
struct ViewRow {
    vrmenu::RowKind kind=vrmenu::RowKind::Option;
    std::string label,value;
    vrmenu::House house=vrmenu::House::None;
    float fill=0;                             // number rows: 0..1
    bool selected=false,idle=false,serif=false;
    bool less=true,more=true;                 // the small arrows
};
struct Counter { std::string label,cpu,gpu; };
struct View {
    enum class Layout : std::uint8_t { List, Help, Debugger } layout=Layout::List;
    std::string title,crumb;
    vrmenu::House house=vrmenu::House::None;
    std::vector<ViewRow> rows;                // the visible part of the page
    unsigned first=0,total=0;
    std::vector<std::pair<std::string,std::string>> help; // control (may be empty) and text
    std::string big[2],big_label[2];          // debugger: frame rate and frame time
    std::vector<Counter> counters;
    std::string picture;
    std::string detail,extra;                 // the lines under the rows
    bool warning=false;
    std::vector<std::pair<std::string,std::string>> hints; // button and word
};
constexpr unsigned FirstVisible(unsigned selected,unsigned total){
    if(total<=kVisibleRows)return 0;
    const unsigned half=kVisibleRows/2;
    return std::min(selected>half?selected-half:0U,total-kVisibleRows);
}
struct Rect { int x0=0,y0=0,x1=0,y1=0; };
class Image {
public:
    // Premultiplied, sRGB encoded, R in the lowest byte.
    std::vector<std::uint32_t> pixels;
    // Brings the picture up to date; returns the changed rectangles. After about `budget` pixels the rest
    // waits for the next call, so that turning a page never costs a frame.
    std::vector<Rect> Update(const View& view,int budget=kWidth*kHeight*4);
    bool complete=false;
    bool fits=true;                           // false after a text had to be cut (tests)
private:
    struct Part { Rect area; std::string key; };
    std::vector<Part> parts_;
    View::Layout layout_=View::Layout::List;
};
// The empty panel, drawn once per run. Call it early, away from the frame loop.
const std::vector<std::uint32_t>& Background();
int TextWidth(std::string_view text,bool small);
} // namespace hpvr::quest::vrpanel
