// Screen-space reflections of the varnished wood floors: the previous left-eye picture and its depth.
#include "reflection_hit_policy.h"

layout(set = 0, binding = 2) uniform sampler2D history_color;
layout(set = 0, binding = 3) uniform sampler2D history_depth;
layout(set = 0, binding = 4) uniform ReflectionData {
    mat4 projection;
    mat4 inverse_projection;
    vec4 eye;
    vec4 params; // strength, active UV width/height, maximum ray distance
    vec4 depth_uv; // independently sized depth history (no depth blit on Quest)
    vec4 wood_uv; // half-size trace: screen pixel to texture x/y, start of the right eye, valid
} history;

bool sceneDepthAt(vec2 uv,out float scene_depth){
    if(any(lessThan(uv,vec2(.01)))||any(greaterThan(uv,vec2(.99))))return false;
    float depth=textureLod(history_depth,uv*history.depth_uv.xy,0.0).r;
    if(depth>=.99999)return false;
    // Recover only homogeneous W; no inverse mat4 or normalize per sample.
    vec4 inverse_w=vec4(history.inverse_projection[0][3],history.inverse_projection[1][3],
                        history.inverse_projection[2][3],history.inverse_projection[3][3]);
    float reciprocal_w=dot(inverse_w,vec4(uv.x*2.0-1.0,1.0-uv.y*2.0,depth,1.0));
    if(reciprocal_w<=.00001)return false;
    scene_depth=1.0/reciprocal_w;
    return true;
}
bool sceneAt(vec4 clip,out vec2 uv,out float gap){
    if(clip.w<=0.05)return false;
    uv=vec2(clip.x/clip.w*.5+.5,.5-clip.y/clip.w*.5);
    float scene_depth;
    if(!sceneDepthAt(uv,scene_depth))return false;
    gap=clip.w-scene_depth;
    return true;
}
// Keeps the part of [enter,leave] where start+slope*t is not negative.
void clipRange(float start,float slope,inout float enter,inout float leave){
    if(slope<0.0)leave=min(leave,-start/slope);
    else if(slope>0.0)enter=max(enter,-start/slope);
    else if(start<0.0)leave=-1.0;
}
// Reflected colour and how much of it the floor shows; zero where there is nothing valid to show.
vec4 woodTrace(vec3 world_position){
    if(history.params.x<=0.0)return vec4(0.0);
    vec3 incident=normalize(world_position-history.eye.xyz);
    vec3 direction=reflect(incident,vec3(0,1,0));
    if(direction.y<.015)return vec4(0.0);
    vec3 origin=world_position+vec3(0,.035,0);
    vec4 clip_origin=history.projection*vec4(origin,1.0);
    vec4 clip_direction=history.projection*vec4(direction,0.0);
    // The part of the picture the history covers is convex in clip space and the ray is a line, so it
    // is inside for one stretch only. Steps outside it can never hit: skip them, stop after the last.
    float enter=0.0,leave=history.params.w+1.0;
    clipRange(clip_origin.w-.05,clip_direction.w,enter,leave);
    clipRange(.98*clip_origin.w-clip_origin.x,.98*clip_direction.w-clip_direction.x,enter,leave);
    clipRange(.98*clip_origin.w+clip_origin.x,.98*clip_direction.w+clip_direction.x,enter,leave);
    clipRange(.98*clip_origin.w-clip_origin.y,.98*clip_direction.w-clip_direction.y,enter,leave);
    clipRange(.98*clip_origin.w+clip_origin.y,.98*clip_direction.w+clip_direction.y,enter,leave);
    leave+=.001+leave*.001;enter-=.001+enter*.001;
    float previous=.08,previous_gap=0.0;bool in_front=false;
    // A shared mono history is deliberately used for BOTH eyes, as in MiamiVR.
    // Project once, then sixteen coarse + four bounded refinement steps.
    for(int i=1;i<=16;++i){
        float fraction=float(i)*(1.0/16.0);
        float t=.08+history.params.w*fraction*fraction;
        if(t>leave)break;
        if(t<enter){previous=t;continue;}
        vec2 uv;float gap;
        if(!sceneAt(clip_origin+clip_direction*t,uv,gap)){previous=t;in_front=false;continue;}
        if(gap>=0.0&&in_front){
            float lo=previous,hi=t,lo_gap=previous_gap,hi_gap=gap;
            for(int n=0;n<4;++n){float mid=(lo+hi)*.5;vec2 u;float d;
                // Empty/invalid history cannot establish a valid front bracket.
                if(!sceneAt(clip_origin+clip_direction*mid,u,d))return vec4(0.0);
                if(d>=0.0){hi=mid;hi_gap=d;uv=u;}else{lo=mid;lo_gap=d;}}
            if(!ReflectionHitBracketValid(lo_gap,hi_gap,clip_direction.w*(hi-lo)))return vec4(0.0);
            float hit_depth=clip_origin.w+clip_direction.w*hi-hi_gap;
            vec2 color_size=vec2(textureSize(history_color,0));
            vec2 active_size=color_size*history.params.yz;
            vec2 texel_center=floor(uv*active_size)+vec2(.5);
            float color_depth;
            if(!sceneDepthAt(texel_center/active_size,color_depth)||
               !ReflectionSameDepthLayer(hit_depth,color_depth))return vec4(0.0);
            vec2 texuv=texel_center/color_size;
            vec4 reflected=textureLod(history_color,texuv,0.0);
            // UI/wand are absent from capture. Sky/floors still cannot feed back.
            if(reflected.a>.02)return vec4(0.0);
            // Half-res history already softens the result. Do not blur across
            // an unvalidated depth edge into the dark background of a bean.
            float edge=smoothstep(.01,.12,min(min(uv.x,uv.y),min(1.0-uv.x,1.0-uv.y)));
            float fresnel=.16+.5*pow(1.0-clamp(-incident.y,0.0,1.0),3.0);
            float fade=1.0-smoothstep(history.params.w*.6,history.params.w,hi);
            return vec4(reflected.rgb,clamp(history.params.x*fresnel*edge*fade,0.0,.65));
        }
        in_front=gap<0.0;previous=t;previous_gap=gap;
    }
    return vec4(0.0);
}
