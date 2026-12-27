// Graphics-owner only. Optional presentation of the current original backbuffer.
// The source texture and two unmultisampled targets live only in the front end.
namespace {
using Microsoft::WRL::ComPtr;

#include "frontend_interior.inl"
#include "frontend_stock_theme.inl"
#include "frontend_palette_sampling.inl"

FrontendPaletteSampling frontend_app_palette;

struct FrontendRoom {
    RoomGeometry interior;
    bool source_was_loading=false;
    int last_phase=-1;
    ULONGLONG transition_start=0;
    float previous_menu=0, menu_mix=0;
    ComPtr<IDirect3DTexture9> source;
    ComPtr<IDirect3DSurface9> source_surface, eye[2];
    ComPtr<IDirect3DPixelShader9> shader;
    UINT width=0, height=0, eye_width[2]{}, eye_height[2]{};
    ULONGLONG entered=0, retry_after=0;
    UiPose anchor{};
    uint64_t generation=0, submitted_present=0;
    bool anchored=false, native_hands_logged=false;
    bool turn_armed=false;
    ULONGLONG turn_tick=0;
    ComPtr<IDirect3DSurface9> hand_depth;
    UINT depth_width=0,depth_height=0;
};
FrontendRoom frontend_room;
constexpr float frontend_panel_z=-2.55f;
constexpr float frontend_panel_y=.22f;
constexpr float frontend_panel_corner=.041f;

struct FrontendRay {
    float start[4]{};
    float direction[4]{};
};

FrontendRay locate_frontend_ray(const OpenXRInputSurface& panel,bool& hit,
    float u,float v,unsigned hand,const OpenXRControllerSnapshot& snapshot,bool show_hands) {
    FrontendRay result;
    if(!hit || hand>=2){hit=false;return result;}
    if(!snapshot.session_focused || !snapshot.sample_complete ||
       snapshot.reference_space_generation!=panel.reference_space_generation){
        hit=false;
        return result;
    }
    auto tracked=[](const OpenXRControllerPose& aim){
        return aim.action_active && aim.orientation_tracked && aim.position_tracked &&
            aim.orientation_valid && aim.position_valid;
    };
    const auto& aim=snapshot.hands[hand].aim;
    if(!tracked(aim)){hit=false;return result;}
    const auto inverse=ui_inverse(frontend_room.anchor.q);
    UiVec start{aim.position_x,aim.position_y,aim.position_z};
    if(show_hands)stock_hand_frontend_tip(snapshot,hand,start);
    const auto origin=ui_rotate(inverse,start-frontend_room.anchor.p);
    const UiVec end={(u-.5f)*panel.width,frontend_panel_y+(.5f-v)*panel.height,frontend_panel_z};
    const auto span=end-origin;
    const float length=ui_length(span);
    if(!std::isfinite(length) || length<.05f){hit=false;return result;}
    const auto direction=span*(1.f/length);
    result.start[0]=origin.x; result.start[1]=origin.y; result.start[2]=origin.z;
    result.start[3]=length;
    result.direction[0]=direction.x; result.direction[1]=direction.y; result.direction[2]=direction.z;
    result.direction[3]=god_ray_radius(god_scale_near);
    return result;
}

HRESULT prepare_frontend_resources(IDirect3DDevice9* device, const D3DSURFACE_DESC& desc,
    const OpenXREyeRenderView* views) {
    auto& room=frontend_room;
    if(!room.shader){
        if(!d3d_compile)return E_NOINTERFACE;
        static constexpr char shader[]=
#include "frontend_room_shader.inl"
        ;
        ComPtr<ID3DBlob> code,errors;
        auto hr=d3d_compile(shader,sizeof(shader)-1,"Sims front end",nullptr,nullptr,"main","ps_3_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&errors);
        if(FAILED(hr)){
            if(errors)Log::instance().write("frontend-room",static_cast<const char*>(errors->GetBufferPointer()));
            return hr;
        }
        hr=device->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()),&room.shader);
        if(FAILED(hr))return hr;
    }
    if(!room.source_surface || room.width!=desc.Width || room.height!=desc.Height){
        room.source.Reset();room.source_surface.Reset();room.source_was_loading=false;
        auto hr=device->CreateTexture(desc.Width,desc.Height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,
            D3DPOOL_DEFAULT,&room.source,nullptr);
        if(FAILED(hr))return hr;
        hr=room.source->GetSurfaceLevel(0,&room.source_surface);
        if(FAILED(hr))return hr;
        room.width=desc.Width;room.height=desc.Height;
    }
    for(unsigned i=0;i<2;++i){
        const UINT w=views[i].width,h=views[i].height;
        if(!room.eye[i] || room.eye_width[i]!=w || room.eye_height[i]!=h){
            room.eye[i].Reset();
            auto hr=device->CreateRenderTarget(w,h,D3DFMT_A8R8G8B8,D3DMULTISAMPLE_NONE,0,FALSE,&room.eye[i],nullptr);
            if(FAILED(hr))return hr;
            room.eye_width[i]=w;room.eye_height[i]=h;
        }
    }
    return S_OK;
}

