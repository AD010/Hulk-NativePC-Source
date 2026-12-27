#include "eor_xma2_packet.h"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <vector>

using namespace hulk::eor::audio;

static void WriteBits(std::span<std::byte> out, std::uint32_t at,
                      std::uint32_t count, std::uint32_t value) {
  for (std::uint32_t i=0;i<count;++i) {
    const auto bit=(value>>(count-1u-i))&1u;
    const auto pos=at+i, bi=pos>>3u, shift=7u-(pos&7u);
    auto v=std::to_integer<std::uint8_t>(out[bi]);
    const auto mask=static_cast<std::uint8_t>(1u<<shift);
    out[bi]=std::byte(bit?static_cast<std::uint8_t>(v|mask):static_cast<std::uint8_t>(v&~mask));
  }
}
static void WriteHeader(std::span<std::byte> p,std::uint8_t frames,std::uint16_t offset,
                        std::uint8_t metadata,std::uint8_t skip) {
  const std::uint32_t w=(std::uint32_t(frames)<<26u)|(std::uint32_t(offset)<<11u)|
                        (std::uint32_t(metadata)<<8u)|skip;
  p[0]=std::byte(w>>24u);p[1]=std::byte(w>>16u);p[2]=std::byte(w>>8u);p[3]=std::byte(w);
}
static void WriteBe32(std::span<std::byte> p,std::size_t i,std::uint32_t v) {
  p[i]=std::byte(v>>24u);p[i+1]=std::byte(v>>16u);p[i+2]=std::byte(v>>8u);p[i+3]=std::byte(v);
}
static std::uint16_t RefLength(std::span<const std::byte> p,std::uint32_t bit) {
  const auto at=bit/8u, shift=bit%8u;
  if(shift<2u) {
    const auto r=(std::uint32_t(std::to_integer<std::uint8_t>(p[at]))<<8u)|
                  std::to_integer<std::uint8_t>(p[at+1u]);
    return static_cast<std::uint16_t>((r>>(1u-shift))&0x7fffu);
  }
  const auto r=(std::uint32_t(std::to_integer<std::uint8_t>(p[at]))<<16u)|
                (std::uint32_t(std::to_integer<std::uint8_t>(p[at+1u]))<<8u)|
                std::to_integer<std::uint8_t>(p[at+2u]);
  return static_cast<std::uint16_t>((r>>(9u-shift))&0x7fffu);
}
static void TestStreamAwareFrameExtractionAcrossInterleavedPacketChain() {
  constexpr std::size_t n = Xma2PacketReader::kPacketBytes;
  constexpr std::uint32_t frame_start = 16380u;
  std::vector<std::byte> block(3u * n);
  auto packet0 = std::span<std::byte>(block).subspan(0u, n);
  auto packet1 = std::span<std::byte>(block).subspan(n, n);
  auto packet2 = std::span<std::byte>(block).subspan(2u * n, n);

  std::fill(packet1.begin(), packet1.end(), std::byte{0xA5});
  WriteHeader(packet0, 1u, 16348u, 1u, 1u);  // packet 0 -> stream packet 2
  WriteHeader(packet1, 1u, 0u, 1u, 0u);      // interleaved, unrelated stream
  WriteHeader(packet2, 1u, 508u, 1u, 0u);    // next frame begins at bit 540

  std::array<std::byte, 64> expected{};
  WriteBits(expected, 0u, 15u, 512u);
  for (std::uint32_t bit = 15u; bit < 512u; ++bit) {
    WriteBits(expected, bit, 1u, ((bit * 13u + 7u) >> 1u) & 1u);
  }

  const auto first_four = static_cast<std::uint32_t>(
      (std::to_integer<std::uint8_t>(expected[0]) >> 4u) & 0x0Fu);
  WriteBits(packet0, frame_start, 4u, first_four);
  for (std::uint32_t bit = 4u; bit < 512u; ++bit) {
    const auto source_byte = std::to_integer<std::uint8_t>(expected[bit >> 3u]);
    const auto source_bit = (source_byte >> (7u - (bit & 7u))) & 1u;
    WriteBits(packet2, 32u + bit - 4u, 1u, source_bit);
  }

  const auto descriptor =
      Xma2PacketReader::DescribeFrame(block, 0u, frame_start);
  assert(descriptor);
  assert(descriptor->frame_length_bits == 512u);
  assert(descriptor->padding_start_bits == 4u);
  assert(descriptor->padding_end_bits == 4u);
  assert(descriptor->decoder_packet_bytes == 66u);
  assert(descriptor->end_packet_index == 2u);
  assert(descriptor->end_bit_offset == 540u);

  std::array<std::byte, 68> output{};
  output.fill(std::byte{0xCC});
  assert(Xma2PacketReader::WriteDecoderFramePacket(
      block, 0u, frame_start, output));
  assert(output[0] == std::byte{0x90});
  for (std::uint32_t bit = 0; bit < 512u; ++bit) {
    const auto expected_byte =
        std::to_integer<std::uint8_t>(expected[bit >> 3u]);
    const auto expected_bit =
        (expected_byte >> (7u - (bit & 7u))) & 1u;
    const std::uint32_t output_position = 8u + 4u + bit;
    const auto output_byte =
        std::to_integer<std::uint8_t>(output[output_position >> 3u]);
    const auto output_bit =
        (output_byte >> (7u - (output_position & 7u))) & 1u;
    assert(output_bit == expected_bit);
  }
  assert(output[66] == std::byte{0xCC});
  assert(output[67] == std::byte{0xCC});

  std::array<std::byte, 65> too_small{};
  too_small.fill(std::byte{0x5A});
  assert(!Xma2PacketReader::WriteDecoderFramePacket(
      block, 0u, frame_start, too_small));
  for (const auto value : too_small) assert(value == std::byte{0x5A});
}

