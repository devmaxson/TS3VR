#pragma once
#include <windows.h>
#include <psapi.h>
#include <array>
#include <algorithm>
#include <cstdint>

namespace ts3vr {
// Lives only within the synchronous Stock selector that owns the live objects.
// Windows supplies one protection result per resident page. A range crossing
// a page boundary is always handled by the original contiguous-region test.
class SelectorResidentPages {
    static constexpr size_t MaxBatch=128,Slots=512;
    std::array<uintptr_t,Slots> accepted{};
    uintptr_t mask{};
    static size_t index(uintptr_t key) {return ((key>>12)*2654435761u)&(Slots-1);}
public:
    unsigned calls{},examined{},admitted{};
    SelectorResidentPages() {
        static const uintptr_t pageMask=[] {
            SYSTEM_INFO info{};GetSystemInfo(&info);
            return info.dwPageSize==4096?uintptr_t(4095):uintptr_t(0);
        }();
        mask=pageMask;
    }
    bool load(const std::array<uintptr_t,MaxBatch>& inputs,size_t count) {
        if(!mask || count>MaxBatch)return false;
        std::array<uintptr_t,MaxBatch> pages{};
        for(size_t i=0;i<count;++i)pages[i]=inputs[i]&~mask;
        std::sort(pages.begin(),pages.begin()+count);
        const auto n=size_t(std::unique(pages.begin(),pages.begin()+count)-pages.begin());
        if(!n)return true;
        std::array<PSAPI_WORKING_SET_EX_INFORMATION,MaxBatch> records{};
        for(size_t i=0;i<n;++i)records[i].VirtualAddress=reinterpret_cast<void*>(pages[i]);
        ++calls;examined+=unsigned(n);
        const DWORD saved=GetLastError();
        const BOOL ok=K32QueryWorkingSetEx(GetCurrentProcess(),records.data(),DWORD(n*sizeof(records[0])));
        SetLastError(saved);
        if(!ok)return false;
        for(size_t i=0;i<n;++i){
            const auto& x=records[i].VirtualAttributes;
            if(!pages[i] || !x.Valid || x.Bad || x.Shared || x.LargePage ||
               (x.Win32Protection!=PAGE_READWRITE && x.Win32Protection!=PAGE_READONLY))continue;
            const auto key=pages[i];
            auto slot=index(key);
            for(size_t p=0;p<Slots;++p,slot=(slot+1)&(Slots-1)){
                if(accepted[slot]==key)break;
                if(!accepted[slot]){accepted[slot]=key;++admitted;break;}
            }
        }
        return true;
    }
    bool covers(const void* address,size_t bytes) const {
        const auto a=reinterpret_cast<uintptr_t>(address);
        if(!a || !bytes || !mask || bytes-1>mask-(a&mask))return false;
        const uintptr_t key=a&~mask;
        if(!key)return false;
        auto slot=index(key);
        for(size_t p=0;p<Slots;++p,slot=(slot+1)&(Slots-1)){
            if(!accepted[slot])return false;
            if(accepted[slot]==key)return true;
        }
        return false;
    }
};
}

