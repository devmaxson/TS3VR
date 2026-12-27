// Included after SpatialPieVertex, inside the renderer namespace.
struct UiBlendMaterial {
    IDirect3DPixelShader9* shader=nullptr;
    IDirect3DBaseTexture9* textures[13]{};
    unsigned texture_count=4;
    std::array<float,268> constants{};
    DWORD depth_test=D3DCMP_LESSEQUAL;
    DWORD blend=TRUE,src=D3DBLEND_SRCALPHA,dst=D3DBLEND_INVSRCALPHA;
    DWORD color_op=D3DTOP_SELECTARG1,color_arg=D3DTA_DIFFUSE;
    DWORD alpha_op=D3DTOP_SELECTARG1,alpha_arg=D3DTA_DIFFUSE;
    bool same(const UiBlendMaterial& b)const{
        return depth_test==b.depth_test&&shader==b.shader&&texture_count==b.texture_count&&std::equal(textures,textures+texture_count,b.textures)&&
            constants==b.constants&&blend==b.blend&&src==b.src&&dst==b.dst&&color_op==b.color_op&&
            color_arg==b.color_arg&&alpha_op==b.alpha_op&&alpha_arg==b.alpha_arg;
    }
    void release(){if(shader)shader->Release();for(auto* t:textures)if(t)t->Release();}
    void apply(IDirect3DDevice9* d)const{
        d->SetRenderState(D3DRS_ZFUNC,depth_test);
        d->SetPixelShader(shader);
        for(unsigned i=0;i<texture_count;++i)d->SetTexture(i,textures[i]);
        // The extra marker samplers are replayed after the draw's state block
        // has restored the game's sampler settings.
        for(unsigned i=4;i<texture_count;++i){
            d->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
            d->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
            d->SetSamplerState(i,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
            d->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,FALSE);
            d->SetSamplerState(i,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
            d->SetSamplerState(i,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
        }
        if(shader)d->SetPixelShaderConstantF(0,constants.data(),67);
        d->SetRenderState(D3DRS_ALPHABLENDENABLE,blend);d->SetRenderState(D3DRS_SRCBLEND,src);d->SetRenderState(D3DRS_DESTBLEND,dst);
        d->SetTextureStageState(0,D3DTSS_COLOROP,color_op);d->SetTextureStageState(0,D3DTSS_COLORARG1,color_arg);
        d->SetTextureStageState(0,D3DTSS_ALPHAOP,alpha_op);d->SetTextureStageState(0,D3DTSS_ALPHAARG1,alpha_arg);
    }
};
bool ui_blend_recording=false;
unsigned ui_blend_eye=0;
OpenXREyeRenderView ui_blend_views[2]{};
std::vector<UiBlendMaterial> ui_blend_materials;
std::vector<UiBlendPolygon> ui_blend_polygons[2];
IDirect3DSurface9* ui_blend_preview_base[2]{};
bool ui_blend_preview=false;
IDirect3DStateBlock9* ui_blend_restore_state=nullptr;

void release_ui_blend_resources(){
    ui_blend_recording=false;
    for(auto& m:ui_blend_materials)m.release();ui_blend_materials.clear();
    for(auto& p:ui_blend_polygons)p.clear();
    for(auto*& s:ui_blend_preview_base){if(s)s->Release();s=nullptr;}
    if(ui_blend_restore_state)ui_blend_restore_state->Release();ui_blend_restore_state=nullptr;
}

void ui_blend_begin(IDirect3DDevice9* device,const OpenXREyeRenderView views[2]){
    for(auto& m:ui_blend_materials)m.release();ui_blend_materials.clear();
    for(auto& p:ui_blend_polygons)p.clear();
    // Reserve the restore object before deferring any draw. Failure leaves the
    // original immediate renderer available instead of dropping every panel.
    if(!ui_blend_restore_state&&FAILED(device->CreateStateBlock(D3DSBT_ALL,&ui_blend_restore_state)))return;
    if(!ui_blend_restore_state)return;
    std::copy_n(views,2,ui_blend_views);ui_blend_recording=true;
    ui_blend_preview=!ui_hand_stage_capture_name.empty()&&ui_hand_stage_capture_present==presents.load();
    if(ui_blend_preview)for(unsigned eye=0;eye<2;++eye){
        D3DSURFACE_DESC desc{};stereo_color_surfaces[eye]->GetDesc(&desc);
        if(ui_blend_preview_base[eye]){D3DSURFACE_DESC old{};ui_blend_preview_base[eye]->GetDesc(&old);
            if(old.Width!=desc.Width||old.Height!=desc.Height||old.Format!=desc.Format){ui_blend_preview_base[eye]->Release();ui_blend_preview_base[eye]=nullptr;}}
        if(!ui_blend_preview_base[eye])device->CreateRenderTarget(desc.Width,desc.Height,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&ui_blend_preview_base[eye],nullptr);
        if(ui_blend_preview_base[eye])device->StretchRect(stereo_color_surfaces[eye],nullptr,ui_blend_preview_base[eye],nullptr,D3DTEXF_NONE);
        else ui_blend_preview=false;
    }
}
HRESULT draw_translucent_ui(IDirect3DDevice9* device,D3DPRIMITIVETYPE type,UINT primitives,const void* data,UINT stride,unsigned texture_count=4){
    if(!ui_blend_recording||stride!=sizeof(SpatialPieVertex))return original_draw_primitive_up(device,type,primitives,data,stride);
    PanelCost cost(PanelCostId::BlendRecord);
    UiBlendMaterial material;device->GetPixelShader(&material.shader);
    if(material.shader && material.shader==spatial_pie_difference_shader)
        device->GetRenderState(D3DRS_ZFUNC,&material.depth_test);
    material.texture_count=std::min(texture_count,unsigned(std::size(material.textures)));
    for(unsigned i=0;i<material.texture_count;++i)device->GetTexture(i,&material.textures[i]);
    if(material.shader)device->GetPixelShaderConstantF(0,material.constants.data(),67);
    device->GetRenderState(D3DRS_ALPHABLENDENABLE,&material.blend);device->GetRenderState(D3DRS_SRCBLEND,&material.src);device->GetRenderState(D3DRS_DESTBLEND,&material.dst);
    device->GetTextureStageState(0,D3DTSS_COLOROP,&material.color_op);device->GetTextureStageState(0,D3DTSS_COLORARG1,&material.color_arg);
    device->GetTextureStageState(0,D3DTSS_ALPHAOP,&material.alpha_op);device->GetTextureStageState(0,D3DTSS_ALPHAARG1,&material.alpha_arg);
    auto it=std::find_if(ui_blend_materials.begin(),ui_blend_materials.end(),[&](const auto& m){return m.same(material);});
    unsigned index=unsigned(it-ui_blend_materials.begin());
    if(it==ui_blend_materials.end())ui_blend_materials.push_back(material);else material.release();
    const auto& eye=ui_blend_views[ui_blend_eye];const double l=std::tan(eye.angle_left),r=std::tan(eye.angle_right),u=std::tan(eye.angle_up),d=std::tan(eye.angle_down);
    const auto vertex=[&](unsigned i){const auto& v=static_cast<const SpatialPieVertex*>(data)[i];const double depth=1.0/v.rhw;
        UiBlendVertex out{((v.x+.5)/stereo_width*(r-l)+l)*depth,(u-(v.y+.5)/stereo_height*(u-d))*depth,-depth,v.u,v.v};
        for(unsigned c=0;c<4;++c)out.color[c]=double((v.color>>(c*8))&255);return out;};
    for(unsigned i=0;i<primitives;++i){const unsigned a=type==D3DPT_TRIANGLELIST?i*3:i;
        UiBlendPolygon p;p.material=index;
        p.vertices=type==D3DPT_TRIANGLEFAN?std::vector<UiBlendVertex>{vertex(0),vertex(i+1),vertex(i+2)}:
            std::vector<UiBlendVertex>{vertex(a),vertex(a+1),vertex(a+2)};
        ui_blend_polygons[ui_blend_eye].push_back(std::move(p));}
    // Adjacent native diagnostic stages stay observable, but never write UI Z.
    // Final product composition restores the opaque base before ordered replay.
    if(ui_blend_preview){device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);return original_draw_primitive_up(device,type,primitives,data,stride);}
    return S_OK;
}
bool ui_blend_replay(IDirect3DDevice9* device,unsigned eye){
    const auto& view=ui_blend_views[eye];const double l=std::tan(view.angle_left),r=std::tan(view.angle_right),u=std::tan(view.angle_up),d=std::tan(view.angle_down);
    unsigned material=~0u;
    bool success=true;
    // Keep the BSP traversal order. Combine adjacent triangles only when
    // they already share the same recorded material and the same eye.
    std::vector<SpatialPieVertex> triangles;
    const auto flush=[&] {
        if(triangles.empty())return;
        const HRESULT result=original_draw_primitive_up(device,D3DPT_TRIANGLELIST,
            UINT(triangles.size()/3),triangles.data(),sizeof(SpatialPieVertex));
        success=SUCCEEDED(result)&&success;
        triangles.clear();
    };
    const auto project=[&](const UiBlendVertex& v) {
        DWORD color=0;
        for(unsigned c=0;c<4;++c)
            color|=DWORD(std::clamp(std::lround(v.color[c]),0l,255l))<<(c*8);
        return SpatialPieVertex{float((v.x/-v.z-l)/(r-l)*stereo_width-.5),
            float((u-v.y/-v.z)/(u-d)*stereo_height-.5),hand_ui_depth(float(-v.z)),
            float(1/-v.z),color,float(v.u),float(v.v)};
    };
    const auto draw=[&](const UiBlendPolygon& p) {
        if(p.vertices.size()<3)return;
        if(material!=p.material){
            flush();
            material=p.material;
            ui_blend_materials[material].apply(device);
        }
        // Same winding and diagonals as the original triangle fan, also
        // for polygons split by another surface.
        const auto first=project(p.vertices[0]);
        auto previous=project(p.vertices[1]);
        for(size_t i=2;i<p.vertices.size();++i){
            if(triangles.size()>=3*1024)flush();
            triangles.push_back(first);
            triangles.push_back(previous);
            previous=project(p.vertices[i]);
            triangles.push_back(previous);
        }
    };
    UiBlendTree tree;bool built=false;{PanelCost cost(PanelCostId::BlendTree);built=tree.build(ui_blend_polygons[eye]);}
    PanelCost draw_cost(PanelCostId::BlendDraw);
    if(built)tree.draw(draw);
    else {
        // Bounded fail-open fallback, visible in evidence; never lose UI/input.
        static unsigned warnings=0;if(warnings++<4)Log::instance().write("ui-composition","polygon split budget exceeded: inputs="+std::to_string(ui_blend_polygons[eye].size())+" fragments="+std::to_string(tree.fragment_count())+" nodes="+std::to_string(tree.node_count())+"; conservative depth order fallback");
        auto sorted=ui_blend_polygons[eye];std::stable_sort(sorted.begin(),sorted.end(),[](const auto& a,const auto& b){
            double x=0,y=0;for(const auto& v:a.vertices)x+=v.z;for(const auto& v:b.vertices)y+=v.z;return x/a.vertices.size()<y/b.vertices.size();});
        for(const auto& p:sorted)draw(p);
    }
    flush();
    return success;
}

void ui_blend_order_probe(IDirect3DDevice9* device,unsigned eye){  
}
void ui_blend_finish(IDirect3DDevice9* device){PanelCost cost(PanelCostId::BlendFinish);
    ui_blend_recording=false;
    auto* state=ui_blend_restore_state;state->Capture();
    IDirect3DSurface9 *target=nullptr,*depth=nullptr;device->GetRenderTarget(0,&target);device->GetDepthStencilSurface(&depth);
    device->SetVertexShader(nullptr);device->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
    device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);device->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);device->SetRenderState(D3DRS_COLORWRITEENABLE,0xf);
    device->SetRenderState(D3DRS_FOGENABLE,FALSE);device->SetRenderState(D3DRS_LIGHTING,FALSE);device->SetRenderState(D3DRS_STENCILENABLE,FALSE);device->SetRenderState(D3DRS_CLIPPLANEENABLE,0);
    device->SetRenderState(D3DRS_DEPTHBIAS,0);device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS,0);
    device->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);device->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    for(unsigned sampler=0;sampler<3;++sampler){device->SetSamplerState(sampler,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);device->SetSamplerState(sampler,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);device->SetSamplerState(sampler,D3DSAMP_MIPFILTER,D3DTEXF_NONE);device->SetSamplerState(sampler,D3DSAMP_SRGBTEXTURE,FALSE);device->SetSamplerState(sampler,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);device->SetSamplerState(sampler,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);}
    for(unsigned eye=0;eye<2;++eye){device->SetRenderTarget(0,stereo_color_surfaces[eye]);D3DVIEWPORT9 viewport{0,0,stereo_width,stereo_height,0,1};device->SetViewport(&viewport);
        const bool bound=bind_personal_depth(device,eye);ui_blend_order_probe(device,eye);device->SetRenderState(D3DRS_ZENABLE,bound?D3DZB_TRUE:D3DZB_FALSE);
        if(ui_blend_preview&&ui_blend_preview_base[eye])device->StretchRect(ui_blend_preview_base[eye],nullptr,stereo_color_surfaces[eye],nullptr,D3DTEXF_NONE);
        ui_blend_replay(device,eye);
    }
    if(target)device->SetRenderTarget(0,target);device->SetDepthStencilSurface(depth);state->Apply();if(target)target->Release();if(depth)depth->Release();
    for(auto& m:ui_blend_materials)m.release();ui_blend_materials.clear();
}
