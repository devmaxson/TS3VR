// Reuse ONLY unused, off-view positions in the existing eight-Lot selector.
// Every current visible normal record keeps its exact Native70 rank and outranks
// this group. No resource is cached, no request callback is skipped or forced.
bool offview_spare_reuse_enabled(){
    static const bool enabled=[] {wchar_t v[4]{};
        return GetEnvironmentVariableW(L"TS3VR_FIX_OFFVIEW_SPARE_REUSE",v,4)>0&&v[0]==L'1';}();
    return enabled;
}
bool offview_translation_continuity_enabled(){
    static const bool enabled=[] {wchar_t v[4]{};return GetEnvironmentVariableW(L"TS3VR_FIX_OFFVIEW_TRANSLATION_CONTINUITY",v,4)>0&&v[0]==L'1';}();
    return enabled;
}
struct OffviewSpareReuse {
    struct Identity{uintptr_t lot=0,renderer=0;};
    struct Current{bool valid=false,eligible=false,visible=false,retained=false;};
    std::array<Identity,8> previous{},next{};
    std::array<Current,1024> current{};
    size_t previous_count=0,next_count=0;
    uintptr_t manager=0;uint64_t reference=0;SimsVector3 center{};
    bool ready=false,valid=false;
    static bool renderer(void* lot,uintptr_t& address,bool& requested) noexcept {
        __try {
            const auto* l=static_cast<const unsigned char*>(lot);
            if(!selector_work::check(l,0x368))return false;
            const auto* r=*reinterpret_cast<const unsigned char*const*>(l+0x364);
            if(!selector_work::check(r,0x30))return false;
            const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
            if(*reinterpret_cast<const uintptr_t*>(r)!=base+0xc68f04||
               *reinterpret_cast<const unsigned char*const*>(r+0x18)!=l)return false;
            address=reinterpret_cast<uintptr_t>(r);requested=(*reinterpret_cast<const unsigned*>(r+0x2c)&1)!=0;return true;
        } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    void clear(){ready=false;valid=false;previous_count=0;next_count=0;}
    void begin(void* owner,const SimsCameraTransform& hmd,bool eligible) {
        if(!eligible){clear();return;}
        const auto generation=openxr_session_get_reference_space_generation();
        const SimsVector3 position{hmd.value[3][0],hmd.value[3][1],hmd.value[3][2]};
        const float dx=position.x-center.x,dy=position.y-center.y,dz=position.z-center.z;
        // A fresh reference, manager, large per-update physical displacement or
        // active God manipulation starts from the unmodified selection.
        bool manipulating=false;
        {std::lock_guard<std::mutex> guard(god_navigation_mutex);manipulating=god_navigation.owner>=0||god_navigation.second>=0;}
        const bool changed=!ready||manager!=reinterpret_cast<uintptr_t>(owner)||reference!=generation||manipulating;
        const bool moved=dx*dx+dy*dy+dz*dz>.0625f;
        const bool continuity=offview_translation_continuity_enabled();
        if(moved&&!changed&&previous_count){
            static const bool diag=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
            static std::atomic<bool> first{false};
            if(diag&&!first.exchange(true)){try{
                std::ostringstream note;note<<"first_current_physical_update="<<std::sqrt(dx*dx+dy*dy+dz*dz)
                    <<" original_clear_threshold=0.25 previous_requested_identities="<<previous_count
                    <<" clear_suppressed="<<continuity<<" current_visibility_radius_state_renderer_revalidated=1 manager_reference_god_resets_unchanged=1 visible_ranks_unchanged=1";
                Log::instance().write("offview-translation",note.str());
            }catch(...){}}
        }
        if(changed||(moved&&!continuity))previous_count=0;
        center=position;manager=reinterpret_cast<uintptr_t>(owner);reference=generation;
        ready=true;valid=true;next_count=0;current={};
    }
    void classify(size_t index,void* lot,bool visibility_valid,bool visible,bool outside,float distance_sq,float radius_sq){
        if(!valid||index>=current.size())return;
        auto& c=current[index];c.valid=visibility_valid;
        c.eligible=std::isfinite(distance_sq)&&distance_sq<radius_sq;
        if(!c.eligible)return;
        if(!visibility_valid){valid=false;return;}
        c.visible=visible&&!outside;
        if(c.visible)return;
        uintptr_t fresh=0;bool requested=false;
        if(!renderer(lot,fresh,requested)){valid=false;return;}
        if(!requested)return;
        for(size_t i=0;i<previous_count;++i)
            if(previous[i].lot==reinterpret_cast<uintptr_t>(lot)&&previous[i].renderer==fresh){c.retained=true;break;}
    }
    bool apply(StockExactLotRawRecord* records,size_t count) {
        if(!ready||!valid||count>current.size())return false;
        bool any=false,off=false,visible=false;
        float min_off=std::numeric_limits<float>::infinity(),max_off=-min_off,max_visible=-min_off;
        for(size_t i=0;i<count;++i){
            if(records[i].transient_state!=0||!current[i].eligible)continue;
            if(!std::isfinite(records[i].rank))return false;
            if(current[i].visible){visible=true;max_visible=std::max(max_visible,records[i].rank);continue;}
            off=true;any=any||current[i].retained;
            min_off=std::min(min_off,records[i].rank);max_off=std::max(max_off,records[i].rank);
        }
        if(!off||!any)return false;
        // An affine remap preserves ordering within each off-view group.
        // Its lower endpoint is strictly AFTER the worst current visible rank.
        // Original special states and raw radius-admission distances are untouched.
        const float anchor=visible?max_visible:min_off;
        const float spacing=std::max(1.f,std::fabs(anchor)*std::numeric_limits<float>::epsilon()*8.f);
        const float base=anchor+spacing,width=max_off-min_off+spacing;
        if(!std::isfinite(base+2*width)||width<=0||base<=anchor)return false;
        for(size_t i=0;i<count;++i)
            if(records[i].transient_state==0&&current[i].eligible&&!current[i].visible)
                records[i].rank=base+(current[i].retained?0.f:width)+(records[i].rank-min_off);
        static std::atomic<bool> first{false};
        if(!first.exchange(true))Log::instance().write("offview-spare-reuse","applied=1 visible_ranks_unchanged=1 current_visible_before_all_offview=1 existing_requested_offview_before_new_offview=1 cap=8 original_radius_and_special_states_preserved=1 no_request_or_builder_bypass=1");
        return true;
    }
    void remember(void* lot){
        if(!ready||!valid||next_count==next.size())return;
        uintptr_t fresh=0;bool requested=false;
        if(renderer(lot,fresh,requested)&&requested)next[next_count++]={reinterpret_cast<uintptr_t>(lot),fresh};
    }
    void commit(){if(!ready||!valid){previous_count=0;return;}previous=next;previous_count=next_count;}
};
OffviewSpareReuse offview_spare_reuse;
