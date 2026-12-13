#include "eor_draw_srb_cache_key.h"
#include "eor_recent_variant_cache.h"

#include <cassert>
#include <cstdint>
#include <string>
#include <utility>

using namespace hulk::eor::gpu;

static OriginalDrawSrbCacheKey MakeKey() {
  OriginalDrawSrbCacheKey key;
  key.pipeline_owner = 0x50000u;
  key.material = {0x1234u, 7u, 0x9988u, 2u, 0u, 0u, 0x1000u, 0u, 0u};
  OriginalDrawSrbSamplerKey sampler;
  sampler.texture_hash = 0xAABBCCDDu;
  sampler.fetch_register = 3u;
  sampler.uploaded_texture_hash = 0xAABBCCDDu;
  sampler.stage = 2u;
  sampler.view_kind = 1u;
  sampler.required_view_kind = 1u;
  sampler.variable = "HulkTexture2D_s3";
  sampler.fetch = {1u, 2u, 3u, 4u, 5u, 6u};
  sampler.uploaded_owner = 0x10000u;
  sampler.uploaded_srv = 0x20000u;
  sampler.world_anisotropy = 4;
  sampler.flags = 0x05u;
  sampler.ownership_flags = 0x07u;
  key.samplers.push_back(std::move(sampler));
  return key;
}

int main() {
  RecentVariantCache<OriginalDrawSrbCacheKey, int> cache(2u);
  const auto base = MakeKey();
  cache.Remember(base, 41);
  const auto* exact = cache.Find(base, [](int value) { return value == 41; });
  assert(exact && *exact == 41);

  auto check_miss = [&](OriginalDrawSrbCacheKey changed) {
    assert(cache.Find(changed, [](int) { return true; }) == nullptr);
  };
  auto changed = base; changed.pipeline_owner++; check_miss(changed);
  changed = base; changed.material[0]++; check_miss(changed);
  changed = base; changed.has_variant = true; check_miss(changed);
  changed = base; changed.variant[7]++; changed.has_variant = true; check_miss(changed);
  changed = base; changed.samplers[0].fetch[0]++; check_miss(changed);
  changed = base; changed.samplers[0].fetch[5]++; check_miss(changed);
  changed = base; changed.samplers[0].texture_hash++; check_miss(changed);
  changed = base; changed.samplers[0].fetch_register++; check_miss(changed);
  changed = base; changed.samplers[0].runtime_texture_guest_object++; check_miss(changed);
  changed = base; changed.samplers[0].uploaded_texture_hash++; check_miss(changed);
  changed = base; changed.samplers[0].uploaded_runtime_texture_guest_object++; check_miss(changed);
  changed = base; changed.samplers[0].uploaded_mip_levels++; check_miss(changed);
  changed = base; changed.samplers[0].stage++; check_miss(changed);
  changed = base; changed.samplers[0].view_kind++; check_miss(changed);
  changed = base; changed.samplers[0].required_view_kind++; check_miss(changed);
  changed = base; changed.samplers[0].flags++; check_miss(changed);
  changed = base; changed.samplers[0].ownership_flags++; check_miss(changed);
  changed = base; changed.samplers[0].world_anisotropy++; check_miss(changed);
  changed = base; changed.samplers[0].variable += "_other"; check_miss(changed);
  changed = base; changed.samplers[0].uploaded_owner++; check_miss(changed);
  changed = base; changed.samplers[0].uploaded_srv++; check_miss(changed);
  changed = base; changed.samplers[0].pc_prompt_view++; check_miss(changed);

  auto variant = base;
  variant.has_variant = true;
  variant.variant[3] = 0x55u;
  cache.Remember(variant, 52);
  assert(cache.Size() == 2u);
  assert(cache.Find(base, [](int) { return true; }) != nullptr);
  auto third = base; third.samplers[0].fetch[2] ^= 0x100u;
  cache.Remember(third, 63);
  assert(cache.Size() == 2u);
  assert(cache.Find(base, [](int) { return true; }) != nullptr);
  assert(cache.Find(variant, [](int) { return true; }) == nullptr);
  assert(cache.Find(third, [](int value) { return value == 63; }) != nullptr);
  return 0;
}
