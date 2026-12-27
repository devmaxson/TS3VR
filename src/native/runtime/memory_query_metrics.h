#pragma once
#include "log.h"
#include <windows.h>
#include <array>
#include <algorithm>
#include <sstream>
namespace ts3vr {
// Opt-in bounded observation of existing memory-safety queries. No cache,
// pointer admission change, extra Stock query, or ownership mutation.
struct MemoryQueryMetrics {
 struct Bucket {uintptr_t caller=0;unsigned kind=0;uint64_t calls=0;double sum=0,max=0;};
 struct State {std::array<Bucket,96> buckets{};uint64_t overflow=0;ULONGLONG tick=GetTickCount64();};
 static bool enabled(){static const bool yes=[] {wchar_t v[4]{};return DWORD(0)>0&&v[0]==L'1';}();static const auto end=GetTickCount64()+1200000;return yes&&GetTickCount64()<end;}
 static State& state(){thread_local State s;return s;}
 static double clock(){static const double f=[] {LARGE_INTEGER x{};QueryPerformanceFrequency(&x);return double(x.QuadPart);}();LARGE_INTEGER x{};QueryPerformanceCounter(&x);return 1000.*double(x.QuadPart)/f;}
 static void record(unsigned kind,void* caller,double ms){auto& s=state();const auto now=GetTickCount64();
  if(now-s.tick>=10000){std::ostringstream o;o<<"thread="<<GetCurrentThreadId()<<" window_ms="<<now-s.tick<<" overflow="<<s.overflow<<" query=kind/caller/calls/wall_sum_ms/wall_max_ms";
   const auto module=reinterpret_cast<uintptr_t>(GetModuleHandleW(L"ts3vr_runtime.dll"));
   for(const auto& b:s.buckets)if(b.calls)o<<' '<<b.kind<<'/'<<std::hex<<(b.caller>=module?b.caller-module:b.caller)<<std::dec<<'/'<<b.calls<<'/'<<b.sum<<'/'<<b.max;
   Log::instance().write("memory-query-cost",o.str());s={};s.tick=now;
  }
  const auto address=reinterpret_cast<uintptr_t>(caller);
  for(auto& b:s.buckets)if((b.calls&&b.kind==kind&&b.caller==address)||!b.calls){b.kind=kind;b.caller=address;++b.calls;b.sum+=ms;b.max=(std::max)(b.max,ms);return;}
  ++s.overflow;
 }
 static SIZE_T query(const void* address,PMEMORY_BASIC_INFORMATION info,SIZE_T size,unsigned kind,void* caller){
  if(!enabled())return VirtualQuery(address,info,size);
  const auto begin=clock();const auto result=VirtualQuery(address,info,size);const DWORD error=GetLastError();
  try{record(kind,caller,clock()-begin);}catch(...){}SetLastError(error);return result;
 }
};
}
