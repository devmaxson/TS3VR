#pragma once
#include <windows.h>
#include <array>
#include <cstdint>
namespace ts3vr {
// Untrusted numeric probe locations ONLY. No protection/permission result,
// native resource, pointer interpretation or ownership is reused. Each hit
// still performs a CURRENT OS query. The existing callback-local read scope
// checks the returned committed/protection/bounds proof exactly as before.
// A stale hint cannot admit anything: noncovering/failed probes use the exact
// original query address. In particular, freed/reprotected pages stay rejected.
template<size_t Capacity=16> class FreshMemoryQueryHints {
    static_assert(Capacity>0,"A query-location hint table needs a slot");
    struct Hint {uintptr_t begin=0,end=0;};
    std::array<Hint,Capacity> hints_{};size_t next_=0;
    uint64_t accepted_=0,fallback_=0;
    static bool readable_region(const MEMORY_BASIC_INFORMATION& m,uintptr_t& begin,uintptr_t& end) {
        begin=reinterpret_cast<uintptr_t>(m.BaseAddress);
        if(!begin||!m.RegionSize||m.RegionSize>UINTPTR_MAX-begin||m.State!=MEM_COMMIT||(m.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        end=begin+m.RegionSize;return true;
    }
    void remember(const MEMORY_BASIC_INFORMATION& m) {
        uintptr_t begin=0,end=0;if(!readable_region(m,begin,end))return;
        for(auto& h:hints_)if(h.end==end){if(!h.begin||begin<h.begin)h.begin=begin;return;}
        hints_[next_++%Capacity]={begin,end};
    }
public:
    uint64_t accepted_probes() const{return accepted_;}
    uint64_t fallback_probes() const{return fallback_;}
    template<class Query> SIZE_T query(const void* address,PMEMORY_BASIC_INFORMATION output,SIZE_T bytes,Query&& fresh) {
        if(!address||!output||bytes<sizeof(*output))return fresh(address,output,bytes);
        const auto at=reinterpret_cast<uintptr_t>(address);Hint* selected=nullptr;
        for(auto& h:hints_)if(h.begin&&at>=h.begin&&at<h.end&&(!selected||h.begin<selected->begin))selected=&h;
        const DWORD incoming=GetLastError();
        if(selected){
            MEMORY_BASIC_INFORMATION current{};
            const auto result=fresh(reinterpret_cast<const void*>(selected->begin),&current,sizeof(current));
            uintptr_t begin=0,end=0;
            if(result==sizeof(current)&&readable_region(current,begin,end)&&at>=begin&&at<end){
                *output=current;++accepted_;remember(current);SetLastError(incoming);return result;
            }
            *selected={};++fallback_;SetLastError(incoming);
        }
        const auto result=fresh(address,output,bytes);const DWORD error=GetLastError();
        if(result==sizeof(*output))remember(*output);
        SetLastError(error);return result;
    }
};
}
