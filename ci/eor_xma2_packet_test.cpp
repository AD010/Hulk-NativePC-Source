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
    WriteHeader(std::span<std::byte>(b).subspan(3*n,n),0,0,0,0xFF); // trailing sentinel
    const auto last=Xma2PacketReader::FindLastFrameBitPosition(b,0);
    assert(last&&*last==32u);
  }
  {
    constexpr std::size_t n=Xma2PacketReader::kPacketBytes;
    std::vector<std::byte> b(2u*n);
    WriteHeader(std::span<std::byte>(b).subspan(0,n),1,0,0,0xFF); // skip sentinel ignores metadata/data
    WriteHeader(std::span<std::byte>(b).subspan(n,n),1,40,1,0);
    const auto first=Xma2PacketReader::FindFrameBitPosition(b,0,0);
    assert(first&&*first==n*8u+72u);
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
  std::cout<<"Hulk NativePC pure XMA2 packet-reader tests passed\n";
}
