// Included in the isolated Native77 translation unit. Only the render-owner scopes below record.
namespace group_probe {
struct Model {
    uintptr_t id{};
    unsigned eye{}, ordinal{}, draws{}, indexed{}, other{}, depth{}, failed{};
    uint64_t first{}, last{}, indexedTicks{}, constantsTicks{}, cycles{}, geometry{}, material{}, vsConstants{}, psConstants{}, modelBytes{};
    bool inspected{}, opaque{true};
};
constexpr unsigned limit=8192;
Model rows[limit]{};
unsigned count=0, ordinal[2]{}, captures=0;
bool overflow=false, state=false, armed=false;
thread_local bool eyeScope=false;
thread_local Model* current=nullptr;
std::filesystem::path folder;
std::string label;
uint64_t now(){ LARGE_INTEGER v{};QueryPerformanceCounter(&v);return v.QuadPart; }
uint64_t cycles(){ ULONG64 value=0;QueryThreadCycleTime(GetCurrentThread(),&value);return value; }
void mix(uint64_t& h,const void* buffer,size_t size){
    if(!h)h=14695981039346656037ull;
    auto bytes=static_cast<const unsigned char*>(buffer);
    for(size_t i=0;i<size;++i){h^=bytes[i];h*=1099511628211ull;}
}
template<class T> void field(uint64_t& h,const T& value){mix(h,&value,sizeof(value));}
bool enabled(){
    static const bool value=[]{
        wchar_t f[4]{},path[1024]{};
        if(!window_support_active()||DWORD(0)!=1||f[0]!=L'1')return false;
        auto n=DWORD(0);
        if(!n||n>=1024)return false;
        folder=path; return true;
    }();return value;
}
void beginEye(unsigned eye){  
}
void endEye(unsigned eye){  
}
struct Visit {
    Model* value{}; Model* parent{};
    uint64_t startCycles{},drawBase{};
    Visit(void* model) {
        if(!eyeScope)return;
        parent=current;
        if(count==limit){overflow=true;current=nullptr;return;}
        value=&rows[count++];*value={};value->id=reinterpret_cast<uintptr_t>(model);
        value->eye=stock_eye_render_index;value->ordinal=ordinal[value->eye]++;
        value->depth=parent?parent->depth+1:0;
        current=value;drawBase=draw_calls.load();startCycles=cycles();value->first=now();
    }
    void finish(){
        if(!value)return;
        value->last=now();value->cycles=cycles()-startCycles;value->draws=unsigned(draw_calls.load()-drawBase);
    }
    ~Visit(){if(eyeScope)current=parent;}
};
template<class T> void object(Model& r,uint64_t& hash,HRESULT hr,T* ptr){
    if(FAILED(hr))++r.failed;
    field(hash,ptr);if(ptr)ptr->Release();
}
void inspect(IDirect3DDevice9* d,D3DPRIMITIVETYPE type,INT base,UINT min,UINT vertices,UINT start,UINT primitives){
    auto& r=*current;
    const int64_t args[]={type,base,min,vertices,start,primitives};mix(r.geometry,args,sizeof(args));
    IDirect3DVertexShader9* vs=nullptr;auto hr=d->GetVertexShader(&vs);object(r,r.material,hr,vs);
    IDirect3DPixelShader9* ps=nullptr;hr=d->GetPixelShader(&ps);object(r,r.material,hr,ps);
    IDirect3DVertexDeclaration9* decl=nullptr;hr=d->GetVertexDeclaration(&decl);object(r,r.geometry,hr,decl);
    IDirect3DIndexBuffer9* ib=nullptr;hr=d->GetIndices(&ib);object(r,r.geometry,hr,ib);
    for(UINT i=0;i<16;++i){
        IDirect3DBaseTexture9* tex=nullptr;hr=d->GetTexture(i,&tex);object(r,r.material,hr,tex);
        IDirect3DVertexBuffer9* vb=nullptr;UINT offset=0,stride=0;hr=d->GetStreamSource(i,&vb,&offset,&stride);
        object(r,r.geometry,hr,vb);field(r.geometry,offset);field(r.geometry,stride);
        for(unsigned s=D3DSAMP_ADDRESSU;s<=D3DSAMP_DMAPOFFSET;++s){
            DWORD v=0;if(FAILED(d->GetSamplerState(i,D3DSAMPLERSTATETYPE(s),&v)))++r.failed;field(r.material,v);
        }
    }
    for(auto s:{D3DRS_ZENABLE,D3DRS_ZWRITEENABLE,D3DRS_ZFUNC,D3DRS_ALPHABLENDENABLE,D3DRS_ALPHATESTENABLE,
          D3DRS_ALPHAREF,D3DRS_ALPHAFUNC,D3DRS_SRCBLEND,D3DRS_DESTBLEND,D3DRS_CULLMODE,D3DRS_COLORWRITEENABLE,
          D3DRS_STENCILENABLE,D3DRS_SRGBWRITEENABLE,D3DRS_DEPTHBIAS,D3DRS_SLOPESCALEDEPTHBIAS}){
        DWORD v=0;if(FAILED(d->GetRenderState(s,&v)))++r.failed;field(r.material,v);
        if((s==D3DRS_ALPHABLENDENABLE||s==D3DRS_ALPHATESTENABLE)&&v)r.opaque=false;
        if((s==D3DRS_ZENABLE||s==D3DRS_ZWRITEENABLE)&&!v)r.opaque=false;
    }
    float c[256*4]{};
    if(FAILED(d->GetVertexShaderConstantF(0,c,256)))++r.failed;else mix(r.vsConstants,c,sizeof(c));
    if(FAILED(d->GetPixelShaderConstantF(0,c,224)))++r.failed;else mix(r.psConstants,c,224*4*sizeof(float));
    r.inspected=true;
}
}
