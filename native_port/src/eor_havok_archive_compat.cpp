#include "eor_havok_archive_compat.h"
#include <stdexcept>

namespace hulk::eor::havok {
namespace {
void RequireOriginal(bool ok,const char* message) {
    if(!ok)throw std::invalid_argument(message);
}
}
OriginalMoppResource ReadIndexedMopp(const Index& index,const std::filesystem::path& archive,
                                    uint32_t hash,size_t maximum_size) {
  const auto record=index.FindHash("HavokMopps",hash);
  RequireOriginal(record && !record->reserved && record->size,
      "Original MOPP resource not indexed");
  const auto plat=index.byte_order()==ByteOrder::Big?Platform::Xbox360:Platform::PC;
  return DecodeOriginalMopp(ReadResource(archive,*record,maximum_size),hash,plat);
}

TypedGraph ReadIndexedTyped(const Index& index,const std::filesystem::path& archive,
                            std::string_view category,uint32_t hash,size_t maximum_size) {
  if(category!="Havoks"&&category!="HavokMopps")
    throw std::invalid_argument("Unknown original EoR Havok resource group");
  if(category=="HavokMopps")return ReadIndexedMopp(index,archive,hash,maximum_size).graph;
  const auto record=index.FindHash(category,hash);
  if(!record || record->reserved || !record->size)
    throw std::invalid_argument("Original EoR Havok resource not indexed");
  const auto platform=index.byte_order()==ByteOrder::Big?Platform::Xbox360:Platform::PC;
  return DecodeTypedGraph(ReadResource(archive,*record,maximum_size),hash,platform);
}

Packfile ReadIndexed(const Index& index,const std::filesystem::path& archive,
                     std::string_view category,uint32_t hash,size_t maximum_size) {
  if(category!="Havoks"&&category!="HavokMopps")
    throw std::invalid_argument("Unknown original EoR Havok resource group");
  const auto record=index.FindHash(category,hash);
  if(!record || record->reserved || !record->size)
    throw std::invalid_argument("Original EoR Havok resource not indexed");
  const Platform plat=index.byte_order()==ByteOrder::Big?Platform::Xbox360:Platform::PC;
  return Inspect(ReadResource(archive,*record,maximum_size),hash,plat);
}
} // namespace hulk::eor::havok
