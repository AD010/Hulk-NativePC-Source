#pragma once
// Both audited USA programs compute Position = ViewProj * World * input,
// with World in c7..c10 and ViewProj in c11..c14. The menu program also
// exports a varying using c14. Aspect adjustment scales only c11 and c12,
// which feed only clip X and Y. The host half-pixel offset is zero.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <string_view>
namespace hulk::eor::aot {
inline bool VerifiedWorldViewPositionProgram(const std::array<uint8_t,32>& source,
    std::span<const uint32_t> words) noexcept {
  // All 80 source SHAs were cross-checked against SHADEREF.ARC,
  // HEORREF1 (World c7..c10, ViewProj c11..c14) and the byte-identical
  // translated position module in the pinned USA private bank.
  constexpr std::array<std::string_view,80> emissive_sources{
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
  // The VS in menu effect 3AC3B028 pass 11 has a different executable
  // even though the two position transforms have the same register ABI.
  constexpr std::array<std::string_view,120> menu_sources{
      "0123a8276d9c9a49991b0c30da1f9cef79b2b1ad510f740742187318bcf94376",
      "023cbd60456f57ee5d624611f69260d5ce6737b5430348ab7e67c6a2dd4f2630",
      "0377e2729685235e4463c1868dce75d6af9058760f3d7c120f58d1aa9a8d8cd7",
      "05ed7376a31d939367b484c5fdff00208f97f05d41aaea23fac7b8994cfcc0a9",
      "083c99985efcf381fad0a35bc32bc1a3fa24c8ac12591dbb818c718ae4046d81",
      "089f53fc50b8865e69e10698c5ea4b3a82604a709d3ba30915212fa7edf3ef0b",
      "0963f15440bfb248d2a31360860d4a6664fbd89050b6cfcfdd45fcbd89af0689",
      "09acc58f8db7447a2530fc25acc14916de380894ed4402e1e8552723feb10f95",
      "0caf3f1dafab29bd0fdc7cc11f30bb7ffda31f92c11d01ca7b2c24626164f2fd",
      "0e7e5a3f3d85703af7de49d9a480e8aa919372374f0e1423ac9a834ea62438b1",
      "115a8d5f53f72d2f408066eebb98092a75b3efecd2ba542ba2cafe2821a2eedd",
      "1444ecd505edfab2f6ba1ae80097843113563cd9fde25ead99c75aca6c2a0517",
      "173a5ea2dfde8022edf8dd7269ba7b1af4fb5269c404095ffdb5cccce2f972a7",
      "1ac44bac87fdb1b8e19cb9d41acd9b14c526fb3a6e7c3bbbee37790789183194",
      "1af295fb0059401eb4be47de3a28290b43a28e5490f03ee8bc63f9d8627a6504",
      "1fcbd5a79cbc34baa8b3a340dc23c51978ca0954aad9c8f8746e018ed403e0a0",
      "26021e5bf918792ad52ebb10ca95eb4dfafdf7c67f1403ea4cc6a2713578d477",
      "26b2a8f4e6c1578689c39264b0d0f47329fee6feee8c8fa3ded6a691260f34f3",
      "28d672a744bd1e696f210f78b349771f2b3a0c60b3ccc8ca73f5420f5a34559f",
      "2a8076d483e2cc4f4dd01bb95c8985b84c948c8f48672fe7a74980d0254c089d",
      "3152e29076af09a463a734fef7b7d05899b12add7bc90d4fc31ef37c78248ead",
      "319878b3cf0fb94d392930310eb51cd72fef5e9c1a071dd770135b4cc1e96a16",
      "324c5a2b033df129326c26810be4c432e9fa2f24a6985512150c23fb72e3ed9d",
      "34cf4b5ec2fe05e2f93c19d662af7217939c2ae548c4be9d255f2db292534a17",
      "3750d4b3c90a98ab2cd214695bc7e46162fc3cda7da021a0bf1b20ff6c4d5971",
      "3f5799358ef4ca30c69a5703ff5f4229cde8fdb6a05155d7d6139966b2568f77",
      "3fb2c0a4f85ec251ed648d69cf2009588fadefba7433402ee596ac4ff9f0d996",
      "40ae868cb962c963ae76a26ba854ccaa0d06d95dad406531c65e356b6e01ac35",
      "40e96650f410ee74427d1bbbb09803ab01823c9a5871849afa6ac41e1f07f390",
      "4129c98ea141bc1b52f8b3f1c7a566e31b8dd2df9383014b42af9ef685a15f79",
      "41420797cd15ebad62e2a0280db1e68404e018b39eeb55ea638f694aa2c04152",
      "432ae6fe0ce2d630867b67e18abf36f0f0892d6422caf7348a8bbbc050411884",
      "4776392592fd4d86fd995b39a11307ff626f2bc08035659a52324f85f6692604",
      "52d576d1c5cc4e5813118e93f5d97ef49bc1ee1739f8eb86afe83713484ef6ed",
      "577946a57ea0697a21e3b99a3d18651d160e8f741f23971c9bd04e59ff7a2aa0",
      "5bf4eaee6239e89f685df7b47f69f0df5ce1dc71b6c95c37702b7bc41ca0c7ae",
      "5c97c03af9247b527df7f0677a002af250562a3aac5a6bb430831fb60f8036f3",
      "5eab061a81568ffae228d2f962b2cc513076d716dc3d4acfddfec385ed7b0be9",
      "5f898ae3ae1e43f36fe006a0db394cf5b3798765e232ef557da3028246700713",
      "604343cfe36012630835ae51eeed5ebdee9f727b36d4ec18de816c778f6b85ed",
      "61c3fdf7ad243d693d7e63a887fd8c91a786c7619ce6ff05b837f29cac9830d1",
      "6200216978cd6b11bedfda12776e3cdfaa0613de0eb07b852f19c036ca9ebe6b",
      "64a96bbfa15609df4297eb5f421ca1b6074ef3469f89ee6b59492a6f394776f0",
      "669d419b1d493deb0ebb40cf72452423a8b3c64710bd710bbe112d2bd7b3e0f0",
      "69e2ce113a9b19d2a8ac5b6d05440b5fe61512ba729bffdf50465e24ddd637a7",
      "6b4726ed96604c26c2c48a699e99284eb37b068e87f2d4914bca64a57c7583eb",
      "6b5a7524289d6f52c2faf7cf4e482a08f08f1f3bfb706e04f9f37ab2bbeab269",
      "6b690f4c97b7a07e800272fe2f50f537401039f0e9b1e30ced8279f91bc6f07f",
      "7190701679cbb17c34ab523a8c6bf6fbe6fc71b12b9badc43c531ca3450fac9f",
      "725bb6f16e09f1a8b86946a63fb48423fa4595915a26169ac057fdb2ab8116f1",
      "726e59f4464bac8514681a4b33ea03bf074cd7145dee84b607a01ddde56a2be9",
      "72d67a160b40dfbbeff56ef5933dd3f46115013afacb9cc385e6f04c000b3dbc",
      "7317119a820c3db90ac413f5869a3149e6419e3b544baca96a38ddab5d2ebab5",
      "74c065baa3040e5ff163fb63aee36266f81f61d11d1ae865ac73bafc6cf91f32",
      "7f4c78dfbb9f7189ba54ff9b9b8d230ba199fad3ab7ad92218f3db1e35e0f593",
      "7f6c2bc395b43bd177a4d9cd6674bdc636b0c56c0383414ccb84b4ab5a9bded5",
      "7fd645445e0afce7a374a6d446e27027f43375831cc14aa2ff4ab9fdb386f7b1",
      "80c234dd00f12768099fe2ead0e3f6922138c0697a96e6053749be19302e1d00",
      "830d2d17bd092fcc2cce32bb7653a2bfcf3f543d7c6800d62703187fd68926ec",
      "8392616afd2855430a1f1c8ba5d8dbf3aaad566b032387b87c305033e2edd892",
      "8521663054125f8e71ed8d41fd4073e749a41b537657d0c7f3549e7eb9fb2198",
      "86bbee372756401b775affd24ec2d83310399f3bbc19159f6deec5e0d78a751b",
      "87c422570cb714ab34e6bd8b0b7b7e41851d3260bc578bc9799172e99d769193",
      "89314f081120f18e449efb3c9bc54499b2121ba344bc6f43153749772797fa40",
      "8cb051369464a9118904977ee3704d60fe77f9e3ff8e74ab0665fad483a87998",
      "9011523d506825fcba04852b39710c022920a5241fed473a4338dec5b0e3238c",
      "912fcaf5df4ea79a355a483e942ee590f1db22a148a8a44c8e5405ed764be77a",
      "92115de00af53cbe96f77f64c4511aa4d52f63bcaffdc263246994842870edfd",
      "928f4ab3895d248dc7fe28584a42da617836fac891e39901c53c732d50875fb7",
      "95c76cf6293dd26f1fb9691e10c54b0470c9fe69ab1bf66e0b71e2082761535b",
      "96efdf0e21bc7e4a70e5fa963c54aa8752526c8e792e1920fddb366667c34a93",
      "97a765388c54c1e90111a2cd55f466a7c97deecf49449b420f195fde6c498e05",
      "9aaa7a698496309de235b9539f40ceead4e0fea1033e479798dd85907130e743",
      "9eae973e7f259a7521272d8c2074a9c609097e0557761219d123a42e491eceb5",
      "9fa4725bb887f223e3342faa58f835e3e8b7c2cfce4793928c667f981941589a",
      "a102640a0ccc61267c0c9ddf8432491f4c605d2d32a53101d4112ba2d16a2a7c",
      "a136f130f13eab060bacc8b2e2ec1595ef43368eed7e842a190a564f726dbc3f",
      "a287cf8a2b0e797126da0f64f5ef717f9f9bf10357b883f905d6d2b03fb13cbb",
      "a28f0b1247ed0d52ebd12d42516115a29d21187438b4abf18e75c9b703bfc750",
      "a6f21712edaca268f004e45b6a701521ff520fd9c4700fb69dec85c3431ce868",
      "a731ad0a45dd9e58e32585b7d26769576e559424e93af9b3e32ebda08d39bff2",
      "abdbee134d5e026a6fad2762b1eb165caa12d2d1268e9d5c821efeacbbf936c6",
      "ad886cbbd52388077580312eeaf7febacda67c0c2d148d5bf8b2bb8e3973cd4c",
      "ae7246ac1b71a30a157075cf1da52e869c1c601954f5ab399fa5017c8dccefd3",
      "afa712aa5b5c6b0e3955e09212182e54018bc6292ca52e90f3d8451931a70608",
      "b09c658a78fe8ec22305e6a0d937d13038462845e95213a51b713169c1757edd",
      "b1373db6307186baea6d252551e2ed5f362d32b448bf90b5eef568c06370b586",
      "b2aa7b8b4865f284b5f2e59321a8a60df4805e1f92f20b73b26c637289926796",
      "b666367a38b6dc3e21aa4c722c8639655fcf30fdd9e8a43ceb788309725b87f3",
      "c6f78088c3ab915e47f6808e8c1042321e21be7076d1ae331a6ffb5d011b69a1",
      "c77c2ca3dda039f6ef72a442a325a2eb0c663b95052483c1af8a71ffa2845668",
      "c844c281503a349e0bfee6ff2fb7a8024982e53d4f5d5978f470945124df2ad9",
      "cae3f472b0f6a9625952cd5d2df9d8c271858f63435ece2041b8a87792e7ed60",
      "cd532625b4b9d50023de266664ed8bbab3b84abc496f9b49e3fe0b3b54598404",
      "cd53b86983d30f624e44236112813732ef43de204b354f8c2a337a16bb75fcc1",
      "ce369c709b32b620eed956ff0feea906e60a2d8827c15765441d22e0c2e31f3a",
      "cfc0ab3e24864c4c396ff84427ec339e7cbd5b0a7761279983769aac4ba29b7e",
      "cfc4e40b38c65cf63e2f044519167414ff76e07bd1f36fad7addcb5c42df68f3",
      "d0edd98bf3af9f3664f50b401f13bd167e445c4652b5995fe44d5eb5072fb933",
      "d29dc5a24b8eb0191bfdf351c27d2b8c682d77027dd9789ee14db844427c0aec",
      "d2beb01a7ed2a01cc2bb2e7e55fbf3c3b0571f4ef6037ec8ade603523c98728b",
      "d46f463bee5694d72a6b5aee671fe6b848b5039ee28c1d15f85ab6fbf22c9e79",
      "d6b2a077e5413b681b36c03a6f0e7c571dc90978f47ae3fe2ca7a691d2facd13",
      "d70182bea4514bd116853698ff07320a1b207472ade5d1f810d9d550685af73e",
      "d7f832c6d833290c3ce3dcfc6c0767aba4710bc8bcefc86664de6313dd6cae10",
      "d907038846b224ce7b79f8a8c148b4eba9443cc48920fa06cd74ed346b88cd0e",
      "d9ffb25f985f6eddc2599d881e79c2aed1215baee5f63ed950b95bc91475c664",
      "e0994318ed7d2ac068f349aee5a3a64dd2de5fd91b164678ba7a7954a5a66f46",
      "e1b7ab8d2020a976f0389a2d1abb25d72b4ebdad3ef8b030f49013d5fc9308ff",
      "e55be0bd2db58a2b66ccc3b133777ce3bf7f0d2602e556b8fe7b0e933c6739e4",
      "eca4bfec021ab50241055dc0b6bef319a57c2001e9901040837945704229574a",
      "ecdf568f8bcfc2599af63947900de54043a38833ff2982a95204979fc0987f68",
      "f0915d478e5ecfce6b2f75aa980c986f6ff2a36ef85957e32d3e8b617ba9e039",
      "f4362b0db883f0e485960c570aa52872d5dc8df5683b32fac22705c1296bd986",
      "f5c0ad1fc580b34faa5de1c497b86c6a0e584f770afe7be97dad9a6fac839474",
      "fadffea7ac495b0b072ca0661a34f152cbd77103f88281dd3be79966a74fe618",
      "fb68f4796ebdf48045f67f3832799901ec62f387a3bb14f536028b4313ea20bd",
      "fd7bd6c6fedaeadf198098f01d57af554b3116d1df78946dfacb1bc7940a5605",
      "fe0cdda66221c66c9e931645b687a579fceae9ec3cfb42952a5122815ddafab7",
      "fe10f0c5a12a5cd4a3dada6b17943b7a4e11dd5563dbe79cb58e230606b223aa",
  };
  std::span<const std::string_view> verified_sources;
  uint64_t expected;
  if(words.size()==882u) {
    verified_sources=emissive_sources;expected=0xd42ca9bf71a1d61full;
  } else if(words.size()==828u) {
    verified_sources=menu_sources;expected=0x8888353e641fd6c0ull;
  } else return false;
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
  return fingerprint==expected;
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
