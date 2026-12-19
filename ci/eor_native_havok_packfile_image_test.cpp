#include "eor_havok_native_packfile_image.h"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>
using namespace hulk::eor::havok;
namespace {
void Put32(std::vector<std::byte>& bytes,std::size_t offset,std::uint32_t value,bool be){
    for(unsigned i=0;i<4;++i){
        const unsigned shift=8u*(be?3u-i:i);
        bytes.at(offset+i)=std::byte((value>>shift)&0xFFu);
    }
}
std::vector<std::byte> Fixture(bool xbox){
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
    Put32(bytes,marker+32,0,xbox);Put32(bytes,marker+36,0,xbox);
    constexpr std::string_view type="hkpRigidBody";
    for(std::size_t i=0;i<type.size();++i)
        bytes[marker+208+i]=std::byte{static_cast<unsigned char>(type[i])};
    constexpr std::string_view version="Havok-5.1.0-r1";
    for(std::size_t i=0;i<version.size();++i)
        bytes[marker+40+i]=std::byte{static_cast<unsigned char>(version[i])};
    constexpr std::array<std::string_view,3> names{
        "__classnames__","__data__","__types__"};
    for(std::size_t section=0;section<names.size();++section){
        const std::size_t p=marker+64+section*48;
        for(std::size_t i=0;i<names[section].size();++i)
            bytes[p+i]=std::byte{static_cast<unsigned char>(names[section][i])};
        bytes[p+19]=std::byte{0xFF};
        const std::uint32_t start=static_cast<std::uint32_t>(208u+section*16u);
        Put32(bytes,p+20,start,xbox);
    }
    // Original section extents: names 16 bytes, data 64 bytes, empty types.
    const std::size_t s0=marker+64,s1=s0+48,s2=s1+48;
    for(std::size_t offset=24;offset<=44;offset+=4)Put32(bytes,s0+offset,16,xbox);
    Put32(bytes,s1+24,16,xbox);Put32(bytes,s1+28,32,xbox);
    Put32(bytes,s1+32,48,xbox);Put32(bytes,s1+36,64,xbox);
    Put32(bytes,s1+40,64,xbox);Put32(bytes,s1+44,64,xbox);
    Put32(bytes,s2+20,288,xbox);
    for(std::size_t offset=24;offset<=44;offset+=4)Put32(bytes,s2+offset,0,xbox);
    const std::size_t data=marker+224;
    Put32(bytes,data+16,0,xbox);Put32(bytes,data+20,8,xbox);
    Put32(bytes,data+24,0xFFFFFFFFu,xbox);Put32(bytes,data+28,0xFFFFFFFFu,xbox);
    Put32(bytes,data+32,4,xbox);Put32(bytes,data+36,1,xbox);
    Put32(bytes,data+40,8,xbox);Put32(bytes,data+44,0xFFFFFFFFu,xbox);
    Put32(bytes,data+48,8,xbox);Put32(bytes,data+52,0,xbox);
    Put32(bytes,data+56,0,xbox);Put32(bytes,data+60,0xFFFFFFFFu,xbox);
    return bytes;
}
void TestOwnedImage(bool xbox){
    NativeHavokStore store;const auto source=Fixture(xbox);
    const Platform platform=xbox?Platform::Xbox360:Platform::PC;
    {
        auto image=store.Load(source,0xAABBAA11u,platform);
        assert(image.Header().platform==platform);
        assert(image.Header().indexed_hash==0xAABBAA11u);
        assert(image.Root()==(ObjectRef{1,8}));
        assert(image.RootType()=="hkpRigidBody");
        assert(image.Fixups().size()==3u&&image.Objects().size()==1u);
        const auto* root=image.FindObject({1,8});
        assert(root&&root->type_name=="hkpRigidBody");
        const auto owned=image.SerializedBytes();
        assert(owned.size()==source.size());
        for(std::size_t i=0;i<source.size();++i)assert(owned[i]==source[i]);
        assert(image.SectionData(1).size()==16u);
        assert(image.ObjectData({1,8}).size()==8u);
        bool unknown_rejected=false;
        try { (void)image.ObjectData({1,4}); }
        catch (const std::invalid_argument&) { unknown_rejected=true; }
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
void TestRejectedInputDoesNotLeak(){
    NativeHavokStore store;const auto source=Fixture(false);
    bool rejected=false;
    try{(void)store.Load(source,0xAABBAA10u,Platform::PC);}
    catch(const std::invalid_argument&){rejected=true;}
    assert(rejected);
    const auto stats=store.GetStatistics();
    assert(stats.live_allocations==0u&&stats.segment_count==0u);
}
}
int main(){
    TestOwnedImage(false);TestOwnedImage(true);TestRejectedInputDoesNotLeak();
    return 0;
}
