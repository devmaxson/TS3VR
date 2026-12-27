// Original Lot::camera obstruction query ABDBD0. Its camera is consumed only
// through position/forward and the original interest getter 961400. Preserve
// its five geometry tests, state transition, messages and all gameplay owners.
using LotObstructionFn=void(__thiscall*)(void*);
using LotObstructionCameraFn=void*(__cdecl*)();
LotObstructionFn original_lot_obstruction=nullptr;
LotObstructionCameraFn original_lot_obstruction_camera=nullptr;
thread_local void* current_lot_obstruction=nullptr;
thread_local alignas(16) std::array<unsigned char,stock_camera_object_size> lot_obstruction_camera_copy{};
bool lot_obstruction_fix_enabled(){
    static const bool yes=[](){wchar_t v[4]{};return GetEnvironmentVariableW(L"TS3VR_FIX_HMD_LOT_OBSTRUCTION_CAMERA",v,4)>0&&v[0]==L'1';}();return yes;
}
bool lot_obstruction_diagnostic(){
    static const bool yes=[](){wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return yes;
}
void* __cdecl lot_obstruction_camera_query(){
    void* source=original_lot_obstruction_camera();
    if(!lot_obstruction_fix_enabled()||!current_lot_obstruction||!source||
       !stock_eye_render_candidate||!stock_hmd_view_admission_candidate||
       !stereo_spatial_gameplay_latched||!stereo_reference_pose_valid||
       stereo_reference_space_generation!=openxr_session_get_reference_space_generation()||
       stock_camera_controller_mode_guard()!=0||stock_camera_map_view_state()!=0||
       source!=active_stock_render_camera())return source;
    alignas(16) unsigned char fp[512];_fxsave(fp);
    void* result=source;
    try{
        OpenXREyeRenderView views[2]{};SimsCameraTransform stock{},center{};
        if(openxr_session_get_latest_views(views)&&read_stock_render_transform(source,stock)&&
           stock_lot_representation_readable(source,stock_camera_object_size)){
            const auto head=stock_hmd_center_view(views);const OpenXREyeRenderView pair[2]{head,head};
            if(build_stock_eye_transform(stock,pair,0,center)){
                // This private snapshot is never published as the Sims camera.
                // Do not call a camera mutator or copy a resource/model state.
                memcpy(lot_obstruction_camera_copy.data(),source,stock_camera_object_size);
                memcpy(lot_obstruction_camera_copy.data()+0x30,&center,sizeof(center));
                bool valid=true;
                for(const unsigned offset:{0x200u,0x230u,0x240u,0x250u}){
                    const auto* source_bytes=static_cast<unsigned char*>(source);
                    if(offset!=0x200u&&!source_bytes[0x6dc+(offset-0x230u)/16])continue;
                    float point[4]{};memcpy(point,static_cast<unsigned char*>(source)+offset,16);
                    // Original fallback and enabled interests retain their
                    // measured local distance; only camera authority changes.
                    valid=valid&&map_camera_interest_point(&stock.value[0][0],&center.value[0][0],point,
                        reinterpret_cast<float*>(lot_obstruction_camera_copy.data()+offset));
                }
                if(valid){
                    result=lot_obstruction_camera_copy.data();
                    static std::atomic<bool> first{false};
                    if(!first.exchange(true)){
                        const auto* old_target=reinterpret_cast<const float*>(static_cast<unsigned char*>(source)+0x240);
                        const auto* new_target=reinterpret_cast<const float*>(lot_obstruction_camera_copy.data()+0x240);
                        std::ostringstream log;log<<std::setprecision(9)<<"HMD camera snapshot used; original predicate retained; source camera unmodified controller="<<source
                            <<" render_camera="<<resolve_stock_world_camera()<<" position="<<center.value[3][0]<<','<<center.value[3][1]<<','<<center.value[3][2]
                            <<" target240="<<old_target[0]<<','<<old_target[1]<<','<<old_target[2]<<"->"<<new_target[0]<<','<<new_target[1]<<','<<new_target[2];
                        Log::instance().write("lot-obstruction-original",log.str());
                    }
                }
            }
        }
    }catch(...) {result=source;}
    _fxrstor(fp);return result;
}
void __fastcall observe_lot_obstruction(void* lot,void*){
    const auto previous=current_lot_obstruction;current_lot_obstruction=lot;
    unsigned before=2;const bool inspect=lot_obstruction_diagnostic()&&stock_lot_representation_readable(lot,0x368);
    if(inspect)before=static_cast<unsigned char*>(lot)[0x271];
    original_lot_obstruction(lot);
    if(inspect){
        static std::atomic<unsigned> logs{0};const unsigned after=static_cast<unsigned char*>(lot)[0x271];
        if(before!=after&&logs.fetch_add(1)<128){
            alignas(16) unsigned char fp[512];_fxsave(fp);
            try{
                const auto* bytes=static_cast<unsigned char*>(lot);uint64_t id=0;memcpy(&id,bytes+0x48,8);
                void* camera=original_lot_obstruction_camera();
                std::ostringstream out;out<<std::setprecision(9)<<"lot="<<lot<<" id="<<id<<" original271="<<before<<"->"<<after
                    <<" fix="<<lot_obstruction_fix_enabled()<<" present="<<presents.load()<<" camera="<<camera;
                if(camera&&stock_lot_representation_readable(camera,stock_camera_object_size)){
                    auto* c=static_cast<unsigned char*>(camera);const auto offset=c[0x6dd]?0x240:0x200;
                    for(const auto o:{0x50,0x60,offset}){const auto* p=reinterpret_cast<float*>(c+o);out<<" field"<<std::hex<<o<<std::dec<<'='<<p[0]<<','<<p[1]<<','<<p[2];}
                }
                Log::instance().write("lot-obstruction-original",out.str());
            }catch(...){} _fxrstor(fp);
        }
    }
    current_lot_obstruction=previous;
}
bool install_lot_obstruction_camera(){
    if(!lot_obstruction_fix_enabled()&&!lot_obstruction_diagnostic())return true;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    auto* entry=base+0x6bdbd0;auto* call=base+0x6bdbef;
    constexpr unsigned char prefix[]{0x55,0x8b,0xec,0x83,0xe4,0xf0};
    constexpr unsigned char getter[]{0x80,0xb9,0xdd,6,0,0,0,0x8d,0x81,0x40,2,0,0};
    if(memcmp(entry,prefix,6)||call[0]!=0xe8||call+5+*reinterpret_cast<int32_t*>(call+1)!=base+0x3ced40||
       memcmp(base+0x561400,getter,sizeof(getter)))return false;
    auto* trampoline=static_cast<unsigned char*>(VirtualAlloc(nullptr,16,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));
    if(!trampoline)return false;memcpy(trampoline,entry,6);trampoline[6]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+7)=static_cast<int32_t>(entry+6-(trampoline+11));
    DWORD old=0;if(!VirtualProtect(entry,0x24,PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    original_lot_obstruction=reinterpret_cast<LotObstructionFn>(trampoline);
    original_lot_obstruction_camera=reinterpret_cast<LotObstructionCameraFn>(base+0x3ced40);
    *reinterpret_cast<int32_t*>(call+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&lot_obstruction_camera_query)-(call+5));
    entry[0]=0xe9;*reinterpret_cast<int32_t*>(entry+1)=static_cast<int32_t>(reinterpret_cast<unsigned char*>(&observe_lot_obstruction)-(entry+5));entry[5]=0x90;
    FlushInstructionCache(GetCurrentProcess(),entry,0x24);DWORD ignored=0;VirtualProtect(entry,0x24,old,&ignored);
    Log::instance().write("lot-obstruction-original","installed exactABDBD0/ABDBEF; single_original_decision=1 private_camera_only=1 fix="+std::to_string(lot_obstruction_fix_enabled()));return true;
}
