#include "../native_port/src/eor_havok_native_job_pop_dispatch.h"
#include <bit>
#include <array>
#include <cassert>
#include <cfenv>
#include <cstddef>
#include <cstdint>
#include <span>
using namespace hulk::eor::havok;
namespace {
constexpr std::uint32_t G=0x10000000u,D=G+0x1000u,W=G+0x3000u,P=G+0x5000u,S=G+0x8000u;
constexpr std::uint32_t kWorkerSelector=1u;
void Put32(std::span<std::byte>b,std::size_t o,std::uint32_t v){b[o]=std::byte(v>>24u);b[o+1]=std::byte(v>>16u);b[o+2]=std::byte(v>>8u);b[o+3]=std::byte(v);}
void PutF(std::span<std::byte>b,std::size_t o,float v){Put32(b,o,std::bit_cast<std::uint32_t>(v));}
std::uint64_t Fnv(std::span<const std::byte>b){std::uint64_t h=0xCBF29CE484222325ull;for(auto v:b){h^=std::to_integer<std::uint8_t>(v);h*=0x100000001B3ull;}return h;}
void TestPpc8253DD20(){
 alignas(16) std::array<std::byte,0xC8>d{};alignas(16)std::array<std::byte,0x2C4>w{};alignas(16)std::array<std::byte,0x70>s{};
 d.fill(std::byte{0xA5});w.fill(std::byte{0x35});for(std::size_t i=0;i<s.size();++i)s[i]=std::byte((i*13u+0x53u)&0xFFu);
 Put32(w,0x6C,S);PutF(w,0x2AC,1.25f);PutF(w,0x2BC,2.5f);PutF(w,0x2B0,3.75f);PutF(w,0x2C0,4.5f);PutF(w,0x1A4,5.25f);PutF(w,0x1A8,6.5f);PutF(w,0x1F4,7.75f);PutF(w,0x1FC,8.125f);Put32(w,0x198,0x11223344u);Put32(w,0x19C,0xAABBCCDDu);
 NativeHavokCompletionAddressSpace as;as.Register(D,d);as.Register(W,w);as.Register(S,s);NativeHavokWorkerTaskContextBuilder b(as);
 assert(b.Build(D,W,P,kWorkerSelector)==NativeHavokWorkerTaskContextStatus::Built);assert(b.LastError()==NativeHavokWorkerTaskContextError::None);
 // Full block compared against the original USA PPC 0x8253DD20 execution (86 instructions).
 assert(d[8]==std::byte{0}&&d[9]==std::byte{0}&&d[10]==std::byte{0}&&d[11]==std::byte{1});
 assert(Fnv(d)==0x71FDF21C2842C8E7ull);

 // The caller's alternate arm explicitly passes worker selector 0.
 alignas(16) std::array<std::byte,0xC8> d0{};
 d0.fill(std::byte{0xA5});
 NativeHavokCompletionAddressSpace as0;as0.Register(D,d0);as0.Register(W,w);as0.Register(S,s);
 NativeHavokWorkerTaskContextBuilder b0(as0);
 assert(b0.Build(D,W,P,0u)==NativeHavokWorkerTaskContextStatus::Built);
 assert(b0.LastError()==NativeHavokWorkerTaskContextError::None);
 assert(d0[8]==std::byte{0}&&d0[9]==std::byte{0}&&d0[10]==std::byte{0}&&d0[11]==std::byte{0});
 assert(Fnv(d0)==0x06B5217436C3F7A4ull);

 // Direct builder use cannot bypass the caller's 0/1 normalization.
 alignas(16) std::array<std::byte,0xC8> invalid_selector_destination{};
 invalid_selector_destination.fill(std::byte{0xD7});
 NativeHavokCompletionAddressSpace invalid_selector_space;
 invalid_selector_space.Register(D,invalid_selector_destination);
 invalid_selector_space.Register(W,w);invalid_selector_space.Register(S,s);
 NativeHavokWorkerTaskContextBuilder invalid_selector_builder(invalid_selector_space);
 const auto untouched=invalid_selector_destination;
 assert(invalid_selector_builder.Build(D,W,P,2u)==NativeHavokWorkerTaskContextStatus::Rejected);
 assert(invalid_selector_builder.LastError()==NativeHavokWorkerTaskContextError::InvalidWorkerSelector);
 assert(invalid_selector_destination==untouched);
 assert(w[0x6C]==std::byte{0x10}&&w[0x6D]==std::byte{0}&&w[0x6E]==std::byte{0x80}&&w[0x6F]==std::byte{0});

 // The worker-context PPC fmuls must use FE_TONEAREST even when the host
 // thread entered under FE_UPWARD, then restore the caller's mode.
 const int saved_rounding=std::fegetround();assert(saved_rounding!=-1);
 alignas(16) std::array<std::byte,0xC8> rd{};
 alignas(16) std::array<std::byte,0x2C4> rw{};
 alignas(16) std::array<std::byte,0x70> rs{};
 Put32(rw,0x6C,S);
 constexpr float operand=1.00000011920928955078125f;
 PutF(rw,0x2AC,operand);PutF(rw,0x2BC,operand);
 assert(std::fesetround(FE_TONEAREST)==0);
 volatile float nearest_product=operand*operand;
 const auto expected_product=std::bit_cast<std::uint32_t>(
     static_cast<float>(nearest_product));
 assert(std::fesetround(FE_UPWARD)==0);
 NativeHavokCompletionAddressSpace rounding_space;
 rounding_space.Register(D,rd);rounding_space.Register(W,rw);rounding_space.Register(S,rs);
 NativeHavokWorkerTaskContextBuilder rounding_builder(rounding_space);
 assert(rounding_builder.Build(D,W,P,kWorkerSelector)==NativeHavokWorkerTaskContextStatus::Built);
 const auto actual_product=(std::uint32_t(std::to_integer<std::uint8_t>(rd[0x84]))<<24u)|
     (std::uint32_t(std::to_integer<std::uint8_t>(rd[0x85]))<<16u)|
     (std::uint32_t(std::to_integer<std::uint8_t>(rd[0x86]))<<8u)|
      std::uint32_t(std::to_integer<std::uint8_t>(rd[0x87]));
 assert(actual_product==expected_product);
 assert(std::fegetround()==FE_UPWARD);
 assert(std::fesetround(saved_rounding)==0);
}
void TestRejectBeforePublish(){
 alignas(16)std::array<std::byte,0xC8>d{};alignas(16)std::array<std::byte,0x2C4>w{};alignas(16)std::array<std::byte,0x70>s{};
 d.fill(std::byte{0xD7});w.fill(std::byte{0x35});Put32(w,0x6C,S);const auto before=d;
 NativeHavokCompletionAddressSpace as;as.Register(D,d);as.Register(W,w);as.Register(S,s);NativeHavokWorkerTaskContextBuilder b(as);as.Unregister(S);
 assert(b.Build(D,W,P,kWorkerSelector)==NativeHavokWorkerTaskContextStatus::Rejected);
 assert(b.LastError()==NativeHavokWorkerTaskContextError::UnmappedSourceContext);assert(d==before);
 assert(b.Build(0xFFFFFF80u,W,P,kWorkerSelector)==NativeHavokWorkerTaskContextStatus::Rejected);
 assert(b.LastError()==NativeHavokWorkerTaskContextError::AddressWrap);assert(d==before);
}

void Put16(std::span<std::byte>b,std::size_t o,std::uint16_t v) {
    b[o]=std::byte((v>>8u)&0xFFu); b[o+1u]=std::byte(v&0xFFu);
}
void TestPrepareAndDispatchBuiltContext() {
    constexpr std::uint32_t H=G+0xA000u;
    alignas(16) std::array<std::byte,0xC8> destination{};
    alignas(16) std::array<std::byte,0x2C4> worker{};
    alignas(16) std::array<std::byte,0x70> source{};
    std::array<std::byte,0x34> task_header{};
    std::array<std::byte,0x80> job{};
    // Match the original PPC fixture exactly so the full-context hash checks
    // the same source bytes and untouched destination padding.
    destination.fill(std::byte{0xA5});
    worker.fill(std::byte{0x35});
    for(std::size_t i=0;i<source.size();++i)
        source[i]=std::byte((i*13u+0x53u)&0xFFu);
    Put32(worker,0x6C,S);
    PutF(worker,0x2AC,1.25f); PutF(worker,0x2BC,2.5f);
    PutF(worker,0x2B0,3.75f); PutF(worker,0x2C0,4.5f);
    PutF(worker,0x1A4,5.25f); PutF(worker,0x1A8,6.5f);
    PutF(worker,0x1F4,7.75f); PutF(worker,0x1FC,8.125f);
    Put32(worker,0x198,0x11223344u); Put32(worker,0x19C,0xAABBCCDDu);
    Put16(job,0u,1u); // USA worker task subtype 1.
    Put32(job,0x08u,H); // Null/empty entity batch: source worker returns no-op.
    NativeHavokCompletionAddressSpace address_space;
    address_space.Register(D,destination); address_space.Register(W,worker);
    address_space.Register(S,source); address_space.Register(H,task_header);
    NativeHavokCpuTaskDispatcher dispatcher(address_space);
    const auto untouched_destination=destination;
    assert(dispatcher.PrepareAndProcess(D,W,P,2u,job)==
           NativeHavokCpuTaskDispatchStatus::Rejected);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::InvalidWorkerSelector);
    assert(destination==untouched_destination);
    assert(dispatcher.PrepareAndProcess(D,W,P,kWorkerSelector,job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==1u);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::None);
    const auto built_context_hash=Fnv(destination);
    assert(built_context_hash==0x71FDF21C2842C8E7ull);

