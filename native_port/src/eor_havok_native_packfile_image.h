#pragma once
#include "eor_havok_native_heap.h"
#include "eor_havok_packfile.h"
#include "eor_havok_native_class_catalog.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace hulk::eor::havok {
struct NativeHavokObjectIdentity {
    ObjectRef serialized{};
    std::string type_name;
    std::uint32_t class_signature=0;
    std::uint32_t serialized_size=0;
    bool extent_verified=false;
    // Immutable source-contract metadata only; never a native function pointer.
    const NativeHavokOriginalFinishMetadata* original_finish=nullptr;
};
// Owns an immutable original Havok 5.1 image in the native x64 heap.
// Object/fixup identities remain section-relative values. This is not a C++
// Havok object graph: it does not widen serialized pointers, fabricate vtables,
// or construct solver-visible instances.
class NativeHavokPackfileImage final {
public:
    NativeHavokPackfileImage() noexcept = default;
    ~NativeHavokPackfileImage();
    NativeHavokPackfileImage(const NativeHavokPackfileImage&) = delete;
    NativeHavokPackfileImage& operator=(const NativeHavokPackfileImage&) = delete;
    NativeHavokPackfileImage(NativeHavokPackfileImage&& other) noexcept;
    NativeHavokPackfileImage& operator=(NativeHavokPackfileImage&& other) noexcept;
    [[nodiscard]] const Packfile& Header() const noexcept { return header_; }
    [[nodiscard]] ObjectRef Root() const noexcept { return root_; }
    [[nodiscard]] std::string_view RootType() const noexcept { return root_type_; }
    [[nodiscard]] std::uint32_t RootSerializedSize() const noexcept;
    [[nodiscard]] bool RootExtentVerified() const noexcept;
    [[nodiscard]] std::span<const std::byte> SerializedBytes() const noexcept;
    [[nodiscard]] std::span<const Fixup> Fixups() const noexcept { return fixups_; }
    [[nodiscard]] std::span<const NativeHavokObjectIdentity> Objects() const noexcept { return objects_; }
    [[nodiscard]] const NativeHavokObjectIdentity* FindObject(ObjectRef reference) const noexcept;
    // Serialized data only, before the section's local fixup table.
    // This is not a native C++ class-layout view.
    [[nodiscard]] std::span<const std::byte> SectionData(std::uint32_t section) const;
    // Bytes from a typed object's start to the end of its section data.
    // Exact class extent must come from a separately verified class descriptor.
    [[nodiscard]] std::span<const std::byte> ObjectData(ObjectRef reference) const;
private:
    friend class NativeHavokStore;
    NativeHavokPackfileImage(std::shared_ptr<NativeHeap> heap, std::byte* storage,
        std::size_t size, Packfile header, std::vector<Fixup> fixups,
        std::vector<NativeHavokObjectIdentity> objects,
        ObjectRef root, std::string root_type) noexcept;
    void Release() noexcept;
    std::shared_ptr<NativeHeap> heap_;
    std::byte* storage_=nullptr;
    std::size_t size_=0;
    Packfile header_{};
    std::vector<Fixup> fixups_;
    std::vector<NativeHavokObjectIdentity> objects_;
    ObjectRef root_{};
    std::string root_type_;
};
// Shared native arena. An image retains heap ownership and may outlive store.
class NativeHavokStore final {
public:
    NativeHavokStore();
    explicit NativeHavokStore(std::shared_ptr<NativeHeap> heap);
    NativeHavokStore(const NativeHavokStore&)=delete;
    NativeHavokStore& operator=(const NativeHavokStore&)=delete;
    [[nodiscard]] NativeHavokPackfileImage Load(
        std::span<const std::byte> bytes, std::uint32_t index_hash,
        Platform platform) const;
    [[nodiscard]] std::size_t Collect() noexcept;
    [[nodiscard]] NativeHeap::Statistics GetStatistics() const noexcept;
    [[nodiscard]] std::shared_ptr<NativeHeap> SharedHeap() const noexcept { return heap_; }
private:
    std::shared_ptr<NativeHeap> heap_;
};
} // namespace hulk::eor::havok
