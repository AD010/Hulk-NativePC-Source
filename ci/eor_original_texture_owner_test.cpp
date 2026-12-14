#include "../native_port/src/eor_usa_material_textures.h"
#include "../native_port/src/eor_original_retained_texture.h"
#include "eor_engine_texture_identity_test.h"
#include "../native_port/src/eor_material_sampled_archive_keys.h"
#include "../native_port/src/eor_live_pass_selector.h"
#include <cassert>
#include <cstring>
#include <new>
#include <optional>
using namespace hulk::eor::xdk;
struct Memory {std::array<std::byte,1024> bytes{};};
bool Read(void* p,uint32_t at,std::byte* out,size_t n) noexcept {
  auto& b=static_cast<Memory*>(p)->bytes;
  if(at>b.size()||n>b.size()-at)return false;
  std::memcpy(out,b.data()+at,n);return true;
}
void Write(Memory& m,uint32_t at,uint32_t v) {
  for(unsigned i=0;i<4;++i)m.bytes[at+i]=std::byte(v>>(24u-8u*i));
}
static void TestRetainedTextureHistory() {
  int base1=0,base2=0;
  OriginalRetainedTextureHistory h;
  RetainedTextureWords fetch{2,0x1000,0x4002,0,0,0x200},header=fetch;
  RetainedTextureSlotSnapshot before{0x1234,fetch},after{0,fetch};
  for(uint32_t slot=0;slot<16;++slot) {
    auto call=h.Begin(&base1,0x10000,slot,0,before,header);
    assert(!h.Find(&base1,0x10000,slot,fetch));
    h.Finish(&base1,call,after);
    auto found=h.Find(&base1,0x10000,slot,fetch);
    assert(found && found->object==before.object && found->header==header);
    for(size_t w=0;w<6;++w)for(unsigned b=0;b<32;++b) {
      auto changed=fetch;changed[w]^=1u<<b;
      assert(!h.Find(&base1,0x10000,slot,changed));
    }
    auto again=h.Begin(&base1,0x10000,slot,0,after,{});
    h.Finish(&base1,again,after);assert(h.Find(&base1,0x10000,slot,fetch));
    auto nonnull=h.Begin(&base1,0x10000,slot,0x5678,after,{});
    h.Finish(&base1,nonnull,before);assert(!h.Find(&base1,0x10000,slot,fetch));
    auto a=h.Begin(&base1,0x10000,slot,0,before,header);
    auto b=h.Begin(&base1,0x10000,slot,0,before,header);
    h.Finish(&base1,b,after);h.Finish(&base1,a,after);
    assert(!h.Find(&base1,0x10000,slot,fetch));
    a=h.Begin(&base1,0x10000,slot,0,before,header);
    h.Finish(&base1,a,after);assert(h.Find(&base1,0x10000,slot,fetch));
    a=h.Begin(&base1,0x10000,slot,0,before,header);
    auto changed=after;changed.fetch[3]^=1;h.Finish(&base1,a,changed);
    assert(!h.Find(&base1,0x10000,slot,fetch));
  }
  auto a=h.Begin(&base1,0x10000,0,0,before,header);
  h.Reset();h.Finish(&base1,a,after);assert(!h.Find(&base1,0x10000,0,fetch));
  a=h.Begin(&base1,0x10000,0,0,before,header);
  auto b=h.Begin(&base2,0x10000,0,0,before,header);
  h.Finish(&base1,a,after);h.Finish(&base2,b,after);
  assert(!h.Find(&base1,0x10000,0,fetch));assert(h.Find(&base2,0x10000,0,fetch));
}
static void TestRetainedRuntimePixelBinding() {
  unsigned cases=0;
  // Real source history feeds the same candidate selector as the hook.
  int base=0;
  OriginalRetainedTextureHistory history;
  const RetainedTextureWords fetch{2,0x1000,0x4002,0,0,0x200};
  const RetainedTextureSlotSnapshot before{0x1234,fetch},after{0,fetch};
  for(uint32_t slot=0;slot<18u;++slot) {
    const auto call=history.Begin(&base,0x10000,slot,0,before,fetch);
    history.Finish(&base,call,after);
    for(bool header_matches:{false,true})for(bool fetch_matches:{false,true}) {
      auto actual=fetch;
      if(!fetch_matches)actual[3]^=1u;
      const auto witness=history.Find(&base,0x10000,slot,actual);
      const uint32_t candidate=witness && header_matches ? witness->object:0u;
      for(uint32_t direct:{0u,0x4321u})for(bool capture_ok:{false,true}) {
        uint32_t bound=direct;
        uint16_t mask=0x8000u;
        const uint16_t oldmask=mask;
        unsigned calls=0;
        const auto result=CaptureOriginalRuntimePixelBinding(bound,mask,slot,candidate,
            [&](uint32_t object)->std::optional<uint32_t>{
              ++calls;
              assert(object==(direct?direct:candidate));
              if(capture_ok)return object;
              return {};
            });
        const bool eligible=slot<16u && (direct || candidate);
        const bool success=eligible && capture_ok;
        assert(calls==unsigned(eligible));
        assert(bool(result)==success);
        if(success)assert(*result==(direct?direct:candidate));
        assert(bound==(direct?direct:success?candidate:0u));
        const uint16_t expected=success && !direct?uint16_t(oldmask|(1u<<slot)):oldmask;
        assert(mask==expected);
        ++cases;
      }
    }
  }
  for(uint32_t slot=0;slot<16u;++slot) {
    uint32_t bound=0;
    uint16_t mask=0;
    bool thrown=false;
    try {
      (void)CaptureOriginalRuntimePixelBinding(bound,mask,slot,0x1234u,
          [](uint32_t)->std::optional<uint32_t>{throw std::bad_alloc();});
    } catch(const std::bad_alloc&) {thrown=true;}
    assert(thrown && !bound && !mask);
    ++cases;
  }
  assert(cases==304u);
}