static void TestStreamAwareFrameExtractionRejectsUnavailableContinuation() {
  constexpr std::size_t n = Xma2PacketReader::kPacketBytes;
  std::vector<std::byte> block(2u * n);
  WriteHeader(std::span<std::byte>(block).subspan(0u, n), 1u, 16348u, 1u, 1u);
  // SkipCount + 1 points to packet 2, which is outside this two-packet block.
  assert(!Xma2PacketReader::DescribeFrame(block, 0u, 16380u));
  std::array<std::byte, 66> output{};
  output.fill(std::byte{0x7B});
  assert(!Xma2PacketReader::WriteDecoderFramePacket(
      block, 0u, 16380u, output));
  for (const auto value : output) assert(value == std::byte{0x7B});

  // A frame cannot start exactly after the current physical packet. Do not
  // reinterpret the next stream packet's 4-byte header as a frame-length field.
  WriteHeader(std::span<std::byte>(block).subspan(0u, n), 1u, 16352u, 1u, 0u);
  WriteHeader(std::span<std::byte>(block).subspan(n, n), 1u, 0u, 1u, 0u);
  assert(!Xma2PacketReader::DescribeFrame(block, 0u, 16384u));
  output.fill(std::byte{0x7B});
  assert(!Xma2PacketReader::WriteDecoderFramePacket(
      block, 0u, 16384u, output));
  for (const auto value : output) assert(value == std::byte{0x7B});
}

