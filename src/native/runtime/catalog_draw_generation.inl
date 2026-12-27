// Stock keeps command parts and their UIImage references alive until the
// synchronous batch submission finishes. The UI producer copies identity only;
// the render consumer never queries a Window, layout or mutable UI property.
struct CatalogCommandVertices {uint64_t generation=0;std::vector<void*> heads;};
std::unordered_map<void*,CatalogCommandVertices> catalog_command_vertices;
std::unordered_map<void*,CatalogCommandProbe> catalog_vertex_owners;
struct StockCommandSourceRole {uint32_t owner=0;unsigned source_index=0;};
std::unordered_map<uint32_t,StockCommandSourceRole> catalog_window_owners;
std::unordered_map<uint32_t,size_t> catalog_window_command_refs;
std::unordered_set<uint32_t> catalog_command_excluded_roots,catalog_command_excluded_self;
void publish_catalog_window_owners(uint32_t owner,const std::vector<uint32_t>& windows,unsigned source_index){
    if(!owner)return;
    std::lock_guard<std::mutex> guard(catalog_command_probe_mutex);
    for(auto instance:windows)if(instance&&(catalog_window_owners.count(instance)||catalog_window_owners.size()<16384))catalog_window_owners[instance]={owner,source_index};
}
struct CatalogGpuVertex {
    std::array<unsigned char,32> bytes{};
    CatalogCommandProbe owner{};
    IDirect3DTexture9* texture=nullptr;
    bool image=false,glyph_resource=false;
};
struct CatalogGpuSubmission {
    uint64_t upload_generation=0;
    bool upload_vertices=false;
    uint32_t owner=0;
    std::vector<uint32_t> roots;
    uint32_t modal_owner=0;std::vector<uint32_t> modal_roots;bool modal_property_images=false;
    uint32_t sim_page_owner=0;
    std::vector<uint32_t> sim_page_roots;
    uint32_t queue_owner=0;
    std::vector<uint32_t> queue_roots;
    std::array<uint32_t,2> cas_owners{};
    std::array<std::vector<uint32_t>,2> cas_roots;
    std::array<uint32_t,kEditorPaneCount> editor_owners{};
    std::array<std::vector<uint32_t>,kEditorPaneCount> editor_roots;
    std::vector<CatalogGpuVertex> vertices;
    std::vector<IDirect3DTexture9*> textures;
    size_t cursor=0;
    unsigned palette_count=0;std::array<std::array<float,16>,16> palettes{};
    ~CatalogGpuSubmission(){for(auto* t:textures)t->Release();}
};
thread_local CatalogGpuSubmission* catalog_gpu_submission=nullptr;
bool catalog_upload_generation_verify(){static const bool enabled=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();return enabled;}
bool catalog_upload_vertices_enabled(){
    static const bool enabled=[] {wchar_t v[4]{};return !(GetEnvironmentVariableW(L"TS3VR_PERF_UI_UPLOAD_VERTICES",v,4)>0&&v[0]==L'0');}();
    if(FrameMetrics::ui_batch_ab_enabled())return FrameMetrics::ui_batch_mode.load(std::memory_order_relaxed)!=0;
    return FrameMetrics::ui_upload_ab_enabled()?FrameMetrics::ui_upload_mode.load(std::memory_order_relaxed)!=0:enabled;
}
bool ui_texture_scope_enabled();
bool catalog_command_is_owned(const CatalogCommandProbe& command,const std::vector<uint32_t>& roots){
    for(auto a:command.ancestors)if(a&&std::find(roots.begin(),roots.end(),a)!=roots.end())return true;
    return false;
}
void retire_catalog_command(void* command){
    FrameMetricScope metrics(FramePhase::CommandRetire,false);
    std::lock_guard<std::mutex> guard(catalog_command_probe_mutex);
    const auto metadata=catalog_command_probes.find(command);
    if(metadata!=catalog_command_probes.end()){
        const auto refs=catalog_window_command_refs.find(metadata->second.instance);
        if(refs!=catalog_window_command_refs.end()&&!--refs->second){
            catalog_window_owners.erase(refs->first);catalog_window_command_refs.erase(refs);}}
    const auto found=catalog_command_vertices.find(command);
    if(found!=catalog_command_vertices.end()){
        for(auto* h:found->second.heads){const auto v=catalog_vertex_owners.find(h);
            if(v!=catalog_vertex_owners.end()&&v->second.generation==found->second.generation)catalog_vertex_owners.erase(v);}
        catalog_command_vertices.erase(found);
    }
    catalog_command_probes.erase(command);
}
void* __fastcall observe_stock_command_destroy(void* self,void*,unsigned flags){
    retire_catalog_command(self);
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    return reinterpret_cast<void*(__thiscall*)(void*,unsigned)>(base+0x109c40)(self,flags);
}
void publish_catalog_command_vertices(void* command,const CatalogCommandProbe& metadata){
    FrameMetricScope metrics(FramePhase::CommandPublish,false);
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    // The Stock producer owns this command, its spans and heads for this
    // synchronous read only. No window/handle cache or cross-call reuse.
    const bool editor=stock_cas_text_input.load();
    OwnedStockReadableRegions<8> command_regions;
    const auto checked=[&](const void* at,size_t size){
        if(!editor)return stock_lot_representation_readable(at,size);
        return command_regions.readable(at,size,[](const void* p,PMEMORY_BASIC_INFORMATION info,SIZE_T length){
            return MemoryQueryMetrics::query(p,info,length,0,_ReturnAddress());
        });
    };
    if(!checked(command,0x28)||*static_cast<uint32_t*>(command)!=base+0xbba3dc)return;
    const auto* c=static_cast<const uint32_t*>(command);
    const uintptr_t begin=c[0x1c/4],end=c[0x20/4];
    if(end<begin||(end-begin)%20||(end-begin)/20>256||!checked(reinterpret_cast<void*>(begin),end-begin))return;
    CatalogCommandVertices next;next.generation=metadata.generation;
    for(auto p=begin;p<end;p+=20){const auto* part=reinterpret_cast<const uint32_t*>(p);
        const auto* head=reinterpret_cast<const uint32_t*>(part[4]);
        if(checked(head,4)&&*head&&part[3])next.heads.push_back(reinterpret_cast<void*>(*head));}
    retire_catalog_command(command);
    std::lock_guard<std::mutex> guard(catalog_command_probe_mutex);
    if(catalog_command_vertices.size()>=16384)return; // optional source admission fails open
    for(auto* h:next.heads)catalog_vertex_owners[h]=metadata;
    ++catalog_window_command_refs[metadata.instance];
    if(metadata.catalog_owner)catalog_window_owners[metadata.instance]={metadata.catalog_owner,metadata.source_index};
    catalog_command_vertices[command]=std::move(next);
    catalog_command_probes[command]=metadata;
}
// Limit the shortcut to owned UIImage data. Keep region diagnostics
// and their independent controls on the original query path.
bool stock_image_pages_enabled() {
    static const bool enabled=[] {
        wchar_t value[4]{};
        return !(DWORD(0)==1 && value[0]==L'0');
    }();
    return enabled && !FrameMetrics::resource_read_ab_enabled() && !FrameMetrics::resource_hint_ab_enabled();
}
struct CatalogActiveResourcePath {IUnknown* leaf=nullptr;bool glyph=false;};
template<class Read>
CatalogActiveResourcePath catalog_active_resource_path(const uint32_t* image,Read&& read){
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const bool complete=read(image,36);
    if(!complete&&!read(image,8))return {};
    if(image[0]!=base+0xbba518)return {};
    const auto* resource=reinterpret_cast<const uint32_t*>(image[1]);
    if(!read(resource,8))return {};
    if(resource[0]==base+0xbba378)return {nullptr,true};
    if(!complete)return {};
    // CompositorUtil's generated pattern UIImage owns Stock's texture-resource
    // subobject (C6B920). Its active batch still owns the renderer at +4; the
    // validated renderer and COM texture boundaries below remain identical.
    if(!read(resource,12)||(resource[0]!=base+0xc1a9d8&&resource[0]!=base+0xc1c7ac&&resource[0]!=base+0xc6b920))return {};
    const auto* renderer=reinterpret_cast<const uint32_t*>(resource[1]);
    if(!read(renderer,0x34)||(renderer[0]!=base+0xbfccec&&renderer[0]!=base+0xbe94c4))return {};
    auto* leaf=reinterpret_cast<IUnknown*>(renderer[0x30/4]);
    return {read(leaf,4)?leaf:nullptr,false};
}
void __cdecl observe_stock_batch_upload(void* renderer){
    const auto metadata_begin=frame_metrics_enabled()?frame_metric_clock():0;
    const auto base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    CatalogGpuSubmission submission;
    static std::atomic<uint64_t> next_generation{0};
    submission.upload_vertices=catalog_upload_vertices_enabled()&&ui_upload_mirror_enabled();
    if(catalog_upload_generation_verify()||submission.upload_vertices||FrameMetrics::ui_upload_ab_enabled()||FrameMetrics::ui_batch_ab_enabled())submission.upload_generation=++next_generation;
    {FrameMetricScope owner_metrics(FramePhase::CommandOwners,false);std::lock_guard<std::mutex> guard(independent_draw_mutex);submission.owner=independent_draws[0].owner;
        submission.roots=independent_draws[0].catalog_draw_roots;
        submission.modal_owner=independent_draws[1].owner;submission.modal_roots=independent_draws[1].catalog_draw_roots;submission.modal_property_images=!independent_draws[1].images.empty();
        const auto& queue=independent_draws[kQueueSource];
        if(queue.owner){
            submission.queue_owner=queue.owner;
            submission.queue_roots=queue.catalog_draw_roots;
        }
        if(sim_detail_draw_owner.load()) {
            const auto& page=independent_draws[kSimDetailSource];
            submission.sim_page_owner=page.owner;
            submission.sim_page_roots=page.catalog_draw_roots;
        }
        for(unsigned cas=0;cas<2;++cas){submission.cas_owners[cas]=independent_draws[8+cas].owner;
            submission.cas_roots[cas]=independent_draws[8+cas].catalog_draw_roots;}
        if(stock_cas_text_input.load()||stock_town_editor_input.load())for(unsigned i=0;i<kEditorPaneCount;++i){
            const auto& source=independent_draws[kEditorSourceFirst+i];
            submission.editor_owners[i]=source.owner;
            submission.editor_roots[i]=source.catalog_draw_roots;
        }
    }
    const bool editor_sources=std::any_of(submission.editor_owners.begin(),submission.editor_owners.end(),
        [](uint32_t owner){return owner!=0;});
    const auto* batch=static_cast<const uint32_t*>(renderer);
    const unsigned parts=batch[8/4],total=batch[12/4];
    submission.palette_count=batch[0x720/4];
    if(submission.palette_count<=16)for(unsigned i=0;i<submission.palette_count;++i)memcpy(submission.palettes[i].data(),reinterpret_cast<const unsigned char*>(renderer)+0x730+i*80,64);
    else submission.palette_count=0;
    static const bool sorted_root_lookup=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
    const bool sorted_roots=FrameMetrics::resource_roots_ab_enabled()?FrameMetrics::resource_roots_mode.load(std::memory_order_relaxed)!=0:sorted_root_lookup;
    if(sorted_roots){
        std::sort(submission.roots.begin(),submission.roots.end());
        std::sort(submission.modal_roots.begin(),submission.modal_roots.end());
        for(auto& roots:submission.cas_roots)std::sort(roots.begin(),roots.end());
    }
    const auto owns=[&](const CatalogCommandProbe& command,const std::vector<uint32_t>& roots){
        if(!sorted_roots)return catalog_command_is_owned(command,roots);
        bool current=false;for(auto a:command.ancestors)if(a&&std::binary_search(roots.begin(),roots.end(),a)){current=true;break;}
        static const bool verify=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
        static unsigned compared=0,mismatches=0;
        if(verify&&compared<65536){const bool original=catalog_command_is_owned(command,roots);mismatches+=original!=current;
            if(++compared==65536)Log::instance().write("resource-root-verify","compared=65536 mismatches="+std::to_string(mismatches));return original;}
        return current;
    };
    static const bool resource_detail=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
    bool owned=false;
    if(parts<=64&&total<=32768){
        struct Part {const uint32_t* words=nullptr;CatalogCommandProbe command{};IDirect3DTexture9* texture=nullptr;bool current=false,glyph_resource=false;IUnknown* leaf=nullptr;};
        std::array<Part,64> current_parts{};
        {FrameMetricScope resource_metrics(FramePhase::CommandResources,false);
        // All native resources remain owned by the original synchronous batch.
        // Finish every protection/type read before making any COM/Stock call.
        // No validated range, pointer interpretation or owner survives this scope.
        static const bool read_regions=[] {wchar_t v[4]{};const bool enabled=!(GetEnvironmentVariableW(L"TS3VR_PERF_RESOURCE_READ_PHASE",v,4)>0&&v[0]==L'0');Log::instance().write("catalog-resource-read-phase","enabled="+std::to_string(enabled));return enabled;}();
        static const bool verify_regions=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
        const bool use_regions=FrameMetrics::resource_read_ab_enabled()?FrameMetrics::resource_read_mode.load(std::memory_order_relaxed)!=0:read_regions;
        {FrameMetricScope native_resources(FramePhase::CommandNativeResources);
        {OwnedStockReadableRegions<64> read_scope;
        static thread_local FreshMemoryQueryHints<16> probe_hints;
        static const bool hints_enabled=[] {wchar_t v[4]{};return GetEnvironmentVariableW(L"TS3VR_PERF_RESOURCE_QUERY_HINTS",v,4)>0&&v[0]==L'1';}();
        const bool use_hints=FrameMetrics::resource_hint_ab_enabled()?FrameMetrics::resource_hint_mode.load(std::memory_order_relaxed)!=0:hints_enabled;
        static const bool verify_hints=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();
        static thread_local std::array<uint64_t,16> hint_compared{},hint_mismatches{},hint_source_probes{};unsigned active_resource_source=15;
        const bool image_pages=stock_image_pages_enabled() && !use_hints && !verify_hints && !verify_regions;
        static uint64_t verified=0,mismatches=0;
        const auto read=[&](const void* p,size_t n){
            if(!use_regions)return stock_lot_representation_readable(p,n);
            const auto probes_before=use_hints&&verify_hints?probe_hints.accepted_probes():0;
            const bool result=read_scope.readable(p,n,[&](const void* a,PMEMORY_BASIC_INFORMATION m,SIZE_T z){
                const auto fresh=[](const void* at,PMEMORY_BASIC_INFORMATION info,SIZE_T size){return MemoryQueryMetrics::query(at,info,size,6,_ReturnAddress());};
                return use_hints?probe_hints.query(a,m,z,fresh):fresh(a,m,z);
            },image_pages);
            if(use_hints&&verify_hints&&stereo_spatial_gameplay_latched&&active_resource_source<16&&hint_compared[active_resource_source]<4096){
                const bool original=stock_lot_representation_readable(p,n);auto& compared=hint_compared[active_resource_source];auto& mismatches=hint_mismatches[active_resource_source];
                hint_source_probes[active_resource_source]+=probe_hints.accepted_probes()-probes_before;
                ++compared;mismatches+=result!=original;
                if(compared==1||compared==4096)Log::instance().write("resource-query-hint-verify","source="+std::to_string(active_resource_source)+" compared="+std::to_string(compared)+" mismatches="+std::to_string(mismatches)+" current_OS_probes="+std::to_string(hint_source_probes[active_resource_source])+" total_OS_probes="+std::to_string(probe_hints.accepted_probes())+" stale_hint_fallbacks="+std::to_string(probe_hints.fallback_probes()));
                return original;
            }
            if(verify_regions&&stereo_spatial_gameplay_latched&&verified<4096){const bool fresh=stock_lot_representation_readable(p,n);mismatches+=result!=fresh;
                if(++verified==4096)Log::instance().write("catalog-resource-read-phase-verify","compared=4096 mismatches="+std::to_string(mismatches));return fresh;}
            return result;
        };
        for(unsigned part=0;part<parts;++part){const auto* p=batch+0x11c/4+part*6;
            const auto ownership_begin=resource_detail?frame_metric_clock():0;
            CatalogCommandProbe command;
            {std::lock_guard<std::mutex> guard(catalog_command_probe_mutex);
                const auto found=catalog_vertex_owners.find(reinterpret_cast<void*>(p[3]));
                if(found!=catalog_vertex_owners.end()){command=found->second;
                    const auto role=catalog_window_owners.find(command.instance);
                    if(!command.catalog_owner&&role!=catalog_window_owners.end()){
                        command.catalog_owner=role->second.owner;command.source_index=role->second.source_index;}
                    // The command route obeys the same genuine Puck-owner
                    // exclusions as property publication. A Catalog ancestor
                    // cannot grant its redundant HUD descendant back in.
                    if(command.source_index==0){bool excluded=catalog_command_excluded_self.count(command.instance)!=0;
                        for(auto a:command.ancestors)excluded|=catalog_command_excluded_roots.count(a)!=0;
                        if(excluded)command={};}}}
            for(unsigned cas=0;cas<2;++cas)if(submission.cas_owners[cas]&&owns(command,submission.cas_roots[cas])){
                command.catalog_owner=submission.cas_owners[cas];command.source_index=8+cas;break;}
            // Nearest owned ancestor wins when a CAS page is under a sheet.
            // Use this same ownership for texture, glyph and input bounds.
            if(editor_sources)for(auto ancestor:command.ancestors) {
                if(!ancestor)break;
                unsigned i=0;
                for(;i<kEditorPaneCount;++i){
                    const auto& roots=submission.editor_roots[i];
                    if(submission.editor_owners[i]&&std::find(roots.begin(),roots.end(),ancestor)!=roots.end()){
                        command.catalog_owner=submission.editor_owners[i];
                        command.source_index=kEditorSourceFirst+i;
                        break;
                    }
                }
                if(i!=kEditorPaneCount)break;
            }
            // Item grids and clipped fills can generate drawables that have
            // no image on the owning control. Their Stock draw commands still
            // belong to the selected page, including its detached grid cells.
            if(submission.sim_page_owner && catalog_command_is_owned(command,submission.sim_page_roots)) {
                command.catalog_owner=submission.sim_page_owner;
                command.source_index=kSimDetailSource;
            }
            // Stock draws the detached tone list's labels independently of
            // the ComboBox backdrop. They must follow the same live owner.
            if(submission.queue_owner && catalog_command_is_owned(command,submission.queue_roots)){
                command.catalog_owner=submission.queue_owner;
                command.source_index=kQueueSource;
            }
            // The currently active genuine modal can render commands without
            // ordinary Drawable properties (native ComboBox list). Join its
            // immutable command ancestry to the UI-owner-published identity.
            if(submission.modal_owner&&owns(command,submission.modal_roots)){
                command.catalog_owner=submission.modal_owner;command.source_index=1;
            }
            const bool current=command.catalog_owner||owns(command,submission.roots);
            owned|=current;
            if(ownership_begin)FrameMetrics::add(FramePhase::ResourceOwnership,frame_metric_clock()-ownership_begin,0);
            const auto path_begin=resource_detail?frame_metric_clock():0;
            active_resource_source=command.catalog_owner?command.source_index:0;
            const auto path=current&&p[4]?catalog_active_resource_path(reinterpret_cast<uint32_t*>(p[4]),read):CatalogActiveResourcePath{};
            if(path_begin)FrameMetrics::add(FramePhase::ResourcePath,frame_metric_clock()-path_begin,0);
            IDirect3DTexture9* texture=nullptr;
            static unsigned modal_resource_logs=0;
            if(command.source_index==1&&current&&!submission.modal_property_images&&modal_resource_logs<24){++modal_resource_logs;
                std::ostringstream log;log<<"instance="<<command.instance<<" owner="<<command.catalog_owner<<" image="<<reinterpret_cast<void*>(p[4])<<" texture="<<texture;
                if(p[4]&&stock_lot_representation_readable(reinterpret_cast<void*>(p[4]),36)){
                    const auto* im=reinterpret_cast<const uint32_t*>(p[4]);log<<" words=";
                    for(unsigned i=0;i<9;++i)log<<std::hex<<im[i]<<',';
                    const auto* res=reinterpret_cast<const uint32_t*>(im[1]);
                    if(stock_lot_representation_readable(res,16)){log<<" resource=";for(unsigned i=0;i<4;++i)log<<std::hex<<res[i]<<',';}
                }
                Log::instance().write("modal-active-command-resource",log.str());
            }
            current_parts[part]={p,command,texture,current,path.glyph,path.leaf};
        }}} // protection-region scope ends before the first COM call
        {FrameMetricScope com_resources(FramePhase::CommandComResources);
        std::array<std::pair<IUnknown*,IDirect3DTexture9*>,64> interfaces{};unsigned interface_count=0;
        const bool scoped_interfaces=ui_texture_scope_enabled();
        for(unsigned part=0;part<parts;++part){auto& current=current_parts[part];bool found=false;
            if(current.leaf&&scoped_interfaces)for(unsigned i=0;i<interface_count;++i)if(interfaces[i].first==current.leaf){current.texture=interfaces[i].second;found=true;break;}
            if(current.leaf&&!found){
                // All native type/protection reads above still run. Only the
                // immutable COM interface result is shared by parts in this
                // original synchronous batch. Its one strong ref lives until
                // submission ends; no native resource key survives that call.
                current.leaf->QueryInterface(__uuidof(IDirect3DTexture9),reinterpret_cast<void**>(&current.texture));
                if(current.texture)submission.textures.push_back(current.texture);
                if(scoped_interfaces)interfaces[interface_count++]={current.leaf,current.texture};
            }
        }}}
        // Unowned batches previously copied every linked vertex and then
        // discarded the result. The original Stock draw still runs unchanged.
        if(owned){
        FrameMetricScope vertex_metrics(FramePhase::CommandVertices,false);
        submission.vertices.reserve(total);
        uint64_t part_vertices=0;for(unsigned part=0;part<parts;++part)part_vertices+=current_parts[part].words[1];
        submission.upload_vertices=submission.upload_vertices&&part_vertices==total;
        if(submission.upload_vertices&&!catalog_upload_generation_verify()){
            // 723F50 concatenates these exact active part counts in order,
            // writing position/color/UV to its original 32-byte VB stream.
            // Join that *successful current write* at Draw, rather than
            // dereferencing the same linked native vertices a second time.
            // Native resource checks above, command/head ownership, current
            // texture identity, the palette and every triangle gate remain.
            for(unsigned part=0;part<parts;++part){const auto& current_part=current_parts[part];const auto* p=current_part.words;
                CatalogGpuVertex v;v.owner=current_part.current?current_part.command:CatalogCommandProbe{};v.texture=current_part.texture;v.image=p[4]!=0;v.glyph_resource=current_part.glyph_resource;
                memcpy(v.bytes.data()+12,batch+0x1c/4+part,4);
                submission.vertices.insert(submission.vertices.end(),p[1],v);
            }
        }else{
        struct Region {uintptr_t begin=0,end=0;};std::array<Region,4> regions{};unsigned next_region=0;
        const auto readable_current_vertex=[&](const void* address,size_t size){
            if(!address||!size)return false;const auto at=reinterpret_cast<uintptr_t>(address);
            for(const auto& r:regions)if(at>=r.begin&&at<=r.end&&size<=r.end-at)return true;
            MEMORY_BASIC_INFORMATION info{};
            if(!MemoryQueryMetrics::query(address,&info,sizeof(info),1,_ReturnAddress())||info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
            const auto end=reinterpret_cast<uintptr_t>(info.BaseAddress)+info.RegionSize;
            if(at>end||size>end-at)return false;
            regions[next_region++%regions.size()]={reinterpret_cast<uintptr_t>(info.BaseAddress),end};return true;
        };
        // Stock owns these linked command vertices throughout this synchronous
        // active batch. Cache only committed readable regions within that copy,
        // never Window snapshots, command bytes or resources across generations.
        for(unsigned part=0;part<parts;++part){const auto& current_part=current_parts[part];const auto* p=current_part.words;
            auto* vertex=reinterpret_cast<const uint32_t*>(p[3]);
            for(unsigned n=0;n<p[1]&&submission.vertices.size()<total;++n){
                if(!readable_current_vertex(vertex,36)){submission.vertices.clear();break;}
                CatalogGpuVertex v;v.owner=current_part.current?current_part.command:CatalogCommandProbe{};v.texture=current_part.texture;v.image=p[4]!=0;v.glyph_resource=current_part.glyph_resource;
                // This is exactly Stock 723F50's 32-byte vertex upload, not a
                // synthesized mesh. Validate these bytes against the D3D draw.
                memcpy(v.bytes.data(),vertex+2,12);
                memcpy(v.bytes.data()+12,batch+0x1c/4+part,4);
                memcpy(v.bytes.data()+16,vertex+5,16);
                submission.vertices.push_back(v);vertex=reinterpret_cast<const uint32_t*>(vertex[0]);
            }
            if(submission.vertices.empty()&&p[1])break;
        }
        }
        }
    }
    if(submission.vertices.size()!=total)submission.vertices.clear();
    if(catalog_append_probe_budget.load()&&GetTickCount64()<catalog_command_probe_until.load()){
        --catalog_append_probe_budget;std::ostringstream out;out<<"present="<<presents.load()<<" source="<<submission.owner<<" total="<<total<<" parts="<<parts<<" copied="<<submission.vertices.size()<<" palettes="<<submission.palette_count<<" owned="<<owned<<" roots=";
        for(auto r:submission.roots)out<<r<<',';
        for(unsigned cas=0;cas<2;++cas){out<<" cas"<<cas<<'='<<submission.cas_owners[cas]<<':';for(auto r:submission.cas_roots[cas])out<<r<<',';}out<<" records=";
        for(unsigned n=0;n<parts&&n<64;++n){const auto* part=batch+0x11c/4+n*6;std::lock_guard<std::mutex> guard(catalog_command_probe_mutex);const auto it=catalog_vertex_owners.find(reinterpret_cast<void*>(part[3]));
            out<<'['<<reinterpret_cast<void*>(part[3])<<':'<<part[1]<<':'<<reinterpret_cast<void*>(part[4]);if(it!=catalog_vertex_owners.end()){out<<':'<<it->second.instance<<'/'<<it->second.generation<<':';for(auto a:it->second.ancestors)if(a)out<<a<<',';}out<<']';}
        Log::instance().write("catalog-active-batch-generation",out.str());
    }
    const auto previous=catalog_gpu_submission;
    catalog_gpu_submission=owned&&!submission.vertices.empty()?&submission:nullptr;
    if(metadata_begin)FrameMetrics::add(FramePhase::CommandUploadMetadata,frame_metric_clock()-metadata_begin,0);
    {FrameMetricScope metrics(FramePhase::CommandSubmit,false);reinterpret_cast<void(__thiscall*)(void*)>(base+0x323f50)(renderer);}
    catalog_gpu_submission=previous;
}
