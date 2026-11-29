#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hulk::eor::gpu::cloudqa {
constexpr bool ValidSize(uint32_t width,uint32_t height) noexcept {
  return width && height && width<=4096 && height<=4096;
}
// A top-down BI_RGB 32-bit BMP, independent of Windows/GPU headers.
// The input has a driver-supplied padded row pitch; never include padding.
inline std::vector<std::byte> EncodeBmp(const std::byte* source,
    uint32_t width,uint32_t height,uint64_t stride,bool rgba) {
  if(!source || !ValidSize(width,height))return {};
  const uint64_t row=uint64_t(width)*4;
  if(stride<row || stride>SIZE_MAX/height)return {};
  const uint32_t pixels=width*height*4u;
  std::vector<std::byte> out(size_t(pixels)+54u);
  const auto put16=[&](size_t at,uint16_t v) {
    out[at]=std::byte(v&255u);out[at+1]=std::byte(v>>8);
  };
  const auto put32=[&](size_t at,uint32_t v) {
    for(unsigned i=0;i<4;++i)out[at+i]=std::byte((v>>(i*8))&255u);
  };
  put16(0,0x4d42);put32(2,pixels+54u);put32(10,54u);
  put32(14,40u);put32(18,width);put32(22,0u-height);
  put16(26,1);put16(28,32);put32(34,pixels);
  for(uint32_t y=0;y<height;++y) {
    const auto* src=source+size_t(y*stride);
    auto* dst=out.data()+54u+size_t(y*row);
    for(uint32_t x=0;x<width;++x,src+=4,dst+=4) {
      dst[0]=src[rgba?2:0];dst[1]=src[1];dst[2]=src[rgba?0:2];dst[3]=std::byte{255};
    }
  }
  return out;
}
}
