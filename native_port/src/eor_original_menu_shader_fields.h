#pragma once
#include <cstdint>
#include <optional>

namespace hulk::eor::source_fields {
// USA Options_Get/SetInvertPitch/Yaw and Subtitles: raw bytes, not
// bool normalization. Ops owns original address tokens, not pointers.
inline constexpr std::uint32_t OptionsBase=0x82e53b3cu;
template<class Ops> void GetOriginalOptionByte(std::uint32_t vm,std::uint32_t index,Ops& ops) {
  const auto frame=ops.ReadWord(vm);
  const auto value=ops.ReadByte(OptionsBase+index);
  const auto out=ops.ReadWord(frame+4u);
  ops.WriteByte(out+12u,value);
}
template<class Ops> void SetOriginalOptionByte(std::uint32_t vm,std::uint32_t index,Ops& ops) {
  const auto frame=ops.ReadWord(vm);
  const auto input=ops.ReadWord(frame);
  const auto nested=ops.ReadWord(input+8u);
  const auto owner=ops.ReadWord(nested);
  ops.WriteByte(OptionsBase+index,ops.ReadByte(owner+12u));
}
// 8264C7AC..8264C80C. state_r is NOT only a getter: it first
// copies requested state to output, compares current state, requests a
// transition on mismatch, and marks VM error if the low result byte is zero.
// 825B8CE8 is an actual leaf; 825BB3A8 is still an external transition.
template<class Ops> void RunOriginalStateDispatchWitness(std::uint32_t vm,Ops& ops) {
  const auto frame=ops.ReadWord(vm);
  const auto input=ops.ReadWord(frame);
  const auto output=ops.ReadWord(frame+4u);
  const auto requested=ops.ReadWord(ops.ReadWord(ops.ReadWord(input+8u))+12u);
  ops.WriteWord(output+12u,requested);
  const auto owner=ops.ReadWord(ops.ReadWord(ops.ReadWord(vm))+20u);
  const auto resource=ops.ReadWord(owner+124u);
  const auto current=resource?ops.ReadWord(resource+24u):0u;
  if(current==requested)return;
  const auto now=ops.ReadWord(ops.ReadWord(vm));
  const auto ok=ops.TransitionState(ops.ReadWord(now+20u),requested,ops.ReadWord(now+16u));
  if(!(ok&255u))ops.MarkVmError(vm,0u);
}
// Read-only, fail-closed observer for the original state_r input frame.
// The interpreter's context owner is independent of the transition target.
struct OriginalStateRequest {
  std::uint32_t frame,input,output,target,requested,output_before;
};
template<class ReadWord> std::optional<OriginalStateRequest> ReadOriginalStateRequest(
    std::uint32_t vm,ReadWord&& read) {
  const auto word=[&](std::uint32_t base,std::uint32_t offset)->std::optional<std::uint32_t>{
    if(!base || std::uint64_t(base)+offset>0xfffffffcu)return {};
    return read(base+offset);
  };
  const auto frame=word(vm,0u);
  const auto input=frame?word(*frame,0u):std::nullopt;
  const auto output=frame?word(*frame,4u):std::nullopt;
  const auto nested=input?word(*input,8u):std::nullopt;
  const auto value=nested?word(*nested,0u):std::nullopt;
  const auto requested=value?word(*value,12u):std::nullopt;
  const auto previous=output?word(*output,12u):std::nullopt;
  const auto target=input?word(*input,20u):std::nullopt;
  if(!frame || !input || !output || !requested || !previous || !target || !*target)return {};
  return OriginalStateRequest{*frame,*input,*output,*target,*requested,*previous};
}
inline constexpr bool StateRequestTargetsOwner(const OriginalStateRequest& request,
    std::uint32_t owner) noexcept {return owner && request.target==owner;}
// USA 825F6CD0..825F6DA4. Index is low ten bits, 16 bytes per slot.
// Write only the observed lanes, preserving all unrelated bytes.
constexpr std::uint32_t OriginalShaderSlotOffset(std::uint32_t id) noexcept {
  return (id&1023u)*16u;
}
template<class Ops> std::uint32_t OriginalShaderSlot(std::uint32_t owner,std::uint32_t id,Ops& ops) {
  return ops.ReadWord(owner+8u)+OriginalShaderSlotOffset(id);
}
template<class Ops> void SetOriginalShaderByte(std::uint32_t owner,std::uint32_t id,std::uint32_t value,Ops& ops) {
  ops.WriteByte(OriginalShaderSlot(owner,id,ops),value&255u);
}
template<class Ops> void GetOriginalShaderByte(std::uint32_t owner,std::uint32_t id,std::uint32_t out,Ops& ops) {
  ops.WriteByte(out,ops.ReadByte(OriginalShaderSlot(owner,id,ops)));
}
template<class Ops> void SetOriginalShaderWord(std::uint32_t owner,std::uint32_t id,std::uint32_t value,Ops& ops) {
  ops.WriteWord(OriginalShaderSlot(owner,id,ops),value);
}
template<class Ops> void GetOriginalShaderWord(std::uint32_t owner,std::uint32_t id,std::uint32_t out,Ops& ops) {
  ops.WriteWord(out,ops.ReadWord(OriginalShaderSlot(owner,id,ops)));
}
template<class Ops> void MarkOriginalShaderWord(std::uint32_t owner,std::uint32_t id,std::uint32_t value,Ops& ops) {
  ops.WriteWord(OriginalShaderSlot(owner,id,ops)+8u,value|0x80000000u);
}
template<class Ops> void SetOriginalShaderPair(std::uint32_t owner,std::uint32_t id,std::uint32_t value,bool second,Ops& ops) {
  const auto slot=OriginalShaderSlot(owner,id,ops);
  ops.WriteWord(slot,second?0u:value);
  ops.WriteWord(slot+4u,second?value:0u);
}
template<class Ops> void GetOriginalShaderPairSecond(std::uint32_t owner,std::uint32_t id,std::uint32_t out,Ops& ops) {
  ops.WriteWord(out,ops.ReadWord(OriginalShaderSlot(owner,id,ops)+4u));
}
} // namespace hulk::eor::source_fields
