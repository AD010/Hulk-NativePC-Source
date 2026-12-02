#pragma once
#include "../bridge/tools/DdsCacheFormat.h"
#include "TextureDimensionPolicy.h"

namespace hulkpc::texturecache {
// Preserve authentic BC blocks; never resample or invent missing mips.
// The original PC request remains the minimum supported image shape.
inline bool LimitReplacementMips(const std::vector<uint8_t>& source,
    const dds::Info& original, uint32_t deviceWidth, uint32_t deviceHeight,
    uint32_t userLimit, bool same, std::vector<uint8_t>& trimmed,
    dds::Info& selected) {
  dds::Info candidate{};
  if(!dds::Parse(source.data(),source.size(),candidate) ||
     !dds::Upgrade(original,candidate,same))return false;
  size_t offset=128;
  const uint32_t block=candidate.format==0x31545844u ? 8u : 16u;
  const auto mipBytes=[&](uint32_t w,uint32_t h){
    return size_t((w+3)/4)*((h+3)/4)*block;
  };
  while(!FitsTextureDimensions(candidate.width,candidate.height,
          deviceWidth,deviceHeight,userLimit)) {
    if(candidate.levels<=1)return false;
    offset+=mipBytes(candidate.width,candidate.height);
    candidate.width=candidate.width>1 ? candidate.width/2 : 1;
    candidate.height=candidate.height>1 ? candidate.height/2 : 1;
    --candidate.levels;
  }
  if(!dds::Upgrade(original,candidate,same))return false;
  if(offset==128) {trimmed.clear();selected=candidate;return true;}
  std::vector<uint8_t> result(source.begin(),source.begin()+128);
  result.insert(result.end(),source.begin()+offset,source.end());
  auto put=[&](size_t at,uint32_t v){
    for(unsigned i=0;i<4;++i)result[at+i]=uint8_t(v>>(8*i));
  };
  uint32_t flags=dds::U32(result.data()+8);
  flags=(flags&~0x8u)|0x80000u; // DDSD_LINEARSIZE, not DDSD_PITCH
  uint32_t caps=dds::U32(result.data()+108)|0x1000u; // DDSCAPS_TEXTURE
  if(candidate.levels>1){flags|=0x20000u;caps|=0x400008u;}
  else{flags&=~0x20000u;caps&=~0x400008u;}
  put(8,flags);put(12,candidate.height);put(16,candidate.width);
  put(20,static_cast<uint32_t>(mipBytes(candidate.width,candidate.height)));
  put(28,candidate.levels);put(108,caps);
  dds::Info verified{};
  if(!dds::Parse(result.data(),result.size(),verified))return false;
  trimmed.swap(result);selected=verified;return true;
}
// Retry only after a driver allocation failure, and at most once per source.
// The fallback is an existing source mip chain, not a generated downscale.
enum class CandidateLoadResult { Accepted, Rejected, RetrySmaller };
template<class LoadCandidate>
inline bool TryReplacementMipCandidates(const std::vector<uint8_t>& source,
    const void* originalData,size_t originalSize,const dds::Info& original,
    uint32_t deviceWidth,uint32_t deviceHeight,uint32_t userLimit,bool same,
    LoadCandidate load) {
  if(!originalData || originalSize<128)return false;
  std::vector<uint8_t> trimmed;
  dds::Info selected{};
  if(!LimitReplacementMips(source,original,deviceWidth,deviceHeight,userLimit,
                           same,trimmed,selected))return false;
  for(unsigned attempt=0;attempt<2;++attempt) {
    const auto& bytes=trimmed.empty()?source:trimmed;
    if(selected.width==original.width && selected.height==original.height &&
       bytes.size()==originalSize && std::memcmp(bytes.data()+128,
         static_cast<const uint8_t*>(originalData)+128,originalSize-128)==0)return false;
    const auto status=load(bytes,selected);
    if(status==CandidateLoadResult::Accepted)return true;
    if(status!=CandidateLoadResult::RetrySmaller || attempt==1 || selected.levels<=1)return false;
    const uint32_t nextWidth=selected.width>1?selected.width/2:1;
    const uint32_t nextHeight=selected.height>1?selected.height/2:1;
    if(!LimitReplacementMips(source,original,nextWidth,nextHeight,0,same,
                             trimmed,selected) || trimmed.empty())return false;
  }
  return false;
}
}
