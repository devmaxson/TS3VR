// Explicit one-Present native observation; never changes the Stock predicate.
using TreeSphereFn=bool(__thiscall*)(void*,const float*);
TreeSphereFn original_tree_sphere=nullptr;
bool __fastcall observe_tree_sphere(void* self,void*,const float* sphere){
    const auto caller=reinterpret_cast<uintptr_t>(_ReturnAddress());
    const bool result=original_tree_sphere(self,sphere);
    if(model_identity_current&&model_identity_capture_frame&&stock_lot_representation_readable(self,0x2c0)&&stock_lot_representation_readable(sphere,16)){
        wchar_t dir[32768]{};const auto n=DWORD(0);
        if(n&&n<32768){
            std::ofstream file(std::filesystem::path(dir)/("tree-visibility-"+std::to_string(presents.load())+"-eye"+std::to_string(stock_eye_render_active?stock_eye_render_index:2)+".bin"),std::ios::binary|std::ios::app);
            const uint32_t header[]{uint32_t(reinterpret_cast<uintptr_t>(model_identity_current)),uint32_t(reinterpret_cast<uintptr_t>(self)),uint32_t(reinterpret_cast<uintptr_t>(sphere)),uint32_t(caller),uint32_t(result),0x2c0};
            file.write(reinterpret_cast<const char*>(header),sizeof(header));file.write(reinterpret_cast<const char*>(sphere),16);file.write(reinterpret_cast<const char*>(self),0x2c0);
        }
    }
    return result;
}
bool install_tree_sphere_probe(){
    if(!model_identity_diagnostic())return true;
    auto* target=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr))+0x28d2b0;
    constexpr unsigned char expected[]{0x55,0x8b,0xec,0x83,0xe4,0xf0,0x83,0xec,0x0c,0x56};
    if(memcmp(target,expected,sizeof(expected)))return false;
    auto* trampoline=static_cast<unsigned char*>(VirtualAlloc(nullptr,sizeof(expected)+5,MEM_COMMIT|MEM_RESERVE,PAGE_EXECUTE_READWRITE));if(!trampoline)return false;
    memcpy(trampoline,target,sizeof(expected));trampoline[sizeof(expected)]=0xe9;
    *reinterpret_cast<int32_t*>(trampoline+sizeof(expected)+1)=int32_t(target-(trampoline+5));
    DWORD old=0;if(!VirtualProtect(target,sizeof(expected),PAGE_EXECUTE_READWRITE,&old)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
    original_tree_sphere=reinterpret_cast<TreeSphereFn>(trampoline);
    target[0]=0xe9;*reinterpret_cast<int32_t*>(target+1)=int32_t(reinterpret_cast<unsigned char*>(&observe_tree_sphere)-(target+5));
    std::fill(target+5,target+sizeof(expected),0x90);FlushInstructionCache(GetCurrentProcess(),target,sizeof(expected));DWORD ignored=0;VirtualProtect(target,sizeof(expected),old,&ignored);
    return true;
}
