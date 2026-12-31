#include "eor_native_world_stream.h"
#include "eor_world_request_order.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>
namespace hulk::eor::world {
NativeWorldStream::NativeWorldStream(std::unique_ptr<ModelSource> source,
    model::NativeMeshUploadBackend& backend, std::vector<LodTier> tiers,
    LodPolicy policy)
    : backend_(backend), source_(std::move(source)) {
  // World streaming must not require an invented player-only LOD tier.
  // An empty tier list is allowed solely for independently source-verified
  // live Draw owners supplied to RequestSourceVerifiedModels.
  if(!tiers.empty())lod_.emplace(std::move(tiers),policy);
  if (!source_) throw std::invalid_argument("No verified original EoR model archive source");
  worker_ = std::thread([this] { Worker(); });
}
NativeWorldStream::~NativeWorldStream() noexcept {
  {
    std::lock_guard lock(mutex_);
    stopping_ = true;
    requests_.clear();
  }
  wake_.notify_all();
  if (worker_.joinable()) worker_.join();
  // Caller must first complete GPU fences; we do not evict in-flight models.
  gpu_.clear();
}
const model::UploadedOriginalModel* NativeWorldStream::Resident(uint32_t hash) const noexcept {
  const auto it = gpu_.find(hash);
  return it == gpu_.end() ? nullptr : it->second.get();
}
std::shared_ptr<const model::UploadedOriginalModel>
NativeWorldStream::ResidentShared(uint32_t hash) const noexcept {
  const auto it = gpu_.find(hash);
  return it == gpu_.end() ? nullptr : it->second;
}
std::shared_ptr<const model::UploadedOriginalModel>
NativeWorldStream::LastUploadedOriginalSourceModel() const noexcept {
  return last_uploaded_original_model_hash_ ?
      ResidentShared(last_uploaded_original_model_hash_) :
      std::shared_ptr<const model::UploadedOriginalModel>{};
}
bool NativeWorldStream::Failed(uint32_t hash) const {
  std::lock_guard lock(mutex_);
  return failed_.contains(hash);
}
void NativeWorldStream::RetryFailed(uint32_t hash) {
  // Retrying is restricted to hashes previously authenticated by the
  // caller, including world models outside the player-only LOD tiers.
  bool lod_known=false;
  if(lod_)for (const auto& tier:lod_->Tiers())
    if (tier.original_model_hash==hash) lod_known=true;
  bool source_owned=false;
  {
    std::lock_guard lock(mutex_);
    source_owned=source_known_.contains(hash);
    if (!lod_known && !source_owned)
      throw std::invalid_argument("Unrecognized original EoR model resource hash");
    if (!failed_.contains(hash))return;
    // Source-only models have no camera/LOD Tick that would naturally
    // enqueue them again. Re-admit them here, after removing the failure
    // latch, so RetryFailed is an actual retry rather than a state reset.
    if(source_owned)source_requested_.insert(hash);
    failed_.erase(hash);
  }
  try {
    // LOD assets are retried with normal urgent priority. Source-owned
    // world assets are requeued without inventing a camera distance.
    Queue(hash,lod_known);
  } catch (...) {
    std::lock_guard lock(mutex_);
    if(source_owned)source_requested_.erase(hash);
    failed_.insert(hash);
    throw;
  }
}
void NativeWorldStream::Queue(uint32_t hash, bool urgent) {
  if (!hash || gpu_.contains(hash)) return;
  std::lock_guard lock(mutex_);
  if (failed_.contains(hash) || stopping_) return;
  if (queued_.contains(hash)) {
    // A model queued as distant prefetch can become the camera's needed
    // high-detail tier before the worker reaches it: promote it immediately.
    if (urgent) {
      const auto it = std::find(requests_.begin(), requests_.end(), hash);
      if (it != requests_.end()) {
        // Reorder in place without allocating: erase+push_front could
        // throw mid-promotion and permanently strand a queued model.
        if(lod_)std::rotate(requests_.begin(),it,it+1);
        else PromoteWorldRequest(requests_,it,[this](uint32_t candidate){
          return source_urgent_.contains(candidate);
        });
        // Promotion can now open the reserved urgent I/O slot even when
        // the speculative staging window is already full.
        wake_.notify_one();
      }
    }
    return;
  }
  queued_.insert(hash);
  try {
    if (urgent && lod_) requests_.push_front(hash);
    else {
      requests_.push_back(hash);
      if(urgent)PromoteWorldRequest(requests_,requests_.end()-1,[this](uint32_t candidate){
        return source_urgent_.contains(candidate);
      });
    }
  } catch (...) {
    queued_.erase(hash);
    throw;
  }
  wake_.notify_one();
}
void NativeWorldStream::RequestSourceVerifiedModels(
    std::span<const uint32_t> hashes,bool current_draw) {
  // The authenticated USA source archive enumerates 4,174 models; the
  // request window must support that full game catalogue, including
  // streamed city buildings, not merely the player LOD set.
  constexpr size_t kOriginalWorldModelLimit=16384;
  if(hashes.size()>kOriginalWorldModelLimit)
    throw std::invalid_argument("Too many original world model source owners");
  for(const uint32_t hash:hashes)
    if(!hash)throw std::invalid_argument("Null original world model hash");
  // No GPU calls, guest buffer reads or archive material guesses here:
  // this only queues original-model I/O. A complete shader/material
  // witness is still required by the native Vulkan Draw resolver.
  for(const uint32_t hash:hashes) {
    if(gpu_.contains(hash))continue;
    {
      std::lock_guard lock(mutex_);
      if(stopping_)return;
      if(failed_.contains(hash))continue; // RetryFailed first
      if(source_requested_.size()>=kOriginalWorldModelLimit &&
         !source_requested_.contains(hash))
        throw std::invalid_argument("Original streamed model request cap reached");
      // Preserve an existing active request if a duplicate request fails
      // during provenance insertion or queue allocation.
      source_known_.insert(hash);
      const bool newly_requested = source_requested_.insert(hash).second;
      // A live current Draw upgrades the pending priority once, not on
      // every subsequent material/Draw that references the same model.
      // Repeated urgent requests were rescanning/reordering the queue and
      // waking its worker without changing the resource's priority.
      const bool newly_urgent=current_draw && source_urgent_.insert(hash).second;
      if(!newly_requested && !newly_urgent)continue;
    }
    try {
      Queue(hash,current_draw);
    } catch (...) {
      std::lock_guard lock(mutex_);
      if(!queued_.contains(hash)) {
        source_requested_.erase(hash);
        source_urgent_.erase(hash);
      }
      throw;
    }
  }
}
LodDecision NativeWorldStream::Tick(double distance) {
  last_uploaded_original_model_hash_=0;
  // Invalid camera data must not consume a prepared asset or queue new work.
  if (!(distance >= 0.0) || !std::isfinite(distance))
    throw std::invalid_argument("Invalid native world-stream camera distance");
  std::optional<std::pair<uint32_t, model::LoadedNativeGeometry>> prepared;
  {
    std::lock_guard lock(mutex_);
    if (!staged_.empty()) {
      auto next=staged_.begin();
      if(!lod_) {
        const auto urgent=std::find_if(staged_.begin(),staged_.end(),
            [this](const auto& row){return source_urgent_.contains(row.first);});
        if(urgent!=staged_.end())next=urgent;
      }
      prepared.emplace(std::move(*next));
      staged_.erase(next);
    }
  }
  // Release the CPU staging slot before GPU buffer creation, so source
  // I/O overlaps the renderer rather than idling for the entire upload.
  if(prepared)wake_.notify_one();
  // Re-evaluate current camera demand BEFORE touching GPU memory. A fast
  // camera jump can make an in-flight read irrelevant; don't upload a stale
  // building model into VRAM, or let prefetch starve the needed near LOD.
  const LodDecision needed = lod_ ? lod_->Update(distance) : LodDecision{};
  if (prepared) {
    const uint32_t hash = prepared->first;
    bool source_required=false;
    {
      std::lock_guard lock(mutex_);
      source_required=source_requested_.contains(hash);
    }
    const bool useful = source_required ||
                        hash == needed.request_model_hash ||
                        hash == needed.prefetch_model_hash ||
                        hash == needed.active_model_hash;
    if (useful) {
      try {
        if (prepared->second.model.original_resource_hash != hash)
          throw std::invalid_argument("Original model index/hash changed during streaming");
        auto uploaded=std::make_shared<model::UploadedOriginalModel>(
            model::UploadOriginalModel(std::move(prepared->second),backend_));
        if (!gpu_.emplace(hash,std::move(uploaded)).second)
          throw std::logic_error("Original EoR GPU model already resident");
        last_uploaded_original_model_hash_=hash;
        // World buildings, civilians, vehicles and UI models are NOT
        // necessarily player LOD-tier entries. ResidentLodSet explicitly
        // rejects unknown hashes: a valid original GPU upload must never
        // be mislabeled as a failed stream merely for not being a Hulk LOD.
        if(lod_)for(const auto& tier:lod_->Tiers())
          if(tier.original_model_hash==hash) {
            lod_->SetResident(hash,true);
            break;
          }
      } catch (...) {
        std::lock_guard lock(mutex_);
        failed_.insert(hash);
        source_requested_.erase(hash);
        source_urgent_.erase(hash);
      }
    }
    {
      std::lock_guard lock(mutex_);
      queued_.erase(hash);
      // The immutable uploaded model now owns its buffers. Source hash
      // remains in the full EoR material catalogue, not in this queue.
      if(gpu_.contains(hash)) {
        source_requested_.erase(hash);
        source_urgent_.erase(hash);
      }
    }
    wake_.notify_one();
  }
  auto decision = lod_ ? lod_->Update(distance) : LodDecision{};
  if(lod_) {
    Queue(decision.request_model_hash, true);  // needed by this frame
    Queue(decision.prefetch_model_hash, false); // can wait behind urgent loads
  }
  return decision;
}
bool NativeWorldStream::TickSourceVerifiedModels() {
  if(lod_)
    throw std::logic_error("Source-only Tick requires no inferred camera/LOD tiers");
  size_t before=gpu_.size();
  (void)Tick(0.0); // no LOD policy exists; distance is never read or inferred
  return gpu_.size()>before;
}
void NativeWorldStream::Worker() {
  for (;;) {
    uint32_t hash=0;
    {
      std::unique_lock lock(mutex_);
      wake_.wait(lock,[this]{
        if(stopping_)return true;
        if(requests_.empty())return false;
        if(lod_)return staged_.empty();
        if(staged_.size()<kSourceReadAhead)return true;
        // A full speculative read-ahead window must not block the model
        // independently authenticated by the current Draw. Reserve exactly
        // one additional staging slot for urgent source requests; no GPU
        // operation, eviction or speculative LOD mapping is needed.
        return staged_.size()==kSourceReadAhead &&
               source_urgent_.contains(requests_.front());
      });
      if (stopping_) return;
      hash=requests_.front();requests_.pop_front();
    }
    std::optional<model::LoadedNativeGeometry> raw;
    try { raw=source_->Load(hash); } catch (...) { raw.reset(); }
    {
      std::lock_guard lock(mutex_);
      if (stopping_) return;
      // A malformed or allocation-failing geometry move must not escape
      // the worker thread and terminate the entire game process.
      bool staged=false;
      if (raw) {
        try {
          staged_.emplace_back(hash, std::move(*raw));
          staged=true;
        } catch (...) {
          raw.reset();
        }
      }
      if (!staged) {
        failed_.insert(hash);
        queued_.erase(hash);
        // An absent/corrupt original asset cannot permanently consume
        // a slot in the authentic world-model source request window.
        source_requested_.erase(hash);
        source_urgent_.erase(hash);
      }
    }
    wake_.notify_all();
  }
}
}  // namespace hulk::eor::world