void locate_frontend_panel(const OpenXREyeRenderView* views, OpenXRInputSurface& panel) {
    auto& room=frontend_room;
    const auto generation=openxr_session_get_reference_space_generation();
    if(!room.anchored || room.generation!=generation){
        UiVec midpoint{},forward{};
        for(unsigned i=0;i<2;++i){
            const auto& view=views[i];
            midpoint=midpoint+UiVec{view.position_x,view.position_y,view.position_z}*.5f;
            forward=forward+ui_rotate({view.orientation_x,view.orientation_y,view.orientation_z,view.orientation_w},{0,0,-1});
        }
        const float yaw=forward.x*forward.x+forward.z*forward.z>.00001f ? std::atan2(-forward.x,-forward.z) : 0.f;
        room.anchor={midpoint,ui_axis_rotation({0,1,0},yaw)};
        room.turn_armed=false;room.turn_tick=0;
        room.anchored=true;
        room.generation=generation;
        Log::instance().write("frontend-room","LOCAL anchor x="+std::to_string(midpoint.x)+" y="+
            std::to_string(midpoint.y)+" z="+std::to_string(midpoint.z)+" yaw="+std::to_string(yaw)+
            " generation="+std::to_string(generation));
    }
    // Rotate the room around the current eye midpoint, never the tracked poses.
    // A centred stick arms even while pointing. A deflection on the screen
    // stays consumed until neutral. When control passes from left to right,
    // wait for the right ray sample before deciding whether the stick can turn.
    OpenXRControllerSnapshot input{};
    const auto tick=GetTickCount64();
    const float dt=room.turn_tick?std::min(.05f,float(tick-room.turn_tick)*.001f):0.f;
    room.turn_tick=tick;
    float u=0,v=0;unsigned pointer_hand=0;
    const auto& right=input.hands[1];
    if(presenting_stock_loading || (room.source_was_loading && frontend_loading_available()) ||
       !openxr_session_get_latest_controller_snapshot(&input) || !input.session_focused ||
       !input.sample_complete || input.reference_space_generation!=generation ||
       !right.stick_active || !right.active || !right.aim.orientation_tracked ||
       right.trigger_pressed || input.hands[0].trigger_pressed)
        room.turn_armed=false;
    else if(std::abs(right.stick_x)<.2f && std::abs(right.stick_y)<.4f)room.turn_armed=true;
    else if(controller_input_adapter_frontend_pointer(u,v,&pointer_hand)){
        if(pointer_hand==1)room.turn_armed=false;
    }
    else if(room.turn_armed && std::abs(right.stick_x)>std::abs(right.stick_y) &&
            std::abs(right.stick_x)>(god_smooth_turn?.20f:.70f)){
        const float amount=god_smooth_turn?god_deadzone(right.stick_x)*float(god_turn_rate)*dt:
            std::copysign(float(god_snap_turn_degrees),right.stick_x);
        if(!god_smooth_turn)room.turn_armed=false;
        const auto rotation=ui_axis_rotation({0,1,0},amount*.01745329252f);
        const UiVec pivot{(views[0].position_x+views[1].position_x)*.5f,room.anchor.p.y,
                          (views[0].position_z+views[1].position_z)*.5f};
        room.anchor.p=pivot+ui_rotate(rotation,room.anchor.p-pivot);
        room.anchor.q=ui_mul(rotation,room.anchor.q);
    }
    const auto center=room.anchor.p+ui_rotate(room.anchor.q,{0,frontend_panel_y,frontend_panel_z});
    panel.position_x=center.x;
    panel.position_y=center.y;
    panel.position_z=center.z;
    panel.orientation_y=room.anchor.q.y;
    panel.orientation_w=room.anchor.q.w;
    panel.loading_screen=presenting_stock_loading;
}

