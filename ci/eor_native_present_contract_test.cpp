#include "../native_port/src/eor_win32_vulkan_host.h"
#include "../native_port/src/eor_native_present_contract.h"
#include <cassert>
#include <limits>
#include <type_traits>
#include "../native_port/src/eor_hdr10_reference.h"
using namespace hulk::eor::gpu;
// The real Win32 Vulkan owner exposes a host-only contract; a native
// physical image needs no guest register or XDK Draw type to be presented.
static_assert(std::is_same_v<decltype(&EorWin32VulkanHost::CompositeOriginalColor),
    bool (EorWin32VulkanHost::*)(Diligent::ITextureView*,hulk::eor::native::Rect,
                               hulk::eor::native::Size,bool) noexcept>);
using hulk::eor::native::HasFullNativeCompositePixels;
using hulk::eor::native::HasExactNativeCompositePixels;
static_assert(HasFullNativeCompositePixels({2560,1600},{0,0,2560,1600},{2560,1600}));
static_assert(HasFullNativeCompositePixels({3840,2160},{0,0,3840,2160},{3840,2160}));
static_assert(!HasFullNativeCompositePixels({1280,720},{0,0,2560,1600},{2560,1600}));
static_assert(!HasFullNativeCompositePixels({2560,1440},{0,80,2560,1440},{2560,1600}));
static_assert(!HasExactNativeCompositePixels({2,1},{UINT32_MAX,0,2,1},{UINT32_MAX,1}));
int main() {
  const NativeColorSurface native{2560,1600,87,87,1,1,1,true,false};
  const NativeColorSurface back{2560,1600,87,87,1,1,1,false,true};
  assert(SelectNativeColorPresentPath(native,back,false)==NativeColorPresentPath::ExactCopy);
  auto direct=native;
  direct.render_target=true;
  assert(SelectNativeColorPresentPath(direct,back,true)==NativeColorPresentPath::AlreadyBackbuffer);
  assert(SelectNativeColorPresentPath(native,back,true)==NativeColorPresentPath::AlreadyBackbuffer);
  auto unbound=native;unbound.shader_resource=false;
  assert(SelectNativeColorPresentPath(unbound,back,true)==NativeColorPresentPath::Reject);
  auto wrong=native;
  wrong.height=1440;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.width=1280;wrong.height=720;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.sample_count=4;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.format=88;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.view_format=88;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.shader_resource=false;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.mip_levels=2;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  wrong=native;wrong.array_size=2;
  assert(SelectNativeColorPresentPath(wrong,back,false)==NativeColorPresentPath::Reject);
  // Original RGBA8 EoR scenes and BGRA8 Windows backbuffers are not
  // byte-copy-compatible, but exact one-texel native color conversion is.
  auto converted=back;
  converted.format=88;converted.view_format=88;
  assert(SelectNativeColorPresentPath(native,converted,false)==NativeColorPresentPath::Reject);
  assert(SelectNativeColorPresentPath(native,converted,false,true)==NativeColorPresentPath::ColorConvert);
  assert(SelectNativeColorPresentPath(native,converted,true,true)==NativeColorPresentPath::Reject);
  // Xenos gamma targets are internally linear RGBA16_UNORM. They require a
  // dedicated PWL RGB encode into an eight-bit backbuffer, never a raw blit.
  auto gamma16=native;gamma16.format=100;gamma16.view_format=100;
  assert(SelectNativeColorPresentPath(gamma16,converted,false)==NativeColorPresentPath::Reject);
  assert(SelectNativeColorPresentPath(gamma16,converted,false,false,true)==
         NativeColorPresentPath::XenosGammaEncode);
  assert(SelectNativeColorPresentPath(gamma16,converted,true,false,true)==
         NativeColorPresentPath::Reject);
  auto invalid_gamma16=gamma16;invalid_gamma16.sample_count=4;
  assert(SelectNativeColorPresentPath(invalid_gamma16,converted,false,false,true)==
         NativeColorPresentPath::Reject);
  invalid_gamma16=gamma16;invalid_gamma16.shader_resource=false;
  assert(SelectNativeColorPresentPath(invalid_gamma16,converted,false,false,true)==
         NativeColorPresentPath::Reject);
  auto invalid_gamma_dst=converted;invalid_gamma_dst.render_target=false;
  assert(SelectNativeColorPresentPath(gamma16,invalid_gamma_dst,false,false,true)==
         NativeColorPresentPath::Reject);
  // A claimed conversion capability cannot authenticate an unknown destination.
  for(unsigned mask=1;mask<=3;++mask) {
    auto unknown=converted;
    if(mask&1u)unknown.format=0;
    if(mask&2u)unknown.view_format=0;
    assert(SelectNativeColorPresentPath(native,unknown,false,true)==NativeColorPresentPath::Reject);
    assert(SelectNativeColorPresentPath(native,unknown,true,true)==NativeColorPresentPath::Reject);
  }
  auto invalid=native;invalid.sample_count=4;
  assert(SelectNativeColorPresentPath(invalid,converted,false,true)==NativeColorPresentPath::Reject);
  invalid=native;invalid.shader_resource=false;
  assert(SelectNativeColorPresentPath(invalid,converted,false,true)==NativeColorPresentPath::Reject);
  for(unsigned field=0;field<4;++field) {
    auto partial=native;
    if(field==0)partial.first_mip=1;
    if(field==1)partial.view_mips=2;
    if(field==2)partial.first_slice=1;
    if(field==3)partial.view_slices=2;
    assert(SelectNativeColorPresentPath(partial,back,false)==NativeColorPresentPath::Reject);
    assert(SelectNativeColorPresentPath(partial,back,true)==NativeColorPresentPath::Reject);
    auto partial_dst=back;
    if(field==0)partial_dst.first_mip=1;
    if(field==1)partial_dst.view_mips=2;
    if(field==2)partial_dst.first_slice=1;
    if(field==3)partial_dst.view_slices=2;
    assert(SelectNativeColorPresentPath(native,partial_dst,false)==NativeColorPresentPath::Reject);
  }
  auto dst=back;dst.render_target=false;
  assert(SelectNativeColorPresentPath(native,dst,false)==NativeColorPresentPath::Reject);
  using namespace hulk::eor::gpu::hdr;
  assert(std::abs(SrgbToLinear(0.5)-0.21404114048223255)<1e-12);
  assert(std::abs(NitsToPq(100.0)-0.508078421517399)<1e-10);
  assert(std::abs(NitsToPq(1000.0)-0.751827096247041)<1e-10);
  auto white=EncodeSdrWhiteToHdr10({1,1,1},203.0);
  auto black=EncodeSdrWhiteToHdr10({0,0,0},203.0);
  assert(white && black);
  for(size_t c=0;c<3;++c) {
    assert(std::abs((*white)[c]-NitsToPq(203.0))<1e-10);
    assert(std::abs((*black)[c]-NitsToPq(0.0))<1e-10);
  }
  auto red=EncodeSdrWhiteToHdr10({1,0,0},203.0);
  assert(red && (*red)[0]>(*red)[1] && (*red)[1]>(*red)[2]);
  assert(!EncodeSdrWhiteToHdr10({1,1,1},0.0));
  assert(!EncodeSdrWhiteToHdr10({1,1,1},10001.0));
  assert(!EncodeSdrWhiteToHdr10({1,1,1},std::numeric_limits<double>::quiet_NaN()));
  assert(!EncodeSdrWhiteToHdr10({-0.01,1,1},203.0));
  assert(!EncodeSdrWhiteToHdr10({1,1,std::numeric_limits<double>::infinity()},203.0));
  double previous=0;
  for(unsigned i=0;i<=4096;++i) {
    const double code=NitsToPq(10000.0*double(i)/4096.0);
    assert(code>=previous && code<=1.0);
    previous=code;
  }
}
