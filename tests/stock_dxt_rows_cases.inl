#include <vector>
#include <utility>
namespace {
void __cdecl independent_block_codec(const ts3vr::StockDxtImage* dst,const ts3vr::StockDxtImage* src) {
 const auto bytes=dst->format==2?8u:16u;
 for(uint32_t by=0;by<(dst->height+3)/4;++by)for(uint32_t bx=0;bx<(dst->width+3)/4;++bx){
  uint32_t value=2166136261u;
  for(uint32_t y=0;y<4;++y)for(uint32_t x=0;x<4;++x)for(uint32_t c=0;c<4;++c){const auto yy=(by*4+y<src->height?by*4+y:src->height-1),xx=(bx*4+x<src->width?bx*4+x:src->width-1);value=(value^src->pixels[size_t(yy)*src->pitch+xx*4+c])*16777619u;}
  volatile float rounding_input=1.5f;value^=uint32_t(_mm_cvtss_si32(_mm_set_ss(rounding_input)));
  for(unsigned c=0;c<bytes;++c)dst->pixels[size_t(by)*dst->pitch+bx*bytes+c]=static_cast<unsigned char>(value>>((c%4)*8));
 }
}
void test_stock_dxt_joined_rows(){
 using namespace ts3vr;const auto saved=StockDxtFloatingContext::capture();
 for(unsigned format:{2u,10u})for(auto dimensions:{std::pair<unsigned,unsigned>{257,259},{512,128},{1025,129}}){
  const auto width=dimensions.first,height=dimensions.second,source_pitch=width*4+20,row_bytes=((width+3)/4)*(format==2?8:16),destination_pitch=row_bytes+32;
  std::vector<unsigned char> source(size_t(source_pitch)*height),serial(size_t(destination_pitch)*((height+3)/4),0xcc),split=serial;
  for(size_t i=0;i<source.size();++i)source[i]=static_cast<unsigned char>((i*131u+(i>>5)*17u)&255);
  StockDxtImage src{source.data(),width,height,source_pitch,62},dst{serial.data(),width,height,destination_pitch,format};
  unsigned ignored=0;_controlfp_s(&ignored,_RC_UP,_MCW_RC);_mm_setcsr((saved.csr&~0x6000u)|0x4000u);independent_block_codec(&dst,&src);dst.pixels=split.data();
  CHECK(stock_dxt_joined_rows(independent_block_codec,dst,src));CHECK(serial==split);CHECK((_mm_getcsr()&0x6000u)==0x4000u);
  StockDxtRowPlan plan;CHECK(stock_dxt_row_plan(dst,src,plan));auto invalid=src;invalid.pitch=width*4-1;CHECK(!stock_dxt_row_plan(dst,invalid,plan));
  invalid=src;invalid.format=61;CHECK(!stock_dxt_row_plan(dst,invalid,plan));auto overlapping=dst;overlapping.pixels=src.pixels;CHECK(!stock_dxt_row_plan(overlapping,src,plan));
  invalid=src;invalid.pixels=reinterpret_cast<unsigned char*>(UINTPTR_MAX-8);CHECK(!stock_dxt_row_plan(dst,invalid,plan));auto unknown=dst;unknown.format=9;CHECK(!stock_dxt_row_plan(unknown,src,plan));CHECK(!stock_dxt_joined_rows(nullptr,dst,src));
 }
 saved.apply();
}

void __cdecl independent_exception_codec(const ts3vr::StockDxtImage* dst,const ts3vr::StockDxtImage* src){
 for(uint32_t y=0;y<src->height;y+=4)for(uint32_t x=0;x<src->width;x+=4){
  if(src->pixels[size_t(y)*src->pitch+x*4]==1){
   __asm {fldz}
   __asm {fldz}
   __asm {fdivp st(1),st(0)}
   __asm {fstp st(0)}
  }else {volatile float one=1.f,zero=0.f;volatile float quotient=one/zero;(void)quotient;}
 }
 independent_block_codec(dst,src);
}
void test_stock_dxt_floating_status(){
 using namespace ts3vr;const auto saved=StockDxtFloatingContext::capture();CHECK(saved.valid);
 std::vector<unsigned char> source(256*256*4,1),serial(256*256/2),parallel=serial;
 std::fill(source.begin()+128*256*4,source.end(),2);
 StockDxtImage src{source.data(),256,256,1024,62},dst{serial.data(),256,256,512,2};
 unsigned ignored=0;_controlfp_s(&ignored,_MCW_EM,_MCW_EM);CHECK(feclearexcept(FE_ALL_EXCEPT)==0);
 independent_exception_codec(&dst,&src);unsigned expected87=0,expected_sse=0;_statusfp2(&expected87,&expected_sse);
 CHECK(expected87&_SW_INVALID);CHECK(expected_sse&_SW_ZERODIVIDE);
 CHECK(feclearexcept(FE_ALL_EXCEPT)==0);dst.pixels=parallel.data();CHECK(stock_dxt_joined_rows(independent_exception_codec,dst,src));
 unsigned actual87=0,actual_sse=0;_statusfp2(&actual87,&actual_sse);CHECK(actual87==expected87);CHECK(actual_sse==expected_sse);CHECK(serial==parallel);
 CHECK(feclearexcept(FE_ALL_EXCEPT)==0);_controlfp_s(&ignored,0,_EM_INVALID);CHECK(!stock_dxt_joined_rows(independent_block_codec,dst,src));
 CHECK(saved.apply());
 const auto before=StockDxtFloatingContext::capture();_controlfp_s(&ignored,_RC_DOWN,_MCW_RC);_mm_setcsr((_mm_getcsr()&~0x6000u)|0x4000u);CHECK(!stock_dxt_joined_rows(independent_block_codec,dst,src));CHECK(before.apply());
}

}
