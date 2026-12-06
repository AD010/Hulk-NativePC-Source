#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

namespace hulkpc::sm3 {
inline constexpr size_t OriginalMeshCrosswalkBytes=16+243*56;
inline constexpr wchar_t OriginalMeshCrosswalkSha[]=L"a139db0617ec7666362677b72cf8cc5e3f94126478f0aa5df14f1044d0e65599";
inline constexpr size_t ExpandedMeshCrosswalkBytes=16+657*56;
inline constexpr wchar_t ExpandedMeshCrosswalkSha[]=L"a7099b37c11f6a31d85129a9ab8e8adc1849ebf564ad00c64474106113a572f3";
inline constexpr size_t StagePairMeshCrosswalkBytes=16+836*56;
inline constexpr wchar_t StagePairMeshCrosswalkSha[]=L"593b5612c8d029a2c54bc3e55b176758f9a99dd9b79163120cb7c53d73c14ce0";
inline constexpr size_t Destruction258MeshCrosswalkBytes=16+1264*56;
inline constexpr wchar_t Destruction258MeshCrosswalkSha[]=L"cdd250690d2a33e43e8f3e4198c0243e0cd66f9c3470df08a47638d3325fd9ee";
inline constexpr size_t Destruction273MeshCrosswalkBytes=16+1331*56;
inline constexpr wchar_t Destruction273MeshCrosswalkSha[]=L"47245061aeab6d1c675e3f0485dea1ba0505b25256e929227f01545aa359f2f1";
inline constexpr size_t Destruction326MeshCrosswalkBytes=16+1643*56;
inline constexpr wchar_t Destruction326MeshCrosswalkSha[]=L"e5caf653c4177649e389ff09b9d40760d5b829b7170e1ad719fc82ece21c01c7";
inline constexpr size_t Destruction334MeshCrosswalkBytes=16+1756*56;
inline constexpr wchar_t Destruction334MeshCrosswalkSha[]=L"2a3b290d46bdd228d821c36aad766349eb90c8e27e3f3398b15900fca1f871ba";
inline constexpr size_t Destruction336MeshCrosswalkBytes=16+1762*56;
inline constexpr wchar_t Destruction336MeshCrosswalkSha[]=L"fbd0156b0020c2ba9fa9eb76da5342c463c35503290bc247514e4b3ba2526dfa";
inline constexpr size_t Destruction338MeshCrosswalkBytes=16+1763*56;
inline constexpr wchar_t Destruction338MeshCrosswalkSha[]=L"be2e998a0b9e5005cfed64dc74ae3a453426ae8e87fd6994ee5455f372040455";
struct OriginalMeshPair {
    uint32_t model{},pcOrdinal{},xboxOrdinal{},nameHash{},pcKey{},xboxKey{},pcClass{},xboxClass{},
             pcGroup{},pcMesh{},xboxGroup{},xboxMesh{},vertices{},triangles{};
    auto Key()const noexcept{return std::tuple{model,pcGroup,pcMesh};}
    bool operator==(const OriginalMeshPair&)const noexcept=default;
};
// Versions 4 through 10 are separately authenticated private candidates, not Category 10.
// Decoding a table does not authorize live resource generation or replacement.
template<class SourceCheck>
bool DecodeMeshOwnerTable(std::span<const uint8_t> b,unsigned version,SourceCheck&& sourceCheck,
                          std::vector<OriginalMeshPair>& out){
    auto u=[](const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;};
    if(version!=2&&version!=3&&version!=4&&version!=5&&version!=6&&version!=7&&version!=8&&version!=9&&version!=10)return false;
    const unsigned count=version==10?1763:version==9?1762:version==8?1756:version==7?1643:version==6?1331:version==5?1264:version==4?836:version==3?657:243;
    const char* magic=version==10?"HSM3OW10":version==9?"HSM3OWN9":version==8?"HSM3OWN8":version==7?"HSM3OWN7":version==6?"HSM3OWN6":version==5?"HSM3OWN5":version==4?"HSM3OWN4":version==3?"HSM3OWN3":"HSM3OWN2";
    if(b.size()!=16+size_t(count)*56||std::memcmp(b.data(),magic,8)||
       u(b.data()+8)!=version||u(b.data()+12)!=count)return false;
    std::vector<OriginalMeshPair> rows;rows.reserve(count);
    for(size_t at=16;at<b.size();at+=56){
        const auto* p=b.data()+at;
        OriginalMeshPair r{u(p),u(p+4),u(p+8),u(p+12),u(p+16),u(p+20),u(p+24),u(p+28),
            u(p+32),u(p+36),u(p+40),u(p+44),u(p+48),u(p+52)};
        if(!r.model||r.pcOrdinal>=1024||r.xboxOrdinal>=1024||!r.nameHash||!r.pcKey||!r.xboxKey||
           !r.pcClass||!r.xboxClass||r.pcGroup>=10000||r.pcMesh>=10000||r.xboxGroup>=10000||
           r.xboxMesh>=10000||r.vertices<3||r.vertices>65535||!r.triangles||r.triangles>65535/3||
           (!rows.empty()&&r.Key()<=rows.back().Key())||!sourceCheck(r))return false;
        rows.push_back(r);
    }
    out=std::move(rows);return true;
}
}
