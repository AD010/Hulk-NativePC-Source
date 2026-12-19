#include "eor_xma_packet_stream.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using hulk::eor::audio::OriginalXmaFrame;
using hulk::eor::audio::OriginalXmaPacketStream;
constexpr std::uint32_t kPacketBits = 2048u * 8u;
constexpr std::uint32_t kPayloadBits = kPacketBits - 32u;

void PutBit(std::span<std::byte> target,std::uint32_t offset,std::uint32_t value) {
  const auto mask=static_cast<std::uint8_t>(0x80u>>(offset&7u));
  auto& byte=target[offset>>3u];
  auto v=std::to_integer<std::uint8_t>(byte);
  v=value?static_cast<std::uint8_t>(v|mask):static_cast<std::uint8_t>(v&~mask);
  byte=static_cast<std::byte>(v);
}
void PutBits(std::span<std::byte> target,std::uint32_t offset,
             std::uint32_t value,std::uint32_t count) {
  for(std::uint32_t i=0;i<count;++i)
    PutBit(target,offset+i,(value>>(count-i-1u))&1u);
}
std::uint32_t GetBit(std::span<const std::byte> source,std::uint32_t offset) {
  return (std::to_integer<std::uint8_t>(source[offset>>3u])>>(7u-(offset&7u)))&1u;
}
void CopyBits(std::span<const std::byte> source,std::uint32_t source_offset,
              std::span<std::byte> destination,std::uint32_t destination_offset,
              std::uint32_t count) {
  for(std::uint32_t i=0;i<count;++i)
    PutBit(destination,destination_offset+i,GetBit(source,source_offset+i));
}
std::array<std::byte,2048> Packet(std::uint32_t skip=0,std::uint32_t continued=0) {
  std::array<std::byte,2048> packet{};
  PutBits(packet,24,skip,8);
  PutBits(packet,6,continued,15);
  return packet;
}
bool EqualBits(std::span<const std::byte> expected,
               const std::vector<std::uint8_t>& actual,
               std::uint32_t count) {
  if(actual.size()!=(static_cast<std::size_t>(count)+7u)/8u)return false;
  for(std::uint32_t i=0;i<count;++i) {
    const auto a=GetBit(expected,i);
    const auto b=(actual[i>>3u]>>(7u-(i&7u)))&1u;
    if(a!=b)return false;
  }
  return true;
}

void TestSinglePacketFrame() {
  auto packet=Packet();
  PutBits(packet,32,16,15);
  PutBit(packet,47,0);
  OriginalXmaPacketStream stream(2);
  std::vector<OriginalXmaFrame> frames;
  assert(stream.valid());
  assert(stream.PushPacket(packet,frames));
  assert(frames.size()==1);
  assert(frames[0].stream_index==0);
  assert(frames[0].bit_count==16);
  assert(frames[0].bits.size()==2);
  assert(frames[0].bits[0]==0x00u);
  assert(frames[0].bits[1]==0x21u);
}

void TestFrameContinuesAcrossPacketBoundary() {
  constexpr std::uint32_t kFrameBits=17000;
  constexpr std::uint32_t kFirstChunk=kPayloadBits;
  constexpr std::uint32_t kRemainder=kFrameBits-kFirstChunk;
  static_assert(kRemainder==648u);
  std::vector<std::byte> encoded((kFrameBits+7u)/8u);
  PutBits(encoded,0,kFrameBits,15);
  for(std::uint32_t bit=15;bit<kFrameBits;++bit)
    PutBit(encoded,bit,((bit*17u+3u)&7u)<4u?1u:0u);

  auto first=Packet();
  CopyBits(encoded,0,first,32,kFirstChunk);
  auto second=Packet(0,kRemainder);
  CopyBits(encoded,kFirstChunk,second,32,kRemainder);
  PutBits(second,32u+kRemainder,16,15);
  PutBit(second,32u+kRemainder+15u,1);

  OriginalXmaPacketStream stream(2);
  std::vector<OriginalXmaFrame> frames;
  assert(stream.PushPacket(first,frames));
  assert(frames.empty());
  assert(stream.PushPacket(second,frames));
  assert(frames.size()==2);
  assert(frames[0].stream_index==0);
  assert(frames[0].bit_count==kFrameBits);
  assert(EqualBits(encoded,frames[0].bits,kFrameBits));
  assert(frames[1].bit_count==16);
}

