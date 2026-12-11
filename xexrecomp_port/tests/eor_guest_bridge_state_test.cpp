#include "../src/sdk/hulk_eor_host_services.h"
#include <cassert>
#include <cstdint>
namespace {
struct Probe { uint32_t calls=0; uint32_t function=0; };
int32_t Callback(void* user,const HulkXexGuestCallV1* c) {
    auto* p=static_cast<Probe*>(user); if(!p||!c)return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    ++p->calls;p->function=c->guest_function;return HULK_XEX_BRIDGE_OK;
}
}
int main() {
    using hulk::xex6534::HostServicesState;
    HostServicesState state;Probe probe{};
    HulkXexGuestCallV1 call{};
    call.struct_size=sizeof(call);call.abi_version=HULK_XEX_GUEST_BRIDGE_ABI_V1;
    call.guest_function=HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES;
    call.guest_memory_base=reinterpret_cast<void*>(uintptr_t{0x100000000ull});
    call.guest_memory_size=HULK_XEX_GUEST_ADDRESS_SPACE_BYTES;
    assert(state.Dispatch(&call)==HULK_XEX_BRIDGE_CAPTURE_DISABLED);
    HulkXexHostServicesV1 services{};
    services.struct_size=sizeof(services);services.abi_version=HULK_XEX_GUEST_BRIDGE_ABI_V1;
    services.host_user=&probe;services.source_call=&Callback;
    assert(state.Install(&services)==HULK_XEX_BRIDGE_OK && state.Enabled());
    assert(state.Dispatch(&call)==HULK_XEX_BRIDGE_OK);
    assert(probe.calls==1u && probe.function==HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES);
    auto bad=call;bad.guest_function|=1u;
    assert(state.Dispatch(&bad)==HULK_XEX_BRIDGE_INVALID_ARGUMENT);
    bad=call;bad.guest_memory_size=0xFFFFFFFFull;
    assert(state.Dispatch(&bad)==HULK_XEX_BRIDGE_INVALID_ARGUMENT);
    auto version=services;version.abi_version=2;
    assert(state.Install(&version)==HULK_XEX_BRIDGE_INVALID_ARGUMENT);
    auto empty=services;empty.source_call=nullptr;
    assert(state.Install(&empty)==HULK_XEX_BRIDGE_INVALID_ARGUMENT);
    state.Disable();
    assert(!state.Enabled());
    assert(state.Dispatch(&call)==HULK_XEX_BRIDGE_CAPTURE_DISABLED);
    assert(probe.calls==1u);
}
