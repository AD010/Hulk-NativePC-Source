#include "eor_original_retained_texture.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
using namespace hulk::eor::xdk;
namespace {
constexpr uint32_t base=0x10000,device=0x20000,other=0x28000,object=0x18000,slot=3;
void check(bool v){if(!v)std::abort();}
struct Guest {
 std::array<std::byte,0x40000> data{};
 void put(uint32_t a,uint32_t v){size_t o=a-base;check(a>=base&&o+4<=data.size());for(unsigned i=0;i<4;++i)data[o+i]=std::byte(v>>(24-8*i));}
 bool read(uint32_t a,std::byte* p,size_t n)const noexcept{if(a<base)return false;uint64_t o=uint64_t(a)-base;if(o>data.size()||n>data.size()-size_t(o))return false;std::memcpy(p,data.data()+size_t(o),n);return true;}
 void set(uint32_t d,uint32_t s,uint32_t o,const RetainedTextureWords& f){put(d+0x3100+4*s,o);for(unsigned i=0;i<6;++i)put(d+0x480+24*s+4*i,f[i]);}
 void header(uint32_t o,const RetainedTextureWords& f){for(unsigned i=0;i<6;++i)put(o+28+4*i,f[i]);}
};
const RetainedTextureWords fetch{2,0x1000,0x12345678,0x2000,0x3000,0x2000};
}
int main(){
 Guest g;int space=0;auto read=[&](uint32_t a,std::byte* p,size_t n){return g.read(a,p,n);};
 check(RetainedTextureFetchValid(fetch));g.set(device,slot,object,fetch);g.header(object,fetch);
 auto before=ReadRetainedTextureSlot(device,slot,read);auto hdr=ReadRetainedTextureHeader(object,read);
 check(before&&before->object==object&&before->fetch==fetch&&hdr&&*hdr==fetch);
 check(OriginalTextureObjectHeaderMatchesFetch(object,fetch,read));auto bad=fetch;bad[4]^=1;g.header(object,bad);
 check(!OriginalTextureObjectHeaderMatchesFetch(object,fetch,read));g.header(object,fetch);
 // All six XDK fetch words must still identify the same object. A matching
 // format word alone is insufficient: the five remaining descriptor words
 // include dimensions, mip and address state and must agree byte-for-byte.
 for(unsigned word=0;word<fetch.size();++word) {
   OriginalRetainedTextureHistory rejected_history;
   g.set(device,slot,object,fetch);
   auto mismatched=fetch;
   mismatched[word]^=1u;
   g.header(object,mismatched);
   const auto mismatched_before=ReadRetainedTextureSlot(device,slot,read);
   const auto mismatched_header=ReadRetainedTextureHeader(object,read);
   check(mismatched_before && mismatched_header);
   const auto rejected=rejected_history.Begin(
       &space,device,slot,0,mismatched_before,mismatched_header);
   check(rejected.epoch && !rejected.candidate);
   g.set(device,slot,0,fetch);
   const auto mismatched_after=ReadRetainedTextureSlot(device,slot,read);
   rejected_history.Finish(&space,rejected,mismatched_after);
   check(!rejected_history.Find(&space,device,slot,fetch));
 }
 g.set(device,slot,object,fetch);
 g.header(object,fetch);
 // SetTexture(NULL): software object clears, six GPU fetch words stay identical.
 OriginalRetainedTextureHistory h;auto call=h.Begin(&space,device,slot,0,before,hdr);check(call.epoch&&call.candidate);
 g.set(device,slot,0,fetch);auto after=ReadRetainedTextureSlot(device,slot,read);check(after&&after->object==0&&after->fetch==fetch);
 h.Finish(&space,call,after);auto retained=h.Find(&space,device,slot,fetch);
 check(retained&&retained->object==object&&retained->header==fetch);
 auto altered=fetch;altered[3]^=0x10;check(!h.Find(&space,device,slot,altered)&&!h.Find(&space,other,slot,fetch));
 // New bindings, changed fetches and nested calls cannot inherit the old owner.
 auto next=fetch;next[2]^=0x100;auto setCall=h.Begin(&space,device,slot,object,before,hdr);check(!setCall.candidate);
 g.set(device,slot,object,next);h.Finish(&space,setCall,ReadRetainedTextureSlot(device,slot,read));check(!h.Find(&space,device,slot,fetch));
 h.Reset();g.set(device,slot,object,fetch);before=ReadRetainedTextureSlot(device,slot,read);
 auto outer=h.Begin(&space,device,slot,0,before,hdr);auto inner=h.Begin(&space,device,slot,0,before,hdr);check(outer.candidate&&!inner.candidate);
 g.set(device,slot,0,fetch);after=ReadRetainedTextureSlot(device,slot,read);h.Finish(&space,outer,after);h.Finish(&space,inner,after);check(!h.Find(&space,device,slot,fetch));
 h.Reset();g.set(device,slot,object,fetch);before=ReadRetainedTextureSlot(device,slot,read);auto stale=h.Begin(&space,device,slot,0,before,hdr);h.Finish(&space,stale,{});check(!h.Find(&space,device,slot,fetch));
 auto stale2=h.Begin(&space,device,slot,0,before,hdr);int newSpace=0;auto fresh=h.Begin(&newSpace,device,slot,0,before,hdr);check(stale2.epoch&&fresh.epoch&&stale2.epoch!=fresh.epoch);h.Finish(&space,stale2,after);check(!h.Find(&space,device,slot,fetch));
 uint32_t bound=0;uint16_t mask=0;auto failed=CaptureOriginalRuntimePixelBinding(bound,mask,slot,object,[](uint32_t)->std::shared_ptr<int>{return {};});check(!failed&&!bound&&!mask);
 auto image=CaptureOriginalRuntimePixelBinding(bound,mask,slot,object,[](uint32_t o)->std::shared_ptr<int>{return o==object?std::make_shared<int>(42):std::shared_ptr<int>{};});check(image&&*image==42&&bound==object&&mask==(1u<<slot));
 bool called=false;check(!OriginalSetTextureBodyMatches([&](uint32_t a,std::byte* p,size_t n){called=true;check(a==kOriginalSetTextureAddress&&n==kOriginalSetTextureBytes);std::memset(p,0,n);return true;}));check(called);
 check(!OriginalSetTextureBodyMatches([](uint32_t,std::byte*,size_t){return false;}));return 0;
}
