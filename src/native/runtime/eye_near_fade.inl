// The original frame draws first (6F204D), then advances shared LOD/near-fade
// (6F20AB -> 6E7DB0 -> model+40 -> 6F6F10). D-0093 correctly advances that
// scheduler once, after Left. Render-only preparation must therefore not let
// Left consume the old opacity while Right consumes the newly published one.
// Evaluate only the original static SceneModel fade for the actual Eye before
// its native draw, and restore the incoming scalar through the native setter.
// No scheduler, mesh selection, readiness, shader, or full model state is copied.
thread_local void* eye_near_fade_controller=nullptr;
bool eye_near_fade_ready=false;
bool eye_near_fade_enabled(){
    static const bool enabled=[] {wchar_t text[4]{};return GetEnvironmentVariableW(L"TS3VR_FIX_EYE_NEAR_FADE",text,4)&&text[0]==L'1';}();
    return enabled;
}
using EyeFadeWorldFn=const SimsCameraTransform*(__thiscall*)(void*,SimsCameraTransform*);
EyeFadeWorldFn eye_fade_world=nullptr;
ModelNearFadeFn eye_fade_evaluate=nullptr;
ModelOpacityFn eye_fade_set=nullptr;
uintptr_t eye_fade_pow=0;
// Keep a real C++ ABI call boundary: _CIpow's hidden volatile XMM clobbers
// cannot be inferred by the compiler from an inlined assembly call.
__declspec(noinline) double eye_fade_original_pow(double base,double exponent){
    double value=0;const auto function=eye_fade_pow;
    __asm {
        fld qword ptr[base]
        fld qword ptr[exponent]
        call function
        fstp qword ptr[value]
    }
    return value;
}
bool install_eye_near_fade(){
    if(!eye_near_fade_enabled())return true;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    constexpr unsigned char world_bytes[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x6c};
    if(memcmp(base+0x2faf40,world_bytes,sizeof(world_bytes))||base[0xb7edf6]!=0xff||base[0xb7edf7]!=0x25)return false;
    constexpr unsigned char native_bytes[]{0x55,0x8b,0xec,0x83,0xe4,0xf0};
    if((!original_model_near_fade&&memcmp(base+0x2f6f10,native_bytes,sizeof(native_bytes)))||
       (!original_model_opacity&&memcmp(base+0x2fd250,native_bytes,sizeof(native_bytes))))return false;
    eye_fade_world=reinterpret_cast<EyeFadeWorldFn>(base+0x2faf40);
    eye_fade_evaluate=original_model_near_fade?original_model_near_fade:reinterpret_cast<ModelNearFadeFn>(base+0x2f6f10);
    eye_fade_set=original_model_opacity?original_model_opacity:reinterpret_cast<ModelOpacityFn>(base+0x2fd250);
    eye_fade_pow=reinterpret_cast<uintptr_t>(base+0xb7edf6);eye_near_fade_ready=true;
    Log::instance().write("eye-near-fade","original static model predicate before actual Eye draw; native scalar restore; scheduler/meshes/shaders unchanged");
    return true;
}
#include "scene_inputs.inl"
class ScopedEyeNearFade {
    void* model_=nullptr;float saved_=1;bool restore_=false;
public:
    explicit ScopedEyeNearFade(void* model,void* context){
        if(!eye_near_fade_ready||!stock_eye_render_active||stock_eye_render_index>1||!stock_eye_requested_camera_valid||
           !model||!context||!eye_near_fade_controller)return;
        const auto primary=stock_gameplay_scene_instance.load();
        if(primary&&stock_scene_draw_instance&&primary!=stock_scene_draw_instance)return;
        const auto* bytes=static_cast<const unsigned char*>(model);
        const auto game=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        // This is the live this-pointer of the original Render callback, not
        // a retained/foreign model lookup. Its native lifetime already owns
        // this invocation. Inspect the exact class before touching class
        // fields; do not issue VirtualQuery for every scene model draw.
        if(*reinterpret_cast<const uintptr_t*>(bytes)!=game+0xbf97f8||
           (*reinterpret_cast<const uint32_t*>(bytes+0x44)&0x200000))return;
        memcpy(&saved_,bytes+0x1e4,4);
        if(!std::isfinite(saved_)||(!(bytes[0x29d]&4)&&saved_==1))return;
        // These auxiliary references still receive their original guards,
        // but only after the model actually needs fade preparation.
        const auto* packet=scene_inputs::EyeInputs::active;
        const bool matched=packet && packet->matches(context);
        const bool audit=matched && (owner_inputs::eyeChecks<512 || ((++owner_inputs::eyeUses & 1023)==0));
        const bool reuse=matched && !audit;
        if(!reuse && (!stock_lot_representation_readable(context,12)||
           !stock_lot_representation_readable(eye_near_fade_controller,0x30))){
            if(audit)++owner_inputs::eyeRejects;
            return;
        }
        void* camera=*reinterpret_cast<void**>(static_cast<unsigned char*>(context)+8);
        if(!camera||camera!=stock_eye_actual_render_camera)return;
        alignas(16) unsigned char fp[512];_fxsave(fp);
        alignas(16) SimsCameraTransform pose{},world{};
        if(reuse)pose=packet->transform;
        else {
        if(!read_stock_render_transform(camera,pose)){_fxrstor(fp);return;}
        float error=0;for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)
            error=(std::max)(error,std::abs(pose.value[i][j]-stock_eye_requested_transform.value[i][j]));
        if(error>.001f){_fxrstor(fp);return;}
        }
        const auto* actual=eye_fade_world(model,&world);
        if((!reuse || actual!=&world) && !stock_lot_representation_readable(actual,sizeof(world))){_fxrstor(fp);return;}
        if(actual!=&world)memcpy(&world,actual,sizeof(world));
        float bias=0;memcpy(&bias,static_cast<const unsigned char*>(eye_near_fade_controller)+0x2c,4);
        if(!std::isfinite(bias)||!std::isfinite(world.value[3][0])||!std::isfinite(world.value[3][1])||!std::isfinite(world.value[3][2])){_fxrstor(fp);return;}
        const float dx=world.value[3][0]-pose.value[3][0],dy=world.value[3][1]-pose.value[3][1],dz=world.value[3][2]-pose.value[3][2];
        const float square=(dz*dz+dy*dy)+dx*dx;
        const float scalar=static_cast<float>(eye_fade_original_pow(2.,-static_cast<double>(bias)));
        const float distance=_mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(square)))*scalar;
        if(audit){
            const auto& p=packet->transform;
            const float x=world.value[3][0]-p.value[3][0], y=world.value[3][1]-p.value[3][1], z=world.value[3][2]-p.value[3][2];
            const float candidate=_mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss((z*z+y*y)+x*x)))*scalar;
            ++owner_inputs::eyeChecks;
            if(memcmp(&p,&pose,sizeof(p)) || memcmp(&candidate,&distance,sizeof(distance))){
                ++owner_inputs::eyeRejects;
            }
        }
        if(!std::isfinite(distance)||distance<0||!std::isfinite(bias)){_fxrstor(fp);return;}
        eye_fade_evaluate(model,distance,pose.value[3]);
        model_=model;float prepared=0;memcpy(&prepared,bytes+0x1e4,4);restore_=prepared!=saved_;
        if(model_identity_capture_frame&&model_identity_gpu_filter==reinterpret_cast<uintptr_t>(model)){
            try{std::ostringstream line;line<<std::setprecision(9)<<"present="<<presents.load()<<" eye="<<stock_eye_render_index<<" model="<<model
                <<" distance="<<distance<<" bias="<<bias<<" square="<<square<<" scalar="<<scalar
                <<" world="<<world.value[3][0]<<','<<world.value[3][1]<<','<<world.value[3][2]
                <<" point="<<pose.value[3][0]<<','<<pose.value[3][1]<<','<<pose.value[3][2]
                <<" opacity="<<saved_<<"->"<<prepared<<" native_restore="<<restore_;Log::instance().write("eye-near-fade-prepare",line.str());}catch(...){}
        }
        _fxrstor(fp);
    }
    ~ScopedEyeNearFade(){
        if(!restore_)return;
        alignas(16) unsigned char fp[512];_fxsave(fp);
        eye_fade_set(model_,saved_);_fxrstor(fp);
    }
    ScopedEyeNearFade(const ScopedEyeNearFade&)=delete;
    ScopedEyeNearFade& operator=(const ScopedEyeNearFade&)=delete;
};
