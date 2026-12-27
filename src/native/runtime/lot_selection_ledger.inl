// Numeric, bounded selector-change evidence. Original selector and callbacks run once.
bool lot_selection_ledger_enabled(){
    static const bool enabled=[] {wchar_t v[4]{};
        return DWORD(0)>0&&v[0]==L'1';}();
    return enabled;
}
struct LotSelectionLedgerRow {
    uintptr_t lot=0,renderer=0;float distance_sq=0,rank=0;int state=0;
    unsigned ordinal=~0u,stage=~0u,request=0;
    bool selected=false,within=false,visible=false,geometry_outside=false,renderer_valid=false;
    SimsVector3 origin{},low{},high{};SimsVector4 sphere{};
};
struct LotSelectionLedgerEvent {
    std::atomic<bool> ready{false};uint64_t present=0,generation=0;unsigned count=0,cap=0;
    double qpc=0;float radius=0;bool pose_valid=false;
    SimsVector3 center{},interest{};
    std::array<LotSelectionLedgerRow,128> rows{};
};
std::array<LotSelectionLedgerEvent,1024> lot_selection_ledger{};
std::atomic<unsigned> lot_selection_ledger_reserved{0};
void record_lot_selection_ledger(bool pose_valid,const SimsVector3& center,const SimsVector3& interest,
                                 const LotEyeSides& geometry) noexcept {
    if(!lot_selection_ledger_enabled()||!stereo_spatial_gameplay_latched||
       !stock_exact_lot_admission_context.valid||stock_exact_lot_admission_record_count>128)return;
    const auto& ctx=stock_exact_lot_admission_context;
    std::array<uintptr_t,8> current{};size_t selected=0;
    for(size_t i=0;i<stock_exact_lot_admission_record_count;++i)
        if(stock_exact_lot_admission_records[i].selected){
            if(selected==current.size())return;
            current[selected++]=reinterpret_cast<uintptr_t>(stock_exact_lot_admission_records[i].lot);
        }
    // Compare membership rather than small ordinal swaps. Addresses here are numeric
    // evidence only and are never dereferenced on a later callback.
    std::sort(current.begin(),current.end());
    static std::array<uintptr_t,8> previous{};static bool started=false;
    if(started&&current==previous)return;previous=current;started=true;
    const auto index=lot_selection_ledger_reserved.fetch_add(1,std::memory_order_relaxed);
    if(index>=lot_selection_ledger.size())return;
    auto& e=lot_selection_ledger[index];e.present=presents.load();e.qpc=frame_metric_clock();
    e.generation=ctx.generation;e.cap=ctx.stock_cap;e.radius=ctx.stock_radius;
    e.pose_valid=pose_valid;e.center=center;e.interest=interest;e.count=static_cast<unsigned>(stock_exact_lot_admission_record_count);
    for(size_t i=0;i<e.count;++i) {
        const auto& snapshot=stock_exact_lot_admission_records[i];auto& row=e.rows[i];
        row.lot=reinterpret_cast<uintptr_t>(snapshot.lot);row.distance_sq=snapshot.raw_distance_sq;row.rank=snapshot.rank;
        row.state=snapshot.transient_state;row.ordinal=snapshot.selected_ordinal;row.selected=snapshot.selected!=0;
        row.within=snapshot.within_radius!=0;row.visible=snapshot.hmd_visible!=0;
        const auto* lot=static_cast<const unsigned char*>(snapshot.lot);
        if(!stock_lot_representation_readable(lot,0x368))continue;
        std::memcpy(&row.low,lot+0x230,sizeof(row.low));std::memcpy(&row.high,lot+0x240,sizeof(row.high));
        const auto* r=*reinterpret_cast<const unsigned char*const*>(lot+0x364);
        row.renderer=reinterpret_cast<uintptr_t>(r);
        if(!stock_lot_representation_readable(r,0x37c)||
           *reinterpret_cast<const unsigned char*const*>(r+0x18)!=lot)continue;
        row.renderer_valid=true;row.stage=*reinterpret_cast<const unsigned*>(r+0x24);row.request=*reinterpret_cast<const unsigned*>(r+0x2c);
        std::memcpy(&row.origin,r+0x1a0,sizeof(row.origin));
        const auto* proxy=*reinterpret_cast<const unsigned char*const*>(r+0x378);
        if(stock_lot_representation_readable(proxy,0x80))std::memcpy(&row.sphere,proxy+0x70,sizeof(row.sphere));
        row.geometry_outside=geometry.outside_both(lot,r);
    }
    e.ready.store(true,std::memory_order_release);
}
void seal_lot_selection_ledger() noexcept {
    if(!lot_selection_ledger_enabled())return;
    try {
        wchar_t dir[32768]{};const auto n=DWORD(0);if(!n||n>=32768)return;
        std::ofstream out(std::filesystem::path(dir)/L"lot-selection-ledger.csv");
        out<<"# numeric_membership_changes_only;bounded1024x128;reserved="<<lot_selection_ledger_reserved.load()<<"\n";
        out<<"event,present,qpc_ms,generation,cap,radius,pose_valid,center_x,center_y,center_z,interest_x,interest_y,interest_z,row,lot,renderer,distance_sq,rank,state,selected,ordinal,within,visible,geometry_outside,renderer_valid,stage,request,origin_x,origin_y,origin_z,low_x,low_y,low_z,high_x,high_y,high_z,sphere_x,sphere_y,sphere_z,sphere_r\n"<<std::fixed<<std::setprecision(6);
        for(size_t index=0;index<lot_selection_ledger.size();++index){const auto& e=lot_selection_ledger[index];if(!e.ready.load(std::memory_order_acquire))continue;
            for(unsigned i=0;i<e.count;++i){const auto& r=e.rows[i];out<<index<<','<<e.present<<','<<e.qpc<<','<<e.generation<<','<<e.cap<<','<<e.radius<<','<<e.pose_valid<<','<<e.center.x<<','<<e.center.y<<','<<e.center.z<<','<<e.interest.x<<','<<e.interest.y<<','<<e.interest.z<<','<<i<<','<<r.lot<<','<<r.renderer<<','<<r.distance_sq<<','<<r.rank<<','<<r.state<<','<<r.selected<<','<<r.ordinal<<','<<r.within<<','<<r.visible<<','<<r.geometry_outside<<','<<r.renderer_valid<<','<<r.stage<<','<<r.request<<','<<r.origin.x<<','<<r.origin.y<<','<<r.origin.z<<','<<r.low.x<<','<<r.low.y<<','<<r.low.z<<','<<r.high.x<<','<<r.high.y<<','<<r.high.z<<','<<r.sphere.x<<','<<r.sphere.y<<','<<r.sphere.z<<','<<r.sphere.w<<'\n';}
        }
    }catch(...){}
}