#include "eor_pixel_group_owners_test.h"
int main() {
  hulk::eor::tests::TestOriginalPixelGroupOwners();
  TestRetainedTextureHistory();
  TestRetainedRuntimePixelBinding();
  hulk::eor::tests::TestEngineTextureIdentity();
  {
    Memory m;
    auto make=[&](uint32_t asset,uint32_t wrapper,uint32_t hash,uint32_t bound) {
      Write(m,asset,0x82070CB8u);Write(m,asset+12,hash);
      Write(m,asset+20,wrapper);Write(m,wrapper+24,bound);
    };
    make(32,128,0x12345678,512);
    auto a=ReadOriginalTextureOwner(32,512,Read,&m);
    assert(a && a->hash==0x12345678u);
    OriginalTextureOwnerCache c;
    c.Remember(*a,Read,&m);assert(c.Find(512,Read,&m)==a);
    // Byte-identical guest VAs in another mapped image are not prior observations.
    Memory other=m;
    assert(!c.Find(512,Read,&other));
    assert(!c.Find(512,nullptr,&m) && !c.Find(512,Read,nullptr));
    c.Remember(*a,Read,&other);assert(c.Find(512,Read,&other)==a);
    assert(!c.Find(512,Read,&m));
    c.Reset();assert(!c.Find(512,Read,&other));
    c.Remember(*a,Read,&m);assert(c.Find(512,Read,&m)==a);
    Write(m,152,516);assert(!c.Find(512,Read,&m));
    make(256,384,0x87654321,512);
    auto b=ReadOriginalTextureOwner(256,512,Read,&m);
    assert(b);c.Remember(*b,Read,&m);assert(c.Find(512,Read,&m)==b);
    Write(m,152,512);c.Remember(*a,Read,&m);assert(!c.Find(512,Read,&m));
    // An unreadable competing owner is not proof of its disappearance.
    // A malformed active wrapper cannot authorize the other archive hash.
    Write(m,52,0xfffffff0u);assert(!c.Find(512,Read,&m));
    Write(m,52,128u);assert(!c.Find(512,Read,&m));
    Write(m,152,516);assert(c.Find(512,Read,&m)==b);
    c.Remember(*b,Read,&m);
    Write(m,152,512);assert(!c.Find(512,Read,&m));
    Write(m,408,0);assert(c.Find(512,Read,&m)==a);
    Write(m,152,516);assert(!c.Find(512,Read,&m));
    Write(m,152,512);assert(c.Find(512,Read,&m)==a);
    c.Reset();c.Remember(*a,Read,&m);assert(c.Find(512,Read,&m)==a);
    Write(m,32,0);assert(!c.Find(512,Read,&m));
  }

  // Particle2 supplies ERTexture objects directly, not the generic
  // material row. Cache only the real wrapper and matching live object.
  Memory particle;
  Write(particle,64u,0x8206b458u);
  Write(particle,124u,256u);Write(particle,128u,320u);
  Write(particle,140u,384u);Write(particle,136u,448u);
  for(unsigned i=0;i<4;++i) {
    const auto asset=256u+i*64u,wrapper=512u+i*64u;
    Write(particle,asset,0x82070CB8u);Write(particle,asset+12,0x11111111u+i);
    Write(particle,asset+20,wrapper);Write(particle,wrapper+24,800u+i*4u);
  }
  OriginalTextureOwnerCache particles;
  RememberOriginalParticleTextureOwners(64u,particles,Read,&particle);
  for(unsigned i=0;i<4;++i) {
    const auto found=particles.Find(800u+i*4u,Read,&particle);
    assert(found && found->hash==0x11111111u+i);
  }
  Write(particle,536u,900u);
  assert(!particles.Find(800u,Read,&particle));
  particles.Reset();Write(particle,64u,0u);
  RememberOriginalParticleTextureOwners(64u,particles,Read,&particle);
  assert(!particles.Find(900u,Read,&particle));
  Write(particle,64u,0x8206b458u);Write(particle,256u,0u);
  RememberOriginalParticleTextureOwners(64u,particles,Read,&particle);
  assert(!particles.Find(900u,Read,&particle) && particles.Find(804u,Read,&particle));

  // Particle2 may publish the active ERTexture wrapper while its original
  // parameter setter executes. The pre-call observation must remain inert
  // when the wrapper is not yet present; the post-call observation must
  // learn only the exact asset -> wrapper -> live XDK object that appeared.
  {
    Memory p;
    constexpr uint32_t particle_data=64u,asset=256u,wrapper=512u;
    constexpr uint32_t bound=0xf4142000u,hash=0x13579bdfu;
    Write(p,particle_data,0x8206b458u);
    Write(p,particle_data+60u,asset); // EParticleShaderData2 slot 0
    Write(p,asset,0x82070CB8u);
    Write(p,asset+12u,hash);
    OriginalTextureOwnerCache cache;
    RememberOriginalParticleTextureOwners(particle_data,cache,Read,&p);
    assert(!cache.Find(bound,Read,&p));
    // The authentic 82640930 -> 825F6D58 call-through publishes this
    // wrapper/resource pair; repeat the same source read after call-through.
    Write(p,asset+20u,wrapper);
    Write(p,wrapper+24u,bound);
    RememberOriginalParticleTextureOwners(particle_data,cache,Read,&p);
    assert((cache.Find(bound,Read,&p)==
        OriginalTextureOwner{asset,wrapper,bound,hash}));
    Write(p,wrapper+24u,bound+4u);
    assert(!cache.Find(bound,Read,&p));
  }

  // Actual Particle2 Draw slot 1 bound address from run350. The asset
  // records and resource hashes are synthetic regression fixtures.
  {
    constexpr uint32_t bound=0xf4142000u;
    Memory p;
    Write(p,32,0x82070CB8u);Write(p,44,0x12345678u);Write(p,52,128);Write(p,152,bound);
    Write(p,256,0x82070CB8u);Write(p,268,0x12345678u);Write(p,276,384);Write(p,408,bound);
    auto x=ReadOriginalTextureOwner(32,bound,Read,&p);
    auto y=ReadOriginalTextureOwner(256,bound,Read,&p);assert(x && y);
    OriginalTextureOwnerCache cache;cache.Remember(*x,Read,&p);cache.Remember(*y,Read,&p);
    assert(cache.Find(bound,Read,&p));
    Write(p,44,0x87654321u); // still bound, no observation of new identity
    assert(!cache.Find(bound,Read,&p));
    auto newer=ReadOriginalTextureOwner(32,bound,Read,&p);assert(newer);
    cache.Remember(*newer,Read,&p);assert(!cache.Find(bound,Read,&p));
    Write(p,408,0);assert(cache.Find(bound,Read,&p)==newer);
    Write(p,44,0x12345678u);assert(cache.Find(bound,Read,&p)==x);
    // Same resource hash, but a new unobserved wrapper must not be borrowed.
    Write(p,52,448);Write(p,472,bound);assert(!cache.Find(bound,Read,&p));
    auto wrapper=ReadOriginalTextureOwner(32,bound,Read,&p);assert(wrapper);
    cache.Remember(*wrapper,Read,&p);assert(cache.Find(bound,Read,&p)==wrapper);
    Write(p,472,0);assert(!cache.Find(bound,Read,&p));
  }

  // Lifecycle regression: load and a real active-wrapper replacement.
  // All memory is synthetic except the run350 XDK binding address.
  {
    Memory p; OriginalTextureOwnerCache cache;
    constexpr uint32_t asset=32u,old_wrapper=128u,new_wrapper=384u,bound=0xf4142000u,next=0xf4144000u,hash=0x12345678u;
    Write(p,asset,0x82070CB8u);Write(p,asset+12,hash);
    RememberOriginalTextureAsset(asset,cache,Read,&p);assert(!cache.Find(bound,Read,&p));
    Write(p,asset+20,old_wrapper);Write(p,old_wrapper+24,bound);
    RememberOriginalTextureAsset(asset,cache,Read,&p);
    assert((cache.Find(bound,Read,&p)==OriginalTextureOwner{asset,old_wrapper,bound,hash}));
    Write(p,asset+20,new_wrapper);Write(p,new_wrapper+24,next);
    assert(!cache.Find(bound,Read,&p)&&!cache.Find(next,Read,&p));
    RememberOriginalTextureAsset(asset,cache,Read,&p);
    assert((cache.Find(next,Read,&p)==OriginalTextureOwner{asset,new_wrapper,next,hash}));
    Write(p,asset+20,0u);assert(!cache.Find(next,Read,&p));
    Write(p,asset+20,old_wrapper);assert(cache.Find(bound,Read,&p));
    Memory other=p;assert(!cache.Find(bound,Read,&other));
    Write(other,asset,0u);RememberOriginalTextureAsset(asset,cache,Read,&other);
    assert(!cache.Find(bound,Read,&other));
    Write(other,asset,0x82070CB8u);Write(other,asset+12,0u);
    RememberOriginalTextureAsset(asset,cache,Read,&other);assert(!cache.Find(bound,Read,&other));
    Write(other,asset+12,hash);Write(other,asset+20,0xfffffff0u);
    RememberOriginalTextureAsset(asset,cache,Read,&other);assert(!cache.Find(bound,Read,&other));
    RememberOriginalTextureAsset(0xfffffff0u,cache,Read,&other);
    RememberOriginalTextureAsset(asset,cache,nullptr,&other);
    RememberOriginalTextureAsset(asset,cache,Read,nullptr);
    Write(other,asset+20,old_wrapper);RememberOriginalTextureAsset(asset,cache,Read,&other);
    assert(cache.Find(bound,Read,&other)&&!cache.Find(bound,Read,&p));
    Write(other,256,0x82070CB8u);Write(other,268,0x87654321u);Write(other,276,448u);Write(other,472,bound);
    RememberOriginalTextureAsset(256u,cache,Read,&other);assert(!cache.Find(bound,Read,&other));
    Write(other,276,0u);assert(cache.Find(bound,Read,&other));
  }

  // Original relocation receives an indirect handle; its +4 need not
  // survive call-through. Never register an inactive streaming wrapper.
  {
    Memory p; OriginalTextureOwnerCache cache;
    constexpr uint32_t asset=32u,handle=256u,wrapper=384u,other=448u;
    constexpr uint32_t old=0xf4142000u,next=0xf4144000u,hash=0x12345678u;
    Write(p,asset,0x82070CB8u);Write(p,asset+12,hash);
    Write(p,asset+20,wrapper);Write(p,asset+88,wrapper);
    Write(p,wrapper+24,old);Write(p,handle+4,asset);
    RememberOriginalTextureAsset(asset,cache,Read,&p);
    assert(cache.Find(old,Read,&p));
    auto witness=CaptureOriginalTextureRelocation(handle,Read,&p);
    assert(witness.asset==asset && witness.wrapper==wrapper);
    Write(p,handle+4,0u);Write(p,wrapper+24,next);
    assert(!cache.Find(old,Read,&p) && !cache.Find(next,Read,&p));
    RememberOriginalTextureRelocation(witness,cache,Read,&p);
    assert((cache.Find(next,Read,&p)==OriginalTextureOwner{asset,wrapper,next,hash}));
    cache.Reset();Write(p,asset+20,other);Write(p,other+24,old);
    RememberOriginalTextureRelocation(witness,cache,Read,&p);
    assert(!cache.Find(next,Read,&p) && !cache.Find(old,Read,&p));
    Write(p,asset+20,wrapper);Write(p,asset+88,other);
    RememberOriginalTextureRelocation(witness,cache,Read,&p);
    assert(!cache.Find(next,Read,&p));
    Write(p,asset+88,wrapper);Write(p,asset,0u);
    RememberOriginalTextureRelocation(witness,cache,Read,&p);
    assert(!cache.Find(next,Read,&p));
    Write(p,asset,0x82070CB8u);Write(p,asset+12,0u);
    RememberOriginalTextureRelocation(witness,cache,Read,&p);
    assert(!cache.Find(next,Read,&p));
    Write(p,asset+12,hash);Write(p,handle+4,asset);
    Write(p,asset+88,0xfffffff0u);
    assert(!CaptureOriginalTextureRelocation(handle,Read,&p).asset);
    Write(p,asset+88,wrapper);
    assert(!CaptureOriginalTextureRelocation(0xfffffffcu,Read,&p).asset);
    assert(!CaptureOriginalTextureRelocation(handle,nullptr,&p).asset);
    assert(!CaptureOriginalTextureRelocation(handle,Read,nullptr).asset);
    Write(p,handle+4,0xfffffff0u);
    assert(!CaptureOriginalTextureRelocation(handle,Read,&p).asset);
    RememberOriginalTextureRelocation({0xfffffff0u,wrapper},cache,Read,&p);
    RememberOriginalTextureRelocation({asset,0xfffffff0u},cache,Read,&p);
    RememberOriginalTextureRelocation(witness,cache,Read,&p);
    assert(cache.Find(next,Read,&p));
    Memory different=p;assert(!cache.Find(next,Read,&different));
  }

  // A destroyed asset may be reconstructed with identical guest words.
  // Old evidence must not reappear unless the new lifetime is observed.
  {
    Memory p; OriginalTextureOwnerCache cache;
    constexpr uint32_t asset=32u,peer=256u,wrapper=384u,other=448u;
    constexpr uint32_t bound=0xf4142000u,next=0xf4144000u;
    Write(p,asset,0x82070CB8u);Write(p,asset+12,1u);Write(p,asset+20,wrapper);
    Write(p,wrapper+24,bound);RememberOriginalTextureAsset(asset,cache,Read,&p);
    Write(p,wrapper+24,next);RememberOriginalTextureAsset(asset,cache,Read,&p);
    Write(p,peer,0x82070CB8u);Write(p,peer+12,2u);Write(p,peer+20,other);
    Write(p,other+24,next);RememberOriginalTextureAsset(peer,cache,Read,&p);
    assert(!cache.Find(next,Read,&p));
    Memory different=p;cache.ForgetDestroyedAsset(asset,&different);
    assert(!cache.Find(next,Read,&p));
    cache.ForgetDestroyedAsset(asset,&p);
    Write(p,asset,0u); // source destruction completes
    assert(cache.Find(next,Read,&p)->asset==peer);
    Write(p,asset,0x82070CB8u);Write(p,wrapper+24,bound);
    assert(!cache.Find(bound,Read,&p));
    RememberOriginalTextureAsset(asset,cache,Read,&p);
    assert(cache.Find(bound,Read,&p)->asset==asset);
    cache.ForgetDestroyedAsset(asset,&p);cache.ForgetDestroyedAsset(asset,&p);
    // More than the entire cache capacity can be used sequentially.
    for(uint32_t i=0;i<9000u;++i) {
      const uint32_t address=0xe0000000u+4u*i;
      Write(p,wrapper+24,address);RememberOriginalTextureAsset(asset,cache,Read,&p);
      const auto current=cache.Find(address,Read,&p);assert(current && current->asset==asset);
      cache.ForgetDestroyedAsset(asset,&p);assert(!cache.Find(address,Read,&p));
    }
    // More than eight identities at one address saturates the entry.
    // Forgetting an owner cannot recover observations we failed to retain.
    Write(p,wrapper+24,bound);
    for(uint32_t i=1;i<=9u;++i) {
      Write(p,asset+12,i);RememberOriginalTextureAsset(asset,cache,Read,&p);
    }
    assert(!cache.Find(bound,Read,&p));cache.ForgetDestroyedAsset(asset,&p);
    RememberOriginalTextureAsset(asset,cache,Read,&p);assert(!cache.Find(bound,Read,&p));
    cache.Reset();RememberOriginalTextureAsset(asset,cache,Read,&p);
    assert(cache.Find(bound,Read,&p));
  }

  // Source material binds independent of the pass's state-write mask.
  // Both live object identities must match, not just the sampler slot.
  Memory row;
  Write(row,32,0u); // selector word
  constexpr uint32_t context=64,record=320,groups=352,parameters=384;
  Write(row,context+232,0u);Write(row,context+188,1u);
  Write(row,context+184,record);Write(row,context+164,1u);
  Write(row,context+160,groups);
  Write(row,record,0u);Write(row,record+8,0x00010000u);
  Write(row,groups,(2u<<9)|3u); // two texture parameters, slots 3 and 4
  Write(row,parameters,480u);Write(row,parameters+16,544u);
  Write(row,480,0x82070CB8u);Write(row,492,0x13572468u);Write(row,500,608u);
  Write(row,544,0x82070CB8u);Write(row,556,0x24681357u);Write(row,564,672u);
  Write(row,632,768u);Write(row,696,832u);
  std::array<uint32_t,16> bound{};bound[3]=768u;bound[4]=832u;
  row.bytes[900]=std::byte{3};
  const auto writes=ReadUsaPassSamplerSlots(900,0,1,Read,&row);
  assert(writes && *writes==(1u<<3));
  OriginalTextureOwners owners{};
  auto keys=ReadUsaMaterialPixelTextures(context,32,parameters,bound,Read,&row,&owners);
  assert(keys[3]==0x13572468u && keys[4]==0x24681357u && owners[4].asset==544u);
  // A null software pointer normally suppresses this row lookup. When
  // the actual SetTexture(NULL) witness retains its object and fetch,
  // the same descriptor can prove its archive owner without a cache hit.
  const auto material_row=[&](const std::array<uint32_t,16>& slots,
      OriginalTextureOwners* output) noexcept {
    return ReadUsaMaterialPixelTextures(context,32,parameters,slots,Read,&row,output);
  };
  for(uint32_t slot=0;slot<17u;++slot) {
    for(uint32_t object:{0u,768u,832u,836u}) {
      const auto owner=ReadOriginalMaterialSlotOwner(slot,object,material_row);
      const bool matched=(slot==3u && object==768u)||(slot==4u && object==832u);
      assert(bool(owner)==matched);
      if(owner)assert(owner->xdk==object && owner->hash==(slot==3u?0x13572468u:0x24681357u));
    }
  }
  Write(row,696u,836u);
  assert(!ReadOriginalMaterialSlotOwner(4u,832u,material_row));
  assert(ReadOriginalMaterialSlotOwner(4u,836u,material_row));
  Write(row,696u,832u);
  Write(row,parameters+16u,0u);
  assert(!ReadOriginalMaterialSlotOwner(4u,832u,material_row));
  Write(row,parameters+16u,544u);
  // A reader that returns a mismatched owner/key is never accepted.
  const auto inconsistent=[](const auto&,OriginalTextureOwners* output) noexcept {
    OriginalPixelTextureKeys result{};result[4]=1u;
    (*output)[4]={544u,672u,832u,2u};return result;
  };
  assert(!ReadOriginalMaterialSlotOwner(4u,832u,inconsistent));
  const auto sampled=SelectOriginalSampledArchiveKeys(keys,(1u<<3)|(1u<<4));
  assert(sampled && sampled->mask==24u && sampled->keys==keys);
  assert(!SelectOriginalSampledArchiveKeys(keys,0u));
  const auto single=SelectOriginalSampledArchiveKeys(keys,1u<<4);
  assert(single && single->keys[3]==0u && single->keys[4]==keys[4]);
  bound[4]=836u; // stale/mismatched material resource must not authorize an archive hint
  keys=ReadUsaMaterialPixelTextures(context,32,parameters,bound,Read,&row,&owners);
  assert(keys[4]==0u && !owners[4].asset);
  assert(!SelectOriginalSampledArchiveKeys(keys,24u));

  // The observed setter is one-based; the actual engine field is zero-based.
  Write(row,context+232u,0u);
  assert(OriginalLivePassMatches(context,1u,Read,&row));
  assert(!OriginalLivePassMatches(context,0u,Read,&row));
  assert(!OriginalLivePassMatches(context,2u,Read,&row));
  Write(row,context+232u,2u);
  assert(OriginalLivePassMatches(context,3u,Read,&row));
  assert(!OriginalLivePassMatches(context,1u,Read,&row));
  assert(!OriginalLivePassMatches(900u,1u,Read,&row));
  assert(!OriginalLivePassMatches(UINT32_MAX-231u,1u,Read,&row));
  assert(!OriginalLivePassMatches(0u,1u,Read,&row));
}
