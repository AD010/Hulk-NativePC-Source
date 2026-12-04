#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <cwchar>
namespace hulkpc::particles {
using Key=std::array<uint32_t,27>;
inline uint32_t Read32(const unsigned char* p) noexcept {
 uint32_t v; std::memcpy(&v,p,4); return v;
}
// Exact PC EParticleEffectType::Load 005e771c and material reader 005e742a.
// No pointer, padding, curve object or transient shader handle is hashed.
inline Key ReadKey(const unsigned char* p) noexcept {
 Key k{}; k[0]=Read32(p+0x0c)&0xff800000u;
 constexpr unsigned offsets[]={0x54,0x58,0x5c,0x60,0x64,0x68,0x6c,0x70,0x74,
  0x80,0x78,0x7c,0x14,0x18,0x1c,0x8c,0x88,0x28,0x30,0x34};
 for(unsigned i=0;i<20;++i)k[i+1]=Read32(p+offsets[i]);
 k[21]=p[0x38]!=0; k[22]=Read32(p+0x2c); k[23]=Read32(p+0x3c);
 k[24]=p[0x40]; k[25]=p[0x41]; k[26]=p[0x42];
 return k;
}
struct Route {const wchar_t* hash;uint32_t extras[3];};
inline constexpr Route routes[]={
 {L"fd24739d094eaa76071562b98dab29856985680ff4002fb1a9fe2ab9964c7041",{0x1630b6f0u,0x949db4abu,0xced6350du}},
 {L"efbee2a70178e34bcd31c28fa86906967296c10fc36a926d87537363243aa02d",{0x5dd2e8ecu,0x949db4abu,0xced6350du}},
 {L"4df32f01f930fb8d2a31937686e57e5ccfd3a2283be18e7c87f94a7e1d5e6925",{0x0u,0x0u,0x0u}},
 {L"873d1d34cb602bee1f139e7da33ad10b83bd4698bf785f53594dac0477a2e01a",{0x1630b6f0u,0x949db4abu,0xced6350du}},
 {L"a94a86d543797a19d1033aadea43dc8a10b4c0d5e7c7b8556f3dfb7ecf96e402",{0x4c7247d8u,0x0u,0x0u}},
 {L"cfb962d79acd2cddd339384c764fdaa4f1bfa1cf0613770ad9ef61b5b296ae08",{0x4c7247d8u,0x0u,0x0u}},
 {L"7939cc49e729f76393f671536114f6397a47f761153e6aee532d8cfb8d60c65f",{0x5deb3e0fu,0x0u,0x0u}},
 {L"d4a338f801e43a69c343b7f3b72f6091fd533e333eb0a5a216f037e7d420e973",{0x0u,0x0u,0x0u}},
 {L"1fe4b40fa2ec14a72bfaa30d9830f02edc1b04fb15fbd2fb471b50b8e4ec4a4c",{0x67621948u,0x0u,0x0u}},
 {L"ab458e2b7b9cb3b37515e6a322804d31087b714dbc23068b3a5472eeb7e3ca1f",{0x67621948u,0x0u,0x0u}},
 {L"7f579eed2fc0fbeeee561ceff9b62eb1b6546847b4657ea668b0227f3179d5fb",{0x1630b6f0u,0x949db4abu,0xced6350du}},
 {L"e4ba0233d0c2aebb962fde48d5632b9751d76d9245968dfaef8c9221a5273647",{0x4c7247d8u,0x0u,0x0u}}
};
inline const Route* Find(const wchar_t* hash) noexcept {
 for(const auto& r:routes)if(std::wcscmp(r.hash,hash)==0)return &r;
 return nullptr;
}
} // namespace
