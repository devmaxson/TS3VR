// Uses the same installed art, font and linear-eye colour transfer as the wrist clock.
Color live_ink(BYTE r,BYTE g,BYTE b) {
    return Color(255,stock_time_linear(r),stock_time_linear(g),stock_time_linear(b));
}
void live_plate(Graphics& g, RectF r,float radius, Color top,Color bottom,Color rim,bool blend_inset=false) {
    GraphicsPath path;
    const float d=2*std::min({radius,r.Width*.5f,r.Height*.5f});
    path.AddArc(r.X,r.Y,d,d,180,90);path.AddArc(r.GetRight()-d,r.Y,d,d,270,90);
    path.AddArc(r.GetRight()-d,r.GetBottom()-d,d,d,0,90);path.AddArc(r.X,r.GetBottom()-d,d,d,90,90);
    path.CloseFigure();
    LinearGradientBrush fill(r,top,bottom,LinearGradientModeVertical);
    Pen outline(rim,blend_inset?2.8f:2.f);g.FillPath(&fill,&path);
    // Keep fractional edge coverage on the inner bevel. SourceCopy would
    // replace partly covered pixels with a translucent seam over the world.
    if(blend_inset)g.SetCompositingMode(CompositingModeSourceOver);
    g.DrawPath(&outline,&path);
    if(blend_inset)g.SetCompositingMode(CompositingModeSourceCopy);
}
void live_label(Graphics& g,const std::wstring& value, RectF box,float size,Color color) {
    if(value.empty())return;
    auto& skin=stock_control_skin();FontFamily fallback(L"Segoe UI");
    const auto* family=skin.font?skin.font.get():&fallback;
    StringFormat format;format.SetAlignment(StringAlignmentCenter);format.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(color);
    for(float em=size;em>=8;em-=1) {
        Font font(family,em,family->IsStyleAvailable(FontStyleBold)?FontStyleBold:FontStyleRegular,UnitPixel);
        RectF bounds;INT count=0;
        g.MeasureString(value.c_str(),INT(value.size()),&font,box,&format,&bounds,&count);
        if(count==INT(value.size())||em<9){g.DrawString(value.c_str(),INT(value.size()),&font,box,&format,&brush);break;}
    }
}
void live_caption(Graphics& g,const std::wstring& value,RectF box,float size,Color ink) {
    if(value.empty())return;
    auto& skin=stock_control_skin();FontFamily fallback(L"Segoe UI");
    const auto* family=skin.font?skin.font.get():&fallback;
    const INT style=family->IsStyleAvailable(FontStyleBold)?FontStyleBold:FontStyleRegular;
    StringFormat format;format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetAlignment(StringAlignmentCenter);format.SetLineAlignment(StringAlignmentCenter);
    for(float em=size;em>=size*.73f;em-=1) {
        Font font(family,em,style,UnitPixel);
        RectF bounds;
        g.MeasureString(value.c_str(),INT(value.size()),&font,PointF(0,0),&format,&bounds);
        if(bounds.Width<=box.Width && bounds.Height<=box.Height) {
            SolidBrush brush(ink);g.DrawString(value.c_str(),INT(value.size()),&font,box,&format,&brush);
            return;
        }
    }
    live_label(g,value,box,size*.86f,ink);
}
void draw_hd_puck_sprite(Graphics& g,int sprite,RectF box) {
    constexpr int size=248, top=2224;
    g.DrawImage(stock_control_skin().atlas.get(),box,float((sprite%3)*size),
                float(top+(sprite/3)*size),float(size),float(size),UnitPixel);
}
void live_sprite(Graphics& g, int column,int row,RectF box) {
    auto& skin=stock_control_skin();
    if(!skin.live_controls)return;
    if(row==4)
        g.DrawImage(skin.atlas.get(),box,float((column%4)*192),float(1840+(column/4)*192),192.f,192.f,UnitPixel);
    else if(column<3 && row<4)
        g.DrawImage(skin.atlas.get(),box,float(row*192),float(1264+column*192),192.f,192.f,UnitPixel);
    else if(skin.hd_live_controls)
        draw_hd_puck_sprite(g,(column-3)*4+row,box);
    else if(skin.filtered_puck) {
        constexpr int size=160, top=2224;
        const int sprite=(column-3)*4+row;
        g.DrawImage(skin.atlas.get(),box,float((sprite%5)*size),float(top+(sprite/5)*size),
                    float(size),float(size),UnitPixel);
    } else
        g.DrawImage(skin.atlas.get(),box,float(column*88),float(824+row*88),88.f,88.f,UnitPixel);
}
void live_portrait(Graphics& g,const HandUiImagePixels& source,RectF box,bool frame_bust=false,
                   bool correct_household_colour=false) {
    if(!source.width || !source.height || source.argb.size()!=size_t(source.width)*source.height)return;
    auto* data=const_cast<uint32_t*>(source.argb.data());
    std::vector<uint32_t> linear;
    if(frame_bust || correct_household_colour) {
        // SimDisplay is a Stock UI image. Convert it through the same transfer
        // as the other imported Stock textures before compositing in the eye.
        linear.reserve(source.argb.size());
        const auto channel=[frame_bust](BYTE value)->uint32_t {
            const auto ink=stock_time_linear(value);
            return frame_bust?ink:uint32_t((uint32_t(value)+3u*ink+2u)/4u);
        };
        for(uint32_t p:source.argb) {
            linear.push_back((p&0xff000000u) |
                (channel(BYTE(p>>16))<<16) |
                (channel(BYTE(p>>8))<<8) | channel(BYTE(p)));
        }
        data=linear.data();
    }
    Bitmap face(source.width,source.height,source.width*4,PixelFormat32bppARGB,
                reinterpret_cast<BYTE*>(data));
    RectF crop{0,0,float(source.width),float(source.height)};
    if(frame_bust) {
        // The thumbnail can have transparent margins (children, pets, different
        // headwear). Trim only that padding, preserving the original face.
        unsigned left=source.width,top=source.height,right=0,bottom=0;
        for(unsigned y=0;y<source.height;++y)for(unsigned x=0;x<source.width;++x) {
            if((source.argb[size_t(y)*source.width+x]>>24)<20)continue;
            left=std::min(left,x);top=std::min(top,y);
            right=std::max(right,x+1);bottom=std::max(bottom,y+1);
        }
        if(right>left && bottom>top)crop={float(left),float(top),float(right-left),float(bottom-top)};
    }
    const float k=std::min(box.Width/crop.Width,box.Height/crop.Height);
    const float w=k*crop.Width,h=k*crop.Height;
    g.DrawImage(&face,RectF(box.X+(box.Width-w)/2,box.Y+(box.Height-h)/2,w,h),
                crop.X,crop.Y,crop.Width,crop.Height,UnitPixel);
}
enum class PuckFace { Normal, Disabled, Hover, Selected };

