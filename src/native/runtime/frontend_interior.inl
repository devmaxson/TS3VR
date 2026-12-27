// The only solid above the floor is the installed game's faceted PlumbBob.
struct RoomGeometry {
    ComPtr<IDirect3DTexture9> motifs, color;
    ComPtr<IDirect3DSurface9> target, depth;
    ComPtr<IDirect3DVertexBuffer9> vertices;
    ComPtr<IDirect3DVertexShader9> vertex;
    ComPtr<IDirect3DPixelShader9> pixel;
    bool attempted=false;
    UINT width=0, height=0, triangles=0;
};
static constexpr char gem_shaders[]=R"HLSL(
#ifdef GEM_VERTEX
float4 eye:register(c0), orientation:register(c1), fov:register(c2), gem:register(c3);
struct Vertex {float3 p:POSITION; float3 n:NORMAL;};
struct Varying {float4 p:POSITION; float3 n:TEXCOORD0; float3 toEye:TEXCOORD1;};
float3 turn(float3 p) {
    return float3(gem.z*p.x+gem.w*p.z,p.y,gem.z*p.z-gem.w*p.x);
}
Varying main(Vertex v) {
    Varying o;
    float3 p=turn(v.p)*.86+float3(0,gem.x,gem.y)-eye.xyz;
    o.toEye=-p;
    float3 t=2*cross(-orientation.xyz,p);
    p+=orientation.w*t+cross(-orientation.xyz,t);
    float h=-p.z;
    o.p=float4((2*p.x-(fov.x+fov.y)*h)/(fov.y-fov.x),
               (2*p.y-(fov.z+fov.w)*h)/(fov.z-fov.w),(h-.025)*40/(40-.025),h);
    o.n=turn(v.n); return o;
}
#else
// The installed MODL's Plumbob MATD supplies the gloss, Fresnel offset and
// refraction strength. The frontend has its own environment and light sources.
float4 surfaceSide:register(c4);
float4 main(float3 normal:TEXCOORD0,float3 toEye:TEXCOORD1):COLOR0 {
    float3 n=normalize(normal),v=normalize(toEye);
    float facing=dot(n,v);
    clip(lerp(-facing,facing,surfaceSide.x));
    n*=lerp(-1,1,surfaceSide.x);
    float ndv=abs(facing);
    float fresnel=.30+.70*pow(1-ndv,4);
    float3 refracted=refract(-v,n,1/1.49);
    float3 transmitted=normalize(lerp(-v,refracted,.75));
    float3 reflection=reflect(-v,n);
    float3 key=normalize(float3(-.69,.55,.46));
    float3 fill=normalize(float3(.76,-.22,.42));
    float gloss=pow(saturate(dot(reflection,key)),12.054);
    float coolGloss=pow(saturate(dot(reflection,fill)),24);
    float diffuse=saturate(dot(n,key));
    float transmission=saturate(.51+.55*dot(transmitted,float3(-.55,.47,-.68)));
    float3 green=lerp(float3(.025,.25,.115),float3(.67,.96,.29),transmission);
    green*=float3(.78678,.78713,.78713)*(.69+.55*diffuse);
    float3 specular=float3(.48035,.51980,.31188);
    green+=specular*gloss*.85+float3(.34,.58,.63)*coolGloss*.42;
    green+=fresnel*float3(.13,.25,.26)*(.52+.48*reflection.y);
    // The back facets add a distinct colour behind the transmissive front.
    float3 inner=lerp(float3(.05,.46,.34),float3(.82,.98,.44),
                      saturate(.48+.62*dot(n,normalize(float3(.69,-.38,.29)))));
    float alpha=lerp(.83,.42+.48*fresnel,surfaceSide.x);
    return float4(saturate(lerp(inner,green,surfaceSide.x))*alpha,alpha);
}
#endif
)HLSL";
void load_room_geometry(IDirect3DDevice9* device,RoomGeometry& room) {
    if(room.attempted)return;
    room.attempted=true;
    HMODULE module=nullptr;
    wchar_t filename[MAX_PATH]{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
          reinterpret_cast<LPCWSTR>(&load_room_geometry),&module))return;
    const DWORD length=GetModuleFileNameW(module,filename,MAX_PATH);
    if(!length || length>=MAX_PATH)return;
    const auto folder=std::filesystem::path(filename).parent_path()/L"ts3vr-symbols";
    using Load=HRESULT(WINAPI*)(IDirect3DDevice9*,LPCWSTR,IDirect3DTexture9**);
    const auto lib=GetModuleHandleW(L"d3dx9_31.dll");
    const auto load=lib?reinterpret_cast<Load>(GetProcAddress(lib,"D3DXCreateTextureFromFileW")):nullptr;
    if(load)load(device,(folder/L"motifs.png").c_str(),&room.motifs);
    std::ifstream input(folder/L"plumbob.bin",std::ios::binary);
    char magic[8]; uint32_t count=0;
    if(!input.read(magic,8) || std::memcmp(magic,"TS3GEM01",8)!=0 ||
       !input.read(reinterpret_cast<char*>(&count),4) || !count || count%3 || count>16384)return;
    std::vector<float> data(count*6);
    if(!input.read(reinterpret_cast<char*>(data.data()),count*24) || input.peek()!=std::char_traits<char>::eof())return;
    ComPtr<ID3DBlob> vs,ps,err;
    const D3D_SHADER_MACRO macros[]={{"GEM_VERTEX","1"},{nullptr,nullptr}};
    auto hr=d3d_compile(gem_shaders,sizeof(gem_shaders)-1,"Sims3 PlumbBob",macros,nullptr,"main","vs_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&vs,&err);
    if(SUCCEEDED(hr))hr=d3d_compile(gem_shaders,sizeof(gem_shaders)-1,"Sims3 PlumbBob",nullptr,nullptr,"main","ps_3_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&ps,&err);
    if(FAILED(hr)){
        if(err)Log::instance().write("frontend-symbols",static_cast<const char*>(err->GetBufferPointer()));
        return;
    }
    if(FAILED(device->CreateVertexShader(static_cast<const DWORD*>(vs->GetBufferPointer()),&room.vertex)) ||
       FAILED(device->CreatePixelShader(static_cast<const DWORD*>(ps->GetBufferPointer()),&room.pixel)))return;
    ComPtr<IDirect3DVertexBuffer9> buffer;
    hr=device->CreateVertexBuffer(count*24,D3DUSAGE_WRITEONLY,D3DFVF_XYZ|D3DFVF_NORMAL,D3DPOOL_DEFAULT,&buffer,nullptr);
    void* memory=nullptr;
    if(FAILED(hr) || FAILED(buffer->Lock(0,0,&memory,0)))return;
    std::memcpy(memory,data.data(),count*24);
    if(FAILED(buffer->Unlock()))return;
    room.vertices=std::move(buffer); room.triangles=count/3;
    Log::instance().write("frontend-symbols","PlumbBob triangles="+std::to_string(room.triangles)+
        " thought-balloon atlas="+std::to_string(bool(room.motifs)));
}

bool draw_room_geometry(IDirect3DDevice9* device,RoomGeometry& room,const D3DVIEWPORT9& vp,const float* eye,const float* gem) {
    if(!room.vertices)return false;
    if(!room.target || room.width!=vp.Width || room.height!=vp.Height){
        room.color.Reset();room.target.Reset();room.depth.Reset();
        if(FAILED(device->CreateTexture(vp.Width,vp.Height,1,D3DUSAGE_RENDERTARGET,D3DFMT_A8R8G8B8,D3DPOOL_DEFAULT,&room.color,nullptr)) ||
           FAILED(device->CreateDepthStencilSurface(vp.Width,vp.Height,D3DFMT_D16,D3DMULTISAMPLE_NONE,0,TRUE,&room.depth,nullptr)) ||
           FAILED(room.color->GetSurfaceLevel(0,&room.target)))return false;
        room.width=vp.Width;room.height=vp.Height;
    }
    device->SetTexture(1,nullptr);
    if(FAILED(device->SetRenderTarget(0,room.target.Get())) || FAILED(device->SetDepthStencilSurface(room.depth.Get())) ||
       FAILED(device->SetViewport(&vp)))return false;
    HRESULT hr=device->Clear(0,nullptr,D3DCLEAR_TARGET|D3DCLEAR_ZBUFFER,0,1,0);
    if(SUCCEEDED(hr))hr=device->SetRenderState(D3DRS_ZENABLE,TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE,TRUE);device->SetRenderState(D3DRS_ZFUNC,D3DCMP_LESSEQUAL);
    if(SUCCEEDED(hr))hr=device->SetFVF(D3DFVF_XYZ|D3DFVF_NORMAL);
    if(SUCCEEDED(hr))hr=original_set_vertex_shader(device,room.vertex.Get());
    if(SUCCEEDED(hr))hr=device->SetPixelShader(room.pixel.Get());
    if(SUCCEEDED(hr))hr=device->SetVertexShaderConstantF(0,eye,3);
    if(SUCCEEDED(hr))hr=device->SetVertexShaderConstantF(3,gem,1);
    if(SUCCEEDED(hr))hr=device->SetStreamSource(0,room.vertices.Get(),0,24);
    for(unsigned side=0;side<2 && SUCCEEDED(hr);++side){
        const float pass[]={float(side),0,0,0};
        hr=device->SetPixelShaderConstantF(4,pass,1);
        if(side==1){
            device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
            device->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
            device->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
            device->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
        }
        if(SUCCEEDED(hr))hr=original_draw_primitive(device,D3DPT_TRIANGLELIST,0,room.triangles);
    }
    device->SetRenderState(D3DRS_ALPHABLENDENABLE,FALSE);
    device->SetDepthStencilSurface(nullptr);
    return SUCCEEDED(hr);
}
