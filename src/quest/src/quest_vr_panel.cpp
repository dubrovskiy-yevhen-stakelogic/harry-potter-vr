#include "hpvr/quest_vr_panel.h"
#include "hpvr/quest_vr_font_data.h"
#include <algorithm>
#include <cmath>
#include <functional>
namespace hpvr::quest::vrpanel {
namespace {
struct Colour { int r=0,g=0,b=0; };
constexpr Colour Mix(Colour a,Colour b,float t){
    const auto m=[t](int x,int y){return static_cast<int>(float(x)+(float(y)-float(x))*t+.5F);};
    return {m(a.r,b.r),m(a.g,b.g),m(a.b,b.b)};
}
constexpr Colour kGold{218,178,92},kGoldLight{255,228,158},kGoldDeep{142,98,42},kParchment{246,235,208},kFaded{196,182,154},
    kInk{38,20,14},kNightTop{25,31,70},kNightLow{10,13,34},kWineTop{112,24,36},kWineLow{66,12,24},kWarn{255,176,120};
constexpr float kNight=.98F; // blended in linear light, where a little of a bright room shows a lot

constexpr int kLeft=66,kRight=kWidth-66;
constexpr Rect kHeader{30,30,kWidth-30,148},kDetail{40,633,kWidth-40,764},kFooter{34,770,kWidth-34,kHeight-32},
    kBody{34,154,kWidth-34,633};
constexpr int kRowTop=160,kRowHeight=59;

struct Canvas {
    std::vector<std::uint32_t>& pixels;
    Rect clip;
    bool* fits=nullptr;
    void Put(int x,int y,Colour c,float a){
        if(x<clip.x0||x>=clip.x1||y<clip.y0||y>=clip.y1||a<=0)return;
        auto& p=pixels[static_cast<std::size_t>(y)*kWidth+static_cast<std::size_t>(x)];
        const int w=std::min(256,static_cast<int>(a*256+.5F)),k=256-w;
        const auto ch=[&](int shift,int v){return static_cast<std::uint32_t>((static_cast<int>(p>>shift&255U)*k+v*w+128)>>8);};
        p=ch(0,c.r)|ch(8,c.g)<<8|ch(16,c.b)<<16|ch(24,255)<<24;
    }
    // cover(x,y) at pixel centres, about 1 inside and 0 outside.
    template<class Cover,class Shade> void Fill(Rect r,const Cover& cover,const Shade& shade){
        r={std::max(r.x0,clip.x0),std::max(r.y0,clip.y0),std::min(r.x1,clip.x1),std::min(r.y1,clip.y1)};
        for(int y=r.y0;y<r.y1;++y)for(int x=r.x0;x<r.x1;++x)
            if(const float a=std::clamp(cover(float(x)+.5F,float(y)+.5F),0.F,1.F);a>0)Put(x,y,shade(x,y),a);
    }
    void Box(Rect r,Colour top,Colour low,float a=1){
        const float h=float(std::max(1,r.y1-r.y0-1));
        for(int y=r.y0;y<r.y1;++y)Span(r.x0,r.x1,y,Mix(top,low,float(y-r.y0)/h),a);
    }
    void Span(int x0,int x1,int y,Colour c,float a){
        if(y<clip.y0||y>=clip.y1)return;
        x0=std::max(x0,clip.x0);x1=std::min(x1,clip.x1);
        if(a>=1&&x0<x1){
            const auto row=pixels.begin()+std::ptrdiff_t(y)*kWidth;
            std::fill(row+x0,row+x1,static_cast<std::uint32_t>(c.r|c.g<<8|c.b<<16)|255U<<24);
        }else for(int x=x0;x<x1;++x)Put(x,y,c,a);
    }
    static float RoundBox(float x,float y,Rect r,float radius){ // signed distance
        const float cx=float(r.x0+r.x1)/2,cy=float(r.y0+r.y1)/2;
        const float dx=std::abs(x-cx)-(float(r.x1-r.x0)/2-radius),dy=std::abs(y-cy)-(float(r.y1-r.y0)/2-radius);
        return std::hypot(std::max(dx,0.F),std::max(dy,0.F))+std::min(std::max(dx,dy),0.F)-radius;
    }
    void Round(Rect r,float radius,Colour top,Colour low,float a=1){
        const float h=float(std::max(1,r.y1-r.y0-1));
        const int corner=static_cast<int>(radius)+1;
        for(int y=std::max(r.y0,clip.y0);y<std::min(r.y1,clip.y1);++y){
            const Colour c=Mix(top,low,float(y-r.y0)/h);
            const auto edge=[&](int x0,int x1){for(int x=x0;x<x1;++x)Put(x,y,c,a*std::clamp(.5F-RoundBox(float(x)+.5F,float(y)+.5F,r,radius),0.F,1.F));};
            if(y>=r.y0+corner&&y<r.y1-corner)Span(r.x0,r.x1,y,c,a);
            else{edge(r.x0,r.x0+corner);Span(r.x0+corner,r.x1-corner,y,c,a);edge(r.x1-corner,r.x1);}
        }
    }
    void RoundLine(Rect r,float radius,float width,Colour top,Colour low){
        const float h=float(std::max(1,r.y1-r.y0-1));const int y0=r.y0;
        const auto cover=[=](float x,float y){const float d=RoundBox(x,y,r,radius);return std::min(.5F-d,d+width+.5F);};
        const auto shade=[=](int,int y){return Mix(top,low,float(y-y0)/h);};
        const int band=static_cast<int>(std::max(radius,width))+2;
        Fill({r.x0,r.y0,r.x1,r.y0+band},cover,shade);Fill({r.x0,r.y1-band,r.x1,r.y1},cover,shade);
        Fill({r.x0,r.y0+band,r.x0+band,r.y1-band},cover,shade);Fill({r.x1-band,r.y0+band,r.x1,r.y1-band},cover,shade);
    }
    void Arrow(float cx,float cy,float size,int direction,Colour c,float a=1){
        Fill({int(cx-size)-2,int(cy-size)-2,int(cx+size)+3,int(cy+size)+3},[=](float x,float y){
            const float along=(x-cx)*float(direction)+size*.62F; // from the flat side to the tip
            const float half=size*(1-along/(size*1.3F));
            return a*std::clamp(std::min(along+.5F,(half-std::abs(y-cy))*.8F+.5F),0.F,1.F);
        },[c](int,int){return c;});
    }
    // A star with four long points and four short ones.
    void Star(float cx,float cy,float size,Colour c,float a=1){
        const int s=int(size)+2;
        Fill({int(cx)-s,int(cy)-s,int(cx)+s+1,int(cy)+s+1},[=](float x,float y){
            const float dx=std::abs(x-cx)/size,dy=std::abs(y-cy)/size;
            const float cross=1-std::sqrt(dx)-std::sqrt(dy);
            const float ex=(dx+dy)*.95F,ey=std::abs(dx-dy)*.95F;
            const float small=.72F-std::sqrt(ex)*.95F-std::sqrt(ey)*.95F;
            return a*std::clamp(std::max(cross,small)*size*.62F,0.F,1.F);
        },[c](int,int){return c;});
    }
    void Disc(float cx,float cy,float r,Colour c,float a=1){
        Fill({int(cx-r)-1,int(cy-r)-1,int(cx+r)+2,int(cy+r)+2},[=](float x,float y){return a*(r+.5F-std::hypot(x-cx,y-cy));},[c](int,int){return c;});
    }
    // A shield split in the two colours of a house, with a gold rim.
    void Shield(float cx,float cy,float h,vrmenu::House house,float a=1){
        Colour one{},two{};
        switch(house){
        case vrmenu::House::Gryffindor:one={158,24,34};two={226,168,44};break;
        case vrmenu::House::Hufflepuff:one={240,190,42};two={44,36,32};break;
        case vrmenu::House::Ravenclaw:one={34,76,170};two={170,122,70};break;
        case vrmenu::House::Slytherin:one={22,116,66};two={186,196,202};break;
        default:return;
        }
        const float w=h*.42F;
        const auto inside=[=](float x,float y,float shrink){ // pixels to the rim
            const float dx=std::abs(x-cx),top=cy-h/2,dy=y-top,half=w;
            float edge=half;
            if(dy>h*.42F){const float t=(dy-h*.42F)/(h*.58F);edge=t>=1?0:half*std::sqrt(1-t*t*.92F-t*.08F);}
            return std::min(dy,(edge-dx)*.9F)-shrink;
        };
        const Rect r{int(cx-w)-2,int(cy-h/2)-2,int(cx+w)+3,int(cy+h/2)+3};
        const auto rim=[=](int,int y){return Mix(kGoldLight,kGoldDeep,std::clamp((float(y)-cy)/h+.5F,0.F,1.F));};
        Fill(r,[=](float x,float y){return a*std::clamp(inside(x,y,0)+.5F,0.F,1.F);},rim);
        const float line=std::max(2.4F,h*.075F);
        Fill(r,[=](float x,float y){return a*std::clamp(inside(x,y,line)+.5F,0.F,1.F);},[=](int x,int y){
            const bool other=(float(x)+.5F<cx)!=(float(y)+.5F<cy-h*.06F);
            return Mix(other?two:one,Colour{255,255,255},std::clamp(.16F-(float(y)-cy+h/2)/h*.2F,0.F,1.F));});
        Fill(r,[=](float x,float y){return a*std::clamp(std::min(inside(x,y,line)+.5F,line*.5F+.5F-std::min(std::abs(x-cx),std::abs(y-(cy-h*.06F)))),0.F,1.F);},rim);
    }
    // A line of changing thickness through points, with round ends.
    void Stroke(const std::vector<std::array<float,3>>& points,Colour top,Colour low,float y0,float y1){
        Rect r{kWidth,kHeight,0,0};
        for(const auto& p:points)r={std::min(r.x0,int(p[0]-p[2])-2),std::min(r.y0,int(p[1]-p[2])-2),std::max(r.x1,int(p[0]+p[2])+3),std::max(r.y1,int(p[1]+p[2])+3)};
        Fill(r,[&](float x,float y){
            float best=-9;
            for(std::size_t i=0;i+1<points.size();++i){
                const auto& a=points[i];const auto& b=points[i+1];
                const float dx=b[0]-a[0],dy=b[1]-a[1],n=std::max(dx*dx+dy*dy,1e-4F);
                const float t=std::clamp(((x-a[0])*dx+(y-a[1])*dy)/n,0.F,1.F);
                best=std::max(best,a[2]+(b[2]-a[2])*t-std::hypot(x-a[0]-dx*t,y-a[1]-dy*t));
            }
            return best+.5F;
        },[=](int,int y){return Mix(top,low,std::clamp((float(y)-y0)/std::max(1.F,y1-y0),0.F,1.F));});
    }
    static int Kern(char l,char r){
        for(const auto& k:vrfont::kKernPairs)if(k.left==l&&k.right==r)return k.amount;
        return 0;
    }
    static float Width(const vrfont::Font& font,std::string_view text){
        int width=0;
        for(std::size_t i=0;i<text.size();++i){
            const int c=static_cast<unsigned char>(text[i])-vrfont::kFirstChar;
            if(c<0||c>=vrfont::kCharCount)continue;
            width+=font.glyphs[c].advance;
            if(font.kerned&&i+1<text.size())width+=Kern(text[i],text[i+1])*font.cap*16/1000;
        }
        return float(width)/16;
    }
    // Returns the pen after the text. `limit`: the text must end before it.
    float Text(const vrfont::Font& font,float x,int baseline,std::string_view text,Colour top,Colour low,float limit=float(kWidth),float alpha=1){
        if(x+Width(font,text)>limit+.5F&&fits)*fits=false;
        for(std::size_t i=0;i<text.size();++i){
            const int c=static_cast<unsigned char>(text[i])-vrfont::kFirstChar;
            if(c<0||c>=vrfont::kCharCount){if(fits)*fits=false;continue;}
            const auto& g=font.glyphs[c];
            const int gx=static_cast<int>(std::lround(x))+g.left,gy=baseline+g.top;
            const bool seen=gx<clip.x1&&gx+g.width>clip.x0;
            for(int row=std::max(0,clip.y0-gy);seen&&row<std::min<int>(g.height,clip.y1-gy);++row){
                const Colour ink=Mix(top,low,std::clamp(float(gy+row-(baseline-font.cap))/float(font.cap),0.F,1.F));
                for(int column=0;column<g.width;++column){
                    const auto at=static_cast<unsigned>(row*g.width+column);
                    const int v=font.bits[g.offset+at/2]>>(at%2*4)&15;
                    if(v)Put(gx+column,gy+row,ink,alpha*float(v)/15);
                }
            }
            x+=float(g.advance)/16;
            if(font.kerned&&i+1<text.size())x+=float(Kern(text[i],text[i+1])*font.cap)/1000;
        }
        return x;
    }
    float Text(const vrfont::Font& font,float x,int baseline,std::string_view text,Colour c,float limit=float(kWidth)){return Text(font,x,baseline,text,c,c,limit);}
};

std::vector<std::array<float,3>> Curl(float x,float y,float radius,float from,float turns,float thick,float thin){
    std::vector<std::array<float,3>> out;
    constexpr int kSteps=44;
    for(int i=0;i<=kSteps;++i){
        const float t=float(i)/kSteps,a=from+turns*6.2831853F*t,r=radius*(1-t*.86F);
        out.push_back({x+std::cos(a)*r,y+std::sin(a)*r,thick+(thin-thick)*t});
    }
    return out;
}
std::vector<std::uint32_t> MakeBackground(){
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kWidth)*kHeight,0U);
    Canvas c{pixels,{0,0,kWidth,kHeight}};
    const Rect panel{4,4,kWidth-4,kHeight-4};
    // Night sky, lighter around the upper middle.
    c.Fill(panel,[=](float x,float y){return x>30&&x<kWidth-30&&y>30&&y<kHeight-30?kNight:kNight*std::clamp(.5F-Canvas::RoundBox(x,y,panel,22),0.F,1.F);},[](int x,int y){
        const float dx=float(x-kWidth/2)/(kWidth*.62F),dy=float(y-300)/(kHeight*.75F);
        return Mix(kNightTop,kNightLow,std::clamp(dx*dx+dy*dy,0.F,1.F));});
    unsigned seed=20010U;
    const auto random=[&seed]{seed=seed*1103515245U+12345U;return float(seed>>16&0x7fffU)/32768.F;};
    for(int i=0;i<64;++i){
        const float x=50+random()*(kWidth-100),y=170+random()*580,s=random();
        if(s>.9F)c.Star(x,y,6+s*4,kParchment,.10F);
        else c.Disc(x,y,1.5F+s*.9F,kParchment,.05F+s*.10F);
    }
    // Header strip and footer.
    c.Box({24,24,kWidth-24,148},kWineTop,kWineLow,.97F);
    c.Fill({24,24,kWidth-24,148},[](float x,float y){ // a soft light behind the title
        const float dx=(x-360)/620,dy=(y-90)/110;return .16F*std::max(0.F,1-dx*dx-dy*dy);},[](int,int){return Colour{236,120,70};});
    c.Box({24,146,kWidth-24,151},kGoldLight,kGoldDeep);
    c.Box({24,768,kWidth-24,kHeight-24},{34,16,34},{22,10,26},.92F);
    // Moon and stars in the header.
    c.Fill({1010,40,1110,136},[](float x,float y){return std::min(31.5F-std::hypot(x-1062,y-86),std::hypot(x-1077,y-78)-26.5F);},
        [](int,int y){return Mix(kGoldLight,kGold,std::clamp(float(y-54)/64,0.F,1.F));});
    c.Star(1083,84,14,kGoldLight);c.Star(1008,64,11,kGoldLight,.9F);c.Star(1120,112,10,kGoldLight,.8F);
    // Two gold frames.
    c.RoundLine(panel,22,6,kGoldLight,kGoldDeep);
    c.RoundLine({18,18,kWidth-18,kHeight-18},10,3.2F,kGold,kGoldDeep);
    // A scroll in every corner, on a night-blue patch that hides the frame below it.
    for(int corner=0;corner<4;++corner){
        const bool right=corner&1,low=corner&2;
        const auto place=[=](std::vector<std::array<float,3>> line){
            for(auto& p:line){if(right)p[0]=kWidth-p[0];if(low)p[1]=kHeight-p[1];}
            return line;
        };
        const auto draw=[&](const std::vector<std::array<float,3>>& line){
            const float y0=low?float(kHeight-90):0.F,y1=low?float(kHeight):90.F;
            auto shadow=place(line);for(auto& p:shadow)p[2]+=2.6F;
            c.Stroke(shadow,{28,8,18},{28,8,18},y0,y1);
            c.Stroke(place(line),kGoldLight,kGold,y0,y1);
        };
        auto across=Curl(74,33,15,-1.5708F,-1.25F,3.F,1.8F),down=Curl(33,74,15,3.1416F,1.25F,3.F,1.8F);
        across.insert(across.begin(),{30,12,2.2F});across.insert(across.begin()+1,{52,15,2.8F});
        down.insert(down.begin(),{12,30,2.2F});down.insert(down.begin()+1,{15,52,2.8F});
        draw(across);draw(down);
        const float cx=right?kWidth-25.F:25.F,cy=low?kHeight-25.F:25.F;
        c.Disc(cx,cy,17,{28,8,18});c.Disc(cx,cy,14.5F,kGold);c.Disc(cx,cy,11,{96,18,32});c.Star(cx,cy,11,kGoldLight);
    }
    return pixels;
}
// The line between rows and explanation: gold, fading to both sides, with a star.
void Divider(Canvas& c,int y){
    c.Fill({90,y-2,kWidth-90,y+2},[](float x,float){
        const float d=std::abs(x-kWidth/2.F);return d<26?0.F:.85F*(1-d/(kWidth/2.F-90));},[](int,int){return kGold;});
    c.Star(kWidth/2.F,float(y),10,kGoldLight);
}
void Shadowed(Canvas& c,const vrfont::Font& font,float x,int baseline,std::string_view text,Colour top,Colour low,float limit){
    c.Text(font,x+2,baseline+3,text,{20,4,10},{20,4,10},limit+4,.75F);
    c.Text(font,x,baseline,text,top,low,limit);
}
void DrawHeader(Canvas& c,const View& v){
    float x=98;
    if(v.house!=vrmenu::House::None){c.Shield(x+24,90,78,v.house);x+=76;}
    c.Text(vrfont::kSmall,x+1,66,v.crumb,Mix(kGold,kParchment,.35F),984);
    Shadowed(c,vrfont::kTitle,x,125,v.title,kGoldLight,kGold,990);
}
void DrawRow(Canvas& c,const ViewRow& row,int slot){
    const int top=kRowTop+slot*kRowHeight,mid=top+kRowHeight/2-1;
    const Rect bar{50,top+2,kWidth-50,top+kRowHeight-3};
    const auto& font=row.serif?vrfont::kLabel:vrfont::kBody;
    const int baseline=mid+font.cap/2;
    const bool on=row.selected;
    if(on){
        c.Round(bar,9,{250,220,144},{204,152,66});
        c.RoundLine(bar,9,2.4F,{255,242,200},{150,100,40});
        c.Star(float(bar.x0),float(mid),13,kGoldLight);c.Star(float(bar.x1),float(mid),13,kGoldLight);
    }
    const Colour name=on?kInk:row.idle?Mix(kFaded,kNightTop,.3F):kParchment;
    const Colour value=on?kInk:row.idle?Mix(kFaded,kNightTop,.3F):kGoldLight;
    float x=kLeft+10;
    if(row.house!=vrmenu::House::None)c.Shield(x+16,float(mid),43,row.house);
    else if(row.serif)c.Star(x+16,float(mid),16,on?kInk:kGold);
    if(row.serif)x+=52;
    const float end=float(kRight)-30;
    float limit=end;
    const auto arrow=[&](float ax,int direction,bool live){c.Arrow(ax,float(mid),11,direction,on?kInk:kGold,live?(on?1.F:.8F):.22F);};
    switch(row.kind){
    case vrmenu::RowKind::Group:{
        const float w=Canvas::Width(vrfont::kSmall,row.value);
        c.Text(vrfont::kSmall,end-w,mid+vrfont::kSmall.cap/2+1,row.value,on?Mix(kInk,kWineLow,.4F):kFaded);
        arrow(end+18,1,true);limit=end-w-20;break;}
    case vrmenu::RowKind::Option:{
        const float w=Canvas::Width(vrfont::kBody,row.value);
        c.Text(vrfont::kBody,end-w,baseline,row.value,value);
        arrow(end+18,1,true);arrow(end-w-18,-1,true);limit=end-w-44;break;}
    case vrmenu::RowKind::Number:{
        const float w=Canvas::Width(vrfont::kBody,row.value);
        c.Text(vrfont::kBody,end-w,baseline,row.value,value);
        const Rect groove{654,mid-9,910,mid+10};
        if(end-w<float(groove.x1)+12&&c.fits)*c.fits=false;
        c.Round(groove,9.5F,on?Colour{120,78,34}:Colour{8,9,24},on?Colour{146,98,44}:Colour{18,20,44});
        const int knob=groove.x0+10+int(float(groove.x1-groove.x0-20)*std::clamp(row.fill,0.F,1.F));
        c.Round({groove.x0+3,mid-6,std::max(knob,groove.x0+16),mid+7},6.5F,on?kInk:row.idle?kGoldDeep:kGoldLight,on?Colour{78,30,24}:row.idle?kGoldDeep:kGold);
        c.RoundLine(groove,9.5F,2.4F,on?kInk:kGold,on?kInk:kGoldDeep);
        c.Disc(float(knob),float(mid)+.5F,13,on?kInk:kGoldDeep);
        c.Disc(float(knob),float(mid)+.5F,10,on?kGoldLight:row.idle?kFaded:kParchment);
        arrow(float(groove.x0)-20,-1,row.less);arrow(end+18,1,row.more);limit=float(groove.x0)-38;break;}
    default:
        if(!row.serif)arrow(end+18,1,true);
        break;
    }
    c.Text(font,x,baseline,row.label,name,limit);
}
std::vector<std::string> Wrap(std::string_view text,float width){
    std::vector<std::string> lines(1);
    while(!text.empty()){
        const auto space=text.find(' ');
        const std::string word(text.substr(0,space));
        text=space==std::string_view::npos?std::string_view{}:text.substr(space+1);
        const std::string joined=lines.back().empty()?word:lines.back()+" "+word;
        if(Canvas::Width(vrfont::kSmall,joined)<=width||lines.back().empty())lines.back()=joined;
        else lines.push_back(word);
    }
    return lines;
}
void DrawDetail(Canvas& c,const View& v){
    constexpr int kFrom=kLeft+10,kStep=31; // under the names of the rows
    Divider(c,645);
    const auto lines=Wrap(v.detail,float(kRight-kFrom));
    if(lines.size()+(v.extra.empty()?0U:1U)>3&&c.fits)*c.fits=false;
    int y=693;
    for(const auto& line:lines){c.Text(vrfont::kSmall,float(kFrom),y,line,kParchment,float(kRight));y+=kStep;}
    if(!v.extra.empty()){
        c.Star(kFrom+9,float(y)-10,11,v.warning?kWarn:kGold);
        c.Text(vrfont::kSmall,kFrom+28,y,v.extra,v.warning?kWarn:kGoldLight,float(kRight));
    }
}
void DrawFooter(Canvas& c,const View& v){
    constexpr float kPad=13,kGap=10;
    float total=0;
    for(const auto& [button,word]:v.hints)total+=Canvas::Width(vrfont::kSmall,button)+Canvas::Width(vrfont::kSmall,word)+2*kPad+kGap;
    constexpr float kFrom=98,room=float(kWidth)-2*kFrom;
    const float between=v.hints.size()>1?std::min(40.F,(room-total)/float(v.hints.size()-1)):0.F;
    if((between<16&&v.hints.size()>1)||total>room)if(c.fits)*c.fits=false;
    float x=kFrom+(room-total-between*float(v.hints.empty()?0:v.hints.size()-1))/2;
    for(const auto& [button,word]:v.hints){
        const float w=Canvas::Width(vrfont::kSmall,button)+2*kPad;
        const Rect cap{int(x),778,int(x+w),818};
        c.Round(cap,10,{74,46,40},{44,24,30});c.RoundLine(cap,10,2.6F,kGoldLight,kGoldDeep);
        c.Text(vrfont::kSmall,float(cap.x0)+kPad,810,button,kGoldLight);
        x=c.Text(vrfont::kSmall,x+w+kGap,810,word,kParchment)+between;
    }
}
void DrawScroll(Canvas& c,const View& v){
    if(v.total<=kVisibleRows)return;
    const int x=kWidth-36,top=kRowTop+4,height=kRowHeight*int(kVisibleRows)-10;
    c.Round({x,top,x+7,top+height},3.5F,{40,36,60},{40,36,60});
    const int size=height*int(kVisibleRows)/int(v.total),at=(height-size)*int(v.first)/int(v.total-kVisibleRows);
    c.Round({x,top+at,x+7,top+at+size},3.5F,kGoldLight,kGold);
}
void DrawHelp(Canvas& c,const View& v){
    const bool table=std::ranges::any_of(v.help,[](const auto& l){return !l.first.empty();});
    float column=0;
    for(const auto& line:v.help)column=std::max(column,Canvas::Width(vrfont::kBody,line.first));
    const int step=table?58:60;
    int y=218;
    for(const auto& [control,text]:v.help){
        if(table){
            c.Text(vrfont::kBody,kLeft+10,y,control,kGoldLight,kLeft+10+column);
            c.Text(vrfont::kSmall,kLeft+10+column+34,y-3,text,kParchment,float(kRight)+8);
        }else{
            const bool more=text.starts_with(' '); // goes on from the line above
            if(!more)c.Star(kLeft+18,float(y)-14,14,kGold);
            c.Text(vrfont::kBody,kLeft+48,y,std::string_view(text).substr(more?1:0),kParchment,float(kRight)+8);
        }
        y+=step;
    }
    if(y-step>kFooter.y0-26&&c.fits)*c.fits=false;
}
// The numbers of the debugger change every second. Each has its own part of the picture, so only it is drawn again.
constexpr int kCpu=876,kGpu=kRight-4,kNumberWidth=170,kBigWidth=218,kCounterTop=311,kCounterHeight=44;
constexpr int kTile[2]{60,610},kTileWidth=530;
void DrawDebugger(Canvas& c,const View& v){
    for(int i=0;i<2;++i){
        const Rect tile{kTile[i],166,kTile[i]+kTileWidth,266};
        c.Round(tile,12,{16,18,46},{8,9,26},.9F);c.RoundLine(tile,12,2.6F,kGold,kGoldDeep);
        // The label stands still while the number changes its width.
        c.Text(vrfont::kBig,float(tile.x0)+26,246,v.big[i],kGoldLight,kGold,float(tile.x0+kBigWidth));
        c.Text(vrfont::kSmall,float(tile.x1)-26-Canvas::Width(vrfont::kSmall,v.big_label[i]),246,v.big_label[i],kParchment);
        if(float(tile.x1)-26-Canvas::Width(vrfont::kSmall,v.big_label[i])<float(tile.x0+kBigWidth)&&c.fits)*c.fits=false;
    }
    const auto right=[&](const vrfont::Font& f,float x,int y,const std::string& t,Colour col){
        const float from=x-Canvas::Width(f,t);
        if(&f==&vrfont::kBody&&from<x-kNumberWidth&&c.fits)*c.fits=false;
        c.Text(f,from,y,t,col);
    };
    right(vrfont::kSmall,kCpu,304,"CPU",kGold);right(vrfont::kSmall,kGpu,304,"GPU",kGold);
    int y=kCounterTop+37;
    for(std::size_t i=0;i<v.counters.size();++i,y+=kCounterHeight){
        const auto& row=v.counters[i];
        if(i%2==0)c.Round({52,y-37,kWidth-52,y+7},8,{74,82,140},{74,82,140},.26F);
        c.Text(vrfont::kBody,kLeft+10,y,row.label,kParchment,650);
        right(vrfont::kBody,kCpu,y,row.cpu,kGoldLight);right(vrfont::kBody,kGpu,y,row.gpu,kGoldLight);
    }
    c.Text(vrfont::kBody,kLeft+10,y,"PICTURE",kParchment);right(vrfont::kSmall,kGpu,y-3,v.picture,kGoldLight);
}
std::string RowKey(const ViewRow& r){
    return r.label+'\n'+r.value+'\n'+std::to_string(int(r.kind))+','+std::to_string(int(r.house))+','+std::to_string(r.fill)+
        (r.selected?"s":"-")+(r.idle?"i":"-")+(r.serif?"f":"-")+(r.less?"l":"-")+(r.more?"m":"-");
}
} // namespace
const std::vector<std::uint32_t>& Background(){
    static const auto pixels=MakeBackground();
    return pixels;
}
int TextWidth(std::string_view text,bool small){return static_cast<int>(Canvas::Width(small?vrfont::kSmall:vrfont::kBody,text)+.99F);}
std::vector<Rect> Image::Update(const View& view,int budget){
    struct Job { Part part; std::function<void(Canvas&)> draw; };
    std::vector<Job> jobs;
    std::string pairs;for(const auto& [a,b]:view.hints)pairs+=a+'\t'+b+'\n';
    jobs.push_back({{kHeader,view.title+'\n'+view.crumb+std::to_string(int(view.house))},[&](Canvas& c){DrawHeader(c,view);}});
    if(view.layout==View::Layout::List){
        const bool crest=view.rows.size()<=kVisibleRows/2; // a faint shield in the empty half
        for(unsigned i=0;i<kVisibleRows;++i){
            const Rect area{34,kRowTop+int(i)*kRowHeight-1,kWidth-38,kRowTop+int(i+1)*kRowHeight-1};
            const bool used=i<view.rows.size();
            const auto house=crest&&i>=kVisibleRows/2?view.house:vrmenu::House::None;
            jobs.push_back({{area,used?RowKey(view.rows[i]):"-"+std::to_string(int(house))},[&view,i,used,house](Canvas& c){
                if(used)DrawRow(c,view.rows[i],int(i));
                else c.Shield(kWidth/2.F,float(kRowTop+kRowHeight*6),206,house,.17F);
            }});
        }
    }else if(view.layout==View::Layout::Help){
        std::string key;
        for(const auto& [a,b]:view.help)key+=a+'\t'+b+'\n';
        jobs.push_back({{{kBody.x0,kBody.y0,kBody.x1,kFooter.y0-2},key},[&view](Canvas& c){DrawHelp(c,view);}});
    }else{
        const auto draw=[&view](Canvas& c){DrawDebugger(c,view);}; // all of it, clipped to one part
        const auto part=[&](int x0,int y0,int x1,int y1,std::string key){jobs.push_back({{{x0,y0,x1,y1},"="+std::move(key)},draw});};
        const auto line=[&](int y0,int y1,const std::string& label,const std::string& cpu,const std::string& gpu){
            part(kBody.x0,y0,kCpu-kNumberWidth,y1,label);
            part(kCpu-kNumberWidth,y0,kCpu+4,y1,cpu);part(kCpu+4,y0,kGpu-kNumberWidth,y1,"");
            part(kGpu-kNumberWidth,y0,kGpu+4,y1,gpu);part(kGpu+4,y0,kBody.x1,y1,"");
        };
        constexpr int kTop=182,kLow=254; // the numbers inside the two tiles
        part(kBody.x0,kBody.y0,kBody.x1,kTop,"");part(kBody.x0,kLow,kBody.x1,kCounterTop,"");
        part(kBody.x0,kTop,kTile[0]+20,kLow,"");part(kTile[0]+20,kTop,kTile[0]+kBigWidth,kLow,view.big[0]);
        part(kTile[0]+kBigWidth,kTop,kTile[1]+20,kLow,view.big_label[0]);part(kTile[1]+20,kTop,kTile[1]+kBigWidth,kLow,view.big[1]);
        part(kTile[1]+kBigWidth,kTop,kBody.x1,kLow,view.big_label[1]);
        int y=kCounterTop;
        for(const auto& r:view.counters){line(y,y+kCounterHeight,r.label,r.cpu,r.gpu);y+=kCounterHeight;}
        part(kBody.x0,y,kBody.x1,kBody.y1,view.picture);
    }
    if(view.layout!=View::Layout::Help)
        jobs.push_back({{kDetail,view.detail+'\n'+view.extra+(view.warning?"!":"")},[&](Canvas& c){DrawDetail(c,view);}});
    jobs.push_back({{kFooter,pairs},[&](Canvas& c){DrawFooter(c,view);}});
    if(view.layout==View::Layout::List)
        jobs.push_back({{{kWidth-38,kRowTop,kWidth-28,kRowTop+kRowHeight*int(kVisibleRows)},std::to_string(view.first)+'/'+std::to_string(view.total)},
            [&](Canvas& c){DrawScroll(c,view);}});
    std::vector<Rect> changed;
    const auto& empty=Background();
    if(pixels.empty()||layout_!=view.layout){
        pixels=empty;layout_=view.layout;parts_.clear();
        for(const auto& job:jobs)parts_.push_back({job.part.area,{}});
        changed.push_back({0,0,kWidth,kHeight});
    }
    const bool whole=!changed.empty();
    fits=complete=true;
    for(std::size_t i=0;i<jobs.size();++i){
        auto& part=jobs[i].part;const Rect& r=part.area;
        if(parts_[i].key==part.key)continue;
        if(budget<=0){complete=false;break;}
        budget-=(r.x1-r.x0)*(r.y1-r.y0);
        for(int y=r.y0;y<r.y1;++y){
            const auto from=empty.begin()+std::ptrdiff_t(y)*kWidth;
            std::copy(from+r.x0,from+r.x1,pixels.begin()+std::ptrdiff_t(y)*kWidth+r.x0);
        }
        if(!whole)changed.push_back(r);
        Canvas canvas{pixels,r,&fits};
        jobs[i].draw(canvas);
        parts_[i]=std::move(part);
    }
    return changed;
}
} // namespace hpvr::quest::vrpanel