void blue_moulding(Graphics& g,GraphicsPath& outline,RectF bounds,PuckFace state) {
    const bool disabled=state==PuckFace::Disabled;
    const bool selected=state==PuckFace::Selected;
    const bool hover=state==PuckFace::Hover;
    const auto bright=disabled?live_ink(107,128,165):live_ink(118,166,224);
    const auto top=disabled?live_ink(69,83,121):live_ink(94,117,213);
    const auto mid=disabled?live_ink(49,62,96):live_ink(73,91,166);
    const auto bottom=disabled?live_ink(24,33,57):live_ink(29,36,70);
    const auto edge=selected?live_ink(179,223,248):hover?live_ink(161,208,248):bright;
    const Color stops[]{bright,top,mid,bottom};
    const REAL positions[]{0.f,.13f,.46f,1.f};
    LinearGradientBrush fill(bounds,bright,bottom,LinearGradientModeVertical);
    fill.SetInterpolationColors(stops,positions,4);
    const auto save=g.Save();
    g.TranslateTransform(.65f,3.8f);
    SolidBrush lower_edge(live_ink(12,18,42));
    g.FillPath(&lower_edge,&outline);
    g.Restore(save);
    LinearGradientBrush bevel(PointF(bounds.X,bounds.Y),PointF(bounds.GetRight(),bounds.GetBottom()),
                              edge,live_ink(36,49,81));
    Pen rim(&bevel,selected?3.5f:2.8f);rim.SetLineJoin(LineJoinRound);
    auto& skin=stock_control_skin();
    if(skin.stock_puck_material) {
        const auto face=g.Save();
        g.SetClip(&outline,CombineModeIntersect);
        g.DrawImage(skin.atlas.get(),bounds,float(static_cast<int>(state)*160+3),skin.hd_live_controls?5203.f:3507.f,154.f,154.f,UnitPixel);
        g.Restore(face);
    } else g.FillPath(&fill,&outline);
    g.DrawPath(&rim,&outline);
}
void rounded_hud_outline(GraphicsPath& outline,RectF bounds,float radius) {
    const float d=2*std::min({radius,bounds.Width*.5f,bounds.Height*.5f});
    outline.AddArc(bounds.X,bounds.Y,d,d,180,90);
    outline.AddArc(bounds.GetRight()-d,bounds.Y,d,d,270,90);
    outline.AddArc(bounds.GetRight()-d,bounds.GetBottom()-d,d,d,0,90);
    outline.AddArc(bounds.X,bounds.GetBottom()-d,d,d,90,90);
    outline.CloseFigure();
}
void dark_hud_face(Graphics& g,RectF bounds,float radius,PuckFace state) {
    GraphicsPath outline;
    rounded_hud_outline(outline,bounds,radius);
    blue_moulding(g,outline,bounds,state);
}
void paint_browser_tile(Graphics& g,const RectF& tile) {
    const bool desktop=stock_sim_page_layout();
    live_plate(g,tile,desktop?18:21,desktop?live_ink(133,167,218):live_ink(167,198,234),
               desktop?live_ink(117,155,210):live_ink(147,182,225),live_ink(68,102,160));
}
Color puck_display_color(uint32_t rgb,BYTE alpha=255) {
    // Apply the inverse of the existing Stock Eye output curve. The inputs
    // are display RGB sampled from the installed Puck's opaque pixels.
    const auto channel=[](uint32_t value) {
        const float s=float(value&0xff)/255.f;
        return BYTE(std::lround(255.f*.4f*s/(1.4f-s)));
    };
    return Color(alpha,channel(rgb>>16),channel(rgb>>8),channel(rgb));
}

