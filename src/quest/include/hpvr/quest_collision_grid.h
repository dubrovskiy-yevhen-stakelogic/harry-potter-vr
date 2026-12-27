#pragma once
// Finds the collision triangles near a point, a box or a ray without walking the whole level.
//
// The level's own triangles [0, covered) are sorted once into 2 m columns (XZ cells over all heights). Everything after
// them (movers, blockers) is rebuilt during play and stays a list of short runs with a box each.
//
// A query hands out candidates in ascending index order without repeats, always the live triangle and never a copy, so
// a loop over them gives the same answer as a loop over the whole vector as long as the skipped triangles could not
// have changed it. What the query has to cover is the caller's box; CollisionReach covers the rounding of the
// barycentric tests that have no box test of their own.
//
// The grid belongs to one vector object and is used only inside a CollisionGridScope on the same thread. Any other
// vector (a band of triangles, one mover, a test) is walked from end to end as before.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

namespace hpvr::quest::collision {

inline constexpr float kCellMeters=2.0F;
inline constexpr float kQuerySlack=.01F;  // rounding of a caller's own `x-radius<minimum` tests
inline constexpr float kRaySlack=.05F;
inline constexpr float kLineNormalY=.5F;   // NearPoint is for floors only: faces at least this level
inline constexpr std::size_t kMaximumCells=25;  // of one box query; a wider one walks the level
inline constexpr float kLongestReach=2.0F;
inline constexpr float kNoReach=std::numeric_limits<float>::infinity();

// How far outside its bounds a triangle can still pass a float barycentric test (corners at -1e-4 count as inside, and
// the quotient of a sliver is rounded coarsely). For corner weights >= -k a point is at most 2k of the extent outside.
// With s = longest edge squared / twice the area seen from above, the sums and products of
// CollisionTriangleHeightAtXZ round the weights by up to 1.7e-6 s + .7e-6 s x (distance outside / longest edge); the
// numbers below leave a margin over that. Infinite: no useful bound.
template<class Triangle>
float CollisionReach(const Triangle& t){
    float longest=0;
    std::array<std::array<float,3>,3> e{};
    for(unsigned i=0;i<3;++i){
        for(unsigned a=0;a<3;++a)e[i][a]=t.vertices[(i+1)%3][a]-t.vertices[i][a];
        longest=std::max(longest,e[i][0]*e[i][0]+e[i][1]*e[i][1]+e[i][2]*e[i][2]);
    }
    const float x=e[0][1]*e[1][2]-e[0][2]*e[1][1],y=e[0][2]*e[1][0]-e[0][0]*e[1][2],z=e[0][0]*e[1][1]-e[0][1]*e[1][0];
    const float rounding=2.5e-6F*longest/(.7F*std::sqrt(x*x+y*y+z*z));  // 2.5e-6/.7 covers 1.7e-6/.5, a floor of kLineNormalY
    if(!(rounding<.9F))return kNoReach;
    const float reach=std::sqrt(longest)*(4e-4F+rounding)/(1-rounding);
    return reach<kLongestReach?reach:kNoReach;
}

template<class Triangle>
class CollisionGrid {
public:
    struct Run {std::size_t first=0,count=0;std::array<float,3> low{},high{};};
    struct Cells {int x0=0,x1=-1,z0=0,z1=-1;};

