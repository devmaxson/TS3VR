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
    return step==2 || step==4 || step==5 || step==17 || step==22;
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
// An exercise is presentation state only. It never writes a tutorial state,
// advances a stock dialog, or survives a world/lesson restart.
enum class LessonExercise {
    none, zoomOut, zoomIn, hideTags, showTags, pin, unpin, detach, dock,
    stretch, bend, moveWindow, findNeeds, openNeeds, closeNeeds,
    chooseNeeds, inspectWish, openMood, readMood, pickup, place, rotate
};
struct IntroCard {
    std::wstring title,body;
    bool next=false;
    unsigned next_state=0;
    unsigned gesture=0,profile=4,phase=0,left_profile=4;
    LessonExercise exercise=LessonExercise::none;
};
struct LessonPracticeSample {
    uint64_t world=0,now=0;
    unsigned skip=0,tags=0;
    bool rendered=false,art=false,controller=false,stick=false,canBrowse=false;
    bool categories=false,needsSelected=false,detail=false;
    bool message=false,pinned=false,wrist=false,detached=false;
    bool catalog=false,moving=false,paired=false;
    float scale=1,curve=0,x=0,y=0,z=0;
    bool atLimit=false,wish=false,drawer=false,holding=false,turned=false,pie=false;
};
struct LessonPractice {
    using E=LessonExercise;
    E current=E::none;
    unsigned step=~0u,skip=0,tags=0;
    uint64_t world=0,last=0,aimSince=0;
    bool drawn=false,canSkip=false,visited=false;
    bool grabbed=false;
    float initial=0,x=0,y=0,z=0;
    std::wstring lock,unlock;
    static bool optional(E e){
        return e==E::pin||e==E::unpin||e==E::detach||e==E::dock||
            e==E::stretch||e==E::bend||e==E::moveWindow;
    }
    void enter(E e,const LessonPracticeSample& s){
        current=e;skip=s.skip;tags=s.tags;drawn=false;grabbed=false;
    }
    static bool cameraMotion(E e,int request){
        // The desktop camera only needs one genuine zoom event. Do not
        // signal it on the first half of the two-direction exercise.
        return e!=E::zoomOut && (e!=E::zoomIn || request==-5);
    }
    static std::array<std::wstring,6> sections(const std::wstring& text,unsigned& count){
        std::array<std::wstring,6> result{};
        count=0;
        for(size_t pos=0;pos<text.size();){
            auto end=text.find(L'~',pos);
            if(end==pos||count==result.size()||(end!=std::wstring::npos && end+1==text.size())){count=0;break;}
            result[count++]=text.substr(pos,end-pos);
            if(end==std::wstring::npos)break;
            pos=end+1;
        }
        return result;
    }
    void update(IntroCard& c,const LessonPracticeSample& s){
        if(!s.rendered || c.body.empty()){drawn=false;return;}
        if(world!=s.world || s.now-last>2500 || (c.gesture==18 && step!=18)){
            *this={};world=s.world;
        }
        last=s.now;
        const unsigned g=c.gesture;
        unsigned n=0;
        auto parts=sections(c.body,n);
        const bool changed=g!=step;
        // Actions owned by the game stay live. The caption follows the
        // actual target, drawer and held object, including a cancelled pick.
        if(g==6 && n==2){
            if(changed){aimSince=0;enter(E::inspectWish,s);}
            step=g;
            if(!s.wish)aimSince=0;
            else if(!aimSince)aimSince=s.now;
            if(aimSince && s.now-aimSince>=350)enter(E::none,s);
            c.exercise=current;c.body=parts[current==E::inspectWish?0:1];
            return;
        }
        if((g==8&&n==2)||(g==9&&n==3)||(g==11&&n==2)){
            step=g;
            unsigned part=g==11?unsigned(s.drawer):!s.holding?0u:g==9 && s.turned?2u:1u;
            current=g==11?(s.drawer?E::readMood:E::openMood):
                part==0?E::pickup:g==9&&part==1?E::rotate:E::place;
            c.exercise=current;c.body=parts[part];
            return;
        }
        if(changed){
            const bool afterWish=step==7 && !lock.empty() && (g==0||g==17);
            step=g;visited=false;enter(E::none,s);
            if(afterWish && s.art && !s.pinned)enter(E::pin,s);
            else {lock.clear();unlock.clear();}
        }
        // Stock advances the wish on hover. Save its independent window
        // instructions for the following visible card, across brief UI gaps.
        if(g==7 && (n==3||n==2)){
            lock=parts[1];unlock=parts[2];c.body=parts[0];return;
        }
        const bool pinning=current==E::pin||current==E::unpin;
        const bool zoom=g==5 && n==3;
        const bool pair=(g==16||g==17)&&(n==3||(g==16&&n==2));
        const bool simple=((g==14||g==23)&&n==2)||(g==23&&n==3);
        const bool needs=g==15&&(n==2||n==4||n==5||n==6);
        if(!pinning && !zoom && !pair && !simple && !needs){
            enter(E::none,s);return;
        }
        if(changed && !pinning){
            if(zoom)enter(s.atLimit?E::zoomIn:E::zoomOut,s);
            if(g==23 && s.stick && s.controller)enter(E::hideTags,s);
            if(g==15 && s.canBrowse && s.stick && s.controller)enter(E::findNeeds,s);
            if(s.art && g==16 && !s.detached)enter(E::detach,s);
            if(s.art && g==17 && c.left_profile<4)enter(E::stretch,s);
            if(s.art && g==14)enter(E::moveWindow,s);
        }
        // An unavailable controller, a missing notification or an already
        // pinned panel must never make the player's tutorial impossible.
        if(current==E::zoomOut && s.atLimit)enter(E::zoomIn,s);
        if(optional(current)&&!s.art)enter(E::none,s);
        if(drawn && canSkip && s.skip!=skip){
            const auto follow=current==E::stretch?E::bend:E::none;
            enter(follow,s);
        }else if(drawn){
            switch(current){
            case E::hideTags:case E::showTags:
                if(s.tags!=tags)enter(current==E::hideTags?E::showTags:E::none,s);
                break;
            case E::pin:
                if(s.message && s.pinned)enter(unlock.empty()?E::none:E::unpin,s);
                break;
            case E::unpin:
                if(s.message && !s.pinned)enter(E::none,s);
                break;
            case E::detach:
                if(s.wrist && s.detached)enter(n==3?E::dock:E::none,s);
                break;
            case E::dock:
                if(s.wrist && !s.detached)enter(E::none,s);
                break;
            case E::stretch:case E::bend:case E::moveWindow:{
                if(!s.catalog||!s.moving || (current!=E::moveWindow&&!s.paired)){
                    grabbed=false;break;
                }
                if(!grabbed){
                    grabbed=true;x=s.x;y=s.y;z=s.z;
                    initial=current==E::stretch?s.scale:s.curve;
                }
                if(current==E::stretch && s.scale>initial*1.04f)enter(E::bend,s);
                else if(current==E::bend && std::abs(s.curve-initial)>.06f)enter(E::none,s);
                else if(current==E::moveWindow){
                    float dx=s.x-x,dy=s.y-y,dz=s.z-z;
                    if(dx*dx+dy*dy+dz*dz>.04f*.04f)enter(E::none,s);
                }
                break;
            }
            case E::findNeeds:case E::chooseNeeds:case E::openNeeds:
                if(s.detail){
                    visited=s.needsSelected;
                    enter(n>=4?E::closeNeeds:E::none,s);
                }
                else if(n>=4){
                    auto want=s.categories ? (s.needsSelected?E::openNeeds:
                        n>=5?E::chooseNeeds:E::findNeeds) : E::findNeeds;
                    if(want!=current)enter(want,s);
                }
                break;
            case E::closeNeeds:
                if(!s.detail && (!s.categories||!visited))
                    enter(visited?E::none:E::findNeeds,s);
                break;
            default:break;
            }
        }
        if(!s.art && (!s.controller || !s.stick || (g==15&&!s.canBrowse)) && !optional(current) && current!=E::zoomIn && current!=E::zoomOut)
            enter(E::none,s);
        if(current==E::none){
            if(g==17||g==16||g==14)c.body=parts[0];
            else if(g==15 && n==6)c.body=parts[s.pie?5:4];
            else if(g==15||g==23)c.body=parts[n-1];
            return;
        }
        c.exercise=current;
        switch(current){
        case E::zoomOut:c.title=parts[0];c.body=parts[1];break;
        case E::zoomIn:c.body=parts[2];break;
        case E::pin:case E::unpin:
            c.gesture=7;c.body=current==E::pin?lock:unlock;break;
        case E::showTags:c.body=parts[n==3?1:0];break;
        case E::hideTags:case E::findNeeds:c.body=parts[0];break;
        case E::openNeeds:c.body=parts[n>=5?2:1];break;
        case E::closeNeeds:c.body=parts[n>=5?3:2];break;
        case E::dock:case E::bend:c.body=parts[2];break;
        default:c.body=parts[1];break;
        }
        // On the second zoom page the stock control owns progression again.
        if(current==E::zoomIn)return;
        canSkip=optional(current)||
            ((g==23||g==15)&&(!s.stick||(g==15&&!s.canBrowse)));
        c.next=canSkip && s.art;
        c.next_state=0;
    }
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
// Next is drawn into a 512px card. Keep a small touch margin outside the painted circle.
inline constexpr float lesson_next_x=445.f,lesson_next_bottom=63.f,lesson_next_size=76.f;
inline constexpr float lesson_card_width=.1814f;
inline constexpr float lesson_next_hit=lesson_next_size+16.f;
// Only move the temporary Sim browser at open time. Project the bottom
// of the actual, possibly moved card to the depth of the category strip.
inline float lesson_browser_offset(float bottom,float depth) {
    constexpr float card_top=(.191f+.282f*132.f/336.f)*.60f;
    const float top=bottom*(.82f/depth)-card_top-.055f-.024f;
    return std::clamp(top,-.57f,-.045f);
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
