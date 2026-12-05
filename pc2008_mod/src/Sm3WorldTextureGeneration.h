#pragma once
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace hulkpc::sm3 {
struct WorldTextureGeneration {
    unsigned category{};
    uint64_t archiveBytes{};
    uint32_t footer{};
    std::wstring_view catalogSha,archiveSha;
    bool operator==(const WorldTextureGeneration&)const noexcept=default;
};
// Redirect mode infers only the existing 8/9/10 generations from exact
// index identity. Direct Data requires an explicit 10/11/12/13/14/15 selection.
// The destruction candidates change model/QuickData/Havok groups, not Textures.
inline constexpr bool SelectWorldTextureGeneration(bool direct,unsigned requested,
    size_t indexBytes,std::wstring_view indexSha,WorldTextureGeneration& out)noexcept{
    unsigned c=0;
    if(indexBytes==379552u&&indexSha==L"c11276fbd2adb393b5e4528fe754e454ac6aa274bd204a0cbe9f751a7a59c6e2")c=8;
    if(indexBytes==379552u&&indexSha==L"3ae54add63c96093ab2c4a1fc2dc55d7782d512e3650ded3e7f0133c780607ce")c=9;
    if(indexBytes==381664u&&indexSha==L"a5cfe50f121cc4513d940f712dc630527181b7967d9b4c8d8d36b5ba14b3dd8d")c=10;
    if(indexBytes==383216u&&indexSha==L"4329cf04b98d7010108501770ad2be1638b96655ac2633b19ceb8e13d4a81b6f")c=11;
    if(indexBytes==386480u&&indexSha==L"d72216c431733360ad1c99a4095ef064f9d5733d3dc400eddfbd0b32130bfb4c")c=12;
    if(indexBytes==387152u&&indexSha==L"b723badad204d89f083ac82e4255b1da8ee4f5555615047b79ad07d7c727bf8a")c=13;
    if(indexBytes==389584u&&indexSha==L"88ec0a029e3b411dcc5309ea74ec2a91b8a4ced1bf82a39df9c0b1db980bb884")c=14;
    if(indexBytes==389920u&&indexSha==L"f652309de15f7c91b731f56443625a8d06e48cd536220406e6240d3e9ea56088")c=15;
    if(!c||(direct?(c<10||requested!=c):(c>10||requested!=0)))return false;
    if(c==8)out={c,1452233408u,0x568a78aeu,
        L"dbea2c07e56e02dccc8263d2ee38bdf1f8a3ea96d8b712515a300a0c1325daa5",
        L"74f457f1f6c4aed21ebd6b376ee503e841229d97dc5c127936dae75dc3fddb5c"};
    else out={c,1461133856u,0x57124812u,
        L"fd058d5e16f133b995bac366828e35c5d94681ff8db090f9fa9e39ca90115b3c",
        L"0527b730296e742f8a0a3fc80d9acf3238ec61c39cf3047495c50ec466c5838c"};
    return true;
}
}