void paint_puck_bevel(Graphics& g,const GraphicsPath& outline,RectF bounds,float radius,int mode) {
    // Sampled across four opaque texels of the Stock Live, Build and Buy rims.
    // Keep this cross-section proportional to height on both button formats.
    constexpr uint32_t facets[3][5]{
        {0x47568f,0x6880df,0x5468ba,0x41518f,0x313d6d},
        {0x4a5d97,0x7490e6,0x5367b6,0x415090,0x2f3a67},
        {0x495b96,0x718de6,0x596ec3,0x445497,0x313d6d},
    };
    const float left=bounds.Height*.052f;
    const float top=bounds.Height*.024f;
    const float dark=bounds.Height*.016f;
    const RectF inner(bounds.X+left,bounds.Y+top,
                      bounds.Width-left-dark,bounds.Height-top-dark);
    GraphicsPath face;
    rounded_hud_outline(face,inner,std::max(3.f,radius-(left+top)*.5f));
    const auto clip=g.Save();
    g.SetClip(&outline,CombineModeIntersect);
    g.SetClip(&face,CombineModeExclude);

    const PointF upper(bounds.X,bounds.Y), lower(bounds.X,bounds.GetBottom());
    LinearGradientBrush shade(upper,lower,puck_display_color(0x293452),puck_display_color(0x141b35));
    g.FillRectangle(&shade,bounds);

    const auto& samples=facets[mode];
    const Color colors[]{puck_display_color(samples[0]),puck_display_color(samples[1]),
                         puck_display_color(samples[2]),puck_display_color(samples[3]),
                         puck_display_color(samples[4])};
    const REAL positions[]{0.f,.19f,.44f,.72f,1.f};
    const RectF left_bevel(bounds.X,bounds.Y,left,bounds.Height);
    LinearGradientBrush slope(left_bevel,colors[0],colors[4],LinearGradientModeHorizontal);
    slope.SetInterpolationColors(colors,positions,5);
    g.FillRectangle(&slope,left_bevel);
    LinearGradientBrush depth(upper,lower,puck_display_color(0x131a30,0),puck_display_color(0x131a30,137));
    g.FillRectangle(&depth,left_bevel);

    const RectF upper_bevel(bounds.X,bounds.Y,bounds.Width,top);
    LinearGradientBrush reflection(upper_bevel,puck_display_color(samples[1],200),
        puck_display_color(samples[2],0),LinearGradientModeHorizontal);
    g.FillRectangle(&reflection,upper_bevel);
    g.Restore(clip);
}

void paint_stock_mode_face(Graphics& g,RectF bounds,int mode,PuckFace state,RectF glyph) {
    // The opaque material samples are identical at the median in the Stock
    // normal, rollover and disabled assets. Brightening is around the glyph,
    // so the face below it is identical in all four render states.
    constexpr uint32_t profiles[3][4]{
        {0x374377,0x333f6e,0x242d52,0x202746},  // Live
        {0x313c6c,0x273155,0x242d51,0x212949},  // Build
        {0x354173,0x283159,0x262f54,0x21294a},  // Buy
    };
    constexpr float radius=21.f;
    GraphicsPath outline;
    rounded_hud_outline(outline,bounds,radius);
    const auto save=g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(.75f,3.8f);
    SolidBrush lower(puck_display_color(0x151b33));
    g.FillPath(&lower,&outline);
    g.Restore(save);

    const auto& base=profiles[mode];
    Color tones[]{puck_display_color(base[0]),puck_display_color(base[1]),
                  puck_display_color(base[2]),puck_display_color(base[3])};
    const REAL heights[]{0.f,.30f,.66f,1.f};
    LinearGradientBrush fill(bounds,tones[0],tones[3],LinearGradientModeVertical);
    fill.SetInterpolationColors(tones,heights,4);
    auto& skin=stock_control_skin();
    if(skin.measured_mode_base) {
        const auto clip=g.Save();
        g.SetClip(&outline,CombineModeIntersect);
        g.DrawImage(skin.atlas.get(),bounds,640.f,float(5360+160*mode),160.f,160.f,UnitPixel);
        g.Restore(clip);
    } else g.FillPath(&fill,&outline);

    if(state==PuckFace::Hover || state==PuckFace::Selected) {
        const bool active=state==PuckFace::Selected;
        const PointF center(glyph.X+glyph.Width*.5f,glyph.Y+glyph.Height*.5f);
        const float width=std::min(bounds.Width,glyph.Width*(active?1.64f:1.04f));
        const float height=std::min(bounds.Height*1.14f,glyph.Height*(active?1.62f:1.05f));
        GraphicsPath light;
        light.AddEllipse(center.X-width*.5f,center.Y-height*.5f,width,height);
        PathGradientBrush bloom(&light);
        const auto lit=puck_display_color(0x92acfc,active?184:19);
        const auto clear=puck_display_color(0x92acfc,0);
        bloom.SetCenterPoint(center);
        bloom.SetCenterColor(lit);
        INT count=1;
        bloom.SetSurroundColors(&clear,&count);
        const auto clip=g.Save();
        g.SetClip(&outline,CombineModeIntersect);
        g.FillPath(&bloom,&light);
        g.Restore(clip);
    }

    paint_puck_bevel(g,outline,bounds,radius,mode);
}
template<class PaintGlow>
void paint_measured_puck_face(Graphics& g,RectF bounds,int mode,float radius,PaintGlow glow) {
    auto& skin=stock_control_skin();

    GraphicsPath outline;
    rounded_hud_outline(outline,bounds,radius);
    const auto shadow=g.Save();
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(.75f,3.8f);
    SolidBrush lower(puck_display_color(0x151b33));
    g.FillPath(&lower,&outline);
    g.Restore(shadow);

    const auto clip=g.Save();
    g.SetClip(&outline,CombineModeIntersect);
    enum Layer { Face, Facets };
    const auto draw=[&](Layer layer,RectF dest) {
        constexpr float tile=stock_mode_material_size;
        g.DrawImage(skin.atlas.get(),dest,mode*tile,stock_mode_material_top+layer*tile,
                    tile,tile,UnitPixel);
    };
    draw(Face,bounds);
    glow();
    // Keep the bevel's width proportional to height if this material is
    // used on a wider face. The middle section carries the top and bottom
    // shading between the two side sections.
    constexpr float slice=32.f;
    constexpr float tile=stock_mode_material_size;
    const float edge=std::min(bounds.Width*.5f,bounds.Height*slice/tile);
    if(std::abs(bounds.Width-bounds.Height)<.01f || bounds.Width<=2.f*edge) {
        draw(Facets,bounds);
    } else {
        const float xs[]{bounds.X,bounds.X+edge,bounds.GetRight()-edge,bounds.GetRight()};
        constexpr float us[]{0.f,slice,tile-slice,tile};
        for(int i=0;i<3;++i) {
            const RectF part(xs[i],bounds.Y,xs[i+1]-xs[i],bounds.Height);
            g.DrawImage(skin.atlas.get(),part,mode*tile+us[i],
                        stock_mode_material_top+Facets*tile,us[i+1]-us[i],tile,UnitPixel);
        }
    }
    g.Restore(clip);
}