void TestTerminalFrameDoesNotParseOrRetainPacketPadding() {
  OriginalXmaPacketStream stream(1);
  std::vector<OriginalXmaFrame> frames;

  auto first = Packet();
  PutBits(first, 32u, 16u, 15u);
  PutBit(first, 47u, 0u);  // no next frame: remaining bytes are packet padding

  // Padding happens to resemble a valid frame header. A frame walker must
  // obey the previous frame's terminal bit, not decode it as another frame.
  PutBits(first, 48u, 16u, 15u);
  PutBit(first, 63u, 1u);

  assert(stream.PushPacket(first, frames));
  assert(frames.size() == 1u);
  assert(frames[0].bit_count == 16u);
  assert(frames[0].bits[1] == 0x20u);

  // The padding must not have been saved as an open frame: this packet starts
  // a clean frame and is the only additional output.
  frames.clear();
  auto next = Packet();
  PutBits(next, 32u, 16u, 15u);
  PutBit(next, 47u, 0u);
  assert(stream.PushPacket(next, frames));
  assert(frames.size() == 1u);
  assert(frames[0].bit_count == 16u);
  assert(frames[0].bits[1] == 0x20u);
}

void TestInterleavedPacketOwnership() {
  OriginalXmaPacketStream stream(4);
  std::vector<OriginalXmaFrame> frames;
  auto first=Packet(1);
  PutBits(first,32,16,15);
  PutBit(first,47,1);
  auto second=Packet(0);
  PutBits(second,32,16,15);
  PutBit(second,47,0);
  auto third=Packet(0);
  PutBits(third,32,16,15);
  PutBit(third,47,1);

  assert(stream.valid());
  assert(stream.PushPacket(first,frames));
  assert(stream.PushPacket(second,frames));
  assert(stream.PushPacket(third,frames));
  assert(frames.size()==3);
  assert(frames[0].stream_index==0);
  assert(frames[1].stream_index==1);
  assert(frames[2].stream_index==0);
}


void TestRejectedPacketDoesNotCommitPartialFramesOrSchedulerState() {
  OriginalXmaPacketStream stream(4);
  std::vector<OriginalXmaFrame> frames;

  // Force WalkPacket to emit more than its per-packet limit. The old
  // implementation appended the first 64 frames and advanced packet
  // ownership before returning false for the 65th.
  auto malformed = Packet(1);
  for (std::uint32_t bit = 32u; bit + 16u <= kPacketBits; bit += 16u) {
    PutBits(malformed, bit, 16u, 15u);
    PutBit(malformed, bit + 15u, 1u);
  }

  OriginalXmaFrame sentinel;
  sentinel.stream_index = 99u;
  sentinel.bit_count = 8u;
  sentinel.bits = {0xA5u};
  frames.push_back(sentinel);

  assert(stream.valid());
  assert(!stream.PushPacket(malformed, frames));
  assert(frames.size() == 1u);
  assert(frames[0].stream_index == 99u);
  assert(frames[0].bit_count == 8u);
  assert(frames[0].bits.size() == 1u && frames[0].bits[0] == 0xA5u);

  // The rejected packet's skip count must not move stream 0 behind stream 1.
  frames.clear();
  auto follow_up = Packet();
  PutBits(follow_up, 32u, 16u, 15u);
  PutBit(follow_up, 47u, 1u);
  assert(stream.PushPacket(follow_up, frames));
  assert(frames.size() == 1u);
  assert(frames[0].stream_index == 0u);
}

void TestRejectInvalidInput() {
  OriginalXmaPacketStream zero_channels(0);
  OriginalXmaPacketStream valid(1);
  std::array<std::byte,2047> truncated{};
  std::vector<OriginalXmaFrame> frames;
  assert(!zero_channels.valid());
  assert(!zero_channels.PushPacket(truncated,frames));
  assert(valid.valid());
  assert(!valid.PushPacket(truncated,frames));
}

}  // namespace

int main() {
  static_assert(kPayloadBits==16352u);
  TestSinglePacketFrame();
  TestFrameContinuesAcrossPacketBoundary();
  TestTerminalFrameDoesNotParseOrRetainPacketPadding();
  TestInterleavedPacketOwnership();
  TestRejectedPacketDoesNotCommitPartialFramesOrSchedulerState();
  TestRejectInvalidInput();
  return 0;
}
