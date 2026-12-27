// The Menu button and the controllers in the VR menu. The rules are in hpvr/quest_vr_menu_input.h.
// Included in the anonymous namespace of xr_vulkan_smoke.cpp after GetVectorAction.

// A state is false while the button is not bound or the game is not in front.
bool MenuBoolean(auto& state,XrAction action,XrPath hand,bool focused,bool* down,bool* bound){
    XrActionStateGetInfo info{};info.type=XR_TYPE_ACTION_STATE_GET_INFO;info.action=action;info.subactionPath=hand;
    XrActionStateBoolean value{};value.type=XR_TYPE_ACTION_STATE_BOOLEAN;
    if(!CheckXr(xrGetActionStateBoolean(state.session,&info,&value),"xrGetActionStateBoolean(vr_menu)"))return false;
    *down=focused&&value.isActive&&value.currentState;
    *bound=value.isActive==XR_TRUE;
    return true;
}

bool SampleMenu(auto& state,const LocomotionInput& sticks,bool focused,bool menu_pressed,const std::array<float,2>& grips){
    auto& m=state.menu;
    vrmenu::ReadMenuButton(state,sticks,focused,menu_pressed,grips,
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    XrActionStateGetInfo info{};info.type=XR_TYPE_ACTION_STATE_GET_INFO;info.action=m.left_trigger;info.subactionPath=state.left_hand;
    XrActionStateFloat left{};left.type=XR_TYPE_ACTION_STATE_FLOAT;
    if(!CheckXr(xrGetActionStateFloat(state.session,&info,&left),"xrGetActionStateFloat(left_trigger)"))return false;
    m.sample.left_trigger=focused&&left.isActive?left.currentState:0.0F;
    bool x_bound=false,y_bound=false;
    if(!MenuBoolean(state,m.x,state.left_hand,focused,&m.sample.x,&x_bound)||
       !MenuBoolean(state,m.y,state.left_hand,focused,&m.sample.y,&y_bound))return false;
    m.sample.has_xy=x_bound&&y_bound;
    return true;
}