    void Clear(){*this={};}
    bool Built(const std::vector<Triangle>& owner,std::size_t covered)const{return owner_==&owner&&covered_==covered;}
    // False (and the level is walked as before): nothing to index, or a coordinate that is not a number.
    bool Build(const std::vector<Triangle>& owner,std::size_t covered){
        Clear();
        if(covered==0||covered>owner.size()||covered>std::numeric_limits<std::uint32_t>::max())return false;
        std::vector<float> reach(covered);
        std::array<float,2> low{kNoReach,kNoReach},high{-kNoReach,-kNoReach};
        for(std::size_t i=0;i<covered;++i){
            const auto& t=owner[i];
            for(const auto& p:{t.minimum,t.maximum})for(float v:p)if(!std::isfinite(v))return false;
            reach[i]=CollisionReach(t);
            for(unsigned a=0;a<2;++a){low[a]=std::min(low[a],t.minimum[a*2]);high[a]=std::max(high[a],t.maximum[a*2]);}
        }
        float cell=kCellMeters;
        while((high[0]-low[0])/cell>1024||(high[1]-low[1])/cell>1024)cell*=2;
        origin_=low;inverse_=1/cell;cell_=cell;
        columns_=static_cast<int>((high[0]-low[0])*inverse_)+1;rows_=static_cast<int>((high[1]-low[1])*inverse_)+1;
        const auto each=[&](auto&& visit){
            for(std::size_t i=0;i<covered;++i){
                const auto& t=owner[i];const float r=reach[i]==kNoReach?0:reach[i];
                const auto c=At(t.minimum[0]-r,t.maximum[0]+r,t.minimum[2]-r,t.maximum[2]+r);
                for(int z=c.z0;z<=c.z1;++z)for(int x=c.x0;x<=c.x1;++x)visit(static_cast<std::size_t>(z)*columns_+x,static_cast<std::uint32_t>(i));
            }
        };
        first_.assign(static_cast<std::size_t>(columns_)*rows_+1,0);
        each([&](std::size_t c,std::uint32_t){++first_[c+1];});
        for(std::size_t i=1;i<first_.size();++i)first_[i]+=first_[i-1];
        index_.resize(first_.back());
        auto next=first_;
        each([&](std::size_t c,std::uint32_t i){index_[next[c]++]=i;});
        for(std::size_t i=0;i<covered;++i)if(reach[i]==kNoReach){
            everywhere_.push_back(static_cast<std::uint32_t>(i));
            if(std::abs(owner[i].normal[1])>=kLineNormalY)everywhere_floors_.push_back(static_cast<std::uint32_t>(i));}
        owner_=&owner;covered_=covered;
        return true;
    }

    // The part of the vector after the level: call BeginTail and add every triangle again whenever it was rebuilt.
    // Without runs that reach its end the tail is walked triangle by triangle.
    void BeginTail(){runs_.clear();tail_end_=covered_;}
    void AddRun(const Run& run){
        if(run.first!=tail_end_)return;
        if(run.count)runs_.push_back(run);
        tail_end_+=run.count;
    }
    // Cuts [tail end, size) into runs of neighbours.
    void AddRest(){
        constexpr std::size_t kLongest=32;
        const auto& all=*owner_;
        while(tail_end_<all.size()){
            Run run{tail_end_,0,{kNoReach,kNoReach,kNoReach},{-kNoReach,-kNoReach,-kNoReach}};
            while(run.first+run.count<all.size()&&run.count<kLongest){
                auto wider=run;
                Widen(wider,all[run.first+run.count]);
                if(run.count&&((wider.high[0]-wider.low[0]>4&&wider.high[0]-wider.low[0]>run.high[0]-run.low[0])||
                    (wider.high[2]-wider.low[2]>4&&wider.high[2]-wider.low[2]>run.high[2]-run.low[2])))break;
                run=wider;++run.count;
            }
            AddRun(run);
        }
    }
    // Somebody moved tail triangles in place: their boxes are out of date until the next rebuild.
    void DropTail(){runs_.clear();tail_end_=0;}
    static void Widen(Run& run,const Triangle& t){
        const float reach=CollisionReach(t);
        for(unsigned a=0;a<3;++a){run.low[a]=std::min(run.low[a],t.minimum[a]-reach);run.high[a]=std::max(run.high[a],t.maximum[a]+reach);}
    }

