#pragma once
#include <windows.h>
#include <psapi.h>
#include <array>
#include <cstdint>

namespace ts3vr {
// An affirmative answer is limited to one currently resident, unshared
// 4 KiB page. A miss is inconclusive, never a rejection: the original
// VirtualQuery path still handles faults, split fields and guard pages.
inline bool resident_stock_image_field(const void* address,size_t bytes) {
    constexpr uintptr_t mask=4095;
    const auto at=reinterpret_cast<uintptr_t>(address);
    if(at<=mask || at>UINTPTR_MAX-mask || !bytes || bytes-1>mask-(at&mask))return false;
    const DWORD saved=GetLastError();
    static const bool supported=[]{
        SYSTEM_INFO si{};GetSystemInfo(&si);
        return si.dwPageSize==4096;
    }();
    PSAPI_WORKING_SET_EX_INFORMATION page{};
    page.VirtualAddress=const_cast<void*>(address);
    const BOOL ok=supported && K32QueryWorkingSetEx(GetCurrentProcess(),&page,sizeof(page));
    SetLastError(saved);
    const auto& a=page.VirtualAttributes;
    return ok && a.Valid && !a.Bad && !a.LargePage && !a.Shared &&
           (a.Win32Protection==PAGE_READWRITE || a.Win32Protection==PAGE_READONLY);
}


// Only for fields/resources held by one synchronous original Stock callback.
// No instance may survive that callback or validate unrelated mutable Windows.
template<size_t Capacity>
class OwnedStockReadableRegions {
    static_assert(Capacity>0,"An owned read scope needs at least one region slot");
    struct Region {uintptr_t begin=0,end=0;};
    std::array<Region,Capacity> regions_{};
    size_t next_=0,count_=0;
public:
    // Join only completed OS validation from the SAME synchronous owned read
    // phase. This transfers no pointer/value ownership and outlives no callback.
    void merge_owned(const OwnedStockReadableRegions& source){
        for(size_t i=0;i<source.count_;++i){regions_[next_++%Capacity]=source.regions_[i];if(count_<Capacity)++count_;}
    }
    template<class Query>
    bool readable(const void* address,size_t size,Query&& query,bool image_field=false) {
        if(!address||!size)return false;
        const auto at=reinterpret_cast<uintptr_t>(address);
        for(size_t i=0;i<count_;++i){
            const auto& r=regions_[i];
            if(at>=r.begin&&at<r.end&&size<=r.end-at)return true;
        }
        if(image_field && resident_stock_image_field(address,size)){
            // This local read phase may reuse only the one page it checked.
            const auto page=at&~uintptr_t(4095);
            regions_[next_++%Capacity]={page,page+4096};
            if(count_<Capacity)++count_;
            return true;
        }
        MEMORY_BASIC_INFORMATION info{};
        if(!query(address,&info,sizeof(info))||info.State!=MEM_COMMIT||
           (info.Protect&(PAGE_GUARD|PAGE_NOACCESS)))return false;
        const auto begin=reinterpret_cast<uintptr_t>(info.BaseAddress);
        if(info.RegionSize>UINTPTR_MAX-begin)return false;
        const auto end=begin+info.RegionSize;
        if(at<begin||at>=end||size>end-at)return false;
        regions_[next_++%Capacity]={begin,end};
        if(count_<Capacity)++count_;
        return true;
    }
};
// OS-only read validation for addresses held by one synchronous Stock caller.
// No worker dereferences Stock fields, invokes Stock/COM, or outlives this
// function. Failed worker creation and unproved regions use the serial path.
template<size_t Capacity>
bool prefetch_owned_stock_regions(OwnedStockReadableRegions<Capacity>& destination,
                                 const uintptr_t* addresses,size_t count,size_t bytes,
                                 bool parallel){
    struct ValidationWork {const uintptr_t* addresses;size_t begin,end,bytes;OwnedStockReadableRegions<Capacity> regions;};
    ValidationWork pending{addresses,count/2,count,bytes};
    PTP_WORK work=nullptr;
    if(parallel&&count>=16&&count<=128)work=CreateThreadpoolWork(
        [](PTP_CALLBACK_INSTANCE,void* context,PTP_WORK){auto& p=*static_cast<ValidationWork*>(context);
            for(size_t i=p.begin;i<p.end;++i)p.regions.readable(reinterpret_cast<const void*>(p.addresses[i]),p.bytes,
                [](const void* a,PMEMORY_BASIC_INFORMATION m,SIZE_T n){return VirtualQuery(a,m,n);});
        },&pending,nullptr);
    struct JoinWork {PTP_WORK work;~JoinWork(){if(work){WaitForThreadpoolWorkCallbacks(work,FALSE);CloseThreadpoolWork(work);}}} joined{work};
    if(work)SubmitThreadpoolWork(work);
    for(size_t i=0;i<(work?pending.begin:count);++i)destination.readable(reinterpret_cast<const void*>(addresses[i]),bytes,
        [](const void* a,PMEMORY_BASIC_INFORMATION m,SIZE_T n){return VirtualQuery(a,m,n);});
    if(work){WaitForThreadpoolWorkCallbacks(work,FALSE);destination.merge_owned(pending.regions);}
    return work!=nullptr;
}

}
