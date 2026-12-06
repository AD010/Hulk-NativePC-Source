#include "Sm3PhysicsMainShim.h"
namespace hulkpc::sm3::physicsmain {
volatile unsigned sink[3];
static void __stdcall Observe(unsigned stack,unsigned frame,unsigned record) noexcept {sink[0]=stack;sink[1]=frame;sink[2]=record;}
extern "C" void* entry(){return reinterpret_cast<void*>(&Shim);}
}
