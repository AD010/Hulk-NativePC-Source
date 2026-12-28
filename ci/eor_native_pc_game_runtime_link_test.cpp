#include "../native_port/src/eor_native_pc_game_runtime.h"

#include <filesystem>
#include <memory>
#include <vector>

namespace {
using namespace hulk::eor::world;

using RuntimeFactory = NativePcGameRuntime* (*)(
    const std::filesystem::path&,Diligent::IRenderDevice*,
    std::vector<LodTier>,LodPolicy);
using RuntimeDestroy = void (*)(NativePcGameRuntime*);

NativePcGameRuntime* ConstructRuntime(
    const std::filesystem::path& root,Diligent::IRenderDevice* device,
    std::vector<LodTier> tiers,LodPolicy policy) {
  return new NativePcGameRuntime(root,device,std::move(tiers),policy);
}
void DestroyRuntime(NativePcGameRuntime* runtime) {
  delete runtime;
}

// Keep relocations to the out-of-line constructor, destructor and public
// runtime operations. The test never calls them and creates no Vulkan device;
// linking this executable nevertheless forces the NativePcGameRuntime object
// and its transitive dependencies into a real Windows PE link.
RuntimeFactory volatile g_construct=&ConstructRuntime;
RuntimeDestroy volatile g_destroy=&DestroyRuntime;
using TickMethod=LodDecision (NativePcGameRuntime::*)(double);
TickMethod volatile g_tick=&NativePcGameRuntime::Tick;
using SourceTickMethod=bool (NativePcGameRuntime::*)();
SourceTickMethod volatile g_source_tick=&NativePcGameRuntime::TickSourceVerifiedModels;
using TextureCountMethod=std::size_t (NativePcGameRuntime::*)() const noexcept;
TextureCountMethod volatile g_texture_count=&NativePcGameRuntime::TextureCount;
using ShutdownMethod=void (NativePcGameRuntime::*)() noexcept;
ShutdownMethod volatile g_shutdown=&NativePcGameRuntime::ShutdownAfterGpuCompletion;
}

int main() {
  return (!g_construct || !g_destroy || !g_tick || !g_source_tick ||
          !g_texture_count || !g_shutdown) ? 1 : 0;
}
