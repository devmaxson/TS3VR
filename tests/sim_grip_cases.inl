#include "sim_grip.h"

namespace ts3vr {
// This executable links no game bridge. Keep the game acknowledgement distinct
// from the request so delayed and rejected starts are observable here too.
namespace grip_test {
StockSimGripSnapshot snapshot{}, companion{};
StockSimGripOperation last{};
unsigned pulses = 0;
unsigned direct = GrabAll;
}
unsigned vr_direct_grabs() { return grip_test::direct; }
bool stock_sim_grip_snapshot(StockSimGripSnapshot& value, unsigned slot) {
    value = slot ? grip_test::companion : grip_test::snapshot;
    return true;
}
bool stock_sim_grip_probes(uint32_t, unsigned, const float[6]) { return true; }
bool stock_sim_grip_request(uint32_t world, uint64_t id, StockSimGripOperation op,
                            float, float, float, uint32_t& sequence, const StockSimGripFrame&, unsigned slot) {
    auto& stock = slot ? grip_test::companion : grip_test::snapshot;
    CHECK(id == (slot ? 7 : 8) && world == 5);
    if (stock.sequence != stock.acknowledged) return false;
    sequence = ++stock.sequence;
    grip_test::last = op;
    return true;
}
bool openxr_session_ui_haptic(uint32_t, float) {
    ++grip_test::pulses;
    return true;
}
} // namespace ts3vr

