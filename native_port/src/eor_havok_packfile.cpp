#include "eor_havok_packfile.h"
#include <array>
#include <algorithm>
#include <map>
#include <stdexcept>
#include <string_view>
namespace hulk::eor::havok {
namespace {
constexpr std::array<uint8_t,8> kMagic{0x57,0xe0,0xe0,0x57,0x10,0xc0,0xc0,0x10};
constexpr std::string_view kVersion{"Havok-5.1.0-r1"};
uint8_t U8(std::span<const std::byte> bytes,size_t p) {
  return std::to_integer<uint8_t>(bytes[p]);
}
uint32_t U32(std::span<const std::byte> bytes,size_t p,Platform plat) {
  uint32_t a=U8(bytes,p), b=U8(bytes,p+1), c=U8(bytes,p+2), d=U8(bytes,p+3);
  return plat==Platform::PC ? a|(b<<8)|(c<<16)|(d<<24) : (a<<24)|(b<<16)|(c<<8)|d;
}
} // namespace
Packfile Inspect(std::span<const std::byte> bytes,uint32_t key,Platform plat) {
  if(bytes.size()<96) throw std::invalid_argument("Havok envelope too short");
  size_t marker=bytes.size();
  for(size_t i=0;i+96<=bytes.size()&&i<256;++i) {
    bool match=true;
    for(size_t j=0;j<kMagic.size();++j)
      if(U8(bytes,i+j)!=kMagic[j]) {match=false;break;}
    if(match) {marker=i;break;}
  }
  if(marker==bytes.size()) throw std::invalid_argument("Havok magic absent in EoR resource");
  if(U32(bytes,marker+8,plat)!=key || U32(bytes,marker+12,plat)!=5 ||
     U8(bytes,marker+16)!=4 || U8(bytes,marker+17)!=(plat==Platform::PC?1:0) ||
     U8(bytes,marker+18)!=0 || U8(bytes,marker+19)!=1 ||
     U32(bytes,marker+20,plat)!=3)
    throw std::invalid_argument("Havok endian/layout/userTag/sections mismatch");
  bool version=false;
  for(size_t pos=marker+36;pos+kVersion.size()<bytes.size()&&pos<marker+80;++pos) {
    bool matches=true;
    for(size_t i=0;i<kVersion.size();++i)
      if(U8(bytes,pos+i)!=static_cast<uint8_t>(kVersion[i])) {matches=false;break;}
    if(matches && U8(bytes,pos+kVersion.size())==0) {version=true;break;}
  }
  if(!version) throw std::invalid_argument("Unsupported Havok packfile version");
  // Havok 5.1 packfiles have three native sections. Their fixup arrays
  // cannot be treated as PC pointers or MOPP programs without conversion.
  const std::string_view names[]{"__classnames__", "__data__", "__types__"};
  std::array<Section,3> table{};
  for(size_t j=0;j<3;++j) {
    const size_t p=marker+64+48*j;
    if(p+48>bytes.size()) throw std::invalid_argument("Truncated Havok section table");
    for(size_t k=0;k<20;++k) {
      // Havok 5.1 section tags occupy 20 bytes: byte 19 is 0xFF,
      // not zero padding (verified in all 3425 original packfiles).
      const uint8_t expected=k==19?0xff:
          (k<names[j].size()?static_cast<uint8_t>(names[j][k]):0);
      if(U8(bytes,p+k)!=expected)
        throw std::invalid_argument("Unexpected Havok section name");
    }
    auto& section=table[j];
    section.absolute_start=U32(bytes,p+20,plat);
    section.local_fixups=U32(bytes,p+24,plat);
    section.global_fixups=U32(bytes,p+28,plat);
    section.virtual_fixups=U32(bytes,p+32,plat);
    section.exports=U32(bytes,p+36,plat);
    section.imports=U32(bytes,p+40,plat);
    section.end=U32(bytes,p+44,plat);
    if(section.absolute_start<208 ||
       section.absolute_start>bytes.size()-marker ||
       section.end>bytes.size()-marker-section.absolute_start ||
       section.local_fixups>section.global_fixups ||
       section.global_fixups>section.virtual_fixups ||
       section.virtual_fixups>section.exports ||
       section.exports>section.imports ||
       section.imports>section.end)
      throw std::invalid_argument("Invalid Havok fixup/section offsets");
    if(j && table[j-1].absolute_start+table[j-1].end>section.absolute_start)
      throw std::invalid_argument("Overlapping Havok sections");
  }
  return {key,5,3,marker,bytes.size(),plat,table};
}
std::vector<Fixup> DecodeFixups(std::span<const std::byte> bytes,
                                uint32_t hash, Platform plat) {
  const Packfile pack=Inspect(bytes,hash,plat);
  constexpr size_t kMaxEdges=262144;
  std::vector<Fixup> result;
  for(uint32_t section=0;section<3;++section) {
    const Section& s=pack.section_table[section];
    const size_t base=pack.header_offset+s.absolute_start;
    struct Region {uint32_t from,to,step;FixupKind kind;};
    const Region regions[]{
      {s.local_fixups,s.global_fixups,8,FixupKind::Local},
      {s.global_fixups,s.virtual_fixups,12,FixupKind::Global},
      {s.virtual_fixups,s.exports,12,FixupKind::VirtualClass}
    };
    for(const Region& region:regions) {
      for(uint32_t i=region.from;i<region.to;) {
        const size_t remaining=static_cast<size_t>(region.to)-i;
        const size_t p=base+i;
        if(remaining<region.step) {
          for(size_t k=0;k<remaining;++k)
            if(U8(bytes,p+k)!=0xff)
              throw std::invalid_argument("Malformed Havok fixup array padding");
          break;
        }
        const uint32_t from=U32(bytes,p,plat);
        const uint32_t a=U32(bytes,p+4,plat);
        const uint32_t b=region.step==12?U32(bytes,p+8,plat):0;
        i+=region.step;
        if(from==0xffffffffu) {
          if(a!=0xffffffffu || (region.step==12 && b!=0xffffffffu))
            throw std::invalid_argument("Incomplete Havok fixup sentinel");
          continue;
        }
        const uint32_t dst_section=region.step==8?section:a;
        const uint32_t dst_offset=region.step==8?a:b;
        if(from>s.local_fixups || s.local_fixups-from<4 ||
           dst_section>=3 || dst_offset>=pack.section_table[dst_section].local_fixups)
          throw std::invalid_argument("Havok fixup references invalid serialized data");
        if(result.size()>=kMaxEdges)
          throw std::invalid_argument("Havok fixup edge limit exceeded");
        result.push_back({region.kind,section,from,dst_section,dst_offset});
      }
    }
  }
  return result;
}

TypedGraph DecodeTypedGraph(std::span<const std::byte> bytes,
                            uint32_t hash, Platform plat) {
  const auto pack=Inspect(bytes,hash,plat);
  const auto edges=DecodeFixups(bytes,hash,plat);
  return DecodeTypeReferences(bytes,pack,edges,plat==Platform::PC,
      [](const Fixup& f){return f.kind==FixupKind::VirtualClass;});
}

namespace {
// Original MOPP layout recovered by pc2008_mod/tools/mopp_codec.py
// from the SHA-pinned PC hkClass initializer and BOTH original corpora.
// Keep the disk layout explicitly 32-bit on the x64 host.
constexpr std::array<std::string_view,5> kMoppRoots{
  "hkpRigidBody","hkpMoppBvTreeShape","hkpMoppCode",
  "hkpStorageExtendedMeshShape","hkpStorageExtendedMeshShapeMeshSubpartStorage"};
constexpr std::array<uint32_t,5> kMoppSizes{512,64,48,224,80};
void RequireOriginal(bool ok,const char* message) {
  if(!ok)throw std::invalid_argument(message);
}
} // namespace
OriginalMoppResource DecodeOriginalMopp(std::span<const std::byte> bytes,
                                        uint32_t hash,Platform plat) {
  const auto pack=Inspect(bytes,hash,plat);
  const auto m=pack.header_offset;
  RequireOriginal(m>5 && U8(bytes,m-5)==0 && U32(bytes,m-4,plat)==bytes.size()-m,
      "Original MOPP envelope extent");
  // Exact resource CRC, no UI-name canonicalization or guessed aliases.
  uint32_t crc=0xffffffffu;
  for(size_t i=0;i<m-5;++i) {
    auto v=U8(bytes,i);
    RequireOriginal(v!=0,"Original MOPP resource name");
    if(v>='a' && v<='z')v=uint8_t(v-32u);
    crc^=v;
    for(unsigned bit=0;bit<8;++bit)crc=(crc>>1)^((crc&1u)?0xedb88320u:0u);
  }
  RequireOriginal((crc^0xffffffffu)==hash,"Original MOPP resource CRC");
  const auto& cs=pack.section_table[0];
  const auto& ds=pack.section_table[1];
  const auto& ts=pack.section_table[2];
  RequireOriginal(cs.absolute_start==208u && cs.local_fixups==1136u &&
      cs.local_fixups==cs.end && cs.global_fixups==cs.end &&
      cs.virtual_fixups==cs.end && cs.exports==cs.end && cs.imports==cs.end &&
      ds.absolute_start==cs.absolute_start+cs.end &&
      ds.global_fixups-ds.local_fixups==64u &&
      ds.virtual_fixups-ds.global_fixups==48u &&
      ds.exports-ds.virtual_fixups==64u && ds.exports==ds.end && ds.imports==ds.end &&
      uint64_t(ds.absolute_start)+ds.end==ts.absolute_start &&
      ts.end==0 && uint64_t(ts.absolute_start)==bytes.size()-m,
      "Original MOPP section layout");
  const auto edges=DecodeFixups(bytes,hash,plat);
  auto typed=DecodeTypeReferences(bytes,pack,edges,plat==Platform::PC,
      [](const Fixup& f){return f.kind==FixupKind::VirtualClass;});
  RequireOriginal(typed.root==ObjectRef{1,0} && typed.root_type==ObjectRef{0,446} &&
      typed.root_virtual_witness && typed.objects.size()==5,
      "Original MOPP root layout");
  OriginalMoppResource out;
  out.graph=std::move(typed);
  std::map<uint32_t,uint32_t> local,global;
  size_t n=0;
  for(const auto& e:edges) {
    RequireOriginal(e.from_section==1,"Original MOPP relocation section");
    if(e.kind==FixupKind::VirtualClass) {
      RequireOriginal(n<5 && e.to_section==0,"Original MOPP virtual class");
      const ObjectRef ref{1,e.from_offset};
      const auto it=out.graph.objects.find(ref);
      RequireOriginal(it!=out.graph.objects.end() && it->second==kMoppRoots[n],
          "Original MOPP virtual class order");
      RequireOriginal(uint64_t(ref.offset)+kMoppSizes[n]<=ds.local_fixups &&
          (!n || uint64_t(out.roots[n-1].offset)+kMoppSizes[n-1]<=ref.offset),
          "Original MOPP serialized object range");
      out.roots[n++]=ref;
      continue;
    }
    RequireOriginal(e.to_section==1 &&
        U32(bytes,m+ds.absolute_start+e.from_offset,plat)==0,
        "Original MOPP serialized pointer");
    auto& table=e.kind==FixupKind::Local?local:global;
    RequireOriginal(table.emplace(e.from_offset,e.to_offset).second,
        "Duplicate original MOPP pointer relocation");
  }
  RequireOriginal(n==5 && local.size()==7 && global.size()==4,
      "Original MOPP relocation count");
  for(const auto& [from,to]:local)
    RequireOriginal(!global.contains(from),"Conflicting original MOPP relocation");
  const auto mesh=out.roots[3].offset;
  const auto subpart=out.roots[4].offset;
  RequireOriginal(out.roots[0].offset==0 && out.roots[1].offset==512 &&
      out.roots[2].offset==576 && uint64_t(mesh)+304u==subpart &&
      global==std::map<uint32_t,uint32_t>{{0x10,0x200},{0x210,0x240},{0x234,mesh},{mesh+288,subpart}} &&
      local.contains(0x260) && local.at(0x260)==0x270 &&
      local.contains(mesh+0x50) && local.at(mesh+0x50)==mesh+224 &&
      local.contains(mesh+0xc0) && local.at(mesh+0xc0)==mesh+288,
      "Original MOPP relocation ownership");
  const auto base=m+ds.absolute_start;
  // Source 824D853C/40: lvx128 reads (code+16)&~15 and stvx128 writes
  // (shape+32)&~15. The packfile base is aligned by the recovered loader;
  // retain section-relative offsets and copied bytes, never guest pointers.
  const auto code_offset=global.at(0x210u);
  const auto shape_offset=out.roots[1].offset;
  RequireOriginal(code_offset==out.roots[2].offset,
      "Original MOPP finish code reference");
  const std::uint64_t source_effective=
      std::uint64_t(ds.absolute_start)+code_offset+16u;
  const std::uint64_t destination_effective=
      std::uint64_t(ds.absolute_start)+shape_offset+32u;
  const std::uint64_t source_aligned=source_effective&~std::uint64_t{15u};
  const std::uint64_t destination_aligned=
      destination_effective&~std::uint64_t{15u};
  RequireOriginal(source_aligned>=ds.absolute_start &&
      destination_aligned>=ds.absolute_start,
      "Original MOPP VMX128 alignment underflows data section");
  const std::uint64_t source_rel64=source_aligned-ds.absolute_start;
  const std::uint64_t destination_rel64=destination_aligned-ds.absolute_start;
  RequireOriginal(source_rel64<=ds.local_fixups &&
      16u<=std::uint64_t(ds.local_fixups)-source_rel64 &&
      destination_rel64<=ds.local_fixups &&
      16u<=std::uint64_t(ds.local_fixups)-destination_rel64,
      "Original MOPP VMX128 vector extent");
  RequireOriginal(shape_offset<=ds.local_fixups &&
      64u<=std::uint64_t(ds.local_fixups)-shape_offset &&
      code_offset<=ds.local_fixups &&
      40u<=std::uint64_t(ds.local_fixups)-code_offset,
      "Original MOPP finish object/code extent");
  RequireOriginal(source_rel64<=UINT32_MAX &&
      destination_rel64<=UINT32_MAX,
      "Original MOPP VMX128 section offset overflow");
  auto& finish=out.bv_tree_finish;
  finish.shape=out.roots[1];
  finish.code=out.roots[2];
  finish.vector_source_section_offset=static_cast<uint32_t>(source_rel64);
  finish.vector_destination_section_offset=static_cast<uint32_t>(destination_rel64);
  std::copy_n(bytes.begin()+static_cast<std::ptrdiff_t>(
      base+finish.vector_source_section_offset),finish.copied_vector.size(),
      finish.copied_vector.begin());
  finish.initialized_field_20=U32(bytes,base+code_offset+32u,plat);
  finish.initialized_field_24=U32(bytes,base+code_offset+36u,plat);
  // Source OriginalHavokStorageMesh510 supports one mesh subpart and no
  // shape subparts for the complete pinned USA MOPP corpus.
  // Reuse the exact root offsets parsed above. The two finish conditions
  // below have different source operands and must remain independent.
  RequireOriginal(U32(bytes,base+mesh+0x54u,plat)==1u &&
      U32(bytes,base+mesh+0x5cu,plat)==0u,
      "Original MOPP storage-mesh subpart counts");
  RequireOriginal(local.contains(mesh+0x50u) &&
      local.contains(mesh+0xc0u) && local.contains(subpart+8u) &&
      local.contains(subpart+0x38u),
      "Original MOPP storage-mesh common relocation fields");
  const auto source_subpart=local.at(mesh+0x50u);
  const auto storage_table=local.at(mesh+0xc0u);
  RequireOriginal(global.contains(storage_table),
      "Original MOPP storage-mesh global storage reference");
  const auto storage=global.at(storage_table);
  RequireOriginal(source_subpart==mesh+224u && storage==subpart &&
      local.at(subpart+8u)>subpart &&
      local.at(subpart+0x38u)>subpart,
      "Original MOPP storage-mesh common reference ownership");
  RequireOriginal(source_subpart<=ds.local_fixups &&
      64u<=uint64_t(ds.local_fixups)-source_subpart &&
      storage<=ds.local_fixups &&
      80u<=uint64_t(ds.local_fixups)-storage &&
      mesh+0x70u<=ds.local_fixups &&
      64u<=uint64_t(ds.local_fixups)-(mesh+0x70u),
      "Original MOPP storage-mesh payload extents");

  auto& mesh_finish=out.storage_mesh_finish;
  mesh_finish.shape=out.roots[3];
  mesh_finish.subpart_storage=out.roots[4];
  mesh_finish.source_subpart_section_offset=source_subpart;
  mesh_finish.storage_section_offset=storage;
  mesh_finish.target_subpart_section_offset=mesh+0x70u;
  const auto source_bytes=bytes.subspan(base+source_subpart,64u);
  std::copy(source_bytes.begin(),source_bytes.end(),
            mesh_finish.normalized_subpart.begin());
  if(mesh_finish.normalized_subpart[1]==std::byte{0})
    mesh_finish.normalized_subpart[1]=std::byte{1};
  mesh_finish.source_branch_byte_01=
      std::to_integer<std::uint8_t>(mesh_finish.normalized_subpart[1]);
  mesh_finish.source_branch_byte_38=
      std::to_integer<std::uint8_t>(mesh_finish.normalized_subpart[0x38u]);
  mesh_finish.selected_storage_member_offset=
      mesh_finish.source_branch_byte_38==1u?0x14u:0x20u;

  const auto as_reference=[](std::uint32_t section_offset) {
    return OriginalMoppFinishValue{
        OriginalMoppFinishValueKind::SectionReference,0u,section_offset};
  };
  const auto as_scalar=[](std::uint32_t value) {
    return OriginalMoppFinishValue{
        OriginalMoppFinishValueKind::Scalar,value,0u};
  };
  const auto store_bytes=bytes.subspan(base+storage,80u);

  // The source byte +1 controls target+4 independently from the +0x38
  // selector. The former chooses a relocated reference at storage+0x2c
  // or a scalar at storage+0x44.
  if(mesh_finish.source_branch_byte_01==1u) {
    RequireOriginal(local.contains(subpart+0x2cu) &&
        local.at(subpart+0x2cu)>subpart,
        "Original MOPP storage-mesh target+4 reference");
    mesh_finish.initialized_member_04=
        as_reference(local.at(subpart+0x2cu));
  } else {
    mesh_finish.initialized_member_04=
        as_scalar(U32(store_bytes,0x44u,plat));
  }

  mesh_finish.initialized_member_0c=
      as_reference(local.at(subpart+0x38u));
  mesh_finish.initialized_member_14=
      as_reference(local.at(subpart+8u));

  // The +0x38 selector chooses the scalar storage+0x14 or relocated
  // storage+0x20 reference for target+0x30.
  if(mesh_finish.source_branch_byte_38==1u) {
    mesh_finish.initialized_member_30=
        as_scalar(U32(store_bytes,0x14u,plat));
  } else {
    RequireOriginal(local.contains(subpart+0x20u) &&
        local.at(subpart+0x20u)>subpart,
        "Original MOPP storage-mesh target+0x30 reference");
    mesh_finish.initialized_member_30=
        as_reference(local.at(subpart+0x20u));
  }
  const auto count=U32(bytes,base+0x264,plat);
  // Both reflected array encodings put the element count at +4.
  // Capacity is not needed for this independent instruction span reader.
  const uint64_t end=uint64_t(0x270)+count;
  RequireOriginal(count && end<=ds.local_fixups &&
      ((end+15u)&~uint64_t{15})==mesh,"Original MOPP instruction array extent");
  const auto code=bytes.subspan(base+0x270,count);
  out.instructions.assign(code.begin(),code.end());
  return out;
}
} // namespace hulk::eor::havok
