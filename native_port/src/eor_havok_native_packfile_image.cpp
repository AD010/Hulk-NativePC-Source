#include "eor_havok_native_packfile_image.h"
#include <algorithm>
#include <cstring>
#include <new>
#include <stdexcept>
#include <utility>
namespace hulk::eor::havok {
NativeHavokPackfileImage::NativeHavokPackfileImage(
    std::shared_ptr<NativeHeap> heap,std::byte* storage,std::size_t size,
    Packfile header,std::vector<Fixup> fixups,
    std::vector<NativeHavokObjectIdentity> objects,
    ObjectRef root,std::string root_type) noexcept
    :heap_(std::move(heap)),storage_(storage),size_(size),
     header_(std::move(header)),fixups_(std::move(fixups)),
     objects_(std::move(objects)),root_(root),root_type_(std::move(root_type)) {}
NativeHavokPackfileImage::~NativeHavokPackfileImage(){Release();}
NativeHavokPackfileImage::NativeHavokPackfileImage(
    NativeHavokPackfileImage&& other) noexcept
    :heap_(std::move(other.heap_)),storage_(std::exchange(other.storage_,nullptr)),
     size_(std::exchange(other.size_,0)),header_(std::move(other.header_)),
     fixups_(std::move(other.fixups_)),objects_(std::move(other.objects_)),
     root_(std::exchange(other.root_,ObjectRef{})),root_type_(std::move(other.root_type_)) {}
NativeHavokPackfileImage& NativeHavokPackfileImage::operator=(
    NativeHavokPackfileImage&& other) noexcept {
    if(this==&other)return *this;
    Release();
    heap_=std::move(other.heap_);
    storage_=std::exchange(other.storage_,nullptr);
    size_=std::exchange(other.size_,0);
    header_=std::move(other.header_);
    fixups_=std::move(other.fixups_);
    objects_=std::move(other.objects_);
    root_=std::exchange(other.root_,ObjectRef{});
    root_type_=std::move(other.root_type_);
    return *this;
}
void NativeHavokPackfileImage::Release() noexcept {
    if(heap_&&storage_)(void)heap_->Free(storage_);
    storage_=nullptr;size_=0;heap_.reset();
}
std::span<const std::byte> NativeHavokPackfileImage::SerializedBytes() const noexcept {
    if(!storage_||!size_)return {};
    return {storage_,size_};
}
const NativeHavokObjectIdentity* NativeHavokPackfileImage::FindObject(
    ObjectRef reference) const noexcept {
    const auto it=std::lower_bound(objects_.begin(),objects_.end(),reference,
        [](const NativeHavokObjectIdentity& object,ObjectRef value){
            return object.serialized<value;
        });
    return it!=objects_.end()&&it->serialized==reference?&*it:nullptr;
}
std::span<const std::byte> NativeHavokPackfileImage::SectionData(
    std::uint32_t section) const {
    if(!storage_||section>=header_.sections||section>=header_.section_table.size())
        throw std::out_of_range("Native Havok section index");
    const Section& descriptor=header_.section_table[section];
    if(header_.header_offset>size_||
       descriptor.absolute_start>size_-header_.header_offset||
       descriptor.local_fixups>size_-header_.header_offset-descriptor.absolute_start)
        throw std::runtime_error("Native Havok section data extent changed");
    return {storage_+header_.header_offset+descriptor.absolute_start,
            descriptor.local_fixups};
}
std::span<const std::byte> NativeHavokPackfileImage::ObjectData(
    ObjectRef reference) const {
    if(!FindObject(reference))
        throw std::invalid_argument("Unknown native Havok object identity");
    const auto section=SectionData(reference.section);
    if(reference.offset>=section.size())
        throw std::out_of_range("Native Havok object offset");
    return section.subspan(reference.offset);
}
NativeHavokStore::NativeHavokStore():heap_(std::make_shared<NativeHeap>()) {}
NativeHavokPackfileImage NativeHavokStore::Load(
    std::span<const std::byte> bytes,std::uint32_t index_hash,Platform platform) const {
    if(!heap_||bytes.empty())throw std::invalid_argument("Empty native Havok resource");
    // Complete the existing source validation before allocating or publishing.
    const Packfile header=Inspect(bytes,index_hash,platform);
    auto fixups=DecodeFixups(bytes,index_hash,platform);
    TypedGraph graph=DecodeTypeReferences(bytes,header,fixups,
        platform==Platform::PC,
        [](const Fixup& fixup){return fixup.kind==FixupKind::VirtualClass;});
    if(!graph.root_virtual_witness||graph.objects.empty()||
       !graph.objects.contains(graph.root))
        throw std::invalid_argument("Native Havok root lacks a virtual-class witness");
    std::vector<NativeHavokObjectIdentity> objects;
    objects.reserve(graph.objects.size());
    for(const auto& [reference,type]:graph.objects)
        objects.push_back({reference,type});
    auto* storage=static_cast<std::byte*>(heap_->Allocate(bytes.size()));
    if(!storage)throw std::bad_alloc();
    std::memcpy(storage,bytes.data(),bytes.size());
    return NativeHavokPackfileImage(heap_,storage,bytes.size(),header,
        std::move(fixups),std::move(objects),graph.root,std::move(graph.root_name));
}
std::size_t NativeHavokStore::Collect() noexcept {
    return heap_?heap_->Collect():0;
}
NativeHeap::Statistics NativeHavokStore::GetStatistics() const noexcept {
    return heap_?heap_->GetStatistics():NativeHeap::Statistics{};
}
} // namespace hulk::eor::havok