void test_sim_trigger_ownership() {
    using namespace ts3vr;
    CHECK(!valid_direct_grabs(-1) && !valid_direct_grabs(8) && VrOptions{}.direct_grabs==7);
    CHECK(VrOptions{}.pie_anchor==1 && VrOptions{}.pie_stick==1 && VrOptions{}.pie_size==85 && VrOptions{}.wrist_angle==0);
    for (unsigned mask=0; mask<=7; ++mask) {
        CHECK(valid_direct_grabs(mask));
        CHECK(!direct_object_enabled(mask,0) && !direct_object_enabled(mask,4));
        CHECK(direct_object_enabled(mask,1)==bool(mask&2));
        CHECK(direct_object_enabled(mask,2)==bool(mask&4));
        CHECK(direct_object_enabled(mask,3)==bool(mask&4));
    }
    {
        GripRestoration cue{};
        cue.actor=82;cue.expires=900;cue.feet={0,1.29f,0};cue.up={0,1,0};cue.right={-1,0,0};
        const UiVec child{.09f,1.03f,-.139f};
        CarriedRoot sample{};
        const auto seen=[&](uint64_t frame,UiVec p){
            return sample.observe(frame,cue,p,cue.right,cue.up);
        };
        CHECK(!seen(100,child) && !seen(101,child)); // carrier missing
        CHECK(!seen(101,{}) && !seen(101,child));
        CHECK(!seen(102,{}) && seen(102,child));
        CHECK(!seen(102,{.24f,1.05f,-.10f}) && !seen(103,child)); // ambiguous
        CHECK(!seen(103,{}));
        cue.actor=83;
        CHECK(!seen(104,child)); // another Sim in the same slot
    }
    for (unsigned h=0; h<2; ++h) {
        SimGripSpace space{};
        space.x = {0,0,-8}; space.y = {0,8,0}; space.z = {8,0,0};
        const auto level = space.axes(ui_euler(90,0,0));
        CHECK(std::abs(level.rz+1)<.0001f && std::abs(level.uy-1)<.0001f);
        const auto rolled = space.axes(ui_mul(ui_euler(0,0,90),ui_euler(90,0,0)));
        CHECK(std::abs(rolled.ry-1)<.0001f && std::abs(rolled.uz-1)<.0001f);
        const float curl = sim_grip_index_curl(7.75f);
        CHECK(curl>sim_grip_index_curl(1) && curl<sim_grip_index_curl(60));
        const auto a=sim_grip_pads(h,curl), b=sim_grip_pads(1-h,curl);
        CHECK(a.x==-b.x && a.y==b.y && a.z==b.z);
        OpenXRControllerHandState pinch{};
        pinch.trigger_value=1;
        const auto free=sim_grip_fingers(pinch,curl);
        pinch.grip_value=1;
        const auto closed=sim_grip_fingers(pinch,curl);
        CHECK(free[0]==closed[0] && free[1]==closed[1] && free[1]==curl);
        for(unsigned j=2;j<5;++j) CHECK(closed[j]>.95f && free[j]<.2f);
        // The visual root at every age must take its contact point to
        // the pad, even when the wrist and the world scale both changed.
        for(float scale : {1.f,7.75f,60.f}) {
            SimGripSpace live{};
            live.scale=scale;
            live.x={scale,0,0};live.y={0,scale,0};live.z={0,0,scale};
            live.available=true;
            CHECK(pinch_tool_matches(1,false) && !pinch_tool_matches(1,true));
            CHECK(pinch_tool_matches(2,true) && pinch_tool_matches(3,true));
            CHECK(!pinch_tool_matches(2,false) && !pinch_tool_matches(3,false));
            CHECK(!pinch_tool_matches(0,false) && !pinch_tool_matches(0,true) && !pinch_tool_matches(5,true));
            CHECK(pinch_drop_surface(1,72,72,true,true));
            CHECK(!pinch_drop_surface(1,72,72,true));
            CHECK(!pinch_drop_surface(1,72,72,false,true));
            CHECK(!pinch_drop_surface(1,73,72,true,true));
            CHECK(!pinch_drop_surface(1,0,0,true,true));
            CHECK(!pinch_drop_surface(1,UINT64_MAX,UINT64_MAX,true,true));
            CHECK(!pinch_drop_surface(2,72,72,true,true));
            CHECK(pinch_drop_surface(5,0,72,false));
            CHECK(pinch_drop_surface(6,0,72,true) && !pinch_drop_surface(6,0,72,false));
            CHECK(pinch_drop_surface(3,88,72,true) && pinch_drop_surface(17,88,72,true));
            CHECK(pinch_drop_surface(2,88,72,true) && !pinch_drop_surface(2,72,72,true));
            CHECK(!pinch_drop_surface(2,0,72,true) && !pinch_drop_surface(9,88,72,true));
            CHECK(!pinch_drop_surface(0,0,72,true) && !pinch_drop_surface(1,88,72,true));
            StockSimGripActor prop{67,.022f,0,0};
            OpenXRControllerPose pick{};
            CHECK(pinch_pick_pose(live,{},&prop,pick));
            const auto tip=ui_pose(pick);
            CHECK(ui_length(live.world(tip.p+ui_rotate(tip.q,{0,0,-.135f}))-UiVec{.022f,0,0})<.0001f);
            UiPose catalog{};
            catalog.p={0,1.29194f,-.500733f};
            catalog.q=ui_euler(-28,0,0);
            CHECK(pinch_clear_of_panel(catalog,{.096f,1.347f,-.464f}));
            CHECK(!pinch_clear_of_panel(catalog,catalog.p));
            CHECK(!pinch_clear_of_panel(catalog,catalog.p+UiVec{0,0,.020f}));
            CHECK(!pinch_clear_of_panel(catalog,catalog.p+UiVec{0,-.14f,.041f}));
            const auto across=ui_euler(-12,73,4);
            CHECK(pinch_pick_pose(live,{},&prop,pick,&across));
            const auto oblique=ui_pose(pick);
            const float length=std::clamp(.65f/live.scale,.035f,.135f);
            CHECK(ui_length(live.world(oblique.p+ui_rotate(oblique.q,{0,0,-length}))-UiVec{.022f,0,0})<.0001f);
            CHECK(!pinch_side_due(119,350,false,false,true));
            CHECK(pinch_side_due(120,350,false,false,true));
            CHECK(!pinch_side_due(125,350,false,false,false));
            CHECK(!pinch_side_due(174,350,false,false,false));
            CHECK(pinch_side_due(175,350,false,false,false));
            CHECK(!pinch_side_due(176,350,true,false,false));
            CHECK(!pinch_side_due(351,350,false,false,false));
            CHECK(!pinch_side_due(121,350,true,false,true));
            CHECK(!pinch_side_due(130,350,false,true,true));
            CHECK(!pinch_side_due(351,350,false,false,true));
            CHECK(!pinch_side_due(120,0,false,false,true));
            prop.x=.28f;
            CHECK(!pinch_pick_pose(live,{},&prop,pick,&across));
            CHECK(!pinch_pick_pose(live,{},&prop,pick));
            prop.x=0;prop.id=0;
            CHECK(!pinch_pick_pose(live,{},&prop,pick));
            live.navigating=true;
            CHECK(!pinch_pick_pose(live,{},nullptr,pick));
        live.navigating=false;
            const auto rotation=ui_mul(ui_euler(0,0,17),ui_euler(90,0,0));
            pinch.grip.orientation_x=rotation.x;pinch.grip.orientation_y=rotation.y;
            pinch.grip.orientation_z=rotation.z;pinch.grip.orientation_w=rotation.w;
            const auto target=live.world(ui_rotate(rotation,sim_grip_pads(h,sim_grip_index_curl(scale))));
            {
                GripFlight flight;
                float segment[26]{0,0,0,1,0,0,0,1,0,1,0, 1,0,0,1,0,0,0,1,0, 40,65516,.05f,2};
                UiVec arc[4];
                CHECK(flight_segment(segment,flight));
                CHECK(flight_local_delta(flight,0,arc));
                CHECK(ui_length(arc[3]-UiVec{.5f,.05f,0})<.0001f);
                CHECK(flight_local_delta(flight,28,arc)&&ui_length(arc[3]-UiVec{1,0,0})<.0001f);
                CHECK(!flight_local_delta(flight,120,arc));
                segment[25]=9.f;
                segment[12]=9.f;
                CHECK(flight_segment(segment,flight));
                CHECK(flight_local_delta(flight,0,arc));
                CHECK(ui_length(arc[3]-UiVec{.5f,9.05f,0})<.0001f);
                segment[25]=-1.f;
                CHECK(!flight_segment(segment,flight));
                GripRenderPair high{};
                high.airborne=2;
                high.flights[1]=flight;
                prepare_grip_bubbles(high);
                CHECK(ui_length(high.bubbles[1].shift-UiVec{.5f,9.05f,0})<.0001f);
                segment[25]=segment[12]=0.f;
                CHECK(flight_segment(segment,flight));
                segment[23]=3;
                CHECK(!flight_segment(segment,flight));
                GripMarkerTarget marker;
                UiVec rotate[4]{{0,1,0},{-1,0,0},{0,0,1},{}};
                marker.follow(flight.body,rotate);CHECK(!marker.ready);
                flight.body.selected=true;marker.follow(flight.body,rotate);
                CHECK(marker.ready&&marker.shift.x<-.5f&&marker.shift.y<-.5f);
                GripRenderPair early{};
                early.airborne=2;
                early.flights[1]=flight;
                prepare_grip_bubbles(early);
                CHECK(ui_length(early.bubbles[0].shift)==0);
                CHECK(ui_length(early.bubbles[1].shift-UiVec{.5f,.05f,0})<.0001f);
                GripBubbleTarget talk;
                UiVec motion[4]{{1,0,0},{0,1,0},{0,0,1},{.63f,-.2f,.05f}};
                talk.follow(flight.body,motion);
                CHECK(ui_length(talk.shift-motion[3])<.00001f);
                talk.follow(flight.body,rotate);
                CHECK(ui_length(talk.source+talk.shift-UiVec{-1.53f,0,0})<.00001f);
                std::array<GripBubbleTarget,2> heads{};
                heads[1]=talk;
                const auto oldHead=talk.source+UiVec{.9f,0,0};
                heads[1].remember(oldHead);
                CHECK(heads[1].moving());
                CHECK(match_grip_bubble(oldHead+UiVec{.06f,0,0},heads)==GripBubbleTarget::max_references+1);
                CHECK(match_grip_bubble(oldHead+UiVec{0,2,0},heads)==-1);
                CHECK(ui_length(oldHead+heads[1].offset(1)-talk.source-talk.shift)<.00001f);
                heads[0].source=oldHead;
                heads[0].remember(oldHead);
                CHECK(match_grip_bubble(oldHead,heads)==0);
                GripTurn filter;
                auto rendered=pinch;
                const auto pad=sim_grip_pads(h,sim_grip_index_curl(scale));
                filter.align(rendered,pad,1,5);
                const auto wrist=ui_mul(ui_euler(0,0,6),rotation);
                rendered.grip.orientation_x=wrist.x;rendered.grip.orientation_y=wrist.y;
                rendered.grip.orientation_z=wrist.z;rendered.grip.orientation_w=wrist.w;
                const auto before=stock_hand_controller_pose(rendered);
                filter.align(rendered,pad,1.016,5);
                const auto after=stock_hand_controller_pose(rendered);
                CHECK(ui_length(before.p+ui_rotate(before.q,pad)-after.p-ui_rotate(after.q,pad))<.00001f);
                const auto angle=ui_mul(after.q,ui_inverse(before.q));
                CHECK(angle.z<-.01f && angle.z>-.029f);
                // No residue after a coordinate-space reset or a long gap.
                rendered=pinch;
                filter.align(rendered,pad,1.032,6);
                CHECK(ui_length(ui_pose(rendered.grip).p)<.00001f);
                CHECK(std::abs(ui_mul(ui_pose(rendered.grip).q,ui_inverse(rotation)).z)<.00001f);
                filter.align(rendered,pad,1.4,6);
                CHECK(ui_length(ui_pose(rendered.grip).p)<.00001f);
            }
            for(float height : {.14f,.28f,.98f,1.25f,1.334f}) {
                SimGripBody body{target-UiVec{.03f,height,0},{1,0,0},{0,1,0},height,1.f,100};
                UiVec delta[4];
                CHECK(grip_root_matches(body,body.feet,body.right,body.up));
                CHECK(!grip_root_matches(body,body.feet+UiVec{0,0,.005f},body.right,body.up));
                CHECK(grip_local_delta(body,live,pinch,h,delta));
                CHECK(ui_length(body.feet+delta[3]+delta[1]*height-target)<.00001f);
                CHECK(std::abs(ui_dot(delta[0],delta[1]))<.00001f);
                CHECK(std::abs(ui_length(delta[2])-1)<.00001f);
                body.feet.y-=4.f;
                body.lift=4.f;
                CHECK(grip_local_delta(body,live,pinch,h,delta));
                CHECK(ui_length(body.feet+delta[3]+delta[1]*height-target)<.00001f);
                body.feet.x+=scale*.16f;
                CHECK(grip_local_delta(body,live,pinch,h,delta));
                CHECK(ui_length(body.feet+delta[3]+delta[1]*height-target)<.00001f);
                body.feet.x+=std::max(.72f,scale*.25f);
                CHECK(!grip_local_delta(body,live,pinch,h,delta));
                CHECK(grip_visual_delta(body,live,pinch,h,101,delta));
                CHECK(ui_length(delta[0]-UiVec{1,0,0})<.00001f);
                CHECK(ui_length(delta[3]-UiVec{0,4,0})<.00001f);
                CHECK(!grip_visual_delta(body,live,pinch,h,body.tick+sim_grip_fresh_ms,delta));
                body.lift=0.f;
                CHECK(!grip_visual_delta(body,live,pinch,h,101,delta));
            }
        }
        grip_test::companion = {};
        SimGripInput grip;
        auto& stock = grip_test::snapshot;
        stock = {};
        stock.world = 5;
        stock.count = 2;
        stock.actors[0] = {7,.17f,0,0};
        stock.actors[1] = {8,0,0,0};
        OpenXRControllerSnapshot input{};
        input.session_focused = input.sample_complete = true;
        auto& hand = input.hands[h];
        hand.active = hand.trigger_active = hand.grip_active = true;
        hand.grip.action_active = hand.grip.position_valid = hand.grip.orientation_valid = true;
        hand.grip.position_tracked = hand.grip.orientation_tracked = true;
        std::array<UiVec,2> palms{};
        uint64_t now = GetTickCount64();
        auto tick = [&](bool trigger, bool panel=false) {
            hand.trigger_pressed = trigger;
            grip.update(input, palms, {panel,panel}, true, hand.grip_pressed, 1, now+=16);
        };
        // Stock may take longer than 3.6 seconds to finish putting away
        // a phone. Waiting never grabs the other hand, pulses or throws.
        for (int scenario=0; scenario<7; ++scenario) {
            SimGripInput pending;
            const auto pulsesBefore=grip_test::pulses;
            auto sample = [&](bool trigger) {
                hand.trigger_pressed = trigger;
                pending.update(input, palms, {}, true, false, 1, now+=65);
            };
            sample(false);
            sample(true);
            CHECK(stock.sequence==1 && grip_test::last==StockSimGripOperation::Begin);
            for (int i=0;i<64;++i) {
                stock.acknowledged=stock.sequence;
                stock.result=StockSimGripResult::Waiting;
                sample(true);
                CHECK(grip_test::last==StockSimGripOperation::RetryBegin);
                CHECK(stock.sequence==stock.acknowledged+1 && sim_grip_first_hand()==-1);
                CHECK(grip_test::pulses==pulsesBefore);
            }
            if (scenario==4 || scenario==6) {
                stock.pose[23]=4.f;
                stock.pose[22]=scenario==4?1.f:2.f;
                // The targeted actor (8) moved after contact; actor 7 is still first.
                stock.actors[1].y=.093f;
                for (int i=0;i<80;++i) {
                    stock.acknowledged=stock.sequence;
                    sample(true);
                    CHECK(stock.sequence==stock.acknowledged+1 && sim_grip_first_hand()==-1);
                }
                UiVec published{};
                const unsigned expected=scenario==4?5u:6u;
                CHECK(grip_tip_world_point(stock.world,input.reference_space_generation,expected,now,published));
                CHECK(!grip_tip_world_point(stock.world+1,input.reference_space_generation,expected,now,published));
                CHECK(!grip_tip_world_point(stock.world,input.reference_space_generation+1,expected,now,published));
                CHECK(!grip_tip_world_point(stock.world,input.reference_space_generation,expected,now+700,published));
                CHECK(ui_length(published-UiVec{0,.093f,0})<.0001f);
                stock.actors[1].y=0;
                stock.pose[22]=stock.pose[23]=0.f;
                stock.acknowledged=stock.sequence;
                stock.result=StockSimGripResult::Held;
                sample(true);
                CHECK(sim_grip_first_hand()==int(h) && grip_test::pulses==pulsesBefore+1);
                sample(false);
                CHECK(grip_test::last==StockSimGripOperation::Place);
            } else if (scenario==5 || scenario==3) {
                if (scenario==5) {
                    stock.pose[23]=4.f;
                    stock.pose[22]=1.f;
                    for (int i=0;i<395;++i) {
                        stock.acknowledged=stock.sequence;
                        sample(true);
                        CHECK(stock.sequence==stock.acknowledged+1);
                    }
                }
                now+=4000;
                stock.acknowledged=stock.sequence;
                sample(true);
                sample(true);
                CHECK(grip_test::pulses==pulsesBefore+1 && sim_grip_first_hand()==-1);
                CHECK(stock.sequence==stock.acknowledged);
            } else {
                if (scenario==1) sample(false); // reply in flight
                stock.acknowledged=stock.sequence;
                if (scenario!=2) stock.result=StockSimGripResult::Held;
                sample(scenario==0);
                if (scenario==0) {
                    CHECK(sim_grip_first_hand()==int(h) && grip_test::pulses==pulsesBefore+1);
                    sample(false);
                    CHECK(grip_test::last==StockSimGripOperation::Place);
                } else {
                    CHECK(grip_test::last==(scenario==1 ? StockSimGripOperation::Cancel :
                           StockSimGripOperation::RetryBegin));
                    CHECK(sim_grip_first_hand()==-1 && grip_test::pulses==pulsesBefore);
                }
            }
            stock.pose[22]=stock.pose[23]=0.f;
            stock.acknowledged=stock.sequence=0;
            stock.result=StockSimGripResult::None;
        }
        // Neither hand may start a hidden Sim transaction or vibrate when
        // only object grips are enabled. Re-enabling requires a fresh press.
        const auto quiet=grip_test::pulses;
        grip_test::direct=GrabLiveObjects | GrabBuildBuyObjects;
        tick(false); tick(true);
        grip_test::direct=GrabAll;
        tick(true);
        CHECK(stock.sequence==0 && grip_test::pulses==quiet && sim_grip_first_hand()==-1);
        grip=SimGripInput{};
        tick(true); // A held trigger on entry is never a grab.
        tick(false);
        hand.grip_pressed = true;
        tick(false);
        hand.grip_pressed = false;
        tick(true,true);
        tick(true);
        CHECK(!stock.sequence);
        tick(false);
        palms[h].x = .9f;
        tick(true);
        CHECK(!stock.sequence);
        palms[h].x = 0;
        tick(false);
        tick(true);
        CHECK(stock.sequence == 1 && grip_test::last == StockSimGripOperation::Begin);
        CHECK(sim_grip_first_hand() == -1);
        stock.acknowledged = 1;
        stock.result = StockSimGripResult::Held;
        const auto pulses = grip_test::pulses;
        tick(true);
        CHECK(sim_grip_first_hand() == int(h) && grip_test::pulses == pulses+1);
        grip_test::direct=0; // changing settings cannot strand a held Sim
        // An expensive stereo frame is not tracking loss. Stale
        // transforms must neither release the Sim nor send a new Move.
        const auto seq = stock.sequence;
        grip.update(input, palms, {}, true, false, 1, now+=520, false);
        CHECK(stock.sequence == seq && sim_grip_first_hand() == int(h));
        hand.grip_pressed = true;
        tick(true);
        CHECK(grip_test::last == StockSimGripOperation::Move);
        grip_test::direct=GrabAll;
        stock.acknowledged=stock.sequence;
        hand.grip_pressed=false;
        hand.grip.position_x=.03f;
        tick(true);
        auto visual=input;
        CHECK(!match_grip_visual(visual,int(h),now)); // Ignore navigation.
        stock.acknowledged=stock.sequence;
        hand.grip.position_x=.08f;
        tick(true);
        visual=input;
        CHECK(!match_grip_visual(visual,int(1-h),now));
        CHECK(match_grip_visual(visual,int(h),now+102)); // one long Stock tick
        CHECK(!match_grip_visual(visual,int(h),now+150));
        ++visual.reference_space_generation;
        CHECK(!match_grip_visual(visual,int(h),now));
        visual=input;
        CHECK(match_grip_visual(visual,int(h),now));
        CHECK(visual.hands[h].grip.position_x==.03f && hand.grip.position_x==.08f);
        // A second XR sample before Stock consumes .08 must still show .03.
        hand.grip.position_x=.11f;
        tick(true);
        visual=input;
        CHECK(match_grip_visual(visual,int(h),now));
        CHECK(visual.hands[h].grip.position_x==.03f && hand.grip.position_x==.11f);
        // Lose tracking before the pending Move is acknowledged.
        hand.grip.position_tracked = false;
        tick(true);
        stock.acknowledged = stock.sequence;
        hand.grip.position_tracked = true;
        tick(true);
        CHECK(grip_test::last == StockSimGripOperation::Cancel);
        CHECK(sim_grip_first_hand() == -1 && grip_test::pulses == pulses+1);
        stock.acknowledged = stock.sequence;
        stock.result = StockSimGripResult::Restored;
        tick(true);
        CHECK(grip_test::last == StockSimGripOperation::Cancel);
        tick(false);
        tick(true);
        stock.acknowledged = stock.sequence;
        stock.result = StockSimGripResult::Rejected;
        tick(true);
        CHECK(sim_grip_first_hand() == -1 && grip_test::pulses == pulses+2);
        CHECK(sim_grip_denial(h,now+120)>.85f && sim_grip_denial(h,now+350)==0);
        auto& next = input.hands[1-h];
        next = hand;
        next.trigger_pressed = false;
        tick(false);
        tick(true);
        stock.acknowledged = stock.sequence;
        stock.result = StockSimGripResult::Held;
        tick(true);
        next.trigger_pressed = true;
        palms[1-h].x = .76f;
        tick(true);
        palms[1-h].x = .08f;
        tick(true);
        CHECK(sim_grip_first_hand() == int(h)); // pre-held trigger
        next.trigger_pressed = false;
        tick(true);
        next.trigger_pressed = true;
        tick(false); // simultaneous release while a Move is in flight
        CHECK(sim_grip_first_hand() == int(1-h));
        stock.acknowledged = stock.sequence;
        tick(false);
        CHECK(grip_test::last == StockSimGripOperation::Transfer);
        CHECK(grip_test::pulses == pulses+4);
        stock.acknowledged = stock.sequence;
        next.trigger_pressed = false;
        tick(false);
        CHECK(grip_test::last == StockSimGripOperation::Place);

        // Independent simultaneous contact, both start orders. Dropping
        // tracking on the other hand must not release the first actor.
        grip=SimGripInput{};
        palms[h].x=0; palms[1-h].x=.62f;
        stock.sequence=stock.acknowledged=0;
        stock.actors[0].x=.62f;
        auto& second=grip_test::companion;
        second=stock;
        tick(false); tick(true);
        next.trigger_pressed=true;
        tick(true);
        CHECK(stock.sequence==1 && second.sequence==1);
        stock.acknowledged=second.acknowledged=1;
        stock.result=second.result=StockSimGripResult::Held;
        tick(true);
        CHECK(sim_grip_mask.load()==3);
        next.grip.position_tracked=false;
        tick(true);
        CHECK(sim_grip_holds(h) && !sim_grip_holds(1-h));
        CHECK(sim_grip_ray_hand(h)==1-h && sim_grip_ray_hand(1-h)==1-h);
        CHECK(second.sequence==2 && grip_test::last==StockSimGripOperation::Cancel);
        second.acknowledged=2; second.result=StockSimGripResult::Restored;
        stock.acknowledged=stock.sequence;
        tick(true);
        CHECK(sim_grip_denial(1-h,now+155)>.99f && sim_grip_holds(h));
        stock.acknowledged=stock.sequence;
        tick(false);
        CHECK(!sim_grip_mask.load() && grip_test::last==StockSimGripOperation::Place);
    }
}
