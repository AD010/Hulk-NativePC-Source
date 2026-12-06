#pragma once
#include <cstddef>
#include <string_view>

namespace hulkpc::sm3 {
struct OwnerGeneration {
    unsigned category{};
    bool redirected{};
    size_t indexBytes{},modelBytes{};
    std::wstring_view indexSha,modelSha;
};
struct OwnerAuxiliaryPin {size_t bytes{};std::wstring_view sha;};
inline constexpr OwnerAuxiliaryPin StagePairQuickData{2679904u,L"dcc6223826ea19d4662b8dbd888214dd636ae95de77bbd0e0652aa652718cffe"};
inline constexpr OwnerAuxiliaryPin StagePairHavoks{7481952u,L"8c91cc8f038f4fab2db5c0ff473a8fa458f378fa0a542ab880ea04a02391ba5c"};
inline constexpr OwnerAuxiliaryPin Destruction258QuickData{2724672u,L"3d55930d4857909e38cf96869d6272b828b4fb5c2d82868f16fb99284f022e47"};
inline constexpr OwnerAuxiliaryPin Destruction273QuickData{2734880u,L"3bfd2430ded38c4e7c4749d1f0c82326fa0971dbaa0cc9a7b8e8a7fe34ac40e4"};
inline constexpr OwnerAuxiliaryPin Destruction326QuickData{2769024u,L"61f5deffddc2feca2e30c0189bc5fde00b699721d983a7e48bc98db34f6dc0fe"};
inline constexpr OwnerAuxiliaryPin Destruction334QuickData{2773600u,L"10794981a53324b2ddea093f8c43d11c63eeedc372ce159351d34eedd73356b2"};
inline constexpr OwnerAuxiliaryPin Destruction336QuickData{2774912u,L"de33a444b5bee5da88b866ad8d7a83aafdd96e832f222af0cb0b34ce96e2fab1"};
inline constexpr OwnerAuxiliaryPin Destruction338QuickData{2776128u,L"bffc0905955765f27ba79366cc874f82ee1f78b655d964f2635a7aa0a5bcb48c"};
inline constexpr bool MatchesOwnerAuxiliary(OwnerAuxiliaryPin pin,size_t bytes,std::wstring_view sha) noexcept {
    return bytes==pin.bytes&&sha.size()==64&&sha==pin.sha;
}
// Generations 11/12/13/14/15/16/17 are explicit private direct-Data capture candidates only.
// The redirected resource bridge still accepts only the old generations.
inline constexpr bool SelectOwnerGeneration(bool redirected,bool direct,unsigned category,OwnerGeneration& out) noexcept {
    if(redirected==direct || category<8 || category>17 || (direct&&category<10) || (redirected&&category>10))return false;
    if(category==17){
        out={17,false,390096u,42945376u,
            L"236e6966b4976f92a6a0323a89f165bff6499dbfd2439292b4be2c95e2c57c3e",
            L"aaa7c4111ec5b06c45163b990d011d5aa7b29a8c8cf1013bfe407af1ea96d0ca"};
        return true;
    }
    if(category==16){
        out={16,false,390032u,42942688u,
            L"a6eb9467c92752b68c882b5ae2106b120cae45b9bf58b05a926e1b076d147bdb",
            L"32d03f5f6aaa6da922eea1dd91c46d98016ddba582191756911c38e36e226c96"};
        return true;
    }
    if(category==15){
        out={15,false,389920u,42781632u,
            L"f652309de15f7c91b731f56443625a8d06e48cd536220406e6240d3e9ea56088",
            L"2567ad93309f4e42b85ecb3c8d4092a1d56baa16f1fee0afe3831a5caf6d89d9"};
        return true;
    }
    if(category==14){
        out={14,false,389584u,42404416u,
            L"88ec0a029e3b411dcc5309ea74ec2a91b8a4ced1bf82a39df9c0b1db980bb884",
            L"fc98bc6381f3ac24a22b4c8d19aa72ae5021bebf6f24afe0ded4bdddf0f9e852"};
        return true;
    }
    if(category==13){
        out={13,false,387152u,40098976u,
            L"b723badad204d89f083ac82e4255b1da8ee4f5555615047b79ad07d7c727bf8a",
            L"1a8d1daebf66b8e2f3166d19ee3d7d5dc1e4b2992d9eb5983141e5c6346a0c6a"};
        return true;
    }
    if(category==12){
        out={12,false,386480u,39601984u,
            L"d72216c431733360ad1c99a4095ef064f9d5733d3dc400eddfbd0b32130bfb4c",
            L"e1c1191f4e4a220bda44fb61867a542348945771f88a3a665dec6902bb19e308"};
        return true;
    }
    if(category==11){
        out={11,false,383216u,37509088u,
            L"4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f",
            L"695591b897ff27df424d5259615a611ce2bee1b2e26cb8c388ff53b5642ea909"};
        return true;
    }
    const bool rigid=category==10;
    out={category,redirected,rigid?381664u:379552u,rigid?36266464u:34454944u,
        category==8?L"c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2":
        category==9?L"3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce":
                    L"a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d",
        rigid?L"9d8ff4a0ad127b29f77fa7bc94b7514e22f160550d97583451b67424f42683b8":
              L"4dd4ce01888e9d33f10de65a89333d2c472aa35760f109ff5f83c04fc563a9f1"};
    return true;
}
inline constexpr bool MatchesOwnerGeneration(const OwnerGeneration& g,size_t indexBytes,std::wstring_view indexSha,
                                               size_t modelBytes,std::wstring_view modelSha) noexcept {
    OwnerGeneration expected{};
    return SelectOwnerGeneration(g.redirected,!g.redirected,g.category,expected)&&
           g.indexBytes==expected.indexBytes&&g.modelBytes==expected.modelBytes&&
           g.indexSha==expected.indexSha&&g.modelSha==expected.modelSha&&
           indexBytes==g.indexBytes&&modelBytes==g.modelBytes&&
           indexSha==g.indexSha&&modelSha==g.modelSha;
}
struct OriginalDrawModes {
    bool capture{},replace{};
    constexpr bool Any()const noexcept{return capture||replace;}
};
// Capture has no compiled shader bank dependency. New private generations
// must never activate replacement, even if both INI switches are set.
inline constexpr OriginalDrawModes SelectOriginalDrawModes(bool requestCapture,bool requestReplace,
    bool ownerReady,bool shaderReady,unsigned directGeneration) noexcept {
    return {requestCapture&&ownerReady,requestReplace&&shaderReady&&directGeneration<11};
}
}
