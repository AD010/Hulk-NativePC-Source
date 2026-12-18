#include "eor_fsb3_xma.h"
#include "eor_native_audio_xaudio2.h"
#include "eor_xma_packet_stream.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

// Adapted from TGP482/Xbox360XEXRecomp runtime/audio/xma_decoder.cpp,
// pinned at f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e (MIT).
// This adapter removes the XDK/kernel context and feeds PCM directly into
// Hulk's independent NativeXAudio2 mixer.

#if defined(_WIN32) && defined(HULK_NATIVE_FFMPEG_AVAILABLE)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <libavutil/samplefmt.h>
}
#include <cerrno>
#include <string_view>

namespace hulk::eor::audio {
namespace {
constexpr std::uint32_t kSamplesPerXmaFrame=512u;
constexpr std::uint32_t kWmaPacketBytes=4095u;
constexpr std::uint32_t kWmaPacketBits=kWmaPacketBytes*8u;
constexpr std::uint32_t kWmaHeaderBits=21u;
constexpr std::uint32_t kSequenceBits=4u;
constexpr std::uint32_t kWmaExtraBytes=18u;
constexpr std::uint32_t kDecodeFlagsOffset=14u;
constexpr std::uint16_t kDecodeFlags=0x10D6u;
constexpr std::uint32_t kXmaFlag=0x01000000u;
constexpr std::uint32_t kFsbDuplicateFlag=0x00008000u;
constexpr std::uint32_t kOtherCodecFlags=
    0x00000200u|0x00400000u|0x00800000u|0x02000000u|
    0x04000000u|0x08000000u|0x10000000u;

struct Api final {
  HMODULE codec_module=nullptr,util_module=nullptr;
#define HULK_AV_FN(name) decltype(&::name) name=nullptr
  HULK_AV_FN(avcodec_find_decoder);
  HULK_AV_FN(avcodec_alloc_context3);
  HULK_AV_FN(avcodec_open2);
  HULK_AV_FN(avcodec_free_context);
  HULK_AV_FN(avcodec_send_packet);
  HULK_AV_FN(avcodec_receive_frame);
  HULK_AV_FN(av_packet_alloc);
  HULK_AV_FN(av_packet_free);
  HULK_AV_FN(av_new_packet);
  HULK_AV_FN(av_packet_unref);
  HULK_AV_FN(av_frame_alloc);
  HULK_AV_FN(av_frame_free);
  HULK_AV_FN(av_channel_layout_default);
  HULK_AV_FN(av_mallocz);
#undef HULK_AV_FN
  template<class T> static bool Get(HMODULE module,const char* name,T& out) noexcept {
    out=reinterpret_cast<T>(GetProcAddress(module,name));return out!=nullptr;
  }
  bool Load() {
    const std::wstring c=L"avcodec-"+std::to_wstring(LIBAVCODEC_VERSION_MAJOR)+L".dll";
    const std::wstring u=L"avutil-"+std::to_wstring(LIBAVUTIL_VERSION_MAJOR)+L".dll";
    constexpr DWORD flags=LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32;
    util_module=LoadLibraryExW(u.c_str(),nullptr,flags);
    codec_module=LoadLibraryExW(c.c_str(),nullptr,flags);
    if(!util_module||!codec_module)return false;
    bool ok=true;
#define HULK_AV_GET(module,name) ok=Get(module,#name,name)&&ok
    HULK_AV_GET(codec_module,avcodec_find_decoder);
    HULK_AV_GET(codec_module,avcodec_alloc_context3);
    HULK_AV_GET(codec_module,avcodec_open2);
    HULK_AV_GET(codec_module,avcodec_free_context);
    HULK_AV_GET(codec_module,avcodec_send_packet);
    HULK_AV_GET(codec_module,avcodec_receive_frame);
    HULK_AV_GET(codec_module,av_packet_alloc);
    HULK_AV_GET(codec_module,av_packet_free);
    HULK_AV_GET(codec_module,av_new_packet);
    HULK_AV_GET(codec_module,av_packet_unref);
    HULK_AV_GET(util_module,av_frame_alloc);
    HULK_AV_GET(util_module,av_frame_free);
    HULK_AV_GET(util_module,av_channel_layout_default);
    HULK_AV_GET(util_module,av_mallocz);
#undef HULK_AV_GET
    return ok;
  }
};
const Api* Ffmpeg() {
  static Api api;static std::once_flag once;static bool loaded=false;
  std::call_once(once,[]{loaded=api.Load();});
  return loaded?&api:nullptr;
}
struct Session final {
  const Api* api=nullptr;
  AVCodecContext* context=nullptr;
  AVPacket* packet=nullptr;
  AVFrame* frame=nullptr;
  ~Session(){
    if(!api)return;
    if(frame)api->av_frame_free(&frame);
    if(packet)api->av_packet_free(&packet);
    if(context)api->avcodec_free_context(&context);
  }
  bool Open(const Fsb3Sample& s){
    api=Ffmpeg();if(!api)return false;
    const AVCodec* codec=api->avcodec_find_decoder(AV_CODEC_ID_WMAPRO);
    if(!codec)return false;
    context=api->avcodec_alloc_context3(codec);
    packet=api->av_packet_alloc();frame=api->av_frame_alloc();
    if(!context||!packet||!frame)return false;
    context->sample_rate=static_cast<int>(DecodeRate(s.rate));
    context->block_align=static_cast<int>(kWmaPacketBytes);
    api->av_channel_layout_default(&context->ch_layout,
        static_cast<int>(s.channels));
    context->extradata=static_cast<std::uint8_t*>(
        api->av_mallocz(kWmaExtraBytes+AV_INPUT_BUFFER_PADDING_SIZE));
    if(!context->extradata)return false;
    context->extradata_size=static_cast<int>(kWmaExtraBytes);
    context->extradata[0]=16u;
    context->extradata[kDecodeFlagsOffset]=static_cast<std::uint8_t>(kDecodeFlags&0xFFu);
    context->extradata[kDecodeFlagsOffset+1u]=static_cast<std::uint8_t>(kDecodeFlags>>8u);
    return api->avcodec_open2(context,codec,nullptr)>=0;
  }
  bool Append(std::vector<int16_t>& pcm,std::uint16_t channels){
    if(frame->format!=AV_SAMPLE_FMT_FLTP||frame->nb_samples<=0||
       frame->ch_layout.nb_channels<=0||!frame->extended_data||
       pcm.size()>kMaxNativePcmSamples)return false;
    const auto n=static_cast<std::size_t>(frame->nb_samples);
    if(n>(kMaxNativePcmSamples-pcm.size())/channels)return false;
    const int plane_count=frame->ch_layout.nb_channels;
    const auto start=pcm.size();pcm.resize(start+n*channels);
    for(int i=0;i<frame->nb_samples;++i){
      for(std::uint16_t ch=0;ch<channels;++ch){
        const int plane=(std::min)(static_cast<int>(ch),plane_count-1);
        if(!frame->extended_data[plane])return false;
        const auto* f=reinterpret_cast<const float*>(frame->extended_data[plane]);
        if(!std::isfinite(f[i]))return false;
        pcm[start+static_cast<std::size_t>(i)*channels+ch]=
            static_cast<std::int16_t>((std::clamp)(f[i],-1.0f,1.0f)*32767.0f);
      }
    }
    return true;
  }
  bool Drain(std::vector<int16_t>& pcm,std::uint16_t channels){
    for(unsigned n=0;n<1024u;++n){
      const int r=api->avcodec_receive_frame(context,frame);
      if(r==AVERROR(EAGAIN)||r==AVERROR_EOF)return true;
      if(r<0||!Append(pcm,channels))return false;
    }
    return false;
  }
  bool Decode(const OriginalXmaFrame& xma,std::uint16_t channels,
              std::uint32_t& sequence,std::vector<int16_t>& pcm){
    if(xma.stream_index!=0u||xma.bit_count<=15u||
       xma.bit_count>OriginalXmaPacketStream::kMaxFrameBits||
       xma.bits.size()!=(static_cast<std::size_t>(xma.bit_count)+7u)/8u||
       static_cast<std::uint64_t>(kWmaHeaderBits)+xma.bit_count>kWmaPacketBits)
      return false;
    const auto before=pcm.size();
    api->av_packet_unref(packet);
    if(api->av_new_packet(packet,static_cast<int>(kWmaPacketBytes))<0)return false;
    std::memset(packet->data,0,kWmaPacketBytes);
    const auto write=[](std::uint8_t* dst,std::uint32_t at,std::uint32_t bit){
      const auto mask=static_cast<std::uint8_t>(0x80u>>(at&7u));
      auto& v=dst[at>>3u];
      v=bit?static_cast<std::uint8_t>(v|mask):static_cast<std::uint8_t>(v&~mask);
    };
    for(std::uint32_t i=0;i<kSequenceBits;++i)
      write(packet->data,i,(sequence>>(kSequenceBits-i-1u))&1u);
    ++sequence;
    for(std::uint32_t i=0;i<xma.bit_count-1u;++i){
      const auto src=15u+i;
      const auto bit=(xma.bits[src>>3u]>>(7u-(src&7u)))&1u;
      write(packet->data,kWmaHeaderBits+i,bit);
    }
    int r=api->avcodec_send_packet(context,packet);
    if(r==AVERROR(EAGAIN)){
      if(!Drain(pcm,channels))return false;
      r=api->avcodec_send_packet(context,packet);
    }
    if(r<0||!Drain(pcm,channels))return false;
    const auto block=static_cast<std::size_t>(kSamplesPerXmaFrame)*channels;
    if(before>kMaxNativePcmSamples-block)return false;
    if(pcm.size()<before+block)pcm.resize(before+block,0);
    return pcm.size()<=kMaxNativePcmSamples;
  }
};
std::uint32_t DecodeRate(std::uint32_t rate) noexcept {
  if(rate>44100u)return 48000u;
  if(rate>32000u)return 44100u;
  if(rate>24000u)return 32000u;
  return 24000u;
}
bool ValidInput(const Fsb3Sample& s) noexcept {
  if((s.mode&kXmaFlag)==0u||(s.mode&kOtherCodecFlags)!=0u||
     (s.mode&kFsbDuplicateFlag)!=0u||
     (s.channels!=1u&&s.channels!=2u)||!s.frames||s.rate<4000u||s.rate>96000u||
     s.payload.empty()||s.payload.size()>(64u<<20u)||
     s.payload.size()%kOriginalXmaPacketBytes!=0u)return false;
  return static_cast<std::uint64_t>(s.frames)*s.channels<=kMaxNativePcmSamples;
}
} // namespace

std::optional<std::vector<int16_t>> DecodeOriginalFsb3Xma(const Fsb3Sample& s) noexcept {
  try {
    if(!ValidInput(s))return {};
    Session decoder;if(!decoder.Open(s))return {};
    OriginalXmaPacketStream stream(s.channels);if(!stream.valid())return {};
    const auto expected=static_cast<std::size_t>(s.frames)*s.channels;
    std::vector<int16_t> pcm;pcm.reserve(expected);
    std::vector<OriginalXmaFrame> frames;frames.reserve(OriginalXmaPacketStream::kMaxFramesPerPacket);
    std::uint32_t sequence=0;
    for(std::size_t at=0;at<s.payload.size();at+=kOriginalXmaPacketBytes){
      frames.clear();
      if(!stream.PushPacket(s.payload.subspan(at,kOriginalXmaPacketBytes),frames))return {};
      for(const auto& frame:frames)
        if(!decoder.Decode(frame,s.channels,sequence,pcm))return {};
    }
    if(pcm.size()<expected)return {};
    pcm.resize(expected);
    if(!ValidPcm16(pcm,s.rate,s.channels))return {};
    return pcm;
  }catch(...){return {};}
}
} // namespace hulk::eor::audio
#else
namespace hulk::eor::audio {
std::optional<std::vector<int16_t>> DecodeOriginalFsb3Xma(const Fsb3Sample&) noexcept {
  return {};
}
} // namespace hulk::eor::audio
#endif
