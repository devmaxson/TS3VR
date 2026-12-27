// The Live button's Stock halo response, fitted in the same linear space as
// the mode atlas. Apply it to the Navigation icon or the current Stock bust.
constexpr int category_halo_size=96;
constexpr float category_halo_fractions[]{.021f,.055f,.112f,.205f};
constexpr float category_halo_tint_base[]{.0500f,.0638f,.1297f};
constexpr float category_halo_response[2][4][3]{
    {{.0241f,.0209f,.0627f},{.0712f,.0967f,.2201f},{.0051f,.0064f,.0164f},{0,0,0}},
    {{.3081f,.4208f,.0189f},{.1701f,.2269f,.0899f},{0,0,0},{.3922f,.5421f,1.7861f}}
};

std::vector<float> blur_category_mask(const std::vector<float>& mask,float sigma) {
    constexpr int size=category_halo_size;
    const int radius=std::max(1,int(std::ceil(3*sigma)));
    std::vector<float> kernel(2*radius+1);
    float total=0;
    for(int k=-radius;k<=radius;++k) {
        const float distance=k/sigma;
        total+=kernel[k+radius]=std::exp(-.5f*distance*distance);
    }
    for(auto& weight:kernel)weight/=total;
    std::vector<float> horizontal(size*size),result(size*size);
    for(int y=0;y<size;++y)for(int x=0;x<size;++x)
        for(int k=std::max(-radius,-x);k<=std::min(radius,size-1-x);++k)
            horizontal[y*size+x]+=kernel[k+radius]*mask[y*size+x+k];
    for(int y=0;y<size;++y)for(int x=0;x<size;++x)
        for(int k=std::max(-radius,-y);k<=std::min(radius,size-1-y);++k)
            result[y*size+x]+=kernel[k+radius]*horizontal[(y+k)*size+x];
    return result;
}

template<class Paint>
std::unique_ptr<Bitmap> make_category_halo(bool focused,Paint draw_glyph) {
    constexpr int size=category_halo_size;
    auto bitmap=std::make_unique<Bitmap>(size,size,PixelFormat32bppARGB);
    {
        Graphics g(bitmap.get());
        g.Clear(Color(0,0,0,0));
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        draw_glyph(g);
    }
    BitmapData pixels{};
    const Rect all(0,0,size,size);
    if(bitmap->LockBits(&all,ImageLockModeRead | ImageLockModeWrite,PixelFormat32bppARGB,&pixels)!=Ok)
        return {};
    std::vector<float> mask(size*size);
    int left=size,top=size,right=-1,bottom=-1;
    for(int y=0;y<size;++y) {
        const auto* row=static_cast<const BYTE*>(pixels.Scan0)+y*pixels.Stride;
        for(int x=0;x<size;++x) {
            const auto alpha=row[x*4+3];
            mask[y*size+x]=alpha/255.f;
            if(alpha>=128) {
                left=std::min(left,x);top=std::min(top,y);
                right=std::max(right,x);bottom=std::max(bottom,y);
            }
        }
    }
    const int extent=std::max(right-left,bottom-top)+1;
    if(extent<=0){bitmap->UnlockBits(&pixels);return {};}

    std::vector<std::array<float,3>> light(size*size);
    const auto& response=category_halo_response[focused?1:0];
    for(unsigned band=0;band<std::size(category_halo_fractions);++band) {
        if(response[band][0]==0 && response[band][1]==0 && response[band][2]==0)continue;
        const auto blur=blur_category_mask(mask,extent*category_halo_fractions[band]);
        for(size_t i=0;i<light.size();++i)
            for(unsigned c=0;c<3;++c)light[i][c]+=blur[i]*response[band][c];
    }
    const auto code=[](float v){return BYTE(std::lround(255*std::clamp(v,0.f,1.f)));};
    for(int y=0;y<size;++y) {
        auto* row=static_cast<BYTE*>(pixels.Scan0)+y*pixels.Stride;
        for(int x=0;x<size;++x) {
            const auto& rgb=light[y*size+x];
            float opacity=0;
            for(unsigned c=0;c<3;++c)
                opacity=std::max(opacity,rgb[c]/(1-category_halo_tint_base[c]));
            row[4*x+3]=code(opacity);
            for(unsigned c=0;c<3;++c)
                row[4*x+2-c]=code(category_halo_tint_base[c]+rgb[c]/std::max(opacity,1e-6f));
        }
    }
    return bitmap->UnlockBits(&pixels)==Ok ? std::move(bitmap) : nullptr;
}

void draw_category_halo(Graphics& g,uint32_t id,RectF glyph,PuckFace appearance,
                        const std::shared_ptr<const HandUiImagePixels>& portrait) {
    if(appearance!=PuckFace::Hover && appearance!=PuckFace::Selected)return;
    static std::array<std::unique_ptr<Bitmap>,16> icons;
    static std::array<std::unique_ptr<Bitmap>,2> portraits;
    static std::weak_ptr<const HandUiImagePixels> portrait_key;
    if(portrait && portrait_key.lock()!=portrait) {
        portraits={};
        portrait_key=portrait;
    }
    const bool focused=appearance==PuckFace::Selected;
    const auto index=id-0x1BA48C01u;
    if(index>=8)return;
    auto& halo=portrait?portraits[focused]:icons[index*2+focused];
    const float diameter=std::max(glyph.Width,glyph.Height)*2.f;
    const float center_x=glyph.X+glyph.Width*.5f,center_y=glyph.Y+glyph.Height*.5f;
    if(!halo) {
        const float scale=category_halo_size/diameter;
        const float w=glyph.Width*scale,h=glyph.Height*scale;
        const RectF mask((category_halo_size-w)*.5f,(category_halo_size-h)*.5f,w,h);
        halo=make_category_halo(focused,[&](Graphics& canvas) {
            if(portrait)live_portrait(canvas,*portrait,mask,true);
            else paint_category_glyph(canvas,id,mask,PuckFace::Selected);
        });
    }
    if(halo)g.DrawImage(halo.get(),RectF(center_x-diameter*.5f,center_y-diameter*.5f,diameter,diameter));
}
