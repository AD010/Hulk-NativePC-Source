#pragma once
#include "../native_port/src/native_pc_original_save_header.h"
#include <cassert>

inline void TestOriginalSaveHeader() {
  using namespace hulk::save::format;
  for(const auto kind:{Kind::XboxBigEndian,Kind::RetailPcLittleEndian}) {
    const bool big=kind==Kind::XboxBigEndian;
    const uint32_t size=big?24544u:10176u,length=big?24533u:10145u;
    std::vector<std::byte> bytes(size);
    const auto put=[&](size_t offset,uint32_t value) {
      for(unsigned i=0;i<4u;++i)
        bytes[offset+i]=std::byte((value>>(8u*(big?3u-i:i)))&255u);
    };
    put(4,length);put(8,big?kOriginalUsaSaveTag:0xbe99a634u);
    const auto h=InspectOriginalSaveHeader(bytes,kind);
    assert(h && h->declared_bytes==length && h->rounded_bytes==size &&
        h->exact_rounded_extent && h->writer_tag_matches==big);
    assert(OriginalSaveHeaderAllowsPublication(bytes,kind));
    // Tag is outside the original CRC-covered region; CRC alone would
    // not detect this corruption of the USA reader's required identity.
    put(8,0u);
    assert(OriginalSaveHeaderAllowsPublication(bytes,kind)==!big);
    put(8,big?kOriginalUsaSaveTag:kOriginalPcWriterTag);
    assert(OriginalSaveHeaderAllowsPublication(bytes,kind));
    bytes.push_back(std::byte{0});
    assert(!OriginalSaveHeaderAllowsPublication(bytes,kind));
    bytes.pop_back();
    put(4,size+1u);assert(!InspectOriginalSaveHeader(bytes,kind));
    put(4,0xffffffffu);assert(!InspectOriginalSaveHeader(bytes,kind));
    put(4,11u);assert(!InspectOriginalSaveHeader(bytes,kind));
    put(4,length);
    assert(!InspectOriginalSaveHeader(bytes,static_cast<Kind>(9)));
    assert(!InspectOriginalSaveHeader(std::span<const std::byte>(bytes).first(11),kind));
  }
}
