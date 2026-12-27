#pragma once
#include <windows.h>
#include <algorithm>
#include <cstdint>
namespace ts3vr {
// Copy an owned Stock UTF-16 value before its property arena retires. Only
// validate contiguous readable spans in this call; never retain a region or
// text snapshot across calls. Preserve truncation at the first unreadable span.
template<class Query>
size_t copy_readable_utf16(const wchar_t* source,wchar_t* output,size_t capacity,Query query){
 if(!output||capacity==0)return 0;output[0]=0;if(!source)return 0;
 size_t count=0;
 while(count<capacity-1){
  const uintptr_t at=reinterpret_cast<uintptr_t>(source+count);MEMORY_BASIC_INFORMATION region{};
  if(!query(reinterpret_cast<const void*>(at),&region,sizeof(region))||region.State!=MEM_COMMIT||
     (region.Protect&(PAGE_GUARD|PAGE_NOACCESS)))break;
  const uintptr_t begin=reinterpret_cast<uintptr_t>(region.BaseAddress),end=begin+region.RegionSize;
  if(end<begin||at<begin||at>=end)break;
  const size_t n=(std::min)(capacity-1-count,size_t((end-at)/sizeof(wchar_t)));if(!n)break;
  for(size_t i=0;i<n;++i){const auto ch=source[count];if(!ch){output[count]=0;return count;}output[count++]=ch;}
 }
 output[count]=0;return count;
}
inline size_t copy_readable_utf16(const wchar_t* source,wchar_t* output,size_t capacity){
 return copy_readable_utf16(source,output,capacity,[](const void* p,PMEMORY_BASIC_INFORMATION m,SIZE_T n){return VirtualQuery(p,m,n);});
}
}