void paint_measured_mode_face(Graphics& g,RectF bounds,int mode,PuckFace state,RectF glyph,int entry=-1) {
    auto& skin=stock_control_skin();
    if(!skin.mode_material_layers) {
        paint_stock_mode_face(g,bounds,mode,state,glyph);
        return;
    }
    paint_measured_puck_face(g,bounds,mode,21.f,[&] {
        if(state!=PuckFace::Hover && state!=PuckFace::Selected)return;
        const RectF light(glyph.X-glyph.Width*.5f,glyph.Y-glyph.Height*.5f,
                          glyph.Width*2.f,glyph.Height*2.f);
        constexpr float cell=stock_mode_material_size;
        const int row=state==PuckFace::Hover?2:3;
        if(entry>=0){
            const int x=entry==2?(row-2)*192:(entry*2+row-2)*192;
            const int y=entry==2?stock_entry_choice_top+192:stock_entry_top+384;
            g.DrawImage(skin.atlas.get(),light,float(x),float(y),192.f,192.f,UnitPixel);
            return;
        }
        g.DrawImage(skin.atlas.get(),light,mode*cell,stock_mode_material_top+row*cell,
                    cell,cell,UnitPixel);
    });
}

void paint_stock_household(Graphics& g,const HandUiPresentationItem& item,float height,PuckFace state) {
    auto* atlas=stock_control_skin().atlas.get();
    // The Skewer layout places the 66x65 frame above the thumbnail and
    // the mood well. Its selectable aperture and shadow are asymmetric.
    const float scale=std::min(250.f/66.f,(height-6.f)/65.f);
    auto area=[scale,height](float x,float y,float w,float h) {
        return RectF((256.f-66*scale)*.5f+x*scale,(height-65*scale)*.5f+y*scale,w*scale,h*scale);
    };
    const Color tint(item.background_color?item.background_color:0xffffffffu);
    ColorMatrix matrix{};
    matrix.m[0][0]=stock_time_linear(tint.GetR())/255.f;
    matrix.m[1][1]=stock_time_linear(tint.GetG())/255.f;
    matrix.m[2][2]=stock_time_linear(tint.GetB())/255.f;
    matrix.m[3][3]=tint.GetA()/255.f;
    matrix.m[4][4]=1.f;
    ImageAttributes attributes;
    attributes.SetColorMatrix(&matrix);
    // Stock centres the native 60x60 unscaled mood image in this 57x57 window.
    g.DrawImage(atlas,area(0,0,57,57),480.f,5840.f,160.f,160.f,UnitPixel,&attributes);
    if(item.image) {
        const auto save=g.Save();
        GraphicsPath aperture;
        rounded_hud_outline(aperture,area(6,5,49,49),3.2f*scale);
        g.SetClip(&aperture,CombineModeIntersect);
        live_portrait(g,*item.image,area(-3,2,64,64),false,true);
        g.Restore(save);
    }
    const int sprite=state==PuckFace::Selected?2:state==PuckFace::Hover?1:0;
    g.DrawImage(atlas,area(0,0,66,65),float(sprite*160),5840.f,160.f,160.f,UnitPixel);
}
// On a community lot the same Puck button returns to the town editor.
// Keep the measured button material and put its localised caption below.
void paint_return_to_town(Graphics& g,const RectF& glyph,PuckFace face) {
    const auto saved=g.Save();
    g.TranslateTransform(glyph.X,glyph.Y);
    g.ScaleTransform(glyph.Width/100.f,glyph.Height/100.f);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    const PointF profile[]={{3,62},{24,62},{27,90},{33,90},{30,36},{37,36},
        {37,21},{46,21},{46,3},{54,3},{54,21},{63,21},{63,36},{70,36},
        {67,90},{73,90},{76,62},{97,62},{89,97},{11,97}};
    GraphicsPath building(FillModeAlternate);
    building.AddPolygon(profile,INT(std::size(profile)));
    for(float y : {42.f,58.f})for(float x : {39.f,54.f})
        building.AddRectangle(RectF(x,y,7.f,10.f));
    const bool lit=face==PuckFace::Selected || face==PuckFace::Hover;
    if(lit){
        for(int i=6;i>0;--i){
            Pen halo(Color(BYTE(3+(6-i)*4),138,169,255),float(i)*3.f);
            halo.SetLineJoin(LineJoinRound);g.DrawPath(&halo,&building);
        }
    }
    const bool dim=face==PuckFace::Disabled;
    LinearGradientBrush paint(PointF(0,0),PointF(0,100),
        lit?live_ink(255,255,255):dim?live_ink(63,91,144):live_ink(179,224,245),
        lit?live_ink(215,246,255):dim?live_ink(51,76,125):live_ink(140,184,227));
    g.FillPath(&paint,&building);g.Restore(saved);
}
bool paint_live_control(Graphics& g,const HandUiPresentationItem& item,float h) {
    static constexpr uint32_t controls[]{0x8FEFFA04,0x8FEFFA02,0x8FEFFA03,0x8FEFFA07,
        0x8FEFFA0C,0x8FEFFA0D,0x8FEFFA0E,0x8FEFFA0F,0x8FEFFA10};
    const auto it=std::find(std::begin(controls),std::end(controls),item.id);
    const bool portrait=item.id>=household_first_id&&item.id<=household_last_id;
    if((!portrait && it==std::end(controls))||!stock_control_skin().live_controls)return false;
    const bool active=item.selected || item.pressed;
    const auto state=g.Save();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const auto appearance=!item.enabled?PuckFace::Disabled:
        active?PuckFace::Selected:item.highlighted?PuckFace::Hover:PuckFace::Normal;
    const int col=portrait?-1:int(it-std::begin(controls));
    if(portrait && stock_control_skin().hd_live_controls) {
        paint_stock_household(g,item,h,appearance);
    } else if(portrait) {
        dark_hud_face(g,{4,4,248,h-8},23,appearance);
        live_plate(g,{11,11,234,h-22},16,active?live_ink(181,222,140):live_ink(191,223,248),
                   active?live_ink(104,168,75):live_ink(129,175,215),
                   active?live_ink(158,206,251):live_ink(67,110,165));
        if(item.image)live_portrait(g,*item.image,{22,16,212,h-33},false,true);
        if(active)plumbob(g,221,33,16,live_ink(100,211,45),live_ink(236,255,212));
    } else {
        const int sprite_state=!item.enabled?1:active?3:item.highlighted?2:0;
        const bool label=col<3 && !item.label.empty();
        if(col>=7) {
            // These sprites contain their own bevel, half-disc and direction arrow.
            // Leave the same optical inset as the wall control. Keep the
            // larger hit rectangle for pointing at either small half.
            // 36 x 47.6 Stock pixels, with 152 ink rows per 248 px tile.
            // Place the cuts on the inside edges of the two hit rectangles.
            const float size=std::min(212.f,h*1.35f);
            const float inset=(col==7?1.f:-1.f)*(h-size*(152.f/248.f))*.5f;
            live_sprite(g,col,sprite_state,{(256-size)/2,(h-size)/2+inset,size,size});
        } else {
            const float size=std::min(col==3?223.f:160.f,h-(label?75.f:24.f));
            const float center=label?(17.f+h-63.f)*.5f:h*.5f;
            const RectF glyph{(256-size)/2,center-size/2,size,size};
            if(col==0 && item.return_to_town)
                paint_measured_mode_face(g,{5,5,246,h-10},0,PuckFace::Normal,glyph);
            else if(col<3)paint_measured_mode_face(g,{5,5,246,h-10},col,appearance,glyph);
            else {
                const bool lit=active || item.highlighted;
                live_plate(g,{22,22,212,h-44},27,
                           lit?live_ink(222,248,255):live_ink(186,221,238),
                           lit?live_ink(142,203,234):live_ink(117,165,204),
                           lit?live_ink(161,226,250):live_ink(65,97,151));
            }
            if(col==3 && stock_control_skin().layered_walls &&
               item.wall_mode_control>=0x8FEFFA0C && item.wall_mode_control<=0x8FEFFA0E) {
                const int mode=int(item.wall_mode_control-0x8FEFFA0C);
                if(stock_control_skin().hd_live_controls)
                    draw_hd_puck_sprite(g,24+mode*4+sprite_state,glyph);
                else
                    g.DrawImage(stock_control_skin().atlas.get(),glyph,float(sprite_state*160),
                                float(3024+160*mode),160.f,160.f,UnitPixel);
            } else if(col==0 && item.return_to_town)paint_return_to_town(g,glyph,appearance);
            else live_sprite(g,col,sprite_state,glyph);
            if(label) {
                live_caption(g,compact_stock_label(item.label),{12,h-65,232,44},28,
                             item.enabled?live_ink(236,248,255):live_ink(144,166,200));
            }
        }
    }
    g.Restore(state);return true;
}
void paint_sim_page_frame(Graphics& g,const RectF& outer,float bevel=6.f*464.f/182.f,float radius=32.f) {
    // Match the existing Sim detail material, including the translucent outer
    // bevel. Leave the live Stock control images on their own separate plane.
    const RectF body{outer.X+bevel,outer.Y+bevel,outer.Width-2*bevel,outer.Height-2*bevel};
    live_plate(g,outer,radius,Color(216,31,58,128),Color(204,16,30,66),Color(255,7,11,31));
    const auto inside=g.Save();
    g.SetCompositingMode(CompositingModeSourceCopy);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    live_plate(g,body,radius-bevel,Color(251,45,69,147),Color(251,45,71,154),Color(255,4,15,39),true);
    g.Restore(inside);
}


