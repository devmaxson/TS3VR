#include "ensure_directory.h"
#include "hand_ui_presentation.h"
#include "god_menu.h"
#include "sim_hand_hud_layout.h"
#include "sim_palm_widget.h"
#include "log.h"
#include "phase_cost.h"
#include "frame_metrics.h"
#include <memory>
#include <filesystem>
#include <cstring>
#include <windows.h>
#include <gdiplus.h>
#include <initializer_list>
#include <algorithm>
#include <cmath>

namespace ts3vr {
namespace {
using namespace Gdiplus;
constexpr UINT width=1024, height=4096, tile=256, row=512;
constexpr UINT columns=width/tile;
constexpr UINT page_top=3072;
constexpr size_t ordinary_slots=columns*(height/row);
constexpr size_t slots_before_page=columns*(page_top/row);
constexpr uint32_t sim_page_shell_id=0x54535047; // "TSPG", presentation-only.
constexpr uint32_t household_first_id=0x54534801; // presentation-only Stock portraits.
constexpr uint32_t household_last_id=0x54534808;
IDirect3DTexture9* texture=nullptr;
IDirect3DTexture9* intro_texture=nullptr;
IntroCard last_card{};
Color live_ink(BYTE,BYTE,BYTE);
#include "lesson_icons.inl"
float card_height=0;
ULONG_PTR gdiplus_token=0;
std::vector<HandUiPresentationItem> retained;
std::vector<RectF> tile_regions;
struct AtlasPaintCache {
    std::unique_ptr<Bitmap> bitmap;
    std::vector<HandUiPresentationItem> items;
    std::vector<RectF> regions;
    bool valid=false;
    unsigned last_dirty=0,last_visible=0;
};
AtlasPaintCache paint_cache;
bool dirty_paint_rejected=false;
bool dirty_paint_enabled() {
    static const bool enabled=[] {wchar_t v[4]{};const bool value=GetEnvironmentVariableW(L"TS3VR_PERF_HAND_ATLAS_DIRTY",v,4)>0&&v[0]==L'1';Log::instance().write("hand-atlas-dirty","configured="+std::to_string(value)+" CPU-owned snapshots only; diagnostic AB may select original");return value;}();
    return !dirty_paint_rejected&&(FrameMetrics::hand_atlas_ab_enabled()?FrameMetrics::hand_atlas_mode.load(std::memory_order_relaxed)!=0:enabled);
}

bool wide_readout(uint32_t id) { return id==0x47E97A06 || id==0x8FEFFA05 || id==entry_status; }

bool navigation_item(uint32_t id) { return id>=0x1BA48C01 && id<=0x1BA48C08; }
std::vector<RectF> atlas_regions(const std::vector<HandUiPresentationItem>& items) {
    const bool has_page=std::any_of(items.begin(),items.end(),[](const auto& item) {
        return item.id==sim_page_shell_id;
    });
    const size_t limit=has_page?slots_before_page:ordinary_slots;
    std::vector<RectF> result;
    result.reserve(items.size());
    std::vector<size_t> overflow;
    size_t ordinary=0;
    std::array<bool,ordinary_slots> occupied{};
    std::array<size_t,2> readouts{};
    size_t readout_count=0;
    for(const auto& item:items) {
        if(item.id==sim_page_shell_id){
            const float size=item.browser_sim_hud?sim_hand_hud_atlas_width:1024.f;
            result.push_back({0,float(page_top),size,size/item.aspect});
        } else if(navigation_item(item.id)){
            result.push_back({0,0,0,0});
        } else if(ordinary>=limit){
            overflow.push_back(result.size());
            result.push_back({0,0,0,0});
        } else {
            if(wide_readout(item.id) && item.aspect>=2.f && readout_count<readouts.size())
                readouts[readout_count++]=result.size();
            else occupied[ordinary]=true;
            result.push_back({float((ordinary%columns)*tile),float((ordinary/columns)*row),
                              float(tile),tile/item.aspect});
            ++ordinary;
        }
    }
    // A wide, short label can use a 512-pixel baseline without enlarging the
    // atlas. Stack both readouts in an empty pair of ordinary cells. A full
    // layout retains its original single-cell resolution when no pair fits.
    if(readout_count) {
        for(size_t slot=0;slot<limit;slot+=2) {
            if(occupied[slot] || occupied[slot+1])continue;
            for(size_t n=0;n<readout_count;++n) {
                const size_t i=readouts[n];
                result[i]={float(slot%columns*tile),float(slot/columns*row+n*tile),
                           float(2*tile),2*tile/items[i].aspect};
            }
            break;
        }
    }

    // Fill the unused lower halves of ordinary cells before the page.
    // The full household fits at the original 256-pixel portrait resolution.
    for(const auto i:overflow) {
        const float h=tile/items[i].aspect;
        bool placed=false;
        for(size_t slot=0;slot<limit;++slot) {
            const RectF region(float(slot%columns*tile),float(slot/columns*row+tile),float(tile),h);
            if(region.GetBottom()>float(slot/columns*row+row))continue;
            const auto overlaps=[&](const RectF& other) {
                return other.Width>0 && region.IntersectsWith(other);
            };
            if(std::any_of(result.begin(),result.end(),overlaps))continue;
            result[i]=region;
            placed=true;
            break;
        }
        if(!placed)return {};
    }
    return result;
}

void round_rect(Graphics& g, const RectF& r, float radius, Color fill, Color border) {
    GraphicsPath p;
    float d=radius*2;
    p.AddArc(r.X,r.Y,d,d,180,90);
    p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    p.CloseFigure();
    SolidBrush b(fill); Pen line(border,1.5f);
    g.FillPath(&b,&p); g.DrawPath(&line,&p);
}
void text(Graphics& g, const std::wstring& value, RectF r, float size, Color color, bool bold=false) {
    if (value.empty()) return;
    FontFamily family(L"Segoe UI");
    Font font(&family,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    StringFormat format;
    format.SetAlignment(StringAlignmentCenter);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush brush(color);
    g.DrawString(value.c_str(),static_cast<INT>(value.size()),&font,r,&format,&brush);
}
void fitted_stock_label(Graphics& g,const std::wstring& value,RectF r,Color color) {
    FontFamily family(L"Segoe UI");StringFormat format;
    float size=25;
    for(;size>14;size-=1) {
        Font font(&family,size,FontStyleBold,UnitPixel);RectF bounds;
        g.MeasureString(value.c_str(),static_cast<INT>(value.size()),&font,
            RectF(0,0,r.Width,10000),&format,&bounds);
        if(bounds.Height<=r.Height)break;
    }
    text(g,value,r,size,color,true);
}
std::wstring compact_stock_label(const std::wstring& value) {
    // Stock tooltips often append the current keyboard binding (" - 1",
    // " - P"). It is not the control caption and wastes scarce hand-space.
    // Remove only that narrowly recognized suffix; the localized Sims wording
    // itself remains untouched and no TS3VR translation table is involved.
    const auto separator=value.rfind(L" - ");
    if(separator!=std::wstring::npos && separator+3<value.size()) {
        const auto binding=value.substr(separator+3);
        bool recognized=binding.size()==1 &&
            ((binding[0]>=L'0'&&binding[0]<=L'9') ||
             (binding[0]>=L'A'&&binding[0]<=L'Z'));
        if(binding.size()>=2 && binding.size()<=3 && binding[0]==L'F') {
            recognized=std::all_of(binding.begin()+1,binding.end(),[](wchar_t c){return c>=L'0'&&c<=L'9';});
        }
        if(recognized)return value.substr(0,separator);
    }
    return value;
}
void chevron(Graphics& g, float x,float y,float size,bool up, Color c) {
    Pen p(c,7); p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
    PointF pts[3]{{x-size,y+(up?size/2:-size/2)},{x,y+(up?-size/2:size/2)},{x+size,y+(up?size/2:-size/2)}};
    g.DrawLines(&p,pts,3);
}
void plumbob(Graphics& g, float x, float y, float scale, Color fill, Color edge) {
    PointF points[5]{{x,y-scale},{x+scale*.58f,y},{x,y+scale},{x-scale*.58f,y},{x,y-scale}};
    SolidBrush brush(fill); Pen pen(edge,std::max(2.0f,scale*.09f));
    pen.SetLineJoin(LineJoinRound); g.FillPolygon(&brush,points,4); g.DrawLines(&pen,points,5);
}
void card(Graphics& g, float h, bool selected, bool enabled, bool pause=false) {
    const Color shadow(45,14,39,56);
    const Color fill = selected
        ? (pause ? Color(252,204,67,80) : Color(252,47,210,47))
        : (enabled ? Color(250,239,248,251) : Color(225,220,229,231));
    const Color edge = selected ? Color(255,238,255,246)
        : (enabled ? Color(242,83,153,184) : Color(210,128,148,154));
    const float radius=std::min(22.0f,(h-12)/4);
    // Soft blue Stock-like underplate and a bright inset preserve the clean
    // direction while avoiding the generic bottom-accent Material card.
    round_rect(g,{8,10,242,h-12},radius,shadow,Color(0,0,0,0));
    round_rect(g,{4,4,248,h-12},radius,fill,edge);
    round_rect(g,{9,9,238,h-22},std::max(4.0f,radius-5.0f),
        Color(0,0,0,0), selected ? Color(95,255,255,255)
                                 : Color(150,255,255,255));
    if(selected) {
        PointF jewel[4]{{128.0f,h-22.0f},{135.0f,h-15.0f},
                        {128.0f,h-8.0f},{121.0f,h-15.0f}};
        SolidBrush accent(pause ? Color(255,255,220,224)
                                : Color(255,213,255,231));
        g.FillPolygon(&accent,jewel,4);
    }
}
bool initialize_painter();
#include "stock_time_skin.inl"
#include "stock_live_menu.inl"
void paint(Graphics& g, const HandUiPresentationItem& item,float h) {
    if(item.id==0x5453FE01u){
        card(g,h,false,true,false);
        fitted_stock_label(g,item.caption,{8,3,240,h-6},Color(255,24,52,98));
        return;
    }
    if(item.id==entry_options&&stock_control_skin().entry_controls){
        const auto state=g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        const int sprite=!item.enabled?1:item.pressed?3:item.highlighted?2:0;
        g.DrawImage(stock_control_skin().atlas.get(),RectF(2,2,252,h-4),
                    float(561+60*sprite),float(stock_intro_top+1),58.f,58.f,UnitPixel);
        g.Restore(state);
        return;
    }
    if(item.id==entry_status){
        // Match the blue live controls, with a single bezel around the
        // original family, difficulty/funds and lot. Type is rendered at 2x.
        live_plate(g,{2,2,252,h-4},11,live_ink(141,178,231),live_ink(52,80,147),live_ink(31,53,102));
        live_plate(g,{5,5,246,h-10},8,live_ink(220,247,255),live_ink(144,194,225),live_ink(56,93,146));
        for(auto well:{RectF(9,h*.5f-29,64,58),RectF(77,h*.5f-29,106,58),RectF(188,h*.5f-29,58,58)})
            live_plate(g,well,2,live_ink(164,205,233),live_ink(212,250,255),live_ink(88,136,177));
        live_caption(g,item.caption,{10,6,236,23},17,live_ink(25,65,123));
        live_caption(g,item.label,{10,h-29,236,22},14,live_ink(17,45,95));
        return;
    }
    if(item.id==entry_create||item.id==entry_move||item.id==entry_choose){
        auto& skin=stock_control_skin();
        const int entry=item.id==entry_create?0:item.id==entry_move?1:2;
        const int sprite=!item.enabled?1:item.pressed?3:item.highlighted?2:0;
        const auto face=!item.enabled?PuckFace::Disabled:item.pressed?PuckFace::Selected:
            item.highlighted?PuckFace::Hover:PuckFace::Normal;
        const auto state=g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        const float side=std::min(100.f,h-80.f);
        const RectF glyph{128.f-side*.5f,12.f,side,side};
        if(skin.entry_controls && (entry!=2||skin.entry_choice_controls)){
            paint_measured_mode_face(g,{5,5,246,h-10},0,face,glyph,entry);
            const auto source_y=entry==2?stock_entry_choice_top:stock_entry_top+entry*192;
            g.DrawImage(skin.atlas.get(),glyph,float(sprite*192),float(source_y),
                        192.f,192.f,UnitPixel);
        }else dark_hud_face(g,{5,5,246,h-10},21,face);
        live_label(g,item.caption,{12,h-62,232,51},23,
                   item.enabled?live_ink(236,248,255):live_ink(144,166,200));
        g.Restore(state);
        return;
    }
    if(paint_live_control(g,item,h))return;
    const bool speed=item.id>=0x47E97A01 && item.id<=0x47E97A05;
    const bool status=item.id==0x47E97A06 || item.id==0x8FEFFA05;
    if((speed || status) && paint_stock_time(g,item,h))return;
    const Color ink=item.enabled || status ? Color(255,25,65,88):Color(255,118,137,143);
    const Color foreground=item.selected ? Color(255,255,255,255):ink;
    const Color sims_green=item.selected ? Color(255,255,255,255)
        : Color(255,47,210,47);
    const Color sims_blue=item.selected ? Color(225,255,255,255)
        : Color(255,39,132,177);
    if(item.id==kHandSimHudOpen) {
        paint_sim_hud_toggle(g,item,h);
        return;
    }
    if(item.id==sim_page_shell_id) {
        if(item.browser_sim_hud){paint_sim_hud_frame(g,item.fill,item.fill_color,item.mood_marker,
                item.wish_offer_separated,item.wish_offer_gold);return;}
        if(item.browser_cards[1]){paint_sim_overview(g,item);return;}
        if(item.browser_detail) {
            static const bool logged=[] {
                Log::instance().write("sim-page-layout",stock_sim_page_layout()?"stock":"vr");
                return true;
            }();
            (void)logged;
        }
        auto page=item;page.label=compact_stock_label(item.label);
        if(stock_control_skin().live_controls)
            draw_sim_palm_widget(g,page,h,paint_browser_detail,
                (page.browser_detail?live_ink(41,63,127):live_ink(226,243,255)).GetValue(),paint_browser_tile);
        else
            draw_sim_palm_widget(g,page,h);
        return;
    }
    if(item.id>=household_first_id && item.id<=household_last_id) {
        card(g,h,item.selected,item.enabled);
        if(item.image) {
            const auto& source=*item.image;
            Bitmap bitmap(source.width,source.height,source.width*4,PixelFormat32bppARGB,
                reinterpret_cast<BYTE*>(const_cast<uint32_t*>(source.argb.data())));
            GraphicsPath clip;RectF portrait{15,15,226,h-30};
            round_rect(g,portrait,20,Color(0,0,0,0),Color(0,0,0,0));
            const float scale=std::min(portrait.Width/source.width,portrait.Height/source.height);
            const float w=source.width*scale,hp=source.height*scale;
            g.DrawImage(&bitmap,RectF(portrait.X+(portrait.Width-w)/2,portrait.Y+(portrait.Height-hp)/2,w,hp));
        }
        if(item.selected)plumbob(g,215.0f,39.0f,16.0f,Color(255,47,210,47),Color(255,255,255,255));
        return;
    }
    card(g,h,item.selected,item.enabled || status,item.id==0x47E97A01);
    if (speed) {
        const unsigned n=item.id-0x47E97A01;
        SolidBrush b(foreground);
        if (n==0) {g.FillRectangle(&b,88.0f,72.0f,26.0f,82.0f);g.FillRectangle(&b,142.0f,72.0f,26.0f,82.0f);}
        else {
            const unsigned arrows=std::min(n,3u);
            float start=128.0f-static_cast<float>(arrows)*22.0f;
            for(unsigned i=0;i<arrows;++i){float x=start+i*44;PointF p[3]{{x,72},{x+38,113},{x,154}};g.FillPolygon(&b,p,3);}
            if(n==4)g.FillRectangle(&b,197.0f,72.0f,9.0f,82.0f);
        }
        // A restrained Plumbob cue and Stock-blue action glyph carry Sims 3's
        // visual language without binding the presentation to a bundled skin.
        plumbob(g,128.0f,43.0f,10.0f,sims_green,sims_blue);
        // Sims supplies this localized label through TooltipText. The glyph
        // remains useful at a glance, while the text removes language-specific
        // guesswork and is deliberately not baked into the asset.
        fitted_stock_label(g,compact_stock_label(item.label),{12,h-86.0f,232,58.0f},foreground);
    } else if(status) {
        // Caption is copied from Sims, including current locale, clock and funds.
        text(g,item.caption,{13,3,230,h-6},std::min(33.0f,h*.52f),foreground,true);
    } else if(item.id==0x06F5B840) {
        const Color mood(item.fill_color);
        // Stock supplies the mood fill/tint. The replaceable presentation uses
        // the Sims plumbob language instead of a generic status-app smiley.
        plumbob(g,53.0f,h*.25f,29.0f,mood,Color(225,255,255,255));
        round_rect(g,{93,h*.25f-13,137,26},13,Color(item.background_color),Color(190,95,157,190));
        if(item.fill>0.01f)round_rect(g,{93,h*.25f-13,std::max(6.0f,137*item.fill),26},std::min(13.0f,68.5f*item.fill),mood,mood);
        // UpdateMoodTooltip writes Sims' current localized mood wording onto
        // this exact Stock Window. It is the running game's language/state,
        // not a TS3VR translation table.
        text(g,item.label,{10,h*.52f,236,h*.40f},19.0f,ink,true);
    } else if((item.id>=0x8FEFFA02 && item.id<=0x8FEFFA04) || item.id==0x8FEFFA07 ||
              (item.id>=0x8FEFFA0C && item.id<=0x8FEFFA10)) {
        const bool floor=item.id==0x8FEFFA0F || item.id==0x8FEFFA10;
        const float size=floor?std::min(132.0f,h-16):128.0f;
        draw_stock_style_global_icon(g,item.id,(256-size)/2,floor?(h-size)/2:23,size,item.enabled);
        if(!floor)text(g,compact_stock_label(item.label),{15,h-57.0f,226,42.0f},19.0f,foreground,true);
    }
}
bool initialize_painter() {
    if(gdiplus_token)return true;
    GdiplusStartupInput input;
    return GdiplusStartup(&gdiplus_token,&input,nullptr)==Ok;
}
bool valid_items(const std::vector<HandUiPresentationItem>& items) {
    if(items.size()>2*ordinary_slots+9)return false;
    size_t pages=0,navigation=0,ordinary=0;
    for(const auto& item:items) {
        if(!std::isfinite(item.aspect) || item.aspect<.5f || item.aspect>6.4f ||
           !std::isfinite(item.fill) || item.fill<0 || item.fill>1 ||
           !std::isfinite(item.mood_marker) || item.mood_marker<0 || item.mood_marker>1 ||
           item.page_row_count>item.page_rows.size() ||
           item.page_rows.size()!=item.page_row_fills.size() ||
           item.page_rows.size()!=item.page_row_fill_colors.size() ||
           !std::isfinite(item.view_scroll_y) || item.view_scroll_y<0 ||
           item.page_tab_count>item.page_tabs.size())return false;
        if(item.id==sim_page_shell_id){++pages;if(!item.browser_sim_hud && item.aspect<1.0f)return false;}
        else if(navigation_item(item.id))++navigation;
        else ++ordinary;
        if(item.image && (!item.image->width || !item.image->height ||
            item.image->width>4096 || item.image->height>4096 ||
            item.image->argb.size()!=size_t(item.image->width)*item.image->height))return false;
        for(float value:item.page_row_fills)
            if(!std::isfinite(value) || value < -1.0f || value > 1.0f)return false;
        if(item.page_images.size()>item.page_row_count)return false;
        for(const auto& image:item.page_images)if(image && (!image->width || !image->height ||
            image->width>4096 || image->height>4096 || image->argb.size()!=size_t(image->width)*image->height))return false;
    }
    if(pages>1 || navigation>8)return false;
    return ordinary<=(pages?slots_before_page:ordinary_slots) ||
           atlas_regions(items).size()==items.size();
}
void paint_region(Graphics& g,const HandUiPresentationItem& item,const RectF& region) {
    const auto state=g.Save();
    g.TranslateTransform(region.X,region.Y);
    g.SetClip(RectF(0,0,region.Width,region.Height));
    if(wide_readout(item.id) && region.Width>tile) {
        const float scale=region.Width/tile;
        g.ScaleTransform(scale,scale);
        paint(g,item,region.Height/scale);
    } else paint(g,item,region.Height);
    g.Restore(state);
}

void paint_atlas(Bitmap& bitmap,const std::vector<HandUiPresentationItem>& items) {
    Graphics g(&bitmap);g.Clear(Color(0,0,0,0));
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const auto regions=atlas_regions(items);
    for(size_t i=0;i<items.size();++i) {
        const auto& r=regions[i];if(r.Width==0)continue;
        paint_region(g,items[i],r);
    }
}
// This cache owns only copied presentation pixels and immutable value snapshots.
// Stock commands, resources and window pointers never enter it. Each original
// item equality and exact layout boundary is retained; allocation/layout/reset
// changes use the unmodified complete painter.
Bitmap* paint_incremental(const std::vector<HandUiPresentationItem>& items,bool& partial) {
    partial=false;
    if(!paint_cache.bitmap)paint_cache.bitmap=std::make_unique<Bitmap>(width,height,PixelFormat32bppPARGB);
    auto& bitmap=*paint_cache.bitmap;
    if(bitmap.GetLastStatus()!=Ok){paint_cache={};return nullptr;}
    const auto regions=atlas_regions(items);paint_cache.last_dirty=paint_cache.last_visible=0;
    for(const auto& r:regions)paint_cache.last_visible+=r.Width>0;
    bool same=paint_cache.valid&&paint_cache.items.size()==items.size()&&paint_cache.regions.size()==regions.size();
    for(size_t i=0;same&&i<regions.size();++i){const auto& a=regions[i];const auto& b=paint_cache.regions[i];
        same=a.X==b.X&&a.Y==b.Y&&a.Width==b.Width&&a.Height==b.Height;}
    if(!same){paint_atlas(bitmap,items);paint_cache.last_dirty=paint_cache.last_visible;}
    else {
        Graphics g(&bitmap);g.SetSmoothingMode(SmoothingModeAntiAlias);g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        for(size_t i=0;i<items.size();++i)if(!(items[i]==paint_cache.items[i])&&regions[i].Width>0){
            ++paint_cache.last_dirty;const auto& r=regions[i];
            // Layout changes repaint the entire atlas. For an unchanged layout,
            // clear only this region, including its partially painted last row.
            auto state=g.Save();g.SetSmoothingMode(SmoothingModeNone);g.SetCompositingMode(CompositingModeSourceCopy);
            const RectF clear(r.X,r.Y,r.Width,std::ceil(r.Height));
            g.SetClip(clear);SolidBrush empty(Color(0,0,0,0));g.FillRectangle(&empty,clear);g.Restore(state);
            paint_region(g,items[i],r);partial=true;
        }
    }
    paint_cache.items=items;paint_cache.regions=regions;paint_cache.valid=true;return &bitmap;
}
bool identical_atlas_pixels(Bitmap& a,Bitmap& b) {
    Rect rect(0,0,width,height);BitmapData first{},second{};
    if(a.LockBits(&rect,ImageLockModeRead,PixelFormat32bppPARGB,&first)!=Ok)return false;
    if(b.LockBits(&rect,ImageLockModeRead,PixelFormat32bppPARGB,&second)!=Ok){a.UnlockBits(&first);return false;}
    bool same=true;for(UINT y=0;same&&y<height;++y)same=!memcmp(static_cast<BYTE*>(first.Scan0)+y*first.Stride,static_cast<BYTE*>(second.Scan0)+y*second.Stride,width*4);
    b.UnlockBits(&second);a.UnlockBits(&first);return same;
}
}
void hand_ui_presentation_release(){
    if(intro_texture)intro_texture->Release();
    intro_texture=nullptr;last_card={};card_height=0;
    paint_cache={};if(texture)texture->Release();texture=nullptr;retained.clear();tile_regions.clear();}
std::wstring hand_ui_visible_stock_label(const std::wstring& value){return compact_stock_label(value);}
std::vector<HandUiPageRegion> hand_ui_presentation_row_regions(const HandUiPresentationItem& item){
    if(!gdiplus_token)return {};Bitmap bitmap(1,1,PixelFormat32bppARGB);Graphics g(&bitmap);
    return sim_palm_row_regions(g,item,1024/item.aspect);
}
float hand_ui_presentation_max_scroll(const HandUiPresentationItem& item) {
    if(!initialize_painter() || !valid_items({item}))return 0;
    static HandUiPresentationItem measured;
    static bool valid=false;static float extent=0;
    auto content=item;content.view_scroll_y=0;
    if(valid && content==measured)return extent;
    Bitmap bitmap(1,1,PixelFormat32bppPARGB);Graphics g(&bitmap);
    extent=sim_palm_max_scroll(g,item,1024/item.aspect);
    measured=std::move(content);valid=true;return extent;
}
IDirect3DTexture9* hand_ui_presentation_texture(){return texture;}
void hand_ui_presentation_uv(size_t i,float& u0,float& v0,float& u1,float& v1){
    if(i>=tile_regions.size()){u0=v0=u1=v1=0;return;}
    const auto& r=tile_regions[i];u0=r.X/width;v0=r.Y/height;
    u1=r.GetRight()/width;v1=r.GetBottom()/height;
}
bool hand_ui_entry_art_ready(){
    return initialize_painter()&&stock_control_skin().entry_controls;
}
bool hand_ui_entry_choice_art_ready(){
    return initialize_painter()&&stock_control_skin().entry_choice_controls;
}
bool hand_ui_wish_offer_art_ready(){
    return initialize_painter()&&stock_control_skin().wish_offer_controls;
}
IDirect3DTexture9* intro_card_texture(IDirect3DDevice9* device,const IntroCard& c,float& h){
    if(!device||c.body.empty()||!initialize_painter())return nullptr;
    if(intro_texture && c.body==last_card.body && c.title==last_card.title && c.next==last_card.next && c.next_state==last_card.next_state &&
       c.gesture==last_card.gesture && c.exercise==last_card.exercise && c.phase==last_card.phase &&
       c.profile==last_card.profile && c.left_profile==last_card.left_profile){
        h=card_height;return intro_texture;
    }
    constexpr int w=512,limit=768;
    Bitmap image(w,limit,PixelFormat32bppPARGB);
    if(image.GetLastStatus()!=Ok)return nullptr;
    {
        Graphics g(&image);
        g.Clear(Color(0,0,0,0));g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        auto& skin=stock_control_skin();
        FontFamily fallback(L"Segoe UI");
        const auto* family=skin.font?skin.font.get():&fallback;
        const INT style=family->IsStyleAvailable(FontStyleBold)?FontStyleBold:FontStyleRegular;
        StringFormat format;format.SetAlignment(StringAlignmentCenter);
        // The game's tutorial has its own nine-slice and a 208-unit text
        // column. Offset the centre slightly to exclude the right shadow.
        constexpr float column=394.f,left=54.f,padding=50.f;
        const auto measure=[&](const std::wstring& str,float px){
            if(str.empty())return 0.f;
            Font f(family,px,style,UnitPixel);
            RectF box;
            g.MeasureString(str.c_str(),INT(str.size()),&f,RectF(0,0,column,4096),&format,&box);
            return std::ceil(box.Height)+4;
        };
        const float top=measure(c.title,31);
        const auto layout=layout_lesson(c,padding+top,limit,measure);
        h=c.gesture==20 ? std::max<float>(475.f,layout.height) : layout.height;
        const float inset=(h-layout.height)*.5f;
        if(h>limit || layout.rows[0].height<=4)return nullptr;
        if(skin.entry_controls){
            // Preserve the stock corners and alpha shadow as the localized copy wraps.
            g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
            g.SetPixelOffsetMode(PixelOffsetModeHalf);
            constexpr float sx[]={0,35,70,105},sy[]={0,35,70,106};
            constexpr float dx[]={0,66,w-66,w};
            const float edge=std::min(66.f,h*.5f);
            const float dy[]={0,edge,h-edge,h};
            for(int i=0;i<3;++i)for(int j=0;j<3;++j)
                g.DrawImage(skin.atlas.get(),RectF(dx[i],dy[j],dx[i+1]-dx[i],dy[j+1]-dy[j]),
                    sx[i],stock_intro_top+sy[j],sx[i+1]-sx[i],sy[j+1]-sy[j],UnitPixel);
            if(c.next){
                const float radius=lesson_next_size*.5f;
                g.DrawImage(skin.atlas.get(),RectF(lesson_next_x-radius,h-lesson_next_bottom-radius,
                    lesson_next_size,lesson_next_size),112.f*(1+std::min(c.next_state,3u)),
                    float(stock_intro_top),104.f,104.f,UnitPixel);
            }
        }else live_plate(g,{3,3,w-6,h-6},32,live_ink(248,253,255),live_ink(199,225,249),live_ink(110,151,204));
        if(top>0)live_label(g,c.title,{left,padding+inset,column,top},31,live_ink(33,86,158));
        SolidBrush ink(live_ink(42,76,173));
        Font body(family,layout.px,style,UnitPixel);
        float y=padding+inset+top;
        for(unsigned i=0;i<layout.count;++i){
            const auto& part=layout.rows[i];
            g.DrawString(part.text.c_str(),INT(part.text.size()),&body,RectF(left,y,column,part.height),&format,&ink);
            y+=part.height;
            if(layout.diagram){
                const float center=i+1<layout.count?y+lesson_between*.5f:h-lesson_diagram_y_offset(c);
                draw_lesson_diagram(g,c,center,part.cue);
                y+=lesson_between;
            }
        }
    }
    if(!intro_texture&&FAILED(device->CreateTexture(w,limit,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&intro_texture,nullptr)))return nullptr;
    BitmapData pixels{};Rect r(0,0,w,limit);
    if(image.LockBits(&r,ImageLockModeRead,PixelFormat32bppPARGB,&pixels)!=Ok)return nullptr;
    D3DLOCKED_RECT dst{};
    HRESULT hr=intro_texture->LockRect(0,&dst,nullptr,D3DLOCK_DISCARD);
    if(SUCCEEDED(hr)){
        for(int i=0;i<limit;++i)memcpy(static_cast<BYTE*>(dst.pBits)+i*dst.Pitch,
            static_cast<BYTE*>(pixels.Scan0)+i*pixels.Stride,w*4);
        hr=intro_texture->UnlockRect(0);
    }
    image.UnlockBits(&pixels);
    if(FAILED(hr)){last_card={};return nullptr;}
    last_card=c;card_height=h;return intro_texture;
}
bool hand_ui_presentation_update(IDirect3DDevice9* device,const std::vector<HandUiPresentationItem>& items){
    if(!device||!valid_items(items))return false;
    const bool incremental=dirty_paint_enabled();
    if(!incremental&&paint_cache.bitmap)paint_cache={};
    if(texture&&items==retained)return true;
    if(!initialize_painter())return false;
    std::unique_ptr<Bitmap> ordinary;Bitmap* selected=nullptr;bool partial=false;
    {PhaseCost cost(PhaseCostId::HandPaint);
        if(incremental){try {selected=paint_incremental(items,partial);}catch(...){paint_cache={};}}
        if(!selected){ordinary=std::make_unique<Bitmap>(width,height,PixelFormat32bppPARGB);paint_atlas(*ordinary,items);selected=ordinary.get();}
        static const bool verify=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
        static unsigned compared=0,mismatches=0;
        if(verify&&partial&&compared<64){
            auto reference=std::make_unique<Bitmap>(width,height,PixelFormat32bppPARGB);paint_atlas(*reference,items);
            const bool same=identical_atlas_pixels(*selected,*reference);++compared;mismatches+=!same;
            if(!same){dirty_paint_rejected=true;selected=reference.get();ordinary=std::move(reference);paint_cache={};}
            if(compared==1||compared==32||compared==64||!same)Log::instance().write("hand-atlas-dirty-verify","partial_comparisons="+std::to_string(compared)+" mismatches="+std::to_string(mismatches)+" changed_tiles="+std::to_string(paint_cache.last_dirty)+" visible_tiles="+std::to_string(paint_cache.last_visible));
        }
    }
    Bitmap& bitmap=*selected;
    tile_regions=atlas_regions(items);
    if(!texture && FAILED(device->CreateTexture(width,height,1,D3DUSAGE_DYNAMIC,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&texture,nullptr))){paint_cache.valid=false;return false;}
    BitmapData bits{};Rect rect(0,0,width,height);
    if(bitmap.LockBits(&rect,ImageLockModeRead,PixelFormat32bppPARGB,&bits)!=Ok){paint_cache.valid=false;return false;}
    D3DLOCKED_RECT locked{};HRESULT hr=texture->LockRect(0,&locked,nullptr,D3DLOCK_DISCARD);
    if(SUCCEEDED(hr)){PhaseCost cost(PhaseCostId::HandUpload);for(UINT y=0;y<height;++y)memcpy(static_cast<BYTE*>(locked.pBits)+y*locked.Pitch,static_cast<BYTE*>(bits.Scan0)+y*bits.Stride,width*4);texture->UnlockRect(0);}
    bitmap.UnlockBits(&bits);if(FAILED(hr)){paint_cache.valid=false;return false;}
    static unsigned saved=0;
    static const bool capture_atlas=[](){wchar_t value[8]{};return DWORD(0)>0 && value[0]==L'1';}();
    if(capture_atlas && saved<20) {
        PhaseCost cost(PhaseCostId::HandPng);
        // Bounded exact presentation-source evidence, never a Desktop crop.
        UINT bytes=0,count=0;GetImageEncodersSize(&count,&bytes);
        std::vector<BYTE> encoders(bytes);
        if(bytes && GetImageEncoders(count,bytes,reinterpret_cast<ImageCodecInfo*>(encoders.data()))==Ok) {
            const auto* list=reinterpret_cast<const ImageCodecInfo*>(encoders.data());
            for(UINT i=0;i<count;++i)if(wcscmp(list[i].MimeType,L"image/png")==0){
                const auto dir=Log::instance().path().parent_path()/L"hand-ui-designed-source";
                std::error_code error;ts3vr::ensure_directory(dir,error);
                const auto path=dir/(L"atlas-"+std::to_wstring(saved++)+L".png");
                bitmap.Save(path.c_str(),&list[i].Clsid,nullptr);break;
            }
        }
    }
    retained=items;return true;
}
bool hand_ui_presentation_pixels(const std::vector<HandUiPresentationItem>& items,std::vector<uint32_t>& pixels,uint32_t& w,uint32_t& h) {
    if(!valid_items(items)||!initialize_painter())return false;
    Bitmap bitmap(width,height,PixelFormat32bppPARGB);
    if(bitmap.GetLastStatus()!=Ok)return false;
    paint_atlas(bitmap,items);
    BitmapData bits{};Rect rect(0,0,width,height);
    if(bitmap.LockBits(&rect,ImageLockModeRead,PixelFormat32bppPARGB,&bits)!=Ok){paint_cache.valid=false;return false;}
    pixels.resize(width*height);
    for(UINT y=0;y<height;++y)memcpy(pixels.data()+y*width,static_cast<BYTE*>(bits.Scan0)+y*bits.Stride,width*4);
    bitmap.UnlockBits(&bits);w=width;h=height;return true;
}
bool hand_ui_presentation_incremental_pixels(const std::vector<HandUiPresentationItem>& items,std::vector<uint32_t>& pixels,uint32_t& w,uint32_t& h) {
    if(!valid_items(items)||!initialize_painter())return false;
    bool partial=false;auto* bitmap=paint_incremental(items,partial);if(!bitmap)return false;
    BitmapData bits{};Rect rect(0,0,width,height);
    if(bitmap->LockBits(&rect,ImageLockModeRead,PixelFormat32bppPARGB,&bits)!=Ok){paint_cache.valid=false;return false;}
    pixels.resize(width*height);
    for(UINT y=0;y<height;++y)memcpy(pixels.data()+y*width,static_cast<BYTE*>(bits.Scan0)+y*bits.Stride,width*4);
    bitmap->UnlockBits(&bits);w=width;h=height;return true;
}

}
