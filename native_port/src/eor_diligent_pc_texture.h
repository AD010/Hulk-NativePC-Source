#pragma once
// Pure host Vulkan image object for the optional converted DDS cache.
// The production archive path uploads source-decoded textures through
// eor_diligent_xenos_textures without requiring this cache object.
#include "RefCntAutoPtr.hpp"
#include "Texture.h"
#include "TextureView.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
namespace Diligent { struct ITexture; struct ITextureView; }
namespace hulk::eor::gpu {
enum class NativePcTextureColorSpace : uint8_t { Unknown=0, Linear, SRGB };
enum class NativePcTextureViewKind : uint8_t { Texture2D=0, Cube=1 };
struct NativePcUploadedTexture {
  uint32_t source_resource_hash=0;
  uint32_t mip_levels=0;
  NativePcTextureViewKind view_kind=NativePcTextureViewKind::Texture2D;
  Diligent::RefCntAutoPtr<Diligent::ITexture> texture;
  Diligent::RefCntAutoPtr<Diligent::ITextureView> replicated_r8_srv;
  bool InitializeReplicatedR8View();
  Diligent::ITextureView* SRV() const noexcept;
  struct MipViewCache {
    std::mutex mutex;
    std::array<Diligent::RefCntAutoPtr<Diligent::ITextureView>,16> views{};
  };
  std::shared_ptr<MipViewCache> mip_views=std::make_shared<MipViewCache>();
  Diligent::ITextureView* MipSuffixSRV(uint32_t base,uint32_t count) const;
  size_t upload_payload_bytes=0;
};
} // namespace hulk::eor::gpu
