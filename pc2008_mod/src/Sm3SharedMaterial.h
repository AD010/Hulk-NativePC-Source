#pragma once
#include "Sm3OriginalGlobal.h"
#include "Sm3PcDescriptorLayout.h"
#include <string_view>

namespace hulkpc::sm3 {
// Exact common passes from pinned PC SHADEREF and original Xbox bank.
// Their source binding runs never reference group 2 (lighting).
struct SharedPass {
 uint32_t effect,ordinal,techniqueCrc,passes,slots,floats;
 std::string_view schema,vs,ps;
};
inline constexpr std::array<SharedPass,8> SharedPasses{{
 {0x01e1c422,0,0x734a1f4a,3,4,1,"bf6e670081e5ae0ebf772b34cc8627b3e6b74624ac7f3cfb5bd8f4419844fcab","ced6267847dd3a6c6924b74322de93fdeb25548ec8046b8f11c7d7a8e38b8516","e6766a6582e84849edd38debf76b391bc953ff8ec758df5920ac527093fcb7a4"},
 {0x01e1c422,1,0x9c4b00d2,3,4,1,"bf6e670081e5ae0ebf772b34cc8627b3e6b74624ac7f3cfb5bd8f4419844fcab","ced6267847dd3a6c6924b74322de93fdeb25548ec8046b8f11c7d7a8e38b8516","0b5df938d212fc20528ef8a654a30e5dc6616e234626f1a4b10b643a5b6b5a8b"},
 {0x01e1c422,2,0x009b9e15,3,4,1,"bf6e670081e5ae0ebf772b34cc8627b3e6b74624ac7f3cfb5bd8f4419844fcab","ced6267847dd3a6c6924b74322de93fdeb25548ec8046b8f11c7d7a8e38b8516","e6766a6582e84849edd38debf76b391bc953ff8ec758df5920ac527093fcb7a4"},
 {0x1fa58ae4,0,0x1f1a625a,1,3,0,"e8773eec93ec9d772969b19e5ea9e37c74429ccc9b626d65be70d35fa3dc66c0","dc36fe6f0b54be5625abea6feeef273096f1dd89ce23908dffab9138109993cb","0d0a9feabc13826421a379048ab397326fe7f8c5b9828f8713c65cd6ff3e3544"},
 {0x37aa3dd0,0,0x5909056e,1,1,1,"15b5d6c70d27f6673a60f0a5af8d0a9c7a0daea7ae4693fd5d398521792414a6","03b4f617f9af1c1f98d9b47c432ad64b744ffa784f3c89f1c443b2dec7e40b5d","9fb5c13d7bbf61c7965ab8fc31f259838cbb89fd9806532ed0167324f55b6ce8"},
 {0x4fd7b844,0,0x1f1a625a,1,1,1,"687cc8021741aee49a0d9ccfbf7605b6db501d6e8b35900d35416a537d9cba41","03b4f617f9af1c1f98d9b47c432ad64b744ffa784f3c89f1c443b2dec7e40b5d","8f68f0524742d1a07dcf7aa8ed4f029d40aa36219db4b07f51d148dba40b2032"},
 {0x9da7a534,0,0x1f1a625a,1,2,1,"731bc7250388ff9e8c0fa6ec7a624f97399bd9b82285df076166f174be9cf108","dc36fe6f0b54be5625abea6feeef273096f1dd89ce23908dffab9138109993cb","23a115b4b170b491240e2bff65f501b3d0f4632e58118140ba4b4a1022012852"},
 {0xe601e566,0,0x1f1a625a,1,3,2,"f7de9871557816b0ecc6cbd35ce7bdbff72b4284d688bfcc7eae567a29ba3139","9fbf5ecc75924160204d24fb0ebe9811f435af7a27131c9808c6da8a1240d655","25a7c75540ca1f02303b9d251dcc8b9fdeec89a8fe461a9d981081edac6380ab"}
}};
inline constexpr std::array<uint8_t,23> SharedPassSelect{{0x55,0x8b,0xec,0x51,0x51,0x8b,0x45,0x08,0x53,0x48,0x56,0x8b,0xf1,0x89,0x86,0xc8,0x02,0x00,0x00,0x6b,0xc0,0x5c,0x03}};
inline constexpr std::array<uint8_t,27> SharedPassDeserialize{{0x56,0x8b,0x74,0x24,0x0c,0x57,0x8b,0x7c,0x24,0x0c,0x56,0x57,0xe8,0x94,0x8d,0x05,0x00,0x8d,0x46,0x4c,0x50,0x57,0xe8,0xf3,0xcb,0xfd,0xff}};
inline constexpr std::array<uint8_t,18> SharedMaterialCall{{0x8b,0x4c,0x24,0x08,0x8b,0x01,0xff,0x50,0x30,0x8b,0x4e,0x30,0x50,0xe8,0x00,0xdc,0xfd,0xff}};
inline const SharedPass* FindSharedPass(uint32_t effect,uint32_t ordinal)noexcept{
 for(const auto& p:SharedPasses)if(p.effect==effect&&p.ordinal==ordinal)return &p;
 return nullptr;
}
struct SharedMaterialSnapshot {
 std::array<RawMaterialSlot,4> slots{};
 std::array<uint8_t,4> floatValid{},textureValid{};
 uint32_t count{};
 MaterialBlock Floats()const noexcept{return {std::span<const RawMaterialSlot>(slots).first(count),std::span<const uint8_t>(floatValid).first(count)};}
};
// Caller must supply the original active effect and material wrapper from
// the same engine draw, on its render thread. No hook is installed here.
template<class Reader,class SchemaCheck>
bool ReadSharedMaterial(Reader&& read,SchemaCheck&& schema,const SharedPass& pass,uint32_t effectObject,uint32_t wrapper,SharedMaterialSnapshot& out){
 auto known=FindSharedPass(pass.effect,pass.ordinal);if(!known||known!=&pass)return false;
 auto at=[&](uint32_t base,uint32_t off,void* dst,size_t n){
  return base>=0x10000&&n&&off<=(std::numeric_limits<uint32_t>::max)()-base&&n-1<=(std::numeric_limits<uint32_t>::max)()-base-off&&read(base+off,dst,n);
 };
 auto check=[&](uint32_t a,const auto& e){auto b=e;return at(a,0,b.data(),b.size())&&b==e;};
 if(!check(0x5a3bcf,SharedPassSelect)||!check(0x5a384b,SharedPassDeserialize)||!check(0x5c6428,SharedMaterialCall)||!check(0x5a403a,OriginalParameterWrapper))return false;
 uint32_t ordinal=0,techniques=0,descriptors=0;
 std::array<uint8_t,4> counts{};std::array<uint32_t,3> w{};
 if(!at(effectObject,0x240,counts.data(),counts.size())||counts!=std::array<uint8_t,4>{uint8_t(pass.passes),uint8_t(pass.passes),uint8_t(pass.passes),3}||
    !at(effectObject,0x2c8,&ordinal,4)||ordinal!=pass.ordinal||!at(effectObject,0x250,&techniques,4)||!at(effectObject,0x274,&descriptors,4)||
    !at(wrapper,0,w.data(),12)||descriptors>(std::numeric_limits<uint32_t>::max)()-0x24||w[0]!=descriptors+0x24)return false;
 uint32_t crc=0;std::array<uint8_t,3> indices{};
 if(!at(techniques,0x5c*ordinal+0x4c,&crc,4)||crc!=pass.techniqueCrc||
    !at(techniques,0x5c*ordinal+0x54,indices.data(),3)||indices!=std::array<uint8_t,3>{uint8_t(ordinal),uint8_t(ordinal),uint8_t(ordinal)})return false;
 std::array<uint8_t,36> desc{};
 if(!at(w[0],0,desc.data(),36))return false;
 auto le=[](const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
 const unsigned n=desc[4]|unsigned(desc[5])<<8;
 if(le(desc.data())!=1||n!=pass.slots||unsigned(desc[6]|unsigned(desc[7])<<8)!=16*pass.slots||pass.slots>4)return false;
 const auto wire=PcDescriptorToWire(std::span<const uint8_t,28>(desc.data(),28));
 std::array<uint8_t,60> source{};std::memcpy(source.data(),wire.data(),wire.size());
 if(!at(le(desc.data()+28),0,source.data()+28,4*n)||!at(le(desc.data()+32),0,source.data()+28+4*n,4*n)||
    !schema(std::span<const uint8_t>(source).first(28+8*n),pass.schema))return false;
 SharedMaterialSnapshot candidate;candidate.count=pass.slots;
 if(!at(w[2],0,candidate.slots.data(),16*pass.slots))return false;
 uint32_t after=0;std::array<uint32_t,3> w2{};
 if(!at(effectObject,0x2c8,&after,4)||after!=ordinal||!at(wrapper,0,w2.data(),12)||w!=w2)return false;
 for(unsigned i=0;i<pass.slots;++i)(i<pass.floats?candidate.floatValid:candidate.textureValid)[i]=1;
 out=candidate;return true;
}
}
