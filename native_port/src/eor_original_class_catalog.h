#pragma once
#include "eor_class_registry.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>
#include <vector>
namespace hulk::eor::reflection {
struct OriginalClassSourceRecord {
 std::uint32_t factory_callsite=0,metadata_address=0;
 std::array<std::uint32_t,3> callback_tokens{};
 std::uint16_t registration_word=0;
 std::uint32_t name_address=0,name_hash=0,parent_metadata_address=0;
 std::string_view name;
};
struct OriginalClassNode {OriginalClassSourceRecord source;std::size_t parent_index;};
class OriginalClassCatalog final {
 public:
 // No embedded USA census is admitted; callers must supply source-validated rows.
 explicit OriginalClassCatalog(std::span<const OriginalClassSourceRecord>);
 OriginalClassCatalog(const OriginalClassCatalog&)=delete;
 OriginalClassCatalog& operator=(const OriginalClassCatalog&)=delete;
 OriginalClassCatalog(OriginalClassCatalog&&) noexcept=default;
 OriginalClassCatalog& operator=(OriginalClassCatalog&&) noexcept=default;
 [[nodiscard]] std::size_t Count()const noexcept{return nodes_.size();}
 [[nodiscard]] const OriginalClassNode* FindByNameHash(std::uint32_t)const noexcept;
 [[nodiscard]] const OriginalClassNode* FindByName(std::string_view)const noexcept;
 [[nodiscard]] const OriginalClassNode* FindByMetadataAddress(std::uint32_t)const noexcept;
 [[nodiscard]] const OriginalClassNode* Parent(const OriginalClassNode&)const noexcept;
 [[nodiscard]] const OriginalClassNode* Root()const noexcept;
 [[nodiscard]] bool IsA(std::uint32_t,std::uint32_t)const noexcept;
 [[nodiscard]] std::span<const OriginalClassNode> Nodes()const noexcept{return nodes_;}
 private:
 std::vector<OriginalClassNode> nodes_;
 std::vector<std::pair<std::uint32_t,std::size_t>> by_name_hash_,by_metadata_;
 std::size_t root_index_=static_cast<std::size_t>(-1);
};
}
