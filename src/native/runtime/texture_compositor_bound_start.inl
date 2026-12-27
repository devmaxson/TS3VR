// Earlier startup of an ALREADY ISSUED root's resolved nested definition.
// No extra admission/binder, queue reordering, ready write or output submission.
bool texture_bound_start_requested(){static const bool value=[] {wchar_t v[4]{};return (v[0]=L'1', v[1]=0, DWORD(1))>0&&v[0]==L'1';}();return value;}
struct BoundTextureNode {uintptr_t next=0,job=0,resource=0;void* root=nullptr;bool issued=false,ready=false,terminal=false;};
bool read_bound_texture_node(uintptr_t node,BoundTextureNode& value) noexcept {
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        value.next=*reinterpret_cast<const uintptr_t*>(node);
        value.job=*reinterpret_cast<const uintptr_t*>(node+0xC);
        value.resource=*reinterpret_cast<const uintptr_t*>(node+0x48);
        value.root=*reinterpret_cast<void* const*>(node+0x18);
        value.issued=*reinterpret_cast<const unsigned char*>(node+0x22)!=0;
        if(!value.next||!value.root||*static_cast<const uintptr_t*>(value.root)!=base+0xBE659C)return false;
        const auto p=reinterpret_cast<uintptr_t>(value.root);
        value.ready=*reinterpret_cast<const unsigned char*>(p+0x96)!=0;
        value.terminal=*reinterpret_cast<const unsigned char*>(p+0x94)!=0;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
uintptr_t bound_texture_head(void* manager) noexcept {
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto p=reinterpret_cast<uintptr_t>(manager);
        if(!p||*reinterpret_cast<const uintptr_t*>(p)!=base+0xBF5E50)return 0;
        const auto core=*reinterpret_cast<const uintptr_t*>(base+0xDCECC8);
        if(!core||*reinterpret_cast<const unsigned char*>(core+0x8D))return 0;
        return *reinterpret_cast<const uintptr_t*>(p+0x6C);
    } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
}
unsigned eligible_bound_nested_children(void* root,void** output) noexcept {
    unsigned count=0;
    __try {
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        const auto p=reinterpret_cast<uintptr_t>(root);
        const auto first=*reinterpret_cast<const uintptr_t*>(p+0x24);
        const auto last=*reinterpret_cast<const uintptr_t*>(p+0x28);
        if(last<first||(last-first)%4||last-first>128*4)return 0;
        for(auto at=first;at<last&&count<2;at+=4){
            const auto child=*reinterpret_cast<const uintptr_t*>(at);
            if(!child||*reinterpret_cast<const uintptr_t*>(child)!=base+0xBE63E8)continue;
            const auto table=*reinterpret_cast<const uintptr_t*>(child);
            const auto step=*reinterpret_cast<const uintptr_t*>(table+0x18);
            if(step!=base+0x1FB9F0&&step!=reinterpret_cast<uintptr_t>(&progress_nested_texture_step))continue;
            if(*reinterpret_cast<const uintptr_t*>(table+0x1C)!=base+0x1F7630)continue;
            if((*reinterpret_cast<const unsigned char*>(child+0xA)&0x80)||!(*reinterpret_cast<const unsigned char*>(child+0xB)&1))continue;
            const auto definition=*reinterpret_cast<const uintptr_t*>(child+0x24);
            if(!definition||(definition&3)||(*reinterpret_cast<const uintptr_t*>(child+0x58)&1)||*reinterpret_cast<const uintptr_t*>(child+0x28))continue;
            output[count++]=reinterpret_cast<void*>(child);
        }
    } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
    return count;
}
bool read_bound_nested_result(void* child,void*& nested,bool& ready) noexcept {
    __try {
        const auto p=reinterpret_cast<uintptr_t>(child);
        const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
        if(*reinterpret_cast<const uintptr_t*>(p)!=base+0xBE63E8)return false;
        nested=*reinterpret_cast<void* const*>(p+0x28);
        ready=(*reinterpret_cast<const unsigned char*>(p+0xA)&0x80)!=0;
        return true;
    } __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
void progress_bound_nested_children(void* current_root,TextureProgressContext& context){
    if((!texture_bound_start_requested()&&!texture_progress_accounting_diagnostic())||context.tail_active||context.tail_seen_count>=2||context.progressed>=4||frame_metric_clock()-context.began>=4.0)return;
    struct Scope {bool& active;explicit Scope(bool& value):active(value){active=true;}~Scope(){active=false;}} scope(context.tail_active);
    const auto sentinel=reinterpret_cast<uintptr_t>(context.owner)+0x6C;
    auto node=bound_texture_head(context.owner);bool passed=false;
    for(unsigned scanned=0;node&&node!=sentinel&&scanned<32&&context.tail_seen_count<2;++scanned){
        if(context.progressed>=4||frame_metric_clock()-context.began>=4.0)return;
        BoundTextureNode before{};if(!read_bound_texture_node(node,before))return;
        if(before.root==current_root){if(!before.issued||before.ready||before.terminal)return;passed=true;}
        else if(passed&&before.issued&&!before.ready&&!before.terminal){
            auto** table=*reinterpret_cast<void***>(before.root);
            reinterpret_cast<void(__thiscall*)(void*)>(table[1])(before.root);
            struct Pin {void* root;void* release;~Pin(){reinterpret_cast<void(__thiscall*)(void*)>(release)(root);}} pin{before.root,table[2]};
            void* children[2]{};const auto count=eligible_bound_nested_children(before.root,children);
            for(unsigned i=0;i<count&&context.tail_seen_count<2;++i){
                if(context.progressed>=4||frame_metric_clock()-context.began>=4.0)return;
                auto* child=children[i];bool seen=false;for(unsigned j=0;j<context.tail_seen_count;++j)seen|=context.tail_seen[j]==child;
                if(seen)continue;
                BoundTextureNode live{};
                if(!read_bound_texture_node(node,live)||live.root!=before.root||live.job!=before.job||live.resource!=before.resource||!live.issued||live.ready||live.terminal)return;
                void* eligible_now[2]{};const auto now_count=eligible_bound_nested_children(before.root,eligible_now);
                bool still_eligible=false;for(unsigned j=0;j<now_count;++j)still_eligible|=eligible_now[j]==child;
                if(!still_eligible)continue;
                context.tail_seen[context.tail_seen_count++]=child;
                const auto elapsed=frame_metric_clock()-context.began;
                observe_texture_progress_limit(4,before.root,child,&context,elapsed,elapsed,nullptr,current_root);
                if(texture_bound_start_requested()){
                    ++context.progressed; // Reserve one existing shared entry before any original work.
                    auto** child_table=*reinterpret_cast<void***>(child);
                    reinterpret_cast<TextureNestedStepFn>(child_table[6])(child,false);
                    void* nested=nullptr;bool ready=false;
                    if(read_bound_nested_result(child,nested,ready))observe_texture_progress_limit(nested?8:ready?9:10,before.root,child,&context,elapsed,frame_metric_clock()-context.began,nested,current_root);
                }
            }
            BoundTextureNode after{};
            if(!read_bound_texture_node(node,after)||after.root!=before.root||after.next!=before.next||after.job!=before.job||after.resource!=before.resource)return;
        }
        node=before.next;
    }
}
