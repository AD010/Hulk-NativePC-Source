#include "eor_havok_native_packfile_image.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
using namespace hulk::eor::havok;
namespace {
const char* g_havok_image_case = "startup";
#undef assert
#define assert(expression) do { \
    if (!(expression)) { \
        std::fprintf(stderr, "[HULK/HAVOK-IMAGE-ASSERT] case=%s line=%u\n", \
            g_havok_image_case, static_cast<unsigned>(__LINE__)); \
        std::abort(); \
    } \
} while (false)

template <typename F>
void RunCase(const char* name, F&& function) {
    g_havok_image_case = name;
    try {
        function();
    } catch (...) {
        std::fprintf(stderr, "[HULK/HAVOK-IMAGE-EXCEPTION] case=%s\n", name);
        throw;
    }
}
void Put32(std::vector<std::byte>& bytes,std::size_t offset,std::uint32_t value,bool be) {
    for(unsigned i=0;i<4;++i) {
        const unsigned shift=8u*(be?3u-i:i);
        bytes.at(offset+i)=std::byte((value>>shift)&0xFFu);
    }
}
std::vector<std::byte> Fixture(bool xbox) {
    constexpr std::uint32_t key=0xAABBAA11u;
    std::vector<std::byte> bytes(400);
    const std::size_t marker=xbox?29u:34u;
    constexpr std::array<unsigned char,8> magic{0x57,0xE0,0xE0,0x57,0x10,0xC0,0xC0,0x10};
    for(std::size_t i=0;i<magic.size();++i)bytes[marker+i]=std::byte{magic[i]};
    Put32(bytes,marker+8,key,xbox);Put32(bytes,marker+12,5,xbox);
    bytes[marker+16]=std::byte{4};
    bytes[marker+17]=std::byte{static_cast<unsigned char>(xbox?0:1)};
    bytes[marker+18]=std::byte{0};bytes[marker+19]=std::byte{1};
    Put32(bytes,marker+20,3,xbox);
    Put32(bytes,marker+24,1,xbox);Put32(bytes,marker+28,8,xbox);
    Put32(bytes,marker+32,0,xbox);Put32(bytes,marker+36,5,xbox);
    // Serialized class prefix: endian-aware signature, tag 9, then name.
    Put32(bytes,marker+208,0x3444D2D5u,xbox);
    bytes[marker+212]=std::byte{9};
    constexpr std::string_view type="hkpBoxShape";
    for(std::size_t i=0;i<type.size();++i)
        bytes[marker+213+i]=std::byte{static_cast<unsigned char>(type[i])};
    constexpr std::string_view version="Havok-5.1.0-r1";
    for(std::size_t i=0;i<version.size();++i)
        bytes[marker+40+i]=std::byte{static_cast<unsigned char>(version[i])};
    constexpr std::array<std::string_view,3> names{"__classnames__","__data__","__types__"};
    for(std::size_t section=0;section<names.size();++section) {
        const std::size_t p=marker+64+section*48;
        for(std::size_t i=0;i<names[section].size();++i)
            bytes[p+i]=std::byte{static_cast<unsigned char>(names[section][i])};
        bytes[p+19]=std::byte{0xFF};
        Put32(bytes,p+20,static_cast<std::uint32_t>(208u+section*16u),xbox);
    }
    const std::size_t s0=marker+64,s1=s0+48,s2=s1+48;
    // The 32-byte class-name section ends at 240; the data section follows it.
    Put32(bytes,s1+20,240,xbox);
    for(std::size_t off=24;off<=44;off+=4)Put32(bytes,s0+off,32,xbox);
    Put32(bytes,s1+24,0x40,xbox);Put32(bytes,s1+28,0x50,xbox);
    Put32(bytes,s1+32,0x60,xbox);Put32(bytes,s1+36,0x70,xbox);
    Put32(bytes,s1+40,0x70,xbox);Put32(bytes,s1+44,0x70,xbox);
    Put32(bytes,s2+20,352,xbox);
    for(std::size_t off=24;off<=44;off+=4)Put32(bytes,s2+off,0,xbox);
    const std::size_t data=marker+240;
    Put32(bytes,data+0x40,0,xbox);Put32(bytes,data+0x44,8,xbox);
    Put32(bytes,data+0x48,0xFFFFFFFFu,xbox);Put32(bytes,data+0x4C,0xFFFFFFFFu,xbox);
    Put32(bytes,data+0x50,4,xbox);Put32(bytes,data+0x54,1,xbox);
    Put32(bytes,data+0x58,8,xbox);Put32(bytes,data+0x5C,0xFFFFFFFFu,xbox);
    Put32(bytes,data+0x60,8,xbox);Put32(bytes,data+0x64,0,xbox);
    Put32(bytes,data+0x68,5,xbox);Put32(bytes,data+0x6C,0xFFFFFFFFu,xbox);
    return bytes;
}
void TestOwnedImage(bool xbox) {
    NativeHavokStore store;const auto source=Fixture(xbox);
    const Platform platform=xbox?Platform::Xbox360:Platform::PC;
    {
        auto image=store.Load(source,0xAABBAA11u,platform);
        assert(image.Header().platform==platform);
        assert(image.Header().indexed_hash==0xAABBAA11u);
        assert(image.Header().section_table[1].absolute_start==240u);
        assert(image.Header().section_table[0].absolute_start+
               image.Header().section_table[0].end==image.Header().section_table[1].absolute_start);
        assert(image.Header().section_table[1].absolute_start+
               image.Header().section_table[1].end==image.Header().section_table[2].absolute_start);
        assert(image.Root()==(ObjectRef{1,8}));
        assert(image.RootType()=="hkpBoxShape");
        assert(image.Fixups().size()==3u&&image.Objects().size()==1u);
        const auto* root=image.FindObject({1,8});
        assert(root&&root->type_name=="hkpBoxShape");
        assert(root->class_signature==0x3444D2D5u);
        assert(root->extent_verified&&root->serialized_size==0x30u);
        assert(root->original_finish);
        assert(root->original_finish->disposition==
               NativeHavokFinishDisposition::OriginalSimpleContractVerified);
        assert(root->original_finish->writes_shape_tag&&
               root->original_finish->shape_tag==6u);
        assert(image.RootExtentVerified()&&image.RootSerializedSize()==0x30u);
        const auto owned=image.SerializedBytes();
        assert(owned.size()==source.size());
        for(std::size_t i=0;i<source.size();++i)assert(owned[i]==source[i]);
        assert(image.SectionData(1).size()==0x40u);
        assert(image.ObjectData({1,8}).size()==0x30u);
        bool unknown_rejected=false;
        try{(void)image.ObjectData({1,4});}
        catch(const std::invalid_argument&){unknown_rejected=true;}
        assert(unknown_rejected);
        assert(store.GetStatistics().live_allocations==1u);
        auto moved=std::move(image);
        assert(image.SerializedBytes().empty());
        assert(moved.SerializedBytes().size()==source.size());
    }
    const auto stats=store.GetStatistics();
    assert(stats.live_allocations==0u&&stats.active_chunk_bytes==0u);
    assert(store.Collect()==stats.reserved_bytes);
    assert(store.GetStatistics().segment_count==0u);
}
void TestOriginalFinishMetadataCatalog() {
    std::size_t verified=0u;
    std::size_t pending=0u;
    for(const auto& entry:kNativeHavokOriginalFinishMetadata) {
        const auto* found=FindNativeHavokOriginalFinishMetadata(
            entry.name,entry.signature);
        assert(found==&entry);
        assert(FindNativeHavokSerializedClass(entry.name,entry.signature));
        if(entry.disposition==NativeHavokFinishDisposition::OriginalSimpleContractVerified)
            ++verified;
        else
            ++pending;
    }
    assert(kNativeHavokOriginalFinishMetadata.size()==18u);
    // Five original classes deliberately remain opaque until their complex
    // finish contracts are recovered from correctly mapped USA code.
    assert(verified==13u&&pending==5u);
    const auto* cylinder=FindNativeHavokOriginalFinishMetadata(
        "hkpCylinderShape",0x3E463C3Au);
    assert(cylinder&&cylinder->disposition==
           NativeHavokFinishDisposition::OriginalComplexContractPending);
    const auto* sphere=FindNativeHavokOriginalFinishMetadata(
        "hkpSphereShape",0x0795D9FAu);
    assert(sphere&&sphere->disposition==
           NativeHavokFinishDisposition::OriginalComplexContractPending);
    const auto* ragdoll=FindNativeHavokOriginalFinishMetadata(
        "hkpRagdollConstraintData",0x802F9DFDu);
    assert(ragdoll&&ragdoll->writes_ragdoll_finish_flag);
    assert(ragdoll->ragdoll_flag_offset==0x116u);
    assert(ragdoll->ragdoll_finished_value==0x38u);
    const auto* convex=FindNativeHavokOriginalFinishMetadata(
        "hkpConvexTransformShape",0x99DA124Bu);
    assert(convex&&convex->secondary_member_offset==20u);
    assert(!FindNativeHavokOriginalFinishMetadata(
        "hkpBoxShape",0x01020304u));
}
void TestUnknownSignatureStaysOpaque() {
    NativeHavokStore store;
    auto source=Fixture(false);
    Put32(source,34+208,0x01020304u,false);
    auto image=store.Load(source,0xAABBAA11u,Platform::PC);
    const auto* root=image.FindObject({1,8});
    assert(root&&root->class_signature==0x01020304u);
    assert(!root->extent_verified&&image.RootSerializedSize()==0u);
    assert(!root->original_finish);
    bool rejected=false;
    try{(void)image.ObjectData({1,8});}
    catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
}
void TestRejectedInputDoesNotLeak() {
    NativeHavokStore store;const auto source=Fixture(false);
    bool rejected=false;
    try{(void)store.Load(source,0xAABBAA10u,Platform::PC);}
    catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    const auto stats=store.GetStatistics();
    assert(stats.live_allocations==0u&&stats.segment_count==0u);
}
}
int main() {
    RunCase("original-finish-metadata", [] { TestOriginalFinishMetadataCatalog(); });
    RunCase("owned-pc", [] { TestOwnedImage(false); });
    RunCase("owned-xbox", [] { TestOwnedImage(true); });
    RunCase("unknown-signature", [] { TestUnknownSignatureStaysOpaque(); });
    RunCase("rejected-input", [] { TestRejectedInputDoesNotLeak(); });
    return 0;
}
