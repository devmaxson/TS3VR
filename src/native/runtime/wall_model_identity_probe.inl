// Existing explicitly selected one-Present GPU witness, on the actual two
// WallRenderManager-owned and FloorGeometry derived SceneModel renderers.
// Diagnostic only. Slot2 is a deleting destructor; exact Render is slot6.
StockSceneModelRenderFn wall_model_identity_original[3]{};
template<unsigned Kind>
void __fastcall observe_wall_model_identity(
    void* model,void*,void* pass,void* context) {
    const auto previous=model_identity_current;
    if(model_identity_capture_frame&&
       model_identity_gpu_filter==reinterpret_cast<uintptr_t>(model))
        model_identity_current=model;
    wall_model_identity_original[Kind](model,pass,context);
    model_identity_current=previous;
}
void install_wall_model_identity_probes() {
    if(!model_identity_diagnostic())return;
    auto* base=reinterpret_cast<unsigned char*>(GetModuleHandleW(nullptr));
    if(!base)return;
    struct Site {uintptr_t table,render,destructor;void* observer;};
    const Site sites[]{
        {0xc77328,0x839450,0x83ebe0,
         reinterpret_cast<void*>(&observe_wall_model_identity<0>)},
        {0xc605f8,0x65cb30,0x65ec30,
         reinterpret_cast<void*>(&observe_wall_model_identity<1>)},
        {0xc62680,0x6851f0,0x689380,
         reinterpret_cast<void*>(&observe_wall_model_identity<2>)}};
    // Validate all concrete Original classes before changing any slot.
    // These are process-local static PE vtables, not D3D/COM resources.
    for(const auto& s:sites) {
        const auto* table=reinterpret_cast<const uintptr_t*>(base+s.table);
        if(table[0]!=reinterpret_cast<uintptr_t>(base+0x1044c0)||
           table[1]!=reinterpret_cast<uintptr_t>(base+0x292720)||
           table[2]!=reinterpret_cast<uintptr_t>(base+s.destructor)||
           table[6]!=reinterpret_cast<uintptr_t>(base+s.render)) {
            Log::instance().write("wall-model-identity",
                "refused: exact Original derived class/Render mismatch; original untouched");
            return;
        }
    }
    unsigned installed=0;
    for(unsigned i=0;i<3;++i) {
        const auto& s=sites[i];auto* slot=reinterpret_cast<void**>(base+s.table)+6;
        DWORD old=0;if(!VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old))continue;
        wall_model_identity_original[i]=reinterpret_cast<StockSceneModelRenderFn>(*slot);
        *slot=s.observer;
        DWORD ignored=0;VirtualProtect(slot,sizeof(void*),old,&ignored);++installed;
    }
    Log::instance().write("wall-model-identity","installed="+std::to_string(installed)+
        "/3 exact_virtual_slot6=1 selected_one_present_only=1 original_calls_retained=1 original_model_state_writes=0");
}
