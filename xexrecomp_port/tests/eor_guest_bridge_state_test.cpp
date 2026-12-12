#include "../src/sdk/hulk_eor_host_services.h"
#include <cassert>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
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

    // Disable must revoke new calls and wait for an already-entered callback
    // before returning. Otherwise the host could destroy the renderer while
    // a guest HLE callback still holds the old host_user pointer.
    struct BlockingProbe {
        std::mutex mutex;
        std::condition_variable changed;
        bool entered=false;
        bool release=false;
        uint32_t calls=0;
    } blocking;
    const auto blocker=[](void* user,const HulkXexGuestCallV1* c)->int32_t {
        auto& p=*static_cast<BlockingProbe*>(user);
        if(!c)return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
        std::unique_lock<std::mutex> lock(p.mutex);
        ++p.calls;
        p.entered=true;
        p.changed.notify_all();
        p.changed.wait(lock,[&]{return p.release;});
        return HULK_XEX_BRIDGE_OK;
    };
    HulkXexHostServicesV1 blocking_services{};
    blocking_services.struct_size=sizeof(blocking_services);
    blocking_services.abi_version=HULK_XEX_GUEST_BRIDGE_ABI_V1;
    blocking_services.host_user=&blocking;
    blocking_services.source_call=blocker;
    assert(state.Install(&blocking_services)==HULK_XEX_BRIDGE_OK);
    std::atomic<int32_t> dispatch_result{HULK_XEX_BRIDGE_EXCEPTION};
    std::thread caller([&]{dispatch_result.store(state.Dispatch(&call),std::memory_order_release);});
    {
        std::unique_lock<std::mutex> lock(blocking.mutex);
        blocking.changed.wait(lock,[&]{return blocking.entered;});
    }
    std::atomic<bool> disable_started{false};
    std::atomic<bool> disable_finished{false};
    std::thread disabler([&]{
        disable_started.store(true,std::memory_order_release);
        state.Disable();
        disable_finished.store(true,std::memory_order_release);
    });
    while(!disable_started.load(std::memory_order_acquire))std::this_thread::yield();
    // Enabled() takes the same lock; false means Disable has closed admission
    // and is waiting for the entered callback to release its lease.
    const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(state.Enabled() && std::chrono::steady_clock::now()<deadline)
        std::this_thread::yield();
    assert(!state.Enabled());
    assert(!disable_finished.load(std::memory_order_acquire));
    {
        std::lock_guard<std::mutex> lock(blocking.mutex);
        blocking.release=true;
    }
    blocking.changed.notify_all();
    caller.join();
    disabler.join();
    assert(dispatch_result.load(std::memory_order_acquire)==HULK_XEX_BRIDGE_OK);
    assert(disable_finished.load(std::memory_order_acquire));
    assert(blocking.calls==1u);

    // Re-installation must also wait for the previous callback lease before
    // atomically replacing both callback and host_user.
    BlockingProbe install_blocking{};
    blocking_services.host_user=&install_blocking;
    assert(state.Install(&blocking_services)==HULK_XEX_BRIDGE_OK);
    std::atomic<int32_t> old_dispatch_result{HULK_XEX_BRIDGE_EXCEPTION};
    std::thread old_caller([&]{
        old_dispatch_result.store(state.Dispatch(&call),std::memory_order_release);
    });
    {
        std::unique_lock<std::mutex> lock(install_blocking.mutex);
        install_blocking.changed.wait(lock,[&]{return install_blocking.entered;});
    }
    std::atomic<bool> install_started{false};
    std::atomic<bool> install_finished{false};
    std::atomic<int32_t> install_result{HULK_XEX_BRIDGE_EXCEPTION};
    std::thread installer([&]{
        install_started.store(true,std::memory_order_release);
        install_result.store(state.Install(&services),std::memory_order_release);
        install_finished.store(true,std::memory_order_release);
    });
    while(!install_started.load(std::memory_order_acquire))std::this_thread::yield();
    const auto install_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    while(state.Enabled() && std::chrono::steady_clock::now()<install_deadline)
        std::this_thread::yield();
    assert(!state.Enabled());
    assert(!install_finished.load(std::memory_order_acquire));
    {
        std::lock_guard<std::mutex> lock(install_blocking.mutex);
        install_blocking.release=true;
    }
    install_blocking.changed.notify_all();
    old_caller.join();
    installer.join();
    assert(old_dispatch_result.load(std::memory_order_acquire)==HULK_XEX_BRIDGE_OK);
    assert(install_result.load(std::memory_order_acquire)==HULK_XEX_BRIDGE_OK);
    assert(install_finished.load(std::memory_order_acquire) && state.Enabled());
    assert(state.Dispatch(&call)==HULK_XEX_BRIDGE_OK);
    assert(probe.calls==2u && probe.function==HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES);
    state.Disable();
    assert(state.Dispatch(&call)==HULK_XEX_BRIDGE_CAPTURE_DISABLED);
}
