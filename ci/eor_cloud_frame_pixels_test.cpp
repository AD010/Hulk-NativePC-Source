#include "../native_port/src/eor_cloud_frame_pixels.h"
#include <array>
#include <cassert>
using namespace hulk::eor::gpu::cloudqa;
int main(){
  const std::array<std::byte,24> src{
    std::byte{1},std::byte{2},std::byte{3},std::byte{4},
    std::byte{5},std::byte{6},std::byte{7},std::byte{8},
    std::byte{99},std::byte{99},std::byte{99},std::byte{99},
    std::byte{9},std::byte{10},std::byte{11},std::byte{12},
    std::byte{13},std::byte{14},std::byte{15},std::byte{16},
    std::byte{99},std::byte{99},std::byte{99},std::byte{99}};
  auto bmp=EncodeBmp(src.data(),2,2,12,true);
  assert(bmp.size()==70 && bmp[0]==std::byte{0x42} && bmp[1]==std::byte{0x4d});
  assert(bmp[10]==std::byte{54} && bmp[22]==std::byte{254} && bmp[23]==std::byte{255});
  assert(bmp[54]==std::byte{3} && bmp[56]==std::byte{1} && bmp[57]==std::byte{255});
  assert(bmp[62]==std::byte{11} && bmp[64]==std::byte{9});
  bmp=EncodeBmp(src.data(),2,2,12,false);
  assert(bmp[54]==std::byte{1} && bmp[56]==std::byte{3});
  assert(EncodeBmp(src.data(),2,2,7,true).empty());
  assert(EncodeBmp(src.data(),4097,1,16388,true).empty());
  assert(EncodeBmp(src.data(),2,2,UINT64_MAX,true).empty());
  assert(EncodeBmp(nullptr,2,2,8,true).empty());
}
