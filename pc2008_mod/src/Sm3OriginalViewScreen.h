#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace hulkpc::sm3 {
struct OriginalViewScreen {
    std::array<uint32_t,4> uv{},msaa{};
    bool operator==(const OriginalViewScreen&)const noexcept=default;
};
// USA 82634B4C..82634C5C; PC 005C3170..005C329F.
// Original dimensions are signed positive target width/height. Nonzero
// configuration byte selects the original doubled-UV/offset branch.
// Force individual binary32 rounding; no reciprocal approximation.
inline bool BuildOriginalViewScreen(uint32_t width,uint32_t height,uint8_t mode,
                                    OriginalViewScreen& out) noexcept {
    if(!width||!height||width>8192||height>8192)return false;
    const float x=1.0f/static_cast<float>(width),y=1.0f/static_cast<float>(height);
    const float sx=mode?2.0f*x:x,sy=mode?2.0f*y:y;
    const auto b=[](float v){return std::bit_cast<uint32_t>(v);};
    OriginalViewScreen s;
    s.uv={b(sx),b(sy),b(sx*0.5f),b(sy*0.5f)};
    if(mode)s.msaa={b(x*0.5f),b(y*0.5f),b(x*-0.5f),b(y*-0.5f)};
    out=s;return true;
}
// CPU values are admitted only if both full vectors agree with the
// recovered producer for the exact active target and mode. Failure leaves
// previously witnessed slots untouched. Do not infer any other global.
template<class Snapshot>
bool WitnessOriginalViewScreen(const Snapshot& first,const Snapshot& second,
    uint32_t width,uint32_t height,uint8_t mode,Snapshot& witnessed) noexcept {
    OriginalViewScreen expected;
    if(!BuildOriginalViewScreen(width,height,mode,expected)||
       first.valid[18]!=1||first.valid[19]!=1||second.valid[18]!=1||second.valid[19]!=1||
       first.slots[18]!=expected.uv||second.slots[18]!=expected.uv||
       first.slots[19]!=expected.msaa||second.slots[19]!=expected.msaa)return false;
    witnessed.slots[18]=expected.uv;witnessed.slots[19]=expected.msaa;
    witnessed.valid[18]=witnessed.valid[19]=1;return true;
}
}
