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
// Direct Data installs are explicit and use only the complete Category 10
// generation. A redirected generation must never be inferred from a nearby
// sidecar or used when the redirect configuration is disabled.
inline constexpr bool SelectOwnerGeneration(bool redirected,bool direct,unsigned category,OwnerGeneration& out) noexcept {
    if(redirected==direct || (direct&&category!=10) || category<8 || category>10)return false;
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
    return g.category>=8&&g.category<=10&&indexBytes==g.indexBytes&&modelBytes==g.modelBytes&&
           indexSha==g.indexSha&&modelSha==g.modelSha&&indexSha.size()==64&&modelSha.size()==64;
}
}
