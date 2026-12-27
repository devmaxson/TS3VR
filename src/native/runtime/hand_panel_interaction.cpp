#include "vr_settings.h"
#include "ensure_directory.h"
#include "panel_cost.h"
#include "sim_grip_presence.h"
#include "stock_hand_mesh.h"
#include "hand_panel_interaction.h"
#include "hand_ui_calibration.h"
#include "hand_ui_geometry.h"
#include "log.h"
#include "god_menu.h"
#include "god_navigation.h"
#include <windows.h>
#include <fstream>
#include <iomanip>

namespace ts3vr { namespace {
std::array<UiPanel,hand_panel_count> panels;
std::array<bool,2> touch_intent{};
std::array<bool,hand_panel_count> initialized{},customized{};
struct StoredPanel {bool present=false,detached=false;UiPose relative{};float scale=1,curve=0;int dock_hand=-1;bool session_lock=false,palm_side=false;};
std::array<StoredPanel,hand_panel_count> stored;
std::array<StoredPanel,hand_panel_count> legacy_stored;
std::array<std::array<StoredPanel,hand_panel_editor_modal-hand_panel_editor_first>,3> editor_stored{};
HandPanelScope editor_workspace=HandPanelScope::Gameplay;
constexpr unsigned editor_layout_stride=32;
// The existing Entry Page key belongs to the library. Choice buttons
// have their own pose and scale, even though Stock reuses the same pane.
StoredPanel entry_menu_stored;
constexpr unsigned entry_menu_key=editor_layout_stride*unsigned(HandPanelScope::Entry)+hand_panel_editor_modal;
StoredPanel* editor_stored_panel(HandPanelScope scope,unsigned slot,bool entry_choices=false){
    if(scope==HandPanelScope::Entry && slot==hand_panel_editor_first+1 && entry_choices)return &entry_menu_stored;
    if(scope==HandPanelScope::Gameplay||slot<hand_panel_editor_first||slot>=hand_panel_editor_modal)return nullptr;
    return &editor_stored[unsigned(scope)-1][slot-hand_panel_editor_first];
}
std::wstring save_identity;uint32_t save_receipt=0;
std::filesystem::path panel_store;
bool store_loaded=false;
// Membership outlives the Stock row. An empty queue has no panel or hit area.
bool queue_follows_clock=true, queue_link_known=false;
void load_panel_store(){
    if(store_loaded)return;store_loaded=true;wchar_t path[32768]{};
    if(GetEnvironmentVariableW(L"TS3VR_HAND_UI_CALIBRATION_FILE",path,32768))panel_store=path;
    else if(Log::instance().path().empty())return;else panel_store=Log::instance().path().parent_path().parent_path().parent_path().parent_path()/L"config"/L"hand-ui-calibration.local.txt";
    panel_store+=L".panels";std::ifstream in(panel_store);std::string header;unsigned version=0;
    if(!(in>>header>>version)||header!="TS3VR-PERSONAL-PANELS"||version!=1)return;
    unsigned id=0;StoredPanel v;while(in>>id>>v.detached>>v.relative.p.x>>v.relative.p.y>>v.relative.p.z>>v.relative.q.x>>v.relative.q.y>>v.relative.q.z>>v.relative.q.w>>v.scale>>v.curve){
        if(!std::isfinite(ui_length(v.relative.p))||ui_length(v.relative.p)>3||!std::isfinite(v.scale)||v.scale<.2f||v.scale>2.25f||!std::isfinite(v.curve)||v.curve<0||v.curve>1.4f)continue;
        const float q=std::sqrt(v.relative.q.x*v.relative.q.x+v.relative.q.y*v.relative.q.y+v.relative.q.z*v.relative.q.z+v.relative.q.w*v.relative.q.w);
        if(!std::isfinite(q)||q<.99f||q>1.01f)continue;
        v.present=true;
        if((id==hand_panel_queue||((id==hand_panel_keyboard||id==hand_panel_lesson) && v.detached)) && v.curve==0)stored[id]=v;
        else if(id<hand_panel_editor_first){
            legacy_stored[id]=v;
            if(id<7)stored[id]=v;
        }else if(id==entry_menu_key)entry_menu_stored=v;
        else if(const auto scope=id/editor_layout_stride;scope>=1&&scope<=editor_stored.size()){
            if(auto* value=editor_stored_panel(static_cast<HandPanelScope>(scope),id%editor_layout_stride))
                *value=v;
        }
    }
    // Optional trailing records keep the v1 geometry readable by older builds.
    in.clear();std::string key;unsigned side=0;
    while(in>>key>>id>>side){
        if(key=="clock" && id==hand_panel_queue && side<2){
            queue_follows_clock=side!=0;queue_link_known=true;continue;
        }
        if((key!="back" && key!="palm") || !hand_panel_back_slot(id) || side>=2 ||
           !stored[id].present || stored[id].detached)continue;
        stored[id].dock_hand=int(side);
        stored[id].palm_side=key=="palm";
    }
}
std::array<UiPointer,2> pointers;
std::array<UiVec,2> grip_contact_points{};
std::vector<UiElement> elements;
std::array<bool,2> blocked{},guarded{},old_grip{},old_trigger{},trigger_guard{};
std::array<bool,2> needs_release{true,true};
std::array<bool,2> action_release{};
bool modal_active=false;
bool was_editing=false;ULONGLONG settle_until=0;UiPose personal_head{},previous_frame_head{},room_origin{};bool head_available=false,previous_head_available=false;
struct Drag {bool left_dock=true;PanelLatch latch{};bool remote=false;float ray_distance=0;std::array<UiVec,2> grab_offset{};UiPose relative,start_grip,start_pose;bool intent=false,element_scale=false;float start_element_scale=1;float initial_distance=0,initial_scale=1;UiVec midpoint,position;UiQuat curve_a{},curve_b{};float initial_curve=0,curve_order=1;int two_mode=0;PanelCurveGrab curve_grab{};PanelTwoHandGrab two_grab{};unsigned curve_trigger=0;int element=-1;UiVec element_start,hit_start,scale_direction;std::vector<UiElement> layout_geometry;std::vector<HandUiCalibration::Element> layout_values;float snap_x=999,snap_y=999;UiVec last_drag{},motion{},drive_last{},drive_velocity{},panel_last{},panel_velocity{};uint64_t motion_tick=0;};
std::array<Drag,hand_panel_count> drag;
std::array<UiVec,hand_panel_count> remote_border_contact{};
std::array<uint64_t,hand_panel_count> placement_tick{};
std::array<UiPanel,4> edit_entry{};std::array<ULONGLONG,2> grip_started{};
uint64_t sequence=~0ull,generation=~0ull;bool mirrored=false;
// A controller still held over an incoming surface must first return
// to neutral. Content and bounds changes within the same window are fine.
void cancel_surface_grip(unsigned slot) {
    auto& p=panels[slot];
    if(p.owner<0 && p.second<0)return;
    for(const int hand:{p.owner,p.second})if(hand>=0){
        needs_release[hand]=action_release[hand]=true;
    }
    p.owner=p.second=-1;
    drag[slot]={};
}
void restore_panel(unsigned id){
    load_panel_store();
    const auto key=id==hand_panel_editor_notification?6u:
        id==hand_panel_editor_modal&&panels[id].shared_modal?5u:id;
    const auto* entry=(key<hand_panel_editor_first||key==hand_panel_queue||key==hand_panel_keyboard||key==hand_panel_lesson)?
        &stored[key]:editor_stored_panel(editor_workspace,key,panels[id].entry_choices);
    if(!head_available||!entry||!entry->present)return;
    auto& p=panels[id];const auto& v=*entry;if(hand_panel_personal_role(id)&&!v.detached&&v.dock_hand<0)return;
    if(id==hand_panel_queue && !v.detached && v.dock_hand<0)return;
    if(hand_panel_back_slot(id) && !v.detached){p.dock_hand=v.dock_hand;p.palm_side=v.palm_side;p.scale=p.dock_scale=v.scale;}
    p.detached=v.detached;p.curvature=v.curve;p.pinned=v.detached&&v.session_lock;
    if(p.detached){p.pose=ui_compose(room_origin,v.relative);p.scale=v.scale;}
    if(id==hand_panel_lesson && !p.pinned){
        // Older calibration also stored the lateral offset and rotation.
        const float depth=-v.relative.p.z;
        p.pose=depth>=.30f && depth<=3.f && std::abs(v.relative.p.y)<1.5f
            ?hand_panel_lesson_pose(personal_head,v.relative.p.y,depth)
            :hand_panel_lesson_pose(personal_head);
    }
    customized[id]=true;
}
void remember_panel(const UiPanel& p,StoredPanel& v,bool reading=false){
    v={true,p.detached,p.placing?p.placement:p.pose,p.scale,p.curvature};
    if(reading && !p.pinned){
        const auto offset=v.relative.p-personal_head.p;
        v.relative={{0,offset.y,-std::hypot(offset.x,offset.z)},{}};
    }else v.relative=ui_relative(room_origin,v.relative);
    v.dock_hand=p.dock_hand;v.palm_side=p.palm_side;
    // A trip to the other editor must not silently unfasten the original
    // workspace. Locks are session-local and never enter a save file.
    v.session_lock=p.pinned;
}
void save_panels(unsigned slot=hand_panel_count){PanelCost cost(PanelCostId::Save);
    load_panel_store();if(!head_available||panel_store.empty())return;
    if(slot==hand_panel_editor_notification){
        remember_panel(panels[slot],stored[6]);
        // The editor and gameplay share one notification placement.
        initialized[6]=customized[6]=false;
    }else if(slot==hand_panel_editor_modal&&panels[slot].shared_modal){
        remember_panel(panels[slot],stored[5]);
        initialized[5]=customized[5]=false;
    }else if(slot==hand_panel_queue||slot==hand_panel_keyboard||slot==hand_panel_lesson||slot==6)
        remember_panel(panels[slot],stored[slot],slot==hand_panel_lesson);
    else if(slot>=hand_panel_editor_first&&slot<hand_panel_count){
        auto* entry=editor_stored_panel(editor_workspace,slot,panels[slot].entry_choices);
        if(!entry)return;
        remember_panel(panels[slot],*entry);
    }else{
        for(unsigned i=0;i<hand_panel_editor_first;++i)if(customized[i])remember_panel(panels[i],stored[i]);
    }
    auto temp=panel_store;temp+=L".tmp";std::ofstream out(temp);if(!out)return;out<<"TS3VR-PERSONAL-PANELS 1\n"<<std::setprecision(9);
    const auto write=[&](unsigned i,const StoredPanel& v){
        if(v.present)out<<i<<' '<<v.detached<<' '<<v.relative.p.x<<' '<<v.relative.p.y<<' '<<v.relative.p.z<<' '<<v.relative.q.x<<' '<<v.relative.q.y<<' '<<v.relative.q.z<<' '<<v.relative.q.w<<' '<<v.scale<<' '<<v.curve<<'\n';
    };
    for(unsigned i=0;i<hand_panel_editor_first;++i)write(i,i>=7?legacy_stored[i]:stored[i]);
    write(hand_panel_queue,stored[hand_panel_queue]);
    write(hand_panel_keyboard,stored[hand_panel_keyboard]);
    write(hand_panel_lesson,stored[hand_panel_lesson]);
    write(entry_menu_key,entry_menu_stored);
    for(unsigned mode=0;mode<editor_stored.size();++mode)
        for(unsigned i=0;i<editor_stored[mode].size();++i)
            write(editor_layout_stride*(mode+1)+hand_panel_editor_first+i,editor_stored[mode][i]);
    for(unsigned id=0;id<hand_panel_count;++id)if(hand_panel_back_slot(id) && stored[id].present && !stored[id].detached && stored[id].dock_hand>=0)
        out<<(stored[id].palm_side?"palm ":"back ")<<id<<' '<<stored[id].dock_hand<<'\n';
    if(queue_link_known && stored[hand_panel_queue].present)
        out<<"clock "<<hand_panel_queue<<' '<<unsigned(queue_follows_clock)<<'\n';
    out.close();if(!out)return;auto backup=panel_store;backup+=L".bak";CopyFileW(panel_store.c_str(),backup.c_str(),FALSE);
    if(!MoveFileExW(temp.c_str(),panel_store.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))Log::instance().write("hand-panel","personal arrangement save failed; live values retained");
}
bool valid(const OpenXRControllerPose& p){return p.action_active&&p.position_tracked&&p.orientation_tracked;}
bool inside(const UiPanel& p,float x,float y,float margin=0){
    if(!p.contour || p.scale<=0)
        return x>=p.left*p.scale-margin&&x<=p.right*p.scale+margin&&y>=p.bottom*p.scale-margin&&y<=p.top*p.scale+margin;
    const auto hit=p.contour->sample(x/p.scale,y/p.scale);
    // Keep the forgiving external reach, but don't fill a cutout with a
    // 45 mm grab halo (especially on small personal panels).
    if(x>=p.left*p.scale && x<=p.right*p.scale && y>=p.bottom*p.scale && y<=p.top*p.scale)
        margin=std::min(margin,.008f*p.scale);
    return hit.inside || hit.squared*p.scale*p.scale<=margin*margin;
}
bool on_rim(const UiPanel& p,float x,float y,bool remote){
    if(p.action.contains(x,y,p.right,p.bottom,p.scale))return false;
    const float band=remote?.010f*p.scale:.020f;
    if(!p.contour || p.scale<=0)
        return x<p.left*p.scale+band || x>p.right*p.scale-band || y<p.bottom*p.scale+band || y>p.top*p.scale-band;
    const auto hit=p.contour->sample(x/p.scale,y/p.scale);
    // A slim wrist margin must leave the entire adjacent button clickable.
    const float width=remote?std::min(.010f,p.contour->padding):band/p.scale;
    return !hit.inside || hit.squared<width*width;
}
void persist_pose(unsigned id,const OpenXRControllerSnapshot& s){
    auto& p=panels[id];auto& c=hand_ui_calibration_edit();auto& a=c.surfaces[id];
    const auto relative=ui_relative(hand_ui_attachment_pose(s.hands[p.hand],id),p.pose);
    const auto base=hand_ui_surface_basis(p.hand,id);UiQuat b{base[0],base[1],base[2],base[3]};
    const auto angles=ui_to_euler(ui_mul(ui_inverse(b),relative.q));
    const float base_scale=p.dock_scale/c.surfaces[id].scale;
    const auto offset=relative.p-hand_ui_attachment_offset(p.hand,id,base_scale);
    const float mirror=id==0&&p.hand==1?-1.f:1.f;
    a.x=std::clamp(mirror*offset.x,-.5f,.5f);a.y=std::clamp(offset.y,-.5f,.5f);a.z=std::clamp(offset.z,-.5f,.5f);
    a.pitch=angles.x;a.yaw=mirror*angles.y;a.roll=mirror*angles.z;a.scale=std::clamp(p.scale/base_scale,.35f,2.5f);
    c.status=L"Fl\u00e4che direkt eingestellt; Enter speichert";++c.revision;
}
}
bool hand_panel_personal_role(unsigned id){
    static const bool legacy=[](){wchar_t value[16]{};DWORD(0);return wcscmp(value,L"back")==0||wcscmp(value,L"palm")==0||wcscmp(value,L"both")==0;}();
    return !legacy&&(id==1||id==3);
}
bool hand_panel_ray(const UiPanel& p,UiPose ray,float& x,float& y,float& distance,float margin){
    const auto o=ui_rotate(ui_inverse(p.pose.q),ray.p-p.pose.p),d=ui_rotate(ui_inverse(p.pose.q),ui_rotate(ray.q,{0,0,-1}));
    if(p.curvature>.001f){
        const float k=p.curvature/std::max(.01f,hand_panel_curve_width(p)),r=1/k;
        const float ox=o.x-hand_panel_curve_center(p);
        const float a=d.x*d.x+d.z*d.z,b=2*(ox*d.x+(o.z-r)*d.z),c=ox*ox+(o.z-r)*(o.z-r)-r*r;
        const float disc=b*b-4*a*c;if(a<.0001f||disc<0)return false;
        const float roots[]{(-b-std::sqrt(disc))/(2*a),(-b+std::sqrt(disc))/(2*a)};
        for(float t:roots)if(t>0&&t<=god_current_ray_reach()){const auto hit=hand_panel_unbend(p,o+d*t);if(std::abs(hit.z)<.02f&&inside(p,hit.x,hit.y,margin)){x=hit.x;y=hit.y;distance=t;return true;}}
        return false;
    }
    if(o.z<-.015f || d.z>-.03f)return false;distance=-o.z/d.z;
    if(distance<0 || distance>god_current_ray_reach())return false;x=o.x+d.x*distance;y=o.y+d.y*distance;
    return inside(p,x,y,margin);
}
float hand_panel_fade(float current,float facing,float dt,bool force){
    const float target=force?1.f:std::clamp((facing-.005f)/.04f,0.f,1.f);
    const float amount=1-std::exp(-std::clamp(dt,0.f,.1f)/.065f);return current+(target-current)*amount;
}
unsigned modal_panel_override=~0u;
void hand_panel_set_modal(bool active,unsigned panel){modal_active=active;modal_panel_override=panel;}
void hand_panel_set_head(UiVec head,UiQuat orientation){if(!head_available) room_origin={head,hand_panel_heading(orientation)};
    personal_head={head,orientation};head_available=true;}
UiPose hand_panel_room(){return room_origin;}
bool hand_panel_physical_grip(unsigned hand){
    if(hand>=2)return false;
    for(unsigned i=0;i<panels.size();++i){
        const auto& p=panels[i];
        if(p.second==int(hand)||(p.owner==int(hand)&&!drag[i].remote))return true;
    }
    return false;
}
UiPose hand_panel_personal_placement(UiPose p,UiVec head,UiVec local_center,UiQuat heading,float minimum_radius){
    // Aim the actually visible workspace centre at the player. The large
    // Build/Buy sheet keeps a bottom-left extent and an off-centre pivot as
    // Stock categories resize; its pose origin is not its visible centre.
    auto center=p.p+ui_rotate(p.q,local_center);
    auto radial=center-head;radial.y=0;float r=ui_length(radial);
    if(r<.001f){radial={0,0,-1};r=1;}
    radial=radial*(std::clamp(r,minimum_radius,1.2f)/r);
    center={head.x+radial.x,std::clamp(center.y,head.y-.65f,head.y+.35f),head.z+radial.z};
    // High strips have less vertical travel. Face them toward the eyes earlier.
    // A smooth near-eye deadband retains the familiar upright placement.
    const float delta=head.y-center.y;
    float weight=delta<0.f ? std::clamp((-delta-.025f)/.085f,0.f,1.f)
                             : std::clamp((delta-.12f)/.25f,0.f,1.f);
    weight=weight*weight*(3-2*weight);
    const float pitch=-std::clamp(std::atan2(delta,ui_length(radial))*57.2957795f*weight,-32.f,32.f);
    // Keep a small release error parallel to the player's horizontal view.
    // Fade back into the original radial placement for deliberate side panels.
    const auto local=ui_rotate(ui_inverse(heading),radial);
    const float angle=std::atan2(-local.x,-local.z)*57.2957795f;
    const float t=std::clamp((std::abs(angle)-6.f)/8.f,0.f,1.f);
    p.q=ui_mul(heading,ui_euler(pitch,angle*t*t*(3-2*t),0));
    p.p=center-ui_rotate(p.q,local_center);
    return p;
}
void hand_panel_publish(const std::array<UiPanel,4>& next,const std::vector<UiElement>& e,bool mirror,bool editor_back){
    mirrored=mirror;elements=e;load_panel_store();
    if(!queue_link_known){
        // Older profiles only store the wrist face. Do not absorb a row
        // explicitly placed in the room or on a different face.
        const auto& row=stored[hand_panel_queue];
        const auto& clock=stored[0];
        const int wrist=clock.dock_hand>=0?clock.dock_hand:int(mirror);
        queue_follows_clock=!row.present || (!row.detached && !clock.detached &&
            row.dock_hand==wrist && row.palm_side==clock.palm_side);
        queue_link_known=true;
    }
    static UiPanel gameplay_back;
    static bool gameplay_back_initialized=false;
    static bool was_editor_back=false;
    if(was_editor_back!=editor_back){
        if(editor_back){
            gameplay_back=panels[0];
            gameplay_back.owner=gameplay_back.second=-1;
            gameplay_back_initialized=initialized[0];
            panels[0]={};
        }else{
            panels[0]=gameplay_back;
            initialized[0]=gameplay_back_initialized;
        }
        drag[0]={};
        was_editor_back=editor_back;
    }
    static ULONGLONG previous=GetTickCount64();const auto now=GetTickCount64();const float blend=1-std::exp(-std::min(.1f,float(now-previous)*.001f)/.10f);previous=now;
    for(unsigned i=0;i<4;++i){auto& p=panels[i];
        if(editor_back&&i==0&&p.owner<0){p=next[i];continue;}
        // The editor has its own pages and wrist. A detached empty live
        // side panel must not be revalidated by its cached transform.
        p.input_enabled=next[i].input_enabled && !(editor_back && i==3);
        if(!p.input_enabled)cancel_surface_grip(i);
        const auto previous_dock=p.dock;
        p.dock=next[i].dock;p.dock_scale=next[i].scale;p.hand=next[i].hand;
        p.valid=p.input_enabled&&(next[i].valid||p.detached);
        if(!p.valid)p.locked_at=p.unlocked_at=0;
        for(unsigned hand=0;hand<2;++hand){p.back[hand]=next[i].back[hand];
            if(i<2){
                const int angle=hand_ui_calibration_edit().active?0:hand_panel_tilt_degrees.load();
                p.palm[hand]=wrist_panel_angle(hand_panel_inside(p.back[hand]),hand,angle);
                p.back[hand]=wrist_panel_angle(p.back[hand],hand,angle);
            }
            p.back_valid[hand]=next[i].back_valid[hand];}
        if(i==0 && !hand_ui_calibration_edit().active)
            p.dock=wrist_panel_angle(p.dock,p.hand,hand_panel_tilt_degrees.load());
        p.contour=next[i].contour;
        p.left=next[i].left;p.right=next[i].right;p.bottom=next[i].bottom;p.top=next[i].top;p.opacity=next[i].opacity;if(!initialized[i]&&next[i].valid){p.pose=p.dock;p.scale=p.dock_scale;
            if(hand_panel_personal_role(i) && i==3){
                p.detached=true;
                p.pose=hand_panel_side_start(personal_head,false);
                p.scale=1.65f;
            }
            initialized[i]=true;restore_panel(i);}
        if(i<2 && !p.detached && !hand_ui_calibration_edit().active && !editor_back){
            // Only choose the default until the player has placed this panel.
            if(i==1 && !customized[i] && hand_panel_personal_role(i)){
                p.dock_hand=int(mirrored);
                p.palm_side=true;
                p.scale=p.dock_scale=.80567855f;
            }
            if(p.dock_hand>=0){
                p.hand=unsigned(p.dock_hand);
                p.dock=p.anchor();
                p.valid=p.input_enabled&&p.back_valid[p.hand];
                // Ease the drop offset in wrist space. A moving or rolling
                // wrist must not drag an easing panel through the hand.
                if(!p.valid)p.docking=false;
                else if(p.docking && p.owner<0)
                    p.pose=ui_compose(p.dock,ui_relative(previous_dock,p.pose));
            }
            if(customized[i])p.dock_scale=p.scale;
        }
        if(p.detached&&p.owner<0&&p.placing){
            const float tail=hand_panel_release_blend(float(now-placement_tick[i])*.001f);placement_tick[i]=now;
            p.pose.p=p.pose.p+(p.placement.p-p.pose.p)*tail;auto q=p.placement.q;const auto a=p.pose.q;
            if(a.x*q.x+a.y*q.y+a.z*q.z+a.w*q.w<0)q={-q.x,-q.y,-q.z,-q.w};
            q={a.x+(q.x-a.x)*tail,a.y+(q.y-a.y)*tail,a.z+(q.z-a.z)*tail,a.w+(q.w-a.w)*tail};const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);p.pose.q={q.x/n,q.y/n,q.z/n,q.w/n};
            if(ui_length(p.pose.p-p.placement.p)<.001f&&std::abs(ui_mul(ui_inverse(p.pose.q),p.placement.q).w)>.9999f)p.placing=false;
        }
        if(!p.detached&&p.owner<0){if(p.docking){p.pose.p=p.pose.p+(p.dock.p-p.pose.p)*blend;p.scale+=(p.dock_scale-p.scale)*blend;
                auto q=p.dock.q;const auto a=p.pose.q;if(a.x*q.x+a.y*q.y+a.z*q.z+a.w*q.w<0)q={-q.x,-q.y,-q.z,-q.w};
                q={a.x+(q.x-a.x)*blend,a.y+(q.y-a.y)*blend,a.z+(q.z-a.z)*blend,a.w+(q.w-a.w)*blend};const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);p.pose.q={q.x/n,q.y/n,q.z/n,q.w/n};
                if(ui_length(p.pose.p-p.dock.p)<.001f&&std::abs(p.scale-p.dock_scale)<.001f&&
                   std::abs(ui_mul(ui_inverse(p.pose.q),p.dock.q).w)>.9999f)p.docking=false;
            }else{p.pose=p.dock;p.scale=p.dock_scale;}}}
}
// Read the live transform twice: before hit testing and after this frame's
// drag. Rendering and native action targets use this same UiPanel.
static void follow_time_panel(){
    auto& row=panels[hand_panel_queue];
    const auto& clock=panels[0];
    if(!queue_follows_clock || !row.valid || row.owner>=0 || !clock.valid)return;
    row.detached=clock.detached;
    row.hand=clock.hand;
    row.dock_hand=clock.dock_hand>=0 ? clock.dock_hand : int(clock.hand);
    row.palm_side=clock.palm_side;
    if(!clock.detached && !clock.docking){
        row.dock=row.anchor();
        if(!row.placing && !row.docking)row.pose=row.dock;
        return;
    }
    row.docking=row.placing=false;
    row.pose=clock.pose;
    const UiVec offset{-.04012f*row.scale,clock.top*clock.scale+.012f-row.bottom*row.scale,0};
    row.pose.p=row.pose.p+ui_rotate(row.pose.q,offset);
    if(!row.detached)row.dock=row.anchor();
    else row.opacity=1.f;
}
void hand_panel_publish_personal(unsigned slot,const UiPanel& next,bool reanchor_default){
    if(slot<4||slot>=hand_panel_count)return;auto& p=panels[slot];
    const bool opening_keyboard=slot==hand_panel_keyboard && next.valid && !p.valid;
    static UiPose before{},during{};
    static bool lifted=false;
    if(slot==hand_panel_keyboard && lifted){
        auto& bar=panels[hand_panel_editor_first];
        if(editor_workspace!=HandPanelScope::Cas || !bar.valid || bar.pinned || bar.owner>=0 ||
           ui_length(bar.pose.p-ui_compose(room_origin,during).p)>.0001f)lifted=false;
        if(lifted && !next.valid){bar.pose=ui_compose(room_origin,before);lifted=false;}
    }
    if(!next.valid || !next.input_enabled || next.stock_owner!=p.stock_owner)
        cancel_surface_grip(slot);
    if(!next.valid){
        p.valid=false;p.locked_at=p.unlocked_at=0;
        if(slot>=hand_panel_keyboard && slot!=hand_panel_queue){
            p={};initialized[slot]=customized[slot]=false;drag[slot]={};
        }
        return;
    }
    // The open options menu temporarily positions and scales live modal
    // slot 5. A new original dialog must recover its own saved placement,
    // including direct transitions from that menu without an empty frame.
    if((slot==5&&p.stock_owner!=next.stock_owner) ||
       ((slot==5||slot==hand_panel_editor_modal)&&p.shared_modal!=next.shared_modal) ||
       (editor_workspace==HandPanelScope::Entry&&slot==hand_panel_editor_first+1&&p.entry_choices!=next.entry_choices)){
        cancel_surface_grip(slot);
        initialized[slot]=customized[slot]=false;
    }
    if(!initialized[slot]){
        p=next;p.detached=true;p.hand=2;initialized[slot]=true;
        if(slot<=hand_panel_keyboard||slot==hand_panel_queue||slot==hand_panel_lesson)restore_panel(slot);
        // The first action shares the time-control wrist. Restore an explicit
        // position first so a free queue or the other wrist always wins.
        if(slot==hand_panel_queue && !customized[slot]){
            const auto& time=panels[0];
            p.detached=false;
            p.dock_hand=time.dock_hand>=0 ? time.dock_hand : int(mirrored);
            p.palm_side=!time.detached && time.palm_side;
            p.scale=p.dock_scale=.406015188f;
        }
    }
    else if(!customized[slot] && !p.pinned && ((!p.valid && slot>=5 && slot!=6 && slot!=hand_panel_queue) || (reanchor_default && p.owner<0))){p=next;p.detached=true;p.hand=2;}
    // Real Stock content may grow from the fixed left/bottom anchor. Its
    // changing midpoint/span must not rotate previously placed curved material.
    hand_panel_retain_curve_basis(p);
    if(p.stock_owner!=next.stock_owner || !next.input_enabled)p.locked_at=p.unlocked_at=0;
    p.contour=next.contour;
    p.input_enabled=next.input_enabled;p.action=next.action;
    p.shared_modal=next.shared_modal;p.entry_choices=next.entry_choices;
    p.stock_owner=next.stock_owner;p.stock_closable=next.stock_closable;p.valid=true;p.left=next.left;p.right=next.right;p.bottom=next.bottom;p.top=next.top;
    if(slot==hand_panel_queue){
        // Keep the first action stable as the row grows. A shared back puts
        // the queue above its controls, leaving the full Stock row intact.
        for(unsigned side=0;side<2;++side){
            p.back_valid[side]=next.back_valid[side];
            const auto queue_pose=[&](UiPose pose,bool inner){
                float base=0;
                for(unsigned id=0;id<2;++id){
                    const auto& below=panels[id];
                    if(below.valid && !below.detached && below.hand==side && below.palm_side==inner)
                        base=std::max(base,below.top*below.scale+.012f);
                }
                const float y=base>0 ? base-p.bottom*p.scale : -(p.top+p.bottom)*p.scale*.5f;
                // The first Stock tile spans 68 source pixels at 1.18 mm/px.
                pose.p=pose.p+ui_rotate(pose.q,{-.04012f*p.scale,y,0});
                return pose;
            };
            const int angle=hand_ui_calibration_edit().active?0:hand_panel_tilt_degrees.load();
            p.back[side]=queue_pose(wrist_panel_angle(next.back[side],side,angle),false);
            p.palm[side]=queue_pose(wrist_panel_angle(hand_panel_inside(next.back[side]),side,angle),true);
        }
        if(queue_follows_clock && p.owner<0 && panels[0].valid){
            const auto& clock=panels[0];
            p.detached=clock.detached;
            p.dock_hand=int(clock.hand);
            p.palm_side=clock.palm_side;
        }
        p.opacity=p.detached?1.f:next.opacity;
        if(!p.detached && p.dock_hand>=0 && p.dock_hand<2 && p.owner<0){
            p.hand=unsigned(p.dock_hand);
            p.valid=p.input_enabled && p.back_valid[p.hand];
            // Ease only the original drop offset. New wrist motion must
            // propagate immediately, including while the snap is settling.
            if(p.placing && !p.docking)
                p.pose=ui_compose(p.anchor(),ui_relative(p.dock,p.pose));
            p.dock=p.anchor();p.dock_scale=p.scale;
            if(p.valid && p.docking){p.placement=p.dock;p.placing=true;p.docking=false;placement_tick[slot]=GetTickCount64();}
            if(p.placing)p.placement=p.dock;
            else p.pose=p.dock;
        }
    }
    if(opening_keyboard && editor_workspace==HandPanelScope::Cas && !modal_active && head_available){
        auto& bar=panels[hand_panel_editor_first];
        if(bar.pinned)hand_panel_clear_locked_footer(p,bar,personal_head);
        else if(customized[hand_panel_editor_first] || p.pinned){
            before=ui_relative(room_origin,bar.pose);
            lifted=hand_panel_typing_gap(bar,p,personal_head,false);
            if(lifted)during=ui_relative(room_origin,bar.pose);
        }else if(customized[slot])hand_panel_typing_gap(p,bar,personal_head,true);
    }
    if(p.owner<0&&p.placing){
        const auto now=GetTickCount64();const float tail=hand_panel_release_blend(float(now-placement_tick[slot])*.001f);placement_tick[slot]=now;
        p.pose.p=p.pose.p+(p.placement.p-p.pose.p)*tail;auto q=p.placement.q,a=p.pose.q;
        if(a.x*q.x+a.y*q.y+a.z*q.z+a.w*q.w<0)q={-q.x,-q.y,-q.z,-q.w};
        q={a.x+(q.x-a.x)*tail,a.y+(q.y-a.y)*tail,a.z+(q.z-a.z)*tail,a.w+(q.w-a.w)*tail};
        const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);p.pose.q={q.x/n,q.y/n,q.z/n,q.w/n};
        if(ui_length(p.pose.p-p.placement.p)<.001f&&std::abs(ui_mul(ui_inverse(p.pose.q),p.placement.q).w)>.9999f)p.placing=false;
    }
    if(slot==hand_panel_queue)follow_time_panel();
}
void hand_panel_reset_editor_workspace(HandPanelScope scope) {
    editor_workspace=scope;
    for (unsigned i=hand_panel_editor_first;i<hand_panel_count;++i) {
        // The live queue is a gameplay panel, not an editor workspace.
        // Release interaction immediately, retaining its pose for the return.
        if (i==hand_panel_queue) {
            hand_panel_publish_personal(i,{});
            drag[i]={};
            continue;
        }
        panels[i]={};
        initialized[i]=customized[i]=false;
        drag[i]={};
    }
}
// Use exactly the same target for the preview and release. A hidden or
// occupied face must never catch a panel intended for the other face.
static const UiPose* wrist_target(unsigned id,unsigned side,bool& inner){
    const auto& p=panels[id];
    if(!p.back_valid[side] || old_grip[side] || !head_available)return nullptr;
    for(bool palm:{false,true}){
        const auto& slot=p.slot(side,palm);
        if(!hand_panel_front(slot,personal_head.p) ||
           std::abs(ui_mul(ui_inverse(slot.q),p.pose.q).w)<=.72f)continue;
        if(id<2){
            const auto& other=panels[1-id];
            if(other.valid && !other.detached && other.hand==side && other.palm_side==palm)continue;
        }
        inner=palm;
        return &slot;
    }
    return nullptr;
}
void hand_panel_update(const OpenXRControllerSnapshot& s,bool world_transaction,HandPanelScope scope,HandObjectContact contact){
    static auto previous_scope=HandPanelScope::Gameplay;
    if(sequence==s.sequence&&previous_scope==scope)return;
    if(previous_scope!=scope){
        needs_release={true,true};
        for(auto& panel:panels)panel.owner=panel.second=-1;
    }
    previous_scope=scope;
    sequence=s.sequence;
    const bool editor=scope!=HandPanelScope::Gameplay;
    const auto visible=[&](unsigned i){
        if(!panels[i].input_enabled)return false;
        const auto& p=panels[i];
        if(!editor && hand_panel_back_slot(i) && !p.detached && p.hand<2 &&
           !hand_ui_calibration_edit().active && hand_panel_personal_role(1) &&
           (world_transaction || !hand_panel_front(p.dock,personal_head.p) ||
            // Keep the existing simultaneous two-rim pickup on the back.
            // A closed palm is reserved for navigation even on Grip-down.
            (s.hands[p.hand].grip_pressed && (p.palm_side || old_grip[p.hand]))))
            return false;
        if(i==hand_panel_queue)return !editor;
        return i>=hand_panel_keyboard?true:
            editor?(i==0||i>=hand_panel_editor_first||
                    (scope==HandPanelScope::Cas&&(i==10||i==11))):i<hand_panel_editor_first;
    };
    const auto modal_panel=modal_panel_override<hand_panel_count?modal_panel_override:editor?hand_panel_editor_modal:5u;
    const auto modal_allows=[&](unsigned i){return !modal_active||i==modal_panel||i==hand_panel_keyboard;};
    PanelCost cost(PanelCostId::Update);unsigned mode=0;for(unsigned i=0;i<panels.size();++i)if(panels[i].owner>=0)mode=std::max(mode,drag[i].two_mode==2?3u:panels[i].second>=0?2u:1u);PanelCost::state=mode;
    auto& c=hand_ui_calibration_edit();
    const auto now=GetTickCount64();static ULONGLONG last_tick=now;
    const float dt=std::clamp(float(now-last_tick)*.001f,.001f,.05f);last_tick=now;
    const float follow=1-std::exp(-dt/.065f),scale_follow=1-std::exp(-dt/.085f);
    if(c.active&&!was_editing){for(unsigned i=0;i<4;++i)edit_entry[i]=panels[i];}
    if(!c.active&&was_editing){
        for(unsigned i=0;i<4;++i){auto& p=panels[i];p.owner=p.second=-1;p.placing=false;
            // Authoring changes hand calibration/layout, never silently detaches
            // an attached slot or moves a previously free panel in normal play.
            p.detached=edit_entry[i].detached;p.docking=false;
            if(p.detached){p.pose=edit_entry[i].pose;p.scale=edit_entry[i].scale;}else{p.pose=p.dock;p.scale=p.dock_scale;}
        }needs_release={true,true};
    }
    for(unsigned h=0;h<2;++h)if(s.hands[h].grip_pressed&&!old_grip[h])grip_started[h]=now;
    blocked={};guarded={modal_active,modal_active};pointers={};touch_intent={};
    if(generation!=s.reference_space_generation){
        const bool rebase=generation!=~0ull&&head_available&&previous_head_available;
        generation=s.reference_space_generation;
        // A LOCAL-space change is horizontal. Do not accumulate head
        // pitch and roll at each reset or distort saved panel angles.
        const UiPose old_room{previous_frame_head.p,hand_panel_heading(previous_frame_head.q)};
        const UiPose new_room{personal_head.p,hand_panel_heading(personal_head.q)};
        auto remap=[&](UiPose pose){return ui_compose(new_room,ui_relative(old_room,pose));};
        if(rebase)room_origin=remap(room_origin);
        for(auto& p:panels){p.docking=false;p.owner=p.second=-1;
            if(rebase&&p.detached){
                p.pose=remap(p.pose);
                if(p.placing)p.placement=remap(p.placement);
            }
        }
        if(rebase){std::ostringstream audit;audit<<"generation="<<generation<<" old_head="<<previous_frame_head.p.x<<','<<previous_frame_head.p.y<<','<<previous_frame_head.p.z
            <<" new_head="<<personal_head.p.x<<','<<personal_head.p.y<<','<<personal_head.p.z
            <<" old_q="<<previous_frame_head.q.x<<','<<previous_frame_head.q.y<<','<<previous_frame_head.q.z<<','<<previous_frame_head.q.w
            <<" new_q="<<personal_head.q.x<<','<<personal_head.q.y<<','<<personal_head.q.z<<','<<personal_head.q.w;
            Log::instance().write("panel-reference-rebase",audit.str());}
        old_grip={};old_trigger={};trigger_guard={};needs_release={true,true};action_release={};settle_until=0;
        if(c.active)for(unsigned i=0;i<4;++i)edit_entry[i]=panels[i];
    }
    previous_frame_head=personal_head;previous_head_available=head_available;
    if(!s.sample_complete||!s.session_focused){for(auto& p:panels)p.owner=p.second=-1;blocked={true,true};needs_release={true,true};return;}
    if(!c.active&&!world_transaction&&!sim_grip_mask.load()&&!right_stick_ray_active()){
        for(unsigned h=0;h<2;++h)if(s.hands[h].trigger_pressed&&!old_trigger[h]&&valid(s.hands[h].aim)&&!s.hands[h^1].trigger_pressed)
            god_world_info_hand=h;
    }
    const unsigned ray_hand=sim_grip_ray_hand(god_world_info_hand.load());
    for(unsigned h=0;h<2;++h){const auto& hand=s.hands[h];
        const bool remote_enabled=c.active || h==ray_hand;if(!valid(hand.grip)||!valid(hand.aim)){blocked[h]=true;needs_release[h]=true;continue;}
        if(!hand.grip_pressed&&!hand.trigger_pressed)needs_release[h]=false;
        const auto grip=ui_pose(hand.grip),aim=ui_pose(hand.aim);auto& pointer=pointers[h];
        grip_contact_points[h]=grip.p;
        if(c.active){const auto toolbar=hand_panel_authoring_toolbar();float tx=0,ty=0,td=0;
            if(hand_panel_ray(toolbar,aim,tx,ty,td)){
                pointer.valid=pointer.panel=true;pointer.panel_id=int(c.selected);pointer.origin=aim.p;pointer.tip=aim.p+ui_rotate(aim.q,{0,0,-td});
                if(hand.trigger_pressed&&!old_trigger[h]&&!needs_release[h]){const auto action=unsigned(std::clamp((tx/toolbar.scale+.144f)/.048f,0.f,5.999f));hand_ui_calibration_action(action);needs_release[h]=true;}
                blocked[h]=guarded[h]=true;continue;
            }
        }
        pointer.valid=true;pointer.origin=aim.p;pointer.tip=aim.p+ui_rotate(aim.q,{0,0,-.8f});float closest=3;
        // One hand owns at most one panel. Choose the nearest eligible rim,
        // never all overlapping front-facing panels along the same ray.
        bool owns_panel=false;int grab_candidate=-1,ray_candidate=-1;float grab_distance=3,ray_distance=3;
        for(unsigned i=0;i<hand_panel_count;++i){const auto& p=panels[i];if(p.owner==int(h)||p.second==int(h))owns_panel=true;
            if(!visible(i)||!p.valid||(!p.detached&&p.opacity<.12f&&!c.active)||(!modal_allows(i)&&!c.active)||(!p.detached&&p.hand==h))continue;float x=0,y=0,d=0;const bool ray=remote_enabled&&hand_panel_ray(p,aim,x,y,d,.008f);
            if(ray&&d<ray_distance&&inside(p,x,y,.008f)){ray_candidate=int(i);ray_distance=d;}
            const auto local=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),grip.p-p.pose.p));const bool near_panel=inside(p,local.x,local.y,.045f)&&std::abs(local.z)<.085f;
            const float gx=near_panel?local.x:x,gy=near_panel?local.y:y;
            const bool rim=near_panel&&on_rim(p,gx,gy,false);
            const float distance=near_panel?ui_length(grip.p-p.pose.p):d;
            if((!editor||i!=0||c.active)&&((c.active&&i<4)?near_panel:rim)&&
               (p.owner<0||(!p.pinned&&p.detached&&p.second<0&&drag[i].element<0&&!drag[i].remote))&&distance<grab_distance){
                grab_candidate=int(i);grab_distance=distance;
            }}
        // Reuse the visible fingertip and published control geometry for
        // arbitration only. Stock activation still uses the existing swept
        // Direct Touch press/release path. No ray or broad panel guard steals
        // an established world anchor.
        if(!c.active&&!owns_panel)for(unsigned i=0;i<hand_panel_count;++i){const auto& p=panels[i];
            if(!visible(i)||!p.valid||(!p.detached&&(p.hand==h||p.opacity<.12f))||!modal_allows(i))continue;
            const auto tip=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),grip.p+ui_rotate(grip.q,stock_hand_touch_tip(h))-p.pose.p));
            const bool content=i>=4?inside(p,tip.x,tip.y,0):hand_panel_element_at(i,tip.x/p.scale,tip.y/p.scale,true)!=0;
            if(content&&std::abs(tip.z)<.035f){touch_intent[h]=true;grab_candidate=-1;}
        }
        for(unsigned i=0;i<hand_panel_count;++i){auto& p=panels[i];if(!visible(i)||!p.valid||(!p.detached&&p.opacity<.12f&&!c.active)||(!modal_allows(i)&&!c.active)||(!p.detached&&p.hand==h))continue;
            float x=0,y=0,d=0;bool ray=remote_enabled&&hand_panel_ray(p,aim,x,y,d,.008f);
            const auto local_grip=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),grip.p-p.pose.p));
            const auto tip=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),grip.p+ui_rotate(grip.q,stock_hand_touch_tip(h))-p.pose.p));
            const bool touching=inside(p,tip.x,tip.y,.015f)&&std::abs(tip.z)<.04f;
            if(ray||touching)guarded[h]=true;
            if(touching&&!c.active&&closest>0){closest=0;pointer.panel=true;pointer.panel_id=int(i);pointer.physical_near=true;pointer.grabbable=false;
                pointer.tip=p.pose.p+ui_rotate(p.pose.q,hand_panel_bend(p,{tip.x,tip.y,0}));}
            const bool near_panel=inside(p,local_grip.x,local_grip.y,.045f)&&std::abs(local_grip.z)<.085f;
            const float gx=near_panel?local_grip.x:x,gy=near_panel?local_grip.y:y;
            const bool rim=near_panel&&on_rim(p,gx,gy,false);
            const bool remote_rim=p.detached&&ray&&on_rim(p,x,y,true)&&
            !(contact && scope==HandPanelScope::Gameplay && !world_transaction && !c.active &&
              int(i)==ray_candidate && hand.trigger_pressed && !old_trigger[h] &&
              !touching && !touch_intent[h] && contact(s,h));
            if((near_panel&&rim&&int(i)==grab_candidate)||(ray&&d<closest)){closest=near_panel?0:d;pointer.panel=true;pointer.panel_id=int(i);pointer.tip=near_panel?p.pose.p+ui_rotate(p.pose.q,hand_panel_bend(p,{local_grip.x,local_grip.y,0})):aim.p+ui_rotate(aim.q,{0,0,-d});pointer.grabbable=near_panel?(rim||c.active):(!c.active&&remote_rim);pointer.physical_near=near_panel;}
            if(!owns_panel&&int(i)==grab_candidate&&!needs_release[h]&&!world_transaction&&hand.grip_pressed&&(!old_grip[h]||(p.owner>=0&&p.owner!=int(h)&&now-grip_started[h]<350))&&((c.active&&i<4)?near_panel:rim)) {
                if(p.owner<0){
                    if(i==hand_panel_queue)queue_follows_clock=false;
                    drag[i].left_dock=p.detached;drag[i].latch={};drag[i].two_mode=0;drag[i].remote=false;drag[i].grab_offset[h]=near_panel?UiVec{}:ui_rotate(ui_inverse(grip.q),pointer.tip-grip.p);p.owner=int(h);p.placing=false;drag[i].relative=ui_relative(grip,p.pose);drag[i].start_grip=grip;drag[i].start_pose=p.pose;drag[i].drive_last=grip.p;drag[i].panel_last=p.pose.p;drag[i].drive_velocity=drag[i].panel_velocity={};drag[i].motion_tick=now;drag[i].intent=c.active;drag[i].element=-1;drag[i].element_scale=false;p.detached=i>=4||!c.active||p.detached;if(i<4){c.selected=i;c.selected_element=0;++c.revision;}
                    if(c.active&&!c.pose_editing&&i<4&&!c.skin_editing){
                        const float ex=near_panel?local_grip.x:x,ey=near_panel?local_grip.y:y;
                        const bool individual=(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0;
                        const auto addressed=hand_panel_element_at(i,ex/p.scale,ey/p.scale,individual);
                        for(size_t e=0;e<elements.size();++e){const auto& v=elements[e];if(v.panel!=i)continue;
                            if(v.id==addressed){
                                c.selected_element=v.id;drag[i].element=int(e);drag[i].element_scale=true;
                                drag[i].start_element_scale=hand_ui_calibration_element(i,v.id).scale;
                                drag[i].hit_start={ex/p.scale,ey/p.scale,0};UiVec center{};unsigned members=0;
                                for(const auto& e:elements)if(e.panel==i&&(individual?e.id==addressed:hand_ui_element_group(e.id)==hand_ui_element_group(addressed))){center=center+UiVec{e.x,e.y,0};++members;}
                                center=center*(1.f/std::max(1u,members));auto direction=drag[i].hit_start-center;const float length=ui_length(direction);
                                drag[i].scale_direction=length>.008f?direction*(1.f/length):UiVec{.707107f,.707107f,0};break;}}
                    }
                    Log::instance().write("hand-panel","grab panel="+std::to_string(i)+" hand="+std::to_string(h)+" calibration="+std::to_string(c.active));}
                else if(p.owner!=int(h)&&p.detached&&p.second<0&&drag[i].element<0){p.second=int(h);drag[i].drive_last=(grip.p+ui_pose(s.hands[p.owner].grip).p)*.5f;drag[i].panel_last=p.pose.p;drag[i].drive_velocity=drag[i].panel_velocity={};drag[i].motion_tick=now;drag[i].grab_offset[h]=near_panel?UiVec{}:ui_rotate(ui_inverse(grip.q),pointer.tip-grip.p);
                    const auto first=ui_pose(s.hands[p.owner].grip);const auto a=first.p+ui_rotate(first.q,drag[i].grab_offset[p.owner]);
                    const auto b=grip.p+ui_rotate(grip.q,drag[i].grab_offset[h]);
                    drag[i].initial_distance=std::max(.06f,ui_length(b-a));drag[i].initial_scale=p.scale;drag[i].midpoint=(b+a)*.5f;drag[i].position=p.pose.p;drag[i].intent=true;drag[i].curve_a=ui_pose(s.hands[p.owner].grip).q;drag[i].curve_b=grip.q;drag[i].initial_curve=p.curvature;drag[i].two_mode=0;drag[i].curve_order=ui_rotate(ui_inverse(p.pose.q),grip.p-a).x>0?1.f:-1.f;
                    drag[i].two_grab=hand_panel_two_begin(p,a,b,first.q,grip.q);}
                if(c.active&&!c.pose_editing&&i<4&&drag[i].element<0){p.owner=-1;needs_release[h]=true;}else owns_panel=true;
            }
            // The visible 12-mm personal frame is outside the fitted Stock
            // content. Only its outer 10 mm acquire remote Trigger ownership;
            // even a tiny Stock X remains a normal Stock control click.
            if(p.pinned&&!c.active&&!owns_panel&&int(i)==ray_candidate&&remote_rim&&hand.trigger_pressed)
                guarded[h]=blocked[h]=true;
            if(!p.pinned&&!c.active&&!owns_panel&&int(i)==ray_candidate&&!needs_release[h]&&!world_transaction&&!touch_intent[h]&&remote_rim&&hand.trigger_pressed&&!old_trigger[h]&&p.owner<0){
                const float hit_distance=d;auto& d=drag[i];d.left_dock=p.detached;d.latch={};d.two_mode=0;d.remote=true;
                // Acquire from this panel's actual ray intersection, never a
                // cached direct-grab pointer or a different overlapping panel.
                d.ray_distance=hit_distance;const UiPose driver{aim.p+ui_rotate(aim.q,{0,0,-d.ray_distance}),aim.q};
                remote_border_contact[i]={x/p.scale,y/p.scale,0};
                d.relative=ui_relative(driver,p.pose);d.start_grip=driver;d.start_pose=p.pose;d.intent=false;d.element=-1;
                d.drive_last=driver.p;d.panel_last=p.pose.p;d.drive_velocity=d.panel_velocity={};d.motion_tick=now;
                if(i==hand_panel_queue)queue_follows_clock=false;
                p.owner=int(h);p.placing=false;owns_panel=true;
                Log::instance().write("hand-panel","remote Trigger rim grab panel="+std::to_string(i)+" hand="+std::to_string(h));
            }
            if(!owns_panel&&int(i)==ray_candidate&&!needs_release[h]&&c.active&&!c.pose_editing&&i<4&&!world_transaction&&ray&&hand.trigger_pressed&&!old_trigger[h]&&p.owner<0) {
                const auto addressed=hand_panel_element_at(i,x/p.scale,y/p.scale,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0);
                for(size_t e=0;e<elements.size();++e){const auto& element=elements[e];if(element.panel!=i)continue;
                    if(element.id==addressed){
                        c.selected=i;c.selected_element=element.id;++c.revision;p.owner=int(h);owns_panel=true;drag[i].element=int(e);drag[i].element_scale=false;drag[i].hit_start={x/p.scale,y/p.scale,0};const auto& offset=hand_ui_calibration_element(i,element.id);drag[i].element_start={offset.x,offset.y,0};drag[i].layout_geometry=elements;drag[i].layout_values=c.elements;drag[i].snap_x=drag[i].snap_y=999;drag[i].last_drag=drag[i].motion={};break;}}
            }
        }
        if(hand.trigger_pressed&&guarded[h])trigger_guard[h]=true;
        if(!hand.trigger_pressed)trigger_guard[h]=false;
        guarded[h]=guarded[h]||trigger_guard[h];
    }
    for(unsigned i=0;i<hand_panel_count;++i){auto& p=panels[i];if(p.owner<0)continue;auto& d=drag[i];const unsigned owner=unsigned(p.owner);const auto& hand=s.hands[owner];blocked[owner]=true;
        const bool element_drag=d.element>=0;
        if(!p.valid||!visible(i)||(!c.active&&!modal_allows(i))){
            needs_release[owner]=true;
            if(p.second>=0)needs_release[p.second]=true;
            p.owner=p.second=-1;d.latch={};continue;
        }
        if(p.second>=0||d.remote||element_drag||c.active||!valid(hand.aim))d.latch={};
        const bool curve_release=d.two_mode==2&&!s.hands[d.curve_trigger].trigger_pressed;
        if(curve_release){
            d.drive_velocity=d.panel_velocity={};d.two_mode=0;
            if(p.second>=0&&hand.grip_pressed&&valid(hand.grip)&&
                s.hands[p.second].grip_pressed&&valid(s.hands[p.second].grip)){
                const auto first=ui_pose(hand.grip),second=ui_pose(s.hands[p.second].grip);
                const auto a=first.p+ui_rotate(first.q,d.grab_offset[owner]);
                const auto b=second.p+ui_rotate(second.q,d.grab_offset[p.second]);
                d.two_grab=hand_panel_two_resume(p,d.curve_grab,first.q,second.q);
                d.motion_tick=now;d.drive_last=(first.p+second.p)*.5f;d.panel_last=p.pose.p;
            }
        }
        // Either controller can be the last one held. Retire paired motion
        // and re-arm the same movement threshold in both release orders.
        const auto resume_single=[&](unsigned remaining){
            const auto pose=ui_pose(s.hands[remaining].grip);
            p.owner=int(remaining);p.second=-1;blocked[remaining]=true;
            d.two_mode=0;d.latch={};d.intent=false;
            d.relative=ui_relative(pose,p.pose);d.start_grip=pose;d.start_pose=p.pose;
            d.drive_last=pose.p;d.panel_last=p.pose.p;d.motion_tick=now;
            d.drive_velocity=d.panel_velocity={};
        };
        if(!valid(d.remote?hand.aim:hand.grip)||!((d.remote||(element_drag&&!d.element_scale))?hand.trigger_pressed:hand.grip_pressed)){
            if(!element_drag&&p.second>=0&&valid(s.hands[p.second].grip)&&s.hands[p.second].grip_pressed){
                resume_single(unsigned(p.second));continue;
            }
            // Only a real tracked release may carry momentum. Tracking loss,
            // reference-space changes and authoring never create a throw.
            const auto travel=valid(hand.grip)?hand_panel_release_travel(d.panel_velocity,d.drive_velocity,now-d.motion_tick):UiVec{};
            if(i<4&&c.active&&c.pose_editing&&!p.detached&&!element_drag&&valid(s.hands[p.hand].grip))persist_pose(i,s);
            // Only intentional movement re-enters docking, continuation and
            // facing correction after unlocking. Keep the exact locked pose.
            const bool fixed=p.pinned||(d.latch.consumed&&!d.intent);
            if(!fixed && hand_panel_back_slot(i) && !editor && !c.active && !element_drag && p.valid && valid(hand.grip)){
                // The queue has its own row above either normal control panel.
                const unsigned side=owner^1u;
                bool inner=false;
                const auto* slot=wrist_target(i,side,inner);
                if(slot && !world_transaction && !s.hands[side].grip_pressed && ui_length(p.pose.p-slot->p)<.11f){
                    p.dock=*slot;p.hand=side;p.dock_hand=int(side);p.palm_side=inner;
                    p.dock_scale=p.scale;p.placing=false;p.detached=false;p.docking=true;
                    if(i==0 || i==hand_panel_queue){
                        const auto& other=panels[i==0?hand_panel_queue:0];
                        if(other.owner<0 && !other.detached && other.hand==side &&
                           other.palm_side==inner && (other.valid || (i==0 && initialized[hand_panel_queue])))
                            queue_follows_clock=true;
                    }
                    Log::instance().write("hand-panel","docked panel="+std::to_string(i)+(inner?" palm=":" back=")+std::to_string(side)+" scale="+std::to_string(p.scale));
                }
            }
            if(!fixed&&i>=2&&i<4&&!hand_panel_personal_role(i)&&!c.active&&!element_drag&&p.valid&&ui_length(p.pose.p-p.dock.p)<.09f){
                const auto q=ui_mul(ui_inverse(p.dock.q),p.pose.q);if(std::abs(q.w)>.85f){p.detached=false;p.docking=true;Log::instance().write("hand-panel","docked panel="+std::to_string(i));}}
            if(!fixed&&!c.active&&!element_drag&&p.detached&&head_available){auto end=p.pose;end.p=end.p+travel;
                const UiVec visible_center{(p.left+p.right)*p.scale*.5f,(p.bottom+p.top)*p.scale*.5f,0};
                p.placement=hand_panel_personal_placement(end,personal_head.p,visible_center,hand_panel_heading(personal_head.q),i==hand_panel_keyboard?.29f:.45f);p.placing=true;placement_tick[i]=now;
                Log::instance().write("panel-release","bounded continuation panel="+std::to_string(i)+" travel="+std::to_string(ui_length(travel))+" driver_speed="+std::to_string(ui_length(d.drive_velocity))+" panel_speed="+std::to_string(ui_length(d.panel_velocity))+" age_ms="+std::to_string(now-d.motion_tick)+" stock_owner="+std::to_string(p.stock_owner));}
            p.owner=p.second=-1;
            if(!c.active&&!element_drag&&(i<=hand_panel_keyboard||i==hand_panel_queue||i==hand_panel_lesson)){
                customized[i]=true;if(editor||i==hand_panel_queue||i==hand_panel_keyboard||i==hand_panel_lesson||i==6)save_panels(i);else save_panels();
            }
            continue;
        }
        if(!c.active&&!element_drag&&!d.remote&&p.second<0&&p.detached){
            const auto pose=ui_pose(hand.grip);
            // The one-hand Trigger is reserved for the rim until release.
            guarded[owner]=true;
            if(hand.trigger_pressed)trigger_guard[owner]=true;
            const auto action=valid(hand.aim)?d.latch.update(now,p.pinned,hand.trigger_pressed,
                !old_trigger[owner],ui_length(pose.p-d.start_grip.p)):PanelLatch::Action::None;
            if(action!=PanelLatch::Action::None){
                p.pinned=!p.pinned;
                p.locked_at=p.pinned?now:0;
                p.unlocked_at=p.pinned?0:now;
                p.docking=p.placing=false;
                // A workspace switch can precede Grip-up and retire the
                // entire editor. Keep this confirmed state in session memory
                // immediately. Only the normal release writes the layout.
                if(head_available){
                    if(auto* entry=editor_stored_panel(editor_workspace,i,p.entry_choices))
                        remember_panel(p,*entry);
                }
                // Keep the original point in the hand when resistance ends.
                // The normal follow filter closes the gap without a teleport.
                if(p.pinned)d.relative=ui_relative(pose,p.pose);
                d.start_grip=pose;d.start_pose=p.pose;
                d.drive_last=pose.p;d.panel_last=p.pose.p;d.motion_tick=now;
                d.intent=false;d.drive_velocity=d.panel_velocity={};
                openxr_session_ui_haptic(owner,p.pinned?.105f:.065f);
                Log::instance().write("hand-panel",std::string(p.pinned?"locked ":action==PanelLatch::Action::Pull?"pulled free ":"unlocked ")+
                    "panel="+std::to_string(i)+" hand="+std::to_string(owner));
                continue;
            }
            if(p.pinned)continue;
        }
        if(!element_drag){
            // Sample the actual moved panel and its one-/two-hand driver, not
            // just whichever controller happened to acquire ownership first.
            auto position=d.remote?ui_pose(hand.aim).p+ui_rotate(ui_pose(hand.aim).q,{0,0,-d.ray_distance}):ui_pose(hand.grip).p;
            if(p.second>=0&&valid(s.hands[p.second].grip)&&s.hands[p.second].grip_pressed)
                position=(position+ui_pose(s.hands[p.second].grip).p)*.5f;
            const float elapsed=std::max(.001f,float(now-d.motion_tick)*.001f);
            const float a=1-std::exp(-elapsed/.035f);
            d.drive_velocity=d.drive_velocity+((position-d.drive_last)*(1/elapsed)-d.drive_velocity)*a;
            d.panel_velocity=d.panel_velocity+((p.pose.p-d.panel_last)*(1/elapsed)-d.panel_velocity)*a;
            d.drive_last=position;d.panel_last=p.pose.p;d.motion_tick=now;
        }
        if(element_drag&&d.element_scale){
            // Distance from the addressed element in its own plane gives a
            // direction-independent scale gesture. Never changes local Z.
            const auto local=ui_rotate(ui_inverse(p.pose.q),ui_pose(hand.grip).p-d.start_grip.p);
            const float projected=local.x*d.scale_direction.x+local.y*d.scale_direction.y;
            const float wanted=std::clamp(d.start_element_scale*std::exp(projected*5.f),.4f,2.5f);
            const float current=hand_ui_calibration_element(i,c.selected_element).scale;
            hand_panel_layout_scale(i,c.selected_element,current+(wanted-current)*scale_follow,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0);continue;
        }
        if(element_drag){
            // After acquisition the author may drag a widget across a gap
            // or into new space. Preserve the calibration plane and its reach.
            auto plane=p;plane.contour.reset();
            float x=0,y=0,t=0;if(hand_panel_ray(plane,ui_pose(hand.aim),x,y,t,.20f)&&size_t(d.element)<elements.size()){
                // Resolve by stable control id; rebuilding the visible list must
                // never turn an in-flight drag into a different Stock control.
                const auto found=std::find_if(elements.begin(),elements.end(),[&](const auto& e){return e.panel==i&&e.id==c.selected_element;});
                if(found!=elements.end()){
                    // Reflow is a preview from the drag-start layout, not cumulative
                    // displacement. Neighbours return when the driver returns.
                    const auto id=found->id;
                    c.elements.erase(std::remove_if(c.elements.begin(),c.elements.end(),[&](const auto& e){return e.panel==i;}),c.elements.end());
                    for(const auto& e:d.layout_values)if(e.panel==i)c.elements.push_back(e);
                    elements.erase(std::remove_if(elements.begin(),elements.end(),[&](const auto& e){return e.panel==i;}),elements.end());
                    for(const auto& e:d.layout_geometry)if(e.panel==i)elements.push_back(e);
                    float dx=x/p.scale-d.hit_start.x,dy=y/p.scale-d.hit_start.y;
                    const UiVec raw{dx,dy,0};d.motion=d.motion*.65f+(raw-d.last_drag)*.35f;d.last_drag=raw;
                    // Outside the original content envelope a soft resistance
                    // requires deliberate extra travel before growing the panel.
                    float l=1e3f,r=-1e3f,b=1e3f,t=-1e3f;UiElement moving{};
                    for(const auto& e:d.layout_geometry)if(e.panel==i){l=std::min(l,e.x-e.width*.5f);r=std::max(r,e.x+e.width*.5f);b=std::min(b,e.y-e.height*.5f);t=std::max(t,e.y+e.height*.5f);if(e.id==id)moving=e;}
                    const auto resistance=[](float value,float low,float high){if(value<low)return low+(value-low)*.12f;if(value>high)return high+(value-high)*.12f;return value;};
                    dx=resistance(dx,l-moving.x+moving.width*.5f-.004f,r-moving.x-moving.width*.5f+.004f);
                    dy=resistance(dy,b-moving.y+moving.height*.5f-.004f,t-moving.y-moving.height*.5f+.004f);
                    if(std::abs(dx-d.snap_x)<.018f)dx=d.snap_x;else d.snap_x=999;
                    if(std::abs(dy-d.snap_y)<.018f)dy=d.snap_y;else d.snap_y=999;
                    UiLayoutSnap snap;
                    hand_panel_layout_move(i,id,dx,dy,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0,&snap,d.motion);
                    // Latch only a real successful alignment, never a collision
                    // stop or the arbitrary amount a neighbouring group yielded.
                    if(snap.x)d.snap_x=snap.dx;
                    if(snap.y)d.snap_y=snap.dy;
                }}
            continue;}
        if(p.second>=0){const unsigned second=unsigned(p.second);blocked[second]=true;
            if(!valid(s.hands[second].grip)||!s.hands[second].grip_pressed){
                resume_single(owner);continue;
            }
            else {const auto first_pose=ui_pose(hand.grip),second_pose=ui_pose(s.hands[second].grip);
                const auto a=first_pose.p+ui_rotate(first_pose.q,d.grab_offset[p.owner]),b=second_pose.p+ui_rotate(second_pose.q,d.grab_offset[second]);
                // Explicit depth intent freezes actual material contacts. No
                // wrist-angle or hand-separation term drives curvature.
                const auto la=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),a-p.pose.p));
                const auto lb=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),b-p.pose.p));
                const float width=(p.right-p.left)*p.scale,center=(p.left+p.right)*p.scale*.5f;
                const bool opposite=(la.x-center)*(lb.x-center)<0&&std::abs(la.x-lb.x)>width*.5f;
                const bool eligible=i<hand_panel_keyboard&&!d.remote&&p.detached&&(i>=4||hand_panel_personal_role(i))&&width>2.f*ui_length(stock_hand_neutral_tip(0));
                // A new physical press starts curvature. Releasing its owner
                // cannot immediately re-enter through the other held trigger.
                const bool new_owner_press=hand.trigger_pressed&&!old_trigger[owner];
                const bool new_second_press=s.hands[second].trigger_pressed&&!old_trigger[second];
                if(d.two_mode!=2&&eligible&&opposite&&(new_owner_press||new_second_press)){
                    d.curve_grab=hand_panel_curve_begin(p,a,b);d.two_mode=2;
                    d.curve_trigger=new_owner_press?owner:second;
                    d.drive_velocity=d.panel_velocity={};
                }
                if(d.two_mode==2){
                    PanelCost::state=3;
                    hand_panel_curve_follow(p,d.curve_grab,a,b,scale_follow);
                    d.drive_velocity=d.panel_velocity={};continue;
                }
                hand_panel_two_follow(p,d.two_grab,a,b,first_pose.q,second_pose.q,follow,scale_follow);
                continue;}}
        const auto aim=ui_pose(hand.aim);
        const auto grip=d.remote?UiPose{aim.p+ui_rotate(aim.q,{0,0,-d.ray_distance}),aim.q}:ui_pose(hand.grip);
        if(!d.intent){const auto delta=ui_mul(ui_inverse(d.start_grip.q),grip.q);
            const bool catch_up=d.latch.consumed&&!p.pinned&&
                    ui_length(ui_compose(grip,d.relative).p-p.pose.p)>.001f;
                if(!catch_up&&ui_length(grip.p-d.start_grip.p)<.018f&&std::abs(delta.w)>.9962f)continue;
            d.intent=true; // filtered follow begins only after deliberate displacement
        }
        const auto target=ui_compose(grip,d.relative);
        p.pose.p=p.pose.p+(target.p-p.pose.p)*follow;p.pose.q=ui_blend(p.pose.q,target.q,follow);
        if(!d.left_dock && ui_length(p.pose.p-p.anchor().p)>.16f)d.left_dock=true;
        if(c.active&&c.pose_editing&&i<4&&!p.detached)persist_pose(i,s);
    }
    if(!editor)follow_time_panel();
    // A disposed Stock surface may retain its personal placement target for
    // persistence/reopening. It no longer owns an active manipulation or input.
    const bool manipulating=std::any_of(panels.begin(),panels.end(),[](const auto& p){return p.valid&&(p.owner>=0||p.second>=0||p.docking||p.placing);});
    if(manipulating||c.active)settle_until=GetTickCount64()+180;
    for(unsigned h=0;h<2;++h){
        if(manipulating||c.active||was_editing||!valid(s.hands[h].aim))action_release[h]=true;
        else if(!s.hands[h].trigger_pressed&&!s.hands[h].grip_pressed)action_release[h]=false;
        blocked[h]=blocked[h]||c.active||manipulating||action_release[h]||GetTickCount64()<settle_until;
        old_grip[h]=s.hands[h].grip_pressed;old_trigger[h]=s.hands[h].trigger_pressed;
    }
    was_editing=c.active;
}
const std::array<UiPanel,hand_panel_count>& hand_panels(){return panels;}
const std::vector<UiElement>& hand_panel_elements(){return elements;}
const std::array<UiPointer,2>& hand_panel_pointers(){return pointers;}
float hand_panel_latch_progress(unsigned id){
    return id<hand_panel_count&&panels[id].owner>=0?drag[id].latch.progress:0.f;
}
bool hand_panel_border_contact(unsigned id,unsigned h,UiVec& local){
    if(id>=hand_panel_count||h>=2||!panels[id].valid)return false;
    const auto& p=panels[id];const auto& pointer=pointers[h];
    if((p.owner==int(h)||p.second==int(h))&&drag[id].element<0){
        if(drag[id].remote)local=remote_border_contact[id]*p.scale;
        else {
            const auto point=p.pinned?drag[id].start_grip.p:grip_contact_points[h];
            local=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),point-p.pose.p));
        }
        local.z=0;return true;
    }
    if(pointer.valid&&pointer.grabbable&&pointer.panel_id==int(id)){
        local=hand_panel_unbend(p,ui_rotate(ui_inverse(p.pose.q),pointer.tip-p.pose.p));local.z=0;return true;
    }
    return false;
}
bool hand_panel_touch_intent(unsigned h){return h<2&&touch_intent[h];}
bool hand_panel_blocks_input(unsigned h){return h<2&&blocked[h];}
bool hand_panel_guards_world(unsigned h){return h<2&&guarded[h];}
bool hand_panel_editing(){return hand_ui_calibration_edit().active;}
namespace {
constexpr float layout_gap=.0007f;
bool overlap(const UiElement& a,const UiElement& b){return a.panel==b.panel&&a.id!=b.id&&
    std::abs(a.x-b.x)<(a.width+b.width)*.5f+layout_gap-.00001f&&
    std::abs(a.y-b.y)<(a.height+b.height)*.5f+layout_gap-.00001f;}
}
uint32_t hand_panel_element_at(unsigned panel,float x,float y,bool individual){
    std::vector<uint32_t> visited;
    for(const auto& first:elements)if(first.panel==panel){const auto group=hand_ui_element_group(first.id);
        if(!individual&&std::find(visited.begin(),visited.end(),group)!=visited.end())continue;visited.push_back(group);
        float l=1e3f,r=-1e3f,b=1e3f,t=-1e3f;
        for(const auto& e:elements)if(e.panel==panel&&(individual?e.id==first.id:hand_ui_element_group(e.id)==group)){
            l=std::min(l,e.x-e.width*.5f);r=std::max(r,e.x+e.width*.5f);b=std::min(b,e.y-e.height*.5f);t=std::max(t,e.y+e.height*.5f);}
        if(x>=l&&x<=r&&y>=b&&y<=t)return first.id;
    }return 0;
}
float hand_panel_dock_proximity(unsigned id,UiPose* preview){
    if(id==3&&hand_panel_personal_role(id))return 0;
    if((id>=4&&id!=hand_panel_queue)||hand_ui_calibration_edit().active)return 0;
    const auto& p=panels[id];if(p.pinned||!p.detached||p.owner<0||p.second>=0||drag[id].element>=0)return 0;
    if(hand_panel_back_slot(id)){
        if(!drag[id].left_dock)return 0;
        const unsigned side=unsigned(p.owner)^1u;
        bool inner=false;
        const auto* slot=wrist_target(id,side,inner);
        if(!slot)return 0;
        if(preview)*preview=*slot;
        return std::clamp((.16f-ui_length(p.pose.p-slot->p))/.055f,0.f,1.f);
    }
    if(p.owner==int(p.hand))return 0;
    if(old_grip[p.hand]||GetTickCount64()-grip_started[p.owner]<550)return 0;
    const auto& other=pointers[p.hand];if(other.physical_near&&other.panel_id==int(id))return 0;
    const auto q=ui_mul(ui_inverse(p.dock.q),p.pose.q);
    if(std::abs(q.w)<.65f)return 0;
    return std::clamp((.16f-ui_length(p.pose.p-p.dock.p))/.09f,0.f,1.f);
}
bool hand_panel_layout_move(unsigned panel,uint32_t id,float dx,float dy,bool individual,UiLayoutSnap* snap,UiVec motion){
    if(snap)*snap={};
    if(panel>=3||!std::isfinite(dx)||!std::isfinite(dy))return false;
    const auto group=hand_ui_element_group(id);
    const auto moving=[&](const UiElement& e){return e.panel==panel&&(individual?e.id==id:hand_ui_element_group(e.id)==group);};
    // Choose the nearby semantic target first. A distant portrait edge must
    // not win simply because its coordinate is a fraction closer to an axis.
    UiElement bounds{};bool first=true;
    float ml=0,mr=0,mb=0,mt=0;
    for(const auto& e:elements)if(moving(e)){if(first){ml=mr=e.x;mb=mt=e.y;first=false;}ml=std::min(ml,e.x-e.width*.5f);mr=std::max(mr,e.x+e.width*.5f);mb=std::min(mb,e.y-e.height*.5f);mt=std::max(mt,e.y+e.height*.5f);}
    if(first)return false;bounds={panel,id,(ml+mr)*.5f,(mb+mt)*.5f,mr-ml,mt-mb};
    // Compare semantic bounds, not each portrait/floor-half independently.
    std::vector<UiElement> targets;
    for(const auto& o:elements)if(o.panel==panel&&!moving(o)){
        const auto key=hand_ui_element_group(o.id);
        auto found=std::find_if(targets.begin(),targets.end(),[&](const auto& t){return t.id==key;});
        if(found==targets.end()){auto v=o;v.id=key;targets.push_back(v);}else{
            const float l=std::min(found->x-found->width*.5f,o.x-o.width*.5f),r=std::max(found->x+found->width*.5f,o.x+o.width*.5f);
            const float b=std::min(found->y-found->height*.5f,o.y-o.height*.5f),t=std::max(found->y+found->height*.5f,o.y+o.height*.5f);
            found->x=(l+r)*.5f;found->y=(b+t)*.5f;found->width=r-l;found->height=t-b;}
    }
    float adjust_x=0,adjust_y=0,target_score=1e3f;bool snapped_x=false,snapped_y=false;
    const float motion_length=ui_length(motion);if(motion_length>.0001f)motion=motion*(1/motion_length);
    for(const auto& o:targets){
        const auto& e=bounds;const float x=o.x-e.x-dx,y=o.y-e.y-dy;
        const float gapx=std::max(0.f,std::abs(x)-(o.width+e.width)*.5f),gapy=std::max(0.f,std::abs(y)-(o.height+e.height)*.5f);
        if(std::hypot(gapx,gapy)>.065f)continue;
        float bx=.009f,by=.009f,ax=0,ay=0;bool hasx=false,hasy=false;
        const float xa[]{o.x,o.x-o.width*.5f+e.width*.5f,o.x+o.width*.5f-e.width*.5f,o.x+(o.width+e.width)*.5f+layout_gap,o.x-(o.width+e.width)*.5f-layout_gap};
        const float ya[]{o.y,o.y-o.height*.5f+e.height*.5f,o.y+o.height*.5f-e.height*.5f,o.y+(o.height+e.height)*.5f+layout_gap,o.y-(o.height+e.height)*.5f-layout_gap};
        for(unsigned k=0;k<5;++k){
            const float cx=xa[k]-e.x-dx,cy=ya[k]-e.y-dy;
            if((k<3||gapy<.006f)&&std::abs(cx)<bx){bx=std::abs(cx);ax=cx;hasx=true;}
            if((k<3||gapx<.006f)&&std::abs(cy)<by){by=std::abs(cy);ay=cy;hasy=true;}}
        if(!hasx&&!hasy)continue;
        const float away=motion_length>.0001f&&x*motion.x+y*motion.y<-.015f?.008f:0;
        const float score=std::hypot(gapx,gapy)*.65f+std::hypot(x,y)*.20f+std::min(bx,by)+away;
        if(score<target_score){target_score=score;adjust_x=ax;adjust_y=ay;snapped_x=hasx;snapped_y=hasy;}
    }
    dx+=adjust_x;dy+=adjust_y;
    const int steps=std::max(1,int(std::ceil(std::max(std::abs(dx),std::abs(dy))/.001f)));
    if(steps>1000)return false;
    const float sx=dx/steps,sy=dy/steps;bool changed=false;
    const bool push_intent=std::max(std::abs(dx),std::abs(dy))>.006f;
    for(int step=0;step<steps;++step){auto next=elements;std::vector<uint32_t> pushed;
        for(auto& e:next)if(moving(e)){e.x+=sx;e.y+=sy;}
        bool allowed=true;
        for(unsigned pass=0;pass<4&&allowed;++pass){bool found=false;
            for(const auto& a:next){if(!moving(a)&&std::find(pushed.begin(),pushed.end(),hand_ui_element_group(a.id))==pushed.end())continue;
                for(const auto& b:next)if(!moving(b)&&hand_ui_element_group(a.id)!=hand_ui_element_group(b.id)&&overlap(a,b)){
                    const auto g=hand_ui_element_group(b.id);
                    // One directly addressed neighbouring group can yield.
                    // Further collisions resist the drag instead of compressing
                    // an entire row into minimum-gap dominoes.
                    if(!push_intent||(std::find(pushed.begin(),pushed.end(),g)==pushed.end()&&pushed.size()>=1)){allowed=false;break;}
                    const bool horizontal=std::abs(dx)>=std::abs(dy);
                    const float amount=horizontal?(dx>=0?a.x+(a.width+b.width)*.5f+layout_gap-b.x:a.x-(a.width+b.width)*.5f-layout_gap-b.x):
                        (dy>=0?a.y+(a.height+b.height)*.5f+layout_gap-b.y:a.y-(a.height+b.height)*.5f-layout_gap-b.y);
                    if(std::find(pushed.begin(),pushed.end(),g)==pushed.end())pushed.push_back(g);
                    for(auto& target:next)if(target.panel==panel&&hand_ui_element_group(target.id)==g){if(horizontal)target.x+=amount;else target.y+=amount;}
                    found=true;break;
                }if(found||!allowed)break;
            }if(!found)break;
        }
        for(size_t i=0;i<next.size()&&allowed;++i){const auto& e=next[i];if(e.panel!=panel)continue;
            const auto offset=hand_ui_calibration_element(panel,e.id);
            if(std::abs(offset.x+e.x-elements[i].x)>.2f||std::abs(offset.y+e.y-elements[i].y)>.2f)allowed=false;
            for(const auto& b:next)if(overlap(e,b))allowed=false;
        }
        float left=1e3f,right=-1e3f,bottom=1e3f,top=-1e3f,area=0,largest=0;
        for(const auto& e:next)if(e.panel==panel){left=std::min(left,e.x-e.width*.5f);right=std::max(right,e.x+e.width*.5f);bottom=std::min(bottom,e.y-e.height*.5f);top=std::max(top,e.y+e.height*.5f);area+=e.width*e.height;largest=std::max({largest,e.width,e.height});}
        const float bound=std::min(.32f,std::max(.14f,largest+std::sqrt(area)*1.25f));
        if(right-left>bound||top-bottom>bound)allowed=false;
        if(!allowed)break;
        for(size_t i=0;i<next.size();++i)if(next[i].panel==panel){auto& off=hand_ui_calibration_element(panel,next[i].id);off.x+=next[i].x-elements[i].x;off.y+=next[i].y-elements[i].y;}
        elements=std::move(next);changed=changed||std::abs(sx)+std::abs(sy)>.000001f;
    }
    if(changed)++hand_ui_calibration_edit().revision;
    if(snap&&changed){float l=1e3f,r=-1e3f,b=1e3f,t=-1e3f;
        for(const auto& e:elements)if(moving(e)){l=std::min(l,e.x-e.width*.5f);r=std::max(r,e.x+e.width*.5f);b=std::min(b,e.y-e.height*.5f);t=std::max(t,e.y+e.height*.5f);}
        snap->dx=(l+r)*.5f-bounds.x;snap->dy=(b+t)*.5f-bounds.y;
        snap->x=snapped_x&&std::abs(snap->dx-dx)<.0001f;snap->y=snapped_y&&std::abs(snap->dy-dy)<.0001f;
    }return changed;
}
bool hand_panel_layout_scale(unsigned panel,uint32_t id,float desired,bool individual){
    if(panel>=3||!std::isfinite(desired))return false;
    auto& c=hand_ui_calibration_edit();const auto group=hand_ui_element_group(id);
    const auto selected=[&](const UiElement& e){return e.panel==panel&&(individual?e.id==id:hand_ui_element_group(e.id)==group);};
    UiVec center{};unsigned count=0;for(const auto& e:elements)if(selected(e)){center=center+UiVec{e.x,e.y,0};++count;}
    if(!count)return false;center=center*(1.f/count);
    const float old=hand_ui_calibration_element(panel,id).scale,ratio=std::clamp(desired,.4f,2.5f)/old;
    auto next=elements;
    for(auto& e:next)if(selected(e)){e.x=center.x+(e.x-center.x)*ratio;e.y=center.y+(e.y-center.y)*ratio;e.width*=ratio;e.height*=ratio;}
    if(!individual&&count>1&&ratio<1){
        // Shrinking a group must not fail merely because its already-minimal
        // gap scaled below the common clearance. Keep the authored ordering
        // and restore only the small missing gap, then re-center the group.
        std::vector<size_t> order;float l=1e3f,r=-1e3f,b=1e3f,t=-1e3f;
        for(size_t i=0;i<next.size();++i)if(selected(next[i])){order.push_back(i);l=std::min(l,next[i].x);r=std::max(r,next[i].x);b=std::min(b,next[i].y);t=std::max(t,next[i].y);}
        const bool horizontal=r-l>=t-b;
        std::sort(order.begin(),order.end(),[&](size_t a,size_t b){return horizontal?next[a].x<next[b].x:next[a].y<next[b].y;});
        for(size_t i=1;i<order.size();++i){auto& a=next[order[i-1]];auto& e=next[order[i]];
            if(overlap(a,e)){if(horizontal)e.x=std::max(e.x,a.x+(a.width+e.width)*.5f+layout_gap);
                else e.y=std::max(e.y,a.y+(a.height+e.height)*.5f+layout_gap);}}
        UiVec recenter{};for(auto i:order)recenter=recenter+UiVec{next[i].x,next[i].y,0};recenter=recenter*(1.f/count)-center;
        for(auto i:order){next[i].x-=recenter.x;next[i].y-=recenter.y;}
    }
    for(size_t i=0;i<next.size();++i)if(selected(next[i])){
        const auto& e=next[i];const auto off=hand_ui_calibration_element(panel,e.id);
        if(off.scale*ratio<.4f||off.scale*ratio>2.5f||std::abs(off.x+e.x-elements[i].x)>.2f||std::abs(off.y+e.y-elements[i].y)>.2f)return false;
        for(const auto& b:next)if(overlap(e,b))return false;
    }
    for(size_t i=0;i<next.size();++i)if(selected(next[i])){auto& off=hand_ui_calibration_element(panel,next[i].id);off.x+=next[i].x-elements[i].x;off.y+=next[i].y-elements[i].y;off.scale*=ratio;}
    elements=std::move(next);++c.revision;return true;
}
void hand_panel_group_spacing(float delta){
    auto& c=hand_ui_calibration_edit();if(!c.selected_element)return;
    const auto group=hand_ui_element_group(c.selected_element);std::vector<UiElement> members;
    for(auto e:elements)if(e.panel==c.selected&&hand_ui_element_group(e.id)==group)members.push_back(e);
    if(members.size()<2)return;
    const bool horizontal=group==0x47E97A01||group==0x8FEFFA0C;
    std::sort(members.begin(),members.end(),[&](const auto& a,const auto& b){return horizontal?a.x<b.x:a.y<b.y;});
    const auto backup=elements;const auto saved=c.elements;const float middle=float(members.size()-1)*.5f;
    // Atomic group spacing: either all members fit with the common clearance,
    // or no member moves. This never silently deforms only half a group.
    for(size_t i=0;i<members.size();++i){auto& m=members[i];const float d=(float(i)-middle)*delta;
        auto& off=hand_ui_calibration_element(c.selected,m.id);if(horizontal)off.x+=d;else off.y+=d;
        for(auto& e:elements)if(e.panel==c.selected&&e.id==m.id){if(horizontal)e.x+=d;else e.y+=d;}}
    bool valid=true;
    for(const auto& e:elements)if(e.panel==c.selected&&hand_ui_element_group(e.id)==group){
        const auto off=hand_ui_calibration_element(c.selected,e.id);if(std::abs(off.x)>.2f||std::abs(off.y)>.2f)valid=false;
        for(const auto& o:elements)if(o.panel==e.panel&&o.id!=e.id&&std::abs(e.x-o.x)<(e.width+o.width)*.5f+(layout_gap-.00001f)&&std::abs(e.y-o.y)<(e.height+o.height)*.5f+(layout_gap-.00001f))valid=false;}
    if(!valid){elements=backup;c.elements=saved;c.status=L"Mindestabstand erreicht";}else c.status=L"Gruppenabstand gleichm\u00e4\u00dfig angepasst";
    ++c.revision;
}
void hand_panel_edit_element_xy(float dx,float dy){
    auto& c=hand_ui_calibration_edit();if(c.selected_element)hand_panel_layout_move(c.selected,c.selected_element,dx,dy,(GetAsyncKeyState(VK_CONTROL)&0x8000)!=0);
}
}

