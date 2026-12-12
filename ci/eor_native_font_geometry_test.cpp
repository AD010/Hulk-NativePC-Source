// Source-only native font geometry regression. No copyrighted UI resources.
// Synthetic vertices exercise real XDK DrawVertices/strip/index semantics,
// authenticated EFontShader and atlas, and native float4/index32 uploads.
#include "../native_port/src/eor_native_font_geometry.h"
#include "../native_port/src/eor_spirv_line_interpolation.h"
#include <cassert>
#include <string_view>
#include <cstring>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>
using namespace hulk::eor;

namespace {
void Word(std::vector<std::byte>& bytes,uint32_t value) {
  for(int shift:{24,16,8,0})
    bytes.push_back(std::byte((value>>shift)&255u));
}
void Vertex(std::vector<std::byte>& bytes,float x,float y,float u,float v) {
  Word(bytes,std::bit_cast<uint32_t>(x));
  Word(bytes,std::bit_cast<uint32_t>(y));
  Word(bytes,std::bit_cast<uint32_t>(0.f));
  Word(bytes,std::bit_cast<uint32_t>(u));
  Word(bytes,std::bit_cast<uint32_t>(v));
  for(unsigned n=0;n<4;++n)bytes.push_back(std::byte(n==0?255:64));
}
template<class F> void Rejected(F f) {
  bool rejected=false;
  try {f();}catch(const std::exception&){rejected=true;}
  assert(rejected);
}
struct FakeUpload final:model::NativeMeshUploadBackend {
  uint64_t next=1;
  std::vector<uint64_t> freed;
  uint64_t UploadPositions(std::span<const model::NativePosition>)override{return ++next;}
  uint64_t UploadOriginalVertexStream(std::span<const std::byte>)override{return ++next;}
  uint64_t UploadDecodedAttributes(std::span<const model::HostAttribute> v)override {
    assert(!v.empty());return ++next;
  }
  uint64_t UploadIndices(std::span<const uint32_t> ids)override {
    assert(ids.size()%3==0);return ++next;
  }
  void ReleaseBuffer(uint64_t value) noexcept override {freed.push_back(value);}
};
}
int main() {
  xdk::RawDraw call{};
  call.kind=xdk::Kind::DrawVertices;
  call.function=0x8288DF30u;
  // The original shader-class entry is NOT an XDK DrawVertices call
  // site. Use the independently proved USA 6534 source BL return address.
  call.lr=0x82676430u;
  call.gpr[0]=0x83001000u; // guest device
  call.gpr[1]=6u; // original Xenos triangle strip
  call.gpr[2]=0u; // first vertex
  call.gpr[3]=4u; // vertex count
  xdk::OriginalEorShaderMethodAtDraw parent{};
  parent.original_shader_method_guest=0x8266A0C0u;
  parent.original_shader_vtable_guest=0x8206ED6Cu;
  parent.original_shader_instance_guest=0x82090000u;
  parent.original_shader_method_vtable_verified=true;
  parent.original_pass_vs_ps_xdk_binding_verified=true;
  parent.original_pass_sampler_slots_verified=true;
  parent.original_pass_live_texture_objects_present=true;
  parent.original_pass_sampler_slot_mask=1u;
  parent.original_pass_vs_xdk_guest_object=0x83000100u;
  parent.original_pass_ps_xdk_guest_object=0x83000200u;
  parent.nesting_depth=1u;
  call.original_engine_shader_method=parent;
  xdk::OriginalVsMatrices device{};
  device.original_guest_device=call.gpr[0];
  device.original_vertex_declaration_guest_object=0x83000300u;
  device.original_vs_guest_object=parent.original_pass_vs_xdk_guest_object;
  device.original_ps_guest_object=parent.original_pass_ps_xdk_guest_object;
  device.original_vertex_buffer_guest_objects[0]=0x83000400u;
  device.original_texture_guest_objects[0]=0x83000500u;
  device.original_index_buffer_guest_object=0x83000600u;
  call.observed_vs_matrices=device;
  call.original_pixel_texture_keys[0]=0xDAD1DD22u;
  call.observed_live_eor_effect_pass=aot::OriginalEffectPass{0xDAD10001u,0u};
  auto vb=std::make_shared<xdk::OriginalGuestBufferBytes>();
  vb->guest_object=device.original_vertex_buffer_guest_objects[0];
  vb->guest_address=0x40001000u;
  Vertex(vb->bytes,0.f,0.f,0.f,0.f);
  Vertex(vb->bytes,2.f,0.f,1.f,0.f);
  Vertex(vb->bytes,0.f,1.f,0.f,1.f);
  Vertex(vb->bytes,2.f,1.f,1.f,1.f);
  vb->guest_size=static_cast<uint32_t>(vb->bytes.size());
  call.source_vb0=vb;
  ui::VerifiedFontVertexLayout layout{};
  layout.original_vertex_declaration_guest=device.original_vertex_declaration_guest_object;
  layout.original_stride=24;
  layout.position={0,3,model::AttributeEncoding::BigFloat32};
  layout.texcoord={12,2,model::AttributeEncoding::BigFloat32};
  layout.color=model::VerifiedAttributeLayout{20,4,model::AttributeEncoding::UNorm8};
  layout.original_pixel_texture_slot=0;
  layout.original_font_atlas_hash=call.original_pixel_texture_keys[0];
  layout.original_vertex_declaration_layout_verified=true;
  layout.original_font_sampler_owner_verified=true;
  const auto f=ui::DecodeOriginalLiveFontDraw(call,layout,21,4);
  auto shifted=call;
  auto prefixed=std::make_shared<xdk::OriginalGuestBufferBytes>(*call.source_vb0);
  prefixed->bytes.insert(prefixed->bytes.begin(),12,std::byte{0xff});
  prefixed->guest_size+=12;
  shifted.source_vb0=prefixed;
  shifted.captured_vertex_bindings=true;
  shifted.vertex_bindings[0]=xdk::UsaVertexStreamBinding{
      prefixed->guest_object,prefixed->guest_address,prefixed->guest_size,12,
      prefixed->guest_size-12,layout.original_stride};
  auto offset_glyph=ui::DecodeOriginalLiveFontDraw(shifted,layout,21,4);
  assert(offset_glyph.positions==f.positions && offset_glyph.texcoords==f.texcoords &&
         offset_glyph.triangle_indices==f.triangle_indices);
  shifted.vertex_bindings[0]->length+=4;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(shifted,layout,21,4);});
  assert(f.original_frame_sequence==21 && f.original_draw_ordinal==4 &&
         f.original_shader_instance_guest==parent.original_shader_instance_guest);
  assert(f.positions.size()==4 && f.texcoords.size()==4 && f.colors.size()==4);
  assert(f.triangle_indices==std::vector<uint32_t>({0,1,2,2,1,3}));
  assert(f.positions[2][0]==0.f && f.positions[2][1]==1.f);
  assert(f.texcoords[2][0]==0.f && f.texcoords[2][1]==1.f);
  assert(f.colors[0][0]==1.f);
  // A buffered indexed source Draw is eligible for direct texture
  // byte capture only when its original engine wrapper and live XDK
  // device/VB/IB/declaration are all the same objects from this Draw.
  {
    xdk::RawDraw indexed_owner{};
    indexed_owner.kind=xdk::Kind::DrawIndexedVertices;
    indexed_owner.function=0x8288E318u;
    indexed_owner.lr=0x826676A8u;
    indexed_owner.gpr[0]=0x83001000u;
    indexed_owner.gpr[1]=4u;
    indexed_owner.gpr[2]=0u;
    indexed_owner.gpr[3]=0u;
    indexed_owner.gpr[4]=3u;
    xdk::OriginalVsMatrices live{};
    live.original_guest_device=indexed_owner.gpr[0];
    live.original_vertex_declaration_guest_object=0x83000300u;
    live.original_vertex_buffer_guest_objects[0]=0x83000400u;
    live.original_index_buffer_guest_object=0x83000600u;
    indexed_owner.observed_vs_matrices=live;
    indexed_owner.observed_shader_constants=
        std::make_shared<xdk::OriginalShaderRegisters>();
    xdk::OriginalGeometryWrapperOwner wrapper{};
    wrapper.geometry=0x83000700u;
    wrapper.engine=0x83000800u;
    wrapper.device=indexed_owner.gpr[0];
    wrapper.vertex=live.original_vertex_buffer_guest_objects[0];
    wrapper.index=live.original_index_buffer_guest_object;
    wrapper.declaration=live.original_vertex_declaration_guest_object;
    wrapper.element_count=3u;
    wrapper.vertex_stride=24u;
    indexed_owner.original_geometry_wrapper=wrapper;
    assert(xdk::HasVerifiedOriginalEngineIndexedGeometry(indexed_owner));

    auto reject=[&](auto mutate) {
      auto bad=indexed_owner;
      mutate(bad);
      assert(!xdk::HasVerifiedOriginalEngineIndexedGeometry(bad));
    };
    reject([](auto& bad){bad.lr^=4u;});
    reject([](auto& bad){bad.function^=4u;});
    reject([](auto& bad){bad.kind=xdk::Kind::DrawVertices;});
    reject([](auto& bad){bad.gpr[0]^=4u;});
    reject([](auto& bad){bad.gpr[1]=6u;});
    reject([](auto& bad){bad.gpr[2]=1u;});
    reject([](auto& bad){bad.gpr[3]=1u;});
    reject([](auto& bad){bad.gpr[4]=6u;});
    reject([](auto& bad){bad.original_geometry_wrapper->geometry=0u;});
    reject([](auto& bad){bad.original_geometry_wrapper->engine=0u;});
    reject([](auto& bad){bad.original_geometry_wrapper->screen_quad=true;});
    reject([](auto& bad){bad.original_geometry_wrapper->point_list=true;});
    reject([](auto& bad){bad.original_geometry_wrapper->index=0u;});
    reject([](auto& bad){bad.original_geometry_wrapper->element_count=4u;});
    reject([](auto& bad){bad.original_geometry_wrapper->vertex_stride=23u;});
    reject([](auto& bad){bad.observed_vs_matrices->original_vertex_buffer_guest_objects[0]^=4u;});
    reject([](auto& bad){bad.observed_vs_matrices->original_index_buffer_guest_object^=4u;});
    reject([](auto& bad){bad.observed_vs_matrices->original_vertex_declaration_guest_object^=4u;});
    reject([](auto& bad){bad.observed_vs_matrices.reset();});
    reject([](auto& bad){bad.original_geometry_wrapper.reset();});
    reject([](auto& bad){bad.observed_shader_constants.reset();});
  }
  FakeUpload gpu;
  {
    auto uploaded=ui::UploadOriginalLiveFontDraw(f,gpu);
    assert(uploaded.vertex_count==4 && uploaded.index_count==6 &&
           uploaded.position_handle && uploaded.texcoord_handle &&
           uploaded.color_handle && uploaded.index_handle);
  }
  assert(gpu.freed.size()==4);
  // Verify exact original indexed EFont triangle list, without UP or an
  // invented archive model owner. Guest BE index encoding is source-proven.
  auto indexed=call;
  indexed.kind=xdk::Kind::DrawIndexedVertices;
  indexed.function=0x8288E318u;
  indexed.lr=0x82668184u; // confirmed original DrawIndexedVertices BL site
  indexed.gpr[1]=4u;
  indexed.gpr[2]=0u;
  indexed.gpr[3]=0u;
  indexed.gpr[4]=6u;
  auto ib=std::make_shared<xdk::OriginalGuestBufferBytes>();
  ib->guest_object=device.original_index_buffer_guest_object;
  ib->guest_address=0x40002000u;
  for(uint8_t n:{0u,1u,2u,0u,2u,3u}) {
    ib->bytes.push_back(std::byte{0});
    ib->bytes.push_back(std::byte(n));
  }
  ib->guest_size=static_cast<uint32_t>(ib->bytes.size());
  indexed.source_ib=ib;
  auto indexed_layout=layout;
  indexed_layout.original_index_encoding_verified=true;
  indexed_layout.original_index_element_bytes=2;
  auto g=ui::DecodeOriginalLiveFontDraw(indexed,indexed_layout,22,0);
  assert(g.triangle_indices==std::vector<uint32_t>({0,1,2,0,2,3}));
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(indexed,layout,22,0);});
  indexed_layout.original_index_big_endian=false;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(indexed,indexed_layout,22,0);});
  auto captured=indexed;
  captured.captured_vertex_bindings=true;
  captured.vertex_bindings[0]=xdk::UsaVertexStreamBinding{
      vb->guest_object,vb->guest_address,vb->guest_size,0,vb->guest_size,layout.original_stride};
  captured.index_binding=xdk::UsaIndexBufferBinding{
      ib->guest_object,ib->guest_address,ib->guest_size,2,1};
  assert(ui::DecodeOriginalLiveFontDraw(captured,layout,22,0).triangle_indices==g.triangle_indices);
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(captured,indexed_layout,22,0);});
  auto swapped=std::make_shared<xdk::OriginalGuestBufferBytes>(*ib);
  for(size_t i=0;i<ib->bytes.size();++i)swapped->bytes[i^2u]=ib->bytes[i];
  captured.source_ib=swapped;captured.index_binding->endian=2;
  assert(ui::DecodeOriginalLiveFontDraw(captured,layout,22,0).triangle_indices==g.triangle_indices);
  captured.index_binding->bytes-=2;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(captured,layout,22,0);});
  auto wrong=call;wrong.original_pixel_texture_keys[0]^=1;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(wrong,layout,22,0);});
  wrong=call;wrong.original_engine_shader_method->original_shader_vtable_guest=0x8206EBFCu;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(wrong,layout,22,0);});
  wrong=call;wrong.source_vb0.reset();
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(wrong,layout,22,0);});
  wrong=call;wrong.gpr[1]=5u;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(wrong,layout,22,0);});
  wrong=call;
  wrong.original_engine_shader_method->original_pass_vs_ps_xdk_binding_verified=false;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(wrong,layout,22,0);});
  // Original font emits BeginVertices/EndVertices with a transient stream.
  // Keep slot 0 bound to an unrelated VB to catch accidental reuse.
  auto in=call;
  in.kind=xdk::Kind::EndVertices; in.function=0x8288D8F8; in.lr=0x82676344;
  in.source_vb0.reset(); in.source_ib.reset();
  constexpr uint32_t dev=0x100,wrapper=0x4000,sp=0x5000,instance=0x6000,
                     decl=0x6300,allocation=0x7000;
  in.gpr[0]=dev;
  in.original_engine_shader_method->original_shader_instance_guest=instance;
  in.observed_vs_matrices->original_guest_device=dev;
  in.observed_vs_matrices->original_vertex_declaration_guest_object=decl;
  in.observed_live_eor_effect_pass=aot::OriginalEffectPass{0xe601e566u,0};
  std::vector<std::byte> mem(0x8000);
  const auto write=[&](uint32_t addr,uint32_t value) {
    for(unsigned i=0;i<4;++i)mem.at(addr+i)=std::byte(value>>(24-8*i));
  };
  write(sp,sp+96);write(sp+88,0x8266A0B8);write(sp+176,2);
  write(wrapper,dev);write(wrapper+12,instance+200);
  write(wrapper+28,13);write(wrapper+32,8);write(wrapper+36,24);
  write(instance+200,decl);write(decl+24,3);
  constexpr uint32_t elements[]={0,0x2A23B9,0,12,0x182886,0xA0000,16,0x2C23A5,0x50000};
  for(unsigned i=0;i<9;++i)write(decl+52+4*i,elements[i]);
  write(dev+13448,allocation);write(dev+13456,48);
  write(allocation+12,0xff804020u);
  auto read=[](void* source,uint32_t addr,std::byte* dest,size_t n) noexcept {
    auto& data=*static_cast<std::vector<std::byte>*>(source);
    // Synthetic read-only source instructions at pinned original sites.
    if(addr==0x82676340u && n==4u)addr=0x7ff0u;
    if(n==4u) {
      switch(addr) {
        case 0x82651934u:addr=0x7fa0u;break;
        case 0x82651938u:addr=0x7fa4u;break;
        case 0x8265193cu:addr=0x7fa8u;break;
        case 0x8265194cu:addr=0x7facu;break;
        case 0x82651960u:addr=0x7fb0u;break;
        case 0x82665364u:addr=0x7fd0u;break;
        case 0x8266536cu:addr=0x7fd4u;break;
        case 0x82665374u:addr=0x7fd8u;break;
        case 0x826653b8u:addr=0x7fdcu;break;
        case 0x826653c0u:addr=0x7fe0u;break;
        case 0x826653ccu:addr=0x7fe4u;break;
        default:break;
      }
    }
    if(uint64_t(addr)+n>data.size())return false;
    std::memcpy(dest,data.data()+addr,n);return true;
  };
  // The immediate geometry mechanism does not require EFont ownership.
  // Its verified real wrapper/declaration/byte count are authoritative.
  {
    auto generic=in;
    generic.original_engine_shader_method.reset();
    xdk::OriginalGuestBufferSnapshots immediate;
    generic.inline_vertices=xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate);
    assert(generic.inline_vertices && generic.inline_vertices->payload->bytes.size()==192u);
    assert(xdk::DecodeOriginalRuntimeInlineVertices(generic)->vertex_count==8u);
    assert(xdk::HasRuntimeInlineFontGeometry(generic));
    assert(!generic.captured_vertex_bindings && !generic.source_vb0);
    auto invalid=generic;invalid.inline_vertices->stride=20u;
    assert(!xdk::DecodeOriginalRuntimeInlineVertices(invalid));
    invalid=generic;invalid.observed_vs_matrices->original_vertex_declaration_guest_object^=4u;
    assert(!xdk::DecodeOriginalRuntimeInlineVertices(invalid));
    invalid=generic;invalid.lr+=4u;
    assert(!xdk::DecodeOriginalRuntimeInlineVertices(invalid));
    write(wrapper+28,5u);
    auto fan=xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate);
    assert(fan && fan->primitive==5u && fan->vertex_count==8u);
    generic.inline_vertices=fan;
    assert(!xdk::HasRuntimeInlineFontGeometry(generic));
    write(wrapper+28,13u);
    write(dev+13456,47u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate));
    write(dev+13456,48u);
    write(wrapper+36,20u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate));
    write(wrapper+36,24u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,0u,read,&mem,immediate));
    constexpr uint32_t pins[]{0x38c00030u,0x38a00001u,0x38800001u,
                              0x48010f31u,0x38a00030u,0x48010f5du};
    for(uint32_t i=0;i<6u;++i)write(0x7fd0u+i*4u,pins[i]);
    write(wrapper+28,1u);write(wrapper+32,1u);write(wrapper+36,48u);
    write(dev+13456,12u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate));
    auto point=xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,
        xdk::kUsaLensFlareEndEntryLr);
    assert(point && point->payload->bytes.size()==48u);
    generic.inline_vertices=point;
    const auto decoded=xdk::DecodeOriginalRuntimeInlineVertices(generic);
    assert(decoded && decoded->vertex_count==1u);
    assert(xdk::IsOriginalRuntimePointDraw(generic));
    assert(xdk::VerifiedRuntimeIndexCount(generic,1u,1u)==1u);
    assert(!xdk::VerifiedRuntimeIndexCount(generic,1u,2u));
    assert(!xdk::HasRuntimeInlineFontGeometry(generic));
    invalid=generic;invalid.inline_vertices->original_point_entry_lr=0;
    assert(!xdk::DecodeOriginalRuntimeInlineVertices(invalid));
    invalid=generic;invalid.inline_vertices->stride=44u;
    assert(!xdk::IsOriginalRuntimePointDraw(invalid));
    write(0x7fe4u,0u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,
        xdk::kUsaLensFlareEndEntryLr));
    // A default Xenos last-vertex convention must not be silently
    // used with a Vulkan first-vertex flat-shaded fragment input.
    {
      const std::array<uint32_t,9> smooth{0x07230203u,0x10000u,0u,8u,0u,
                                        0x0004000fu,4u,1u,0u};
      assert(aot::OriginalLineFragmentInterpolationIndependent(smooth));
      auto flat=std::vector<uint32_t>(smooth.begin(),smooth.end());
      flat.insert(flat.end(),{0x00030047u,2u,14u});
      assert(!aot::OriginalLineFragmentInterpolationIndependent(flat));
      flat.resize(smooth.size());
      flat.insert(flat.end(),{0x00040048u,2u,0u,14u});
      assert(!aot::OriginalLineFragmentInterpolationIndependent(flat));
      flat.pop_back();
      assert(!aot::OriginalLineFragmentInterpolationIndependent(flat));
    }
    // Original Debug helper: preserve the actual line pairs and source
    // identity. The synthetic heap is not evidence of real GPU visibility.
    constexpr uint32_t line_pins[]{0x38c0000cu,0x7fc5f378u,0x7fa4eb78u,
                                    0x4802499du,0x480249c9u};
    for(uint32_t i=0;i<5u;++i)write(0x7fa0u+i*4u,line_pins[i]);
    write(wrapper+28,3u);write(wrapper+32,3u);write(wrapper+36,12u);
    write(dev+13456,9u);
    // One position-only element matches the original 12-byte stride.
    write(decl+24,1u);
    auto line=xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,
        xdk::kUsaDebugEndEntryLr);
    assert(line && line->payload->bytes.size()==36u);
    generic.inline_vertices=line;
    assert(xdk::IsOriginalRuntimeLineDraw(generic));
    assert(!xdk::IsOriginalRuntimePointDraw(generic));
    assert(xdk::VerifiedRuntimeIndexCount(generic,3u,3u)==4u);
    assert(!xdk::VerifiedRuntimeIndexCount(generic,2u,3u));
    assert(!xdk::VerifiedRuntimeIndexCount(generic,3u,4u));
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,0u));
    write(wrapper+28,2u);write(wrapper+32,4u);write(dev+13456,12u);
    line=xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,
        xdk::kUsaDebugEndEntryLr);
    assert(line && line->vertex_count==4u);
    generic.inline_vertices=line;
    assert(xdk::VerifiedRuntimeIndexCount(generic,2u,4u)==4u);
    write(wrapper+32,3u);write(dev+13456,9u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,
        xdk::kUsaDebugEndEntryLr));
    write(0x7fb0u,0u);write(wrapper+28,3u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,
        xdk::kUsaDebugEndEntryLr));
    write(decl+24,3u);
    // A genuine captured unsupported primitive remains visible in QA.
    std::optional<xdk::OriginalInlineTopologyWitness> topology;
    write(wrapper+28,8u);write(wrapper+32,3u);write(wrapper+36,12u);
    write(dev+13456,9u);
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,0x826516c0u,&topology));
    assert(topology && topology->primitive==8u && topology->stride==12u &&
           topology->vertex_count==3u && topology->entry_lr==0x826516c0u);
    write(dev+13456,8u); // allocation extent no longer agrees
    assert(!xdk::CaptureUsaInlineRuntimeVertices(generic,wrapper,read,&mem,immediate,0x826516c0u,&topology));
    assert(!topology);
    assert(xdk::OriginalDebugPrimitive(0u)==4u);
    assert(xdk::OriginalDebugPrimitive(1u)==6u);
    assert(xdk::OriginalDebugPrimitive(2u)==2u);
    assert(xdk::OriginalDebugPrimitive(3u)==3u);
    assert(xdk::OriginalDebugPrimitive(4u)==4u);
    assert(xdk::OriginalDebugPrimitive(UINT32_MAX)==4u);
    write(wrapper+28,13u);write(wrapper+32,8u);write(wrapper+36,24u);
    write(dev+13456,48u);
  }
  // The source pass loop writes multiple sampler state records; the
  // observed slot set is not the number of original records.
  constexpr uint32_t sampler_table=0x3000u;
  for(uint32_t i=0;i<20u;++i)write(sampler_table+4u*i,(i%2u?0x83000000u:0u));
  assert(xdk::ReadUsaPassSamplerSlots(sampler_table,0u,20u,read,&mem)==9u);
  assert(xdk::ReadUsaPassSamplerSlots(0u,0u,0u,read,&mem)==0u);
  write(sampler_table+4u*19u,0x10000000u);
  assert(!xdk::ReadUsaPassSamplerSlots(sampler_table,0u,20u,read,&mem));
  assert(!xdk::ReadUsaPassSamplerSlots(0xfffffffcu,1u,1u,read,&mem));
  assert(!xdk::ReadUsaPassSamplerSlots(sampler_table,0u,256u,read,&mem));
  // A live shader's material context is tied to its original vtable and
  // +48 pointer, not to the thread's most recent unrelated setter.
  write(instance,0x8206ED6Cu);
  write(instance+48u,0x1000u);
  assert(xdk::ReadUsaLiveShaderMaterialContext(instance,0x8206ED6Cu,read,&mem)==0x1000u);
  write(instance+48u,0x1110u);
  assert(xdk::ReadUsaLiveShaderMaterialContext(instance,0x8206ED6Cu,read,&mem)==0x1110u);
  assert(!xdk::ReadUsaLiveShaderMaterialContext(instance,0x8206ED60u,read,&mem));
  assert(!xdk::ReadUsaLiveShaderMaterialContext(0xfffffffcu,0x8206ED6Cu,read,&mem));
  write(instance+48u,0u);
  assert(!xdk::ReadUsaLiveShaderMaterialContext(instance,0x8206ED6Cu,read,&mem));
  // Interleaved original material setters must not lose the font state.
  // Recycled material record tables and guest-base changes invalidate it.
  xdk::OriginalObservedPassHistory history;
  constexpr uint32_t first_context=0x1000u,second_context=0x1110u;
  for(auto context:{first_context,second_context}) {
    write(context+112u,0x2000u);write(context+124u,0x2100u);
    write(context+136u,0x2200u);
  }
  history.Remember(&mem,first_context,1u,read);
  history.Remember(&mem,second_context,3u,read);
  assert(history.Find(&mem,first_context,read)==1u);
  assert(history.Find(&mem,second_context,read)==3u);
  history.Remember(&mem,first_context,0u,read);
  assert(history.Find(&mem,first_context,read)==0u);
  history.Remember(&mem,first_context,2u,read);
  assert(history.Find(&mem,first_context,read)==2u);
  write(first_context+124u,0x2300u);
  assert(!history.Find(&mem,first_context,read));
  history.Remember(&mem,first_context,4u,read);
  assert(history.Find(&mem,first_context,read)==4u);
  auto other_memory=mem;
  assert(!history.Find(&other_memory,first_context,read));
  history.Remember(&other_memory,second_context,5u,read);
  assert(!history.Find(&mem,second_context,read));
  assert(history.Find(&other_memory,second_context,read)==5u);
  assert(!history.Find(&other_memory,first_context,read));
  xdk::OriginalObservedMaterialHistory materials;
  constexpr uint32_t first_descriptor=0x2400u,second_descriptor=0x2420u;
  write(first_descriptor,0x2500u);write(first_descriptor+8u,0x2600u);
  write(second_descriptor,0x2700u);write(second_descriptor+8u,0x2800u);
  materials.Remember(&mem,first_context,first_descriptor,read);
  materials.Remember(&mem,second_context,second_descriptor,read);
  assert(materials.Find(&mem,first_context,read)->descriptor==first_descriptor);
  assert(materials.Find(&mem,second_context,read)->descriptor==second_descriptor);
  materials.Invalidate(&mem,second_context);
  assert(!materials.Find(&mem,second_context,read));
  assert(materials.Find(&mem,first_context,read));
  write(first_descriptor+8u,0x2900u);
  assert(!materials.Find(&mem,first_context,read));
  materials.Remember(&mem,first_context,first_descriptor,read);
  assert(materials.Find(&mem,first_context,read)->parameters==0x2900u);
  materials.Remember(&mem,first_context,0u,read);
  assert(!materials.Find(&mem,first_context,read));
  materials.Remember(&mem,first_context,first_descriptor,read);
  materials.Invalidate(&other_memory,second_context);
  assert(!materials.Find(&mem,first_context,read));
  assert(!materials.Find(&other_memory,first_context,read));
  // Two distinct material contexts collide in the previous 64-slot
  // history (0x1000 and 0x1400). Neither may erase the other's live pass.
  constexpr uint32_t collision_context=0x1400u;
  write(collision_context+112u,0x2000u);
  write(collision_context+124u,0x2100u);
  write(collision_context+136u,0x2200u);
  history.Remember(&mem,first_context,4u,read);
  history.Remember(&mem,collision_context,6u,read);
  assert(history.Find(&mem,first_context,read)==4u);
  assert(history.Find(&mem,collision_context,read)==6u);
  materials.Remember(&mem,first_context,first_descriptor,read);
  materials.Remember(&mem,collision_context,second_descriptor,read);
  assert(materials.Find(&mem,first_context,read)->descriptor==first_descriptor);
  assert(materials.Find(&mem,collision_context,read)->descriptor==second_descriptor);
  materials.Invalidate(&mem,collision_context);
  assert(materials.Find(&mem,first_context,read));
  assert(!materials.Find(&mem,collision_context,read));
  // Test actual recovery from live wrapper, declaration, device allocation
  // and independently observed outer call; no TLS or fabricated shader.
  write(instance,0x8206ED6Cu);
  assert(xdk::ReadUsaInlineFontOwner(in,wrapper,sp,0u,read,&mem)==instance);
  assert(xdk::ReadUsaInlineFontOwner(in,wrapper,0,0x8266A0B8u,read,&mem)==instance);
  assert(!xdk::ReadUsaInlineFontOwner(in,wrapper,0,0u,read,&mem));
  assert(!xdk::ReadUsaInlineFontOwner(in,wrapper,0,0x8266A0BCu,read,&mem));
  auto witness=xdk::ResolveUsaInlineFontWitness(in,wrapper,sp+96u,0x8266A0B8u,
      0u,sp,read,&mem);
  assert(witness&&witness->instance==instance&&witness->wrapper==wrapper&&
         witness->stack==sp&&witness->entry_lr==0x8266A0B8u);
  // Entry argument still names the device, but its layout/count is wrong.
  // The independently materialized nested wrapper is the valid source.
  constexpr uint32_t stale_wrapper=0x4100u;
  write(stale_wrapper,dev);write(stale_wrapper+12,instance+200u);
  write(stale_wrapper+28,13u);write(stale_wrapper+32,12u);write(stale_wrapper+36,24u);
  witness=xdk::ResolveUsaInlineFontWitness(in,stale_wrapper,sp+96u,0x8266A0B8u,
      wrapper,sp,read,&mem);
  assert(witness&&witness->instance==instance&&witness->wrapper==wrapper&&
         witness->stack==sp&&witness->entry_lr==0u);
  assert(!xdk::ResolveUsaInlineFontWitness(in,stale_wrapper,sp+96u,0x8266A0B8u,
      wrapper,0u,read,&mem));
  assert(!xdk::ResolveUsaInlineFontWitness(in,wrapper,0u,0x8266A0BCu,
      wrapper,0u,read,&mem));
  // The actual entry hook retains r3 even when the outer LR is not
  // materialized. Only its argument plus the exact original inner BL
  // and all live layout/allocation checks may recover the owner.
  constexpr uint32_t font_end_bl=0x48000001u|((0x8288D8F8u-0x82676340u)&0x03fffffcu);
  write(0x7ff0u,font_end_bl);
  witness=xdk::ResolveUsaInlineFontWitness(in,wrapper,0u,0u,0u,0u,read,&mem);
  assert(witness && witness->instance==instance && witness->wrapper==wrapper &&
         !witness->stack && !witness->entry_lr);
  assert(!xdk::ResolveUsaInlineFontWitness(in,0u,0u,0u,wrapper,0u,read,&mem));
  assert(!xdk::ResolveUsaInlineFontWitness(in,stale_wrapper,0u,0u,0u,0u,read,&mem));
  write(sp+176,3);
  assert(!xdk::ResolveUsaInlineFontWitness(in,wrapper,sp+96u,0u,0u,sp,read,&mem));
  write(0x7ff0u,0u);
  write(sp+176,3);
  assert(!xdk::ReadUsaInlineFontOwner(in,wrapper,sp,0x8266A0B8u,read,&mem));
  write(sp+176,2);
  write(instance,0);
  assert(!xdk::ReadUsaInlineFontOwner(in,wrapper,sp,0u,read,&mem));
  write(instance,0x8206ED6Cu);
  write(wrapper+32,12);
  assert(!xdk::ReadUsaInlineFontOwner(in,wrapper,sp,0u,read,&mem));
  write(wrapper+32,8);
  assert(!xdk::CaptureUsaFontFetch(dev,read,&mem));
  write(dev+1152,2);write(dev+1156,0x32100006);write(dev+1164,0x00550c14);
  const auto fetch=xdk::CaptureUsaFontFetch(dev,read,&mem);
  assert(fetch && (*fetch)[1]==0x32100006 && (*fetch)[3]==0x00550c14);
  write(dev+1164,0x00100c14);
  assert((*fetch)[3]!=(*xdk::CaptureUsaFontFetch(dev,read,&mem))[3]);
  assert(!xdk::CaptureUsaFontFetch(UINT32_MAX,read,&mem));
  // Recovered atlas ownership must authorize the exact same live s0
  // descriptor, even when it was unknown at the start of the Draw hook.
  const auto atlas_key=in.original_pixel_texture_keys[0];
  in.original_pixel_texture_keys[0]=0;
  assert(!xdk::CaptureUsaFontFetchAtDraw(in,read,&mem));
  in.original_pixel_texture_keys[0]=atlas_key;
  const auto recovered_fetch=xdk::CaptureUsaFontFetchAtDraw(in,read,&mem);
  assert(recovered_fetch && recovered_fetch==xdk::CaptureUsaFontFetch(dev,read,&mem));
  auto invalid_font=in;
  invalid_font.original_engine_shader_method->original_pass_vs_ps_xdk_binding_verified=false;
  assert(!xdk::CaptureUsaFontFetchAtDraw(invalid_font,read,&mem));
  invalid_font=in;
  invalid_font.observed_vs_matrices->original_texture_guest_objects[0]=0;
  assert(!xdk::CaptureUsaFontFetchAtDraw(invalid_font,read,&mem));
  xdk::OriginalGuestBufferSnapshots snapshots;
  const char* failure=nullptr;
  auto capture=[&]{return xdk::CaptureUsaInlineGlyphs(in,wrapper,sp,read,&mem,snapshots,&failure);};
  // Distinguish the actual failure classes reported by user build 200.
  // Before the effect lookup, a complete current font scope is valid;
  // stale outer or stale stage bindings need independent wrapper recovery.
  auto current_scope=in;
  auto& scope=*current_scope.original_engine_shader_method;
  scope.original_pass_material_context_guest=0x1000u;
  scope.original_pass_state_one_based=1u;
  scope.original_pass_state_record_captured=true;
  assert(xdk::HasCurrentUsaInlineFontScope(current_scope));
  auto scope_witness=xdk::RecoverUsaInlineFontScopeWitness(current_scope,sp,read,&mem);
  assert(scope_witness && scope_witness->instance==instance &&
         scope_witness->wrapper==0u && scope_witness->stack==sp);
  assert(!xdk::RecoverUsaInlineFontScopeWitness(current_scope,0u,read,&mem));
  // The authenticated outer EFont survives a nested unrelated shader.
  auto nested=*current_scope.original_engine_shader_method;
  nested.original_shader_method_guest=0x826432F0u;
  nested.nesting_depth=2u;
  std::array<xdk::OriginalEorShaderMethodAtDraw,2> ancestry{scope,nested};
  auto nested_draw=current_scope;
  nested_draw.original_engine_shader_method=nested;
  const auto ancestor=xdk::RecoverUsaInlineFontAncestorWitness(
      nested_draw,sp,ancestry,read,&mem);
  assert(ancestor && ancestor->geometry.instance==instance &&
         ancestor->owner.original_shader_method_guest==0x8266A0C0u);
  // An invalid raw r31 wrapper points to the same device but cannot
  // establish ownership. With no actual wrapper entry, recover the
  // independently authenticated ancestor, not the raw register.
  assert(!xdk::ResolveUsaInlineFontWitness(nested_draw,0u,0u,0u,
      stale_wrapper,sp,read,&mem));
  assert(xdk::RecoverUsaInlineFontAncestorWithoutEntry(
      nested_draw,sp,0u,0u,ancestry,read,&mem));
  // A contradictory actual entry remains authoritative and must reject.
  assert(!xdk::RecoverUsaInlineFontAncestorWithoutEntry(
      nested_draw,sp,stale_wrapper,0x8266A0B8u,ancestry,read,&mem));
  assert(!xdk::RecoverUsaInlineFontAncestorWithoutEntry(
      nested_draw,sp,UINT32_MAX,0x8266A0B8u,ancestry,read,&mem));
  auto second_font=scope;
  constexpr uint32_t second_instance=0x6800u;
  second_font.original_shader_instance_guest=second_instance;
  second_font.nesting_depth=2u;
  write(second_instance,0x8206ED6Cu);write(second_instance+200u,decl);
  ancestry[1]=second_font;
  assert(!xdk::RecoverUsaInlineFontAncestorWitness(nested_draw,sp,ancestry,read,&mem));
  write(second_instance+200u,0u);
  assert(xdk::RecoverUsaInlineFontAncestorWitness(nested_draw,sp,ancestry,read,&mem));
  write(sp+176,3u);
  assert(!xdk::RecoverUsaInlineFontScopeWitness(current_scope,sp,read,&mem));
  write(sp+176,2u);
  write(instance+200u,decl+4u);
  assert(!xdk::RecoverUsaInlineFontScopeWitness(current_scope,sp,read,&mem));
  write(instance+200u,decl);
  // Dropping an obsolete material witness must not discard independently
  // observed engine ownership or the live Draw's own shader objects.
  auto obsolete_scope=scope;
  obsolete_scope.original_pass_vertex_handle_entry_guest=0x2300u;
  obsolete_scope.original_pass_pixel_handle_entry_guest=0x2400u;
  obsolete_scope.original_engine_render_item_guest=0x1234u;
  obsolete_scope.original_pass_state_record[0]=std::byte{0xff};
  xdk::ClearOriginalShaderPassObservation(obsolete_scope);
  assert(obsolete_scope.original_shader_instance_guest==instance &&
         obsolete_scope.original_shader_method_guest==scope.original_shader_method_guest &&
         obsolete_scope.original_engine_render_item_guest==0x1234u);
  assert(!obsolete_scope.original_pass_material_context_guest &&
         !obsolete_scope.original_pass_state_one_based &&
         !obsolete_scope.original_pass_vertex_handle_entry_guest &&
         !obsolete_scope.original_pass_pixel_handle_entry_guest &&
         !obsolete_scope.original_pass_vs_xdk_guest_object &&
         !obsolete_scope.original_pass_ps_xdk_guest_object &&
         !obsolete_scope.original_pass_state_record_captured &&
         !obsolete_scope.original_pass_vs_ps_xdk_binding_verified &&
         !obsolete_scope.original_pass_sampler_slot_mask &&
         !obsolete_scope.original_pass_sampler_slots_verified &&
         !obsolete_scope.original_pass_live_texture_objects_present &&
         obsolete_scope.original_pass_state_record[0]==std::byte{});
  auto stale_scope=current_scope;
  stale_scope.original_engine_shader_method->original_pass_ps_xdk_guest_object^=4u;
  assert(!xdk::RecoverUsaInlineFontScopeWitness(stale_scope,sp,read,&mem));
  // Recover the exact geometry owner for the immediate live-pass refresh,
  // but never reuse the stale pass when no newer setter was observed.
  auto stale_geometry=xdk::RecoverUsaInlineFontScopeWitness(stale_scope,sp,read,&mem,true);
  assert(stale_geometry && stale_geometry->instance==instance);
  assert(!xdk::SelectUsaInlineFontPassState(stale_scope,instance,0x1000u,0u,false));
  assert(xdk::SelectUsaInlineFontPassState(stale_scope,instance,0x1000u,2u,true)==2u);
  assert(!xdk::HasUsaFontStage(stale_scope));
  write(instance+200u,decl+4u);
  assert(!xdk::RecoverUsaInlineFontScopeWitness(stale_scope,sp,read,&mem,true));
  write(instance+200u,decl);
  // A genuine current EFont method can be entered before its pass metadata
  // has been captured. Recover only the geometry witness in this case;
  // the renderer still needs the separately observed setter and live pass.
  auto incomplete_scope=current_scope;
  auto& incomplete=*incomplete_scope.original_engine_shader_method;
  incomplete.original_pass_material_context_guest=0;
  incomplete.original_pass_state_one_based=0;
  incomplete.original_pass_sampler_slots_verified=false;
  incomplete.original_pass_sampler_slot_mask=0;
  incomplete.original_pass_vs_xdk_guest_object=0;
  incomplete.original_pass_ps_xdk_guest_object=0;
  incomplete.original_pass_vs_ps_xdk_binding_verified=false;
  assert(xdk::HasCurrentUsaInlineFontMethodScope(incomplete_scope));
  assert(!xdk::HasCurrentUsaInlineFontScope(incomplete_scope));
  assert(!xdk::HasUsaFontStage(incomplete_scope));
  auto incomplete_witness=xdk::RecoverUsaInlineFontScopeWitness(incomplete_scope,sp,read,&mem);
  assert(incomplete_witness && incomplete_witness->instance==instance &&
         incomplete_witness->wrapper==0u && incomplete_witness->stack==sp);
  assert(!xdk::SelectUsaInlineFontPassState(incomplete_scope,instance,0x1000u,0u,false));
  assert(xdk::SelectUsaInlineFontPassState(incomplete_scope,instance,0x1000u,1u,true)==1u);
  incomplete.original_pass_vs_xdk_guest_object=0xffffffffu;
  assert(!xdk::RecoverUsaInlineFontScopeWitness(incomplete_scope,sp,read,&mem));
  incomplete.original_pass_vs_xdk_guest_object=0;
  incomplete.original_shader_method_guest=0x826432F0u;
  assert(!xdk::RecoverUsaInlineFontScopeWitness(incomplete_scope,sp,read,&mem));

  const auto& font_scope=*current_scope.original_engine_shader_method;
  const auto font_context=font_scope.original_pass_material_context_guest;
  const auto font_state=font_scope.original_pass_state_one_based;
  const auto font_instance=font_scope.original_shader_instance_guest;
  assert(!xdk::UsaInlineFontMaterialContextChanged(current_scope,font_instance,font_context));
  assert(xdk::UsaInlineFontMaterialContextChanged(current_scope,font_instance,font_context+4u));
  assert(xdk::UsaInlineFontMaterialContextChanged(current_scope,font_instance,0u));
  assert(!xdk::UsaInlineFontMaterialContextChanged(current_scope,font_instance+4u,font_context+4u));
  assert(xdk::SelectUsaInlineFontPassState(current_scope,font_instance,font_context,0u,false)==font_state);
  // The authenticated wrapper can succeed even though the current Draw
  // belongs to an unrelated nested shader. The nearest matching active
  // font instance is the only permissible fallback for the pass state.
  auto nested_pass=current_scope;
  nested_pass.original_engine_shader_method->original_shader_method_guest=0x826432F0u;
  std::array<xdk::OriginalEorShaderMethodAtDraw,2> pass_scopes{
      font_scope,*nested_pass.original_engine_shader_method};
  assert(!xdk::SelectUsaInlineFontPassState(nested_pass,font_instance,font_context,0u,false));
  const auto* font_parent=xdk::FindUsaInlineFontMethodScope(nested_pass,font_instance,pass_scopes);
  assert(font_parent==&pass_scopes[0]);
  assert(!xdk::FindUsaInlineFontMethodScope(nested_pass,font_instance+4u,pass_scopes));
  assert(!xdk::FindUsaInlineFontMethodScope(nested_pass,font_instance,{}));
  nested_pass.original_engine_shader_method=*font_parent;
  assert(xdk::SelectUsaInlineFontPassState(nested_pass,font_instance,font_context,0u,false)==font_state);
  assert(!xdk::SelectUsaInlineFontPassState(nested_pass,font_instance,font_context+4u,0u,false));
  // A matching active scope cannot be bypassed for an older state.
  pass_scopes[1]=font_scope;
  pass_scopes[1].original_pass_state_one_based=0;
  nested_pass.original_engine_shader_method.reset();
  const auto* nearest=xdk::FindUsaInlineFontMethodScope(nested_pass,font_instance,pass_scopes);
  assert(nearest==&pass_scopes[1]);
  nested_pass.original_engine_shader_method=*nearest;
  assert(!xdk::SelectUsaInlineFontPassState(nested_pass,font_instance,font_context,0u,false));
  assert(xdk::SelectUsaInlineFontPassState(nested_pass,font_instance,font_context,2u,true)==2u);
  auto incomplete_sampler=current_scope;
  incomplete_sampler.original_engine_shader_method->original_pass_sampler_slots_verified=false;
  assert(!xdk::HasCurrentUsaInlineFontScope(incomplete_sampler));
  assert(xdk::SelectUsaInlineFontPassState(incomplete_sampler,font_instance,font_context,0u,false)==font_state);
  incomplete_sampler.original_engine_shader_method->original_pass_state_record_captured=false;
  assert(!xdk::SelectUsaInlineFontPassState(incomplete_sampler,font_instance,font_context,0u,false));
  incomplete_sampler.original_engine_shader_method->original_pass_state_record_captured=true;
  incomplete_sampler.original_engine_shader_method->original_pass_ps_xdk_guest_object^=4u;
  assert(!xdk::SelectUsaInlineFontPassState(incomplete_sampler,font_instance,font_context,0u,false));
  assert(xdk::SelectUsaInlineFontPassState(current_scope,font_instance,font_context,2u,true)==2u);
  assert(!xdk::SelectUsaInlineFontPassState(current_scope,font_instance,font_context,0u,true));
  assert(!xdk::SelectUsaInlineFontPassState(current_scope,font_instance,font_context,513u,true));
  assert(!xdk::SelectUsaInlineFontPassState(current_scope,font_instance,font_context+4u,0u,false));
  assert(!xdk::SelectUsaInlineFontPassState(current_scope,font_instance+4u,font_context,0u,false));
  assert(xdk::SelectUsaInlineFontPassState(current_scope,font_instance,font_context+4u,3u,true)==3u);
  assert(!xdk::NeedsUsaInlineFontPassRefresh(current_scope,font_instance,font_context,font_state));
  assert(xdk::NeedsUsaInlineFontPassRefresh(current_scope,font_instance,font_context,font_state+1u));
  assert(!xdk::NeedsUsaInlineFontPassRefresh(current_scope,font_instance+4u,font_context,font_state+1u));
  assert(!xdk::NeedsUsaInlineFontPassRefresh(current_scope,font_instance,font_context+4u,font_state+1u));
  assert(!xdk::NeedsUsaInlineFontPassRefresh(current_scope,font_instance,font_context,0u));
  scope.original_pass_ps_xdk_guest_object^=4u;
  assert(!xdk::HasCurrentUsaInlineFontScope(current_scope));
  scope.original_pass_ps_xdk_guest_object^=4u;
  scope.original_shader_method_guest=0x826432F0u;
  assert(!xdk::HasCurrentUsaInlineFontScope(current_scope));
  auto missing_font_owner=in;
  missing_font_owner.original_engine_shader_method.reset();
  assert(!xdk::HasCurrentUsaInlineFontScope(missing_font_owner));
  assert(!xdk::CaptureUsaInlineGlyphs(missing_font_owner,wrapper,sp,read,&mem,snapshots,&failure));
  assert(failure && std::string_view(failure)=="font shader owner absent");
  auto wrong_font_device=in;
  wrong_font_device.observed_vs_matrices->original_guest_device=dev+4u;
  assert(!xdk::CaptureUsaInlineGlyphs(wrong_font_device,wrapper,sp,read,&mem,snapshots,&failure));
  assert(failure && std::string_view(failure)=="font live device identity");
  write(dev+13456,47);
  assert(!capture() && failure && std::string_view(failure)=="device inline dword count");
  write(dev+13456,48);
  in.inline_glyphs=capture();
  assert(!failure);
  assert(in.inline_glyphs && in.inline_glyphs->vertex_count==8);
  auto source_layout=ui::ResolveUsaInlineFontLayout(in);
  assert(source_layout && source_layout->original_stride==24);
  const auto declaration=xdk::ReadUsaVertexDeclaration(decl,read,&mem);
  assert(declaration && declaration->object==decl && declaration->streams==1 && declaration->font_main_elements);
  write(decl+64,(15u<<16)|12);
  auto multi=xdk::ReadUsaVertexDeclaration(decl,read,&mem);
  assert(multi && multi->streams==0x8001 && !multi->font_main_elements);
  write(decl+64,(16u<<16)|12);assert(!xdk::ReadUsaVertexDeclaration(decl,read,&mem));
  write(decl+64,12);write(decl+24,UINT32_MAX);assert(!xdk::ReadUsaVertexDeclaration(decl,read,&mem));
  write(decl+24,3);assert(!xdk::ReadUsaVertexDeclaration(UINT32_MAX,read,&mem));
  auto buffered=captured;
  buffered.observed_live_eor_effect_pass=in.observed_live_eor_effect_pass;
  buffered.observed_vs_matrices->original_vertex_declaration_guest_object=decl;
  buffered.vertex_declaration=declaration;
  buffered.source_ib=ib;
  buffered.index_binding=xdk::UsaIndexBufferBinding{
      ib->guest_object,ib->guest_address,ib->guest_size,2,1};
  auto padded=std::make_shared<xdk::OriginalGuestBufferBytes>(*vb);
  padded->bytes.assign(8,std::byte{0xff});
  const auto& originals=in.inline_glyphs->payload->bytes;
  for(size_t i=0;i<4;++i) {
    padded->bytes.insert(padded->bytes.end(),originals.begin()+24*i,originals.begin()+24*(i+1));
    padded->bytes.insert(padded->bytes.end(),4,std::byte{0xcc});
  }
  padded->guest_size=static_cast<uint32_t>(padded->bytes.size());
  buffered.source_vb0=padded;
  buffered.vertex_bindings[0]=xdk::UsaVertexStreamBinding{
      padded->guest_object,padded->guest_address,padded->guest_size,8,padded->guest_size-8,28};
  auto buffered_layout=ui::ResolveUsaBufferedFontLayout(buffered);
  assert(buffered_layout && buffered_layout->original_stride==28 &&
         buffered_layout->original_vertex_declaration_guest==decl);
  ui::VerifiedFontVertexLayout archive_atlas;
  archive_atlas.original_font_atlas_hash=buffered_layout->original_font_atlas_hash;
  assert(!ui::UsesLiveUsaFontDeclaration(archive_atlas));
  archive_atlas.original_font_sampler_owner_verified=true;
  assert(ui::UsesLiveUsaFontDeclaration(archive_atlas));
  auto partial=archive_atlas;
  partial.original_stride=28;
  assert(!ui::UsesLiveUsaFontDeclaration(partial));
  partial=archive_atlas;partial.original_vertex_declaration_guest=decl;
  assert(!ui::UsesLiveUsaFontDeclaration(partial));
  partial=archive_atlas;partial.original_pixel_texture_slot=1;
  assert(!ui::UsesLiveUsaFontDeclaration(partial));
  partial=archive_atlas;partial.texcoord=buffered_layout->texcoord;
  assert(!ui::UsesLiveUsaFontDeclaration(partial));
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(buffered,archive_atlas,22,3);});
  auto buffered_glyph=ui::DecodeOriginalLiveFontDraw(buffered,*buffered_layout,22,3);
  assert(buffered_glyph.triangle_indices==g.triangle_indices &&
         buffered_glyph.colors[0]==model::HostAttribute({128/255.f,64/255.f,32/255.f,1.f}));
  buffered.vertex_declaration=multi;
  assert(!ui::ResolveUsaBufferedFontLayout(buffered));
  buffered.vertex_declaration=declaration;buffered.original_pixel_texture_keys[0]=0;
  assert(!ui::ResolveUsaBufferedFontLayout(buffered));
  auto glyphs=ui::DecodeOriginalLiveFontDraw(in,*source_layout,22,3);
  assert(glyphs.triangle_indices==std::vector<uint32_t>({0,1,2,0,2,3,4,5,6,4,6,7}));
  assert(glyphs.colors[0]==model::HostAttribute({128/255.f,64/255.f,32/255.f,1.f}));
  write(decl+68,0);assert(!capture());write(decl+68,0x182886);
  write(sp+88,0);assert(!capture());
  // Direct original BL plus independent wrapper/device counts admits
  // real transient geometry when an AOT stack spill is not materialized.
  constexpr uint32_t branch=0x48000001u|((0x8288D8F8u-0x82676340u)&0x03fffffcu);
  write(0x7ff0,branch);
  auto no_sp=xdk::CaptureUsaInlineGlyphs(in,wrapper,0,read,&mem,snapshots);
  assert(no_sp && no_sp->vertex_count==8 && no_sp->payload==in.inline_glyphs->payload);
  assert(capture());
  auto no_wrapper=xdk::CaptureUsaInlineGlyphs(in,0,0,read,&mem,snapshots);
  assert(no_wrapper && no_wrapper->vertex_count==8 &&
         no_wrapper->payload->bytes==in.inline_glyphs->payload->bytes &&
         no_wrapper->payload->guest_object==dev);
  // The original vertices can be captured before the atlas identity
  // is available. The actual GPU font layout still rejects unknown atlas.
  auto missing_sampler=in;
  missing_sampler.original_engine_shader_method->original_pass_sampler_slots_verified=false;
  missing_sampler.original_engine_shader_method->original_pass_sampler_slot_mask=0;
  missing_sampler.original_engine_shader_method->original_pass_live_texture_objects_present=false;
  missing_sampler.inline_glyphs=xdk::CaptureUsaInlineGlyphs(missing_sampler,0,0,read,&mem,snapshots);
  assert(missing_sampler.inline_glyphs &&
         missing_sampler.inline_glyphs->payload==no_wrapper->payload);
  assert(!ui::ResolveUsaInlineFontLayout(missing_sampler));
  assert(!xdk::HasUsaFontStageAndSampler(missing_sampler));
  auto extra_state=in;
  extra_state.original_engine_shader_method->original_pass_sampler_slot_mask|=2u;
  extra_state.observed_vs_matrices->original_texture_guest_objects[1]=0x2400u;
  assert(xdk::HasUsaFontStageAndSampler(extra_state));
  extra_state.inline_glyphs=xdk::CaptureUsaInlineGlyphs(extra_state,0,0,read,&mem,snapshots);
  assert(extra_state.inline_glyphs && ui::ResolveUsaInlineFontLayout(extra_state));
  // The state table can touch a slot with no texture; only the actual
  // sampled s0 object must be live for this exact Font_Main effect.
  extra_state.observed_vs_matrices->original_texture_guest_objects[1]=0;
  extra_state.original_engine_shader_method->original_pass_live_texture_objects_present=false;
  assert(xdk::HasUsaFontStageAndSampler(extra_state));
  const auto extra_layout=ui::ResolveUsaInlineFontLayout(extra_state);
  assert(extra_layout);
  assert(ui::DecodeOriginalLiveFontDraw(extra_state,*extra_layout,22,3).triangle_indices==
         glyphs.triangle_indices);
  assert(xdk::CaptureUsaFontFetchAtDraw(extra_state,read,&mem));
  auto absent_s0=extra_state;
  absent_s0.observed_vs_matrices->original_texture_guest_objects[0]=0;
  assert(!xdk::HasUsaFontStageAndSampler(absent_s0));
  assert(!ui::ResolveUsaInlineFontLayout(absent_s0));
  assert(!xdk::CaptureUsaFontFetchAtDraw(absent_s0,read,&mem));
  auto foreign_pass=extra_state;
  foreign_pass.observed_live_eor_effect_pass=aot::OriginalEffectPass{0xdad10001u,0u};
  assert(!xdk::HasUsaFontStageAndSampler(foreign_pass));
  assert(!ui::ResolveUsaInlineFontLayout(foreign_pass));
  // Actual shader reflection still restricts the source program to s0.
  extra_state.original_engine_shader_method->original_pass_sampler_slot_mask=2u;
  assert(!ui::ResolveUsaInlineFontLayout(extra_state));
  auto missing_atlas=in;
  missing_atlas.original_pixel_texture_keys[0]=0;
  missing_atlas.original_pixel_texture_owners[0]={};
  missing_atlas.inline_glyphs=xdk::CaptureUsaInlineGlyphs(missing_atlas,0,0,read,&mem,snapshots);
  assert(missing_atlas.inline_glyphs);
  assert(!ui::ResolveUsaInlineFontLayout(missing_atlas));
  xdk::OriginalTextureOwnerCache atlas_owners;
  assert(!xdk::RecoverUsaFontAtlasOwner(missing_atlas,atlas_owners,read,&mem));
  constexpr uint32_t atlas_asset=0x2000,atlas_wrapper=0x2100;
  const uint32_t bound_atlas=in.observed_vs_matrices->original_texture_guest_objects[0];
  write(atlas_asset,0x82070CB8u);write(atlas_asset+12,atlas_key);
  write(atlas_asset+20,atlas_wrapper);write(atlas_wrapper+24,bound_atlas);
  const auto atlas=xdk::ReadOriginalTextureOwner(atlas_asset,bound_atlas,read,&mem);
  assert(atlas);
  atlas_owners.Remember(*atlas,read,&mem);
  assert(xdk::RecoverUsaFontAtlasOwner(missing_atlas,atlas_owners,read,&mem));
  assert(missing_atlas.original_pixel_texture_keys[0]==atlas_key);
  assert(ui::ResolveUsaInlineFontLayout(missing_atlas));
  auto recycled=missing_atlas;
  recycled.original_pixel_texture_keys[0]=0;recycled.original_pixel_texture_owners[0]={};
  write(atlas_wrapper+24,bound_atlas^4u);
  assert(!xdk::RecoverUsaFontAtlasOwner(recycled,atlas_owners,read,&mem));
  write(atlas_wrapper+24,bound_atlas);
  auto foreign=in;
  foreign.observed_live_eor_effect_pass=aot::OriginalEffectPass{0xdad10001u,0u};
  assert(!xdk::CaptureUsaInlineGlyphs(foreign,0,0,read,&mem,snapshots));
  foreign=in;
  foreign.original_engine_shader_method->original_pass_ps_xdk_guest_object^=4u;
  assert(!xdk::CaptureUsaInlineGlyphs(foreign,0,0,read,&mem,snapshots));
  write(wrapper+32,12);assert(!capture());write(wrapper+32,8);
  write(dev+13456,47);assert(!capture());write(dev+13456,48);
  write(0x7ff0,branch^1u);assert(!capture());
  write(sp+88,0x8266A0B8);
  write(sp+176,3);assert(!capture());write(sp+176,2);
  write(0x7ff0,0);
  // The actual AOT wrapper entry can replace an unmaterialized BL and
  // stack, but cannot replace any live owner, count or stage witness.
  auto entry_only=xdk::CaptureUsaInlineGlyphs(in,wrapper,0,read,&mem,snapshots,nullptr,0x8266A0B8u);
  assert(entry_only && entry_only->vertex_count==8 &&
         entry_only->payload==in.inline_glyphs->payload);
  assert(!xdk::CaptureUsaInlineGlyphs(in,wrapper,0,read,&mem,snapshots));
  assert(!xdk::CaptureUsaInlineGlyphs(in,wrapper,0,read,&mem,snapshots,nullptr,0x8266A0BCu));
  assert(!xdk::CaptureUsaInlineGlyphs(in,0,0,read,&mem,snapshots,nullptr,0x8266A0B8u));
  assert(!xdk::CaptureUsaInlineGlyphs(foreign,wrapper,0,read,&mem,snapshots,nullptr,0x8266A0B8u));
  write(wrapper+32,12);
  assert(!xdk::CaptureUsaInlineGlyphs(in,wrapper,0,read,&mem,snapshots,nullptr,0x8266A0B8u));
  write(wrapper+32,8);
  write(sp+176,3);
  assert(!xdk::CaptureUsaInlineGlyphs(in,wrapper,sp,read,&mem,snapshots,nullptr,0x8266A0B8u));
  write(sp+176,2);
  // Partially materialized AOT stack: the actual wrapper entry and
  // live count still prove the call; a missing stack word is not zero.
  const auto absent_spill=[](void* source,uint32_t addr,std::byte* dest,size_t n) noexcept {
    if(addr==0x5000u+176u && n==4u)return false;
    auto& data=*static_cast<std::vector<std::byte>*>(source);
    if(addr==0x82676340u && n==4u)addr=0x7ff0u;
    if(uint64_t(addr)+n>data.size())return false;
    std::memcpy(dest,data.data()+addr,n);return true;
  };
  const auto partial_stack_capture=xdk::CaptureUsaInlineGlyphs(in,wrapper,sp,absent_spill,&mem,snapshots,nullptr,0x8266A0B8u);
  assert(partial_stack_capture && partial_stack_capture->payload==in.inline_glyphs->payload);
  assert(!xdk::CaptureUsaInlineGlyphs(in,0,sp,absent_spill,&mem,snapshots));
  assert(!xdk::CaptureUsaInlineGlyphs(in,wrapper,sp,absent_spill,&mem,snapshots));
  write(sp+176,0);
  assert(!xdk::CaptureUsaInlineGlyphs(in,wrapper,sp,read,&mem,snapshots,nullptr,0x8266A0B8u));
  write(sp+176,2);
  // A verified caller stack and matching live Font_Main are sufficient
  // even when both the nonvolatile wrapper and BL are not materialized.
  const auto stack_only=xdk::CaptureUsaInlineGlyphs(in,0,sp,read,&mem,snapshots);
  assert(stack_only && stack_only->vertex_count==8);
  assert(stack_only->payload->bytes==in.inline_glyphs->payload->bytes);
  assert(!xdk::CaptureUsaInlineGlyphs(in,0,0,read,&mem,snapshots));
  write(sp+176,3);
  assert(!xdk::CaptureUsaInlineGlyphs(in,0,sp,read,&mem,snapshots));
  write(sp+176,2);
  assert(!xdk::CaptureUsaInlineGlyphs(foreign,0,sp,read,&mem,snapshots));
  write(allocation+12,0xff0000ff);auto next=capture();
  assert(next && next->payload!=in.inline_glyphs->payload);
  in.inline_glyphs.reset();assert(!ui::ResolveUsaInlineFontLayout(in));
  xdk::FrameCapture collector;collector.Record(in);
  collector.RecordCommand({xdk::CommandKind::Present,0x82880778});
  assert(!xdk::ValidateOriginalCommandTimeline(collector.Finish()));
  auto bad_layout=layout;bad_layout.original_font_sampler_owner_verified=false;
  Rejected([&]{(void)ui::DecodeOriginalLiveFontDraw(call,bad_layout,22,0);});
}
