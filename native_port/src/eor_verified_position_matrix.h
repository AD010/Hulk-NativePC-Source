#pragma once
// Source-verified position transform shared by 80 USA LightVertex programs,
// including EmissiveTranslucent (AB492D2F pass 1). The original VS uses
// c7..c10 for World and c11..c14 as the four clip output dot products.
// Only the position output consumes the latter registers. The translated
// native half-pixel vector is zero. No original shader bytes are embedded.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>
namespace hulk::eor::aot {
inline bool VerifiedEmissivePositionProgram(const std::array<uint8_t,32>& source,
    std::span<const uint32_t> words) noexcept {
  // All 80 source SHAs were cross-checked against SHADEREF.ARC,
  // HEORREF1 (World c7..c10, ViewProj c11..c14) and the byte-identical
  // translated position module in the pinned USA private bank.
  constexpr std::array<std::string_view,80> verified_sources{
      "039a7e1899aec86254e884d88b4aef8183052258e1179836b1a5c92f4fdc8219",
      "04fde0639529088adde690091cabfa853e26e4a5766f5a3ec6edbff37f974a31",
      "0a03b234cb81cffab1cc97c16315ca8004c7f3d497b1335490c73d0a4ed1abd1",
      "0d8e339577978d87d73db2ce13b37f99af745cfbfb786bd77efc4d69c6dd9848",
      "10857494eed2d0619c16e8845194112d1ed1716f7368790d63cd1af9150281c4",
      "110e2e2f989e871f9faf45b5bb3db60e273d714a6516be271c1b00337034bd7c",
      "1270743b0a62f93f08622ea51dbd5776229b2fc4defdc8a8359279f818911e73",
      "16f04f2189230f15bf7f7a56ad168fb63f6b3029338cb028d36c1f4cc11eee4b",
      "178511bd3413dcdd721fcac0226d1cdb3b8262b03ba3941e8fb1314e663be8eb",
      "1ad5446dc57f3ef7fb3387707bb2398ebc56b846aecb5e84b29fb06723430e6a",
      "1cd168a4fdbf37094c7b2282691024a8ff45fe002061f7ae1dd5e5cd4c77743e",
      "26b5cbb6b359196940e611b061661fdc89277d886a088f2fe78b965e18d790a2",
      "29e0817b0f23aac042130d63ec10bd88c1ee2d08efd22791f42b4d9575bc832b",
      "2c18b3ac2cb2518de8dfbde8fa369b78e8f4ca11cc14cec7072305c81cc80dde",
      "2e06ae912d7a5b3df2336e5b38abd18969a0b21601a1672ccea0c792fb37e981",
      "2f50dda76ff6bd9e16d92ecd76dcb07deb0f187ba90e7b3a8cd79d30c1dc975f",
      "34c06734783415c29de1c81d8331d362c815c246a2ae0adaa70a8d2c1a52fee3",
      "399b3b2c1c95e454c4613071dada04777e1c7c50f3118a5098aeab6b39998776",
      "3b541ae2245f24cecc1270249521af0d4701d663f3dd05bf4e79b2d550e5661f",
      "3c2c7203c50ec75c6f49f9930277a9efec5523da4dbaf7f23f7bc4b7c44e0084",
      "3c96d2c2fa75c018df13dc9bc0a9d31cd7cf643def49a1f84a82dd8e32dc7e18",
      "4281dba5b1438ce436378f61c1d7c06495461eac96956f4eeb8d5323a395becb",
      "4341962fa655e7ac240e21c7845c1bb3a46a9fa12a50a842d1bf5a11f24dd20e",
      "44368ad383d4c05f0dbf051090b792b3669bdc7f093d75040ea19b2df0867e23",
      "469ac1b257b81878f2718612439607b3b11b7f2e5f8c1af445a85bb7b9f3e455",
      "4993399039752fd57e0eb9671c5a6d954107c26951516e70366f6215dfeb7bba",
      "4a81839afea8d7d5df10e6be5a3ccce67aa0269248d58b950c3e440cdbc80ba5",
      "4cb417b058117b152e3ce750bfd5c5a81e84be94af08de781ce4a2c045a4eade",
      "4dca6874bf566e18662aa273fdbb4b042991f3b1254b4b105319564335fe2676",
      "4f7f67bf230d3b47fe231dbd54e3f85fb6a1c574981e46c89b2e2d590208d4ce",
      "56e13da0ab1de155ab1a0cc9ef9472852cbefcde3c34403bc907b46e1ba3fcb7",
      "58c0cc6505eac2e611f959e687c06d4ce4f68ff8e4ef155594ff84c6aef4c64b",
      "5d479e4a354d890014828b567b2a2acfac421650aa5f1f57bf56a1f3a3d21bcd",
      "5f2da04d602d431c57a74c22dc26d5692679b2a4620ec6a1df0d34f2a2d3f9ad",
      "61d3cc4fb861e7a5ff0661e79dc33b76fc407ad291c75e2a304ac044cf799c71",
      "6c3617b44b99d483deef3e3ad5422ce046c28f6acd46a510047a1efcc62d75ff",
      "6f7972d37690a54c1ccb53291ec49dc76441b62d6b654184979b9e050e615169",
      "74525024a699d4dd49bedb3205f52385538d3b15275642aa632721df842b65b9",
      "7963f88ef6982617d176220c33153ff07ecd185a3effac1a2222ea98793cec29",
      "7a288c46dbab7ff27c767ef3edadb94ff9b5f87aded8afa042cd6003b0eb022c",
      "80732e9c436f8761d2f9e892a99db09c3ab4e450b18bd50ee4d661567212c074",
      "8082c05cfff11eed1cfcc6ad4598db4d31ce6312c6035cf64f2b0ce354871af7",
      "80830196ded106d0e707465b447dc7229c293182af31b3f589a9ec1fb06a2599",
      "81f927e2bc77818f603e98feaf086caa5635f52ed3ecd146001b4313df4d962d",
      "854ac6132e41c25eabec4175f0ee3ecf9fa6e324807f28494ec9100b5f866cf1",
      "8a2fd4c8fa4f297536546e0a56ac12490c9033d4b5802c896d68b56c706dc87c",
      "8c386161af23edbdb3af44b2ae571e062d2db0ef783a2a719951a100e6c70dec",
      "8ca8f31e1946b8721e8ada5445369f830ad4a4fb7158d96185b96dd72026a1a0",
      "8cf123e37050f00f83722e34b8ce6e0a3e19695c2627b852726be58a4a75b755",
      "8d932817d721a029fb5af696eac0909de5e94a3557f8130fb8bbefab219483ef",
      "90276a9b3ad05f5a41687e1c19b65121d1ec87206276ea97c85fea4ff3633f54",
      "9dbc191dc65a7c1897477868d9224a25db0ef04a3565c32f6a8e9b1173b1e0d2",
      "a0ae71c715444c455b4cc667678f53880f38d8cad024c3be88783f42a2dd6a4d",
      "a147263faa3d7073c58ab91b795a65e839a1e7a390a36fa6e66b6f8cc07fb46e",
      "a40ec4d89c5503d2aafefccd9218f1d92fdba21204b34f3da74b1a8fd06173ff",
      "a8cfe9fbc20e7155e69846be32193489ea297a9bdc32a194a09842a534f55b0f",
      "a90c6878d6eea86a3ac84ea4b781a78c293abc5527aed5a0a36e24f358c65efc",
      "ae4b66b5a18014851d2ae9488bbfbf93831b4181dc0a2e2e0d48604c5a255ba2",
      "aecb25c0456490e1c3d0dbb4d9882131f3f08f8e11bae1d362dcc3bb00a91bbb",
      "b2f0da317fb843e29cec0dc472ceed2ec02d483f62abaa52194d8db5a44680cd",
      "b8273675ee05583f7c86e0fd9ec4485585d707f16fd1c238e686e5e3957e92a1",
      "c0e2c047907df9a7593760fc6dfff966db6d10f116b64babd99cc4a8810f1e65",
      "c8dcd2949a363c74397ee260ff4210e69fd5777ba456e0e4bf55adcf1e0f3214",
      "ca7ae6a48dfbdd146b79741b30f65bd091acac5a772e05fd1d47910f57654a80",
      "cec579b9b6b814ddb7f1c7d91a658c5d4cdc12043975bdf05ddf1c9ae84fc077",
      "cfd4f376678dd42498b051f450dd59767c16664890b7bf464a055543b99b67ec",
      "d1d76e12062fee67347be2b445d436b7a254734a27f69d88a25cbec7603a41fc",
      "d7439d930bd9bc8c581c7cff684f4f60f5259aad16298aa23f539f363683767e",
      "db9989cd5a8390dc3f7b35bf0070a1816664ac85cb0aace8ed4affd24967b4fd",
      "de013d0de9e9773cb58aa0d04e7434ef1d3f18b82b3f5bf12a6f1efb2056b9df",
      "debedec9c1dcf667e93eb6ca10921d4410f1c5c9d1d6faf8935c9eef420e5781",
      "df3cf2d3206f29663b5c8e4e225cc483159bc3c61082ba157b4dfdd728ba1f93",
      "e0d66c02181027811d32800642c344d6d54478a6101e216e74d024bc3aed0924",
      "e0f2c94a155f9d572794989c6fc5b2fa359dc9bfa333bc43b034082d10ae4465",
      "e2c1d558760d0e651ec83756a1d18e2379fbfadab677d78062e44635e3ed442f",
      "e622b2238a359e65d6a2b67727c4ba501ea14a38bcdc25608e1949958f5bdb19",
      "ebbf2bfa19127182ccb83359b5d9f23fe278f969d478bc54ed0a82b3601681fc",
      "ef59cd4f7a3062a8fbdf44373801d9b31a7e06b7e44f17fb5d5d6ee5e27b7147",
      "f8806d48ebae41082c3a79cdfdcfcd00c5a4110a3a70ccafe4f8a7beae06b8ed",
      "fbcc692ed21999cc8ee0f7ee0fd88161a39771213911d34d1817ce8407388252",
  };
  if(words.size()!=882u)return false;
  constexpr char hex[]="0123456789abcdef";
  std::array<char,64> source_hex{};
  for(size_t i=0;i<source.size();++i) {
    source_hex[2*i]=hex[source[i]>>4];source_hex[2*i+1]=hex[source[i]&15u];
  }
  if(!std::binary_search(verified_sources.begin(),verified_sources.end(),
      std::string_view(source_hex.data(),source_hex.size())))return false;
  // Independent fingerprint of the exact audited translated module.
  // A regenerated module must be re-audited before using this exception.
  uint64_t fingerprint=14695981039346656037ull;
  for(const auto word:words)for(unsigned shift=0;shift<32;shift+=8)
    fingerprint=(fingerprint^((word>>shift)&255u))*1099511628211ull;
  return fingerprint==0xd42ca9bf71a1d61full;
}
// Only X/Y/W need to define independent homogeneous coordinates for the
// audited position-only rewrite. A planar pass can legitimately have a
// constant depth row (even zero); correcting X/Y leaves its exact Z/W
// and clipping intact. Reject nonfinite values and collapsed X/Y/W, not
// every rank-three 4x4 matrix. No other shader family uses this proof.
inline bool UsableVerifiedPositionMatrix(const std::array<float,16>& matrix) noexcept {
  for(const auto v:matrix)if(!std::isfinite(v))return false;
  std::array<std::array<double,4>,3> a{};
  constexpr std::array<unsigned,3> rows{0,1,3};
  for(unsigned r=0;r<3;++r) {
    double scale=0;
    for(unsigned c=0;c<4;++c) {
      const double v=matrix[4*rows[r]+c];
      a[r][c]=v;scale=(std::max)(scale,std::abs(v));
    }
    if(!(scale>0))return false;
    for(auto& v:a[r])v/=scale;
  }
  unsigned rank=0;
  for(unsigned c=0;c<4 && rank<3;++c) {
    unsigned pivot=rank;
    for(unsigned r=rank+1;r<3;++r)
      if(std::abs(a[r][c])>std::abs(a[pivot][c]))pivot=r;
    if(std::abs(a[pivot][c])<1e-10)continue;
    std::swap(a[rank],a[pivot]);
    for(unsigned r=rank+1;r<3;++r) {
      const double factor=a[r][c]/a[rank][c];
      for(unsigned k=c;k<4;++k)a[r][k]-=factor*a[rank][k];
    }
    ++rank;
  }
  return rank==3;
}
} // namespace hulk::eor::aot