void paint_sim_hud_toggle(Graphics& g,const HandUiPresentationItem& item,float height) {
    // Stock NotificationManager uses a dark arrow on its translucent closed
    // tab and a pale arrow on the opaque open tab. In the hand layout the
    // tab is attached on the left and reveals the drawer to its right.
    const bool open=item.selected, hover=item.highlighted;
    const BYTE alpha=open?255:hover?224:128;
    const auto sample=[alpha](BYTE r,BYTE green,BYTE b) {
        return Color(alpha,stock_time_linear(r),stock_time_linear(green),stock_time_linear(b));
    };
    const RectF tab{6,13,238,height-26};
    const float top=tab.Y,bottom=tab.GetBottom();
    GraphicsPath outline;
    outline.AddLine(tab.X,top,52.f,top);
    outline.AddBezier(52.f,top,80.f,top,85.f,top+14.f,110.f,top+16.f);
    outline.AddBezier(110.f,top+16.f,177.f,top+18.f,244.f,top+13.f,244.f,top+46.f);
    outline.AddLine(244.f,top+46.f,244.f,bottom-46.f);
    outline.AddBezier(244.f,bottom-46.f,244.f,bottom-13.f,177.f,bottom-18.f,110.f,bottom-16.f);
    outline.AddBezier(110.f,bottom-16.f,85.f,bottom-14.f,80.f,bottom,52.f,bottom);
    outline.AddLine(52.f,bottom,tab.X,bottom);
    outline.CloseFigure();

    std::array<Color,5> colours{
        open ? (hover?sample(41,72,125):sample(22,51,105))
             : (hover?sample(96,133,191):sample(29,64,122)),
        hover?(open?sample(88,126,185):sample(113,163,232)):sample(44,95,166),
        hover?(open?sample(114,180,250):sample(135,209,252)):sample(65,136,235),
        hover?(open?sample(143,240,255):sample(152,238,255)):sample(83,175,255),
        hover?sample(102,143,174):sample(58,104,151)
    };
    const std::array<REAL,5> positions{0,.32f,.65f,.91f,1};
    LinearGradientBrush face(tab,colours.front(),colours.back(),LinearGradientModeHorizontal);
    face.SetInterpolationColors(colours.data(),positions.data(),INT(positions.size()));
    const auto state=g.Save();
    g.SetCompositingMode(CompositingModeSourceCopy);
    Pen rim(hover?sample(59,76,101):sample(23,33,50),5.f);
    g.FillPath(&face,&outline);
    g.DrawPath(&rim,&outline);

    const float mid_x=tab.X+tab.Width*.49f,mid_y=tab.Y+tab.Height*.5f;
    const float direction=open?-1.f:1.f,half_w=32.f,half_h=tab.Height*.14f;
    const PointF arrow[]{ {mid_x-direction*half_w,mid_y-half_h},
        {mid_x+direction*half_w,mid_y},{mid_x-direction*half_w,mid_y+half_h} };
    SolidBrush ink(open?sample(251,253,255):hover?sample(74,79,96):sample(20,25,40));
    g.FillPolygon(&ink,arrow,3);
    g.Restore(state);
}

