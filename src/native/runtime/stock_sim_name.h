#pragma once

#include <cstddef>
#include <cstdint>

namespace ts3vr {
// Acknowledge a matching, already initialized WorldInfo adapter once per process.
bool activate_vr_adapter();
void stock_frontend_target(uint32_t pixel);
void stock_queue_preview(uint32_t aim);
bool stock_frontend_rollover(float* rect,float width,float height,float u,float v);
bool stock_ui_hint(unsigned kind,wchar_t* out,size_t count);
void stock_keyboard_click();
void stock_request_blur(uint32_t field);
// Read-only snapshot of the already-loaded Sims HUD model. No managed call,
// object allocation, UI action, selection or gameplay mutation is performed.
bool stock_sim_name_snapshot(wchar_t* text, size_t capacity, uint64_t& sim_guid,
                             const char*& status);
// Existing controller-owned WindowBase wrappers, copied through live field metadata.
// Groups: 0 Build, 1 Buy, 2 Notifications, 3 secondary Inventory,
// 4 Pie ObjectPicker, 5 actual Pie buttons, 6 Puck Options button,
// 7 PopupMenu modal, 8 expanded inventory stack, 9 Pie visibility container,
// 10 actual Pie label windows (same Stock array ordering as group 5),
// 11 Gameplay PieMenu's actual no-interaction SimpleTextTooltip window.
// 12 Build/Buy PuckController-owned redundant HUD presentation windows.
// 13 Puck backdrops: exclude own draw only, preserve their tools descendants.
// No managed method or class initializer.
size_t stock_owned_ui_windows(unsigned group, uint32_t* handles, size_t capacity);
enum class StockEditorPane : unsigned { Tools, Page, Details, Locations, Navigation, Clipboard, Count };
constexpr unsigned kStockTownOptionsOwnerGroup=31;
constexpr unsigned kStockCasOptionsOwnerGroup=32;
size_t stock_flow_windows(StockEditorPane pane,uint32_t* handles,size_t capacity,uint32_t* library=nullptr);
uint32_t stock_simple_message_owner();
struct StockLesson {
    uint32_t bubble=0, root=0, text=0, next=0, target=0, pointer=0;
};
StockLesson stock_lesson(int motion,int& step);
bool stock_entry_labels(uint32_t& title,uint32_t& body);
uint32_t stock_cas_colour_dialog();
size_t stock_editor_ui_windows(bool cas, StockEditorPane pane, uint32_t* handles, size_t capacity, uint32_t& family_page);
bool stock_cas_relationship_windows(uint32_t& family_tree, uint32_t& choice);
uint32_t stock_cas_species();
struct StockBrowserWindows { uint32_t dialog=0, frame=0, content=0; };
bool stock_browser_windows(StockBrowserWindows& windows);
bool stock_town_tool_accepts_map_tags();
uint32_t stock_town_placement_window();
bool stock_loading_search_status(uint32_t& holder, uint32_t& points);
size_t stock_wait_ui_windows(uint32_t* handles, size_t capacity, bool& full_loading);
bool stock_notification_open();
bool stock_notification_map_hint();
uint32_t stock_notification_background_window();
struct StockNotificationPageSnapshot {int count=0,index=0,height=0,max_height=0,top=0,bottom=0,max_bottom=0,error=0;uint32_t window=0;};
bool stock_notification_page_snapshot(StockNotificationPageSnapshot& out);
bool stock_pie_center(float& x,float& y);
bool stock_pie_lifecycle(bool& live,unsigned& depth);
bool stock_pie_identity(uint64_t& identity);
bool stock_pie_selection(int& selected);
struct StockTooltipContext {uint32_t window=0,control=0,ray_owner=0,hit=0,provider=0,manager_owner=0,manager_window=0;uint64_t key=0;int stage=0,requested=0;wchar_t original[1024]{},display[1024]{};};
bool stock_tooltip_context(bool active,StockTooltipContext& context);
struct StockScrollContext {uint32_t window=0,up=0,down=0;bool horizontal=false,wheel=false;};
bool stock_scroll_context(StockScrollContext& context);
bool stock_cas_session_active();
struct StockComboPopupContext {uint32_t control=0,modal=0;};
bool stock_combo_popup_context(StockComboPopupContext& context);
uint32_t stock_dark_background_window();
uint32_t stock_catalog_expand_window(unsigned group);
struct StockLotContext {uint64_t active=0,focus=0,selected_current=0,selected_home=0;int floor=0,min_floor=0,max_floor=0;};
bool stock_lot_context_snapshot(StockLotContext& context);
// Observe the original presentation owner. No Stock state is changed.
enum class StockWorldPresentation { Unknown, Frontend, TownEditor, CreateASim, InWorld, PlayFlow };
StockWorldPresentation stock_world_presentation(bool* town_lot=nullptr,bool* build_buy=nullptr);
// The native PlayFlow model sets mIsInitialized immediately before selecting MapView.
struct StockEntryCameraState { uintptr_t model=0; bool initialized=false; };
StockEntryCameraState stock_entry_camera_state();
// Native household shutdown/zoom observations. The published Lot position
// is the original Lot::get_Position field, never an Eye navigation position.
struct StockEntryHouseholdState {
    bool hud_known=false,map_allowed=true,home_known=false;
    float home[3]{};
};
StockEntryHouseholdState stock_entry_household_state();
// Capture-only Stock lifecycle diagnostics.
bool stock_mode_diagnostic(char* text,size_t capacity);
// Bounded diagnostic on the existing UI owner task; reads live field metadata
// only. It never calls ObjectDesigner, mutates a preview or schedules Stock work.
bool stock_catalog_preview_diagnostic(char* text,size_t capacity);
bool stock_scene_tool_forwarding(bool& forwarding,uint32_t& window);
struct StockPlacementPreviewSnapshot {uint64_t held_object=0;uint32_t mode=0,epoch=0;float anchor[10]{};};
// Copied Stock owner values only; no render-thread managed method or layout query.
uint64_t stock_inventory_drop_object();
bool stock_preview_root(StockPlacementPreviewSnapshot& out);
bool stock_placement_preview_snapshot(StockPlacementPreviewSnapshot& preview);
void stock_placement_back_binding(unsigned profile);
struct StockWorldInfoStatus {uint32_t ready=0,heartbeat=0,count=0,failures=0,click_sequence=0,click_ack=0,click_result=0;};
// Own adapter mailbox only. Never writes Stock MapView/MapTag/lot fields.
bool stock_world_info_request(bool active, StockWorldInfoStatus& status,bool update_request=true);
struct StockWorldInfoMarker {
    uint32_t index=0,generation=0,image=0,type=0;bool moving=false;
    float x=0,y=0,z=0;
    uint32_t background=0,color=0xffffffffu,shell=0,mask=0;
    uint32_t live_visibility=0,burst=0,badge=0,badge_glow=0,badge_kind=0;
    uint32_t festival=0,estate=0,other_sims=0,active_plumbob=0;
    uint32_t second_icon=0,third_icon=0;
    int estate_level=-1;
    bool objective=false;
};
// A changed list invalidates every cached index, including those still in bounds.
enum class StockMotionRead { Unavailable, Current, ListChanged };
StockMotionRead stock_world_motion(StockWorldInfoMarker* markers,size_t count);
size_t stock_world_info_markers(StockWorldInfoMarker* markers,size_t capacity,bool town_editor,bool automatic_only=false);
bool stock_world_info_click(uint32_t index,uint32_t generation,float x,float y,
    uint32_t* sequence = nullptr);
bool stock_options_close(uint32_t window);
bool stock_exit_committed();
bool stock_background_quit_request();
bool stock_pie_pointer(float x,float y,bool physical_release=false,bool spatial_valid=true);
uint32_t stock_pie_mutation_epoch();
}

