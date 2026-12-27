#pragma once
#include <d3d9.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <memory>

namespace ts3vr {

inline constexpr float sim_browser_detail_height=602.f;

inline constexpr bool lesson_uses_both_hands(unsigned step){
    return step==2 || step==4 || step==5 || step==17;
}

// Only the first Buy lesson uses this Stock layout. The tool backdrop is
// the measured anchor (150 x 156), not a position on the desktop or hand.
// Emit non-overlapping paint regions only. Unknown layouts fall through to
// their unmodified surface and never inherit a guessed highlight.
template<class Paint>
bool lesson_catalog_regions(float left,float top,float right,float bottom,
                            const RECT& tools,bool choose_room,float strip_left,float strip_right,Paint emit){
    const float k=float(tools.right-tools.left)/150.f;
    // The product card above the catalog can extend the same texture.
    // Keep that extension bright and anchor the rail at the tool backdrop.
    const float rail_top=bottom-187*k;
    if(k<=0 || std::abs(tools.left-left)>2 || std::abs(tools.bottom-bottom)>2 ||
       std::abs((tools.top-rail_top)-32*k)>2 || top>rail_top+2 ||
       right-left<545*k || strip_right<=strip_left ||
       strip_left<left || strip_right>right)return false;
    // Bent panels arrive as horizontal UV intervals. Intersect the same
    // catalog regions with each interval, keeping its existing 3D pose.
    const auto paint=[&](float x,float y,float end,float lower,bool dim){
        if(x<strip_left)x=strip_left;
        if(end>strip_right)end=strip_right;
        if(x<end)emit(x,y,end,lower,dim);
    };
    if(top<rail_top){
        paint(left,top,right,rail_top,false);
        top=rail_top;
    }
    const float edge=left+136*k; // end of the tool strip in the transparent gutter
    if(!choose_room){
        paint(left,top,edge,bottom,true);
        paint(edge,top,right,bottom,false);
        return true;
    }
    // The active room tab and current sort stay bright. The room row
    // becomes available as soon as the player is placing furniture.
    const float tab=left+323*k,tab_end=tab+40*k,other_sorts=left+191*k;
    const float rail=top+37*k,sort=top+70*k;
    paint(left,top,tab,rail,true);
    paint(tab,top,tab_end,rail,false);
    paint(tab_end,top,right,rail,true);
    paint(left,rail,edge,sort,true);
    paint(edge,rail,other_sorts,sort,false);
    paint(left,sort,other_sorts,bottom,true);
    paint(other_sorts,rail,right,bottom,false);
    return true;
}

// Rendered privately from the current game's localized controls. No screen
// capture, file asset or UI handle is retained in the texture cache.
struct IntroCard {
    std::wstring title,body;
    bool next=false;
    unsigned next_state=0;
    unsigned gesture=0,profile=4,phase=0,left_profile=4;
};
// Bind the Simoleon sign to its amount in either local ordering.
// The localized game string and the texture cache key stay unchanged.
inline std::wstring lesson_display_text(std::wstring text){
    // Remaining markers (e.g. unavailable controller art) are plain paragraphs.
    for(size_t p=0;(p=text.find(L'~',p))!=std::wstring::npos;p+=2)
        text.replace(p,1,L"\n\n");
    const auto digit=[](wchar_t c){return c>=L'0'&&c<=L'9';};
    for(size_t i=1;i+1<text.size();++i){
        if(text[i]==L' '&&((text[i+1]==L'\u00a7'&&digit(text[i-1]))||
                           (text[i-1]==L'\u00a7'&&digit(text[i+1]))))
            text[i]=L'\u00a0';
    }
    return text;
}
IDirect3DTexture9* intro_card_texture(IDirect3DDevice9*,const IntroCard&,float& height);
inline constexpr uint32_t entry_create=0x54535100u,entry_move=0x54535101u,entry_copy=0x54535102u,entry_status=0x54535103u,
    entry_options=0x54535104u,entry_choose=0x54535105u;
bool hand_ui_entry_art_ready();
bool hand_ui_entry_choice_art_ready();
bool hand_ui_wish_offer_art_ready();
// The short, tailless greeting is drawn 100 UI units below the top
// of AA104. The AA105 library/lot bubble uses its whole logical area.
// Keep a small margin around the actual shadow in the installed layout.
template<class Rect> inline Rect entry_greeting_bounds(Rect r){
    const float unit=(r.right-r.left)/332.f;
    if(unit>0.f && std::abs((r.bottom-r.top)-317.f*unit)<1.f){
        r.top+=98.f*unit;
        r.bottom+=62.f*unit;
    }
    return r;
}
inline constexpr float entry_card_width=.430f,entry_card_height=entry_card_width*(120.f/256.f);
inline constexpr float entry_button_width=.214f,entry_button_height=.138f,entry_button_gap=.010f;
// Next is drawn into the 512px card. Use the same centre and radius for native input.
inline constexpr float lesson_next_x=445.f,lesson_next_bottom=63.f,lesson_next_size=76.f;
inline constexpr float lesson_card_width=.1814f;
// All lessons share the reading axis. Only tall cards or the open
// category strip need extra clearance; never stack a full wrist height.
inline constexpr float lesson_card_elevation(unsigned step,float height_m,float normal){
    if(height_m<=0)return normal;
    const float minimum=height_m*.5f-(step==15?.012f:.056f);
    return minimum>normal?minimum:normal;
}
// Only move the temporary Sim browser at open time. Keep the lesson on
// its reading axis, and reserve the full card plus the returning animation.
inline float lesson_browser_offset(float bottom) {
    constexpr float card_top=(.191f+.282f*132.f/336.f)*.60f;
    const float top=bottom*(.82f/.663156211f)-card_top-.055f-.024f;
    return std::clamp(top,-.34f,-.045f);
}
struct HandUiImagePixels {
    uint32_t width=0,height=0;
    std::vector<uint32_t> argb;
};
struct HandUiPageTab {
    uint32_t id = 0;
    bool enabled = false;
    std::wstring label;
    bool operator==(const HandUiPageTab& b) const {
        return id==b.id && enabled==b.enabled && label==b.label;
    }
};
// Presentation-only snapshot. No gameplay action, simulation value or menu
// hierarchy is owned here. All mutable values come from live Stock widgets.
struct HandUiPresentationItem {
    uint32_t id = 0;
    bool enabled = false;
    bool selected = false;
    bool highlighted = false;
    bool pressed = false;
    std::wstring caption;
    // Localized Sims-owned explanatory text (normally WindowBase.TooltipText).
    // This is presentation content only; it never identifies or dispatches an
    // action. Empty is valid for icon-only controls.
    std::wstring label;
    float aspect = 1.0f;
    float fill = 0.0f;
    uint32_t fill_color = 0;
    uint32_t background_color = 0;
    // Optional image copied from the exact live Stock UIImage behind this
    // control. It is presentation data only and never identifies game state.
    std::shared_ptr<const HandUiImagePixels> image;
    // Read-only Stock page snapshot used by the Sim-palm page shell. The
    // selected page id is copied from Sims' Navigation buttons; every row is
    // copied from a live Stock Text/Window control. Empty rows are valid and
    // are never filled with TS3VR-authored gameplay data.
    uint32_t page_id = 0;
    std::array<uint32_t,3> browser_cards{};
    uint32_t browser_hover = 0;
    bool browser_detail = false;
    bool browser_sim_hud = false;
    bool native_detail_content = false;
    // The visible original Puck trigger selects the walls-up/cutaway/down glyph.
    uint32_t wall_mode_control = 0;
    bool return_to_town = false;
    uint32_t page_tab_count = 0;
    std::array<HandUiPageTab, 8> page_tabs{};
    uint32_t page_row_count = 0;
    std::array<uint8_t,6> motive_slots{{0,1,2,3,4,5}};
    // The three rising and three falling indicators are separate Stock windows.
    std::array<uint8_t,6> motive_arrows{};
    std::array<bool,6> motive_arrow_overlay{};
    std::vector<std::wstring> page_rows = std::vector<std::wstring>(6);
    std::vector<float> page_row_fills = std::vector<float>(6,-1.0f);
    std::vector<uint32_t> page_row_fill_colors = std::vector<uint32_t>(6);
    std::vector<std::shared_ptr<const HandUiImagePixels>> page_images;
    // Presentation viewport only; never a Sims selection or gameplay value.
    float view_scroll_y = 0;
    bool wish_offer_separated=false,wish_offer_gold=false;
    float mood_marker=.5f;
    void append_page_row(const std::wstring& text) {
        if(page_row_count==page_rows.size()) {
            page_rows.emplace_back();page_row_fills.push_back(-1);
            page_row_fill_colors.push_back(0);
        }
        page_rows[page_row_count++]=text;
    }
    bool operator==(const HandUiPresentationItem& b) const {
        return id == b.id && enabled == b.enabled && selected == b.selected && highlighted == b.highlighted && pressed == b.pressed &&
            caption == b.caption && label == b.label &&
            aspect == b.aspect && fill == b.fill &&
            fill_color == b.fill_color && background_color == b.background_color &&
            image == b.image && wall_mode_control == b.wall_mode_control && return_to_town == b.return_to_town &&
            page_id == b.page_id && page_tab_count == b.page_tab_count &&
            browser_detail == b.browser_detail && browser_sim_hud == b.browser_sim_hud && native_detail_content == b.native_detail_content && browser_cards == b.browser_cards && browser_hover == b.browser_hover && page_tabs == b.page_tabs && page_row_count == b.page_row_count &&
            motive_slots == b.motive_slots && motive_arrows == b.motive_arrows && motive_arrow_overlay == b.motive_arrow_overlay &&
            page_rows == b.page_rows && page_row_fills == b.page_row_fills &&
            page_row_fill_colors == b.page_row_fill_colors && page_images==b.page_images && view_scroll_y==b.view_scroll_y &&
            wish_offer_separated==b.wish_offer_separated && wish_offer_gold==b.wish_offer_gold && mood_marker==b.mood_marker;
    }
};
// Premultiplied A8R8G8B8 in the same display-value contract as the clean Stock
// UI source. The existing hand shader / Stock Eye curve handles presentation.
bool hand_ui_presentation_update(IDirect3DDevice9*, const std::vector<HandUiPresentationItem>&);
IDirect3DTexture9* hand_ui_presentation_texture();
void hand_ui_presentation_uv(size_t, float&, float&, float&, float&);
void hand_ui_presentation_release();
std::wstring hand_ui_visible_stock_label(const std::wstring&);
struct HandUiPageRegion {uint32_t row;float x,y,width,height;};
std::vector<HandUiPageRegion> hand_ui_presentation_row_regions(const HandUiPresentationItem&);
float hand_ui_presentation_max_scroll(const HandUiPresentationItem&);
// Offline review/test uses the exact same painter as the runtime, never a
// separate UI mockup or simulated Sims state authority.
bool hand_ui_presentation_pixels(const std::vector<HandUiPresentationItem>&,
    std::vector<uint32_t>&, uint32_t&, uint32_t&);
}

namespace ts3vr {
// CPU-only exact comparison endpoint; no Stock/native resource access.
bool hand_ui_presentation_incremental_pixels(const std::vector<HandUiPresentationItem>&,std::vector<uint32_t>&,uint32_t&,uint32_t&);
}
