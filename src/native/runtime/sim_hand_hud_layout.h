#pragma once
#include <array>
#include <algorithm>
#include <cstdint>

namespace ts3vr {

// Shared positions in metres on the existing hand panel, before calibration.
struct SimHandHudBox {
    float x=0, y=0, width=0, height=0;
    constexpr float left() const { return x-width*.5f; }
    constexpr float right() const { return x+width*.5f; }
    constexpr float top() const { return y+height*.5f; }
    constexpr float bottom() const { return y-height*.5f; }
};
inline constexpr float live_hand_bottom=-.0785f;
inline constexpr float household_x=-.087f, household_size=.030f, household_pitch=.033f;
inline constexpr float live_hand_mode_size=.051f, live_hand_mode_pitch=.053f;
inline constexpr SimHandHudBox live_hand_build{-.044f,live_hand_bottom+live_hand_mode_size*.5f,
                                                live_hand_mode_size,live_hand_mode_size};
inline constexpr SimHandHudBox live_hand_buy{live_hand_build.x,live_hand_build.y+live_hand_mode_pitch,
                                              live_hand_mode_size,live_hand_mode_size};
inline constexpr SimHandHudBox live_hand_live{live_hand_buy.x,live_hand_buy.y+live_hand_mode_pitch,
                                               live_hand_mode_size,live_hand_mode_size};
inline constexpr float live_hand_width=.080f;
inline constexpr SimHandHudBox live_hand_wishes{live_hand_build.right()+.003f+live_hand_width*.5f,
                                                0,live_hand_width,.157f};
inline constexpr SimHandHudBox live_hand_walls{live_hand_wishes.x+.0165f,live_hand_bottom+.022f,.038f,.038f};
// Keep the floor pair and the wall icon equally tall, with the original silhouette.
inline constexpr float live_hand_floor_gap=.0014f;
inline constexpr float live_hand_floor_height=(live_hand_walls.height-live_hand_floor_gap)*.5f;
inline constexpr float live_hand_floor_width=live_hand_floor_height*(.041f/.025f);
inline constexpr float live_hand_floor_offset=(live_hand_floor_height+live_hand_floor_gap)*.5f;
inline constexpr SimHandHudBox live_hand_floor_down{live_hand_wishes.x-.0195f,live_hand_walls.y-live_hand_floor_offset,
                                                     live_hand_floor_width,live_hand_floor_height};
inline constexpr SimHandHudBox live_hand_floor_up{live_hand_floor_down.x,live_hand_walls.y+live_hand_floor_offset,
                                                   live_hand_floor_width,live_hand_floor_height};
inline constexpr SimHandHudBox live_hand_walls_choice{live_hand_walls.x,live_hand_bottom-.020f,.030f,.030f};
inline constexpr SimHandHudBox sim_hand_hud_toggle{live_hand_wishes.right()+.0095f,live_hand_wishes.y,.022f,.028f};
inline constexpr float live_hand_moodlets_width=.144f;
inline constexpr SimHandHudBox live_hand_moodlets{sim_hand_hud_toggle.right()+live_hand_moodlets_width*.5f-.001f,
                                                   sim_hand_hud_toggle.y,live_hand_moodlets_width,.084f};
inline constexpr float live_hand_center_x=(household_x-household_size*.5f+live_hand_wishes.right())*.5f;
inline constexpr float live_hand_center_y=(live_hand_live.top()+live_hand_bottom)*.5f;
inline constexpr uint64_t sim_hand_hud_glide_ms=300; // Stock NotificationManager Glide time.

constexpr float household_portrait_y(unsigned rank,unsigned count) {
    return live_hand_bottom+household_size*.5f+float(count-1-rank)*household_pitch;
}

// One atlas slot holds the main panel, the fixed effects drawer and the paging buttons.
inline constexpr float sim_hand_hud_atlas_width=832.f, sim_hand_hud_atlas_height=768.f;
inline constexpr SimHandHudBox sim_hand_hud_wishes_image{live_hand_width*1656.f,260.f,live_hand_width*3312.f,520.f};
inline constexpr SimHandHudBox sim_hand_hud_moodlets_image{202.f,646.f,404.f,236.f};
struct SimHandHudGlide {
    float start=0, start_control=0;
    uint64_t changed=0;
    bool opening=false;