    bool Covers(const std::vector<Triangle>& all)const{return owner_==&all&&covered_<=all.size();}
    std::size_t covered()const{return covered_;}
    std::size_t references()const{return index_.size();}
    std::size_t cells()const{return first_.empty()?0:first_.size()-1;}
    // Slivers whose barycentric test can pass anywhere: any of them, and those a vertical line is tested against.
    const std::vector<std::uint32_t>& everywhere()const{return everywhere_;}
    const std::vector<std::uint32_t>& everywhere_floors()const{return everywhere_floors_;}
    const std::vector<Run>& runs()const{return runs_;}
    bool TailKnown(std::size_t size)const{return tail_end_==size;}
    float cell()const{return cell_;}
    Cells At(float x0,float x1,float z0,float z1)const{return {Place(x0,0,columns_),Place(x1,0,columns_),Place(z0,1,rows_),Place(z1,1,rows_)};}
    std::pair<const std::uint32_t*,const std::uint32_t*> Cell(int x,int z)const{
        const auto c=static_cast<std::size_t>(z)*columns_+x;
        return {index_.data()+first_[c],index_.data()+first_[c+1]};
    }

private:
    // Clamped, so a place outside the level belongs to its nearest cell; never decreases with v.
    int Place(float v,unsigned axis,int count)const{
        const float at=(v-origin_[axis])*inverse_;
        return !(at>0)?0:at>=static_cast<float>(count)?count-1:static_cast<int>(at);
    }
    const std::vector<Triangle>* owner_=nullptr;
    std::size_t covered_=0,tail_end_=0;
    std::array<float,2> origin_{};
    float inverse_=1,cell_=kCellMeters;
    int columns_=0,rows_=0;
    std::vector<std::uint32_t> first_,index_,everywhere_,everywhere_floors_;
    std::vector<Run> runs_;
};

template<class Triangle> inline thread_local const CollisionGrid<Triangle>* scoped_grid=nullptr;

template<class Triangle>
class CollisionGridScope {
public:
    CollisionGridScope(const CollisionGrid<Triangle>& grid,bool enabled):before_(scoped_grid<Triangle>){scoped_grid<Triangle> =enabled?&grid:nullptr;}
    ~CollisionGridScope(){scoped_grid<Triangle> =before_;}
    CollisionGridScope(const CollisionGridScope&)=delete;
    CollisionGridScope& operator=(const CollisionGridScope&)=delete;
private:
    const CollisionGrid<Triangle>* before_;
};

template<class Triangle>
const CollisionGrid<Triangle>* GridOf(const std::vector<Triangle>& all){
    const auto* grid=scoped_grid<Triangle>;
    return grid&&grid->Covers(all)?grid:nullptr;
}
template<class Other> std::nullptr_t GridOf(const Other&){return nullptr;}  // a span, an array: no grid

// `for(const auto& t:Near(...))`: see the top of the file.
template<class Triangle>
class NearRange {
public:
    struct End {};
    class Iterator {
    public:
        const Triangle& operator*()const{return *at_;}
        Iterator& operator++(){if(++at_==end_)Next();return *this;}
        bool operator!=(End)const{return at_!=nullptr;}
    private:
        friend class NearRange;
        struct Cursor {const std::uint32_t* at;const std::uint32_t* end;};
        void Stop(){at_=end_=nullptr;}
        void Next(){
            if(!range_){Stop();return;}
            if(count_){
                auto low=*cursors_[0].at;
                for(unsigned i=1;i<count_;++i)low=std::min(low,*cursors_[i].at);
                for(unsigned i=0;i<count_;)if(*cursors_[i].at==low&&++cursors_[i].at==cursors_[i].end)cursors_[i]=cursors_[--count_];else ++i;
                at_=range_->data_+low;end_=at_+1;return;
            }
            const auto& grid=*range_->grid_;
            if(!grid.TailKnown(range_->size_)){
                if(run_++||grid.covered()==range_->size_){Stop();return;}
                at_=range_->data_+grid.covered();end_=range_->data_+range_->size_;return;
            }
            for(const auto& runs=grid.runs();run_<runs.size();){
                const auto& r=runs[run_++];
                if(r.high[0]<range_->x0_||r.low[0]>range_->x1_||r.high[2]<range_->z0_||r.low[2]>range_->z1_)continue;
                at_=range_->data_+r.first;end_=at_+r.count;return;
            }
            Stop();
        }
        const Triangle* at_=nullptr;
        const Triangle* end_=nullptr;
        const NearRange* range_=nullptr;  // null: the whole list
        std::size_t run_=0;
        unsigned count_=0;
        std::array<Cursor,kMaximumCells+1> cursors_;
    };
    NearRange(const Triangle* data,std::size_t size):data_(data),size_(size){}
    NearRange(const Triangle* data,std::size_t size,const CollisionGrid<Triangle>* grid,float x0,float x1,float z0,float z1,bool line):
        data_(data),size_(size),line_(line),x0_(x0-kQuerySlack),x1_(x1+kQuerySlack),z0_(z0-kQuerySlack),z1_(z1+kQuerySlack){
        if(!grid||!(x0_<=x1_)||!(z0_<=z1_))return;  // also a box that is not a number
        cells_=grid->At(x0_,x1_,z0_,z1_);
        if(static_cast<std::size_t>(cells_.x1-cells_.x0+1)*static_cast<std::size_t>(cells_.z1-cells_.z0+1)<=kMaximumCells)grid_=grid;
    }
    Iterator begin()const{
        Iterator i;
        if(!grid_){if(size_){i.at_=data_;i.end_=data_+size_;}return i;}
        i.range_=this;
        const auto add=[&](const std::uint32_t* a,const std::uint32_t* b){if(a!=b)i.cursors_[i.count_++]={a,b};};
        for(int z=cells_.z0;z<=cells_.z1;++z)for(int x=cells_.x0;x<=cells_.x1;++x){const auto c=grid_->Cell(x,z);add(c.first,c.second);}
        if(const auto& more=grid_->everywhere_floors();line_)add(more.data(),more.data()+more.size());
        i.Next();return i;
    }
    End end()const{return {};}
private:
    const Triangle* data_;
    std::size_t size_;
    bool line_=false;
    const CollisionGrid<Triangle>* grid_=nullptr;
    float x0_=0,x1_=0,z0_=0,z1_=0;
    typename CollisionGrid<Triangle>::Cells cells_{};
};

template<class Triangles>
auto NearColumn(const Triangles& all,float x0,float x1,float z0,float z1,bool line){
    using Triangle=std::remove_cvref_t<decltype(*std::data(all))>;
    if constexpr(std::is_same_v<Triangles,std::vector<Triangle>>)
        return NearRange<Triangle>(std::data(all),std::size(all),GridOf(all),x0,x1,z0,z1,line);
    else return NearRange<Triangle>(std::data(all),std::size(all));
}
// Every triangle whose bounds meet the column [x0,x1] x [z0,z1] at any height, and some more.
template<class Triangles> auto Near(const Triangles& all,float x0,float x1,float z0,float z1){return NearColumn(all,x0,x1,z0,z1,false);}
template<class Triangles> auto NearCapsule(const Triangles& all,const std::array<float,3>& at,float radius){
    return NearColumn(all,at[0]-radius,at[0]+radius,at[2]-radius,at[2]+radius,false);}
// Every floor (kLineNormalY) that a vertical line at (x,z) meets by its barycentric test, with no test of its bounds.
template<class Triangles> auto NearPoint(const Triangles& all,float x,float z){return NearColumn(all,x,x,z,z,true);}

// The triangles a ray can hit before `reach` (in units of `direction`), roughly from near to far and some of them twice.
// visit(index,triangle) returns the reach that is still of interest: the nearest hit so far, or -1 to stop.
template<class Triangles,class Visit>
void AlongRay(const Triangles& all,const std::array<float,3>& origin,const std::array<float,3>& direction,float reach,Visit&& visit){
    const auto* const data=std::data(all);const std::size_t size=std::size(all);
    const auto walk=[&](std::size_t from,std::size_t to){
        for(std::size_t i=from;i<to;++i)if((reach=visit(i,data[i]))<0)return false;
        return true;
    };
    if constexpr(!std::is_same_v<decltype(GridOf(all)),std::nullptr_t>)if(const auto* grid=GridOf(all)){
        bool usable=reach>0;
        for(unsigned a=0;a<3;++a)usable=usable&&std::isfinite(origin[a])&&std::isfinite(direction[a]);
        const float flat=std::max(std::abs(direction[0]),std::abs(direction[2]));
        if(usable&&reach*flat<64*grid->cell()){
            const auto list=[&](const std::uint32_t* at,const std::uint32_t* end){
                for(;at!=end;++at)if((reach=visit(std::size_t{*at},data[*at]))<0)return false;
                return true;
            };
            if(!list(grid->everywhere().data(),grid->everywhere().data()+grid->everywhere().size()))return;
            const float step=flat>1e-4F?grid->cell()/flat:reach;
            typename std::remove_cvref_t<decltype(*grid)>::Cells before;
            for(float from=0;from<reach;from+=step){
                const float to=std::min(from+step,reach);
                const float ax=origin[0]+direction[0]*from,bx=origin[0]+direction[0]*to,az=origin[2]+direction[2]*from,bz=origin[2]+direction[2]*to;
                const auto c=grid->At(std::min(ax,bx)-kRaySlack,std::max(ax,bx)+kRaySlack,std::min(az,bz)-kRaySlack,std::max(az,bz)+kRaySlack);
                for(int z=c.z0;z<=c.z1;++z)for(int x=c.x0;x<=c.x1;++x){
                    if(x>=before.x0&&x<=before.x1&&z>=before.z0&&z<=before.z1)continue;
                    const auto cell=grid->Cell(x,z);
                    if(!list(cell.first,cell.second))return;
                }
                before=c;
            }
            if(!grid->TailKnown(size)){(void)walk(grid->covered(),size);return;}
            for(const auto& run:grid->runs()){
                float enter=0,leave=reach;bool meets=true;
                for(unsigned a=0;a<3&&meets;++a){
                    const float low=run.low[a]-kRaySlack-origin[a],high=run.high[a]+kRaySlack-origin[a];
                    if(std::abs(direction[a])<1e-6F){meets=low<=0&&high>=0;continue;}
                    const float p=low/direction[a],q=high/direction[a];
                    enter=std::max(enter,std::min(p,q));leave=std::min(leave,std::max(p,q));
                }
                if(meets&&enter<=leave&&!walk(run.first,run.first+run.count))return;
            }
            return;
        }
    }
    (void)walk(0,size);
}

}  // namespace hpvr::quest::collision
