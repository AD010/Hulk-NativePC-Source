#include "../native_port/src/eor_havok_native_job_pop_dispatch.h"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
using namespace hulk::eor::havok;
namespace {
constexpr std::uint32_t G=0x10000000u,D=G+0x1000u,W=G+0x3000u,P=G+0x5000u,J=G+0x6000u,S=G+0x8000u;
void Put32(std::span<std::byte>b,std::size_t o,std::uint32_t v){b[o]=std::byte(v>>24u);b[o+1]=std::byte(v>>16u);b[o+2]=std::byte(v>>8u);b[o+3]=std::byte(v);}
void PutF(std::span<std::byte>b,std::size_t o,float v){Put32(b,o,std::bit_cast<std::uint32_t>(v));}
std::uint64_t Fnv(std::span<const std::byte>b){std::uint64_t h=0xCBF29CE484222325ull;for(auto v:b){h^=std::to_integer<std::uint8_t>(v);h*=0x100000001B3ull;}return h;}
void TestPpc8253DD20(){
 alignas(16) std::array<std::byte,0xC8>d{};alignas(16)std::array<std::byte,0x2C4>w{};alignas(16)std::array<std::byte,0x70>s{};
 d.fill(std::byte{0xA5});w.fill(std::byte{0x35});for(std::size_t i=0;i<s.size();++i)s[i]=std::byte((i*13u+0x53u)&0xFFu);
 Put32(w,0x6C,S);PutF(w,0x2AC,1.25f);PutF(w,0x2BC,2.5f);PutF(w,0x2B0,3.75f);PutF(w,0x2C0,4.5f);PutF(w,0x1A4,5.25f);PutF(w,0x1A8,6.5f);PutF(w,0x1F4,7.75f);PutF(w,0x1FC,8.125f);Put32(w,0x198,0x11223344u);Put32(w,0x19C,0xAABBCCDDu);
 NativeHavokCompletionAddressSpace as;as.Register(D,d);as.Register(W,w);as.Register(S,s);NativeHavokWorkerTaskContextBuilder b(as);
 assert(b.Build(D,W,P,J)==NativeHavokWorkerTaskContextStatus::Built);assert(b.LastError()==NativeHavokWorkerTaskContextError::None);
 // Full block compared against the original USA PPC 0x8253DD20 execution (86 instructions).
 assert(Fnv(d)==0x2BEFC5033D486F14ull);
 assert(w[0x6C]==std::byte{0x10}&&w[0x6D]==std::byte{0}&&w[0x6E]==std::byte{0x80}&&w[0x6F]==std::byte{0});
}
void TestRejectBeforePublish(){
 alignas(16)std::array<std::byte,0xC8>d{};alignas(16)std::array<std::byte,0x2C4>w{};alignas(16)std::array<std::byte,0x70>s{};
 d.fill(std::byte{0xD7});w.fill(std::byte{0x35});Put32(w,0x6C,S);const auto before=d;
 NativeHavokCompletionAddressSpace as;as.Register(D,d);as.Register(W,w);as.Register(S,s);NativeHavokWorkerTaskContextBuilder b(as);as.Unregister(S);
 assert(b.Build(D,W,P,J)==NativeHavokWorkerTaskContextStatus::Rejected);
 assert(b.LastError()==NativeHavokWorkerTaskContextError::UnmappedSourceContext);assert(d==before);
 assert(b.Build(0xFFFFFF80u,W,P,J)==NativeHavokWorkerTaskContextStatus::Rejected);
 assert(b.LastError()==NativeHavokWorkerTaskContextError::AddressWrap);assert(d==before);
}
}
int main(){TestPpc8253DD20();TestRejectBeforePublish();return 0;}
