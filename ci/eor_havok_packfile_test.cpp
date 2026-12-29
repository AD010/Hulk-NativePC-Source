#include "../native_port/src/eor_havok_packfile.h"
#include <cassert>
#include <stdexcept>
#include <string_view>
#include <vector>
using namespace hulk::eor::havok;
namespace {
void Put32(std::vector<std::byte>& b,size_t p,uint32_t v,bool be) {
  for(unsigned i=0;i<4;++i)
    b.at(p+i)=std::byte((v>>(8*(be?3-i:i)))&0xffu);
}
std::uint32_t ResourceHash(std::string_view name) {
  std::uint32_t crc=0xffffffffu;
  for(unsigned char value:name) {
    if(value>='a'&&value<='z')value=static_cast<unsigned char>(value-'a'+'A');
    crc^=value;
    for(unsigned bit=0;bit<8;++bit)
      crc=(crc>>1u)^((crc&1u)?0xedb88320u:0u);
  }
  return crc^0xffffffffu;
}
std::vector<std::byte> Fixture(bool xbox,uint32_t hash=0xAABBAA11u) {
  std::vector<std::byte> b(400);
  const size_t m=xbox?29:34;
  const unsigned char magic[]{0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
  for(size_t i=0;i<8;++i)b[m+i]=std::byte{magic[i]};
  Put32(b,m+8,hash,xbox);Put32(b,m+12,5,xbox);
  b[m+16]=std::byte{4};
  b[m+17]=std::byte{static_cast<unsigned char>(xbox?0:1)};
  b[m+18]=std::byte{0};b[m+19]=std::byte{1};
  Put32(b,m+20,3,xbox);
  // Root object in data, corresponding class string in classnames.
  Put32(b,m+24,1,xbox);Put32(b,m+28,8,xbox);
  Put32(b,m+32,0,xbox);Put32(b,m+36,0,xbox);
  constexpr std::string_view root_type{"hkpRigidBody"};
  for(size_t i=0;i<root_type.size();++i)
    b[m+208+i]=std::byte(static_cast<unsigned char>(root_type[i]));
  constexpr std::string_view version{"Havok-5.1.0-r1"};
  for(size_t i=0;i<version.size();++i)
    b[m+40+i]=std::byte{static_cast<unsigned char>(version[i])};
  constexpr std::string_view names[]{"__classnames__","__data__","__types__"};
  for(size_t j=0;j<3;++j) {
    const size_t at=m+64+j*48;
    b[at+19]=std::byte{0xff};
    for(size_t i=0;i<names[j].size();++i)
      b[at+i]=std::byte{static_cast<unsigned char>(names[j][i])};
    const uint32_t start=static_cast<uint32_t>(208+j*16);
    Put32(b,at+20,start,xbox);
    for(size_t k=1;k<7;++k) Put32(b,at+20+k*4,j==0?16u:0u,xbox);
  }
  // A real three-kind fixup graph in the synthetic data section.
  const size_t section=m+224;
  const size_t descriptor=m+64+48;
  Put32(b,descriptor+24,16,xbox);
  Put32(b,descriptor+28,32,xbox);
  Put32(b,descriptor+32,48,xbox);
  Put32(b,descriptor+36,64,xbox);
  Put32(b,descriptor+40,64,xbox);
  Put32(b,descriptor+44,64,xbox);
  Put32(b,m+64+48*2+20,288,xbox);
  // Local pair (0 -> 8), one sentinel.
  Put32(b,section+16,0,xbox);Put32(b,section+20,8,xbox);
  Put32(b,section+24,0xffffffffu,xbox);Put32(b,section+28,0xffffffffu,xbox);
  // Global triple (4 -> section 1:8), alignment padding.
  Put32(b,section+32,4,xbox);Put32(b,section+36,1,xbox);
  Put32(b,section+40,8,xbox);Put32(b,section+44,0xffffffffu,xbox);
  // Virtual class triple (8 -> section 0:0), alignment padding.
  Put32(b,section+48,8,xbox);Put32(b,section+52,0,xbox);
  Put32(b,section+56,0,xbox);Put32(b,section+60,0xffffffffu,xbox);
  return b;
}
// Synthetic bytes exercising the exact source-proven five-object graph.
// This is not a substitute for a full authenticated original corpus run.
std::vector<std::byte> MoppFixture(bool be,uint32_t hash) {
  constexpr std::string_view name="MOPP_FIXTURE";
  constexpr size_t m=name.size()+1+4;
  constexpr uint32_t data=1344, mesh=0x280, sub=mesh+304, loc=sub+0x1b0;
  constexpr uint32_t glob=loc+64,virt=glob+48,end=virt+64;
  std::vector<std::byte> b(m+data+end);
  const auto put=[&](size_t at,uint32_t value){Put32(b,at,value,be);};
  for(size_t i=0;i<name.size();++i)b[i]=std::byte(name[i]);
  put(m-4,data+end);
  const unsigned char magic[]{0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
  for(size_t i=0;i<8;++i)b[m+i]=std::byte(magic[i]);
  put(m+8,hash);put(m+12,5);b[m+16]=std::byte{4};
  b[m+17]=std::byte(be?0:1);b[m+19]=std::byte{1};
  put(m+20,3);put(m+24,1);put(m+36,446);
  constexpr std::string_view version="Havok-5.1.0-r1";
  for(size_t i=0;i<version.size();++i)b[m+40+i]=std::byte(version[i]);
  const auto section=[&](size_t j,std::string_view tag,std::array<uint32_t,7> words) {
    const size_t pos=m+64+48*j;
    for(size_t i=0;i<tag.size();++i)b[pos+i]=std::byte(tag[i]);
    b[pos+19]=std::byte{0xff};
    for(size_t i=0;i<words.size();++i)put(pos+20+i*4,words[i]);
  };
  section(0,"__classnames__",{208,1136,1136,1136,1136,1136,1136});
  section(1,"__data__",{data,loc,glob,virt,end,end,end});
  section(2,"__types__",{data+end,0,0,0,0,0,0});
  constexpr std::array<std::string_view,5> types{"hkpRigidBody","hkpMoppBvTreeShape",
      "hkpMoppCode","hkpStorageExtendedMeshShape",
      "hkpStorageExtendedMeshShapeMeshSubpartStorage"};
  constexpr std::array<uint32_t,5> names{446,470,500,520,560};
  constexpr std::array<uint32_t,5> roots{0,512,576,mesh,sub};
  for(size_t i=0;i<types.size();++i)
    for(size_t j=0;j<types[i].size();++j)b[m+208+names[i]+j]=std::byte(types[i][j]);
  const size_t base=m+data;
  const std::array<std::pair<uint32_t,uint32_t>,7> locals{{
    {0x260,0x270},{mesh+0x50,mesh+224},{mesh+0xc0,mesh+288},
    {sub+8,sub+80},{sub+0x20,sub+0xd0},
    {sub+0x2c,sub+0x190},{sub+0x38,sub+0x1a0}}};
  const std::array<std::pair<uint32_t,uint32_t>,4> globals{{
    {0x10,0x200},{0x210,0x240},{0x234,mesh},{mesh+288,sub}}};
  for(size_t i=0;i<locals.size();++i){
    put(base+loc+8*i,locals[i].first);put(base+loc+8*i+4,locals[i].second);
  }
  put(base+loc+56,0xffffffffu);put(base+loc+60,0xffffffffu);
  for(size_t i=0;i<globals.size();++i){
    put(base+glob+12*i,globals[i].first);put(base+glob+12*i+4,1);
    put(base+glob+12*i+8,globals[i].second);
  }
  for(size_t i=0;i<roots.size();++i){
    put(base+virt+12*i,roots[i]);put(base+virt+12*i+8,names[i]);
  }
  put(base+virt+60,0xffffffffu);
  put(base+mesh+0x54,1);put(base+mesh+0x5c,0);
  for(size_t i=0;i<64;++i)b[base+mesh+224+i]=std::byte(0x50u+i);
  b[base+mesh+224+1]=std::byte{0};
  b[base+mesh+224+0x38]=std::byte{2};
  put(base+sub+0x14,0x14151617u);
  put(base+sub+0x44,0x44454647u);
  for(size_t i=0;i<16;++i)b[base+0x250+i]=std::byte(0xa0u+i);
  put(base+0x260,0);
  put(base+0x264,13);put(base+0x268,13);
  for(size_t i=0;i<13;++i)b[base+0x270+i]=std::byte(0x90+i);
  return b;
}
template<class Fn> void MustThrow(Fn fn) {
  bool rejected=false;
  try{fn();}catch(const std::invalid_argument&){rejected=true;}
  assert(rejected);
}
} // namespace
int main() {
  for(bool xbox:{false,true}) {
    const auto plat=xbox?Platform::Xbox360:Platform::PC;
    auto b=Fixture(xbox);
    const auto parsed=Inspect(b,0xAABBAA11u,plat);
    assert(parsed.header_offset==(xbox?29u:34u));
    assert(parsed.file_version==5&&parsed.sections==3);
    assert(parsed.platform==plat&&parsed.payload_bytes==400);
    assert(parsed.section_table[0].absolute_start==208);
    assert(parsed.section_table[1].absolute_start==224);
    const auto edges=DecodeFixups(b,0xAABBAA11u,plat);
    assert(edges.size()==3);
    assert(edges[0].kind==FixupKind::Local &&
           edges[0].to_section==1 && edges[0].to_offset==8);
    assert(edges[1].kind==FixupKind::Global && edges[1].to_section==1);
    assert(edges[2].kind==FixupKind::VirtualClass && edges[2].to_section==0);
    const auto typed=DecodeTypedGraph(b,0xAABBAA11u,plat);
    assert(typed.root_name=="hkpRigidBody"&&typed.root_virtual_witness);
    assert(typed.objects.size()==1&&typed.objects.at(ObjectRef{1,8})=="hkpRigidBody");
    MustThrow([&]{(void)Inspect(b,0xAABBAA10u,plat);});
    MustThrow([&]{(void)Inspect(b,0xAABBAA11u,xbox?Platform::PC:Platform::Xbox360);});
    b[(xbox?29u:34u)+44]=std::byte{0};
    MustThrow([&]{(void)Inspect(b,0xAABBAA11u,plat);});
  }
  for(bool xbox:{false,true}) {
    const auto platform=xbox?Platform::Xbox360:Platform::PC;
    const auto hash=ResourceHash("MOPP_FIXTURE");
    const auto fixture=MoppFixture(xbox,hash);
    const auto result=DecodeOriginalMopp(fixture,hash,platform);
    assert(result.roots[2]==(ObjectRef{1,576}) && result.instructions.size()==13);
    const auto& finish=result.bv_tree_finish;
    assert(finish.shape==(ObjectRef{1,512}));
    assert(finish.code==(ObjectRef{1,576}));
    assert(finish.vector_source_section_offset==0x250u);
    assert(finish.vector_destination_section_offset==0x220u);
    assert(finish.initialized_field_20==0u);
    assert(finish.initialized_field_24==13u);
    assert(finish.reference_count==1u);
    assert(finish.shape_tag==11u);
    assert(finish.secondary_member_offset==48u);
    for(size_t i=0;i<finish.copied_vector.size();++i)
      assert(finish.copied_vector[i]==std::byte(0xa0u+i));
    const auto& mesh_finish=result.storage_mesh_finish;
    assert(mesh_finish.shape==(ObjectRef{1,0x280}));
    assert(mesh_finish.subpart_storage==(ObjectRef{1,0x3b0}));
    assert(mesh_finish.source_subpart_section_offset==0x360u);
    assert(mesh_finish.storage_section_offset==0x3b0u);
    assert(mesh_finish.target_subpart_section_offset==0x2f0u);
    assert(mesh_finish.normalized_subpart[1]==std::byte{1});
    assert(mesh_finish.source_branch_byte_01==1u);
    assert(mesh_finish.source_branch_byte_38==2u);
    assert(mesh_finish.selected_storage_member_offset==0x20u);
    assert(mesh_finish.initialized_member_04.kind==OriginalMoppFinishValueKind::SectionReference);
    assert(mesh_finish.initialized_member_04.section_offset==0x3b0u+0x190u);
    assert(mesh_finish.initialized_member_0c.kind==OriginalMoppFinishValueKind::SectionReference);
    assert(mesh_finish.initialized_member_0c.section_offset==0x3b0u+0x1a0u);
    assert(mesh_finish.initialized_member_14.kind==OriginalMoppFinishValueKind::SectionReference);
    assert(mesh_finish.initialized_member_14.section_offset==0x3b0u+0x50u);
    assert(mesh_finish.initialized_member_30.kind==OriginalMoppFinishValueKind::SectionReference);
    assert(mesh_finish.initialized_member_30.section_offset==0x3b0u+0xd0u);
    assert(mesh_finish.mesh_subpart_count==1u&&mesh_finish.shape_subpart_count==0u);
    assert(mesh_finish.reference_count==1u&&mesh_finish.shape_tag==15u);
    assert(mesh_finish.secondary_member_offset==0x10u);

    auto alternate=fixture;
    const auto alt_pack=Inspect(alternate,hash,platform);
    const auto alt_base=alt_pack.header_offset+alt_pack.section_table[1].absolute_start;
    alternate[alt_base+0x280u+224u+1u]=std::byte{2};
    alternate[alt_base+0x280u+224u+0x38u]=std::byte{1};
    const auto alt_result=DecodeOriginalMopp(alternate,hash,platform);
    assert(alt_result.storage_mesh_finish.source_branch_byte_01==2u);
    assert(alt_result.storage_mesh_finish.selected_storage_member_offset==0x14u);
    assert(alt_result.storage_mesh_finish.initialized_member_04.kind==OriginalMoppFinishValueKind::Scalar);
    assert(alt_result.storage_mesh_finish.initialized_member_04.scalar_value==0x44454647u);
    assert(alt_result.storage_mesh_finish.initialized_member_0c.kind==OriginalMoppFinishValueKind::SectionReference);
    assert(alt_result.storage_mesh_finish.initialized_member_14.kind==OriginalMoppFinishValueKind::SectionReference);
    assert(alt_result.storage_mesh_finish.initialized_member_30.kind==OriginalMoppFinishValueKind::Scalar);
    assert(alt_result.storage_mesh_finish.initialized_member_30.scalar_value==0x14151617u);
    for(size_t i=0;i<13;++i)assert(result.instructions[i]==std::byte(0x90+i));
    const auto pack=Inspect(fixture,hash,platform);
    const auto base=pack.header_offset+pack.section_table[1].absolute_start;
    auto bad=fixture;Put32(bad,base+0x264,17,xbox);
    MustThrow([&]{(void)DecodeOriginalMopp(bad,hash,platform);});
    bad=fixture;Put32(bad,base+0x260,1,xbox);
    MustThrow([&]{(void)DecodeOriginalMopp(bad,hash,platform);});
    bad=fixture;bad[0]=std::byte{'X'};
    MustThrow([&]{(void)DecodeOriginalMopp(bad,hash,platform);});
  }
  auto truncated=Fixture(true);truncated.resize(80);
  MustThrow([&]{(void)Inspect(truncated,0xAABBAA11u,Platform::Xbox360);});
}