void paint_sim_hud_frame(Graphics& g,float mood=-1.f,uint32_t shade=0,float marker=.5f,
                         bool offer=false,bool gold=false) {
    const auto image=sim_hand_hud_wishes_image;
    const auto drawer=sim_hand_hud_moodlets_image;
    // SimDisplay samples in the linear UI target, before eye transfer.
    const auto frame=[&](SimHandHudBox area, bool main) {
        const RectF outer{area.left()+2,area.bottom()+2,area.width-4,area.height-4};
        live_plate(g,outer,16,Color(216,31,58,128),Color(204,16,30,66),Color(255,7,11,31));
        RectF inset=outer;
        inset.Inflate(-8.f,-8.f);
        live_plate(g,inset,9,main?Color(251,45,69,147):Color(253,24,44,93),
                   main?Color(251,45,71,154):Color(253,33,51,106),Color(255,4,15,39));
        return inset;
    };
    const auto saved=g.Save();
    // With SourceCopy the antialiased rim of a square replaces the opaque
    // blue backing with transparent pixels. Composite the internal edges.
    g.SetCompositingMode(CompositingModeSourceOver);
    frame(image,true);
    if(offer && stock_control_skin().wish_offer_controls) {
        const auto& box=sim_hand_hud_boxes[0];
        const RectF slot{
            image.left()+(box.left()-live_hand_wishes.left())/live_hand_wishes.width*image.width,
            image.bottom()+(live_hand_wishes.top()-box.top())/live_hand_wishes.height*image.height,
            box.width/live_hand_wishes.width*image.width,box.height/live_hand_wishes.height*image.height};
        const auto state=g.Save();
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(stock_control_skin().atlas.get(),slot,0.f,float(stock_wish_offer_top),
                    160.f,128.f,UnitPixel);
        if(gold)g.DrawImage(stock_control_skin().atlas.get(),slot,160.f,float(stock_wish_offer_top),
                           160.f,128.f,UnitPixel);
        g.Restore(state);
    }
    for(const bool next:{false,true})for(unsigned state=0;state<3;++state) {
        const bool lit=state==1, enabled=state!=2;
        const auto sprite=sim_hand_arrow_image(next,lit,enabled);
        const RectF tab{sprite.left()+3,sprite.bottom()+3,sprite.width-6,sprite.height-6};
        // The narrow Puck buttons have a recessed cyan face with a pale
        // lower lip. Leave the geometry fixed when paging is unavailable.
        live_plate(g,tab,10,live_ink(54,85,129),live_ink(167,213,236),live_ink(56,88,133));
        RectF inside=tab;
        inside.Inflate(-4,-5);
        const auto high=!enabled?live_ink(133,157,184):lit?live_ink(179,231,252):live_ink(119,173,207);
        const auto low=!enabled?live_ink(111,135,166):lit?live_ink(109,187,230):live_ink(99,148,185);
        live_plate(g,inside,7,high,low,enabled?live_ink(153,205,232):live_ink(148,173,201));
        // Dark shoulders and a restrained reflection running beside the
        // small caret, like the straightened 28 x 45 Stock controls.
        const auto clip=g.Save();
        GraphicsPath seat;
        rounded_hud_outline(seat,inside,7);
        g.SetClip(&seat,CombineModeIntersect);
        LinearGradientBrush bevel(inside,Color(100,9,21,51),Color(99,10,26,54),LinearGradientModeHorizontal);
        const Color stops[]{Color(130,9,21,51),Color(27,8,20,47),Color(enabled?42:16,155,203,222),
                            Color(23,16,30,58),Color(136,10,26,54)};
        const REAL positions[]{0.f,.17f,.48f,.80f,1.f};
        bevel.SetInterpolationColors(stops,positions,5);
        g.FillRectangle(&bevel,inside);
        g.Restore(clip);
        const float cx=sprite.x,cy=sprite.y,d=next?1.f:-1.f;
        const PointF triangle[]{{cx-10*d,cy-15},{cx+12*d,cy},{cx-10*d,cy+15}};
        SolidBrush ink(!enabled?live_ink(85,106,135):lit?live_ink(249,254,255):live_ink(17,34,72));
        g.FillPolygon(&ink,triangle,3);
    }
    {
        const auto drawer_pixels=[&](const SimHandHudBox& box) {
            return RectF{
                drawer.left()+(box.left()-live_hand_moodlets.left())/live_hand_moodlets.width*drawer.width,
                drawer.bottom()+(live_hand_moodlets.top()-box.top())/live_hand_moodlets.height*drawer.height,
                box.width/live_hand_moodlets.width*drawer.width,
                box.height/live_hand_moodlets.height*drawer.height};
        };
        RectF outer{drawer.left()+2,drawer.bottom()+2,drawer.width-4,drawer.height-4};
        live_plate(g,outer,16,live_ink(77,120,192),live_ink(53,89,148),live_ink(23,36,85));
        outer.Inflate(-7,-7);
        live_plate(g,outer,11,live_ink(112,164,218),live_ink(65,103,170),live_ink(41,63,118));
        auto well=drawer_pixels(sim_hand_hud_boxes[sim_hand_moodlets_slot]);
        well.Inflate(5.f,5.f);
        live_plate(g,well,10,live_ink(163,207,238),live_ink(71,112,179),live_ink(50,81,144));
        if(mood>=0) {
            const auto gauge=drawer_pixels(sim_hand_hud_boxes[sim_hand_meter_slot]);
            auto mount=gauge;
            mount.Inflate(3.f,3.f);
            live_plate(g,mount,15,live_ink(113,163,219),live_ink(55,90,153),live_ink(35,58,112));
            live_plate(g,gauge,12,live_ink(34,66,138),live_ink(129,192,226),live_ink(11,30,87));
            const float x=gauge.X+5,y=gauge.Y+5,w=gauge.Width-10,h=gauge.Height-10;
            const float bottom=y+h;
            const float pixels=h*std::clamp(mood,0.f,1.f);
            if(pixels>1){
                RectF bar{x,bottom-pixels,w,pixels};
                const auto clip=g.Save();
                g.SetClip(bar,CombineModeIntersect);
                const Color color(255,(shade>>16)&255,(shade>>8)&255,shade&255);
                live_plate(g,{x,bottom-pixels,w,std::max(14.f,pixels)},7,color,color,live_ink(17,52,111));
                Pen shine(Color(118,255,255,255),3);
                if(pixels>8)g.DrawLine(&shine,x+6,bottom-pixels+3,x+6,bottom-3);
                g.Restore(clip);
            }
            const float tick_y=bottom-std::clamp(marker,0.f,1.f)*h;
            Pen tick(Color(225,223,246,255),3);
            g.DrawLine(&tick,gauge.X,tick_y,x+2,tick_y);
            g.DrawLine(&tick,x+w-2,tick_y,gauge.GetRight(),tick_y);
        }
        GraphicsPath path;
        path.AddEllipse(well.X-well.Width*.25f,well.Y-well.Height*.25f,well.Width*1.5f,well.Height*1.5f);
        PathGradientBrush light(&path);
        Color edge[]{Color(253,47,72,168)};
        INT count=1;
        light.SetSurroundColors(edge,&count);
        light.SetCenterColor(Color(254,129,188,225));
        light.SetFocusScales(.19f,.17f);
        g.FillRectangle(&light,well.X+3,well.Y+3,well.Width-6,well.Height-6);
    }
    for(unsigned i=1;i<=4;++i) {
        const auto& box=sim_hand_hud_boxes[i];
        const RectF slot{
            image.left()+(box.left()-live_hand_wishes.left())/live_hand_wishes.width*image.width,
            image.bottom()+(live_hand_wishes.top()-box.top())/live_hand_wishes.height*image.height,
            box.width/live_hand_wishes.width*image.width,box.height/live_hand_wishes.height*image.height};
        live_plate(g,slot,6,live_ink(112,146,180),live_ink(101,142,171),live_ink(76,110,148));
        RectF lip=slot;
        lip.Inflate(-3.f,-3.f);
        live_plate(g,lip,4,live_ink(177,218,240),live_ink(133,179,204),live_ink(145,188,213));
    }
    g.Restore(saved);
}