int main() {
  {
    std::array<std::byte,4> p{std::byte{0x30},std::byte{0x10},std::byte{0x79},std::byte{0x02}};
    const auto h=Xma2PacketReader::ReadPacketHeader(p);
    assert(h&&h->frame_count==12u&&h->first_frame_offset_in_data_bits==527u&&
           h->metadata==1u&&h->packet_skip_count==2u&&h->FirstFrameBitOffset()==559u);
    assert(!Xma2PacketReader::ReadPacketHeader(std::span<const std::byte>(p).first(3)));
  }
  {
    std::array<std::byte,128> p{};std::uint32_t state=0xC001D00Du;
    for(auto& b:p){state=state*1664525u+1013904223u;b=std::byte((state>>24u)&255u);}
    for(std::uint32_t bit=0;bit<=p.size()*8u-15u;++bit) {
      const auto actual=Xma2PacketReader::ReadFrameLengthBits(p,bit);
      assert(actual&&*actual==RefLength(p,bit));
    }
    assert(!Xma2PacketReader::ReadFrameLengthBits(std::span<const std::byte>(p).first(1),0));
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(3u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),1,0,1,1);
    WriteHeader(std::span<std::byte>(b).subspan(n,n),1,0,1,0);
    WriteHeader(std::span<std::byte>(b).subspan(2*n,n),2,0,1,0);
    WriteBits(b,2u*std::uint32_t(n*8u)+32u,15u,512u);
    const auto pos=Xma2PacketReader::FindFrameBitPosition(b,0,2);
    assert(pos&&*pos==2u*n*8u+544u);
    const auto other_stream=Xma2PacketReader::FindFrameBitPosition(b,1,0);
    assert(other_stream&&*other_stream==n*8u+32u);
    const auto last=Xma2PacketReader::FindLastFrameBitPosition(b,0);
    assert(last&&*last==2u*n*8u+544u);
    const auto sample=Xma2PacketReader::FindDecodePositionForSample(b,0,2u*512u+3u*128u+17u);
    assert(sample&&sample->bit_offset==*pos&&sample->subframe==3u);
    assert(!Xma2PacketReader::FindFrameBitPosition(b,3,0));
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(2u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),1,15968,1,0);
    WriteHeader(std::span<std::byte>(b).subspan(n,n),1,40,1,0);
    const auto first=Xma2PacketReader::FindFrameBitPosition(b,0,0);
    const auto second=Xma2PacketReader::FindFrameBitPosition(b,0,1);
    assert(first&&*first==16000u);
    assert(second&&*second==n*8u+72u);
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(257u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),1,0,1,0xFF);
    WriteHeader(std::span<std::byte>(b).subspan(256u*n,n),1,0,1,0);
    const auto second=Xma2PacketReader::FindFrameBitPosition(b,0,1);
    const auto last=Xma2PacketReader::FindLastFrameBitPosition(b,0);
    assert(second&&*second==256u*n*8u+32u);
    assert(last&&*last==256u*n*8u+32u);
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(2u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),1,0,1,0xFF);
    assert(!Xma2PacketReader::FindFrameBitPosition(b,0,1));
    const auto last=Xma2PacketReader::FindLastFrameBitPosition(b,0);
    assert(last&&*last==32u);
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(3u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),2,0,1,1);
    WriteHeader(std::span<std::byte>(b).subspan(n,n),2,0,1,1);
    WriteHeader(std::span<std::byte>(b).subspan(2*n,n),0,0,1,1);
    WriteBits(b,32,15,512);
    const auto last=Xma2PacketReader::FindLastFrameBitPosition(b,0);
    assert(last&&*last==544u);
    WriteHeader(std::span<std::byte>(b).subspan(2*n,n),0,0,0,1);
    assert(!Xma2PacketReader::FindLastFrameBitPosition(b,0));
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(4u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),1,0,1,2); // next stream packet is #3
    WriteHeader(std::span<std::byte>(b).subspan(3*n,n),0,0,1,0); // trailing empty packet
    const auto last=Xma2PacketReader::FindLastFrameBitPosition(b,0);
    assert(last&&*last==32u);
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(n);
    WriteHeader(b,1,0,0,0xFF); // invalid XMA2 metadata is still rejected
    assert(!Xma2PacketReader::FindFrameBitPosition(b,0,0));
    assert(!Xma2PacketReader::FindLastFrameBitPosition(b,0));
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(n);
    WriteHeader(b,2,16352,1,0); // first frame offset would be exactly packet end
    assert(!Xma2PacketReader::FindFrameBitPosition(b,0,0));
    assert(!Xma2PacketReader::FindLastFrameBitPosition(b,0));
  }
  {
    std::array<std::byte,12> table{};WriteBe32(table,0,512);WriteBe32(table,4,1024);WriteBe32(table,8,1536);
    const auto first=Xma2PacketReader::FindBlockContainingSample(table,0);
    const auto boundary=Xma2PacketReader::FindBlockContainingSample(table,512);
    const auto last=Xma2PacketReader::FindBlockContainingSample(table,1535);
    assert(first&&first->block_index==0&&first->sample_offset==0);
    assert(boundary&&boundary->block_index==1&&boundary->sample_offset==0);
    assert(last&&last->block_index==2&&last->sample_offset==511);
    assert(!Xma2PacketReader::FindBlockContainingSample(table,1536));
    WriteBe32(table,4,256);assert(!Xma2PacketReader::FindBlockContainingSample(table,100));
  }
  TestStreamAwareFrameExtractionAcrossInterleavedPacketChain();
  TestStreamAwareFrameExtractionRejectsUnavailableContinuation();
  std::cout<<"Hulk NativePC pure XMA2 packet-reader tests passed\n";
}
