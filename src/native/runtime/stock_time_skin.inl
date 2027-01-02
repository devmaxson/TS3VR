// The original HUD art is extracted once alongside the other TS3VR symbol textures.
// Source PNGs and native HUD text colours are sRGB. This atlas is blended into
// the linear eye target before presentation encodes the final eye image.
BYTE stock_time_linear(BYTE value) {
    static const auto lut=[] {
        std::array<BYTE,256> table{};
        for(unsigned i=0;i<table.size();++i) {
            const float s=i/255.f;
            const float l=s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);
            table[i]=static_cast<BYTE>(std::lround(255.f*l));
        }
        return table;
    }();
    return lut[value];
}

constexpr int stock_mode_material_top = 6000;
constexpr int stock_mode_material_size = 256;
constexpr int stock_mode_material_layers = 4;
constexpr int stock_navigation_top = stock_mode_material_top +
    stock_mode_material_layers*stock_mode_material_size;
constexpr int stock_navigation_row = 80;
constexpr int stock_entry_top = stock_navigation_top + 4*stock_navigation_row;
constexpr int stock_intro_top = stock_entry_top + 3*192;
constexpr int stock_entry_choice_top = stock_intro_top + 112;
constexpr int stock_wish_offer_top = stock_entry_choice_top + 2*192;

struct StockTimeSkin {
    std::unique_ptr<Bitmap> atlas;
    bool high_resolution = false;
    bool matched_readouts = false;
    bool live_controls = false;
    bool filtered_puck = false;
    bool layered_walls = false;
    bool stock_puck_material = false;
    bool hd_live_controls = false;
    bool measured_mode_base = false;
    bool mode_material_layers = false;
    bool navigation_tabs = false;
    bool entry_controls = false;
    bool entry_choice_controls = false;
    bool wish_offer_controls = false;
    PrivateFontCollection fonts;
    std::unique_ptr<FontFamily> font;

    StockTimeSkin() {
        HMODULE module=nullptr;
        wchar_t path[MAX_PATH]{};
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&initialize_painter),&module))return;
        const DWORD length=GetModuleFileNameW(module,path,MAX_PATH);
        if(!length || length>=MAX_PATH)return;
        const auto file=std::filesystem::path(path).parent_path()/L"ts3vr-symbols"/L"time-controls.png";
        auto bitmap=std::make_unique<Bitmap>(file.c_str());
        if(bitmap->GetLastStatus()!=Ok)return;
        const int width=bitmap->GetWidth(), height=bitmap->GetHeight();
        wish_offer_controls = width==800 && height==stock_wish_offer_top+128;
        entry_choice_controls = wish_offer_controls || (width==800 && height==stock_wish_offer_top);
        entry_controls = entry_choice_controls || (width==800 && height==stock_entry_choice_top);
        navigation_tabs = entry_controls || (width==800 && height==stock_entry_top);
        mode_material_layers = navigation_tabs || (width==800 && height==stock_navigation_top);
        hd_live_controls = mode_material_layers || (width==800 && height==stock_mode_material_top);
        Color mode_sample;
        measured_mode_base=hd_live_controls &&
            bitmap->GetPixel(640,5360,&mode_sample)==Ok && mode_sample.GetA()==255;
        stock_puck_material = hd_live_controls || (width==800 && (height==4144 || height==3664));
        layered_walls = stock_puck_material || (width==800 && height==3504);
        filtered_puck = layered_walls || (width==800 && height==3024);
        live_controls = width==800 && (filtered_puck || height==2224 || height==2992);
        matched_readouts = live_controls || (width==800 && height==824);
        high_resolution = matched_readouts || (width==800 && height==836);
        if(!high_resolution && !(width==128 && height==256))return;
        Rect all(0,0,width,height);
        std::unique_ptr<Bitmap> linear(bitmap->Clone(all,PixelFormat32bppARGB));
        BitmapData bits{};
        if(!linear || linear->LockBits(&all,ImageLockModeRead | ImageLockModeWrite,PixelFormat32bppARGB,&bits)!=Ok)return;
        for(int y=0;y<all.Height;++y) {
            auto* p=static_cast<BYTE*>(bits.Scan0)+y*bits.Stride;
            for(int x=0;x<all.Width;++x,p+=4) {
                // Both readouts have a baked bevel. Reduce just the dark
                // inner gradient on funds, preserving the frame and lettering.
                if(matched_readouts && x>=406 && x<794 && y>=742 && y<764 && p[3]==255){
                    const float weight=.42f*std::clamp(float(std::min(x-406,793-x))/6.f,0.f,1.f);
                    for(unsigned ch=0;ch<3;++ch)p[ch]=BYTE(std::lround(p[ch]+(255-p[ch])*weight));
                }
                for(unsigned ch=0;ch<3;++ch)p[ch]=stock_time_linear(p[ch]);
            }
        }
        if(linear->UnlockBits(&bits)!=Ok)return;
        atlas=std::move(linear);
        const DWORD exe=GetModuleFileNameW(nullptr,path,MAX_PATH);
        if(!exe || exe>=MAX_PATH)return;
        const auto face=std::filesystem::path(path).parent_path()/L"Resources"/L"TrebuchetEAbold.ttf";
        if(fonts.AddFontFile(face.c_str())!=Ok)return;
        auto family=std::make_unique<FontFamily>();
        INT found=0;
        if(fonts.GetFamilies(1,family.get(),&found)==Ok && found==1)font=std::move(family);
    }
};

