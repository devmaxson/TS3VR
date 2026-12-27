namespace finished_neighbors {
constexpr unsigned Capacity = 8; // Stock's qualified eight-lot setting.
struct Entry {
    uint64_t id{}, lastChosen{};
    uintptr_t address{};
    SimsVector3 center{};
    bool ready{};
};
struct State {
    std::array<Entry,Capacity> lots{};
    unsigned count{};
    uint64_t last{}, generation{};
    float scale{};
};
thread_local State previous{};
void clear() noexcept { if(previous.count)previous={}; }
struct Pass { bool accepted{}; ~Pass(){if(!accepted)clear();} };

// Inspect only the actual renderer passed to Stock on this thread. Never dereference
// a saved renderer or lot. Changes away from ready immediately invalidate the entry.
void observed(void* renderer) noexcept {
    if(!previous.count || !renderer)return;
    const auto facts=world_cpu_facts(renderer);
    if(!facts.valid){clear();return;}
    for(unsigned i=0;i<previous.count;++i){
        auto& e=previous.lots[i];
        if(e.address!=facts.lot)continue;
        e.ready=facts.ready && facts.stage==21;
        break;
    }
}

void append(adaptive_lots::Selection& selected,const adaptive_lots::Lot* candidates,size_t length,
            const StockExactLotRawRecord* records,unsigned protectedCount,unsigned eligibleOrdinary,
            float leave,const SimsVector3& center,float scale,bool active) noexcept {
    const auto now=GetTickCount64();
    const bool continuous=previous.generation==stereo_reference_space_generation && now>=previous.last &&
            now-previous.last<=500 && std::abs(previous.scale-scale)<.002f;
    State next{};
    next.last=now;next.generation=stereo_reference_space_generation;next.scale=scale;
    for(unsigned j=0;j<selected.count;++j){
        const auto index=selected.ordinary[j];
        const auto it=std::find_if(candidates,candidates+length,[&](const auto& v){return v.index==index;});
        if(it==candidates+length){clear();return;}
        Entry entry{it->id,now,reinterpret_cast<uintptr_t>(records[index].lot),center,false};
        if(continuous)for(unsigned i=0;i<previous.count;++i){
            const auto& old=previous.lots[i];
            if(old.address==entry.address && old.id==entry.id){entry.ready=old.ready;break;}
        }
        next.lots[next.count++]=entry;
    }
    if(continuous && active)for(unsigned i=0;i<previous.count;++i){
        if(protectedCount+selected.count>=Capacity || selected.count>=eligibleOrdinary)break;
        const auto& old=previous.lots[i];
        if(!old.ready || now<old.lastChosen || now-old.lastChosen>8000)continue;
        const auto deltaX=center.x-old.center.x,deltaY=center.y-old.center.y,deltaZ=center.z-old.center.z;
        if(deltaX*deltaX+deltaY*deltaY+deltaZ*deltaZ>9.f)continue;
        if(std::any_of(next.lots.begin(),next.lots.begin()+next.count,[&](const Entry& e){return e.id==old.id;}))continue;
        for(size_t j=0;j<length;++j){
            const auto& lot=candidates[j];
            if(lot.id!=old.id || lot.distance>leave ||
               reinterpret_cast<uintptr_t>(records[lot.index].lot)!=old.address)continue;
            selected.ordinary[selected.count++]=lot.index;
            next.lots[next.count++]=old;
            ++detail_trial::kept;
            break;
        }
    }
    previous=next;
}
}
