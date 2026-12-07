#include "../native_port/src/eor_original_surface_object.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace hulk::eor::xdk;
static void Check(bool v){if(!v)std::abort();}
struct Reader {
  uint32_t address=0x1024;
  std::array<std::byte,16> bytes{};
  bool readable=true;
};
static bool Read(void* state,uint32_t address,std::byte* bytes,std::size_t size) noexcept {
  auto& r=*static_cast<Reader*>(state);
  if(!r.readable || address!=r.address || size!=r.bytes.size())return false;
  std::memcpy(bytes,r.bytes.data(),size);return true;
}
static void Write(Reader& reader,unsigned offset,uint32_t word){
  for(unsigned i=0;i<4u;++i)reader.bytes[offset+i]=std::byte((word>>(24u-8u*i))&255u);
}
int main(){
  constexpr uint32_t owner=0x100cu;
  uint64_t cases=0;
  // Exhaust every source base-tile field and encoding nibble, while
  // preserving logical image dimensions and native sample count.
  for(uint32_t sample=0;sample<4;++sample)for(uint32_t encoding=0;encoding<16;++encoding)
  for(uint32_t backing=0;backing<2048;++backing)for(uint32_t other:{0u,0xfff0f800u}) {
    const uint32_t info=(sample<<16u)|0x500u|other;
    const uint32_t format=(encoding<<16u)|backing|other;
    const uint32_t size=(1279u<<18u)|(719u<<3u)|7u;
    const auto d=DecodeUsaSurfaceObject(owner,info,format,size);
    Check(bool(d));Check(d->owner==owner && d->extent==(OriginalSurfaceExtent{1280,720}));
    Check(d->samples==(1u<<sample) && d->color_encoding==encoding &&
          d->depth_encoding==(encoding&1u));
    Check(MatchesLogicalSurface(*d,owner,{1280,720},1u<<sample,encoding,false));
    Check(MatchesLogicalSurface(*d,owner,{1280,720},1u<<sample,encoding&1u,true));
    Check(!MatchesLogicalSurface(*d,owner+4u,{1280,720},1u<<sample,encoding,false));
    Check(!MatchesLogicalSurface(*d,owner,{1280,800},1u<<sample,encoding,false));
    Check(!MatchesLogicalSurface(*d,owner,{1280,720},16u,encoding,false));
    Check(!MatchesLogicalSurface(*d,owner,{1280,720},1u<<sample,encoding^1u,false));
    // Independent logical identity does not depend on the backing words.
    // Cross-check a shadow when one exists; reject contradictory metadata.
    for(bool depth:{false,true}) {
      const auto code=depth?(encoding&1u):encoding;
      const OriginalLogicalSurfaceShape expected{{1280,720},1u<<sample,code};
      const auto no_shadow=ReadIndependentLogicalSurfaceShape(*d,owner,{1280,720},depth);
      const auto with_shadow=ReadIndependentLogicalSurfaceShape(*d,owner,{1280,720},depth,info,format);
      if(sample==3u)Check(!no_shadow && !with_shadow);
      else {
        Check(no_shadow==expected && with_shadow==expected);
        Check(!ReadIndependentLogicalSurfaceShape(*d,owner+4u,{1280,720},depth));
        Check(!ReadIndependentLogicalSurfaceShape(*d,owner,{1280,721},depth));
        Check(!ReadIndependentLogicalSurfaceShape(*d,owner,{1280,720},depth,info^(1u<<16u),format));
        Check(!ReadIndependentLogicalSurfaceShape(*d,owner,{1280,720},depth,info,format^(1u<<16u)));
      }
    }
    ++cases;
  }
  // The same original wrapper may return to its earlier geometry but
  // must acquire a fresh replay-local identity (A -> B -> A).
  for(uint32_t index=1;index<=65536u;++index) {
    const uint32_t replay=0xfffffffcu-4u*index;
    const auto source=DecodeUsaSurfaceObject(owner,0,0,(1279u<<18u)|(719u<<3u));
    auto desc=source;
    Check(desc && RemapLogicalSurfaceOwner(desc,owner,replay));
    Check(MatchesLogicalSurface(*desc,replay,{1280,720},1,0,false));
    Check(source->owner==owner);
    Check(!RemapLogicalSurfaceOwner(desc,owner,replay-4u));
    Check(!RemapLogicalSurfaceOwner(desc,replay,0));
    Check(desc->owner==replay);
  }
  std::optional<OriginalSurfaceObject> missing;
  Check(RemapLogicalSurfaceOwner(missing,0,0));
  Reader reader;
  Write(reader,0,0x00020500u);Write(reader,4,0x000700ffu);
  Write(reader,12,(639u<<18u)|(359u<<3u));
  const auto a=ReadUsaSurfaceObject(owner,Read,&reader);
  Check(a && a->samples==4u && a->color_encoding==7u &&
        a->extent==(OriginalSurfaceExtent{640,360}));
  reader.readable=false;Check(!ReadUsaSurfaceObject(owner,Read,&reader));
  Check(!ReadUsaSurfaceObject(0,Read,&reader));
  Check(!ReadUsaSurfaceObject(UINT32_MAX-3u,Read,&reader));
  Check(!DecodeUsaSurfaceObject(1,0,0,0));
  Check(!DecodeUsaSurfaceObject(owner,0,0,8192u<<18u));
  Check(!DecodeUsaSurfaceObject(owner,0,0,8192u<<3u));
  std::cout<<cases<<" source object descriptions independent of backing addresses\n";
}
