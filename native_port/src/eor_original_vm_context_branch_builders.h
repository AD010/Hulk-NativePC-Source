#pragma once
#include <bit>
#include <cmath>
#include <cstdint>

namespace hulk::eor::source_fields {
// Conditional leaf builders and recovered shared tail targets. Addresses are source identities,
// not host callable pointers. Live frame/owner/result and readable source
// constants required. Floating comparisons use IEEE ordered predicates;
// signaling NaNs, FP exception flags and nonfinite arithmetic not validated.
// Arithmetic requires binary32 round-to-nearest-even and no fast-math.
template<class Ops> bool TryBuildOriginalContextBranch(std::uint32_t method,std::uint32_t frame,Ops& ops){
  using U=std::uint32_t;
  const auto positive=[](U word){return word!=0u&&word<=0x7fffffffu;};
  const auto read_float=[&](U address){return std::bit_cast<float>(ops.ReadWord(address));};
  switch(method){
    case 0x823d53f8u: case 0x82136ef0u: // Abomination: HasWeapon
    case 0x82415378u: case 0x82151940u: { // EmilB: HasHumvees
      const bool weapon=method==0x823d53f8u||method==0x82136ef0u;
      const auto owner=ops.ReadWord(frame+12u);
      const auto word=ops.ReadWord(owner+(weapon?1432u:1444u));
      const auto attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,weapon?word!=0u:positive(word));return true;
    }
    case 0x82459da8u: case 0x821302a0u: // Ironclad: IsDizzy
    case 0x8245a3b8u: case 0x8211ea60u: // Ironclad: GetCanBlock
    case 0x824855a0u: case 0x821152b0u: // Vapor: IsDizzyComplete
    case 0x8248e958u: case 0x8215d3e0u: // Vector: IsDizzy
    case 0x8249ace0u: case 0x82171340u: { // Xray: IsDizzy
      const bool iron=method==0x82459da8u||method==0x821302a0u||method==0x8245a3b8u||method==0x8211ea60u;
      const bool inverse=method==0x8245a3b8u||method==0x8211ea60u||method==0x824855a0u||method==0x821152b0u;
      const auto owner=ops.ReadWord(frame+12u);
      const U offset=iron?1504u:1392u;
      const float timer=read_float(owner+offset);
      const float zero=read_float(0x820005a0u);
      const bool dizzy=timer>zero&&positive(ops.ReadWord(owner+offset+4u));
      const auto attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,inverse?!dizzy:dizzy);return true;
    }
    case 0x8242b268u: case 0x821828d0u: { // EnclaveLeader: IsInFarRangedRange
      const auto owner=ops.ReadWord(frame+12u);
      const float range=read_float(owner+1460u);
      const float bias=read_float(0x82002414u);
      const float limit=range+bias;
      const float x=read_float(owner+80u);
      const float tx=read_float(owner+1224u);
      const float tz=read_float(owner+1232u);
      const float limit_square=limit*limit;
      const float dx=tx-x;
      const float z=read_float(owner+88u);
      const float dz=tz-z;
      const float dx_square=dx*dx;
      const float distance_square=std::fma(dz,dz,dx_square);
      const auto attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,distance_square<limit_square);return true;
    }
    // Seven registered wrappers share 824AC2D8. Execute its body, not
    // an opaque call to the original binary.
    case 0x824013c0u: case 0x821194b0u:
    case 0x82415260u: case 0x82150c80u:
    case 0x8242b258u: case 0x82139960u:
    case 0x8244b060u: case 0x8214ce30u:
    case 0x82459ac0u: case 0x82149530u:
    case 0x8245eaa8u: case 0x8211ee30u:
    case 0x8246f7d8u: case 0x821551e0u: {
      const auto owner=ops.ReadWord(frame+12u);
      const auto attr=ops.ReadWord(frame+4u);
      ops.WriteByte(attr+12u,ops.ReadWord(owner+1216u)==0u);return true;
    }
    case 0x8242b4c0u: case 0x82123350u: // BeginAirPhase
    case 0x8242b4d0u: case 0x82114e50u: { // BeginGroundPhase
      // Shared body 82423208: reset counters/flag before reading the
      // phase-specific configured value. No inferred extra transitions.
      const auto owner=ops.ReadWord(frame+12u);
      const bool ground=method==0x8242b4d0u||method==0x82114e50u;
      ops.WriteWord(owner+1440u,ground?1u:0u);
      ops.WriteWord(owner+1444u,0u);
      ops.WriteByte(owner+1517u,0u);
      ops.WriteWord(owner+1448u,ops.ReadWord(owner+(ground?1456u:1452u)));return true;
    }
    default:return false;
  }
}
} // namespace hulk::eor::source_fields
