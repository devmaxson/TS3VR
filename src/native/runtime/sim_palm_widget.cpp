#include "sim_palm_widget.h"
#include <windows.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>

namespace ts3vr {
bool stock_sim_page_layout() {
    static const bool stock=[] {
        wchar_t value[2]{};
        return DWORD(0)==1 && value[0]==L'1';
    }();
    return stock;
}
namespace {
using namespace Gdiplus;
const Color blue(255,43,116,155), green(255,47,210,47);
void rounded(GraphicsPath& p,RectF r,float radius) {
    const float d=radius*2;
    p.AddArc(r.X,r.Y,d,d,180,90);
    p.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    p.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);
    p.AddArc(r.X,r.GetBottom()-d,d,d,90,90);p.CloseFigure();
}
void card(Graphics& g,RectF r,float radius,Color top,Color bottom,Color edge) {
    GraphicsPath p;rounded(p,r,radius);
    LinearGradientBrush fill(r,top,bottom,LinearGradientModeVertical);
    Pen outline(edge,2.0f);g.FillPath(&fill,&p);g.DrawPath(&outline,&p);
}
void label(Graphics& g,const std::wstring& value,RectF r,float size,bool bold,Color ink) {
    if(value.empty())return;
    FontFamily family(L"Segoe UI");Font font(&family,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    StringFormat format;format.SetAlignment(StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentCenter);format.SetTrimming(StringTrimmingEllipsisCharacter);
    SolidBrush fill(ink);g.DrawString(value.c_str(),static_cast<INT>(value.size()),&font,r,&format,&fill);
}
float paragraph_height(Graphics& g,const std::wstring& value,float width,float size,bool bold) {
    FontFamily family(L"Segoe UI");Font font(&family,size,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    StringFormat format;RectF bounds;
    // Use a layout rectangle. SizeF implicitly converts to PointF in GDI+,
    // selecting the unbounded single-line overload and undercounting wrapping.
    g.MeasureString(value.c_str(),static_cast<INT>(value.size()),&font,RectF(0,0,width,10000),&format,&bounds);
    return bounds.Height;
}
float grid_font_size(Graphics& g,const std::wstring& text,float width,bool bold) {
    const float nominal=bold?41.f:(text.size()>80?32.f:37.f);
    if(text.empty() || text.size()>40 || text.find_first_of(L" \t\r\n")!=std::wstring::npos ||
       std::any_of(text.begin(),text.end(),[](wchar_t ch){return ch>=0x2e80;}))return nominal;
    FontFamily family(L"Segoe UI");
    Font font(&family,nominal,bold?FontStyleBold:FontStyleRegular,UnitPixel);
    StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);
    RectF measured;
    g.MeasureString(text.c_str(),static_cast<INT>(text.size()),&font,PointF(0,0),&format,&measured);
    return measured.Width>width?std::max(18.f,nominal*width/measured.Width):nominal;
}
constexpr float browser_content_top = 170.f;
// All six Needs rows end at 577 on the shared 602-unit atlas surface.
constexpr float browser_bottom_inset = 24.f;
constexpr float legacy_bottom_inset = 26.f;
float page_bottom_inset(const HandUiPresentationItem& item) {
    return item.browser_detail ? browser_bottom_inset : legacy_bottom_inset;
}

float page_viewport_height(const HandUiPresentationItem& item, float height) {
    return item.browser_detail ? std::min(height,sim_browser_detail_height) : height;
}

std::vector<RectF> grid_layout(Graphics& g,const HandUiPresentationItem& item) {
    std::vector<RectF> cells;
    if(item.native_detail_content)return cells;
    if(item.page_id==0x1BA48C08 && item.page_row_count<=item.motive_slots.size()) {
        for(unsigned i=0;i<item.page_row_count;++i) {
            const unsigned slot=item.motive_slots[i];
            cells.emplace_back(46.f+468.f*float(slot/3),browser_content_top+float(slot%3)*137.f,464.f,133.f);
        }
        return cells;
    }
    const bool paired=item.page_id==0x1BA48C05 || item.page_id==0x1BA48C06 ||
                      item.page_id==0x1BA48C08;
    const uint32_t columns=paired?2u:1u;
    constexpr float left=48.f,gap=14.f,span=884.f;
    const float width=(span-(columns-1)*gap)/columns;
    float y=browser_content_top+5.f;
    for(uint32_t first=0;first<item.page_row_count;first+=columns) {
        const auto count=std::min(columns,item.page_row_count-first);
        float height=102.f;
        for(uint32_t col=0;col<count;++col) {
            const auto row=first+col;
            const bool image=row<item.page_images.size() && item.page_images[row];
            const bool meter=item.page_row_fills[row]>=0;
            const auto& text=item.page_rows[row];
            const bool name=item.page_id==0x1BA48C01 && row==0;
            const float available=width-(image?142.f:48.f);
            const float size=grid_font_size(g,text,available,name);
            const float copy=text.empty()?0.f:paragraph_height(g,text,available,size,name);
            height=std::max(height,copy+(meter?47.f:32.f));
            if(image)height=std::max(height,126.f);
        }
        for(uint32_t col=0;col<count;++col)
            cells.emplace_back(left+col*(width+gap),y,width,height);
        y+=height+gap;
    }
    return cells;
}
std::vector<RectF> page_layout(Graphics& g,const HandUiPresentationItem& item) {
    if(item.browser_detail)return grid_layout(g,item);
    std::vector<RectF> rows;float y=270;
    const bool needs=item.page_id==0x1BA48C08;
    for(uint32_t i=0;i<item.page_row_count;++i) {
        const bool name=item.page_id==0x1BA48C01 && i==0;
        const float size=name?41.0f:(item.page_rows[i].size()>80?32.0f:37.0f);
        const float w=needs?440.0f:884.0f;
        const bool image=i<item.page_images.size() && item.page_images[i];
        const float text_width=w-(image?168.0f:(name?132.0f:48.0f));
        const bool meter=item.page_row_fills[i]>=0;
        float h=std::max(82.0f,paragraph_height(g,item.page_rows[i],text_width,size,name)+(meter?33.0f:22.0f));
        if(image)h=std::max(h,148.0f);
        if(needs && i%2) {
            h=std::max(h,rows.back().Height);rows.back().Height=h;
            rows.emplace_back(500,rows.back().Y,w,h);y=rows.back().GetBottom()+14;
        } else {
            rows.emplace_back(48,y,w,h);
            if(!needs || i+1==item.page_row_count)y+=h+14;
        }
    }
    return rows;
}
void jewel(Graphics& g) {
    const PointF p[4]{{50,4},{75,49},{50,96},{25,49}};
    SolidBrush light(Color(255,153,239,52)), dark(Color(255,26,179,98)),
        lime(green), cyan(Color(255,61,194,202));
    const PointF a[3]{p[0],p[3],{50,49}}, b[3]{p[0],p[1],{50,49}},
        c[3]{p[3],p[2],{50,49}}, d[3]{p[1],p[2],{50,49}};
    g.FillPolygon(&light,a,3);g.FillPolygon(&lime,b,3);
    g.FillPolygon(&cyan,c,3);g.FillPolygon(&dark,d,3);
    Pen rim(Color(230,54,164,185),2);g.DrawPolygon(&rim,p,4);
}
void person(Graphics& g,float x,float y,float size,Color shirt) {
    SolidBrush head(Color(255,153,206,228)), body(shirt);Pen edge(blue,3);
    g.FillEllipse(&head,x+size*.3f,y,size*.4f,size*.4f);
    g.DrawEllipse(&edge,x+size*.3f,y,size*.4f,size*.4f);
    GraphicsPath p;p.AddArc(x+size*.1f,y+size*.42f,size*.8f,size*.8f,180,180);
    p.AddLine(x+size*.9f,y+size*.82f,x+size*.1f,y+size*.82f);p.CloseFigure();
    g.FillPath(&body,&p);g.DrawPath(&edge,&p);
}
void icon(Graphics& g,uint32_t id,float x,float y,float size,bool enabled=true) {
    const auto state=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(size/100.0f,size/100.0f);
    Pen edge(enabled?blue:Color(255,119,151,168),4);edge.SetLineJoin(LineJoinRound);
    edge.SetStartCap(LineCapRound);edge.SetEndCap(LineCapRound);
    const Color pale(255,162,209,231), gold(255,236,181,50);
    SolidBrush light(pale), dark(blue), gold_fill(gold), white(Color(255,242,250,253));
    switch(id) {
    case 0x1BA48C01: jewel(g);break;
    case 0x1BA48C05: // Stock relationship group: two Sims, not a generic link.
        person(g,5,15,60,Color(255,115,181,215));person(g,39,28,58,Color(255,70,153,195));break;
    case 0x1BA48C02: // Career briefcase with clasp and dimensional lid.
        card(g,{14,32,72,51},8,Color(255,173,213,232),Color(255,91,163,200),blue);
        g.DrawArc(&edge,35.0f,17.0f,30.0f,30.0f,180.0f,180.0f);
        g.DrawLine(&edge,15.0f,49.0f,85.0f,49.0f);
        g.FillRectangle(&gold_fill,43.0f,44.0f,14.0f,16.0f);break;
    case 0x1BA48C03: { // Crossed tools, following the observed Stock skill glyph.
        Pen handle(blue,12);handle.SetStartCap(LineCapRound);handle.SetEndCap(LineCapRound);
        g.DrawLine(&handle,27.0f,78.0f,68.0f,31.0f);
        const PointF head[6]{{57,19},{68,9},{89,29},{86,40},{75,43},{65,31}};
        g.FillPolygon(&light,head,6);g.DrawPolygon(&edge,head,6);
        Pen wrench(Color(255,85,155,191),12);wrench.SetEndCap(LineCapRound);
        g.DrawLine(&wrench,38.0f,36.0f,78.0f,80.0f);
        const PointF jaw[8]{{20,9},{19,25},{33,31},{40,22},{29,10},{45,15},{50,33},{36,44}};
        g.FillPolygon(&light,jaw,8);g.DrawPolygon(&edge,jaw,8);break;}
    case 0x1BA48C06: // Inventory backpack with flap and front pocket.
        card(g,{23,24,54,64},12,pale,Color(255,84,157,192),blue);
        g.DrawArc(&edge,37.0f,10.0f,26.0f,25.0f,180.0f,180.0f);
        card(g,{30,54,40,23},6,Color(255,225,242,249),pale,blue);
        g.FillRectangle(&gold_fill,45.0f,42.0f,10.0f,12.0f);break;
    case 0x1BA48C07: { // Opportunities: dimensional Sims-style star.
        PointF p[10];for(int i=0;i<10;++i){const float a=-1.570796f+i*3.141593f/5;
            const float r=i%2?20.0f:43.0f;p[i]={50+std::cos(a)*r,50+std::sin(a)*r};}
        LinearGradientBrush fill(RectF(0,0,100,100),Color(255,255,224,114),gold,LinearGradientModeVertical);
        g.FillPolygon(&fill,p,10);g.DrawPolygon(&edge,p,10);
        Pen glint(Color(220,255,251,217),3);g.DrawLine(&glint,49.0f,22.0f,39.0f,44.0f);break;}
    case 0x1BA48C04: // Lifetime rewards: Sims treasure chest, not another bag.
        card(g,{13,36,74,49},8,Color(255,246,213,115),Color(255,194,141,52),blue);
        g.DrawArc(&edge,13.0f,19.0f,74.0f,40.0f,180.0f,180.0f);
        g.DrawLine(&edge,14.0f,48.0f,86.0f,48.0f);
        g.DrawLine(&edge,29.0f,37.0f,29.0f,84.0f);g.DrawLine(&edge,71.0f,37.0f,71.0f,84.0f);
        g.FillRectangle(&white,43.0f,44.0f,14.0f,19.0f);break;
    case 0x1BA48C08: { // Stock Needs head profile, with a small status accent.
        GraphicsPath head;head.AddBezier(58.0f,12.0f,24.0f,5.0f,14.0f,36.0f,26.0f,58.0f);
        head.AddLine(26.0f,58.0f,37.0f,69.0f);head.AddLine(37.0f,69.0f,31.0f,87.0f);
        head.AddLine(31.0f,87.0f,72.0f,87.0f);head.AddLine(72.0f,87.0f,65.0f,64.0f);
        head.AddLine(65.0f,64.0f,77.0f,62.0f);head.AddLine(77.0f,62.0f,77.0f,51.0f);
        head.AddLine(77.0f,51.0f,86.0f,46.0f);head.AddBezier(86.0f,46.0f,77.0f,37.0f,80.0f,17.0f,58.0f,12.0f);
        head.CloseFigure();g.FillPath(&light,&head);g.DrawPath(&edge,&head);
        SolidBrush accent(green);g.FillEllipse(&accent,65.0f,74.0f,19.0f,19.0f);break;}
    }
    g.Restore(state);
}
void connected_outline(GraphicsPath& p,float h,float active_x) {
    // Single contour: the active folder tongue is part of the body. There is
    // no bottom tab border, gap, overdraw seam or separately posed page quad.
    constexpr float top=124, left=12, right=1012, radius=42;
    if(active_x<0){rounded(p,{left,top,right-left,h-top-12},radius);return;}
    const float end=active_x+110;
    p.AddLine(left+radius,top,active_x-10,top);
    p.AddBezier(active_x-10,top,active_x,top,active_x,114.0f,active_x,104.0f);
    p.AddLine(active_x,104.0f,active_x,34.0f);
    p.AddBezier(active_x,34.0f,active_x,12.0f,active_x+22,12.0f,active_x+26,12.0f);
    p.AddLine(active_x+26,12.0f,end-26,12.0f);
    p.AddBezier(end-26,12.0f,end,12.0f,end,26.0f,end,34.0f);
    p.AddLine(end,34.0f,end,104.0f);p.AddBezier(end,104.0f,end,124.0f,end+10,124.0f,end+14,124.0f);
    p.AddLine(end+14,top,right-radius,top);
    p.AddArc(right-radius*2,top,radius*2,radius*2,270,90);
    p.AddArc(right-radius*2,h-12-radius*2,radius*2,radius*2,0,90);
    p.AddArc(left,h-12-radius*2,radius*2,radius*2,90,90);
    p.AddArc(left,top,radius*2,radius*2,180,90);p.CloseFigure();
}
}

void draw_sim_page_icon(Gdiplus::Graphics& g,uint32_t id,float x,float y,float size) {
    icon(g,id,x,y,size);
}
void draw_stock_style_global_icon(Gdiplus::Graphics& g,uint32_t id,float x,float y,float size,bool enabled) {
    using namespace Gdiplus;
    const auto saved=g.Save();g.TranslateTransform(x,y);g.ScaleTransform(size/100,size/100);
    const Color outline=enabled?Color(255,32,98,143):Color(255,117,144,158);
    Pen rim(outline,3);rim.SetLineJoin(LineJoinRound);rim.SetStartCap(LineCapRound);rim.SetEndCap(LineCapRound);
    LinearGradientBrush enamel(RectF(0,0,100,100),Color(255,229,248,255),Color(255,77,159,203),LinearGradientModeVertical);
    SolidBrush dark(outline),light(Color(255,204,233,246)),white(Color(255,248,254,255));
    if(id==0x8FEFFA04) { // Stock Live: two standing Sims, not an app/play icon.
        for(unsigned i=0;i<2;++i) {
            const auto p=g.Save();g.TranslateTransform(i?55.0f:20.0f,i?4.0f:24.0f);
            const float s=i?1.0f:.8f;g.ScaleTransform(s,s);
            g.FillEllipse(&enamel,5.0f,0.0f,17.0f,19.0f);g.DrawEllipse(&rim,5.0f,0.0f,17.0f,19.0f);
            const PointF body[12]{{2,23},{24,23},{30,47},{24,49},{21,36},{21,57},{25,84},{16,84},{12,60},{8,84},{0,84},{4,53}};
            g.FillPolygon(&enamel,body,12);g.DrawPolygon(&rim,body,12);g.Restore(p);
        }
    } else if(id==0x8FEFFA02) { // The Stock crossed hammer/saw metaphor.
        const PointF saw[5]{{16,12},{25,6},{80,67},{65,82},{8,28}};
        g.FillPolygon(&enamel,saw,5);g.DrawPolygon(&rim,saw,5);
        for(int i=0;i<5;++i)g.DrawLine(&rim,13.0f+i*10,32.0f+i*10,18.0f+i*10,29.0f+i*10);
        Pen handle(Color(255,176,121,55),11);handle.SetEndCap(LineCapRound);
        g.DrawLine(&handle,22.0f,85.0f,69.0f,29.0f);
        const PointF hammer[7]{{50,14},{64,4},{91,24},{87,38},{79,37},{69,27},{60,33}};
        g.FillPolygon(&enamel,hammer,7);g.DrawPolygon(&rim,hammer,7);
        Pen glint(Color(255,250,252,236),2);g.DrawLine(&glint,25.0f,78.0f,61.0f,37.0f);
    } else if(id==0x8FEFFA03) { // Stock Buy armchair, upholstered volume + feet.
        card(g,{20,13,61,57},14,Color(255,229,248,255),Color(255,79,160,204),outline);
        card(g,{24,48,53,32},9,Color(255,204,236,249),Color(255,89,161,196),outline);
        card(g,{9,39,20,43},8,Color(255,239,251,255),Color(255,106,175,205),outline);
        card(g,{73,39,20,43},8,Color(255,221,244,254),Color(255,70,139,180),outline);
        g.FillRectangle(&dark,18.0f,83.0f,9.0f,10.0f);g.FillRectangle(&dark,77.0f,83.0f,9.0f,10.0f);
    } else { // Stock house/floor/cutaway: dimensional room, roof and level cue.
        const bool floor=id==0x8FEFFA0F || id==0x8FEFFA10;
        const PointF slab[4]{{9,66},{47,43},{87,64},{49,88}};
        g.FillPolygon(&light,slab,4);g.DrawPolygon(&rim,slab,4);
        const PointF wall[4]{{9,35},{47,13},{47,43},{9,66}};
        const PointF side[4]{{47,13},{87,35},{87,64},{47,43}};
        g.FillPolygon(&enamel,wall,4);g.DrawPolygon(&rim,wall,4);
        if(id!=0x8FEFFA0E){g.FillPolygon(&enamel,side,4);g.DrawPolygon(&rim,side,4);}
        // Perspective-aligned recessed Stock-style window. The previous flat
        // white rectangle crossed the wall/slab edge and read as a clipped box.
        const PointF window_frame[4]{{20,38},{34,30},{34,46},{20,55}};
        const PointF window_glass[4]{{23,39},{31,35},{31,44},{23,49}};
        g.FillPolygon(&dark,window_frame,4);g.DrawPolygon(&rim,window_frame,4);
        SolidBrush glass(Color(255,119,201,232));g.FillPolygon(&glass,window_glass,4);
        Pen mullion(Color(255,225,247,253),1.8f);
        g.DrawLine(&mullion,27.0f,37.0f,27.0f,47.0f);
        if(id==0x8FEFFA07 || floor) {
            const PointF roof[4]{{5,34},{45,4},{91,33},{48,24}};
            g.FillPolygon(&dark,roof,4);g.DrawPolygon(&rim,roof,4);
            Pen shine(Color(255,151,213,238),2);g.DrawLine(&shine,12.0f,32.0f,44.0f,9.0f);
        }
        if(floor) {
            const bool up=id==0x8FEFFA0F;
            const auto p=g.Save();g.TranslateTransform(72,up?48.0f:90.0f);if(!up)g.ScaleTransform(1,-1);
            const PointF arrow[7]{{0,0},{-13,16},{-5,16},{-5,34},{5,34},{5,16},{13,16}};
            SolidBrush green_fill(green);g.FillPolygon(&green_fill,arrow,7);g.DrawPolygon(&rim,arrow,7);g.Restore(p);
        }
    }
    if(!enabled){SolidBrush fade(Color(100,224,233,237));g.FillRectangle(&fade,0.0f,0.0f,100.0f,100.0f);}
    g.Restore(saved);
}

std::vector<HandUiPageRegion> sim_palm_row_regions(Graphics& g,const HandUiPresentationItem& item,float height){
    height=page_viewport_height(item,height);
    std::vector<HandUiPageRegion> result;const auto rows=page_layout(g,item);
    const float scroll=std::clamp(item.view_scroll_y,0.f,sim_palm_max_scroll(g,item,height));
    for(uint32_t i=0;i<rows.size();++i){const auto& r=rows[i];const float top=std::max(item.browser_detail?browser_content_top:265.f,r.Y-scroll),bottom=std::min(height-page_bottom_inset(item),r.GetBottom()-scroll);
        if(bottom>top)result.push_back({i,r.X,top,r.Width,bottom-top});}
    return result;
}
float sim_palm_max_scroll(Gdiplus::Graphics& g,const HandUiPresentationItem& item,float h) {
    const auto rows=page_layout(g,item);
    return rows.empty()?0.0f:std::max(0.0f,rows.back().GetBottom()-(page_viewport_height(item,h)-page_bottom_inset(item)));
}
void draw_sim_palm_widget(Gdiplus::Graphics& g,const HandUiPresentationItem& item,float h,
                          SimPageFramePainter frame_painter, uint32_t row_ink,
                          SimPageTilePainter tile_painter) {
    using namespace Gdiplus;
    h=page_viewport_height(item,h);
    const auto rows=page_layout(g,item);
    if(frame_painter) {
        frame_painter(g,item,h);
    } else {
        const uint32_t count=std::min<uint32_t>(item.page_tab_count,8);
        float active_x=-1;
        for(uint32_t i=0;i<count;++i) {
            const float x=68.0f+i*111.0f;
            const auto& tab=item.page_tabs[i];
            if(tab.id==item.page_id){active_x=x;continue;}
            card(g,{x,28,110,116},23,Color(255,216,234,244),Color(255,172,204,223),Color(255,108,161,189));
            icon(g,tab.id,x+23,51,64,tab.enabled);
        }
        GraphicsPath body;connected_outline(body,h,active_x);
        LinearGradientBrush fill(RectF(0,0,1024,h),Color(255,250,253,255),Color(255,225,243,251),LinearGradientModeVertical);
        Pen rim(Color(255,95,177,215),2.5f);g.FillPath(&fill,&body);g.DrawPath(&rim,&body);
        if(active_x>=0) {
            // Mood-green reference marks selection. The body remains pale and
            // physically connected, as in the user's two supplied references.
            card(g,{active_x+5,17,100,12},6,Color(255,100,231,59),green,green);
            icon(g,item.page_id,active_x+17,39,76);
        }
        icon(g,item.page_id,47,152,82);
        label(g,hand_ui_visible_stock_label(item.label),{145,151,815,88},54,true,Color(255,24,109,150));
        Pen divider(Color(255,165,212,233),2);g.DrawLine(&divider,48.0f,251.0f,976.0f,251.0f);
    }
    if(item.native_detail_content)return;
    const float top=item.browser_detail?browser_content_top:265.f;
    const auto clip=g.Save();g.SetClip(RectF(40,top,944,h-top-page_bottom_inset(item)),CombineModeIntersect);
    const float max_scroll=sim_palm_max_scroll(g,item,h);
    const float scroll=std::clamp(item.view_scroll_y,0.0f,max_scroll);
    for(uint32_t i=0;i<item.page_row_count;++i) {
        const auto& r=rows[i];const float y=r.Y-scroll;
        if(y+r.Height<top || y>h-page_bottom_inset(item))continue;
        const bool name=item.page_id==0x1BA48C01 && i==0;
        const bool meter=item.page_row_fills[i]>=0 && item.page_row_fills[i]<=1;
        const bool image=i<item.page_images.size() && item.page_images[i];
        const float inset=r.X+(image?150.0f:(name?110.0f:24.0f));
        const float font_size=name?41.0f:(item.page_rows[i].size()>80?32.0f:37.0f);
        const float row_height=r.Height;
        if(item.browser_detail) {
            const RectF tile(r.X,y,r.Width,row_height);
            if(item.page_id==0x1BA48C08)
                // Stock Drawables shade the cell at half opacity over the
                // Navigation plate. Keep the labels and meters independent.
                card(g,tile,18,Color(128,64,96,178),Color(128,63,94,174),Color(128,9,22,55));
            else if(tile_painter)tile_painter(g,tile);
            else card(g,tile,21,Color(255,32,49,133),Color(255,10,16,50),Color(255,64,92,155));
            const auto& text=item.page_rows[i];
            const bool stock_meter=meter && item.page_id==0x1BA48C08;
            const bool image_only=image && text.empty();
            const float text_x=r.X+(image?118.f:24.f);
            if(image) {
                const auto& source=*item.page_images[i];
                Bitmap bitmap(source.width,source.height,source.width*4,PixelFormat32bppARGB,
                    reinterpret_cast<BYTE*>(const_cast<uint32_t*>(source.argb.data())));
                const float scale=std::min(105.f/source.width,105.f/source.height);
                const float image_w=source.width*scale,image_h=source.height*scale;
                const float image_x=image_only?r.X+(r.Width-image_w)*.5f:r.X+12.f+(94.f-image_w)*.5f;
                g.DrawImage(&bitmap,RectF(image_x,y+(row_height-image_h)*.5f,image_w,image_h));
            }
            if(!text.empty()) {
                const float text_width=r.GetRight()-24.f-text_x;
                const float size=grid_font_size(g,text,text_width,name);
                if(stock_meter) {
                    // The stock Needs view follows vertical columns with the
                    // name centered above a compact, inset meter.
                    StringFormat centered;centered.SetAlignment(StringAlignmentCenter);
                    centered.SetLineAlignment(StringAlignmentCenter);
                    FontFamily family(L"Segoe UI");
                    Font font(&family,size,FontStyleBold,UnitPixel);
                    SolidBrush ink{Color(row_ink)};
                    g.DrawString(text.c_str(),static_cast<INT>(text.size()),&font,
                                 RectF(r.X+8.f,y+9.f,r.Width-16.f,62.f),&centered,&ink);
                } else label(g,text,{text_x,y+10.f,text_width,row_height-(meter?41.f:20.f)},size,name,Color(row_ink));
            }
            if(meter) {
                if(stock_meter) {
                    const RectF track{r.X+(r.Width-238.f)*.5f,y+78.f,238.f,28.f};
                    // Inset glass well. The outline and shade stay visible at full speed.
                    card(g,track,14,Color(255,17,35,67),Color(255,10,22,48),Color(255,8,17,43));
                    const RectF inside(track.X+4.f,track.Y+4.f,track.Width-8.f,track.Height-8.f);
                    card(g,inside,10,Color(255,97,135,174),Color(255,31,55,99),Color(255,30,51,86));
                    const float fill=inside.Width*item.page_row_fills[i];
                    if(fill>0.f){
                        GraphicsPath bezel;rounded(bezel,inside,10);
                        const auto bar=g.Save();g.SetClip(&bezel,CombineModeIntersect);
                        const Color base=item.page_row_fill_colors[i]?Color(item.page_row_fill_colors[i]):green;
                        // The Stock glass darkens the live fill colour and reflects
                        // cool light at its upper edge. Values are in the paint
                        // surface's linear colour space, measured against the HUD.
                        const auto glass=[&](float gain,int red,int green_channel,int blue) {
                            const auto channel=[&](BYTE input,int reflection) {
                                return BYTE(std::clamp(int(input*gain+.5f)+reflection,0,255));
                            };
                            return Color(255,channel(base.GetR(),red),channel(base.GetG(),green_channel),
                                         channel(base.GetB(),blue));
                        };
                        const Color tones[]{glass(.34f,14,26,47),glass(.38f,68,71,140),
                            glass(.64f,8,12,24),glass(.76f,1,1,3),glass(.49f,2,12,13)};
                        const REAL stops[]{0.f,.14f,.39f,.68f,1.f};
                        LinearGradientBrush gloss(inside,tones[0],tones[4],LinearGradientModeVertical);
                        gloss.SetInterpolationColors(tones,stops,5);
                        g.SetClip(RectF(inside.X,inside.Y,fill,inside.Height),CombineModeIntersect);
                        g.FillRectangle(&gloss,inside);
                        GraphicsPath shine;
                        shine.AddEllipse(inside.X+1.5f,inside.Y+1.f,16.f,inside.Height*.52f);
                        PathGradientBrush glint(&shine);
                        glint.SetCenterColor(Color(198,246,255,255));
                        Color outside(0,246,255,255);int one=1;
                        glint.SetSurroundColors(&outside,&one);g.FillPath(&glint,&shine);
                        g.Restore(bar);
                    }
                    if(i<item.motive_arrow_overlay.size() && item.motive_arrow_overlay[i])continue;
                    for(unsigned side=0;side<2;++side) {
                        SolidBrush indicator(side?Color(255,157,2,24):Color(255,7,142,24));
                        for(unsigned mark=0;mark<3;++mark) {
                            if(i>=item.motive_arrows.size() || !(item.motive_arrows[i]&(1u<<(side*3+mark))))continue;
                            const float base_x=side?track.X-5.f-mark*13.f:track.GetRight()+5.f+mark*13.f;
                            const float cy=track.Y+track.Height*.5f;
                            const PointF triangle[]{{base_x,cy-8.5f},{base_x+(side?-12.f:12.f),cy},{base_x,cy+8.5f}};
                            g.FillPolygon(&indicator,triangle,3);
                        }
                    }
                    continue;
                }
                const float bar_width=r.Width-48.f,bar_y=y+row_height-22.f;
                card(g,{r.X+24,bar_y,bar_width,10},5,Color(255,172,209,225),Color(255,205,228,240),Color(255,161,199,219));
                const float fill=bar_width*item.page_row_fills[i];
                if(fill>0){SolidBrush level(item.page_row_fill_colors[i]?Color(item.page_row_fill_colors[i]):green);
                    g.FillRectangle(&level,r.X+24,bar_y+1,fill,8.f);}
            }
            continue;
        }
        if(frame_painter) {
            // The dark frame carries the whole page. A softly tinted row
            // divider separates readable values without a second panel.
            Pen divider(Color(150,44,86,154),2.f);
            g.DrawLine(&divider,r.X+8,y+row_height,r.GetRight()-8,y+row_height);
        } else {
            card(g,{r.X,y,r.Width,row_height},22,name?Color(255,237,249,254):Color(255,251,254,255),
                name?Color(255,210,237,249):Color(255,237,248,253),Color(255,176,214,233));
        }
        if(image) {
            const auto& source=*item.page_images[i];
            Bitmap bitmap(source.width,source.height,source.width*4,PixelFormat32bppARGB,
                reinterpret_cast<BYTE*>(const_cast<uint32_t*>(source.argb.data())));
            const float scale=std::min(124.0f/source.width,124.0f/source.height);
            g.DrawImage(&bitmap,RectF(r.X+12,y+12,source.width*scale,source.height*scale));
        } else if(name){const auto s=g.Save();g.TranslateTransform(73,y+13);person(g,0,0,65,Color(255,92,167,206));g.Restore(s);}
        label(g,item.page_rows[i],{inset,y+8,r.GetRight()-24-inset,row_height-(meter?31.0f:16.0f)},font_size,name,Color(row_ink));
        if(meter) {
            const float bar_y=y+row_height-22;
            const float bar_width=r.Width-56;
            card(g,{r.X+28,bar_y,bar_width,10},5,Color(255,178,205,216),Color(255,192,218,230),Color(255,158,197,215));
            const float w=bar_width*item.page_row_fills[i];
            if(w>0){SolidBrush level(item.page_row_fill_colors[i]?Color(item.page_row_fill_colors[i]):green);
                g.FillRectangle(&level,r.X+28,bar_y+1,w,8.0f);}
        }
    }
    g.Restore(clip);
    if(max_scroll>0) {
        const float track_top=316,track_height=h-394;
        const auto track=(frame_painter && !item.browser_detail)?Color(255,10,26,63):Color(255,210,230,240);
        const auto thumb_base=(frame_painter && !item.browser_detail)?Color(255,53,104,181):blue;
        const auto thumb_face=(frame_painter && !item.browser_detail)?Color(255,91,157,218):Color(255,126,193,224);
        const auto border=(frame_painter && !item.browser_detail)?Color(255,39,73,137):Color(255,149,196,218);
        card(g,{948,track_top,28,track_height},12,track,track,border);
        const float visible=h-top-26;
        const float thumb=std::max(32.0f,track_height*visible/(visible+max_scroll));
        card(g,{950,track_top+(track_height-thumb)*scroll/max_scroll,24,thumb},10,thumb_face,thumb_base,thumb_base);
        SolidBrush ink((frame_painter && !item.browser_detail)?Color(255,181,218,244):blue);
        const PointF up[3]{{962,274},{948,296},{976,296}},down[3]{{962,h-35},{948,h-57},{976,h-57}};
        g.FillPolygon(&ink,up,3);g.FillPolygon(&ink,down,3);
    }
}
}
