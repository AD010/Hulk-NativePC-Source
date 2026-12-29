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
std::uint32_t NativeHavokPackfileImage::RootSerializedSize() const noexcept {
    const auto* root=FindObject(root_);
    return root&&root->extent_verified?root->serialized_size:0u;
}
bool NativeHavokPackfileImage::RootExtentVerified() const noexcept {
    const auto* root=FindObject(root_);
    return root&&root->extent_verified;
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
    const auto* object=FindObject(reference);
    if(!object||!object->extent_verified)
        throw std::invalid_argument("Havok serialized class extent is not source-verified");
    const auto section=SectionData(reference.section);
    if(reference.offset>=section.size()||
       object->serialized_size>section.size()-reference.offset)
        throw std::out_of_range("Native Havok object extent");
    return section.subspan(reference.offset,object->serialized_size);
}
NativeHavokStore::NativeHavokStore()
    :NativeHavokStore(std::make_shared<NativeHeap>()) {}
NativeHavokStore::NativeHavokStore(std::shared_ptr<NativeHeap> heap)
    :heap_(std::move(heap)) {
    if(!heap_)throw std::invalid_argument("Native Havok store requires a native heap");
}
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
    const bool little_endian=platform==Platform::PC;
    const auto class_signature=[&](ObjectRef type)->std::uint32_t {
        if(type.section!=0u||type.offset<5u||type.section>=header.sections)
            return 0u;
        const Section& section=header.section_table[type.section];
        if(type.offset>=section.local_fixups||header.header_offset>bytes.size()||
           section.absolute_start>bytes.size()-header.header_offset)
            return 0u;
        const std::size_t base=header.header_offset+section.absolute_start;
        if(section.local_fixups>bytes.size()-base||
           type.offset>bytes.size()-base)
            return 0u;
        const std::size_t at=base+type.offset;
        if(at>bytes.size()||at<5u||bytes[at-1u]!=std::byte{9})
            return 0u;
        const std::size_t sig_at=at-5u;
        if(bytes.size()-sig_at<4u)return 0u;
        std::uint32_t value=0;
        if(little_endian) {
            for(unsigned i=0;i<4u;++i)
                value|=std::to_integer<std::uint32_t>(bytes[sig_at+i])<<(8u*i);
        } else {
            for(unsigned i=0;i<4u;++i)
                value=(value<<8u)|std::to_integer<std::uint32_t>(bytes[sig_at+i]);
        }
        return value;
    };
    std::map<ObjectRef,ObjectRef> object_types;
    for(const auto& edge:fixups)if(edge.kind==FixupKind::VirtualClass) {
        const ObjectRef object{edge.from_section,edge.from_offset};
        const ObjectRef type{edge.to_section,edge.to_offset};
        if(!object_types.emplace(object,type).second)
            throw std::invalid_argument("Duplicate Havok virtual-class owner");
    }
    std::vector<NativeHavokObjectIdentity> objects;
    objects.reserve(graph.objects.size());
    for(const auto& [reference,type]:graph.objects) {
        const auto owner=object_types.find(reference);
        if(owner==object_types.end()||owner->second.section!=0u)
            throw std::invalid_argument("Havok object class edge is missing");
        NativeHavokObjectIdentity object{};
        object.serialized=reference;
        object.type_name=type;
        object.class_signature=class_signature(owner->second);
        object.original_finish=FindNativeHavokOriginalFinishMetadata(
            object.type_name,object.class_signature);
        if(const auto* descriptor=FindNativeHavokSerializedClass(
               object.type_name,object.class_signature)) {
            if(reference.section>=header.sections)
                throw std::invalid_argument("Havok object section is invalid");
            const Section& section=header.section_table[reference.section];
            if(reference.offset>section.local_fixups||
               descriptor->serialized_size>section.local_fixups-reference.offset)
                throw std::invalid_argument("Havok object extent exceeds section data");
            object.serialized_size=descriptor->serialized_size;
            object.extent_verified=true;
        }
        objects.push_back(std::move(object));
    }
    // Object map order is section then offset. Only exact class/signature
    // matches enter the overlap check; unresolved classes remain opaque.
    std::uint32_t prior_section=UINT32_MAX;
    std::uint64_t prior_end=0;
    bool prior_verified=false;
    for(const auto& object:objects) {
        if(object.serialized.section!=prior_section) {
            prior_section=object.serialized.section;
            prior_end=0;
            prior_verified=false;
        }
        if(!object.extent_verified)continue;
        if(prior_verified&&object.serialized.offset<prior_end)
            throw std::invalid_argument("Overlapping verified Havok object extents");
        prior_end=std::uint64_t(object.serialized.offset)+object.serialized_size;
        prior_verified=true;
    }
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