namespace ts3vr {
enum class StockSimGripOperation : uint32_t { Begin=1, Move, Place, Toss, Cancel, Transfer, RetryBegin };
enum class StockSimGripResult : uint32_t { None, Held, Rejected, Placed, Tossing, SentHome, Restored, Waiting };
struct StockSimGripActor { uint64_t id=0; float x=0,y=0,z=0; };
struct StockSimGripSnapshot {
    uint32_t world=0,sequence=0,acknowledged=0,count=0;
    StockSimGripResult result=StockSimGripResult::None;
    StockSimGripActor actors[16]{},movable[2]{};
    uint32_t pinch_mode=0; // 1 Live, 2 Buy, 3 Build with an empty Hand Tool
    uint64_t requested_actor=0;
    float pose[26]{}; // held pose, timestamped flight segment or verified return transform
};
bool stock_sim_grip_snapshot(StockSimGripSnapshot& out, unsigned slot=0);
bool stock_sim_grip_probes(uint32_t world, unsigned mask, const float positions[6]);
// World-space right and up of the hand. The managed side reconstructs
// the third axis, keeping a proper rotation even across coordinate spaces.
struct StockSimGripFrame {
    float rx=1, ry=0, rz=0;
    float ux=0, uy=1, uz=0;
};
bool stock_sim_grip_request(uint32_t world,uint64_t actor,StockSimGripOperation operation,
                           float x,float y,float z,uint32_t& sequence,const StockSimGripFrame& frame, unsigned slot=0);
uint32_t stock_world_session();
bool stock_inventory_dragging();
uint32_t stock_inventory_phone();
struct StockPresentationReceipt {wchar_t current[512]{},saved[512]{};uint32_t world_session=0,save_sequence=0,save_observer=0,close_sequence=0,close_result=0,development_result=0;uint64_t highlighted=0,live_drag_candidate=0;};
bool stock_presentation_tick(uint64_t hover,uint32_t close_window,StockPresentationReceipt& receipt);
}
