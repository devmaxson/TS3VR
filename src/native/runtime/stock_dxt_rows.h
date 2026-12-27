#pragma once
#include <windows.h>
#include <cstdint>
#include <cstddef>
#include <float.h>
#include <fenv.h>
#pragma float_control(push)
#pragma float_control(precise,on)
#pragma fenv_access(on)
#include <xmmintrin.h>
namespace ts3vr {
// Only the independently inspected ORIGINAL pure CPU block codecs6152F0/6154B0.
// Not a mechanism for invoking Stock object/resource/UI/COM methods on workers.
struct StockDxtImage {unsigned char* pixels;uint32_t width,height,pitch,format;};
using StockDxtCompressor=void(__cdecl*)(const StockDxtImage*,const StockDxtImage*);
struct StockDxtRowPlan {uint32_t first_rows=0;size_t source_span=0,destination_span=0,row_bytes=0;};
inline bool stock_dxt_row_plan(const StockDxtImage& dst,const StockDxtImage& src,StockDxtRowPlan& plan) {
 plan={};
 if(!src.pixels||!dst.pixels||src.format!=62||(dst.format!=2&&dst.format!=10)||src.width!=dst.width||src.height!=dst.height||src.width<4||src.width>4096||src.height<64||src.height>4096||uint64_t(src.width)*src.height<65536)return false;
 const uint64_t source_row=uint64_t(src.width)*4,destination_row=uint64_t((dst.width+3)/4)*(dst.format==2?8:16);
 if(src.pitch<source_row||dst.pitch<destination_row)return false;
 const uint64_t source_span=uint64_t(src.height-1)*src.pitch+source_row,destination_span=uint64_t((dst.height+3)/4-1)*dst.pitch+destination_row;
 if(source_span>8*1024*1024||destination_span>8*1024*1024)return false;
 const auto s=reinterpret_cast<uintptr_t>(src.pixels),d=reinterpret_cast<uintptr_t>(dst.pixels);
 if(source_span>UINTPTR_MAX-s||destination_span>UINTPTR_MAX-d)return false;
 if(s<d+destination_span&&d<s+source_span)return false;
 plan.first_rows=(src.height/8)*4;plan.source_span=size_t(source_span);plan.destination_span=size_t(destination_span);plan.row_bytes=size_t(destination_row);
 return plan.first_rows>0&&plan.first_rows<src.height;
}
struct StockDxtFloatingContext {
 unsigned control=0,csr=0;fenv_t environment{};bool valid=false;
 static StockDxtFloatingContext capture(){StockDxtFloatingContext f;f.valid=fegetenv(&f.environment)==0&&_controlfp_s(&f.control,0,0)==0;f.csr=_mm_getcsr();return f;}
 bool apply()const {if(!valid||fesetenv(&environment)!=0)return false;unsigned ignored=0;const bool result=_controlfp_s(&ignored,control,_MCW_EM|_MCW_RC|_MCW_PC|_MCW_IC|_MCW_DN)==0;_mm_setcsr(csr);return result;}
 bool masked()const{return valid&&!(control&_EM_AMBIGUOUS)&&(control&_MCW_EM)==_MCW_EM&&(csr&0x1f80u)==0x1f80u;}
};
// One bounded synchronously joined pool callback. Mapped pixels/descriptors
// never escape this call. No persistent worker or COM/resource API on a worker.
inline bool stock_dxt_joined_rows(StockDxtCompressor original,const StockDxtImage& dst,const StockDxtImage& src) {
 StockDxtRowPlan plan;if(!original||!stock_dxt_row_plan(dst,src,plan))return false;
 const auto incoming=StockDxtFloatingContext::capture();if(!incoming.masked())return false;
 struct Work {StockDxtCompressor original;StockDxtImage dst,src;StockDxtFloatingContext floating;unsigned final_csr=0;fexcept_t exceptions=0;bool completed=false;};
 Work pending{original,dst,src,incoming};pending.dst.height=pending.src.height=plan.first_rows;
 auto* work=CreateThreadpoolWork([](PTP_CALLBACK_INSTANCE,void* context,PTP_WORK){
  auto& p=*static_cast<Work*>(context);const auto saved=StockDxtFloatingContext::capture();
  if(!saved.valid)return;
  if(p.floating.apply()){p.original(&p.dst,&p.src);p.final_csr=_mm_getcsr();p.completed=fegetexceptflag(&p.exceptions,FE_ALL_EXCEPT)==0;}
  if(!saved.apply())p.completed=false;
 },&pending,nullptr);
 if(!work)return false;
 struct Join {PTP_WORK work;~Join(){if(work){WaitForThreadpoolWorkCallbacks(work,FALSE);CloseThreadpoolWork(work);}}} joined{work};
 StockDxtImage remaining_dst=dst,remaining_src=src;remaining_dst.pixels+=size_t(plan.first_rows/4)*dst.pitch;remaining_src.pixels+=size_t(plan.first_rows)*src.pitch;remaining_dst.height-=plan.first_rows;remaining_src.height-=plan.first_rows;
 SubmitThreadpoolWork(work);original(&remaining_dst,&remaining_src);WaitForThreadpoolWorkCallbacks(work,FALSE);
 // The Microsoft fexcept_t bit representation carries both x87 and SSE
 // status. Unit tests independently check both domains after disjoint-row
 // exceptions. Set the combined flags without raising exceptions or changing
 // the caller controls. Unmasked/mixed contexts never select this path.
 fexcept_t exceptions=0;
 if(!pending.completed||fegetexceptflag(&exceptions,FE_ALL_EXCEPT)!=0){incoming.apply();return false;}
 exceptions|=pending.exceptions;
 if(fesetexceptflag(&exceptions,FE_ALL_EXCEPT)!=0){incoming.apply();return false;}
 _mm_setcsr(_mm_getcsr()|(pending.final_csr&0x3f));return true;
}
}

#pragma fenv_access(off)
#pragma float_control(pop)