    // The dispatcher forwards the alternate normalized worker id unchanged.
    constexpr std::uint32_t D0=D+0x100u;
    alignas(16) std::array<std::byte,0xC8> destination0{};
    destination0.fill(std::byte{0xA5});
    NativeHavokCompletionAddressSpace address_space0;
    address_space0.Register(D0,destination0);
    address_space0.Register(W,worker);
    address_space0.Register(S,source);
    address_space0.Register(H,task_header);
    NativeHavokCpuTaskDispatcher dispatcher0(address_space0);
    assert(dispatcher0.PrepareAndProcess(D0,W,P,0u,job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher0.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher0.LastContextBuildError()==NativeHavokWorkerTaskContextError::None);
    assert(destination0[8]==std::byte{0}&&destination0[9]==std::byte{0}&&
           destination0[10]==std::byte{0}&&destination0[11]==std::byte{0});
    assert(Fnv(destination0)==0x06B5217436C3F7A4ull);

    // Worker-switch index 2 has no task-body call. The context prologue
    // still runs first when its worker memory is available.
    auto skipped_job=job;
    Put16(skipped_job,0u,2u);
    assert(dispatcher.PrepareAndProcess(D,W,P,kWorkerSelector,skipped_job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==2u);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::None);
    assert(Fnv(destination)==built_context_hash);

    // Malformed job spans are rejected before another worker-context build.
    const std::span<const std::byte> truncated_job(job.data(),job.size()-1u);
    assert(dispatcher.PrepareAndProcess(0u,0u,0u,0u,truncated_job)==
           NativeHavokCpuTaskDispatchStatus::Rejected);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::InvalidJobRecord);
    assert(dispatcher.LastTaskSubtype()==0xFFFFu);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::None);
    assert(Fnv(destination)==built_context_hash);

    // If context allocation/preparation fails, the original worker carries
    // r31=0 into this body-free fallback instead of rejecting the iteration.
    assert(dispatcher.PrepareAndProcess(0u,0u,0u,0u,skipped_job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==2u);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::NullDestination);

    // Unsigned selectors above 14 share the exact same fallback at 0x82530BD8.
    auto out_of_range_job=job;
    Put16(out_of_range_job,0u,15u);
    assert(dispatcher.PrepareAndProcess(D,W,P,kWorkerSelector,out_of_range_job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==15u);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::None);
    assert(Fnv(destination)==built_context_hash);

    // The same out-of-range fallback remains reachable when the prologue
    // fails and leaves r31 at zero.
    assert(dispatcher.PrepareAndProcess(0u,0u,0u,0u,out_of_range_job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==15u);
    assert(dispatcher.LastContextBuildError()==NativeHavokWorkerTaskContextError::NullDestination);

    // Direct one-iteration dispatch mirrors both body-free fallback arms.
    assert(dispatcher.Process(0u,skipped_job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==2u);
    assert(dispatcher.Process(0u,out_of_range_job)==
           NativeHavokCpuTaskDispatchStatus::NoOperation);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::None);
    assert(dispatcher.LastTaskSubtype()==15u);

    // Neighboring worker bodies still require a valid prepared context.
    auto missing_context_task=job;
    Put16(missing_context_task,0u,3u);
    assert(dispatcher.Process(0u,missing_context_task)==
           NativeHavokCpuTaskDispatchStatus::Rejected);
    assert(dispatcher.LastError()==NativeHavokCpuTaskDispatchError::NullTaskContext);
    assert(dispatcher.LastTaskSubtype()==3u);
    assert(Fnv(destination)==built_context_hash);
}
}
int main(){TestPpc8253DD20();TestRejectBeforePublish();TestPrepareAndDispatchBuiltContext();return 0;}