    float phase(uint64_t now) const {
        return std::min(1.f,float(now>=changed?now-changed:0)/float(sim_hand_hud_glide_ms));
    }

    float fraction(uint64_t now) const {
        const float target=opening?1.f:0.f;
        if(!changed)return target;
        const float t=phase(now), rest=1.f-t;
        return rest*rest*(rest*start+3.f*t*start_control)+t*t*(3.f-2.f*t)*target;
    }

    float advance(uint64_t now,uint64_t requested_at,bool open) {
        if(!requested_at){*this={0,0,0,open};return fraction(now);}
        if(requested_at!=changed || open!=opening) {
            const float t=changed?phase(requested_at):1.f, rest=1.f-t;
            const float target=opening?1.f:0.f;
            const float incoming=rest*(rest*(start_control-start)+2.f*t*(target-start_control));
            start=fraction(requested_at);
            // Carry momentum from an interrupted glide, bounded by the track.
            // A glide starting at rest retains the original ease and duration.
            start_control=std::clamp(start+incoming,0.f,1.f);
            changed=requested_at;
            opening=open;
        }
        return fraction(now);
    }
};

// Slot 6 is the mood meter. The existing hit IDs remain stable.
inline constexpr unsigned sim_hand_meter_slot=6;
inline constexpr unsigned sim_hand_moodlets_slot=7;
inline constexpr unsigned sim_hand_task_toggle=8, sim_hand_task_body=9;
inline constexpr unsigned sim_hand_wish_previous=10, sim_hand_wish_next=11;
// The frame starts two atlas texels inside its transparent gutter. Hide
// the tracker at the outer stroke, leaving only its toggle over the rim.
// The closed right edge sits entirely behind the wish panel, including
// the gap under the toggle. This same offset drives the frame and every cell.
inline constexpr float sim_hand_drawer_travel(float reveal){
    return (live_hand_moodlets.right()-live_hand_wishes.right())*(1.f-reveal);
}
inline constexpr float sim_hand_task_seam=live_hand_moodlets.top()-
    2.f*live_hand_moodlets.height/sim_hand_hud_moodlets_image.height;
constexpr float sim_hand_native_skew(unsigned slot) {
    return slot==0?10.f/66.f:slot==5?5.f/104.f:0.f;
}
constexpr bool sim_hand_drawer(unsigned slot) {
    return slot==sim_hand_meter_slot || slot==sim_hand_moodlets_slot || slot==sim_hand_task_toggle || slot==sim_hand_task_body;
}
constexpr bool sim_hand_wish_page(unsigned slot) {
    return slot==sim_hand_wish_previous || slot==sim_hand_wish_next;
}
constexpr SimHandHudBox sim_hand_arrow_image(bool next,bool lit,bool enabled=true) {
    // One tall native-style tab on each side, including a noninteractive pair.
    const float arrow_row=enabled?(lit?1.f:0.f):2.f;
    return {372.f+(next?88.f:0.f),92.f+arrow_row*174.f,80.f,158.f};
}
inline constexpr auto make_sim_hand_hud_boxes() {
    std::array<SimHandHudBox,12> box{};
    const float x=live_hand_wishes.x;
    const float side=.0265f;
    const float off=(side+.001f)*.5f;
    const float lower=-.035f+side*.5f;
    const float upper=lower+side+.001f;
    for(unsigned i=0;i<4;++i)
        box[1+i]={x+(i%2?off:-off),i<2?upper:lower,side,side};
    const float edge=box[1].top()+.0015f;
    const float offer_top=.046f;
    const float arrow=.013f;
    const float offer_y=(edge+offer_top)*.5f;
    const float offer_w=.033f;
    box[0]={x,offer_y,offer_w,offer_top-edge};
    const float step=(offer_w+arrow)*.5f+.0015f;
    box[sim_hand_wish_previous]={x-step,offer_y,arrow,box[0].height};
    box[sim_hand_wish_next]={x+step,offer_y,arrow,box[0].height};
    box[5]={x,.061f,4*off-.001f,.027f};
    // Stock draws the translucent tracker separately behind the upper lip of
    // the effects panel. The 191 x 80 panel contains the 18 x 22 toggle at
    // (164,57). It extends 14 pixels below the top of the effects frame.
    const float unit=.099f/191.f;
    const float bottom=live_hand_moodlets.top()-14.f*unit;
    box[sim_hand_task_body]={live_hand_moodlets.x,bottom+40.f*unit,191.f*unit,80.f*unit};
    box[sim_hand_task_toggle]={box[sim_hand_task_body].left()+173.f*unit,bottom+12.f*unit,18.f*unit,22.f*unit};
    // Reserve room for the arrow in either state, with no overlapping hits.
    box[sim_hand_meter_slot]={live_hand_moodlets.left()+.0145f,live_hand_moodlets.y,.016f,.067f};
    box[sim_hand_moodlets_slot]={live_hand_moodlets.x+.008f,-.0015f,.096f,.066f};
    return box;
}
inline constexpr auto sim_hand_hud_boxes=make_sim_hand_hud_boxes();
static_assert(sim_hand_hud_wishes_image.right()<=sim_hand_hud_atlas_width);
static_assert(sim_hand_hud_boxes[0].bottom()>sim_hand_hud_boxes[1].top());
static_assert(sim_hand_hud_boxes[1].right()<sim_hand_hud_boxes[2].left());
static_assert(sim_hand_hud_boxes[1].bottom()>sim_hand_hud_boxes[3].top());
static_assert(sim_hand_hud_boxes[sim_hand_task_body].bottom()>sim_hand_hud_boxes[sim_hand_moodlets_slot].top());
static_assert(sim_hand_hud_boxes[sim_hand_wish_previous].right()<sim_hand_hud_boxes[0].left());
static_assert(sim_hand_hud_boxes[sim_hand_wish_next].left()>sim_hand_hud_boxes[0].right());
static_assert(sim_hand_hud_boxes[sim_hand_wish_previous].top()==sim_hand_hud_boxes[0].top());
static_assert(sim_hand_hud_boxes[sim_hand_wish_next].bottom()==sim_hand_hud_boxes[0].bottom());
static_assert(sim_hand_arrow_image(true,false,false).top()<=sim_hand_hud_atlas_height);
static_assert(sim_hand_arrow_image(false,false).left()>sim_hand_hud_wishes_image.right());
static_assert(sim_hand_hud_toggle.y==live_hand_wishes.y);
static_assert(live_hand_walls.height==2*live_hand_floor_height+live_hand_floor_gap);
static_assert(live_hand_buy.bottom()>live_hand_build.top());
static_assert(live_hand_live.bottom()>live_hand_buy.top());
static_assert(household_x+household_size*.5f<live_hand_build.left());
static_assert(live_hand_build.right()<live_hand_wishes.left());
static_assert(live_hand_floor_down.right()<live_hand_walls.left());
static_assert(live_hand_walls.right()<live_hand_wishes.right());
static_assert(sim_hand_hud_boxes[3].bottom()>live_hand_floor_up.top());
static_assert([] {
    for(unsigned count=1;count<=8;++count) {
        const float last=household_portrait_y(count-1,count)-household_size*.5f;
        if(last<live_hand_bottom-.00001f || last>live_hand_bottom+.00001f)return false;
        for(unsigned rank=1;rank<count;++rank)
            if(household_portrait_y(rank-1,count)-household_portrait_y(rank,count)<=household_size)return false;
    }
    return true;
}());

} // namespace ts3vr
