#include "../native_port/src/eor_live_prefix_source.h"
#include "../native_port/src/eor_xdk_draw_capture.h"
#include "../native_port/src/eor_clip_coverage.h"
#include "eor_rectlist_post_vs_test.h"
#include "eor_original_register_window_test.h"
#include "eor_engine_index_allocation_test.h"
#include "eor_engine_vertex_declaration_test.h"
#include "eor_engine_material_pass_test.h"
#include "eor_native_depth_control_test.h"
#include "eor_engine_material_textures_test.h"
#include "eor_rectlist_fullscreen_test.h"
#include "eor_rectlist_general_test.h"
#include "eor_rectlist_vertex_only_test.h"
#include "eor_rectlist_clip_packed_test.h"
#include "eor_rectlist_flat_sample_test.h"
#include "eor_rectlist_raster_policy_test.h"
#include "eor_rectlist_depth_bias_test.h"
#include "eor_depth20e4_test.h"
#include "eor_depth20e4_spirv_test.h"
#include "eor_rectlist_spirv_builder_test.h"
#include <cassert>
#include <bit>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>
#include <cstdio>
#include <cstdlib>

#undef assert
#define assert(check) do { if (!(check)) { \
  std::fprintf(stderr,"[HULK/TEST] %s:%d: %s\n",__FILE__,__LINE__,#check); \
  std::fflush(stderr); std::abort(); } } while(false)
