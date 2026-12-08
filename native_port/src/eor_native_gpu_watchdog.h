#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace hulk::eor::xdk {
// USA PPC 8287B230..8287B304, SHA256:
// 6c79db9a7b4618666ee129338931eeab70b6eeaf01c82b2accdef67f0528050c.
// The ten direct BL callers all pass a watchdog on their own stack.
// Exact LR and stack location authorize the ordinary CPU-only mutations.
constexpr bool NativeWatchdogCallMatches(uint64_t lr,uint32_t stack,uint32_t watchdog) noexcept {
  uint32_t offset=0;
  switch(lr) {
    case 0x82880cb8ull:offset=160u;break;
    case 0x8289dba8ull:case 0x8289ef38ull:offset=96u;break;
    case 0x82884bf0ull:case 0x82884cd4ull:case 0x82885b7cull:
    case 0x82885c90ull:case 0x8289d4c4ull:case 0x8289dc90ull:
    case 0x8289f584ull:offset=80u;break;
    default:return false;
  }
  return stack && !(stack&15u) && uint64_t(stack)+offset+16u<=0x100000000ull &&
      uint64_t(stack)+offset==watchdog;
}
struct NativeWatchdogWrite {uint32_t address=0,value=0;};
struct NativeWatchdogStep {
  bool keep_waiting=false;
  std::array<NativeWatchdogWrite,3> writes{};
  size_t count=0;
};
// The caller has proved the watchdog is private to this stack frame.
// Capture ordinary CPU state changes without inventing GPU progress.
// A timeout or inaccessible source falls through BEFORE any store.
// On a progress change the original reads the completion a second time.
// Its subsequent thread-id lookup is independent of the clock lookup.
// Only reads of the stack-local clock after a staged write are substituted.
template<class Word,class Byte>
std::optional<NativeWatchdogStep> PlanNativeWatchdogStep(uint32_t watchdog,uint32_t tls,
    Word&& word,Byte&& byte) noexcept {
  if(!watchdog || (watchdog&3u) || uint64_t(watchdog)+16u>0x100000000ull)return {};
  const auto device=word(watchdog);
  if(!device || !*device || (*device&3u) || uint64_t(*device)+11008u>0x100000000ull)return {};
  const auto flags=byte(*device+10941u);
  if(!flags)return {};
  NativeWatchdogStep step;
  if(*flags&2u)return step;
  if(!tls || (tls&3u) || uint64_t(tls)+260u>0x100000000ull)return {};
  const auto clock_thread=word(tls+256u);
  if(!clock_thread || !*clock_thread || (*clock_thread&3u) || uint64_t(*clock_thread)+92u>0x100000000ull)return {};
  const auto pointer=word(*device+10896u);
  if(!pointer || !*pointer || (*pointer&3u))return {};
  const auto previous=word(watchdog+8u);
  if(!previous)return {};
  const auto now=word(*clock_thread+88u);
  if(!now)return {};
  const auto completed=word(*pointer);
  if(!completed)return {};
  bool clock_written=false;
  const auto update_clock=[&]() noexcept {
    step.writes[step.count++]={watchdog+12u,*now};clock_written=true;
  };
  if(*completed!=*previous) {
    const auto again=word(*pointer);
    if(!again)return {};
    update_clock();step.writes[step.count++]={watchdog+8u,*again};
  }
  const auto id_thread=word(tls+256u);
  if(!id_thread || !*id_thread || (*id_thread&3u) || uint64_t(*id_thread)+336u>0x100000000ull)return {};
  const auto id=word(*id_thread+332u);
  if(!id)return {};
  const auto owner=word(*device+10888u);
  if(!owner)return {};
  if(*owner==*id) {
    const auto reset=word(*device+11004u);
    if(!reset)return {};
    if(*reset)update_clock();
  }
  const auto clock=clock_written?now:word(watchdog+12u);
  if(!clock || uint32_t(*now-*clock)>=5000u)return {};
  step.keep_waiting=true;
  return step;
}
} // namespace hulk::eor::xdk
