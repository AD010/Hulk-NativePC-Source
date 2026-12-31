#include "../native_port/src/eor_native_world_stream.h"
#include <atomic>
#include <array>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>
#include <cstdio>
#include <cstdlib>

#undef assert
#define assert(check) do { if (!(check)) { \
  std::fprintf(stderr,"[HULK/TEST] %s:%d: %s\n",__FILE__,__LINE__,#check); \
  std::fflush(stderr); std::abort(); } } while(false)
using namespace hulk::eor;
using namespace hulk::eor::world;
namespace {
std::atomic<int> calls{0};
class Source final : public ModelSource {
 public:
  std::optional<model::LoadedNativeGeometry> Load(uint32_t hash) override {
    ++calls;
    if(hash==33) return std::nullopt;
    model::LoadedNativeGeometry src;
    src.model.original_resource_hash=hash;
    src.model.source.platform=model::Platform::Xbox360;
    src.model.source.model_name="original_lod";
    src.model.source.surface_records=1;
    src.model.bytes.resize(96);
    model::SurfaceMaterials surf;
    surf.ordinal=0;
    surf.original_material_name="ground";
    surf.material_flags=0x12u;
    surf.material_data_offset=18;
    // Candidate remains tied to this exact original surface record. It is not
    // promoted to a material sampler binding or a mesh->surface assignment.
    surf.indexed_texture_references.push_back({
        0xA1B2C3D4u,0x24u,{0xA1B2C3D4u,0x1000u,0x200u,0u}});
    src.original_surfaces.push_back(surf);
    model::NativeIndexedMesh mesh;
    mesh.source_header_offset=10;
    mesh.source_indices_offset=33;
    mesh.source_vertices_offset=39;
    mesh.original_vertex_stride=24;
    mesh.original_attribute_count=2;
    mesh.original_attribute_declarations={
        {std::byte{2},std::byte{0},std::byte{0},std::byte{12}},
        {std::byte{0},std::byte{5},std::byte{0},std::byte{0}}};
    mesh.positions={{0,0,0},{1,0,0},{0,1,0}};
    mesh.triangle_list_indices={0,1,2};
    mesh.original_vertex_stream.resize(72);
    src.decoded_meshes.push_back(std::move(mesh));
    return src;
  }
};
class FailOnceSource final : public ModelSource {
 public:
  explicit FailOnceSource(std::shared_ptr<std::atomic<int>> attempts)
      :attempts_(std::move(attempts)) {}
  std::optional<model::LoadedNativeGeometry> Load(uint32_t hash) override {
    if(attempts_->fetch_add(1,std::memory_order_relaxed)==0)return std::nullopt;
    return Source{}.Load(hash);
  }
 private:
  std::shared_ptr<std::atomic<int>> attempts_;
};
struct FakeGpu final : model::NativeMeshUploadBackend {
  uint64_t serial=0;
  std::vector<uint64_t> freed;
  uint64_t UploadPositions(std::span<const model::NativePosition> v) override {assert(v.size()==3);return ++serial;}
  uint64_t UploadOriginalVertexStream(std::span<const std::byte> v) override {assert(v.size()==72);return ++serial;}
  uint64_t UploadIndices(std::span<const uint32_t> v) override {assert(v.size()==3);return ++serial;}
  void ReleaseBuffer(uint64_t h) noexcept override {freed.push_back(h);}
};
template<class F> void RetryUntil(F f) {
  for(int i=0;i<3000;++i) {
    if(f())return;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  throw std::runtime_error("EoR source load timed out");
}
}
struct PriorityState {
  std::mutex mutex;
  std::condition_variable ready;
  std::vector<uint32_t> order;
  bool release_first = false;
};
class PrioritySource final : public ModelSource {
 public:
  explicit PrioritySource(std::shared_ptr<PriorityState> state)
      : state_(std::move(state)) {}
  std::optional<model::LoadedNativeGeometry> Load(uint32_t hash) override {
    {
      std::unique_lock lock(state_->mutex);
      state_->order.push_back(hash);
      state_->ready.notify_all();
      if (hash == 11)
        state_->ready.wait(lock,[this]{return state_->release_first;});
    }
    return Source{}.Load(hash);
  }
 private:
  std::shared_ptr<PriorityState> state_;
};
void CheckSharedGpuResidentLifetime() {
  FakeGpu gpu;
  std::shared_ptr<const model::UploadedOriginalModel> verified_frame_resident;
  {
    NativeWorldStream stream(std::make_unique<Source>(),gpu,
      {{11,100.0},{22,300.0},{33,std::numeric_limits<double>::infinity()}});
    RetryUntil([&]{
      stream.Tick(20.0);
      return stream.Resident(11)!=nullptr;
    });
    assert(!stream.ResidentShared(0));
    verified_frame_resident=stream.ResidentShared(11);
    assert(verified_frame_resident &&
           verified_frame_resident.get()==stream.Resident(11) &&
           verified_frame_resident->original_resource_hash==11);
  }
  // A submitted Vulkan frame keeps the ORIGINAL uploaded model's
  // position, index and guest stream handles until its owner releases it.
  assert(gpu.serial==3 && gpu.freed.empty());
  verified_frame_resident.reset(); // after the caller's completion fence
  assert(gpu.freed.size()==3);
}
void CheckSourceVerifiedWorldModels() {
  FakeGpu gpu;
  {
    NativeWorldStream stream(std::make_unique<Source>(),gpu,
        {{11,100.0},{22,300.0},{33,std::numeric_limits<double>::infinity()}});
    const std::array<uint32_t,2> authenticated_world{77u,88u};
    stream.RequestSourceVerifiedModels(authenticated_world);
    RetryUntil([&] {
      stream.Tick(20.0);
      return stream.Resident(77u)!=nullptr &&
             stream.Resident(88u)!=nullptr;
    });
    const auto world_model=stream.ResidentShared(77u);
    const auto second_model=stream.ResidentShared(88u);
    assert(world_model && second_model);
    assert(world_model->original_resource_hash==77u);
    assert(second_model->original_resource_hash==88u);
    // The archive-to-GPU model upload must retain all original per-surface
    // texture candidates without inventing mesh/material/sampler ownership.
    assert(world_model->original_surface_candidates.size()==1u);
    const auto& surface=world_model->original_surface_candidates.front();
    assert(surface.ordinal==0u);
    assert(surface.original_material_name=="ground");
    assert(surface.material_flags==0x12u);
    assert(surface.material_data_offset==18u);
    assert(surface.indexed_texture_references.size()==1u);
    const auto& candidate=surface.indexed_texture_references.front();
    assert(candidate.original_texture_hash==0xA1B2C3D4u);
    assert(candidate.offset_from_surface_data==0x24u);
    assert(candidate.original_resource.hash==candidate.original_texture_hash);
    assert(candidate.original_resource.offset==0x1000u);
    assert(candidate.original_resource.size==0x200u);

    // Upload success for source-proven scene models cannot be reported as
    // failure by the player-only LOD map.
    assert(!stream.Failed(77u) && !stream.Failed(88u));
    // Real environment model files survive player-only LOD movement.
    stream.Tick(900.0);
    assert(stream.Resident(77u) && stream.Resident(88u));
    stream.RequestSourceVerifiedModels(authenticated_world);
    bool rejected=false;
    try {stream.RequestSourceVerifiedModels(std::array<uint32_t,1>{0u});}
    catch(const std::invalid_argument&) {rejected=true;}
    assert(rejected);
  }
  assert(gpu.serial>=6 && gpu.freed.size()==gpu.serial);
}
void CheckRapidCameraJump() {
  FakeGpu gpu;
  auto state = std::make_shared<PriorityState>();
  {
    NativeWorldStream stream(std::make_unique<PrioritySource>(state),gpu,
      {{11,100.0},{22,300.0},{33,std::numeric_limits<double>::infinity()}});
    assert(stream.Tick(20).request_model_hash == 11);
    {
      std::unique_lock lock(state->mutex);
      assert(state->ready.wait_for(lock,std::chrono::seconds(3),
                                  [&]{return !state->order.empty();}));
      assert(state->order[0] == 11);
    }
    // Queue far tier 33 then immediately move toward 22 while the old
    // 11 read is in flight: priority must become 22, 33, not FIFO.
    stream.Tick(999);
    stream.Tick(150);
    {
      std::lock_guard lock(state->mutex);
      state->release_first = true;
    }
    state->ready.notify_all();
    RetryUntil([&] {
      stream.Tick(150);
      std::lock_guard lock(state->mutex);
      return state->order.size() >= 2;
    });
    {
      std::lock_guard lock(state->mutex);
      assert(state->order[1] == 22);
    }
    // Completed near-LOD 11 is stale and MUST NOT be uploaded after the
    // camera has moved to 150 world units.
    RetryUntil([&] {stream.Tick(150);return stream.Resident(22)!=nullptr;});
    assert(stream.Resident(11)==nullptr);
    assert(gpu.serial == 3);
  }
  assert(gpu.freed.size()==3);
}
void CheckSourceReadAheadAndBoundedUpload() {
  FakeGpu gpu;
  NativeWorldStream stream(std::make_unique<Source>(),gpu,{});
  const std::array<uint32_t,5> requested{71u,72u,73u,74u,75u};
  const auto before=calls.load();
  stream.RequestSourceVerifiedModels(requested);
  // The real I/O worker must be able to prepare four distinct city
  // assets without a GPU tick. Upload still happens on the render thread.
  RetryUntil([&]{return calls.load()>=before+4;});
  assert(gpu.serial==0u);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  assert(calls.load()==before+4);
  for(const auto hash:requested) {
    RetryUntil([&]{return stream.TickSourceVerifiedModels();});
    assert(stream.LastUploadedOriginalSourceModel()->original_resource_hash==hash);
  }
  for(const auto hash:requested)assert(stream.Resident(hash));
  assert(gpu.serial==15u);
}
void CheckCurrentDrawOvertakesStagedPrefetch() {
  FakeGpu gpu;
  NativeWorldStream stream(std::make_unique<Source>(),gpu,{});
  const auto before=calls.load();
  stream.RequestSourceVerifiedModels(std::array<uint32_t,4>{71u,72u,73u,74u});
  RetryUntil([&]{return calls.load()>=before+4;});
  // The fourth Load may still be finishing; the first three are staged.
  stream.RequestSourceVerifiedModels(std::array<uint32_t,1>{73u},true);
  for(unsigned repeat=0;repeat<1024;++repeat)
    stream.RequestSourceVerifiedModels(std::array<uint32_t,1>{73u},true);
  RetryUntil([&]{return stream.TickSourceVerifiedModels();});
  assert(stream.LastUploadedOriginalSourceModel()->original_resource_hash==73u);
  assert(stream.Resident(73u) && !stream.Resident(71u));
  for(const auto hash:std::array<uint32_t,3>{71u,72u,74u}) {
    RetryUntil([&]{return stream.TickSourceVerifiedModels();});
    assert(stream.Resident(hash));
  }
  assert(gpu.serial==12u);
}
void CheckUrgentReadBypassesFullSpeculativeWindow() {
  FakeGpu gpu;
  NativeWorldStream stream(std::make_unique<Source>(),gpu,{});
  const auto before=calls.load();
  stream.RequestSourceVerifiedModels(std::array<uint32_t,6>{71u,72u,73u,74u,75u,76u});
  RetryUntil([&]{return calls.load()>=before+4;});
  // Model 76 is already queued as speculative. Promotion must wake
  // a worker blocked by four staged models without any GPU upload.
  stream.RequestSourceVerifiedModels(std::array<uint32_t,1>{76u},true);
  RetryUntil([&]{return calls.load()>=before+5;});
  assert(gpu.serial==0u);
  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  assert(calls.load()==before+5); // still bounded; model 75 must wait
  // Load() increments the counter before publishing the staged result.
  // Do not assume OS scheduling has finished the load after the sleep.
  // The urgent-priority order of already staged models is covered by
  // CheckCurrentDrawOvertakesStagedPrefetch; here test the full-window
  // I/O admission and eventual publication independently of scheduling.
  RetryUntil([&]{
    stream.TickAndPublishSourceVerifiedModels(1,std::chrono::seconds(1),[](const auto&){});
    return stream.Resident(76u)!=nullptr && stream.Resident(75u)!=nullptr;
  });
  assert(gpu.serial<=18u);
}
void CheckSourceOnlyRetryActuallyRequeues() {
  FakeGpu gpu;
  auto attempts=std::make_shared<std::atomic<int>>(0);
  NativeWorldStream stream(std::make_unique<FailOnceSource>(attempts),gpu,{});
  stream.RequestSourceVerifiedModels(std::array<uint32_t,1>{99u});
  RetryUntil([&]{return stream.Failed(99u);});
  assert(attempts->load(std::memory_order_relaxed)==1);
  stream.RetryFailed(99u);
  std::shared_ptr<const model::UploadedOriginalModel> published;
  RetryUntil([&]{
    try {
      return stream.TickAndPublishSourceVerifiedModel(
          [&](const auto& resident){published=resident;});
    } catch(...) { return false; }
  });
  assert(attempts->load(std::memory_order_relaxed)==2);
  assert(published && published->original_resource_hash==99u);
  assert(stream.ResidentShared(99u)==published);
  assert(!stream.Failed(99u));
}
void CheckBoundedPublicationBatch() {
  FakeGpu gpu;
  NativeWorldStream stream(std::make_unique<Source>(),gpu,{});
  const auto before=calls.load();
  stream.RequestSourceVerifiedModels(std::array<uint32_t,4>{91u,92u,93u,94u});
  RetryUntil([&]{return calls.load()>=before+4;});
  std::vector<uint32_t> published;
  const auto publish=[&](const auto& item){published.push_back(item->original_resource_hash);};
  assert(stream.TickAndPublishSourceVerifiedModels(4,std::chrono::milliseconds(0),publish)==0);
  assert(gpu.serial==0u);
  assert(stream.TickAndPublishSourceVerifiedModels(2,std::chrono::seconds(5),publish)==2);
  assert(published.size()==2 && published[0]==91u && published[1]==92u);
  assert(gpu.serial==6u && !stream.LastUploadedOriginalSourceModel());
  // A slow upload may exceed the budget, but the next one must not start.
  assert(stream.TickAndPublishSourceVerifiedModels(4,std::chrono::milliseconds(1),
      [&](const auto& item){
        publish(item);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      })==1);
  assert(published.size()==3 && published.back()==93u && gpu.serial==9u);
  RetryUntil([&]{
    return stream.TickAndPublishSourceVerifiedModels(4,std::chrono::seconds(5),publish)==1;
  });
  assert(published.size()==4 && published.back()==94u && gpu.serial==12u);
}
void CheckPublicationRetryRetainsGpuIdentity() {
  FakeGpu gpu;
  NativeWorldStream stream(std::make_unique<Source>(),gpu,{});
  stream.RequestSourceVerifiedModels(std::array<uint32_t,2>{81u,82u});
  std::shared_ptr<const model::UploadedOriginalModel> first;
  bool rejected=false;
  RetryUntil([&] {
    try {
      stream.TickAndPublishSourceVerifiedModel([&](const auto& resident) {
        first=resident;
        throw std::runtime_error("Simulated interrupted GPU adoption");
      });
    } catch(const std::runtime_error&) { rejected=true; }
    return rejected;
  });
  assert(first && first->original_resource_hash==81u && gpu.serial==3u);
  assert(stream.LastUploadedOriginalSourceModel()==first);
  assert(stream.TickAndPublishSourceVerifiedModel([&](const auto& resident) {
    assert(resident==first && gpu.serial==3u);
  }));
  assert(!stream.LastUploadedOriginalSourceModel());
  RetryUntil([&] {
    return stream.TickAndPublishSourceVerifiedModel([&](const auto& resident) {
      assert(resident->original_resource_hash==82u && gpu.serial==6u);
    });
  });
  assert(!stream.LastUploadedOriginalSourceModel());
  assert(stream.ResidentShared(81u)==first && stream.Resident(82u));
}
int main() {
  FakeGpu gpu;
  {
    NativeWorldStream streamer(std::make_unique<Source>(),gpu,
        {{11,100.0},{22,300.0},{33,std::numeric_limits<double>::infinity()}});
    assert(streamer.Tick(20).request_model_hash==11);
    RetryUntil([&]{streamer.Tick(20);return streamer.Resident(11)!=nullptr;});
    assert(streamer.Resident(11)->meshes.meshes().size()==1);
    assert(streamer.Tick(80).prefetch_model_hash==22);
    RetryUntil([&]{streamer.Tick(80);return streamer.Resident(22)!=nullptr;});
    assert(streamer.Tick(120).active_model_hash==22);
    assert(streamer.Tick(999).request_model_hash==33);
    RetryUntil([&]{streamer.Tick(999);return streamer.Failed(33);});
    assert(streamer.Tick(999).active_model_hash==22);
    const auto before=calls.load();
    for(int n=0;n<1000;++n)streamer.Tick(999);
    assert(calls.load()==before); // corrupted/unavailable original model never retried every frame
    streamer.RetryFailed(33);
    RetryUntil([&]{streamer.Tick(999);return calls.load()>before;});
    assert(streamer.Resident(22) && streamer.Resident(11));
    bool refused=false;
    try {streamer.Tick(std::numeric_limits<double>::quiet_NaN());} catch(const std::invalid_argument&){refused=true;}
    assert(refused);
  }
  assert(gpu.serial==6);
  assert(gpu.freed.size()==6);
  CheckRapidCameraJump();
  CheckSharedGpuResidentLifetime();
  CheckSourceVerifiedWorldModels();
  CheckSourceOnlyRetryActuallyRequeues();
  CheckSourceReadAheadAndBoundedUpload();
  CheckCurrentDrawOvertakesStagedPrefetch();
  CheckUrgentReadBypassesFullSpeculativeWindow();
  CheckBoundedPublicationBatch();
  CheckPublicationRetryRetainsGpuIdentity();
}
