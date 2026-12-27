namespace selector_work {
thread_local SelectorResidentPages* live{};
thread_local bool auditing{};
uint64_t covered{};
bool certified(const void* address,size_t bytes) {
    if(!live || owner_inputs::pageRejects || !live->covers(address,bytes))return false;
    if(auditing || (++covered & 1023)==0) {
        ++owner_inputs::pageChecks;
        if(!stock_lot_representation_readable(address,bytes)){
            ++owner_inputs::pageRejects;
            return false;
        }
    }
    return !auditing;
}
bool check(const void* address,size_t bytes) {
    return certified(address,bytes) || stock_lot_representation_readable(address,bytes);
}
struct Scope {
    SelectorResidentPages* saved=live;
    bool savedAudit=auditing;
    Scope(){live=nullptr;auditing=false;}
    ~Scope(){live=saved;auditing=savedAudit;}
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
};
}