HRESULT draw_frontend_room(IDirect3DDevice9* device,const OpenXREyeRenderView* views,
    OpenXRInputSurface& panel, IDirect3DSurface9** pair) {
    auto& room=frontend_room;
    ComPtr<IDirect3DSurface9> back;
    D3DSURFACE_DESC desc{};
    HRESULT hr=device->GetBackBuffer(0,0,D3DBACKBUFFER_TYPE_MONO,&back);
    if(FAILED(hr))return hr;
    hr=back->GetDesc(&desc);
    if(FAILED(hr)||!desc.Width||!desc.Height)return E_FAIL;
    load_room_geometry(device,room.interior);
    hr=prepare_frontend_resources(device,desc,views);
    if(FAILED(hr))return hr;
    const bool retain_loading=frontend_loading_available() && room.source_was_loading;
    if(!retain_loading){
        hr=device->StretchRect(back.Get(),nullptr,room.source_surface.Get(),nullptr,D3DTEXF_NONE);
        if(FAILED(hr))return hr;
        room.source_was_loading=presenting_stock_loading;
    }
    const auto now=GetTickCount64();
    const auto present=presents.load();
    const bool current_ui=stock_ui_surface_texture && stock_ui_surface_frame+1==present && stock_ui_surface_draws_frame;
    const bool loading=presenting_stock_loading;
    const bool menu=frontend_menu_owner && !loading && (current_ui || room.last_phase==2);
    const int phase=menu?2:loading?1:0;
    const auto stock_layout=stock_app_layout_tick.load();
    const bool prime=stock_layout!=0&&now>=stock_layout+350&&now-stock_layout<30000;
    const bool observe=prime && !menu && !loading && !retain_loading;
    static std::uint32_t product_mask=0;
    if(!product_mask){
        product_mask=stock_startup_product_mask();
        if(product_mask)start_result("startup-product-mask",static_cast<int>(product_mask));
    }
    const auto palette=frontend_app_palette.update(device,room.source_surface.Get(),product_mask,observe,prime,now);
    ScopedEyeDeviceState<IDirect3DDevice9> state(device);
    if(!state.valid())return E_FAIL;
    ComPtr<IDirect3DSurface9> saved[4], depth;
    hr=device->GetRenderTarget(0,&saved[0]);
    if(FAILED(hr))return hr;
    for(DWORD i=1;i<4;++i)device->GetRenderTarget(i,&saved[i]);
    device->GetDepthStencilSurface(&depth);
    D3DVIEWPORT9 viewport{};
    hr=device->GetViewport(&viewport);
    if(FAILED(hr))return hr;
    const auto size=panel.mode==OpenXRInputSurfaceMode::None?FrontendPanelSize{}:
        frontend_panel_size(desc.Width,desc.Height);
    panel.width=size.width;
    panel.height=size.height;
    panel.corner_radius=frontend_panel_corner;
    const float progress=room.entered?std::min(1.f,float(now-room.entered)/220.f):0.f;
    const float geometry[]={size.width,size.height,frontend_panel_z,progress*progress*(3.f-2.f*progress)};
    for(DWORD i=1;i<4;++i)if(saved[i])device->SetRenderTarget(i,nullptr);
    hr=device->SetDepthStencilSurface(nullptr);
    if(SUCCEEDED(hr))hr=device->BeginScene();
    if(SUCCEEDED(hr)){
        original_set_vertex_shader(device,nullptr);
        device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1);
        hr=device->SetPixelShader(room.shader.Get());
        device->SetRenderState(D3DRS_ZENABLE,FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
        device->SetRenderState(D3DRS_STENCILENABLE,FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
        device->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
        device->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);
        device->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
        device->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
        device->SetRenderState(D3DRS_COLORWRITEENABLE,15);
        device->SetRenderState(D3DRS_SRGBWRITEENABLE,FALSE);
        device->SetRenderState(D3DRS_CLIPPLANEENABLE,0);
        device->SetTexture(0,room.source.Get());
        float u=0,v=0;
        unsigned hand=controller_input_adapter_frontend_ray_hand();
        const bool puzzle=loading && stock_interactive_loading.load();
        panel.frontend_interactive=panel.width>0 && (menu||puzzle);
        panel.frontend_back=panel.width>0 && menu;
        bool hit=panel.frontend_interactive && controller_input_adapter_frontend_pointer(u,v,&hand);
        OpenXRControllerSnapshot hands{};
        const bool tracked_snapshot=openxr_session_get_latest_controller_snapshot(&hands) &&
            hands.sample_complete && hands.session_focused &&
            hands.reference_space_generation==panel.reference_space_generation;
        const bool show_hands=hand_ui_candidate && tracked_snapshot;
        const auto ray=locate_frontend_ray(panel,hit,u,v,hand,hands,show_hands);
        const float mark[]={u,v,hit?.003f/panel.width:0.f,hit?.003f/panel.height:0.f};
        if(phase!=room.last_phase){
            room.previous_menu=room.menu_mix;
            room.transition_start=now;
            room.last_phase=phase;
            Log::instance().write("frontend-interior","native presentation phase="+std::to_string(phase)+
                " complete native panel");
        }
        const float settings[]={frontend_panel_corner,frontend_panel_y,
            phase==2?0.f:phase==1||retain_loading?1.f:.55f,0.f};
        float highlight[4]{};
        if(menu && hit)stock_frontend_rollover(highlight,float(desc.Width),float(desc.Height),u,v);
        device->SetPixelShaderConstantF(14,highlight,1);
        device->SetPixelShaderConstantF(5,settings,1);
        device->SetPixelShaderConstantF(7,ray.start,1);
        device->SetPixelShaderConstantF(8,ray.direction,1);
        const auto lighting=frontend_floor_lighting(float(now-room.transition_start)*.001f,
            room.entered?float(now-room.entered)*.001f:0.f);
        device->SetPixelShaderConstantF(9,lighting.sweep,1);
        device->SetPixelShaderConstantF(10,lighting.clouds,1);
        for(unsigned band=0;band<3;++band)device->SetPixelShaderConstantF(11+band,palette[band].data(),1);
        const float u_time=std::min(1.f,float(now-room.transition_start)/320.f);
        const float ease=u_time*u_time*(3-2*u_time);
        room.menu_mix=room.previous_menu+((menu?1.f:0.f)-room.previous_menu)*ease;

        for(unsigned i=0;i<4;++i){
            device->SetSamplerState(i,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
            device->SetSamplerState(i,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
            device->SetSamplerState(i,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
            device->SetSamplerState(i,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
            device->SetSamplerState(i,D3DSAMP_MIPFILTER,D3DTEXF_NONE);
            device->SetSamplerState(i,D3DSAMP_SRGBTEXTURE,0);
        }
        // Use the same angle for both eyes even when a frame spans several milliseconds.
        unsigned native_hand_eyes=0;
        const float angle=float(now%60000)*(6.283185307f/60000.f);
        const float gem[]={frontend_panel_y+size.height*.5f+.28f,frontend_panel_z,std::cos(angle),std::sin(angle)};
        for(unsigned i=0;i<2 && SUCCEEDED(hr);++i){
            const auto& eye=views[i];
            const auto inverse=ui_inverse(room.anchor.q);
            const auto position=ui_rotate(inverse,UiVec{eye.position_x,eye.position_y,eye.position_z}-room.anchor.p);
            const auto rotation=ui_mul(inverse,{eye.orientation_x,eye.orientation_y,eye.orientation_z,eye.orientation_w});
            const float constants[12]={position.x,position.y,position.z,0,
                rotation.x,rotation.y,rotation.z,rotation.w,
                std::tan(eye.angle_left),std::tan(eye.angle_right),std::tan(eye.angle_up),std::tan(eye.angle_down)};
            const D3DVIEWPORT9 vp{0,0,UINT(eye.width),UINT(eye.height),0,1};
            const bool interior=panel.width>0 && draw_room_geometry(device,room.interior,vp,constants,gem);
            device->SetDepthStencilSurface(nullptr);
            hr=device->SetRenderTarget(0,room.eye[i].Get());
            if(FAILED(hr))break;
            device->SetTexture(0,room.source.Get());
            device->SetTexture(3,room.interior.motifs.Get());
            device->SetPixelShaderConstantF(4,mark,1);
            device->SetTexture(1,interior?room.interior.color.Get():nullptr);
            const float light[]={room.menu_mix,interior?1.f:0.f,room.interior.motifs?1.f:0.f,gem[1]};
            device->SetPixelShaderConstantF(6,light,1);
            device->SetPixelShaderConstantF(3,geometry,1);
            original_set_vertex_shader(device,nullptr);
            device->SetFVF(D3DFVF_XYZRHW|D3DFVF_TEX1);
            device->SetRenderState(D3DRS_ZENABLE,FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
            hr=device->SetPixelShader(room.shader.Get());
            if(SUCCEEDED(hr))hr=device->SetPixelShaderConstantF(0,constants,3);
            if(SUCCEEDED(hr))hr=device->SetViewport(&vp);
            struct Vertex{float x,y,z,rhw,u,v;};
            const float right=eye.width-.5f,bottom=eye.height-.5f;
            const Vertex quad[]={{-.5f,-.5f,0,1,0,0},{right,-.5f,0,1,1,0},
                {-.5f,bottom,0,1,0,1},{right,bottom,0,1,1,1}};
            if(SUCCEEDED(hr))hr=original_draw_primitive_up(device,D3DPT_TRIANGLESTRIP,2,quad,sizeof(Vertex));
            if(SUCCEEDED(hr) && show_hands){
                device->SetRenderState(D3DRS_LIGHTING,FALSE);
                device->SetRenderState(D3DRS_FOGENABLE,FALSE);
                device->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
                // A colour-only painter sort fails on intersecting fingers. Use an
            // isolated depth surface per resolution, cleared between the two eyes.
            if(room.depth_width!=vp.Width || room.depth_height!=vp.Height){
                room.hand_depth.Reset();room.depth_width=vp.Width;room.depth_height=vp.Height;
                device->CreateDepthStencilSurface(vp.Width,vp.Height,D3DFMT_D24S8,
                    D3DMULTISAMPLE_NONE,0,TRUE,&room.hand_depth,nullptr);
            }
            if(room.hand_depth && SUCCEEDED(device->SetDepthStencilSurface(room.hand_depth.Get())) &&
               SUCCEEDED(device->Clear(0,nullptr,D3DCLEAR_ZBUFFER,0,1.f,0))){
                device->SetRenderState(D3DRS_ZENABLE,D3DZB_TRUE);
                device->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);
                device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
                device->SetRenderState(D3DRS_DEPTHBIAS,0);
                device->SetRenderState(D3DRS_SLOPESCALEDEPTHBIAS,0);
            }
            if(draw_stock_hands(device,eye,hands,vp.Width,vp.Height,stock_god_hand_scale,false))native_hand_eyes|=1u<<i;
            device->SetDepthStencilSurface(nullptr);
            device->SetRenderState(D3DRS_ZENABLE,FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE,FALSE);
            }

        }
        if(native_hand_eyes==3&&!room.native_hands_logged){
            room.native_hands_logged=true;
            Log::instance().write("frontend-room","native Stock hand mesh rendered in both eyes");
        }
        const HRESULT end=original_end_scene(device);
        if(SUCCEEDED(hr))hr=end;
    }
    for(DWORD i=0;i<4;++i)if(saved[i])device->SetRenderTarget(i,saved[i].Get());
    device->SetDepthStencilSurface(depth.Get());
    const auto restored=state.restore();
    device->SetViewport(&viewport);
    if(FAILED(hr))return hr;
    if(FAILED(restored))return restored;
    pair[0]=room.eye[0].Get();pair[1]=room.eye[1].Get();
    if(!room.entered){
        room.entered=now;
        Log::instance().write("frontend-room","first original backbuffer in LOCAL stereo source="+
            std::to_string(desc.Width)+"x"+std::to_string(desc.Height)+" eye="+
            std::to_string(views[0].width)+"x"+std::to_string(views[0].height));
    }
    return S_OK;
}
} // namespace

bool render_frontend_room(IDirect3DDevice9* device,const OpenXREyeRenderView* views,
    OpenXRInputSurface& panel,IDirect3DSurface9** pair){
    if(!device || !views || !original_end_scene || !original_draw_primitive_up || !original_set_vertex_shader ||
        (stereo_spatial_gameplay_latched && !presenting_stock_loading && !frontend_loading_available() && stock_presentation_state!=StockWorldPresentation::Frontend &&
         stock_presentation_state!=StockWorldPresentation::PlayFlow))return false;
    locate_frontend_panel(views,panel);
    panel.reference_space_generation=frontend_room.generation;
    panel.mode=stock_presentation_state==StockWorldPresentation::PlayFlow && !presenting_stock_loading && !frontend_loading_available()
        ? OpenXRInputSurfaceMode::None : OpenXRInputSurfaceMode::LocalQuad;
    if(GetTickCount64()<frontend_room.retry_after)return false;
    const auto hr=draw_frontend_room(device,views,panel,pair);
    if(FAILED(hr)){
        frontend_room.retry_after=GetTickCount64()+5000;
        Log::instance().write("frontend-room","original quad fallback hr="+std::to_string(hr));
    }
    return SUCCEEDED(hr);
}

void frontend_room_submitted(){
    frontend_room.submitted_present=presents.load();
}

bool capture_frontend_eyes(const std::filesystem::path& directory,const std::wstring& name){ return false; 
}

void suspend_frontend_room(){
    auto& room=frontend_room;
    room.source.Reset();room.source_surface.Reset();
    for(auto& eye:room.eye)eye.Reset();
    room.source_was_loading=false;
    room.hand_depth.Reset();room.depth_width=0;room.depth_height=0;room.turn_tick=0;room.turn_armed=false;
    room.interior.target.Reset();room.interior.depth.Reset();room.interior.color.Reset();
    room.entered=0;
    room.last_phase=-1;
    room.submitted_present=0;
    frontend_app_palette.release_device();
}

void release_frontend_room(){
    frontend_room={};
    frontend_app_palette.release_device();
}
