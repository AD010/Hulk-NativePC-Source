#pragma once
// Shared host Vulkan image type. This header contains no XDK, Xenos or
// original archive data structures and is usable by the native PC package path.
#include "RefCntAutoPtr.hpp"
#include "Texture.h"
#include "TextureView.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
namespace Diligent { struct IRenderDevice; struct ITexture; struct ITextureView; }
namespace hulk::eor::gpu {
enum class OriginalTextureColorSpace : uint8_t { Unknown=0, Linear, SRGB };
enum class OriginalTextureViewKind : uint8_t {
  Native2D=0, NativeX2DArray=1, Native1D=2, NativeCube=3
};
struct UploadedEorTexture {
  uint32_t original_texture_hash=0;
  uint32_t original_mip_levels=0;
  OriginalTextureViewKind view_kind=OriginalTextureViewKind::Native2D;
  Diligent::RefCntAutoPtr<Diligent::ITexture> host_texture;
  Diligent::RefCntAutoPtr<Diligent::ITextureView> replicated_r8_srv;
  bool InitializeReplicatedR8View();
  Diligent::ITextureView* SRV() const noexcept;
  struct MipViewCache {
    std::mutex mutex;
    std::array<Diligent::RefCntAutoPtr<Diligent::ITextureView>,16> views{};
  };
  std::shared_ptr<MipViewCache> mip_views=std::make_shared<MipViewCache>();
  uint32_t original_runtime_texture_guest_object=0;
  std::array<uint32_t,6> original_runtime_fetch{};
  Diligent::ITextureView* MipSuffixSRV(uint32_t base,uint32_t count) const;
  size_t upload_payload_bytes=0;
};
} // namespace hulk::eor::gpu
