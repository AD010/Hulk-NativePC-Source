#pragma once
#include "../native_port/src/eor_original_register_window.h"
#include <cstdlib>
#include <limits>

inline void TestOriginalRegisterReadWindow() {
  using Window=hulk::eor::xdk::OriginalRegisterReadWindow<0x480u,10864u>;
  constexpr uint32_t start=0x480u,device=0x1000u;
  static_assert(Window::Size==9712u);
  struct Memory {
    std::array<std::byte,Window::Size> bytes{};
    uint32_t address=0;
    unsigned calls=0;
    bool fail=false;
  } memory;
  const auto read=[](void* state,uint32_t address,std::byte* out,size_t size) noexcept {
    auto& source=*static_cast<Memory*>(state);
    ++source.calls;
    if(address!=source.address || size!=source.bytes.size())return false;
    // Even a failing reader may have overwritten part of its output.
    std::memcpy(out,source.bytes.data(),source.fail?size/2u:size);
    return !source.fail;
  };
  const auto check=[](bool ok){if(!ok)std::abort();};
  Window window;
  std::array<std::byte,64> out{};
  check(!Window::Read(&window,device+start,out.data(),1u));
  uint32_t random=0x6534c0deu;
  const auto next=[&]() noexcept {random=random*1664525u+1013904223u;return random;};
  for(unsigned trial=0;trial<4096u;++trial) {
    const auto owner=trial&1u?UINT32_MAX-10864u+1u:device+trial*4u;
    memory.address=owner+start;
    memory.fail=false;memory.calls=0;
    for(auto& byte:memory.bytes)byte=std::byte(static_cast<uint8_t>(next()>>24u));
    check(window.Capture(owner,read,&memory) && memory.calls==1u);
    const auto frozen=memory.bytes;
    memory.bytes.fill(std::byte{0});
    for(unsigned sample=0;sample<16u;++sample) {
      const auto length=size_t(1u+next()%out.size());
      const auto offset=size_t(next())%(Window::Size-length+1u);
      check(Window::Read(&window,memory.address+static_cast<uint32_t>(offset),out.data(),length));
      check(std::memcmp(out.data(),frozen.data()+offset,length)==0);
    }
    check(Window::Read(&window,memory.address+static_cast<uint32_t>(Window::Size-1u),out.data(),1u));
    check(!Window::Read(&window,memory.address+static_cast<uint32_t>(Window::Size-1u),out.data(),2u));
    check(!Window::Read(&window,memory.address-1u,out.data(),1u));
    check(!Window::Read(&window,memory.address,out.data(),std::numeric_limits<size_t>::max()));
    check(!Window::Read(&window,memory.address,out.data(),0u));
    check(!Window::Read(&window,memory.address,nullptr,1u));
    check(!Window::Read(nullptr,memory.address,out.data(),1u));
    check(memory.calls==1u);
    memory.fail=true;
    check(!window.Capture(owner,read,&memory) && memory.calls==2u);
    check(!Window::Read(&window,memory.address,out.data(),1u));
    check(!window.Capture(UINT32_MAX,read,&memory));
    check(!window.Capture(0u,read,&memory));
    check(!window.Capture(owner,nullptr,&memory));
    check(memory.calls==2u);
  }
}