using namespace hulk::eor::xdk;
namespace {
struct GuestMemory {
  std::vector<std::byte> bytes=std::vector<std::byte>(0x6000);
};
bool ReadFake(void* state,uint32_t address,std::byte* output,size_t size) noexcept {
  const auto& data=static_cast<GuestMemory*>(state)->bytes;
  if(!output || address>data.size() || size>data.size()-address)return false;
  std::memcpy(output,data.data()+address,size);
  return true;
}
void W(GuestMemory& m,uint32_t address,uint32_t v) {
  auto* p=m.bytes.data()+address;
  for(int i=0;i<4;++i)p[i]=std::byte(uint8_t(v>>(24-8*i)));
}
void CheckReplayRegisterWindow() {
  constexpr uint32_t device=0x100u;
  GuestMemory memory;
  struct Trace {GuestMemory* memory;unsigned mode,reads=0;uint32_t device;};
  const auto reader=[](void* state,uint32_t address,std::byte* output,size_t size) noexcept {
    auto& trace=*static_cast<Trace*>(state);
    ++trace.reads;
    if(size==9712u && trace.mode!=0u && trace.mode!=4u)return false;
    if(trace.mode==2u && address==trace.device+1152u && size==384u)return false;
    if(trace.mode==3u && address==trace.device+1920u)return false;
    if(trace.mode==6u && address==trace.device+10368u && size==496u)return false;
    if(trace.mode==7u && address==trace.device+0x2780u && size==32u)return false;
    return ReadFake(trace.memory,address,output,size);
  };
  uint32_t random=0x6534be32u;
  for(unsigned trial=0;trial<128u;++trial) {
    for(auto& byte:memory.bytes) {
      random=random*1664525u+1013904223u;
      byte=std::byte(static_cast<uint8_t>(random>>24u));
    }
    for(unsigned mode=0;mode<8u;++mode) {
      Trace trace{&memory,mode,0u,device};
      OriginalShaderRegisters actual,expected;
      assert(CaptureUsaAllShaderRegisters(device,ReadFake,&memory,expected));
      CaptureUsaPixelFetches(device,ReadFake,&memory,expected);
      CaptureUsaVertexFetches(device,ReadFake,&memory,expected);
      CaptureUsaBooleanRegisters(device,ReadFake,&memory,expected);
      expected.fixed_graphics_state=CaptureUsaFixedGraphicsState(device,ReadFake,&memory);
      std::optional<OriginalXdkFixedGraphicsState> early_fixed;
      if(mode==4u || mode==5u) {
        early_fixed=expected.fixed_graphics_state;
        early_fixed->original_register_values[0]^=1u;
        expected.fixed_graphics_state=early_fixed;
      }
      actual.vertex[0]=42.f;actual.complete_float_banks=true;
      const auto ok=CaptureUsaReplayShaderRegisters(device,reader,&trace,actual,early_fixed);
      if(mode==3u) {
        assert(!ok && actual.vertex[0]==42.f && actual.complete_float_banks);
        continue;
      }
      assert(ok && actual.complete_float_banks);
      if(mode==2u) {expected.valid_pixel_fetch=0u;expected.pixel_fetch={};}
      if(mode==7u)expected.original_boolean_words.reset();
      for(size_t index=0;index<actual.vertex.size();++index) {
        assert(std::bit_cast<uint32_t>(actual.vertex[index])==std::bit_cast<uint32_t>(expected.vertex[index]));
        assert(std::bit_cast<uint32_t>(actual.pixel[index])==std::bit_cast<uint32_t>(expected.pixel[index]));
      }
      assert(actual.finite_vertex==expected.finite_vertex && actual.finite_pixel==expected.finite_pixel);
      assert(actual.pixel_fetch==expected.pixel_fetch && actual.valid_pixel_fetch==expected.valid_pixel_fetch);
      assert(actual.vertex_fetch==expected.vertex_fetch && actual.valid_vertex_fetch==expected.valid_vertex_fetch);
      assert(actual.original_boolean_words==expected.original_boolean_words);
      assert(actual.fixed_graphics_state && expected.fixed_graphics_state &&
          actual.fixed_graphics_state->original_guest_device==expected.fixed_graphics_state->original_guest_device &&
          actual.fixed_graphics_state->original_register_values==expected.fixed_graphics_state->original_register_values);
      const auto reads=mode==0u || mode==4u?1u:mode==5u?5u:mode==6u?13u:6u;
      assert(trace.reads==reads);
    }
  }
  OriginalShaderRegisters unchanged;
  unchanged.vertex[0]=123.f;
  assert(!CaptureUsaReplayShaderRegisters(UINT32_MAX,ReadFake,&memory,unchanged));
  assert(unchanged.vertex[0]==123.f);
  std::puts("1024 replay register capture paths: exact BE bits, validity and read counts");
}
void CheckOriginalColorAttachmentCapture() {
  GuestMemory m;
  constexpr uint32_t device=0x100,first=0x4000,step=0x100;
  constexpr uint32_t size=0x13fc1678u; // 1280x720, reconstructed from #245 dimensions
  for(uint32_t flags=0;flags<8;++flags) {
    const auto landscape=DecodeUsaSurfaceExtent(size|flags);
    assert(landscape && landscape->width==1280u && landscape->height==720u);
    const auto portrait=DecodeUsaSurfaceExtent((719u<<18)|(1279u<<3)|flags);
    assert(portrait && portrait->width==720u && portrait->height==1280u);
  }
  const auto unit=DecodeUsaSurfaceExtent(0u);
  assert(unit && unit->width==1u && unit->height==1u);
  assert(!DecodeUsaSurfaceExtent(8192u<<18));
  assert(!DecodeUsaSurfaceExtent(8192u<<3));
  for(uint32_t i=0;i<5;++i)W(m,first+i*step+36,size);
  W(m,device+12456,first+4*step);
  for(uint32_t count=1;count<=4;++count) {
    for(uint32_t slot=0;slot<4;++slot)
      W(m,device+12440+slot*4,slot<count?first+slot*step:0u);
    const auto live=CaptureUsaVsMatrices(device,ReadFake,&m);
    assert(live && live->original_color_attachments &&
           VerifiedContiguousColorAttachmentCount(*live)==count &&
           live->original_rt0_guest_object==first &&
           live->original_depth_guest_object==first+4*step);
    assert(live->original_color_extent && live->original_color_extent->width==1280u && live->original_color_extent->height==720u);
    assert(live->original_depth_extent && live->original_depth_extent->width==1280u && live->original_depth_extent->height==720u);
    for(uint32_t slot=0;slot<4;++slot) {
      const auto& a=(*live->original_color_attachments)[slot];
      assert(a.guest_object==(slot<count?first+slot*step:0u));
      assert(bool(a.extent)==(slot<count));
      if(a.extent)assert(a.extent==live->original_color_extent);
    }
  }
  const auto live=CaptureUsaVsMatrices(device,ReadFake,&m);
  assert(live);
  auto changed=*live;
  (*changed.original_color_attachments)[1].guest_object=first;
  assert(!VerifiedContiguousColorAttachmentCount(changed));
  changed=*live;(*changed.original_color_attachments)[1]={};
  assert(!VerifiedContiguousColorAttachmentCount(changed));
  changed=*live;(*changed.original_color_attachments)[3].guest_object=changed.original_depth_guest_object;
  assert(!VerifiedContiguousColorAttachmentCount(changed));
  changed=*live;(*changed.original_color_attachments)[1].extent=OriginalSurfaceExtent{640,360};
  assert(!VerifiedContiguousColorAttachmentCount(changed));
  W(m,device+12444,0x80000000u);
  const auto unreadable=CaptureUsaVsMatrices(device,ReadFake,&m);
  assert(unreadable && (*unreadable->original_color_attachments)[1].guest_object==0x80000000u &&
         !(*unreadable->original_color_attachments)[1].extent &&
         !VerifiedContiguousColorAttachmentCount(*unreadable));
}
void CheckIndexDmaFormats() {
  GuestMemory m;
  constexpr uint32_t object=0x200;
  const std::array<std::byte,8> bytes{std::byte{0},std::byte{1},std::byte{2},std::byte{3},
                                     std::byte{4},std::byte{5},std::byte{6},std::byte{7}};
  constexpr uint32_t expected16[]={0x0100,0x0001,0x0203,0x0302};
  constexpr uint32_t expected32[]={0x03020100,0x02030001,0x00010203,0x01000302};
  W(m,object+24,0x4000); W(m,object+28,8);
  for(uint32_t width:{2u,4u})for(uint32_t mode=0;mode<4;++mode) {
    W(m,object,((width==4u)?0x80000000u:0u)|(mode<<29)|2u);
    auto binding=ReadUsaIndexBufferBinding(object,ReadFake,&m);
    assert(binding && binding->element_bytes==width && binding->endian==mode);
    assert(binding->Read(bytes,0)==(width==2u?expected16[mode]:expected32[mode]));
    assert(!binding->Read(bytes,8/width));
  }
  W(m,object,(2u<<29)|2u);
  W(m,object+24,0x4002);W(m,object+28,6);
  auto interior=ReadUsaIndexBufferBinding(object,ReadFake,&m);
  const auto six=std::span(bytes).first(6);
  assert(interior && !interior->Read(six,0) && interior->Read(six,1)==0x0405u);
  W(m,object+24,0x4001);assert(!ReadUsaIndexBufferBinding(object,ReadFake,&m));
  W(m,object+24,0xfffffffc);W(m,object+28,8);assert(!ReadUsaIndexBufferBinding(object,ReadFake,&m));
  W(m,object+24,0x4000);W(m,object+28,7);assert(!ReadUsaIndexBufferBinding(object,ReadFake,&m));
}
void CheckReplayIndexPayloadBounds() {
  RawDraw draw{};
  draw.kind=Kind::DrawIndexedVertices;
  draw.function=0x8288E318u;
  draw.lr=0x82668184u;
  draw.gpr[0]=0x83001000u;
  draw.gpr[1]=4u;
  draw.gpr[3]=2u;
  draw.gpr[4]=3u;
  auto data=std::make_shared<OriginalGuestBufferBytes>();
  data->guest_object=0x83002000u;
  data->guest_address=0x40001000u;
  data->guest_size=12u;
  data->bytes.resize(12u);
  draw.source_ib=data;
  draw.index_binding=UsaIndexBufferBinding{
      data->guest_object,data->guest_address,data->guest_size,2u,1u};
  assert(!HasRequiredReplayIndexPayload(draw));
  draw.observed_vs_matrices.emplace();
  draw.observed_vs_matrices->original_guest_device=draw.gpr[0];
  draw.observed_vs_matrices->original_index_buffer_guest_object=data->guest_object;
  assert(HasRequiredReplayIndexPayload(draw));
  draw.observed_vs_matrices->original_index_buffer_guest_object+=4u;
  assert(!HasRequiredReplayIndexPayload(draw));
  draw.observed_vs_matrices->original_index_buffer_guest_object=data->guest_object;
  // A naturally aligned 16-bit allocation beginning at DWORD+2 cannot
  // supply its first physical lane when DMA swaps halfwords.
  data->guest_address+=2u;
  draw.index_binding->address=data->guest_address;
  draw.index_binding->endian=3u;
  draw.gpr[3]=0u;
  assert(!HasRequiredReplayIndexPayload(draw));
  data->guest_address-=2u;
  draw.index_binding->address=data->guest_address;
  draw.index_binding->endian=1u;
  draw.gpr[3]=2u;
  assert(HasRequiredReplayIndexPayload(draw));
  draw.gpr[3]=3u;
  assert(HasRequiredReplayIndexPayload(draw)); // exact end
  draw.gpr[3]=4u;
  assert(!HasRequiredReplayIndexPayload(draw)); // crosses end
  draw.gpr[3]=UINT32_MAX;
  assert(!HasRequiredReplayIndexPayload(draw)); // overflow
  draw.gpr[3]=0u;
  draw.index_binding->element_bytes=4u;
  assert(HasRequiredReplayIndexPayload(draw));
  draw.gpr[3]=1u;
  assert(!HasRequiredReplayIndexPayload(draw));
  draw.gpr[3]=0u;
  draw.index_binding->object+=4u;
  assert(!HasRequiredReplayIndexPayload(draw)); // foreign buffer
  draw.index_binding.reset();
  assert(!HasRequiredReplayIndexPayload(draw));
}
void CheckReplayVertexPayload() {
  RawDraw draw{};
  draw.kind=Kind::DrawVertices;
  draw.observed_vs_matrices=OriginalVsMatrices{};
  auto& live=*draw.observed_vs_matrices;
  live.original_vertex_declaration_guest_object=0x1000;
  draw.vertex_declaration.emplace();
  draw.vertex_declaration->object=0x1000;
  draw.vertex_declaration->streams=uint16_t((1u<<0)|(1u<<7));
  draw.captured_vertex_bindings=true;
  assert(!HasRequiredReplayVertexPayload(draw));
  auto data=std::make_shared<OriginalGuestBufferBytes>();
  data->guest_object=0x2000;
  data->guest_address=0x3000;
  data->guest_size=96;
  data->bytes.resize(96);
  draw.vertex_bindings[7]=UsaVertexStreamBinding{
      data->guest_object,data->guest_address,data->guest_size,0,96,24};
  draw.source_vertex_streams[7]=data;
  live.original_vertex_buffer_guest_objects[7]=data->guest_object;
  assert(HasRequiredReplayVertexPayload(draw)); // unused slot zero may be absent
  live.original_vertex_buffer_guest_objects[7]+=4;
  assert(!HasRequiredReplayVertexPayload(draw));
  live.original_vertex_buffer_guest_objects[7]=data->guest_object;
  draw.vertex_declaration->streams=1;
  assert(!HasRequiredReplayVertexPayload(draw));
  draw.vertex_bindings[0]=draw.vertex_bindings[7];
  draw.source_vb0=data;
  live.original_vertex_buffer_guest_objects[0]=data->guest_object;
  assert(HasRequiredReplayVertexPayload(draw)); // legacy slot-zero alias
  draw.vertex_declaration->streams=uint16_t((1u<<0)|(1u<<7));
  assert(HasOriginalReplayVertexStream(draw,0u));
  assert(HasOriginalReplayVertexStream(draw,7u));
  live.original_vertex_buffer_guest_objects[7]+=4;
  assert(HasRequiredReplayVertexPayload(draw)); // slot zero remains valid
  assert(!HasOriginalReplayVertexStream(draw,7u)); // stale secondary binding
  assert(!HasOriginalReplayVertexStream(draw,16u));
  live.original_vertex_buffer_guest_objects[7]=data->guest_object;
  draw.vertex_declaration->streams=1;
  assert(!HasOriginalReplayVertexStream(draw,7u)); // absent from declaration
  // The exact Font_Main declaration and live stream may survive loss
  // of the optional EFont owner. The generic producer checks its shader
  // and atlas later; this gate is geometry-only.
  draw.function=0x8288DF30u;draw.lr=0x8268BFE4u;
  draw.gpr={1,6,0,4};live.original_guest_device=1;
  assert(!HasRuntimeBufferedFontGeometry(draw));
  draw.vertex_declaration->font_main_elements=true;
  assert(HasRuntimeBufferedFontGeometry(draw));
  assert(HasRuntimeFontGeometry(draw));
  draw.gpr[2]=1;assert(!HasRuntimeBufferedFontGeometry(draw));
  draw.gpr[2]=0;
  draw.vertex_bindings[0]->stride=20;
  assert(!HasRuntimeBufferedFontGeometry(draw));
  draw.vertex_bindings[0]->stride=24;
  live.original_guest_device=2;assert(!HasRuntimeBufferedFontGeometry(draw));
  live.original_guest_device=1;
  draw.vertex_declaration->object+=4;
  assert(!HasRequiredReplayVertexPayload(draw));
}
void CheckBoundVertexWindow() {
  GuestMemory m;
  constexpr uint32_t device=0x100,object=0x4000,slot=7;
  const uint32_t pair=device+(239-slot)*8;
  // Nonzero fetch type/endian/high bits are part of the packed XDK fields.
  W(m,object+24,0xf1234003);W(m,object+28,0x10000182);
  W(m,pair,0x11235023);W(m,pair+4,0x10000162);
  m.bytes[device+12528+slot]=std::byte{7};
  const auto bound=[&]{return ReadUsaVertexStreamBinding(device,slot,object,ReadFake,&m);};
  auto b=bound();
  assert(b && b->object==object && b->allocation_address==0xf1234000 &&
         b->allocation_bytes==384 && b->offset==32 && b->length==352 && b->stride==28);
  W(m,pair,0x11235003);assert(!bound());
  W(m,pair,0x11235023);W(m,pair+4,0x10000160);assert(!bound());
  W(m,pair+4,0x100001a2);assert(!bound());
  W(m,pair+4,0x10000162);W(m,object+24,0xf1234002);assert(!bound());
  assert(!ReadUsaVertexStreamBinding(UINT32_MAX,slot,object,ReadFake,&m));
  assert(!ReadUsaVertexStreamBinding(device,16,object,ReadFake,&m));
}
void CheckBufferSnapshots() {
  GuestMemory guest;
  const uint32_t object=0x100, address=0x200, bytes=12;
  W(guest,address,0x12345678);
  OriginalGuestBufferSnapshots buffers(2*bytes);
  const auto first=buffers.Capture(object,address,bytes,ReadFake,&guest);
  assert(first && first->guest_size==bytes && buffers.RetainedBytes()==bytes);
  // Thousands of Draws sharing a static VB must not consume the frame
  // budget thousands of times (the former capture exhausted it on Draw 3).
  for(unsigned draw=0;draw<4096;++draw)
    assert(buffers.Capture(object,address,bytes,ReadFake,&guest)==first);
  assert(buffers.RetainedBytes()==bytes);
  W(guest,address,0xABCDEF01);
  const auto rewritten=buffers.Capture(object,address,bytes,ReadFake,&guest);
  assert(rewritten && rewritten!=first && rewritten->bytes!=first->bytes);
  assert(first->bytes[0]==std::byte{0x12});
  assert(rewritten->bytes[0]==std::byte{0xAB});
  assert(buffers.RetainedBytes()==2*bytes);
  // The budget can be full and the CURRENT unchanged revision still valid.
  assert(buffers.Capture(object,address,bytes,ReadFake,&guest)==rewritten);
  W(guest,address,0x99887766);
  assert(!buffers.Capture(object,address,bytes,ReadFake,&guest));
  assert(rewritten->bytes[0]==std::byte{0xAB}); // no in-place mutation
  assert(buffers.RetainedBytes()==2*bytes);
  // A completely new buffer at a full budget must not perform guest I/O.
  const auto no_read=[](void*,uint32_t,std::byte*,size_t) noexcept -> bool {
    std::fputs("[HULK/TEST] Impossible new buffer must not be read\n",stderr);
    std::abort();
  };
  assert(!buffers.Capture(object+4u,address,bytes,no_read,&guest));
  const auto failing=[](void*,uint32_t,std::byte* out,size_t) noexcept {
    out[0]=std::byte{0xFF};return false;
  };
  assert(!buffers.Capture(object,address,bytes,failing,&guest));
  assert(buffers.RetainedBytes()==2*bytes);
  buffers.Reset();
  assert(buffers.RetainedBytes()==0);
  // A queued GPU frame still owns the prior bytes after the next Present.
  assert(first->bytes[0]==std::byte{0x12} && rewritten->bytes[0]==std::byte{0xAB});
  const auto newFrame=buffers.Capture(object,address,bytes,ReadFake,&guest);
  assert(newFrame && newFrame->bytes[0]==std::byte{0x99});
  buffers.Reset();
  // Same contents at different addresses/objects are NOT resource identity.
  const auto owner=buffers.Capture(object,address,bytes,ReadFake,&guest);
  const auto other=buffers.Capture(object+4,address,bytes,ReadFake,&guest);
  assert(owner && other && owner!=other && other->guest_object==object+4);
  buffers.Reset();
  assert(!buffers.Capture(object,UINT32_MAX-3,bytes,ReadFake,&guest));
  assert(!buffers.Capture(object,address,5,ReadFake,&guest));
  assert(!buffers.Capture(object,address,(8u<<20)+1,ReadFake,&guest));
  assert(!buffers.Capture(object,address,bytes,nullptr,&guest));
  assert(!buffers.Capture(0,address,bytes,ReadFake,&guest));
  assert(!buffers.Capture(object,address,bytes,failing,&guest));
  assert(buffers.RetainedBytes()==0);
  const auto recovered=buffers.Capture(object,address,bytes,ReadFake,&guest);
  assert(recovered && recovered->bytes[0]==std::byte{0x99});
  // Direct live comparison skips the scratch reader on unchanged bytes.
  // A changed or unreadable allocation must not reuse a stale version.
  const auto compare=[](void* state,uint32_t at,const std::byte* expected,size_t n) noexcept -> std::optional<bool> {
    std::array<std::byte,12> live{};
    if(n!=live.size() || !ReadFake(state,at,live.data(),n))return {};
    return std::equal(live.begin(),live.end(),expected);
  };
  OriginalGuestBufferSnapshots direct(2*bytes,compare);
  const auto direct_first=direct.Capture(object,address,bytes,ReadFake,&guest);
  assert(direct_first);
  assert(direct.Stats().read_requests==1 && direct.Stats().read_bytes==bytes &&
         direct.Stats().published_versions==1);
  assert(direct.Capture(object,address,bytes,no_read,&guest)==direct_first);
  assert(direct.Stats().compare_requests==1 && direct.Stats().compare_bytes==bytes &&
         direct.Stats().reuse_hits==1 && direct.Stats().max_request_bytes==bytes &&
         direct.Stats().read_requests==1);
  W(guest,address,0x76543210u);
  const auto changed=direct.Capture(object,address,bytes,ReadFake,&guest);
  assert(changed && changed!=direct_first && changed->bytes[0]==std::byte{0x76});
  assert(direct_first->bytes[0]==std::byte{0x99});
  assert(direct.Stats().compare_requests==2 && direct.Stats().read_requests==2 &&
         direct.Stats().published_versions==2);
  direct.BeginFrame();
  assert(direct.RetainedBytes()==0);
  assert(direct.Stats().compare_requests==0 && direct.Stats().read_bytes==0);
  const auto next_frame=direct.Capture(object,address,bytes,no_read,&guest);
  assert(next_frame==changed && direct.RetainedBytes()==bytes);
  assert(direct.Stats().compare_requests==1 && direct.Stats().reuse_hits==1 &&
         direct.Stats().read_requests==0);
  direct.BeginFrame();
  W(guest,address,0x11223344u);
  const auto next_generation=direct.Capture(object,address,bytes,ReadFake,&guest);
  assert(next_generation && next_generation!=next_frame &&
      next_generation->bytes[0]==std::byte{0x11});
  assert(next_frame->bytes[0]==std::byte{0x76});
  direct.BeginFrame();
  direct.Reset();
  const auto must_read=direct.Capture(object,address,bytes,ReadFake,&guest);
  assert(must_read && must_read!=next_generation);
  const auto inaccessible=[](void*,uint32_t,const std::byte*,size_t) noexcept -> std::optional<bool> {return {};};
  OriginalGuestBufferSnapshots denied(2*bytes,inaccessible);
  assert(denied.Capture(object,address,bytes,ReadFake,&guest));
  assert(!denied.Capture(object,address,bytes,no_read,&guest));
  // GPU streaming revisions must not exhaust the per-Present capture
  // budget once no original Draw owns their previous immutable contents.
  // The only owner of each prior revision is then the cache itself.
  OriginalGuestBufferSnapshots streaming(bytes);
  for(uint32_t revision=1;revision<=2048;++revision) {
    W(guest,address,revision);
    const auto current=streaming.Capture(
        object,address,bytes,ReadFake,&guest);
    assert(current && current->guest_size==bytes &&
           streaming.RetainedBytes()==bytes);
    const auto check=uint32_t(std::to_integer<uint8_t>(current->bytes[0]))<<24 |
                     uint32_t(std::to_integer<uint8_t>(current->bytes[1]))<<16 |
                     uint32_t(std::to_integer<uint8_t>(current->bytes[2]))<<8 |
                     uint32_t(std::to_integer<uint8_t>(current->bytes[3]));
    assert(check==revision);
    // The temporary current owner is destroyed at the end of each pass.
  }
  streaming.Reset();
  assert(streaming.RetainedBytes()==0);
  // Failed/incomplete Draw preparation can release snapshots of many
  // different buffer objects before Present, not just revisions of one.
  OriginalGuestBufferSnapshots rotating(2*bytes);
  W(guest,address,0x01020304u);
  const auto retained=rotating.Capture(object,address,bytes,ReadFake,&guest);
  assert(retained);
  for(uint32_t i=1;i<=2048;++i){
    W(guest,address,i);
    const auto current=rotating.Capture(object+i*4u,address,bytes,ReadFake,&guest);
    assert(current&&rotating.RetainedBytes()==2*bytes);
    assert(retained->bytes[0]==std::byte{1});
  }
  W(guest,address,0x99887766u);
  const auto replacement=rotating.Capture(object,address,bytes,ReadFake,&guest);
  assert(replacement&&replacement!=retained&&replacement->bytes[0]==std::byte{0x99});
  assert(retained->bytes[0]==std::byte{1}&&rotating.RetainedBytes()==2*bytes);
  // Old versions initially retained by a Draw can become unowned before
  // Present. Reclaim only those expired revisions; keep live bytes immutable.
  OriginalGuestBufferSnapshots lifetime(2*bytes);
  for(uint32_t i=0;i<4096u;++i) {
    W(guest,address,i);
    auto a=lifetime.Capture(object,address,bytes,ReadFake,&guest);
    W(guest,address,i+1u);
    auto b=lifetime.Capture(object,address,bytes,ReadFake,&guest);
    assert(a && b && a!=b && lifetime.RetainedBytes()==2*bytes);
    W(guest,address,i+2u);
    assert(!lifetime.Capture(object,address,bytes,ReadFake,&guest));
    a.reset();
    assert(lifetime.RetainedBytes()==bytes);
    auto c=lifetime.Capture(object,address,bytes,ReadFake,&guest);
    assert(c && c!=b && lifetime.RetainedBytes()==2*bytes);
    b.reset();
    assert(lifetime.RetainedBytes()==bytes);
    lifetime.Reset();
    assert(lifetime.RetainedBytes()==0 && c->bytes.size()==bytes);
  }
}
}
int main() {
  TestOriginalRegisterReadWindow();
  CheckReplayRegisterWindow();
  // The visual mailbox may drop a frame, but it must never silently
  // transfer physical writeback across a lost source checkpoint.
  for(unsigned mode=0;mode<7u;++mode)for(bool labelled:{false,true}) {
    hulk::eor::gpu::OriginalSegmentAuthority authority;
    CompletedFrameMailbox mailbox(&authority);
    Frame frame{};frame.sequence=1;
    if(labelled)frame.native_segment_boundaries.push_back({4,2,1});
    if(mode==2u)frame.dropped=1u;
    mailbox.Publish(std::move(frame));
    switch(mode) {
      case 0:{Frame next{};next.sequence=2;mailbox.Publish(std::move(next));break;}
      case 1:assert(mailbox.DiscardIfSequence(1));break;
      case 2:assert(mailbox.ClaimRejectedIfSequence(1));break;
      case 3:mailbox.Reset();break;
      case 4:assert(mailbox.ClaimLatestIndependentIfSequence(1));break;
      case 5:assert(mailbox.Take());break;
      case 6:assert(!mailbox.DiscardIfSequence(2));break;
    }
    assert(authority.Valid());
    assert(authority.WritebackValid()==!(labelled && mode<4u));
  }
  // The actual producer and renderer must agree on the full modular
  // ticket range, including wrap, malformed addresses and epoch reset.
  {
    using hulk::eor::gpu::NativeSegmentBoundary;
    using hulk::eor::gpu::OriginalFenceWritebackIdentity;
    using hulk::eor::gpu::ValidNativeSegmentBoundaries;
    const RawCommand bind{CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{3,0,2}};
    FrameCapture capture;
    const auto append=[&](uint32_t ticket,uint32_t address=0x82001000u) {
      capture.RecordCommand(bind);
      NativeSegmentBoundary mark{3,ticket,capture.NextCommandPrefix(),
          OriginalFenceWritebackIdentity{address,0,0x82002000u}};
      capture.RecordNativeSegmentBoundary(capture.NextFrameSequence(),mark);
      return capture.HasRecordedNativeSegmentBoundary(mark);
    };
    assert(append(0xfffffffeu));
    assert(append(0u));
    assert(append(2u));
    auto wrapped=capture.Finish();
    assert(wrapped.native_segment_boundaries.size()==3u &&
        ValidNativeSegmentBoundaries(wrapped.native_segment_boundaries,wrapped.commands.size(),3u));
    assert(append(0u));
    assert(append(0x40000000u));
    assert(!append(0x80000000u));
    assert(!append(0x80000002u)); // rejected frame stays rejected
    assert(capture.Finish().native_segment_boundaries.empty());
    assert(append(10u));
    assert(!append(12u,0x82001001u));
    assert(capture.Finish().native_segment_boundaries.empty());
    assert(append(0u));
    assert(append(0x7ffffffeu));
    capture.Reset();
    assert(append(0x80000000u));
    assert(append(0x80000002u));
    assert(capture.Finish().native_segment_boundaries.size()==2u);
  }
  TestOriginalRectPostVsReference();
  TestOriginalFullscreenRectList();
  TestGeneralRectList();
  TestRectVertexOnlyAndInterpolation();
  TestRectClipAndPackedInterface();
  TestRectFlatSample();
  TestReferenceRectRasterPolicy();
  TestRectDepthBias();
  TestDepth20e4();
  TestDepth20e4Spirv();
  TestRectSmoothSpirvBuilder();
  {
    // Differential shape test against the old complete geometry count
    // gate. No actual vertex coverage is inferred by this prefilter.
    for(auto kind:{Kind::DrawVertices,Kind::DrawIndexedVertices}) {
      for(uint32_t primitive=0;primitive<32u;++primitive) {
        for(uint32_t count=0;count<=128u;++count) {
          RawDraw draw{};draw.kind=kind;draw.lr=0x82676344u;
          draw.function=kind==Kind::DrawVertices?0x8288DF30u:0x8288E318u;
          draw.gpr={1u,primitive,0u,0u,0u,0u,0u,0u};
          draw.gpr[kind==Kind::DrawVertices?3:4]=count;
          const auto indices=VerifiedRuntimeIndexCount(draw,primitive,count);
          const bool expected=indices && !IsOriginalRuntimePointDraw(draw) &&
              !IsOriginalRuntimeLineDraw(draw) &&
              (IsOriginalRuntimeRectDraw(draw)?*indices==3u:
               (*indices==3u || *indices==6u));
          assert(MayCoverOriginalFullscreen(draw)==expected);
        }
      }
    }
  }
  {
    using namespace hulk::eor::xdk;
    RawDraw rect{};
    rect.kind=Kind::DrawVertices;rect.function=0x8288DF30u;rect.lr=0x82676344u;
    rect.gpr={1u,kOriginalRectList,0u,6u,0u,0u,0u,0u};
    assert(IsOriginalRuntimeRectDraw(rect));
    assert(VerifiedRuntimeIndexCount(rect,kOriginalRectList,6u)==6u);
    assert(!MayCoverOriginalFullscreen(rect));
    assert(!VerifiedRuntimeIndexCount(rect,kOriginalRectList,3u));
    assert(!VerifiedTriangleListCount(kOriginalRectList,6u));
    rect.gpr[3]=5u;assert(!IsOriginalRuntimeRectDraw(rect));
    rect.kind=Kind::DrawIndexedVertices;rect.function=0x8288E318u;
    rect.gpr={1u,kOriginalRectList,0u,0u,3u,0u,0u,0u};
    assert(IsOriginalRuntimeRectDraw(rect));
    assert(VerifiedRuntimeIndexCount(rect,kOriginalRectList,3u)==3u);
    rect.function=0;assert(!IsOriginalRuntimeRectDraw(rect));
    rect.kind=Kind::EndVertices;assert(!IsOriginalRuntimeRectDraw(rect));
    // Fixture for the previously authenticated original wrapper and its
    // captured inline allocation. No assertion of an observed game frame.
    rect.function=0x8288D8F8u;rect.lr=0x82676344u;
    rect.observed_vs_matrices.emplace();
    rect.observed_vs_matrices->original_guest_device=1u;
    rect.observed_vs_matrices->original_vertex_declaration_guest_object=2u;
    rect.inline_vertices.emplace();
    auto& b=*rect.inline_vertices;
    b.declaration.object=2u;b.declaration.streams=1u;
    b.declaration.elements.push_back({0u,0u,0x1a23a6u,0u});
    b.primitive=kOriginalRectList;b.stride=16u;b.vertex_count=3u;
    b.original_rect_entry_lr=0x82670000u;
    auto payload=std::make_shared<OriginalGuestBufferBytes>();
    payload->guest_object=3u;payload->guest_address=0x82001000u;
    payload->guest_size=48u;payload->bytes.resize(48u);
    b.payload=payload;
    assert(!IsOriginalRuntimeRectDraw(rect));
    rect.inline_topology_witness=OriginalInlineTopologyWitness{
      kOriginalRectList,16u,3u,b.original_rect_entry_lr};
    assert(MayCoverOriginalFullscreen(rect));
    assert(IsOriginalRuntimeRectDraw(rect));
    assert(VerifiedRuntimeIndexCount(rect,kOriginalRectList,3u)==3u);
    assert(!VerifiedRuntimeIndexCount(rect,kOriginalRectList,6u));
    rect.inline_topology_witness->vertex_count=6u;
    assert(!IsOriginalRuntimeRectDraw(rect));
    rect.inline_topology_witness->vertex_count=3u;
    rect.inline_topology_witness->entry_lr+=4u;
    assert(!IsOriginalRuntimeRectDraw(rect));
    rect.inline_topology_witness->entry_lr=b.original_rect_entry_lr;
    b.original_line_entry_lr=0x82651964u;
    assert(!IsOriginalRuntimeRectDraw(rect));
    b.original_line_entry_lr=0;
    payload->bytes.pop_back();
    assert(!IsOriginalRuntimeRectDraw(rect));
  }
  // A masked RGB or alpha equation cannot affect the written channels.
  // Preserve every bit of an active equation for exact Vulkan PSO creation.
  {
    OriginalXdkFixedGraphicsState fixed{};
    fixed.original_guest_device=1;
    constexpr std::array<size_t,4> indices{43,51,52,53};
    constexpr std::array<size_t,4> color_indices{1,3,4,5};
    for(uint32_t slot=0;slot<4;++slot) {
      fixed.original_register_values[color_indices[slot]]=7u<<16u;
      for(uint32_t mask=0;mask<16;++mask) {
        fixed.original_register_values[20]=mask<<(4u*slot);
        constexpr uint32_t rgb=0x1f0au,alpha=0x1f1fu;
        fixed.original_register_values[indices[slot]]=rgb|(alpha<<16u);
        const auto actual=ReadOriginalColorSlotState(fixed,slot);
        const uint32_t expected=((mask&7u)?rgb:1u)|(((mask&8u)?alpha:1u)<<16u);
        assert(actual && actual->blend==expected && actual->component_mask==mask && actual->format==7u);
      }
    }
  }
  CheckOriginalColorAttachmentCapture();
  CheckReplayIndexPayloadBounds();
  CheckReplayVertexPayload();
  {
    RawDraw point{};
    point.kind=Kind::DrawVertices;point.function=0x8288DF30u;
    point.lr=0x82667718u;point.gpr[0]=0x40002880u;
    point.gpr[1]=1;point.gpr[3]=7;
    assert(IsOriginalRuntimePointDraw(point));
    assert(VerifiedRuntimeIndexCount(point,1,7)==7u);
    assert(!VerifiedRuntimeIndexCount(point,1,6));
    assert(!VerifiedRuntimeTriangleListCount(1,7));
    point.lr=0x8268BFE4u;
    assert(!VerifiedRuntimeIndexCount(point,1,7));
  }
  CheckBoundVertexWindow();
  CheckIndexDmaFormats();
  hulk::eor::tests::TestEngineIndexAllocation();
  hulk::eor::tests::TestEngineVertexDeclaration();
  hulk::eor::tests::TestEngineMaterialPass();
  hulk::eor::tests::TestNativeDepthControl();
  hulk::eor::tests::TestEngineMaterialTextures();
  // The source-defined geometry wrapper preserves the outer call LR.
  // These guest-memory fixtures exercise its exact buffer owner fields.
  {
    GuestMemory mem;
    RawDraw wrapper{Kind::DrawIndexedVertices,0x8288E318u,0x826676A8u,
                    {0x500,4,0,0,12,0,0,0}};
    wrapper.observed_vs_matrices=OriginalVsMatrices{};
    auto& live=*wrapper.observed_vs_matrices;
    live.original_guest_device=0x500;
    live.original_vertex_declaration_guest_object=0x900;
    live.original_vertex_buffer_guest_objects[0]=0x160;
    live.original_index_buffer_guest_object=0x130;
    W(mem,0x300,0x500);W(mem,0x184,0x900);W(mem,0x110,12);
    // Independent EoR parameters can be produced before any XDK Draw.
    // The production adapter below must agree with this source-only result.
    const auto read=[&](uint32_t address)->std::optional<uint32_t>{
      std::array<std::byte,4> bytes{};
      if(!ReadFake(&mem,address,bytes.data(),bytes.size()))return {};
      return MaterialWord(bytes.data());
    };
    const auto engine=hulk::eor::native::PrepareEngineGeometrySubmission(
        hulk::eor::native::EngineGeometryKind::IndexedTriangles,0x100,0x300,read);
    assert(engine && engine->count==12 && engine->index==0x130 &&
           engine->vertex==0x160 && engine->declaration==0x900);
    // Entry identity must survive a declaration object's lazy realization.
    using hulk::eor::native::EngineGeometryEntry;
    using hulk::eor::native::EngineGeometryKind;
    const EngineGeometryEntry entry{EngineGeometryKind::IndexedTriangles,0x100,0x300};
    W(mem,0x184,0);assert(!hulk::eor::native::ReadBoundEngineGeometry(entry,read));
    W(mem,0x184,0x900);W(mem,0x188,32);
    W(mem,0x30c,0x184);W(mem,0x310,0x158);
    W(mem,0x314,0x124);W(mem,0x318,32);
    const auto bound=hulk::eor::native::ReadBoundEngineGeometry(entry,read);
    assert(bound && bound->vertex_stride==32 && bound->declaration==0x900);
    W(mem,0x178,0x2003);W(mem,0x17c,0x100);
    const auto allocation=hulk::eor::native::ReadEngineVertexAllocation(bound->vertex,bound->vertex_stride,read);
    assert(allocation && allocation->address==0x2000 && allocation->bytes==0x100 && allocation->stride==32);
    W(mem,0x318,36);assert(!hulk::eor::native::ReadBoundEngineGeometry(entry,read));W(mem,0x318,32);
    const auto from_entry=ValidateEngineGeometrySubmission(wrapper,*bound);
    assert(from_entry && from_entry->element_count==12 && from_entry->index==0x130);
    wrapper.gpr[4]=15;
    assert(!ValidateEngineGeometrySubmission(wrapper,*engine));
    wrapper.gpr[4]=12;
    const auto binding=ReadOriginalGeometryWrapperOwner(wrapper,0x300,0x100,ReadFake,&mem);
    assert(binding && binding->geometry==0x100 && binding->index==0x130 &&
           binding->element_count==12 && !binding->point_list);
    wrapper.original_geometry_wrapper=binding;
    assert(DecodeOriginalIndexedXdkCall(wrapper)->index_count==12);
    wrapper.gpr[4]=15;
    assert(!DecodeOriginalIndexedXdkCall(wrapper));
    wrapper.gpr[4]=12;
    wrapper.original_geometry_wrapper.reset();
    W(mem,0x110,15);
    assert(!ReadOriginalGeometryWrapperOwner(wrapper,0x300,0x100,ReadFake,&mem));
    W(mem,0x110,12);
    live.original_vertex_buffer_guest_objects[0]=0x164;
    assert(!ReadOriginalGeometryWrapperOwner(wrapper,0x300,0x100,ReadFake,&mem));
    // 826676C0 uses the same declaration/VB fields but count at +12.
    // The old index buffer may remain bound; points never consume it.
    live.original_vertex_buffer_guest_objects[0]=0x160;
    W(mem,0x10c,7);
    wrapper.kind=Kind::DrawVertices;wrapper.function=0x8288DF30u;
    wrapper.lr=0x82667718u;wrapper.gpr={0x500,1,0,7,0,0,0,0};
    const auto points=ReadOriginalGeometryWrapperOwner(wrapper,0x300,0x100,ReadFake,&mem);
    assert(points && points->point_list && !points->screen_quad &&
           !points->index && points->element_count==7);
    wrapper.original_geometry_wrapper=points;
    assert(DecodeOriginalVerticesXdkCall(wrapper)->vertex_count==7);
    assert(VerifiedRuntimeIndexCount(wrapper,1,7)==7u);
    wrapper.gpr[3]=8;
    assert(!DecodeOriginalVerticesXdkCall(wrapper));
    assert(!VerifiedRuntimeIndexCount(wrapper,1,8));
    assert(!ReadOriginalGeometryWrapperOwner(wrapper,0x300,0x100,ReadFake,&mem));
  }
  // SHA-pinned USA PPC AOT verified one direct bl into DrawVertices and
  // five into DrawIndexedVertices. Tail branches do NOT create an LR:
  // never mistake their callsite+4 for an authenticated source owner.
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288DF30u,0x82676430u)==0x82676400u);
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x82640614u)==0x82640578u);
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x8264164Cu)==0x82641618u);
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x8265B53Cu)==0x8265B420u);
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x82668184u)==0x826680B8u);
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x8266899Cu)==0x826688D0u);
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x826762BCu)==0u); // tail b, LR cannot be derived
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288DF30u,0x826762E8u)==0u); // another original tail b
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288E318u,0x82676430u)==0u); // incompatible XDK method
  static_assert(ProvenUsaXdkDirectBlCaller(
      0x8288DF30u,0x82640614u)==0u);
  static_assert(ProvenUsaXdkDirectBlCaller(0,0)==0u);
  // These are original EoR engine VIRTUAL shader calls, not guessed XDK
  // draw methods. Each method address was proven against a named original
  // shader .rdata vtable and a live shader instance in the private USA dump.
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x8265B420u)==0x82066504u); // Decal
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x82668D50u)==0x8206EBFCu); // TexturedRect
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x82669630u)==0x8206ECACu); // ScreenRect
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x8266A0C0u)==0x8206ED6Cu); // Font
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x8266CC28u)==0x8206F5DCu); // Sky
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x8266DDD0u)==0x8206F7CCu); // FlatShadow
  // 33 DIFFERENT original shader classes share the identical virtual
  // method address. Live original guest vtable, not method-only identity,
  // determines which class really owned the nested XDK Draw.
  static_assert(ProvenUsaEorShaderMethodEntry(0x826432F0u));
  static_assert(ProvenUsaEorShaderMethodVtablePair(
      0x826432F0u,0x82066294u)); // EBuildingWithWindowsShader
  static_assert(ProvenUsaEorShaderMethodVtablePair(
      0x826432F0u,0x8206636Cu)); // ESkyDomeShader
  static_assert(!ProvenUsaEorShaderMethodVtablePair(
      0x826432F0u,0x8206ED6Cu)); // EFontShader has distinct method
  static_assert(!ProvenUsaEorShaderMethodVtablePair(
      0x8266A0C0u,0x82066294u));
  static_assert(!ProvenUsaEorShaderMethodVtablePair(0,0));
  static_assert(!ProvenUsaEorShaderMethodVtablePair(
      0x826432F0u,0));
  static_assert(ProvenUsaEorShaderVtableForMethod(0x826432F0u)==0u);
  static_assert(ProvenUsaEorShaderVtableForMethod(
      0x8288E318u)==0u); // Original XDK function is not a shader instance
  static_assert(ProvenUsaEorShaderVtableForMethod(0u)==0u);
  CheckBufferSnapshots();
  // Actual USA Decal PPC at 0x8265B538 passes a geometry descriptor
  // discovered from its own render-item r28 through guest +0x3C,
  // then binds original XDK VB=geometry+0x18 and IB=geometry+0x38.
  // This direct original engine Draw ABI does NOT authorize material
  // effect/pass identity; only source guest geometry IDs are proven.
  RawDraw exact_decal{
      Kind::DrawIndexedVertices,0x8288E318u,0x8265B53Cu,
      {0x40002880u,4u,0u,0u,6u,0u,0u,0u}};
  exact_decal.observed_vs_matrices=OriginalVsMatrices{};
  exact_decal.observed_vs_matrices->original_guest_device=0x40002880u;
  exact_decal.observed_vs_matrices->
      original_vertex_buffer_guest_objects[0]=0xA0000018u;
  exact_decal.observed_vs_matrices->
      original_index_buffer_guest_object=0xA0000038u;
  OriginalEorShaderMethodAtDraw decal_owner{};
  decal_owner.original_shader_method_guest=0x8265B420u;
  decal_owner.original_shader_instance_guest=0xA3100010u;
  decal_owner.original_shader_vtable_guest=0x82066504u;
  decal_owner.nesting_depth=1;
  decal_owner.original_shader_method_vtable_verified=true;
  decal_owner.original_decal_render_item_guest=0xA3100F00u;
  decal_owner.original_decal_geometry_guest=0xA0000000u;
  decal_owner.original_decal_xdk_vb_ib_binding_verified=true;
  exact_decal.original_engine_shader_method=decal_owner;
  assert(ValidOriginalDecalGeometryBinding(exact_decal));
  // The genuine original 0x82642A88 calls shader vtable+44 at
  // bctrl 0x82642BD4. All 52 known original classes have one of 22
  // source method entrypoints, with 27 classes sharing 0x82642370.
  static_assert(ProvenUsaEorRenderItemMethodEntry(0x82642370u));
  static_assert(ProvenUsaEorRenderItemMethodVtablePair(
      0x82642370u,0x82066504u)); // Decal
  static_assert(ProvenUsaEorRenderItemMethodVtablePair(
      0x82642370u,0x8206ED6Cu)); // original EFontShader
  static_assert(ProvenUsaEorRenderItemMethodVtablePair(
      0x82663EF8u,0x82066074u)); // light outside
  static_assert(!ProvenUsaEorRenderItemMethodVtablePair(
      0x82642370u,0x82066074u)); // wrong class
  static_assert(!ProvenUsaEorRenderItemMethodVtablePair(
      0x8263DCD0u,0x82066504u)); // building-vs-Decal
  auto source_item=exact_decal;
  source_item.original_engine_shader_method->
      original_engine_item_method_guest=0x82642370u;
  source_item.original_engine_shader_method->
      original_engine_render_item_guest=0xA3100F00u;
  source_item.original_engine_shader_method->
      original_engine_render_item_context_guest=0xA3491120u;
  source_item.original_engine_shader_method->
      original_engine_render_item_vtable_guest=0x8206A100u;
  source_item.original_engine_shader_method->
      original_engine_render_item_material_guest=0xA3120010u;
  source_item.original_engine_shader_method->
      original_engine_item_material_source_verified=true;
  source_item.original_engine_shader_method->
      original_engine_item_abi_verified=true;
  assert(ValidOriginalEorSourceRenderItem(source_item));
  auto foreign_item=source_item;
  foreign_item.original_engine_shader_method->
      original_engine_item_method_guest=0x82663EF8u;
  assert(!ValidOriginalEorSourceRenderItem(foreign_item));
  foreign_item=source_item;
  foreign_item.original_engine_shader_method->
      original_engine_item_abi_verified=false;
  assert(!ValidOriginalEorSourceRenderItem(foreign_item));
  foreign_item=source_item;
  foreign_item.original_engine_shader_method->
      original_engine_render_item_guest=0u;
  assert(!ValidOriginalEorSourceRenderItem(foreign_item));
  foreign_item=source_item;
  foreign_item.original_engine_shader_method->
      original_engine_render_item_vtable_guest=0u;
  assert(!ValidOriginalEorSourceRenderItem(foreign_item));
  foreign_item=source_item;
  foreign_item.original_engine_shader_method->
      original_engine_render_item_material_guest=0u;
  assert(!ValidOriginalEorSourceRenderItem(foreign_item));
  foreign_item=source_item;
  foreign_item.original_engine_shader_method->
      original_engine_item_material_source_verified=false;
  assert(!ValidOriginalEorSourceRenderItem(foreign_item));
  // Real Decal source 0x82642C68 calls the original item virtual
  // material method+48, then source binder 0x825F8A50 with original
  // descriptor pointer in r4 at LR=0x82642CB4. The binder loads
  // descriptor+0 and +8; these words are NOT a proven effect pass.
  exact_decal.original_engine_shader_method->
      original_decal_material_descriptor_guest=0xA380B000u;
  exact_decal.original_engine_shader_method->
      original_decal_material_context_guest=0xA3100040u;
  exact_decal.original_engine_shader_method->
      original_decal_material_word0=0xA380B140u;
  exact_decal.original_engine_shader_method->
      original_decal_material_word8=0x00000004u;
  exact_decal.original_engine_shader_method->
      original_decal_item_material_binding_verified=true;
  assert(ValidOriginalDecalItemMaterialBinding(exact_decal));
  auto invalid_material=exact_decal;
  invalid_material.original_engine_shader_method->
      original_decal_item_material_binding_verified=false;
  assert(!ValidOriginalDecalItemMaterialBinding(invalid_material));
  invalid_material=exact_decal;
  invalid_material.original_engine_shader_method->
      original_decal_material_descriptor_guest=0u;
  assert(!ValidOriginalDecalItemMaterialBinding(invalid_material));
  invalid_material=exact_decal;
  invalid_material.original_engine_shader_method->
      original_decal_material_context_guest=0u;
  assert(!ValidOriginalDecalItemMaterialBinding(invalid_material));
  invalid_material=exact_decal;
  invalid_material.original_engine_shader_method->
      original_decal_xdk_vb_ib_binding_verified=false;
  assert(!ValidOriginalDecalItemMaterialBinding(invalid_material));
  // Original USA material 0x825F84C0 selects a 1-based source
  // state from the actual 92-byte table; indices at +84/+85 pick
  // unique stage entries in independent source VS/PS tables. Actual
  // 0x82874390/0x82874090 writes shader guest IDs to XDK device
  // +12696/+12692, independently observed on this SAME PPC Draw.
  auto pass=exact_decal;
  pass.original_engine_shader_method->
      original_pass_material_context_guest=0xA3100040u;
  pass.original_engine_shader_method->original_pass_state_one_based=2u;
  pass.original_engine_shader_method->
      original_pass_vertex_handle_entry_guest=0xA3102008u;
  pass.original_engine_shader_method->
      original_pass_pixel_handle_entry_guest=0xA3103010u;
  pass.original_engine_shader_method->
      original_pass_vs_xdk_guest_object=0xA3210000u;
  pass.original_engine_shader_method->
      original_pass_ps_xdk_guest_object=0xA3211000u;
  pass.original_engine_shader_method->
      original_pass_vs_ps_xdk_binding_verified=true;
  pass.observed_vs_matrices->original_vs_guest_object=0xA3210000u;
  pass.observed_vs_matrices->original_ps_guest_object=0xA3211000u;
  assert(ValidOriginalShaderPassStageBinding(pass));
  // Original 0x825F84C0 source material pass state has its own
  // 4-byte sampler STATE table at context+196; index/count at
  // state record +80 (BE16) and +87. Here source slot0 and slot3
  // have REAL guest XDK device+12544 texture objects at this Draw.
  pass.original_engine_shader_method->
      original_pass_sampler_slot_mask=(uint16_t(1u)<<0)|
                                      (uint16_t(1u)<<3);
  pass.original_engine_shader_method->
      original_pass_sampler_slots_verified=true;
  pass.original_engine_shader_method->
      original_pass_live_texture_objects_present=true;
  pass.observed_vs_matrices->original_texture_guest_objects[0]=0xA3331000u;
  pass.observed_vs_matrices->original_texture_guest_objects[3]=0xA3334000u;
  assert(ValidOriginalShaderPassSamplerStateAtDraw(pass));
  auto wrong_sampler=pass;
  wrong_sampler.observed_vs_matrices->
      original_texture_guest_objects[3]=0u;
  assert(!ValidOriginalShaderPassSamplerStateAtDraw(wrong_sampler));
  wrong_sampler=pass;
  wrong_sampler.original_engine_shader_method->
      original_pass_vs_ps_xdk_binding_verified=false;
  assert(!ValidOriginalShaderPassSamplerStateAtDraw(wrong_sampler));
  wrong_sampler=pass;
  wrong_sampler.original_engine_shader_method->
      original_pass_sampler_slots_verified=false;
  assert(!ValidOriginalShaderPassSamplerStateAtDraw(wrong_sampler));
  // A read-only source pass with no stated sampler-state table cannot
  // invent a proven texture fetch, even when stale guest textures linger.
  wrong_sampler=pass;
  wrong_sampler.original_engine_shader_method->
      original_pass_sampler_slot_mask=0;
  wrong_sampler.original_engine_shader_method->
      original_pass_live_texture_objects_present=false;
  assert(ValidOriginalShaderPassSamplerStateAtDraw(wrong_sampler));
  // Inherited state needs independent shader usage and fetch evidence.
  assert(!HasOriginalLiveSampledPixelSlots(wrong_sampler,1u<<3));
  wrong_sampler.observed_live_pixel_shader_header.emplace();
  wrong_sampler.observed_live_pixel_shader_header->pixel_sampling.emplace();
  wrong_sampler.observed_live_pixel_shader_header->pixel_sampling->sampled_slots=1u<<3;
  assert(!HasOriginalLiveSampledPixelSlots(wrong_sampler,1u<<3));
  auto inherited_registers=std::make_shared<OriginalShaderRegisters>();
  inherited_registers->valid_pixel_fetch=1u<<3;
  wrong_sampler.observed_shader_constants=inherited_registers;
  assert(HasOriginalLiveSampledPixelSlots(wrong_sampler,1u<<3));
  assert(!HasOriginalLiveSampledPixelSlots(wrong_sampler,(1u<<0)|(1u<<3)));
  wrong_sampler.observed_vs_matrices->original_texture_guest_objects[3]=0u;
  assert(!HasOriginalLiveSampledPixelSlots(wrong_sampler,1u<<3));
  auto mismatched_pass=pass;
  mismatched_pass.observed_vs_matrices->
      original_ps_guest_object=0xA3211004u;
  assert(!ValidOriginalShaderPassStageBinding(mismatched_pass));
  mismatched_pass=pass;
  mismatched_pass.observed_vs_matrices->
      original_vs_guest_object=0xA3210004u;
  assert(!ValidOriginalShaderPassStageBinding(mismatched_pass));
  mismatched_pass=pass;
  mismatched_pass.original_engine_shader_method->
      original_pass_vs_ps_xdk_binding_verified=false;
  assert(!ValidOriginalShaderPassStageBinding(mismatched_pass));
  mismatched_pass=pass;
  mismatched_pass.original_engine_shader_method->
      original_pass_material_context_guest=0u;
  assert(!ValidOriginalShaderPassStageBinding(mismatched_pass));
  mismatched_pass=pass;
  mismatched_pass.original_engine_shader_method->
      original_pass_state_one_based=0u;
  assert(!ValidOriginalShaderPassStageBinding(mismatched_pass));
  auto incorrect_decal=exact_decal;
  incorrect_decal.observed_vs_matrices->
      original_index_buffer_guest_object=0xA0000040u;
  assert(!ValidOriginalDecalGeometryBinding(incorrect_decal));
  incorrect_decal=exact_decal;
  incorrect_decal.original_engine_shader_method->
      original_decal_geometry_guest=0xA0001000u;
  assert(!ValidOriginalDecalGeometryBinding(incorrect_decal));
  incorrect_decal=exact_decal;
  incorrect_decal.lr=0x8265B540u;
  assert(!ValidOriginalDecalGeometryBinding(incorrect_decal));
  incorrect_decal=exact_decal;
  incorrect_decal.original_engine_shader_method->
      original_decal_xdk_vb_ib_binding_verified=false;
  assert(!ValidOriginalDecalGeometryBinding(incorrect_decal));
  incorrect_decal=exact_decal;
  incorrect_decal.original_engine_shader_method->
      original_shader_method_guest=0x826432F0u;
  assert(!ValidOriginalDecalGeometryBinding(incorrect_decal));
  assert(VerifiedTriangleListCount(4u,3u)==3u);
  assert(VerifiedTriangleListCount(4u,6u)==6u);
  assert(VerifiedTriangleListCount(6u,4u)==6u);
  assert(VerifiedTriangleListCount(6u,3u)==3u);
  assert(OriginalTriangleFanVertex(0,0)==0u &&
         OriginalTriangleFanVertex(0,1)==1u &&
         OriginalTriangleFanVertex(0,2)==2u &&
         OriginalTriangleFanVertex(1,0)==0u &&
         OriginalTriangleFanVertex(1,1)==2u &&
         OriginalTriangleFanVertex(1,2)==3u);
  assert(OriginalTriangleStripVertex(0,0)==0u &&
         OriginalTriangleStripVertex(0,1)==1u &&
         OriginalTriangleStripVertex(0,2)==2u &&
         OriginalTriangleStripVertex(1,0)==2u &&
         OriginalTriangleStripVertex(1,1)==1u &&
         OriginalTriangleStripVertex(1,2)==3u &&
         OriginalTriangleStripVertex(2,0)==2u &&
         OriginalTriangleStripVertex(2,1)==3u &&
         OriginalTriangleStripVertex(2,2)==4u);
  static_assert(kOriginalTriangleFan==5u && kOriginalTriangleStrip==6u);
  // The exact geometry order established by USA initializer 0x8268b908:
  // Draw 466 / Resolve 530 in cloud QA #318/#320. The old fan shares
  // an exterior edge and must never establish full color initialization.
  {
    const std::array<std::array<float,4>,4> quad{{
        {-1.f,1.f,0.f,1.f},{1.f,1.f,0.f,1.f},
        {-1.f,-1.f,0.f,1.f},{1.f,-1.f,0.f,1.f}}};
    std::array<uint32_t,6> fan{},strip{};
    for(uint32_t triangle=0;triangle<2u;++triangle)
      for(uint32_t corner=0;corner<3u;++corner) {
        fan[3u*triangle+corner]=OriginalTriangleFanVertex(triangle,corner);
        strip[3u*triangle+corner]=OriginalTriangleStripVertex(triangle,corner);
      }
    assert(!hulk::eor::native::CoversOriginalFullscreenRectangle(quad,fan));
    assert(hulk::eor::native::CoversOriginalFullscreenRectangle(quad,strip));
    auto partial=quad;partial[3][0]=.5f;
    assert(!hulk::eor::native::CoversOriginalFullscreenRectangle(partial,strip));
  }
  // Original wrapper 0x826762c0 / 0x82676400 converts primitives to
  // elements using the verified table, before the XDK draw entry.
  assert(OriginalPrimitiveElementCount(6u,2u)==4u);
  assert(OriginalPrimitiveElementCount(5u,2u)==4u);
  assert(OriginalPrimitiveElementCount(4u,2u)==6u);
  assert(OriginalPrimitiveElementCount(13u,2u)==8u);
  assert(!OriginalPrimitiveElementCount(8u,2u)); // RECTLIST is not a quad
  assert(!OriginalPrimitiveElementCount(6u,UINT32_MAX));
  assert(!OriginalPrimitiveElementCount(4u,0u));
  assert(!OriginalTriangleListIndexCount(4u,4u));
  assert(!OriginalTriangleListIndexCount(13u,5u));
  assert(!OriginalTriangleListIndexCount(6u,2u));
  assert(!OriginalTriangleListIndexCount(13u,UINT32_MAX-3u));
  const std::array<uint32_t,6> expected_strip{0,1,2,2,1,3},expected_fan{0,1,2,0,2,3};
  for(uint32_t i=0;i<6u;++i) {
    assert(OriginalTriangleListSourcePosition(6u,i)==expected_strip[i]);
    assert(OriginalTriangleListSourcePosition(5u,i)==expected_fan[i]);
    assert(OriginalTriangleListSourcePosition(4u,i)==i);
    assert(OriginalTriangleListSourcePosition(13u,i)==expected_fan[i]);
    assert(OriginalTriangleListSourcePosition(13u,i+6u)==expected_fan[i]+4u);
  }
  for(uint32_t primitive:{4u,5u,6u,13u})for(uint32_t n=1;n<=128u;++n) {
    const auto elements=OriginalPrimitiveElementCount(primitive,n);
    assert(elements);
    const auto indices=OriginalTriangleListIndexCount(primitive,*elements);
    assert(indices && *indices==n*(primitive==13u?6u:3u));
    for(uint32_t i=0;i<*indices;++i)
      assert(OriginalTriangleListSourcePosition(primitive,i)<*elements);
  }
  assert(!VerifiedTriangleListCount(5u,4u));
  assert(!VerifiedTriangleListCount(6u,2u));
  assert(!VerifiedTriangleListCount(6u,UINT32_MAX));

  // The original Hulk USA device shadow state has proven BE c7..c25 VS
  // registers and VS/PS guest object slots. Capture at the actual Draw.
  GuestMemory guest;
  // Original USA XDK ClearF captures the source memory BEFORE the actual
  // PPC method clears the guest targets: r5 RECT*, r6 float4*, f1=Z.
  const uint32_t clear_rect=0x100u,clear_color=0x140u;
  for(unsigned i=0;i<4;++i) {
    W(guest,clear_rect+4*i,(i%2==0 ? (i==0?0u:1280u) :
                                        (i==1?0u:720u)));
    W(guest,clear_color+4*i,
      std::bit_cast<uint32_t>(i==0?0.25f:i==1?0.5f:i==2?0.75f:1.f));
  }
  const std::array<uint32_t,8> clear_args{
      0x40002880u,0x31u,clear_rect,clear_color,0u,0x37u,0u,0u};
  const auto original_clear=CaptureOriginalXdkClearF(
      clear_args,0.625,ReadFake,&guest);
  assert(original_clear && original_clear->flags==0x31u &&
         original_clear->has_rect && original_clear->has_color &&
         original_clear->rect[2]==1280 &&
         original_clear->rect[3]==720 &&
         original_clear->color[0]==0.25f &&
         original_clear->color[2]==0.75f &&
         original_clear->depth==0.625f &&
         original_clear->stencil==0x37u);
  assert(IsOriginalFullTargetClear(*original_clear,1280,720));
  assert(!IsOriginalFullTargetClear(*original_clear,1920,1080));
  auto partial=*original_clear;
  partial.rect[2]=640;
  assert(!IsOriginalFullTargetClear(partial,1280,720));
  partial=*original_clear;
  partial.flags=0x02u; // native backend cannot assume RT1 is main RT0
  assert(!IsOriginalFullTargetClear(partial,1280,720));
  auto invalid_args=clear_args;
  invalid_args[3]=0;
  assert(!CaptureOriginalXdkClearF(invalid_args,0.625,ReadFake,&guest));
  invalid_args=clear_args;
  invalid_args[2]=0x7ffffff0u;
  assert(!CaptureOriginalXdkClearF(invalid_args,0.625,ReadFake,&guest));
  invalid_args=clear_args;
  invalid_args[1]=0x100u;
  assert(!CaptureOriginalXdkClearF(invalid_args,0.625,ReadFake,&guest));
  auto depth_only=clear_args;
  depth_only[1]=0x30u;
  depth_only[3]=0x7ffffff1u; // unused color argument
  const auto ds=CaptureOriginalXdkClearF(depth_only,0.625,ReadFake,&guest);
  assert(ds && !ds->has_color && ds->depth==0.625f && ds->stencil==0x37u);
  depth_only[1]=0x31u;
  assert(!CaptureOriginalXdkClearF(depth_only,0.625,ReadFake,&guest));
  assert(!CaptureOriginalXdkClearF(clear_args,1.5,ReadFake,&guest));
  W(guest,clear_color,std::bit_cast<uint32_t>(
      std::numeric_limits<float>::quiet_NaN()));
  assert(!CaptureOriginalXdkClearF(clear_args,0.625,ReadFake,&guest));
  W(guest,clear_color,std::bit_cast<uint32_t>(0.25f));
  constexpr uint32_t device=0x2000;
  W(guest,device+12696,0x82ABCDEF);
  W(guest,device+12692,0x82FEDCBA);
  W(guest,device+11820,0x82345678);
  W(guest,device+12436,0x826789AB);
  W(guest,device+12460,0x82123456);
  W(guest,device+12460+15*4,0x82F01234);
  W(guest,device+12440,0x82888888);
  W(guest,device+12456,0x82999999);
  W(guest,device+12544,0x8200BEEF);
  W(guest,device+12548,0x8200BABE);
  W(guest,device+1920+11*16,std::bit_cast<uint32_t>(1.5f));
  W(guest,device+11856,1);
  const std::array<float,6> viewport{23,17,800,480,0.2f,0.7f};
  for(uint32_t i=0;i<viewport.size();++i) W(guest,device+12648u+4u*i,std::bit_cast<uint32_t>(viewport[i]));
  W(guest,device+12676,0xfffffffeu); W(guest,device+12684,811);
  const auto matrix=CaptureUsaVsMatrices(device,ReadFake,&guest);
  assert(matrix && matrix->raster && matrix->raster->scissor_enabled);
  assert(matrix->raster->x==23 && matrix->raster->width==800 && matrix->raster->height==480);
  assert(matrix->raster->min_depth==0.2f && matrix->raster->max_depth==0.7f);
  assert(matrix->raster->scissor[0]==-2 && matrix->raster->scissor[2]==811);
  assert(matrix && matrix->original_guest_device==device &&
         matrix->original_vs_guest_object==0x82ABCDEFu &&
         matrix->original_ps_guest_object==0x82FEDCBAu &&
         matrix->original_vertex_declaration_guest_object==0x82345678u &&
         matrix->original_index_buffer_guest_object==0x826789ABu &&
         matrix->original_vertex_buffer_guest_objects[0]==0x82123456u &&
         matrix->original_vertex_buffer_guest_objects[15]==0x82F01234u &&
         matrix->original_vertex_buffer_guest_objects[1]==0u &&
         matrix->original_rt0_guest_object==0x82888888u &&
         matrix->original_depth_guest_object==0x82999999u &&
         matrix->original_texture_guest_objects[0]==0x8200BEEFu &&
         matrix->original_texture_guest_objects[1]==0x8200BABEu);
  const auto view=ReadOriginalMatrix(*matrix,11,4);
  assert(view && view->original_register_count==4 &&
         view->values[0]==1.5f && view->values[15]==0.f);
  const auto world3=ReadOriginalMatrix(*matrix,7,3);
  assert(world3 && world3->original_register_count==3);
  assert(!ReadOriginalMatrix(*matrix,7,5));
  assert(!ReadOriginalMatrix(*matrix,23,4));
  W(guest,device+1920+7*16,
    std::bit_cast<uint32_t>(std::numeric_limits<float>::quiet_NaN()));
  const auto nonfinite=CaptureUsaVsMatrices(device,ReadFake,&guest);
  assert(nonfinite && !ReadOriginalMatrix(*nonfinite,7,4) &&
         ReadOriginalMatrix(*nonfinite,11,4));
  assert(!CaptureUsaVsMatrices(0,ReadFake,&guest));
  assert(!CaptureUsaVsMatrices(UINT32_MAX,ReadFake,&guest));
  // The verified USA +1920 VS and +6016 PS banks contain 256 registers
  // EACH. Original pixel-lighting inputs must not be guessed from VS c7..25.
  W(guest,device+1920+255*16,std::bit_cast<uint32_t>(42.0f));
  W(guest,device+6016+0*16,std::bit_cast<uint32_t>(0.125f));
  W(guest,device+6016+127*16,std::bit_cast<uint32_t>(2.5f));
  W(guest,device+6016+255*16,std::bit_cast<uint32_t>(99.0f));
  OriginalShaderRegisters complete;
  const auto shader_objects=CaptureUsaShaderObjects(device,ReadFake,&guest);
  assert(shader_objects && shader_objects->vertex==matrix->original_vs_guest_object &&
         shader_objects->pixel==matrix->original_ps_guest_object);
  assert(!CaptureUsaShaderObjects(UINT32_MAX,ReadFake,&guest));
  using PixelKind=OriginalPixelStageKind;
  static_assert(ClassifyOriginalPixelStage(1,2,0,15,0,0)==PixelKind::BoundProgram);
  static_assert(ClassifyOriginalPixelStage(1,0,3,0,6,0)==PixelKind::VertexOnlyDepthStencil);
  static_assert(ClassifyOriginalPixelStage(1,0,3,0,1,0)==PixelKind::VertexOnlyDepthStencil);
  static_assert(ClassifyOriginalPixelStage(1,0,0,0,0,0)==PixelKind::VertexOnlyNoColor);
  static_assert(ClassifyOriginalPixelStage(1,0,3,0x1000,6,0)==PixelKind::Unknown);
  static_assert(ClassifyOriginalPixelStage(1,0,3,0,6,8)==PixelKind::Unknown);
  static_assert(ClassifyOriginalPixelStage(1,0,3,0,6,16)==PixelKind::Unknown);
  static_assert(ClassifyOriginalPixelStage(1,0,0,0,6,0)==PixelKind::Unknown);
  static_assert(ClassifyOriginalPixelStage(0,0,3,0,6,0)==PixelKind::Unknown);
  assert(CaptureUsaPixelStageKind(device,*shader_objects,ReadFake,&guest)==PixelKind::BoundProgram);
  assert(CaptureUsaAllShaderRegisters(device,ReadFake,&guest,complete));
  assert(complete.complete_float_banks);
  const uint32_t fetch0=device+1152,fetch15=fetch0+15*24;
  for(uint32_t i=0;i<16*6;++i)W(guest,fetch0+i*4,0);
  W(guest,fetch0,2);W(guest,fetch0+4,0xabcd006);
  W(guest,fetch15,2);W(guest,fetch15+20,0x451000); // Mip-only binding.
  W(guest,fetch0+24,2);W(guest,fetch0+28,0xe0000006); // Empty physical page after mask.
  CaptureUsaPixelFetches(device,ReadFake,&guest,complete);
  assert(complete.valid_pixel_fetch==0x8001);
  assert(complete.pixel_fetch[0][1]==0xabcd006 && complete.pixel_fetch[15][5]==0x451000);
  CaptureUsaPixelFetches(UINT32_MAX,ReadFake,&guest,complete);
  assert(!complete.valid_pixel_fetch);
  auto last_vs=ReadOriginalShaderFloat4(
      complete,OriginalShaderStage::Vertex,255);
  auto first_ps=ReadOriginalShaderFloat4(
      complete,OriginalShaderStage::Pixel,0);
  auto middle_ps=ReadOriginalShaderFloat4(
      complete,OriginalShaderStage::Pixel,127);
  auto last_ps=ReadOriginalShaderFloat4(
      complete,OriginalShaderStage::Pixel,255);
  assert(last_vs && (*last_vs)[0]==42.f);
  assert(first_ps && (*first_ps)[0]==0.125f);
  assert(middle_ps && (*middle_ps)[0]==2.5f);
  assert(last_ps && (*last_ps)[0]==99.f);
  assert(!ReadOriginalShaderFloat4(
      complete,OriginalShaderStage::Pixel,256));
  auto bad_reg=complete;
  bad_reg.finite_pixel[1]=0;
  assert(!ReadOriginalShaderFloat4(
      bad_reg,OriginalShaderStage::Pixel,127));
  W(guest,device+6016+7*16,
    std::bit_cast<uint32_t>(std::numeric_limits<float>::quiet_NaN()));
  assert(CaptureUsaAllShaderRegisters(device,ReadFake,&guest,complete));
  assert(!ReadOriginalShaderFloat4(complete,OriginalShaderStage::Pixel,7));
  assert(ReadOriginalShaderFloat4(complete,OriginalShaderStage::Vertex,255));
  assert(!CaptureUsaAllShaderRegisters(UINT32_MAX,ReadFake,&guest,complete));
  assert(!CaptureUsaAllShaderRegisters(0,ReadFake,&guest,complete));

  FrameCapture capture;
  RawDraw a{Kind::DrawIndexedVertices,0x8288E318u,0x8263BF50u,{3,4,5,6,7,8,9,10}};
  RawDraw b{Kind::DrawVertices,0x8288DF30u,0x8263BF54u,
            {4,5,6,7,8,9,10,11}};
  a.source_r11=32u; // raw r11 provenance, preserved outside r3..r10
  a.observed_vs_matrices=*matrix;
  a.observed_shader_constants=std::make_shared<OriginalShaderRegisters>(complete);
  {
    FrameCapture batch;
    assert(!batch.NativePrefixReady(0,true));
    batch.Record(a);
    assert(!batch.NativePrefixReady(0,false) && batch.NativePrefixReady(0,true));
    batch.RecordCommand({CommandKind::Resolve,0x828897F8u,0x8263A014u,{3,0,0,0x1000u}});
    assert(batch.NativePrefixReady(0,false) && batch.NativePrefixReady(1,false));
    assert(!batch.NativePrefixReady(2,true) && !batch.NativePrefixReady(UINT32_MAX,true));
    batch.Record(b);
    assert(!batch.NativePrefixReady(2,false));
    for(unsigned i=1;i<64;++i)batch.Record(b);
    assert(batch.NativePrefixReady(2,false) && !batch.NativePrefixReady(3,false));
    batch.RecordCommand({CommandKind::Present,0x82880778u,0x8263A018u,{3,0x1000u}});
    assert(batch.NativePrefixReady(66,false));
  }
  {
    FrameCapture batch;
    batch.RecordCommand({CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,{3,0,2}});
    assert(!batch.NativePrefixReady(0,false));
    batch.RecordCommand({CommandKind::ClearF,0x82888C40u,0x8263A014u,{3,1}});
    assert(batch.NativePrefixReady(0,false));
    assert(!batch.NativePrefixReady(1,false));
  }
  capture.Record(a);
  auto initial_prefix=capture.SnapshotNativePrefix({0,0});
  assert(initial_prefix && initial_prefix->calls.size()==1 &&
         initial_prefix->commands.size()==1);
  assert(initial_prefix->calls[0].source_r11==32u &&
         initial_prefix->commands[0].source_r11==32u);
  const hulk::eor::gpu::NativePrefixRange initial_range{1,0,0,1,1};
  auto altered_r11=*initial_prefix;
  altered_r11.commands[0].source_r11=28u;
  assert(!ValidateCapturedNativePrefix(initial_range,altered_r11));
  assert(ValidateCapturedNativePrefix(initial_range,*initial_prefix));
  capture.Record(b);
  auto next_prefix=capture.SnapshotNativePrefix({1,1});
  assert(next_prefix && next_prefix->calls.size()==1 &&
         next_prefix->commands.size()==1 && next_prefix->commands[0].draw_ordinal==1);
  const hulk::eor::gpu::NativePrefixRange next_range{1,1,1,1,1};
  assert(ValidateCapturedNativePrefix(next_range,*next_prefix));
  auto corrupt_prefix=*next_prefix;
  corrupt_prefix.commands[0].draw_ordinal=0;
  assert(!ValidateCapturedNativePrefix(next_range,corrupt_prefix));
  corrupt_prefix=*next_prefix;
  corrupt_prefix.calls[0].gpr[0]^=1u;
  assert(!ValidateCapturedNativePrefix(next_range,corrupt_prefix));
  assert(!capture.SnapshotNativePrefix({1,0}));
  assert(!capture.SnapshotNativePrefix({2,2}));
  assert(initial_prefix->calls.size()==1 && initial_prefix->commands[0].draw_ordinal==0);
  CapturedNativePrefixQueue queue;
  assert(queue.Begin(1));
  assert(queue.Push(initial_range,std::move(*initial_prefix))==hulk::eor::gpu::NativePrefixAdmission::Accepted);
  assert(queue.Push(next_range,std::move(*next_prefix))==hulk::eor::gpu::NativePrefixAdmission::Accepted);
  assert(queue.Close(1,2,2));
  hulk::eor::gpu::LivePrefixSource<Frame,CapturedNativePrefix> live_prefix;
  auto delivered_prefix=queue.Take();
  assert(delivered_prefix && delivered_prefix->range==initial_range &&
         delivered_prefix->payload.calls[0].function==a.function);
  assert(live_prefix.Append(delivered_prefix->range,std::move(delivered_prefix->payload)));
  delivered_prefix=queue.Take();
  assert(delivered_prefix && delivered_prefix->range==next_range &&
         delivered_prefix->payload.calls[0].function==b.function && queue.Empty());
  assert(live_prefix.Append(delivered_prefix->range,std::move(delivered_prefix->payload)));
  Frame first=capture.Finish();
  assert(live_prefix.Extends(first));
  auto other_epoch=first;other_epoch.native_prefix_epoch=std::make_shared<const uint8_t>(uint8_t{0});
  assert(!live_prefix.Extends(other_epoch));
  capture.Record(a);
  auto reset_prefix=capture.SnapshotNativePrefix({0,0});
  assert(reset_prefix && reset_prefix->native_prefix_epoch!=first.native_prefix_epoch);
  capture.Reset();
  assert(first.sequence==1 && first.dropped==0);
  assert(first.calls.size()==2 && first.calls[0].function==0x8288E318u);
  assert(first.calls[1].gpr[7]==11);
  assert(first.calls[0].lr==0x8263BF50u);
  // A Draw-only list cannot become a native sole-presenter frame:
  // original RT/depth, clear and Resolve ownership MUST be ordered too.
  assert(first.commands.size()==2 &&
         first.commands[0].kind==CommandKind::DrawIndexedVertices &&
         first.commands[0].draw_ordinal==0 &&
         first.commands[1].draw_ordinal==1);
  assert(!ValidateOriginalCommandTimeline(first));
  FrameCapture chronology;
  chronology.RecordCommand(RawCommand{
      CommandKind::SetRenderTarget,0x8287F2C0u,0x8263A000u,
      {3,0,0x82001234u,0,0,0,0,0}});
  chronology.RecordCommand(RawCommand{
      CommandKind::SetDepthStencilSurface,0x8287F628u,0x8263A004u,
      {3,0x82004321u,0,0,0,0,0,0}});
  RawCommand checked_clear{CommandKind::ClearF,0x82888C40u,0x8263A008u,
      clear_args};
  checked_clear.captured_clear=*original_clear;
  chronology.RecordCommand(checked_clear);
  chronology.Record(a);
  chronology.RecordCommand(RawCommand{
      CommandKind::BeginTiling,0x8288A900u,0x8263A00Cu,
      {3,1,0,0,0,0,0,0}});
  chronology.Record(b);
  chronology.RecordCommand(RawCommand{
      CommandKind::EndTiling,0x8288AD98u,0x8263A010u,
      {3,1,0,0,0,0,0,0}});
  chronology.RecordCommand(RawCommand{
      CommandKind::Resolve,0x828897F8u,0x8263A014u,
      {3,1,0,0x82002000u,0,0,0,0}});
  chronology.RecordCommand(RawCommand{
      CommandKind::Present,0x82880778u,0x8263A018u,
      {3,0x82003000u,0,0,0,0,0,0}});
  const Frame full_timeline=chronology.Finish();
  assert(full_timeline.sequence==1 && full_timeline.calls.size()==2 &&
         full_timeline.commands.size()==9 &&
         ValidateOriginalCommandTimeline(full_timeline));
  // The original EoR shader-virtual-method call scope is a REAL
  // guest parent only after source vtable/this/entry identity validation.
  // It enriches the original XDK timeline without inventing the
  // independent material/effect/mesh resource witness.
  auto engine_source=full_timeline;
  OriginalEorShaderMethodAtDraw source{};
  source.original_shader_method_guest=0x8265B420u; // original Decal
  source.original_shader_vtable_guest=0x82066504u;
  source.original_shader_instance_guest=0xA38A2918u;
  source.source_r4_through_r7={1u,2u,3u,4u};
  source.nesting_depth=1;
  source.original_shader_method_vtable_verified=true;
  engine_source.calls[0].original_engine_shader_method=source;
  assert(ValidateOriginalCommandTimeline(engine_source));
  auto false_engine=engine_source;
  false_engine.calls[0].original_engine_shader_method->
      original_shader_vtable_guest=0x8206ED6Cu; // wrong class
  assert(!ValidateOriginalCommandTimeline(false_engine));
  false_engine=engine_source;
  false_engine.calls[0].original_engine_shader_method->
      original_shader_method_vtable_verified=false;
  assert(!ValidateOriginalCommandTimeline(false_engine));
  false_engine=engine_source;
  false_engine.calls[0].original_engine_shader_method->
      original_shader_method_guest=0x82000010u;
  false_engine.calls[0].original_engine_shader_method->
      original_shader_vtable_guest=0u;
  assert(!ValidateOriginalCommandTimeline(false_engine));
  auto shared_engine=engine_source;
  shared_engine.calls[0].original_engine_shader_method->
      original_shader_method_guest=0x826432F0u;
  shared_engine.calls[0].original_engine_shader_method->
      original_shader_vtable_guest=0x82066294u;
  assert(ValidateOriginalCommandTimeline(shared_engine));
  shared_engine.calls[0].original_engine_shader_method->
      original_shader_vtable_guest=0x8206ED6Cu;
  assert(!ValidateOriginalCommandTimeline(shared_engine));
  false_engine=engine_source;
  false_engine.calls[0].original_engine_shader_method->
      original_shader_instance_guest=0;
  assert(!ValidateOriginalCommandTimeline(false_engine));
  false_engine=engine_source;
  false_engine.calls[0].original_engine_shader_method->nesting_depth=0;
  assert(!ValidateOriginalCommandTimeline(false_engine));
  // A self-consistent copied timeline may still encode the WRONG PPC
  // function or invalid Draw ABI. Never authorize independent replay from
  // ordinal/argument equality alone.
  auto bad_draw_abi=full_timeline;
  bad_draw_abi.calls[0].function=0x8288E31Cu;
  bad_draw_abi.commands[3].function=0x8288E31Cu;
  assert(!ValidateOriginalCommandTimeline(bad_draw_abi));
  bad_draw_abi=full_timeline;
  bad_draw_abi.calls[1].lr=0;
  bad_draw_abi.commands[5].lr=0;
  assert(!ValidateOriginalCommandTimeline(bad_draw_abi));
  bad_draw_abi=full_timeline;
  bad_draw_abi.calls[0].gpr[4]=0; // missing indexed vertex count
  bad_draw_abi.commands[3].gpr[4]=0;
  assert(!ValidateOriginalCommandTimeline(bad_draw_abi));
  bad_draw_abi=full_timeline;
  bad_draw_abi.calls[1].gpr[2]=UINT32_MAX;
  bad_draw_abi.commands[5].gpr[2]=UINT32_MAX;
  assert(!ValidateOriginalCommandTimeline(bad_draw_abi));
  bad_draw_abi=full_timeline;
  bad_draw_abi.calls[1].kind=Kind::DrawVerticesUP;
  bad_draw_abi.commands[5].kind=CommandKind::DrawVerticesUP;
  assert(!ValidateOriginalCommandTimeline(bad_draw_abi));
  // Indexed-UP has a separate capture ID but is still observe-only until
  // its USA source ABI, index byte order and vertex range are independently proven.
  bad_draw_abi=full_timeline;
  bad_draw_abi.calls[0].kind=Kind::DrawIndexedVerticesUP;
  bad_draw_abi.commands[3].kind=CommandKind::DrawIndexedVerticesUP;
  assert(!ValidateOriginalCommandTimeline(bad_draw_abi));
  auto no_color_snapshot=full_timeline;
  no_color_snapshot.commands[2].captured_clear.reset();
  assert(!ValidateOriginalCommandTimeline(no_color_snapshot));
  auto invalid_timeline=full_timeline;
  std::swap(invalid_timeline.commands[3],invalid_timeline.commands[5]);
  assert(!ValidateOriginalCommandTimeline(invalid_timeline));
  invalid_timeline=full_timeline;
  invalid_timeline.commands[3].draw_ordinal=7;
  assert(!ValidateOriginalCommandTimeline(invalid_timeline));
  invalid_timeline=full_timeline;
  invalid_timeline.commands.erase(invalid_timeline.commands.begin()+3);
  assert(!ValidateOriginalCommandTimeline(invalid_timeline));
  invalid_timeline=full_timeline;
  invalid_timeline.dropped_commands=1;
  assert(!ValidateOriginalCommandTimeline(invalid_timeline));
  invalid_timeline=full_timeline;
  invalid_timeline.commands[8].kind=CommandKind::ClearF;
  assert(!ValidateOriginalCommandTimeline(invalid_timeline));
  bool rejected_unknown_command=false;
  try {
    chronology.RecordCommand(RawCommand{CommandKind::ClearF,0x82888D68u});
  } catch(const std::invalid_argument&) {rejected_unknown_command=true;}
  assert(rejected_unknown_command); // original outer Clear nests ClearF
  assert(first.calls[0].observed_vs_matrices &&
         ReadOriginalMatrix(*first.calls[0].observed_vs_matrices,11,4)
             ->values[0]==1.5f);
  assert(first.calls[0].observed_shader_constants &&
         ReadOriginalShaderFloat4(
             *first.calls[0].observed_shader_constants,
             OriginalShaderStage::Pixel,255)->at(0)==99.0f);
  // Exact original XDK PPC signature: r3=device, r4=primitive,
  // r5=signed base vertex, r6=start index, r7=index count.
  RawDraw live{Kind::DrawIndexedVertices,0x8288E318u,0x8263BF50u,
               {0x40002880u,4u,0xFFFFFFFEu,12u,6u,0u,0u,0u}};
  const auto typed=DecodeOriginalIndexedXdkCall(live);
  assert(typed && typed->guest_device==0x40002880u &&
         typed->primitive==4u && typed->base_vertex==-2 &&
         typed->first_index==12 && typed->index_count==6);
  live.kind=Kind::DrawVertices;
  assert(!DecodeOriginalIndexedXdkCall(live));
  live.kind=Kind::DrawIndexedVertices;
  live.function=0x8288DF30u;
  assert(!DecodeOriginalIndexedXdkCall(live));
  live.function=0x8288E318u;
  live.gpr[3]=UINT32_MAX;
  assert(!DecodeOriginalIndexedXdkCall(live));
  live.gpr[3]=12u;
  live.gpr[4]=0;
  assert(!DecodeOriginalIndexedXdkCall(live));
  RawDraw vertex{Kind::DrawVertices,0x8288DF30u,0x8263BF50u,
                 {0x40002880u,4u,21u,6u,0u,0u,0u,0u}};
  const auto nonindexed=DecodeOriginalVerticesXdkCall(vertex);
  assert(nonindexed && nonindexed->guest_device==0x40002880u &&
         nonindexed->primitive==4u && nonindexed->start_vertex==21u &&
         nonindexed->vertex_count==6u);
  vertex.kind=Kind::DrawIndexedVertices;
  assert(!DecodeOriginalVerticesXdkCall(vertex));
  vertex.kind=Kind::DrawVertices;
  vertex.gpr[2]=UINT32_MAX;
  assert(!DecodeOriginalVerticesXdkCall(vertex));
  CompletedFrameMailbox mailbox;
  mailbox.Publish(first);
  mailbox.Publish(Frame{42,0,{a}});
  assert(mailbox.TotalOverwritten()==1);
  auto delivered=mailbox.Take();
  assert(delivered && delivered->frame.sequence==42 &&
         delivered->overwritten_since_take==1 &&
         delivered->frame.calls.size()==1);
  assert(!mailbox.Take());
  mailbox.Publish(Frame{43,0,{a,b}});
  delivered=mailbox.Take();
  assert(delivered && delivered->frame.sequence==43 &&
         delivered->overwritten_since_take==0);
  mailbox.Reset();
  assert(mailbox.TotalOverwritten()==0 && !mailbox.Take());
  bool missing_sequence=false;
  try {mailbox.Publish(Frame{});}
  catch(const std::invalid_argument&){missing_sequence=true;}
  assert(missing_sequence);
  mailbox.Publish(Frame{55,0,{a}});
  mailbox.Publish(Frame{56,0,{a,b}});
  mailbox.Publish(Frame{57,0,{a}});
  assert(mailbox.TotalOverwritten()==2);
  auto newest=mailbox.Take();
  assert(newest && newest->frame.sequence==57 &&
         newest->overwritten_since_take==2 &&
         newest->frame.calls.size()==1);
  assert(!mailbox.Take());
  // Preflight preserves the pending original frame until a matching
  // sequence is atomically claimed. A concurrent newer Present wins.
  mailbox.Reset();
  mailbox.Publish(Frame{61,0,{a}});
  {
    const auto preview=mailbox.Peek();
    assert(preview && preview->sequence==61);
    assert(mailbox.MissedSinceTake()==0);
    assert(!mailbox.TakeIfSequence(61)); // preview still owned
    assert(!mailbox.TakeIfSequence(60)); // wrong original sequence
  }
  auto admitted=mailbox.TakeIfSequence(61);
  assert(admitted && admitted->frame.sequence==61 && !mailbox.Take());
  mailbox.Publish(Frame{70,0,{a}});
  auto stale=mailbox.Peek();
  mailbox.Publish(Frame{71,0,{a,b}});
  assert(stale && stale->sequence==70 && mailbox.MissedSinceTake()==1);
  stale.reset();
  assert(!mailbox.TakeIfSequence(70));
  auto latest=mailbox.TakeIfSequence(71);
  assert(latest && latest->frame.sequence==71 &&
         latest->overwritten_since_take==1 &&
         latest->frame.calls.size()==2);
  mailbox.Reset();
  // Native mixed-frame staging owns a complete immutable epoch before
  // expensive PSO/material work, while newer Presents may continue.
  mailbox.Publish(Frame{75,0,{a,b}});
  const auto inspected=mailbox.Peek();
  assert(!mailbox.ClaimCleanIfSequence(74));
  const auto claimed=mailbox.ClaimCleanIfSequence(75);
  assert(claimed && claimed==inspected && !mailbox.Peek());
  mailbox.Publish(Frame{76,0,{a}});
  assert(claimed->sequence==75 && claimed->calls.size()==2);
  assert(mailbox.Peek()->sequence==76 && mailbox.MissedSinceTake()==0);
  mailbox.Publish(Frame{77,0,{b}});
  assert(!mailbox.ClaimCleanIfSequence(77));
  assert(!mailbox.ClaimLatestIndependentIfSequence(76));
  const auto independent=mailbox.ClaimLatestIndependentIfSequence(77);
  assert(independent && independent->sequence==77 && !mailbox.Peek());
  assert(mailbox.MissedSinceTake()==0 && mailbox.TotalOverwritten()==1);
  Frame incomplete_epoch{78,1,{a}};
  mailbox.Publish(std::move(incomplete_epoch));
  assert(!mailbox.ClaimLatestIndependentIfSequence(78));
  assert(mailbox.DiscardIfSequence(78));
  mailbox.Publish(Frame{79,0,{b}});
  assert(!mailbox.ClaimRejectedIfSequence(79)); // valid frame is never discarded
  assert(mailbox.ClaimLatestIndependentIfSequence(79));
  mailbox.Reset();
  // A rejected completed epoch must not block admission of the next
  // live prefix while the title waits before Present.
  mailbox.Publish(Frame{100,0,{a}});
  Frame rejected_draw{101,1,{a,b}};
  mailbox.Publish(std::move(rejected_draw));
  const auto rejected_preview=mailbox.Peek();
  assert(mailbox.MissedSinceTake()==1 && !mailbox.ClaimRejectedIfSequence(100));
  const auto rejected_owner=mailbox.ClaimRejectedIfSequence(101);
  assert(rejected_owner==rejected_preview && rejected_owner->dropped==1);
  assert(!mailbox.Peek() && mailbox.MissedSinceTake()==0 && mailbox.TotalOverwritten()==1);
  Frame rejected_command{102,0,{a}};
  rejected_command.dropped_commands=1;
  mailbox.Publish(std::move(rejected_command));
  assert(!mailbox.ClaimLatestIndependentIfSequence(102));
  assert(mailbox.ClaimRejectedIfSequence(102) && !mailbox.Peek());
  mailbox.Publish(Frame{103,0,{b}});
  assert(!mailbox.ClaimRejectedIfSequence(102) && mailbox.Peek()->sequence==103);
  assert(mailbox.ClaimLatestIndependentIfSequence(103));
  assert(rejected_preview->calls.size()==2);
  mailbox.Reset();
  // Worker/render-thread loss recovery: discard the overwritten epoch
  // without accidentally authorizing its newest frame, then accept the
  // next independent original Present with a clean loss counter.
  mailbox.Publish(Frame{80,0,{a}});
  mailbox.Publish(Frame{81,0,{a,b}});
  assert(mailbox.MissedSinceTake()==1);
  auto discarded_epoch=mailbox.TakeIfSequence(81);
  assert(discarded_epoch && discarded_epoch->overwritten_since_take==1 &&
         !mailbox.Peek() && mailbox.MissedSinceTake()==0);
  mailbox.Publish(Frame{82,0,{a}});
  auto recovered_epoch=mailbox.TakeIfSequence(82);
  assert(recovered_epoch && recovered_epoch->frame.sequence==82 &&
         recovered_epoch->overwritten_since_take==0);
  // An old read-only preview can still be inspected after its discarded
  // Present, without permanently poisoning the next native Vulkan frame.
  mailbox.Reset();
  mailbox.Publish(Frame{90,0,{a}});
  mailbox.Publish(Frame{91,0,{a,b}});
  const auto held_preview=mailbox.Peek();
  assert(held_preview && held_preview->sequence==91);
  assert(mailbox.MissedSinceTake()==1);
  assert(!mailbox.DiscardIfSequence(90)); // stale epoch must not erase 91
  assert(mailbox.DiscardIfSequence(91));  // immutable preview still owned
  assert(held_preview->sequence==91 && !mailbox.Peek());
  assert(mailbox.MissedSinceTake()==0);
  mailbox.Publish(Frame{92,0,{a}});
  const auto next_epoch=mailbox.TakeIfSequence(92);
  assert(next_epoch && next_epoch->frame.sequence==92 &&
         next_epoch->overwritten_since_take==0);
  mailbox.Reset();
  assert(capture.Finish().sequence==2);
  assert(capture.Finish().calls.empty());
  for(size_t i=0;i<FrameCapture::kMaxDraws+3;++i)capture.Record(a);
  Frame full=capture.Finish();
  assert(full.calls.size()==FrameCapture::kMaxDraws && full.dropped==3);
  capture.Record(b);
  capture.Reset();
  assert(capture.Finish().calls.empty());
  bool caught=false;
  try { capture.Record(RawDraw{}); }
  catch(const std::invalid_argument&) { caught=true; }
  assert(caught);
  // Real EoR ABI discovery needs *repeatable callsite observations*, not
  // an assumption that PPC r3..r10 encode host Vulkan buffer handles.
  XdkCallsiteEvidence evidence;
  Frame a1{1,0,{a,a,b}};
  evidence.Observe(a1);
  auto hot=evidence.HotCallsites();
  assert(hot.size()==2 && hot[0].xdk_function==a.function);
  assert(hot[0].caller_lr==a.lr && hot[0].recorded_draws==2);
  assert(hot[0].frames_seen==1 && !hot[0].varying_gpr_mask);
  RawDraw moving=a;
  moving.gpr[0]=20;
  moving.gpr[4]=0;
  evidence.Observe(Frame{2,3,{moving,a}});
  hot=evidence.HotCallsites(1);
  assert(hot.size()==1 && hot[0].recorded_draws==4);
  assert(hot[0].frames_seen==2 && hot[0].first_frame==1 &&
         hot[0].last_frame==2 && hot[0].varying_gpr_mask==(1u<<0 | 1u<<4));
  assert(evidence.DroppedDraws()==3 && evidence.UntrackedCalls()==0);
  bool outOfOrder=false;
  try { evidence.Observe(Frame{2,0,{a}}); }
  catch(const std::invalid_argument&) { outOfOrder=true; }
  assert(outOfOrder);
  bool tooMany=false;
  try { (void)evidence.HotCallsites(XdkCallsiteEvidence::kMaxCallsites+1); }
  catch(const std::invalid_argument&) { tooMany=true; }
  assert(tooMany);
  evidence.Reset();
  assert(evidence.HotCallsites().empty() && evidence.DroppedDraws()==0);
}
