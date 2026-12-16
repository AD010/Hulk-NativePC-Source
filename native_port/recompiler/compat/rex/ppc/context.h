#pragma once
// Compile-time compatibility for the EoR source-capture translation unit.
// This is NOT a ReX runtime or a guest execution context. The active guest
// context always crosses the C ABI through HulkXexPpcRegistersV1 and
// XexPpcContextView; these named-register values exist only for legacy
// observer/helper declarations retained in the shared EoR source file.
#include <cstdint>

union PPCRegister {
  int8_t s8; uint8_t u8;
  int16_t s16; uint16_t u16;
  int32_t s32; uint32_t u32;
  int64_t s64; uint64_t u64;
  float f32; double f64;
};

struct PPCXERRegister { uint8_t so=0, ov=0, ca=0; };
struct PPCCRRegister {
  uint8_t lt=0, gt=0, eq=0, so=0;
  uint32_t GetRaw() const noexcept { return (lt<<3)|(gt<<2)|(eq<<1)|so; }
  void SetRaw(uint32_t v) noexcept { lt=(v>>3)&1;gt=(v>>2)&1;eq=(v>>1)&1;so=v&1; }
};
union PPCVRegister { uint8_t u8[16]; uint16_t u16[8]; uint32_t u32[4]; uint64_t u64[2]; float f32[4]; double f64[2]; };
struct PPCFPSCRRegister {
  uint32_t csr=0;
  uint32_t getcsr() const noexcept { return csr; }
  void setcsr(uint32_t v) noexcept { csr=v; }
};

struct alignas(16) PPCContext {
  PPCRegister r0{},r1{},r2{},r3{},r4{},r5{},r6{},r7{},r8{},r9{},r10{},r11{},r12{},r13{},
              r14{},r15{},r16{},r17{},r18{},r19{},r20{},r21{},r22{},r23{},r24{},r25{},
              r26{},r27{},r28{},r29{},r30{},r31{};
  uint64_t lr=0;
  PPCRegister ctr{};
  PPCXERRegister xer{};
  PPCRegister reserved{};
  uint32_t msr=0x200A000;
  PPCCRRegister cr0{},cr1{},cr2{},cr3{},cr4{},cr5{},cr6{},cr7{};
  PPCFPSCRRegister fpscr{};
  uint32_t vscr=0;
  uint32_t last_indirect_target=0;
  void* thread_state=nullptr;
  void* detour_frame=nullptr;
  PPCRegister f0{},f1{},f2{},f3{},f4{},f5{},f6{},f7{},f8{},f9{},f10{},f11{},f12{},f13{},
              f14{},f15{},f16{},f17{},f18{},f19{},f20{},f21{},f22{},f23{},f24{},f25{},
              f26{},f27{},f28{},f29{},f30{},f31{};
};
using PPCFunc = void(PPCContext&, uint8_t*);

// These engine-method trampolines are not called by the XEX D3D HLE bridge.
// Keep the declarations link-safe; accidental invocation is deliberately
// inert rather than jumping into a different runtime's PPC context.
#define REX_EXTERN(name) inline void name(PPCContext&, uint8_t*) noexcept {}
