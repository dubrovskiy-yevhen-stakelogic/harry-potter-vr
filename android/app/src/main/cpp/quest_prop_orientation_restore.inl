// Props are cooked with the authored rotation (quest_authored_pose.h), so nothing is turned at
// load: this pass checks the cooked cauldron ranges and derives the outlet of the tipped
// cauldron. Include after PreparedGeometry; call once before transferring its vectors.
struct PropOrientationRestoreStats {
    bool valid=false,already_applied=false;
    const char* error="";
    std::size_t props=0,vertices=0;
};
struct CauldronTipPose {
    bool valid=false;
    std::array<float,3> mouth{},direction{};
};
CauldronTipPose PreparedCauldronTip(const PreparedGeometry&,const ChallengeProp&);

namespace prop_orientation_restore {
using Point=std::array<float,3>;
Point Position(const GpuVertex& vertex){
    return {vertex.position[0],vertex.position[1],vertex.position[2]};
}
}

PropOrientationRestoreStats RestorePreparedPropOrientations(PreparedGeometry& geometry){
    PropOrientationRestoreStats stats;
    const auto fail=[&](const char* error){stats.error=error;return stats;};
    if(geometry.prop_orientation_restored){stats.valid=true;stats.already_applied=true;return stats;}
    const auto begin=std::size_t(geometry.map_vertices),count=std::size_t(geometry.fixture_vertices);
    if(begin>geometry.vertices.size()||count>geometry.vertices.size()-begin||begin%3||count%3)
        return fail("invalid prepared fixture span");
    const auto end=begin+count;
    const auto inside=[&](std::size_t first,std::size_t size){
        return size&&first>=begin&&first<=end&&size<=end-first&&first%3==0&&size%3==0;};
    for(const auto& prop:geometry.challenge_props){
        if(prop.name!="hprops.bronzecauldron")continue;
        if(!prop.cauldron||!inside(prop.first,prop.count)||
            !prop.animation_frames||prop.animation_frames>256||!prop.settled_frames||prop.settled_frames>256||
            !inside(prop.animation_first,std::size_t(prop.count)*prop.animation_frames)||
            !inside(prop.settled_first,std::size_t(prop.count)*prop.settled_frames))
            return fail("invalid cauldron animation range");
        ++stats.props;
        stats.vertices+=std::size_t(prop.count)*(1U+prop.animation_frames+prop.settled_frames);
    }
    stats.valid=true;geometry.prop_orientation_restored=true;
    for(auto& prop:geometry.challenge_props)if(prop.cauldron){
        const auto tip=PreparedCauldronTip(geometry,prop);prop.cauldron_tip_valid=tip.valid;
        prop.cauldron_mouth=tip.mouth;prop.cauldron_direction=tip.direction;
    }
    return stats;
}

// Pair the original rim/base rest vertices with their corresponding vertices
// in the settled frame. This is a one-time topology query, not a
// hardcoded wick/mesh offset or work performed while rendering a frame.
CauldronTipPose PreparedCauldronTip(const PreparedGeometry& geometry,const ChallengeProp& prop){
    using namespace prop_orientation_restore;
    CauldronTipPose result;
    const std::size_t first=prop.first,settled=prop.settled_first,count=prop.count;
    if(!geometry.prop_orientation_restored||!prop.cauldron||!prop.settled_frames||!count||count>65536||
        first>geometry.vertices.size()||count>geometry.vertices.size()-first||
        settled>geometry.vertices.size()||count>geometry.vertices.size()-settled)return result;
    float low=10000,high=-10000;
    for(std::size_t i=0;i<count;++i){const float y=geometry.vertices[first+i].position[1];
        if(!std::isfinite(y))return result;low=std::min(low,y);high=std::max(high,y);}
    if(high-low<.01F)return result;
    std::map<Point,Point> rim,base;
    const float tolerance=std::max(.0001F,(high-low)*.001F);
    for(std::size_t i=0;i<count;++i){const auto rest=Position(geometry.vertices[first+i]);
        const auto posed=Position(geometry.vertices[settled+i]);
        for(float value:rest)if(!std::isfinite(value))return result;
        for(float value:posed)if(!std::isfinite(value))return result;
        if(rest[1]>=high-tolerance)rim.emplace(rest,posed);
        if(rest[1]<=low+tolerance)base.emplace(rest,posed);
    }
    if(rim.size()<3||base.empty())return result;
    const auto center=[](const auto& points){Point total{};for(const auto& [rest,posed]:points){(void)rest;
        for(unsigned axis=0;axis<3;++axis)total[axis]+=posed[axis]/float(points.size());}return total;};
    result.mouth=center(rim);auto direction=SubtractVector(result.mouth,center(base));direction[1]=0;
    if(!NormalizeVector(direction,&result.direction))return {};
    result.valid=true;return result;
}