void paint_browser_detail(Graphics& g,const HandUiPresentationItem& page,float height) {
    const auto state=g.Save();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    const bool browser=page.browser_detail;
    if(browser) {
        // The native Navigation plate has a translucent blue bevel between
        // dark edge strokes and a nearly opaque blue interior. Use the clean
        // Stock UI layer's straight colour and alpha at these positions.
        // The stock profile transitions from the outer contour to the body
        // over six texels. Scale this with the native Needs cell pitch
        // (182 source pixels across the existing 464-unit VR cell).
        paint_sim_page_frame(g,{2,2,1020,height-4});
        live_label(g,hand_ui_visible_stock_label(page.label),{45,39,934,85},54,live_ink(41,63,131));
        Pen rule(Color(255,24,44,99),2);
        g.DrawLine(&rule,48.f,149.f,976.f,149.f);
        g.Restore(state);
        return;
    }
    dark_hud_face(g,{7,7,1010,height-14},24,PuckFace::Normal);
    for(unsigned i=0;i<page.page_tab_count;++i) {
        const auto& tab=page.page_tabs[i];
        const float x=68.f+111.f*i;
        const bool current=tab.id==page.page_id;
        if(current) {
            SolidBrush marker(live_ink(107,208,64));
            g.FillRectangle(&marker,x+26,20.f,58.f,4.f);
        }
        const auto diameter=current?82.f:66.f;
        live_sprite(g,int(tab.id-0x1BA48C01),4,{x+(110-diameter)/2,78-diameter/2,diameter,diameter});
        if(!tab.enabled) {
            SolidBrush disabled(Color(165,10,22,49));
            g.FillEllipse(&disabled,x+13,36.f,84.f,84.f);
        }
    }
    live_caption(g,hand_ui_visible_stock_label(page.label),{48,154,928,76},52,live_ink(235,249,255));
    Pen rule(live_ink(101,151,203),2);
    g.DrawLine(&rule,48.f,239.f,976.f,239.f);
    g.Restore(state);
}
void paint_category_glyph(Graphics& g,uint32_t id,RectF box,PuckFace face) {
    auto& skin=stock_control_skin();
    if(!skin.live_controls) {
        draw_sim_page_icon(g,id,box.X,box.Y,box.Width);
        return;
    }
    // Apply the original Live symbol's normal and rollover hues to the
    // Navigation silhouette. The active portrait keeps its own colours.
    const auto shade=puck_display_color(face==PuckFace::Normal?0x9ecfee:0xebf3fb);
    const ColorMatrix tint{{{shade.GetR()/255.f,0,0,0,0},{0,shade.GetG()/255.f,0,0,0},
                            {0,0,shade.GetB()/255.f,0,0},{0,0,0,1,0},{0,0,0,0,1}}};
    ImageAttributes colours;colours.SetColorMatrix(&tint);
    const auto index=id-0x1BA48C01u;
    g.DrawImage(skin.atlas.get(),box,float((index%4)*192),float(1840+(index/4)*192),
                192.f,192.f,UnitPixel,face==PuckFace::Selected?nullptr:&colours);
}
#include "stock_category_glow.inl"

