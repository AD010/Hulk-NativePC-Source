#include "hulk_guest_image_format.h"
#include <array>
#include <cstring>
#include <utility>

namespace hulk::xexrecomp {
namespace {
constexpr std::array<uint8_t,8> kMagic={'H','U','L','K','P','C','0','1'};
constexpr uint32_t kVersion=2u;
constexpr size_t kMaxHeader=2u<<20;
constexpr size_t kMaxImage=512u<<20;
constexpr size_t kMaxEncoded=768u<<20;
constexpr uint32_t kMaxRecords=65536u;
constexpr uint32_t kMaxImports=1u<<20;
constexpr uint32_t kMaxName=1024u;

bool ValidSha1(std::string_view value) noexcept {
  if(value.size()!=40u)return false;
  for(char c:value)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
  return true;
}
bool Contains(const xex::Image& image,uint32_t address,uint64_t bytes) noexcept {
  if(address<image.base)return false;
  const uint64_t offset=uint64_t(address)-image.base;
  return offset<=image.memory.size()&&bytes<=uint64_t(image.memory.size())-offset;
}
bool ValidString(std::string_view value) noexcept {
  return value.size()<=kMaxName && value.find('\0')==std::string_view::npos;
}
bool ValidImage(const xex::Image& image,std::string& error) {
  if(image.header.size()<0x18u||image.header.size()>kMaxHeader||
     std::memcmp(image.header.data(),"XEX2",4)!=0) {
    error="embedded image has an invalid XEX2 metadata header";return false;
  }
  if(image.memory.size()<0x40u||image.memory.size()>kMaxImage||
     image.memory[0]!='M'||image.memory[1]!='Z') {
    error="embedded image has an invalid or oversized loaded PE image";return false;
  }
  const uint64_t end=uint64_t(image.base)+image.memory.size();
  if(!image.base||end>0xFFFFFFFFull||
     image.entry<image.base||uint64_t(image.entry)>=end) {
    error="embedded USA image base, extent or entry point is invalid";return false;
  }
  if(image.pdata_size&&!Contains(image,image.pdata,image.pdata_size)) {
    error="embedded USA exception table lies outside the loaded image";return false;
  }
  if(image.tls.raw_size&&!Contains(image,image.tls.raw_data,image.tls.raw_size)) {
    error="embedded USA TLS template lies outside the loaded image";return false;
  }
  if(image.sections.size()>kMaxRecords||image.libraries.size()>4096u||
     image.import_libraries.size()>4096u||image.resources.size()>kMaxRecords) {
    error="embedded USA image metadata record count exceeds bounds";return false;
  }
  for(const auto& section:image.sections) {
    if(!ValidString(section.name)||(section.size&&!Contains(image,section.va,section.size))) {
      error="embedded USA PE section metadata is invalid";return false;
    }
  }
  for(const auto& library:image.libraries)
    if(!ValidString(library.name)) {error="embedded USA XDK library metadata is invalid";return false;}
  uint64_t import_total=0;
  for(const auto& library:image.import_libraries) {
    if(!ValidString(library.name)) {error="embedded USA import library name is invalid";return false;}
    import_total+=library.imports.size();
    if(import_total>kMaxImports) {error="embedded USA import record count exceeds bounds";return false;}
    for(const auto& item:library.imports) {
      uint32_t image_word=0;
      if(!image.Read32(item.record,image_word)) {
        error="embedded USA import record lies outside the retained XEX basefile";return false;
      }
      if(image_word!=item.source_word) {
        error="embedded USA import source word disagrees with retained XEX basefile bytes";return false;
      }
      const uint32_t record_type=item.source_word>>24;
      if(record_type>1u || uint16_t(item.source_word)!=item.ordinal ||
         (record_type==1u)!=item.function) {
        error="embedded USA import metadata lost its original XEX basefile descriptor word";return false;
      }
    }
  }
  // XEX resource-info records retain their source field semantics; the SDK
  // does not normalize these values to guest VAs, so preserve them verbatim.
  for(const auto& resource:image.resources)
    if(!ValidString(resource.name)) {
      error="embedded USA XEX resource metadata is invalid";return false;
    }
  return true;
}
struct Writer {
  std::vector<uint8_t> data;
  bool Put(const void* source,size_t bytes) {
    if(bytes>kMaxEncoded-data.size())return false;
    if(!bytes)return true;
    if(!source)return false;
    const auto* p=static_cast<const uint8_t*>(source);
    data.insert(data.end(),p,p+bytes);return true;
  }
  bool U8(uint8_t v){return Put(&v,1);}
  bool U16(uint16_t v){const uint8_t b[2]={uint8_t(v),uint8_t(v>>8)};return Put(b,2);}
  bool U32(uint32_t v){const uint8_t b[4]={uint8_t(v),uint8_t(v>>8),uint8_t(v>>16),uint8_t(v>>24)};return Put(b,4);}
  bool String(std::string_view s){return s.size()<=kMaxName&&U32(uint32_t(s.size()))&&Put(s.data(),s.size());}
  bool Blob(const std::vector<uint8_t>& b){return b.size()<=UINT32_MAX&&U32(uint32_t(b.size()))&&Put(b.data(),b.size());}
};
struct Reader {
  const uint8_t* bytes=nullptr;size_t size=0,at=0;
  bool Get(void* dst,size_t n){if(at>size||n>size-at)return false;if(n)std::memcpy(dst,bytes+at,n);at+=n;return true;}
  bool U8(uint8_t& v){return Get(&v,1);}
  bool U16(uint16_t& v){uint8_t b[2]{};if(!Get(b,2))return false;v=uint16_t(b[0])|uint16_t(b[1])<<8;return true;}
  bool U32(uint32_t& v){uint8_t b[4]{};if(!Get(b,4))return false;v=uint32_t(b[0])|uint32_t(b[1])<<8|uint32_t(b[2])<<16|uint32_t(b[3])<<24;return true;}
  bool String(std::string& s){uint32_t n=0;if(!U32(n)||n>kMaxName||n>size-at)return false;s.assign(reinterpret_cast<const char*>(bytes+at),n);at+=n;return s.find('\0')==std::string::npos;}
  bool Blob(std::vector<uint8_t>& b,size_t max){uint32_t n=0;if(!U32(n)||n>max||n>size-at)return false;b.assign(bytes+at,bytes+at+n);at+=n;return true;}
};
}
bool EncodeBuiltinGuestImage(const xex::Image& image,std::string_view sha1,std::vector<uint8_t>& encoded,std::string& error) noexcept {
  try {
    if(!ValidSha1(sha1)){error="embedded image build SHA-1 is malformed";return false;}
    if(!ValidImage(image,error))return false;
    Writer w;
    if(!w.Put(kMagic.data(),8)||!w.U32(kVersion)||!w.Put(sha1.data(),40)){error="embedded image header exceeds serialization bounds";return false;}
    const uint32_t scalar[]={image.base,image.entry,image.module_flags,image.image_flags,image.title_id,image.stack_size,image.heap_size,image.pdata,image.pdata_size,image.tls.slots,image.tls.raw_data,image.tls.data_size,image.tls.raw_size};
    for(uint32_t v:scalar)if(!w.U32(v)){error="embedded image scalar overflow";return false;}
    if(!w.Blob(image.header)||!w.Blob(image.memory)||!w.U32(uint32_t(image.sections.size()))){error="embedded image main payload exceeds serialization bounds";return false;}
    for(const auto& x:image.sections)if(!w.String(x.name)||!w.U32(x.va)||!w.U32(x.size)||!w.U32(x.flags)){error="embedded PE section serialization failed";return false;}
    if(!w.U32(uint32_t(image.libraries.size()))){error="embedded library count serialization failed";return false;}
    for(const auto& x:image.libraries)if(!w.String(x.name)||!w.U16(x.major)||!w.U16(x.minor)||!w.U16(x.build)||!w.U16(x.flags)){error="embedded XDK library serialization failed";return false;}
    if(!w.U32(uint32_t(image.import_libraries.size()))){error="embedded import-library count serialization failed";return false;}
    for(const auto& lib:image.import_libraries){
      if(!w.String(lib.name)||!w.U32(lib.version)||!w.U32(lib.min_version)||lib.imports.size()>kMaxImports||!w.U32(uint32_t(lib.imports.size()))){error="embedded import-library serialization failed";return false;}
      for(const auto& x:lib.imports)if(!w.U32(x.record)||!w.U16(x.ordinal)||!w.U8(x.function?1u:0u)||!w.U8(0)||!w.U32(x.source_word)){error="embedded import record serialization failed";return false;}
    }
    if(!w.U32(uint32_t(image.resources.size()))){error="embedded resource count serialization failed";return false;}
    for(const auto& x:image.resources)if(!w.String(x.name)||!w.U32(x.va)||!w.U32(x.size)){error="embedded resource serialization failed";return false;}
    encoded=std::move(w.data);error.clear();return true;
  } catch(...) {error="exception while serializing embedded USA image";return false;}
}
bool DecodeBuiltinGuestImage(const uint8_t* bytes,size_t size,std::string_view expected_sha1,xex::Image& image,std::string& error) noexcept {
  try {
    if(!bytes||size<52u||size>kMaxEncoded||!ValidSha1(expected_sha1)){error="embedded image resource is missing, oversized or has an invalid expected hash";return false;}
    Reader r{bytes,size,0};std::array<uint8_t,8> magic{};uint32_t version=0;std::array<char,40> sha{};
    if(!r.Get(magic.data(),8)||magic!=kMagic||!r.U32(version)||version!=kVersion||!r.Get(sha.data(),40)||!std::equal(sha.begin(),sha.end(),expected_sha1.begin())){error="embedded image format, version or USA image fingerprint mismatch";return false;}
    xex::Image next;uint32_t scalar[13]{};
    for(auto& v:scalar)if(!r.U32(v)){error="embedded image scalar header is truncated";return false;}
    next.base=scalar[0];next.entry=scalar[1];next.module_flags=scalar[2];next.image_flags=scalar[3];next.title_id=scalar[4];next.stack_size=scalar[5];next.heap_size=scalar[6];next.pdata=scalar[7];next.pdata_size=scalar[8];next.tls={scalar[9],scalar[10],scalar[11],scalar[12]};
    if(!r.Blob(next.header,kMaxHeader)||!r.Blob(next.memory,kMaxImage)){error="embedded image header or memory payload is truncated";return false;}
    uint32_t count=0;
    if(!r.U32(count)||count>kMaxRecords){error="embedded PE section count is invalid";return false;}
    next.sections.reserve(count);
    for(uint32_t i=0;i<count;++i){xex::Section x;if(!r.String(x.name)||!r.U32(x.va)||!r.U32(x.size)||!r.U32(x.flags)){error="embedded PE section record is truncated";return false;}next.sections.push_back(std::move(x));}
    if(!r.U32(count)||count>4096u){error="embedded XDK library count is invalid";return false;}
    next.libraries.reserve(count);
    for(uint32_t i=0;i<count;++i){xex::Library x;if(!r.String(x.name)||!r.U16(x.major)||!r.U16(x.minor)||!r.U16(x.build)||!r.U16(x.flags)){error="embedded XDK library record is truncated";return false;}next.libraries.push_back(std::move(x));}
    if(!r.U32(count)||count>4096u){error="embedded import-library count is invalid";return false;}
    next.import_libraries.reserve(count);uint64_t total=0;
    for(uint32_t i=0;i<count;++i){
      xex::ImportLibrary lib;uint32_t n=0;
      if(!r.String(lib.name)||!r.U32(lib.version)||!r.U32(lib.min_version)||!r.U32(n)||n>kMaxImports||total+n>kMaxImports){error="embedded import-library header is invalid";return false;}
      total+=n;lib.imports.reserve(n);
      for(uint32_t j=0;j<n;++j){xex::Import x;uint8_t function=0,reserved=0;if(!r.U32(x.record)||!r.U16(x.ordinal)||!r.U8(function)||!r.U8(reserved)||!r.U32(x.source_word)||function>1u||reserved){error="embedded XDK import record is invalid";return false;}x.function=function!=0;lib.imports.push_back(x);}
      next.import_libraries.push_back(std::move(lib));
    }
    if(!r.U32(count)||count>kMaxRecords){error="embedded resource count is invalid";return false;}
    next.resources.reserve(count);
    for(uint32_t i=0;i<count;++i){xex::Resource x;if(!r.String(x.name)||!r.U32(x.va)||!r.U32(x.size)){error="embedded XEX resource record is truncated";return false;}next.resources.push_back(std::move(x));}
    if(r.at!=r.size){error="embedded image resource has trailing or unknown data";return false;}
    if(!ValidImage(next,error))return false;
    image=std::move(next);error.clear();return true;
  } catch(...) {error="exception while decoding embedded USA image resource";return false;}
}
}