StockTimeSkin& stock_control_skin() {
    static StockTimeSkin skin;
    return skin;
}

bool paint_stock_time(Graphics& g,const HandUiPresentationItem& item,float height) {
    auto& skin=stock_control_skin();
    if(!skin.atlas)return false;
    const bool speed=item.id>=0x47E97A01 && item.id<=0x47E97A05;
    const bool clock=item.id==0x47E97A06;
    Rect source;
    if(speed) {
        const unsigned col=item.id-0x47E97A01;
        // The layout aliases all selected variants to its pressed image.
        const int row=item.selected || (item.enabled && item.pressed)?3:
                      !item.enabled?1:item.highlighted?2:0;
        if(skin.high_resolution)source=Rect(col*160,row*184,160,184);
        else source=Rect(col*24,row*26,col==0 || col==2?19:20,23);
    } else if(skin.matched_readouts)source=Rect(clock?0:400,736,400,88);
    else if(skin.high_resolution)source=clock?Rect(0,736,392,100):Rect(392,736,360,80);
    else source=clock?Rect(0,209,98,25):Rect(0,235,90,20);
    const float scale=std::min(256.f/source.Width,height/source.Height);
    const float width=source.Width*scale, draw_height=source.Height*scale;
    const RectF dest((256.f-width)*.5f,(height-draw_height)*.5f,width,draw_height);
    const auto state=g.Save();
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.DrawImage(skin.atlas.get(),dest,float(source.X),float(source.Y),
        float(source.Width),float(source.Height),UnitPixel);
    if(!speed && !item.caption.empty()) {
        // Time and funds come from the corresponding live Text widgets, including locale.
        FontFamily fallback(L"Segoe UI");
        const auto* family=skin.font?skin.font.get():&fallback;
        const INT style=family->IsStyleAvailable(FontStyleBold)?FontStyleBold:FontStyleRegular;
        // A shared em size keeps the two stock widgets equally legible. Fit long
        // localized values inside the visible face at the existing atlas resolution.
        const RectF face(dest.X+width*.065f, dest.Y+draw_height*.15f,
                         width*.87f, draw_height*.70f);
        const float em=draw_height*.55f;
        const INT length=static_cast<INT>(item.caption.size());
        const Color color=clock?Color(255,45,59,89):Color(255,11,36,110);
        SolidBrush ink(Color(255,stock_time_linear(color.GetR()),stock_time_linear(color.GetG()),stock_time_linear(color.GetB())));
        GraphicsPath outline;
        RectF bounds;
        if(outline.AddString(item.caption.c_str(),length,family,style,em,
                             PointF(0,0),StringFormat::GenericTypographic())==Ok &&
           outline.GetBounds(&bounds)==Ok && bounds.Width>0 && bounds.Height>0) {
            // Centre visible ink, including the section sign and day punctuation.
            // Scaling and positioning the outline together also preserves its aspect.
            const float scale=std::min({1.f,face.Width/bounds.Width,face.Height/bounds.Height});
            Matrix position(scale,0,0,scale,
                face.X+(face.Width-bounds.Width*scale)*.5f-bounds.X*scale,
                face.Y+(face.Height-bounds.Height*scale)*.5f-bounds.Y*scale);
            outline.Transform(&position);
            g.FillPath(&ink,&outline);
        } else {
            // Keep GDI+'s text fallback for families that cannot supply outlines.
            StringFormat format;
            format.SetAlignment(StringAlignmentCenter);
            format.SetLineAlignment(StringAlignmentCenter);
            format.SetFormatFlags(StringFormatFlagsNoWrap);
            Font measured(family,em,style,UnitPixel);
            float size=em;
            if(g.MeasureString(item.caption.c_str(),length,&measured,PointF(0,0),&format,&bounds)==Ok &&
               bounds.Width>face.Width)size*=face.Width/bounds.Width;
            Font font(family,size,style,UnitPixel);
            g.DrawString(item.caption.c_str(),length,&font,face,&format,&ink);
        }
    }
    g.Restore(state);
    return true;
}