namespace ts3vr {
UiPanel hand_panel_authoring_toolbar(){
    const auto& c=hand_ui_calibration_edit();auto p=hand_panels()[c.selected];
    p.pose.p=p.pose.p+ui_rotate(p.pose.q,{0,(p.bottom-.030f)*p.scale,.003f});
    p.left=-.144f;p.right=.144f;p.bottom=-.020f;p.top=.020f;return p;
}
unsigned hand_panel_ray_hand(){
    const unsigned preferred=sim_grip_ray_hand(god_world_info_hand.load());
    if(god_navigation_input_owned.load())return free_panel_ray(preferred,god_single_grip.load());
    return preferred;
}
bool hand_panel_ray_visible(unsigned h){
    if(h>=2 || sim_grip_holds(h)||hand_panel_physical_grip(h))return false;const auto& c=hand_ui_calibration_edit();
    if(!c.active&&right_stick_ray_active())return h==god_world_info_hand.load();
    if(c.active||c.debug_rays)return true;
    if(h!=hand_panel_ray_hand())return false;
    const auto& pointer=pointers[h];return pointer.panel_id>=0&&!pointer.physical_near&&(panels[pointer.panel_id].owner!=int(h)||drag[pointer.panel_id].remote);
}

uint32_t hand_panel_take_close(){return 0;} // Throw release never requests Stock Close.
void hand_panel_save_context(const wchar_t* current,const wchar_t* saved,uint32_t receipt,uint32_t session){
    load_panel_store();if(!current||!current[0]||panel_store.empty())return;
    const auto path_for=[&](const std::wstring& id){uint64_t hash=14695981039346656037ull;for(auto c:id){hash^=uint16_t(c);hash*=1099511628211ull;}return panel_store.parent_path()/L"save-panels"/(std::to_wstring(hash)+L".panels");};
    static uint32_t current_session=0;const bool new_session=session!=current_session;
    if(new_session){current_session=session;save_identity.clear();save_receipt=receipt;}
    const bool completed=!new_session&&receipt!=save_receipt&&saved&&saved[0];
    if(save_identity!=current){save_identity=current;
        // Save As carries the current session arrangement to its new identity.
        if(!completed){for(unsigned i=7;i<hand_panel_editor_first;++i){stored[i]={};customized[i]=false;initialized[i]=false;}
            std::ifstream in(path_for(save_identity));std::string header;unsigned version=0;in>>header>>version;
            unsigned id;StoredPanel v;if(header=="TS3VR-SAVE-PANELS"&&version==1)while(in>>id>>v.relative.p.x>>v.relative.p.y>>v.relative.p.z>>v.relative.q.x>>v.relative.q.y>>v.relative.q.z>>v.relative.q.w>>v.scale>>v.curve){
                const float n=std::sqrt(v.relative.q.x*v.relative.q.x+v.relative.q.y*v.relative.q.y+v.relative.q.z*v.relative.q.z+v.relative.q.w*v.relative.q.w);
                if(id>=7&&id<hand_panel_editor_first&&std::isfinite(ui_length(v.relative.p))&&ui_length(v.relative.p)<3&&n>.99f&&n<1.01f&&v.scale>=.2f&&v.scale<=2.25f&&v.curve>=0&&v.curve<=1.4f){v.present=v.detached=true;stored[id]=v;}}
        }
        Log::instance().write("panel-save","loaded identity="+std::filesystem::path(save_identity).u8string()+
            " sidecar="+path_for(save_identity).filename().string()+" stored7="+std::to_string(stored[7].present)+
            " x="+std::to_string(stored[7].relative.p.x)+" session="+std::to_string(session));
    }
    if(!completed)return;save_receipt=receipt;
    // A successful actual Stock SaveGame receipt is the only durable writer.
    const auto path=path_for(saved);std::error_code error;ts3vr::ensure_directory(path.parent_path(),error);if(error)return;
    auto temp=path;temp+=L".tmp";std::ofstream out(temp);out<<"TS3VR-SAVE-PANELS 1\n"<<std::setprecision(9);
    for(unsigned i=7;i<hand_panel_editor_first;++i){const auto& v=stored[i];if(v.present)out<<i<<' '<<v.relative.p.x<<' '<<v.relative.p.y<<' '<<v.relative.p.z<<' '<<v.relative.q.x<<' '<<v.relative.q.y<<' '<<v.relative.q.z<<' '<<v.relative.q.w<<' '<<v.scale<<' '<<v.curve<<'\n';}
    out.close();if(out&&MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))Log::instance().write("panel-save","successful Stock save receipt="+std::to_string(receipt)+" wrote save-specific dynamic placement");
}
}
