// Included only after the established Stock-camera helpers. Original Audio
// owns all four channels, source objects, attenuation curves and backend calls.
AudioCameraPublication audio_camera_publication;
bool audio_camera_context_enabled(){
    static const bool enabled=[] {wchar_t v[4]{};return GetEnvironmentVariableW(L"TS3VR_FIX_AUDIO_HMD_CAMERA",v,4)>0&&v[0]==L'1';}();return enabled;
}
using OriginalAudioCameraGetter=void*(__cdecl*)();
OriginalAudioCameraGetter original_audio_camera_getter=nullptr;
using OriginalAudioListenerUpdate=void(__thiscall*)(void*,unsigned,const float*,const float*);
OriginalAudioListenerUpdate original_audio_listener_update=nullptr;
thread_local AudioListenerOriginReceipt audio_listener_origin_receipt;
std::atomic<uintptr_t> audio_camera_last_published_owner{0};
bool audio_camera_diagnostic(){
    static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled;
}
void* __cdecl audio_hmd_camera_getter(){
    audio_listener_origin_receipt.clear();
    void* const original=original_audio_camera_getter();
    alignas(16) thread_local AudioCameraContext local;
    const auto generation=openxr_session_get_reference_space_generation(),tick=GetTickCount64();
    uint64_t publication_tick=0;
    if(!audio_camera_publication.read(reinterpret_cast<uintptr_t>(original),
        generation,tick,local,&publication_tick)){
        if(audio_camera_diagnostic()&&audio_camera_last_published_owner.load()){
            static std::atomic<unsigned> reports{0};if(reports.fetch_add(1)<4){
                std::ostringstream s;s<<"read fallback original="<<original<<" published_owner=0x"<<std::hex<<audio_camera_last_published_owner.load()<<std::dec<<" generation="<<openxr_session_get_reference_space_generation();
                Log::instance().write("audio-camera-boundary",s.str());
            }
        }return original;
    }
    audio_listener_origin_receipt.publish(reinterpret_cast<uintptr_t>(original),generation,publication_tick,local);
    static std::atomic<bool> first=false;
    if(!first.exchange(true))Log::instance().write("audio-hmd-camera","fresh actual completed WorldEye center supplied only to original86D250; four original listener channels/curves and sources retained; private scalar camera, no gameplay camera mutation");
    return local.bytes.data();
}
void __fastcall audio_hmd_listener_update(void* manager,void*,unsigned channel,const float* position,const float* orientation){
    const auto expected=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))+0x46db89;
    std::array<float,3> origin{};
    // Original3D sources use PickupIndexB4 -> manager.vtable90 ->8B1380,
    // which reads the SDK-published271BC array. Actual input/output samples
    // agree, including the original channel0 camera-interest/curve offset.
    // Replace only that exact original channel0 submission's origin. Preserve
    // original orientation, source positions, curves, routing and channels1..3.
    const bool exact=reinterpret_cast<uintptr_t>(_ReturnAddress())==expected&&position&&orientation;
    const auto owner=exact&&original_audio_camera_getter?reinterpret_cast<uintptr_t>(original_audio_camera_getter()):0;
    const bool use_origin=audio_listener_origin_receipt.consume(exact,channel,owner,
        openxr_session_get_reference_space_generation(),GetTickCount64(),origin);
    if(use_origin){
        static std::atomic<bool> first=false;
        if(!first.exchange(true)){
            std::ostringstream s;s<<"exact original86DB87 channel0 origin="<<origin[0]<<','<<origin[1]<<','<<origin[2]
                <<" original_interest_origin="<<position[0]<<','<<position[1]<<','<<position[2]
                <<" same-invocation completed HMD camera; original source positions/orientation/channels1..3 retained";
            Log::instance().write("audio-hmd-listener-origin",s.str());
        }
    }
    original_audio_listener_update(manager,channel,use_origin?origin.data():position,orientation);
}
bool install_audio_hmd_listener_origin(unsigned char* base){
    auto* target=base+0x4b2e40;
    constexpr unsigned char prologue[]{0x53,0x8b,0x5c,0x24,0x08,0x55,0x8b,0x6c,0x24,0x10};
    if(std::memcmp(target,prologue,sizeof(prologue))||base[0x46db87]!=0xff||base[0x46db88]!=0xd2)return false;
    auto* trampoline=static_cast<unsigned char*>(VirtualAlloc(nullptr,32,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!trampoline)return false;
    std::memcpy(trampoline,target,sizeof(prologue));trampoline[10]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+11)=static_cast<int32_t>((target+10)-(trampoline+15));
    DWORD protection=0;
    if(!VirtualProtect(target,sizeof(prologue),PAGE_EXECUTE_READWRITE,&protection)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    original_audio_listener_update=reinterpret_cast<OriginalAudioListenerUpdate>(trampoline);
    target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&audio_hmd_listener_update)-(target+5));
    std::memset(target+5,0x90,5);FlushInstructionCache(GetCurrentProcess(),target,sizeof(prologue));
    DWORD ignored=0;VirtualProtect(target,sizeof(prologue),protection,&ignored);return true;
}
bool publish_audio_hmd_camera(void* render_source,const SimsCameraTransform (&eyes)[2]){
    if(!audio_camera_context_enabled())return false;
    // The original Audio getter returns its own gameplay Camera, a distinct
    // instance from the frame owner's render Camera. Bind the publication
    // and original scalar offsets to that actual consumer identity. The Eye
    // transforms still come exclusively from the just-completed renderer.
    void* const source=original_audio_camera_getter?original_audio_camera_getter():nullptr;
    const auto generation=openxr_session_get_reference_space_generation();
    // This function is called only after the existing main frame owner has
    // successfully completed both original WorldEye consumers and restored
    // its God camera. The optional UI command-owner scene ID is absent in
    // qualified world-only runs; Audio must not depend on that UI observer.
    const bool eligible=render_source&&source&&stereo_spatial_gameplay_latched&&stereo_reference_pose_valid&&
       stereo_reference_space_generation==generation;
    if(audio_camera_diagnostic()){
        static unsigned reports=0;if(reports++<4){
            std::ostringstream s;s<<"publish gate render_source="<<render_source<<" audio_source="<<source<<" gameplay="<<stereo_spatial_gameplay_latched<<" reference="<<stereo_reference_pose_valid<<" generation="<<stereo_reference_space_generation<<'/'<<generation<<" scene="<<stock_gameplay_scene_instance.load()<<" eligible="<<eligible;
            Log::instance().write("audio-camera-boundary",s.str());
        }
    }
    if(!eligible)return false;
    // These are the transforms of the two Eyes which actually completed. Do
    // not rebuild from a newer pose or navigation state after rendering.
    SimsCameraTransform center=eyes[0];
    for(unsigned k=0;k<3;++k)center.value[3][k]=(eyes[0].value[3][k]+eyes[1].value[3][k])*.5f;
    AudioCameraSourceFields fields{};AudioCameraContext context{};
    const bool readable=read_audio_camera_source(source,fields);
    const bool made=readable&&make_audio_camera_context(fields,&center.value[0][0],context);
    if(audio_camera_diagnostic()){
        static unsigned reports=0;if(reports++<4){
            std::ostringstream s;s<<"scalar context readable="<<readable<<" source_rigid="<<audio_rigid_camera(fields.transform.data())<<" center_rigid="<<audio_rigid_camera(&center.value[0][0])<<" flags="<<unsigned(fields.use_lod_interest)<<'/'<<unsigned(fields.use_target_distance)<<" distance="<<fields.stored_distance<<" made="<<made<<" center=";
            for(const auto& row:center.value)for(const auto value:row)s<<value<<',';
            Log::instance().write("audio-camera-boundary",s.str());
        }
    }
    if(!made)return false;
    const bool published=audio_camera_publication.publish(reinterpret_cast<uintptr_t>(source),generation,GetTickCount64(),context);
    if(published)audio_camera_last_published_owner.store(reinterpret_cast<uintptr_t>(source));
    return published;
}
bool install_audio_hmd_camera_context(){
    if(!audio_camera_context_enabled())return true;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* call=base+0x46d261;auto* getter=base+0x56b820;
    const unsigned char prefix[]{0x55,0x8b,0xec,0x83,0xe4,0xf0};
    const unsigned char getter_bytes[]{0xa1,0x00,0x94,0x1e,0x01,0x85,0xc0};
    if(std::memcmp(base+0x46d250,prefix,sizeof(prefix))||call[0]!=0xe8||
       call+5+*reinterpret_cast<int32_t*>(call+1)!=getter||std::memcmp(getter,getter_bytes,sizeof(getter_bytes))){
        Log::instance().write("audio-hmd-camera","original camera boundary refused; original Audio retained");return false;
    }
    if(!install_audio_hmd_listener_origin(base)){
        Log::instance().write("audio-hmd-camera","exact channel0 origin boundary refused; original Audio camera and listeners retained");return false;
    }
    DWORD protection=0;if(!VirtualProtect(call,5,PAGE_EXECUTE_READWRITE,&protection))return false;
    original_audio_camera_getter=reinterpret_cast<OriginalAudioCameraGetter>(getter);
    *reinterpret_cast<int32_t*>(call+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&audio_hmd_camera_getter)-(call+5));
    FlushInstructionCache(GetCurrentProcess(),call,5);DWORD ignored=0;VirtualProtect(call,5,protection,&ignored);
    Log::instance().write("audio-hmd-camera","opt-in exact86D261->96B820 camera call installed; stale/reference/source mismatch fail open");return true;
}