void paint_legacy_sim_overview(Graphics& g,const HandUiPresentationItem& page) {
    const auto save=g.Save();g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    for(int slot=0;slot<3;++slot) {
        const auto id=page.browser_cards[slot];
        const auto end=page.page_tabs.begin()+page.page_tab_count;
        const auto tab=std::find_if(page.page_tabs.begin(),end,[id](const auto& t){return t.id==id;});
        if(tab==end)continue;
        const float x=slot*336.f;
        // A ray hover and the current stick focus are independent. In
        // Stock, the selected face also serves as selected-hover.
        const auto appearance=slot==1?PuckFace::Selected:
            page.browser_hover==id?PuckFace::Hover:PuckFace::Normal;
        const float icon=86.f;
        const RectF glyph{x+(336-icon)/2,61,icon,icon};
        const RectF bounds{x+6,53,324,156};
        const auto portrait=id==0x1BA48C01?page.image:nullptr;
        const RectF ink=portrait?RectF{x+111,62,114,82}:glyph;
        if(stock_control_skin().mode_material_layers) {
            paint_measured_puck_face(g,bounds,0,bounds.Height*21.f/246.f,[&] {
                draw_category_halo(g,id,ink,appearance,portrait);
            });
        } else paint_stock_mode_face(g,bounds,0,appearance,glyph);
        if(portrait)live_portrait(g,*portrait,ink,true);
        else paint_category_glyph(g,id,ink,appearance);
        live_caption(g,compact_stock_label(tab->label),
                     {x+14,144,308,59},32,live_ink(241,250,255));
    }
    g.Restore(save);
}

void paint_sim_overview(Graphics& g,const HandUiPresentationItem& page) {
    const auto& skin=stock_control_skin();
    if(!skin.navigation_tabs) {
        paint_legacy_sim_overview(g,page);
        return;
    }

    const auto save=g.Save();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    const auto end=page.page_tabs.begin()+page.page_tab_count;
    for(int slot=0;slot<3;++slot) {
        const auto id=page.browser_cards[slot];
        if(!navigation_item(id))continue;
        const auto tab=std::find_if(page.page_tabs.begin(),end,[id](const auto& t){return t.id==id;});
        if(tab==end)continue;
        const float x=slot*336.f;
        // Navigation: normal, disabled, rollover, then all selected aliases.
        // Rollover lights the face while keeping the unselected symbol colour.
        const int sprite_state=!tab->enabled?1:slot==1?3:page.browser_hover==id?2:0;
        constexpr float tab_width=116.f,tab_height=tab_width*35.f/43.f;
        const RectF icon{x+(336.f-tab_width)*.5f,145.f-tab_height,tab_width,tab_height};
        const float source_x=float((id-0x1BA48C01u)*100+7);
        const float source_y=float(stock_navigation_top+sprite_state*stock_navigation_row+5);
        g.DrawImage(skin.atlas.get(),icon,source_x,source_y,86.f,70.f,UnitPixel);
        const auto label=compact_stock_label(tab->label);
        live_caption(g,label,{x+15,148,308,59},32,Color(235,12,22,44));
        live_caption(g,label,{x+14,146,308,59},32,live_ink(241,250,255));
    }
    g.Restore(save);
}

