#pragma once
#include "Sm3WorldPassNeeds.h"
#include "Sm3WorldTextureCatalog.h"
#include <string_view>
namespace hulkpc::sm3 {
// Exact DDS identities from the independent original tiled FP16 readback.
// These pins apply only to the 16 authored EXPAND light-direction maps.
// No externally supplied sign mode or arbitrary signed texture is admitted.
struct SignedWorldPin { uint32_t id; std::string_view sha; };
inline constexpr std::array<SignedWorldPin,16> SignedWorldPins{{
    {0x01d3bb97u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0x04848026u,"78634b9db1206d409080b8f150c1c485b0f0b7d50812dd5afec24e753a53d1a0"},
    {0x21753693u,"3c8e9369be215298350f94ced7e7e6cb8b530c7532b571107990cdabd84997d7"},
    {0x3f93c3f4u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0x44b89c53u,"4cb0d08f375c98792f403c1c202757aeaadd93036dac3c60387697ecb6afa594"},
    {0x641e1157u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0x7eb73b62u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0x8cf38e71u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0xa29c2282u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0xb0228190u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0xbc7ad7e5u,"4ca658979d2673b082afc14e9dbb3432abc8ce33bc4166fe11fce41d10841b46"},
    {0xc01bf23eu,"18eb8650193dee7f41e197bd6a6ad7ca13ebbd00ec8f28d44396b6a88c25d347"},
    {0xd5ef2b50u,"59bd678dc6ddfadd830bc6366ded726ec8acaae75aabd07942c8afebc7ef3c76"},
    {0xd6fd6911u,"f005d301b7c032135849ccec18ac1c326d03cb588d1794a76bd5723eff828590"},
    {0xd9b77d25u,"be04790573784d2be760426ae3b118932c52e0d08ade7c981bf6a779307bb966"},
    {0xe66c0d64u,"be915903fa4cdcbf5a64a57294f1911c503e32fcadb1ed00c101c8ac59231cc8"}
}};
inline bool IsVerifiedSignedWorldTexture(const WorldTextureRecord& r) noexcept {
    if(r.format!=113u)return false;
    const auto i=std::lower_bound(SignedWorldPins.begin(),SignedWorldPins.end(),r.id,
        [](const auto& p,uint32_t id){return p.id<id;});
    if(i==SignedWorldPins.end()||i->id!=r.id)return false;
    constexpr std::string_view hex="0123456789abcdef";
    for(size_t n=0;n<r.digest.size();++n)
        if(i->sha[n*2]!=hex[r.digest[n]>>4]||i->sha[n*2+1]!=hex[r.digest[n]&15])return false;
    std::array<WorldMip,14> layout{};
    return WorldMipLayout(r,layout);
}
// Source sign plan was checked against the original material identity.
// Signed *pixel* material slots may use the already-native FP16 payload.
// Other signed/vertex gamma routes remain explicitly unsupported.
template<class Find>
bool ValidateSignedWorldSources(const WorldMaterialWire& m,const WorldPassNeeds& needs,
        const WorldResolvedSigns& signs,const WorldExternalSigns& external,Find&& find) noexcept {
    if(signs.signedSource[0]||external.signedSource[0]||external.signedSource[1]||
       (signs.signedSource[1]&needs.externalSamplers[1])||
       (signs.signedSource[1]&~signs.occupied[1])||
       (signs.signedSource[1]&signs.gamma[1]))return false;
    uint16_t covered=0;
    for(unsigned slot=0;slot<4;++slot){
        const uint16_t mask=needs.materialSamplers[1][slot];
        const uint16_t hit=mask&signs.signedSource[1];
        if(!hit)continue;
        if(hit!=mask||!(needs.materialTextures&(1u<<slot))||(covered&hit))return false;
        const auto* record=find(m.textures[slot]);
        if(!record||record->id!=m.textures[slot]||!IsVerifiedSignedWorldTexture(*record))return false;
        covered|=hit;
    }
    return covered==signs.signedSource[1];
}
}
