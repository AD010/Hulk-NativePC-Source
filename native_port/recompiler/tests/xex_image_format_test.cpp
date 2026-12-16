#include "hulk_guest_image_format.h"
#include <cassert>
#include <cstring>
#include <string>
#include <vector>

namespace {
xex::Image Sample() {
  xex::Image image;
  image.header.resize(0x40,0);std::memcpy(image.header.data(),"XEX2",4);
  image.memory.resize(0x1000,0);image.memory[0]='M';image.memory[1]='Z';
  image.base=0x82000000u;image.entry=image.base+0x100u;
  image.module_flags=0x1234u;image.image_flags=0x5678u;
  image.title_id=0x5841093fu;image.stack_size=0x100000u;image.heap_size=0x200000u;
  image.pdata=image.base+0x400u;image.pdata_size=16u;
  image.tls={2u,image.base+0x500u,24u,16u};
  image.sections.push_back({".text",image.base+0x100u,0x100u,0x60000020u});
  image.libraries.push_back({"xbdm",2u,0u,1u,0u});
  xex::ImportLibrary imports;imports.name="xboxkrnl.exe";imports.version=0x6534u;imports.min_version=0x6534u;
  imports.imports.push_back({image.base+0x200u,0x123u,true});
  imports.imports.push_back({image.base+0x204u,0x124u,false});
  image.import_libraries.push_back(imports);
  image.resources.push_back({"$xtimage",0x400u,0x40u});
  return image;
}
}
int main() {
  const std::string sha(40,'a');std::string error;
  auto source=Sample();std::vector<uint8_t> encoded;
  assert(hulk::xexrecomp::EncodeBuiltinGuestImage(source,sha,encoded,error));
  xex::Image decoded;
  assert(hulk::xexrecomp::DecodeBuiltinGuestImage(encoded.data(),encoded.size(),sha,decoded,error));
  assert(decoded.header==source.header&&decoded.memory==source.memory);
  assert(decoded.base==source.base&&decoded.entry==source.entry&&decoded.title_id==source.title_id);
  assert(decoded.tls.raw_data==source.tls.raw_data&&decoded.pdata_size==source.pdata_size);
  assert(decoded.sections.size()==1&&decoded.sections[0].name==".text");
  assert(decoded.libraries.size()==1&&decoded.libraries[0].name=="xbdm");
  assert(decoded.import_libraries.size()==1&&decoded.import_libraries[0].imports.size()==2);
  assert(decoded.resources.size()==1&&decoded.resources[0].name=="$xtimage");

  auto truncated=encoded;truncated.pop_back();
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(truncated.data(),truncated.size(),sha,decoded,error));
  auto wrong_hash=sha;wrong_hash[0]='b';
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(encoded.data(),encoded.size(),wrong_hash,decoded,error));
  auto trailing=encoded;trailing.push_back(0);
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(trailing.data(),trailing.size(),sha,decoded,error));
  auto bad_version=encoded;bad_version[8]=2;
  assert(!hulk::xexrecomp::DecodeBuiltinGuestImage(bad_version.data(),bad_version.size(),sha,decoded,error));
  auto bad_source=Sample();bad_source.sections[0].va=0x81000000u;
  assert(!hulk::xexrecomp::EncodeBuiltinGuestImage(bad_source,sha,encoded,error));
  assert(!hulk::xexrecomp::EncodeBuiltinGuestImage(source,"not-a-sha1",encoded,error));
  return 0;
}
