#include "eor_native_pc_texture_package.h"
#include "eor_crc32.h"
#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <span>
#include <stdexcept>
namespace hulk::eor::textures {
namespace {
constexpr std::array<std::byte,8> kPackageMagic{
 std::byte{'H'},std::byte{'U'},std::byte{'L'},std::byte{'K'},
 std::byte{'T'},std::byte{'P'},std::byte{'K'},std::byte{'1'}};
constexpr uint64_t kMaxTextureDdsBytes=256ull<<20;
constexpr uint32_t kMaxTextures=32768;
uint32_t U32(std::span<const std::byte> b,size_t p) {
 if(p>b.size()||b.size()-p<4)throw std::invalid_argument("Truncated native PC texture word");
 return uint32_t(std::to_integer<uint8_t>(b[p]))|
   (uint32_t(std::to_integer<uint8_t>(b[p+1]))<<8)|
   (uint32_t(std::to_integer<uint8_t>(b[p+2]))<<16)|
   (uint32_t(std::to_integer<uint8_t>(b[p+3]))<<24);
}
uint64_t U64(std::span<const std::byte> b,size_t p) {
 return uint64_t(U32(b,p))|(uint64_t(U32(b,p+4))<<32);
}
std::vector<std::byte> Read(std::ifstream& file,uint64_t offset,uint64_t size) {
 if(size>SIZE_MAX || offset>uint64_t(std::numeric_limits<std::streamoff>::max()) ||
    size>uint64_t(std::numeric_limits<std::streamsize>::max()))
  throw std::invalid_argument("Native PC texture package range exceeds host limits");
 std::vector<std::byte> bytes(static_cast<size_t>(size));
 file.clear();file.seekg(static_cast<std::streamoff>(offset),std::ios::beg);
 if(!file)throw std::runtime_error("Cannot seek in native PC texture package");
 file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
 if(!file || static_cast<size_t>(file.gcount())!=bytes.size())
  throw std::runtime_error("Short read from native PC texture package");
 return bytes;
}
struct Format {
 uint32_t block=1,bytes=0;
};
Format GetFormat(uint32_t dxgi) {
 switch(dxgi) {
  case 71:return {4,8};   // BC1_UNORM
  case 74:return {4,16};  // BC2_UNORM
  case 77:return {4,16};  // BC3_UNORM
  case 80:return {4,8};   // BC4_UNORM
  case 83:return {4,16};  // BC5_UNORM
  case 87:return {1,4};   // B8G8R8A8_UNORM
  case 10:return {1,8};   // R16G16B16A16_FLOAT
  case 28:return {1,1};   // R8_UNORM
  default:throw std::invalid_argument("Unsupported DXGI format in native PC texture package");
 }
}
}
NativePcDdsImage DecodeNativePcDds(uint32_t hash,std::vector<std::byte> bytes) {
 if(!hash || bytes.size()<148u || bytes.size()>kMaxTextureDdsBytes)
  throw std::invalid_argument("Native PC DDS size/hash is invalid");
 const std::span<const std::byte> b(bytes);
 if(U32(b,0)!=0x20534444u || U32(b,4)!=124u ||
    U32(b,76)!=32u || U32(b,80)!=4u || U32(b,84)!=0x30315844u)
  throw std::invalid_argument("Native PC DDS header is not a DX10 texture");
 const uint32_t flags=U32(b,8),height=U32(b,12),width=U32(b,16),
  pitch_or_linear=U32(b,20),depth=U32(b,24),mips=U32(b,28),
  caps=U32(b,108),caps2=U32(b,112);
 const uint32_t format=U32(b,128),dimension=U32(b,132),
  misc=U32(b,136),array_size=U32(b,140),misc2=U32(b,144);
 const auto layout=GetFormat(format);
 const bool cube=(misc&4u)!=0;
 for(size_t reserved=32;reserved<76;reserved+=4)
  if(U32(b,reserved))throw std::invalid_argument("Nonzero DDS reserved header word");
 if(U32(b,88)||U32(b,92)||U32(b,96)||U32(b,100)||U32(b,104)||
    U32(b,116)||U32(b,120)||U32(b,124))
  throw std::invalid_argument("Unexpected DDS pixel mask/caps reserved word");
 if((flags&0x1007u)!=0x1007u || !width || !height || width>8192u ||
    height>8192u || depth!=0u || !mips || mips>14u ||
    ((mips>1u)!=((flags&0x20000u)!=0u)) ||
    (caps&0x1000u)==0u || (caps2&~0xfe00u) ||
    (((caps&0x8u)!=0u)!=(cube || mips>1u)) ||
    (((caps&0x400000u)!=0u)!=(mips>1u)) ||
    dimension!=3u || (misc&~4u) || array_size!=1u || misc2!=0u ||
    (((flags&0x80000u)!=0u)!=(layout.block==4u)) ||
    (((flags&0x8u)!=0u)!=(layout.block==1u)))
  throw std::invalid_argument("Native PC DDS dimensions/caps/resource type invalid");
 if((cube && (width!=height || caps2!=0xfe00u)) || (!cube && caps2!=0u))
  throw std::invalid_argument("Native PC DDS cube declaration is incomplete");
 const uint32_t faces=cube?6u:1u;
 const uint64_t first_pitch=uint64_t((width+layout.block-1)/layout.block)*layout.bytes;
 const uint64_t first_size=first_pitch*((height+layout.block-1)/layout.block);
 const uint64_t expected_pitch_or_linear=layout.block==4u?first_size:first_pitch;
 if(first_size>UINT32_MAX || expected_pitch_or_linear>UINT32_MAX ||
    pitch_or_linear!=expected_pitch_or_linear)
  throw std::invalid_argument("Native PC DDS base pitch/linear size mismatch");
 NativePcDdsImage result;
 result.hash=hash;result.dxgi_format=format;result.width=width;result.height=height;
 result.mip_levels=mips;result.face_count=faces;result.bytes=std::move(bytes);
 uint64_t cursor=148u;
 result.subresources.reserve(size_t(faces)*mips);
 for(uint32_t face=0;face<faces;++face) {
  uint32_t w=width,h=height;
  for(uint32_t mip=0;mip<mips;++mip) {
   const uint64_t pitch=uint64_t((w+layout.block-1)/layout.block)*layout.bytes;
   const uint64_t size=pitch*((h+layout.block-1)/layout.block);
   if(cursor>result.bytes.size() || size>result.bytes.size()-cursor)
    throw std::invalid_argument("Native PC DDS mip bytes exceed file");
   result.subresources.push_back({face,mip,w,h,static_cast<uint32_t>(pitch),cursor,size});
   cursor+=size;
   if(w==1u && h==1u && mip+1u!=mips)
    throw std::invalid_argument("Native PC DDS has repeated terminal mip levels");
   w=std::max(1u,w/2u);h=std::max(1u,h/2u);
  }
 }
 if(cursor!=result.bytes.size())
  throw std::invalid_argument("Native PC DDS has trailing/unindexed payload bytes");
 return result;
}
NativePcTexturePackage::NativePcTexturePackage(const std::filesystem::path& package)
 :package_(package) {
 if(package_.empty() || !std::filesystem::is_regular_file(package_))
  throw std::invalid_argument("Native PC texture package is missing");
 std::error_code error;
 file_size_=std::filesystem::file_size(package_,error);
 if(error || file_size_<kNativePcTexturePackageHeaderBytes || file_size_>(8ull<<30))
  throw std::invalid_argument("Native PC texture package header/size unavailable");
 std::ifstream file(package_,std::ios::binary);
 if(!file)throw std::runtime_error("Cannot open native PC texture package");
 const auto header=Read(file,0,kNativePcTexturePackageHeaderBytes);
 if(!std::equal(kPackageMagic.begin(),kPackageMagic.end(),header.begin()) ||
    U32(header,8)!=kNativePcTexturePackageVersion ||
    U32(header,12)!=kNativePcTexturePackageHeaderBytes)
  throw std::invalid_argument("Native PC texture package magic/version mismatch");
 const uint32_t count=U32(header,16),entry_size=U32(header,20),
  directory_crc=U32(header,24),reserved=U32(header,28);
 if(!count || count>kMaxTextures ||
    entry_size!=kNativePcTexturePackageDirectoryEntryBytes || reserved)
  throw std::invalid_argument("Native PC texture package directory header invalid");
 const uint64_t directory_bytes=uint64_t(count)*entry_size;
 const uint64_t data_start=uint64_t(kNativePcTexturePackageHeaderBytes)+directory_bytes;
 if(data_start>file_size_ || data_start>SIZE_MAX)
  throw std::invalid_argument("Native PC texture directory exceeds file");
 const auto directory=Read(file,kNativePcTexturePackageHeaderBytes,directory_bytes);
 if(BufferCrc32(directory)!=directory_crc)
  throw std::invalid_argument("Native PC texture directory CRC mismatch");
 entries_.reserve(count);
 uint64_t previous_end=data_start;
 uint32_t previous_hash=0;
 for(uint32_t i=0;i<count;++i) {
  const size_t p=size_t(i)*entry_size;
  Entry e{U32(directory,p),U32(directory,p+4),U64(directory,p+8),U64(directory,p+16)};
  if(!e.hash || (i && e.hash<=previous_hash) || e.offset!=previous_end ||
     !e.size || e.size>kMaxTextureDdsBytes || e.offset>file_size_ ||
     e.size>file_size_-e.offset ||
     e.offset+e.size>uint64_t(std::numeric_limits<std::streamoff>::max()))
   throw std::invalid_argument("Native PC texture directory entry is unordered/out of bounds");
  entries_.push_back(e);previous_hash=e.hash;previous_end=e.offset+e.size;
 }
 if(previous_end!=file_size_)
  throw std::invalid_argument("Native PC texture package contains trailing/unindexed bytes");
}
bool NativePcTexturePackage::Contains(uint32_t hash) const noexcept {
 if(!hash)return false;
 const auto it=std::lower_bound(entries_.begin(),entries_.end(),hash,
   [](const Entry& e,uint32_t value){return e.hash<value;});
 return it!=entries_.end() && it->hash==hash;
}
std::optional<NativePcDdsImage> NativePcTexturePackage::Load(uint32_t hash) const {
 if(!hash)return std::nullopt;
 const auto it=std::lower_bound(entries_.begin(),entries_.end(),hash,
   [](const Entry& e,uint32_t h){return e.hash<h;});
 if(it==entries_.end() || it->hash!=hash)return std::nullopt;
 std::ifstream file(package_,std::ios::binary);
 if(!file)throw std::runtime_error("Cannot reopen native PC texture package");
 auto payload=Read(file,it->offset,it->size);
 if(BufferCrc32(payload)!=it->crc32)
  throw std::invalid_argument("Native PC texture payload CRC mismatch");
 return DecodeNativePcDds(hash,std::move(payload));
}
std::unique_ptr<NativePcTextureSource> OpenNativePcTextureSource(
    const std::filesystem::path& install_root) {
 if(install_root.empty() || !std::filesystem::is_directory(install_root))
  throw std::invalid_argument("NativePC texture install root is unavailable");
 return std::make_unique<NativePcTexturePackage>(install_root/"textures.hpk");
}

} // namespace hulk::eor::textures
