#!/usr/bin/env python3
"""Install exact pinned host event completion implementations (all three backends)."""
from pathlib import Path
import sys
from patch_sdk_6534 import blob_hash

PATCHES = [
  [
    "runtime/app/app.h",
    "d625ce2b76a66814a56ba7feed889f6b5519e959",
    [
      [
        "    bool async_shaders = true;       // a draw whose shaders are still being built is skipped; settings file only",
        "    bool async_shaders = false;      // Hulk QA: compile before Draw; explicit settings.toml override remains possible"
      ]
    ]
  ],
  [
    "runtime/gpu/backend.h",
    "8e13077cde4c54914d7d3b742596c4a3677f73d9",
    [
      [
        "    virtual bool QueryResult(uint32_t query, uint32_t& samples) = 0;",
        "    virtual bool QueryResult(uint32_t query, uint32_t& samples) = 0;\n    // Called only by a queued render-owner job. A CPU queue drain is\n    // not GPU completion. Unsupported renderers fail rather than signal.\n    virtual bool WaitForEventQuery() { return false; }"
      ]
    ]
  ],
  [
    "runtime/gpu/d3d11.cpp",
    "05b181105f4718135f7f2297f80666c849e89e00",
    [
      [
        "    bool QueryResult(uint32_t query, uint32_t& samples) override;",
        "    bool QueryResult(uint32_t query, uint32_t& samples) override;\n    bool WaitForEventQuery() override;"
      ],
      [
        "bool D3D11Backend::QueryResult(uint32_t q, uint32_t& samples) {",
        "bool D3D11Backend::WaitForEventQuery() {\n    if (lost_) return false;\n    D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT, 0};\n    ComPtr<ID3D11Query> event;\n    if (FAILED(dev_->CreateQuery(&desc, &event))) return false;\n    ctx_->End(event.Get());\n    ctx_->Flush();\n    const uint64_t until = GetTickCount64() + 5000u;\n    do {\n        BOOL done = FALSE;\n        const HRESULT hr = ctx_->GetData(event.Get(), &done, sizeof(done), D3D11_ASYNC_GETDATA_DONOTFLUSH);\n        if (hr == S_OK) return done != FALSE;\n        if (FAILED(hr) || FAILED(dev_->GetDeviceRemovedReason())) return false;\n        Sleep(1);\n    } while (GetTickCount64() < until);\n    return false;\n}\n\nbool D3D11Backend::QueryResult(uint32_t q, uint32_t& samples) {"
      ],
      [
        "    open_[q] = 1;\n    ctx_->Begin(queries_[q].Get());",
        "    if (open_[q]) ctx_->End(queries_[q].Get());\n    open_[q] = 1;\n    ctx_->Begin(queries_[q].Get());"
      ]
    ]
  ],
  [
    "runtime/gpu/d3d12.cpp",
    "da4859b44a90e7215f53385295044c5a55d9f33c",
    [
      [
        "    bool QueryResult(uint32_t query, uint32_t& samples) override;",
        "    bool QueryResult(uint32_t query, uint32_t& samples) override;\n    bool WaitForEventQuery() override;"
      ],
      [
        "bool D3D12Backend::QueryResult(uint32_t q, uint32_t& samples) {",
        "bool D3D12Backend::WaitForEventQuery() {\n    return KickNative(true);\n}\n\nbool D3D12Backend::QueryResult(uint32_t q, uint32_t& samples) {"
      ],
      [
        "    bool open = false;\n};\n\nconst char* kResolveHlsl",
        "    bool open = false;\n    uint32_t carried = 0; // measured completed portions of a title query\n};\n\nconst char* kResolveHlsl"
      ],
      [
        "    void Kick();\n",
        "    void Kick();\n    bool KickNative(bool wait);\n    bool WaitNativeFence(uint64_t value);\n    void CloseOpenQuerySegments();\n    bool CollectOpenQuerySegments(uint64_t value);\n    void ResumeOpenQuerySegments();\n"
      ],
      [
        "void D3D12Backend::Submit(bool wait) {\n    L().cl->Close();\n    ID3D12CommandList* lists[] = {L().cl.Get()};\n    latency::Executed();\n    queue_->ExecuteCommandLists(1, lists);\n    queue_->Signal(fence_.Get(), ++fence_value_);\n    Frame& f = CurrentFrame();\n    f.fence = fence_value_;\n    if (!wait) return;\n    WaitFence(fence_value_);\n    f.alloc->Reset();\n    f.garbage.clear();\n    RecycleLanes();\n    Recycle(f.texels);\n    L().cl->Reset(f.alloc.Get(), nullptr);\n    Begin();\n}",
        "void D3D12Backend::Submit(bool wait) {\n    CloseOpenQuerySegments();\n    if (FAILED(L().cl->Close())) { lost_ = true; NoRenderer(); }\n    ID3D12CommandList* lists[] = {L().cl.Get()};\n    latency::Executed();\n    queue_->ExecuteCommandLists(1, lists);\n    if (FAILED(queue_->Signal(fence_.Get(), ++fence_value_))) { lost_ = true; NoRenderer(); }\n    Frame& f = CurrentFrame();\n    f.fence = fence_value_;\n    // Open title queries may cross a host submission, not a D3D12 list.\n    // Resolve each portion before reusing its physical readback slot.\n    if (!CollectOpenQuerySegments(fence_value_)) NoRenderer();\n    if (!wait) return;\n    WaitFence(fence_value_);\n    f.alloc->Reset();\n    f.garbage.clear();\n    RecycleLanes();\n    Recycle(f.texels);\n    if (FAILED(L().cl->Reset(f.alloc.Get(), nullptr))) { lost_ = true; NoRenderer(); }\n    Begin();\n    ResumeOpenQuerySegments();\n}"
      ],
      [
        "void D3D12Backend::Kick() {\n    L().cl->Close();\n    ID3D12CommandList* lists[] = {L().cl.Get()};\n    latency::Executed();\n    queue_->ExecuteCommandLists(1, lists);\n    queue_->Signal(fence_.Get(), ++fence_value_);\n    CurrentFrame().fence = fence_value_;\n    L().cl->Reset(CurrentFrame().alloc.Get(), nullptr);\n    Rebind();\n}",
        "void D3D12Backend::Kick() {\n    if (!KickNative(false)) NoRenderer();\n}\n\nbool D3D12Backend::WaitNativeFence(uint64_t value) {\n    const uint64_t until = GetTickCount64() + 5000u;\n    do {\n        const uint64_t done = fence_->GetCompletedValue();\n        if (done == UINT64_MAX || FAILED(dev_->GetDeviceRemovedReason())) {\n            lost_ = true; return false;\n        }\n        if (done >= value) return true;\n        Sleep(1);\n    } while (GetTickCount64() < until);\n    lost_ = true;\n    return false;\n}\n\nvoid D3D12Backend::CloseOpenQuerySegments() {\n    if (!open_queries_) return;\n    for (uint32_t q = 0; q < kQueryCount; ++q) {\n        if (!queries_[q].open) continue;\n        L().cl->EndQuery(query_heap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, q);\n        L().cl->ResolveQueryData(query_heap_.Get(), D3D12_QUERY_TYPE_OCCLUSION,\n                                q, 1, query_read_.Get(), q * 8ull);\n    }\n}\n\nbool D3D12Backend::CollectOpenQuerySegments(uint64_t value) {\n    if (!open_queries_) return true;\n    if (!WaitNativeFence(value)) return false;\n    D3D12_RANGE range{0, kQueryCount * sizeof(uint64_t)};\n    uint64_t* p = nullptr;\n    if (FAILED(query_read_->Map(0, &range, reinterpret_cast<void**>(&p)))) {\n        lost_ = true; return false;\n    }\n    for (uint32_t q = 0; q < kQueryCount; ++q) {\n        Query& query = queries_[q];\n        if (query.open)\n            query.carried += uint32_t(std::min<uint64_t>(p[q], UINT32_MAX - query.carried));\n    }\n    D3D12_RANGE none{0, 0};\n    query_read_->Unmap(0, &none);\n    return true;\n}\n\nvoid D3D12Backend::ResumeOpenQuerySegments() {\n    if (!open_queries_) return;\n    for (uint32_t q = 0; q < kQueryCount; ++q)\n        if (queries_[q].open)\n            L().cl->BeginQuery(query_heap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, q);\n}\n\nbool D3D12Backend::KickNative(bool wait) {\n    if (lost_) return false;\n    CloseOpenQuerySegments();\n    if (FAILED(L().cl->Close())) { lost_ = true; return false; }\n    ID3D12CommandList* lists[] = {L().cl.Get()};\n    latency::Executed();\n    queue_->ExecuteCommandLists(1, lists);\n    const uint64_t value = ++fence_value_;\n    if (FAILED(queue_->Signal(fence_.Get(), value))) { lost_ = true; return false; }\n    CurrentFrame().fence = value;\n    if (!CollectOpenQuerySegments(value)) return false;\n    if (wait && !open_queries_ && !WaitNativeFence(value)) return false;\n    if (FAILED(L().cl->Reset(CurrentFrame().alloc.Get(), nullptr))) { lost_ = true; return false; }\n    Rebind();\n    ResumeOpenQuerySegments();\n    return true;\n}"
      ],
      [
        "    L().cl->Reset(next.alloc.Get(), nullptr);\n    Begin();\n\n    fps_frames_++;",
        "    if (FAILED(L().cl->Reset(next.alloc.Get(), nullptr))) { lost_ = true; NoRenderer(); }\n    Begin();\n    ResumeOpenQuerySegments();\n\n    fps_frames_++;"
      ],
      [
        "    if (!queries_[q].open) open_queries_++;\n    queries_[q] = {0, true};\n    L().cl->BeginQuery(query_heap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, q);",
        "    // A repeated Begin restarts the title measurement. End the old\n    // physical query first, but discard its superseded measurement.\n    if (queries_[q].open)\n        L().cl->EndQuery(query_heap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, q);\n    else\n        open_queries_++;\n    queries_[q] = {0, true, 0};\n    L().cl->BeginQuery(query_heap_.Get(), D3D12_QUERY_TYPE_OCCLUSION, q);"
      ],
      [
        "    if (query.open || !query.fence) return false;\n    // a result of the frame still being recorded: the GPU gets that much, the title polls again as on the console\n    if (query.fence > fence_value_) Kick();\n    if (fence_->GetCompletedValue() < query.fence) return false;",
        "    if (lost_ || query.open || !query.fence) return false;\n    // A pending final portion is submitted before reading its result.\n    if (query.fence > fence_value_ && !KickNative(false)) return false;\n    const uint64_t done = fence_->GetCompletedValue();\n    if (done == UINT64_MAX || FAILED(dev_->GetDeviceRemovedReason())) {\n        lost_ = true; return false;\n    }\n    if (done < query.fence) return false;"
      ],
      [
        "    samples = uint32_t(std::min<uint64_t>(p[q], UINT32_MAX));",
        "    samples = query.carried + uint32_t(std::min<uint64_t>(p[q], UINT32_MAX - query.carried));"
      ]
    ]
  ],
  [
    "runtime/gpu/vulkan.cpp",
    "2a14ec1933a6f6da7121ba59eb5edd13e1feda52",
    [
      [
        "    bool QueryResult(uint32_t query, uint32_t& samples) override;",
        "    bool QueryResult(uint32_t query, uint32_t& samples) override;\n    bool WaitForEventQuery() override;"
      ],
      [
        "bool VulkanBackend::QueryResult(uint32_t q, uint32_t& samples) {",
        "bool VulkanBackend::WaitForEventQuery() {\n    if (lost_) return false;\n    // Existing Submit records both uploads and draws before signaling\n    // the timeline. Start a fresh recording, retaining all resources.\n    Submit(false);\n    if (lost_) return false;\n    const uint64_t value = value_;\n    Begin();\n    VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};\n    wi.semaphoreCount = 1;\n    wi.pSemaphores = &timeline_;\n    wi.pValues = &value;\n    const VkResult result = vkWaitSemaphores(device_, &wi, 5000000000ull);\n    if (result == VK_ERROR_DEVICE_LOST) lost_ = true;\n    return result == VK_SUCCESS;\n}\n\nbool VulkanBackend::QueryResult(uint32_t q, uint32_t& samples) {"
      ],
      [
        "#include \"gpu/backend.h\"",
        "#include \"gpu/backend.h\"\n#include \"hulk_6534_query_samples.h\""
      ],
      [
        "    std::vector<uint64_t> query_value_ = std::vector<uint64_t>(kQueries);  // the submit that last ran each\n    uint32_t query_next_ = 0;\n    struct TitleQuery {\n        bool open = false;\n        std::vector<uint32_t> draws;\n        uint64_t value = 0;  // the submit the last draw went in\n    };",
        "    std::vector<::hulk::xex6534::Sample> query_samples_ = std::vector<::hulk::xex6534::Sample>(kQueries);\n    uint32_t query_next_ = 0;\n    struct TitleQuery {\n        bool open = false;\n        bool complete = true; // false if any counted draw could not be measured\n        std::vector<::hulk::xex6534::Sample> draws;\n        uint64_t value = 0;  // the submit the last draw went in\n    };"
      ],
      [
        "uint32_t VulkanBackend::BeginCountedDraw() {\n    if (open_queries_.empty() || !query_pool_) return UINT32_MAX;\n    uint32_t q = query_next_;\n    if (query_value_[q] > Completed()) return UINT32_MAX;\n    query_next_ = (query_next_ + 1) % kQueries;\n    vkCmdResetQueryPool(UploadCmd(), query_pool_, q, 1);\n    query_value_[q] = value_ + 1;\n    vkCmdBeginQuery(Cmd(), query_pool_, q, precise_ ? VK_QUERY_CONTROL_PRECISE_BIT : 0);\n    for (uint32_t open : open_queries_) {\n        title_queries_[open].draws.push_back(q);\n        title_queries_[open].value = value_ + 1;\n    }\n    return q;\n}",
        "uint32_t VulkanBackend::BeginCountedDraw() {\n    if (open_queries_.empty()) return UINT32_MAX;\n    const auto unavailable = [&]() -> uint32_t {\n        // Do not fabricate a visibility count. Pool exhaustion needs\n        // separate recovery; keep any affected result uncertified.\n        for (uint32_t open : open_queries_) {\n            if (title_queries_[open].complete)\n                LOGE(\"Vulkan: incomplete title occlusion measurement\");\n            title_queries_[open].complete = false;\n        }\n        return UINT32_MAX;\n    };\n    if (!query_pool_) return unavailable();\n    const uint32_t q = query_next_;\n    const uint64_t completed = Completed();\n    if (lost_) return unavailable();\n    auto read = [&](uint32_t slot) -> std::optional<uint64_t> {\n        uint64_t samples = 0;\n        if (vkGetQueryPoolResults(device_, query_pool_, slot, 1, sizeof(samples), &samples,\n                                  sizeof(samples), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return {};\n        return samples;\n    };\n    // This executes inside rendering: never submit/rewind its command\n    // buffer here. A title's retained generation owns the old sample.\n    if (!::hulk::xex6534::Reusable(query_samples_[q], completed, read)) return unavailable();\n    query_next_ = (query_next_ + 1) % kQueries;\n    auto sample = std::make_shared<::hulk::xex6534::QuerySample>(\n        ::hulk::xex6534::QuerySample{q, value_ + 1, {}});\n    query_samples_[q] = sample;\n    vkCmdResetQueryPool(UploadCmd(), query_pool_, q, 1);\n    vkCmdBeginQuery(Cmd(), query_pool_, q, precise_ ? VK_QUERY_CONTROL_PRECISE_BIT : 0);\n    for (uint32_t open : open_queries_) {\n        title_queries_[open].draws.push_back(sample);\n        title_queries_[open].value = value_ + 1;\n    }\n    return q;\n}"
      ],
      [
        "    if (t.open) return;\n    t.open = true;\n    t.draws.clear();\n    t.value = 0;\n    open_queries_.push_back(q);",
        "    // A new title generation supersedes the old logical measurement.\n    // The physical sample pool retains in-flight samples independently.\n    if (!t.open) open_queries_.push_back(q);\n    t.open = true;\n    t.complete = true;\n    t.draws.clear();\n    t.value = 0;"
      ],
      [
        "    if (t.open || t.value > Completed()) return false;\n    uint64_t sum = 0;\n    for (uint32_t d : t.draws) {\n        uint64_t n = 0;\n        VkQueryResultFlags flags = VK_QUERY_RESULT_64_BIT;\n        if (vkGetQueryPoolResults(device_, query_pool_, d, 1, sizeof(n), &n, sizeof(n), flags) == VK_SUCCESS) sum += n;\n    }\n    samples = uint32_t(std::min<uint64_t>(sum, UINT32_MAX));\n    return true;",
        "    if (lost_ || t.open || !t.complete) return false;\n    // A GetData poll can be the last command before the title waits.\n    // Submit outstanding draws now, not only when Present arrives.\n    if (t.value > value_) {\n        Submit(false);\n        if (lost_) return false;\n        Begin();\n    }\n    const uint64_t completed = Completed();\n    if (lost_ || t.value > completed) return false;\n    auto read = [&](uint32_t slot) -> std::optional<uint64_t> {\n        uint64_t n = 0;\n        if (vkGetQueryPoolResults(device_, query_pool_, slot, 1, sizeof(n), &n, sizeof(n),\n                                  VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return {};\n        return n;\n    };\n    const auto sum = ::hulk::xex6534::Sum(t.draws, completed, read);\n    if (!sum) return false;\n    samples = *sum;\n    return true;"
      ],
      [
        "void VulkanBackend::Draw(const State& s, const DrawArgs& a) {\n    if (!s.vs || !s.consts || !s.fetch || !a.count) return;\n    // a cull of both faces draws nothing\n    if (Bits(s.Reg(kPaSuScModeCntl), 0, 2) == 3) return;",
        "void VulkanBackend::Draw(const State& s, const DrawArgs& a) {\n    if (lost_ || !s.vs || !s.consts || !s.fetch || !a.count) return;\n    // a cull of both faces draws nothing\n    if (Bits(s.Reg(kPaSuScModeCntl), 0, 2) == 3) return;\n    // The oldest physical query slot must finish before it can be\n    // reset. Do this before preparing any resources for this draw:\n    // Submit closes an earlier rendering scope, never a live draw.\n    if (!open_queries_.empty() && query_pool_) {\n        const auto& prior = query_samples_[query_next_];\n        const auto completed = Completed();\n        if (lost_) return;\n        if (prior && prior->submission > completed) {\n            const uint64_t value = prior->submission;\n            if (value > value_) {\n                Submit(false);\n                if (lost_) return;\n                Begin();\n            }\n            VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};\n            wi.semaphoreCount = 1;\n            wi.pSemaphores = &timeline_;\n            wi.pValues = &value;\n            const VkResult result = vkWaitSemaphores(device_, &wi, 5000000000ull);\n            if (result == VK_ERROR_DEVICE_LOST) { lost_ = true; return; }\n            // For a timeout or failed read BeginCountedDraw will\n            // explicitly mark the result incomplete, never invent it.\n        }\n    }"
      ],
      [
        "    void RecycleFrame(Frame& f);",
        "    bool RecycleFrame(Frame& f);"
      ],
      [
        "    void WaitValue(uint64_t v);",
        "    bool WaitValue(uint64_t v);"
      ],
      [
        "void VulkanBackend::RecycleFrame(Frame& f) {\n    WaitValue(f.value);\n    vkResetCommandPool(device_, f.pool, 0);",
        "bool VulkanBackend::RecycleFrame(Frame& f) {\n    // A failed wait cannot authorize command-pool reuse.\n    if (!WaitValue(f.value)) return false;\n    if (vkResetCommandPool(device_, f.pool, 0) != VK_SUCCESS) {\n        lost_ = true;\n        return false;\n    }"
      ],
      [
        "    for (VkDescriptorPool p : f.pools) vkResetDescriptorPool(device_, p, 0);",
        "    for (VkDescriptorPool p : f.pools) {\n        if (vkResetDescriptorPool(device_, p, 0) != VK_SUCCESS) {\n            lost_ = true;\n            return false;\n        }\n    }"
      ],
      [
        "    upload_epoch_++;\n    const_epoch_now_++;\n}\n\nuint64_t VulkanBackend::Completed()",
        "    upload_epoch_++;\n    const_epoch_now_++;\n    return true;\n}\n\nuint64_t VulkanBackend::Completed()"
      ],
      [
        "uint64_t VulkanBackend::Completed() {\n    uint64_t v = 0;\n    vkGetSemaphoreCounterValue(device_, timeline_, &v);\n    return v;\n}\n\n// after a lost GPU nothing it was given finishes\nvoid VulkanBackend::WaitValue(uint64_t v) {\n    if (lost_ || v <= Completed()) return;\n    VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};\n    wi.semaphoreCount = 1;\n    wi.pSemaphores = &timeline_;\n    wi.pValues = &v;\n    if (vkWaitSemaphores(device_, &wi, UINT64_MAX) == VK_ERROR_DEVICE_LOST && !lost_.exchange(true)) {\n        LOGE(\"Vulkan: the GPU is lost\");\n    }\n}",
        "uint64_t VulkanBackend::Completed() {\n    if (lost_) return 0;\n    uint64_t v = 0;\n    if (vkGetSemaphoreCounterValue(device_, timeline_, &v) != VK_SUCCESS || v > value_) {\n        lost_ = true;\n        return 0;\n    }\n    return v;\n}\n\n// No allocator reuse without real timeline completion.\nbool VulkanBackend::WaitValue(uint64_t v) {\n    if (lost_) return false;\n    if (!v) return true;\n    if (v > value_) { lost_ = true; return false; }\n    const uint64_t completed = Completed();\n    if (lost_) return false;\n    if (v <= completed) return true;\n    VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};\n    wi.semaphoreCount = 1;\n    wi.pSemaphores = &timeline_;\n    wi.pValues = &v;\n    const VkResult result = vkWaitSemaphores(device_, &wi, UINT64_MAX);\n    if (result != VK_SUCCESS) {\n        if (!lost_.exchange(true)) LOGE(\"Vulkan: native timeline wait failed (%d)\", int(result));\n        return false;\n    }\n    return true;\n}"
      ],
      [
        "    RecycleFrame(CurrentFrame());\n    Begin();",
        "    if (!RecycleFrame(CurrentFrame())) return;\n    Begin();"
      ],
      [
        "    ShowFrame(t);\n    latency::Submitted",
        "    if (lost_) return;\n    ShowFrame(t);\n    if (lost_) return;\n    latency::Submitted"
      ],
      [
        "void VulkanBackend::Present(const uint32_t front[6]) {\n    xenos::TextureFetch",
        "void VulkanBackend::Present(const uint32_t front[6]) {\n    if (lost_) return;\n    xenos::TextureFetch"
      ],
      [
        "    Submit(false, &p);\n    VkPresentInfoKHR pi",
        "    Submit(false, &p);\n    if (lost_) return;\n    VkPresentInfoKHR pi"
      ],
      [
        "    Submit(true);\n    Begin();\n    std::vector<uint8_t> px",
        "    Submit(true);\n    if (lost_) {\n        Retire(copy);\n        Retire(readback);\n        return;\n    }\n    Begin();\n    std::vector<uint8_t> px"
      ],
      [
        "void VulkanBackend::LandCpuReads() {\n    uint64_t done = Completed();",
        "void VulkanBackend::LandCpuReads() {\n    uint64_t done = Completed();\n    if (lost_) return;"
      ],
      [
        "    EndRendering();\n    Frame& f = CurrentFrame();\n    vkEndCommandBuffer(f.upload);\n    vkEndCommandBuffer(f.cmd);",
        "    if (lost_) return;\n    EndRendering();\n    Frame& f = CurrentFrame();\n    if (vkEndCommandBuffer(f.upload) != VK_SUCCESS ||\n        vkEndCommandBuffer(f.cmd) != VK_SUCCESS) {\n        lost_ = true;\n        LOGE(\"Vulkan: failed to end native command buffers\");\n        return;\n    }"
      ],
      [
        "    if (r != VK_SUCCESS && !lost_.exchange(true)) LOGE(\"Vulkan: submit failed (%d), the GPU is lost\", int(r));\n    f.value = value_;",
        "    if (r != VK_SUCCESS) {\n        if (!lost_.exchange(true)) LOGE(\"Vulkan: submit failed (%d), the GPU is lost\", int(r));\n        return;\n    }\n    f.value = value_;"
      ],
      [
        "                          const Rect* rect) {\n    g_perf.clears++;",
        "                          const Rect* rect) {\n    if (lost_) return;\n    g_perf.clears++;"
      ],
      [
        "void VulkanBackend::Resolve(const State& s, const ResolveArgs& r) {\n    g_perf.resolves++;",
        "void VulkanBackend::Resolve(const State& s, const ResolveArgs& r) {\n    if (lost_) return;\n    g_perf.resolves++;"
      ],
      [
        "void VulkanBackend::Copy(const CopyArgs& c) {\n    xenos::TextureFetch",
        "void VulkanBackend::Copy(const CopyArgs& c) {\n    if (lost_) return;\n    xenos::TextureFetch"
      ]
    ]
  ],
  [
    "runtime/gpu/threaded.cpp",
    "886bfed358b40e75424bb6ace1489a249b2e3c59",
    [
      [
        "        answered_[slot] = c.ended;\n        answers_[slot] = samples + carried_[slot];",
        "        answered_[slot] = c.ended;\n        answers_[slot] = uint32_t(std::min<uint64_t>(uint64_t(samples) + carried_[slot], UINT32_MAX));"
      ],
      [
        "            answered_[slot] = ended_[slot];\n            answers_[slot] = samples + carried_[slot];\n            polled_[slot] = kNotEnded;",
        "            answered_[slot] = ended_[slot];\n            answers_[slot] = uint32_t(std::min<uint64_t>(uint64_t(samples) + carried_[slot], UINT32_MAX));\n            polled_[slot] = kNotEnded;"
      ],
      [
        "#include \"gpu/backend.h\"",
        "#include \"gpu/backend.h\"\n#include \"hulk_6534_fence_delivery.h\""
      ],
      [
        "    void Signal(uint32_t* where, uint32_t value) override {\n        std::unique_ptr<Command> c = New(Op::Signal);\n        c->where = where;\n        c->value = value;\n        {\n            std::lock_guard lock(queue_lock_);\n            signal_where_ = where;\n            signal_value_ = value;\n        }\n        Push(std::move(c));\n    }\n",
        "    void Signal(uint32_t* where, uint32_t value) override {\n        std::unique_ptr<Command> c = New(Op::Signal);\n        c->where = where;\n        c->value = value;\n        Push(std::move(c));\n        // A title can wait for this marker before its next Present.\n        Flush();\n    }\n"
      ],
      [
        "    // queued draws copy what they read now, so the title never waits on the render thread behind it; a queued job\n    // can't, so it is waited for\n    void PassSignals() override {\n        uint32_t* where;\n        uint32_t value;\n        uint64_t reading;\n        Flush();\n        {\n            std::lock_guard lock(queue_lock_);\n            if (!signal_where_) return;\n            uint64_t job = 0;\n            for (std::unique_ptr<Command>& c : queue_) {\n                if (c->op == Op::Draw && c->draw.fenced) Detach(*c, c->state.vs->info.fetch_anywhere);\n                if (c->op == Op::Job) job = c->seq;\n            }\n            where = signal_where_;\n            value = signal_value_;\n            reading = std::max(reading_, job);\n        }\n        // the running batch ends sooner than a sleep and its wake would\n        for (uint32_t spins = 0; ran_.load(std::memory_order_acquire) < reading; spins++) {\n            if (spins < kSpins) {\n                _mm_pause();\n            } else {\n                std::this_thread::yield();\n            }\n        }\n        fences_.fetch_add(1, std::memory_order_release);\n        PassFence(where, value);\n    }\n",
        "    // The title can wake the render owner, but cannot certify GPU\n    // completion by detaching CPU buffers or advancing a guest word.\n    void PassSignals() override {\n        Flush();\n        if (fence_delivery_.Failed()) NoRenderer();\n    }\n"
      ],
      [
        "            case Op::Signal:\n                fences_.fetch_add(1, std::memory_order_release);\n                PassFence(c.where, c.value);\n                break;",
        "            case Op::Signal:\n                if (!fence_delivery_.Failed() &&\n                    !fence_delivery_.Deliver([&] { return inner_->WaitForEventQuery(); }, [&] {\n                        fences_.fetch_add(1, std::memory_order_release);\n                        PassFence(c.where, c.value);\n                    })) {\n                    LOGE(\"Hulk: native GPU fence completion failed; writeback withheld\");\n                }\n                break;"
      ],
      [
        "    uint32_t* signal_where_ = nullptr;  // the last Signal's\n    uint32_t signal_value_ = 0;\n    uint64_t reading_ = 0;  // the last command of the running batch that reads the title's buffers",
        "    ::hulk::xex6534::FenceDelivery fence_delivery_;"
      ],
      [
        "        reading_ = 0;\n",
        "        // GPU fence publication belongs exclusively to Execute.\n"
      ],
      [
        "            if ((c->op == Op::Draw && c->draw.fenced) || c->op == Op::Job) reading_ = c->seq;\n",
        "            // Take does not transfer completion authority to the title thread.\n"
      ],
      [
        "void Detach(Command& c, bool whole) {\n    static thread_local std::vector<StreamFetch> streams;\n    streams = c.streams;\n    DrawArgs a = c.draw;\n    a.streams = streams.empty() ? nullptr : streams.data();\n    a.fenced = false;\n    CopyDraw(a, streams.size(), whole, c);\n}",
        "[[maybe_unused]] void Detach(Command& c, bool whole) {\n    static thread_local std::vector<StreamFetch> streams;\n    streams = c.streams;\n    DrawArgs a = c.draw;\n    a.streams = streams.empty() ? nullptr : streams.data();\n    a.fenced = false;\n    CopyDraw(a, streams.size(), whole, c);\n}"
      ],
      [
        "// a renderer leaving answers its queries within this, and counts the rest as all seen\nconstexpr std::chrono::seconds kAnswerWait{1};\nconstexpr uint32_t kAllSeen = 1u << 24;  // more samples than any title target holds",
        "// A renderer leaving must answer each retained query within this deadline.\nconstexpr std::chrono::seconds kAnswerWait{1};"
      ],
      [
        "    // the leaving renderer answers each ended query not answered yet and counts what each open one saw so far; one it\n    // can't answer in time counts as all seen",
        "    // Preserve measured samples across renderer generations; a failed\n    // measurement cannot certify visibility or a completed title query."
      ],
      [
        "            if (!done) samples = kAllSeen;\n            if (open_[slot]) {\n                carried_[slot] = samples;\n                continue;\n            }",
        "            if (!done) {\n                LOGE(\"Hulk: renderer transition lost a native occlusion measurement\");\n                NoRenderer(); // QA: never certify fabricated samples\n            }\n            if (open_[slot]) {\n                carried_[slot] = uint32_t(std::min<uint64_t>(uint64_t(samples) + carried_[slot], UINT32_MAX));\n                continue;\n            }"
      ],
      [
        "#include <future>\n",
        "// Renderer handover joins the old owner; no promise-based early signal.\n"
      ],
      [
        "    ~ThreadedBackend() override {\n        {\n            std::lock_guard lock(queue_lock_);\n            stop_ = true;\n        }\n        ready_.notify_all();\n        if (thread_.joinable()) thread_.join();\n    }",
        "    ~ThreadedBackend() override { JoinWorker(); }"
      ],
      [
        "        thread_ = std::thread([this] {\n            kernel::UseHostCores();\n            Run();\n        });\n        return true;\n    }\n    void Adopt",
        "        StartWorker();\n        return true;\n    }\n    void Adopt"
      ],
      [
        "    // every command run and every query the title may poll answered, then the renderer gone; the title's other\n    // threads stay out, as d3d9 holds its lock through Present\n    void Stop() {\n        std::promise<void> ran;\n        Run([&ran](Backend&, uint64_t) { ran.set_value(); });\n        ran.get_future().wait();\n        AnswerQueries();\n        inner_.reset();\n    }",
        "    // The producer is serialized by the original d3d9 lock through\n    // Present. Flush every pending command, then wait for the render\n    // worker to retire its last batch and exit. A promise fulfilled\n    // inside Execute was too early: Run still accessed inner_ afterward.\n    void StartWorker() {\n        {\n            std::lock_guard lock(queue_lock_);\n            stop_ = false;\n        }\n        thread_ = std::thread([this] {\n            kernel::UseHostCores();\n            Run();\n        });\n    }\n\n    void JoinWorker() {\n        {\n            std::lock_guard lock(queue_lock_);\n            stop_ = true;\n        }\n        ready_.notify_all();\n        if (thread_.joinable()) thread_.join();\n    }\n\n    void Stop() {\n        Flush();\n        JoinWorker();\n        AnswerQueries();\n        inner_.reset();\n    }"
      ],
      [
        "        if (Start(want)) return;\n        app::Get().renderer = was;\n        if (Start(was)) {\n            app::Save();\n        } else if (!StartOther(was)) {\n            NoRenderer();\n        }\n    }",
        "        if (!Start(want)) {\n            app::Get().renderer = was;\n            if (Start(was)) {\n                app::Save();\n            } else if (!StartOther(was)) {\n                NoRenderer();\n            }\n        }\n        StartWorker();\n    }"
      ],
      [
        "        if (!StartOther(lost) && !Start(lost)) NoRenderer();\n    }",
        "        if (!StartOther(lost) && !Start(lost)) NoRenderer();\n        StartWorker();\n    }"
      ]
    ]
  ],
  [
    "runtime/app/game_code.cpp",
    "e21f5d53a2591989ca513b24466a467cf7c7d71d",
    [
      [
        "bool PrepareGameCode(const GameFiles& game) {",
        "bool PrepareGameCode(const GameFiles& game) {\n    // The USA 6534 HLE offsets and our instruction-level TU fixes are\n    // bound to this exact base image. Do not reuse them with a PAL or\n    // independently patched executable, even if the title ID matches.\n    if (Sha1(game.xex) != \"8d41f0401b4de0e21393b0e35d4c2e3165846695\" ||\n        !game.update.empty() || game.config) {\n        MessageBoxW(nullptr, L\"This QA build requires the pinned, unmodified USA default.xex. \"\n                             L\"Do not add a separate Title Update package.\", kGame.title, MB_ICONERROR);\n        return false;\n    }"
      ]
    ]
  ]
]

# All three direct native backends must consume the same original alpha
# equation as EoR. Canonicalization is restricted to alpha fields; RGB
# factors, blend operators, unknown bits and source register state stay intact.
BLEND_PAIRS = [
    ["#include \"gpu/xenos_format.h\"", "#include \"gpu/xenos_format.h\"\n#include \"eor_original_blend.h\""],
    ["        uint32_t b = k.blend[i];", "        uint32_t b = ::hulk::eor::xdk::CanonicalOriginalAlphaBlend(k.blend[i]);"],
]
BLEND_RENDERERS = ("runtime/gpu/d3d11.cpp", "runtime/gpu/d3d12.cpp", "runtime/gpu/vulkan.cpp")
for path, _, pairs in PATCHES:
    if path in BLEND_RENDERERS:
        pairs.extend(BLEND_PAIRS)

# Native Vulkan resource ownership: keep the real buffer in every index
# cache entry and commit chunk selection only after successful allocation.
VULKAN_UPLOAD_PAIRS = [["struct KeptIndices {\n    const uint8_t* data = nullptr;\n    uint32_t count = 0;\n    uint32_t format = 0;  // index32, then the endian from bit 1\n    uint64_t epoch = 0;\n    uint32_t offset = 0;\n    uint32_t min = 0;\n    uint32_t max = 0;\n};","struct KeptIndices {\n    const uint8_t* data = nullptr;\n    uint32_t count = 0;\n    uint32_t format = 0;  // index32, then the endian from bit 1\n    uint64_t epoch = 0;\n    VkBuffer buffer = VK_NULL_HANDLE;\n    uint32_t offset = 0;\n    uint32_t min = 0;\n    uint32_t max = 0;\n};"],["Alloc VulkanBackend::Take(ChunkRing& ring, VkDeviceSize size, VkDeviceSize align, VkDeviceSize reach) {\n    Frame& f = CurrentFrame();\n    reach = std::max(reach, size);\n    g_perf.upload_bytes += size;\n    if (reach > ring.size) {\n        Buffer b;\n        if (!CreateBuffer(reach, kChunkUsage, kHostWrite, b)) return {};\n        f.garbage.buffers.push_back(b);\n        return {b.buffer, 0, b.mem.map};\n    }\n    VkDeviceSize at = (ring.used + align - 1) & ~(align - 1);\n    if (ring.chunks.empty() || at + reach > ring.size) {\n        if (!ring.chunks.empty()) ring.at++;\n        if (ring.at >= ring.chunks.size()) {\n            Buffer b;\n            if (!CreateBuffer(ring.size, kChunkUsage, kHostWrite, b)) return {};\n            ring.chunks.push_back(b);\n            ring.at = ring.chunks.size() - 1;\n        }\n        at = 0;\n        if (&ring == &f.data) upload_epoch_++;\n        if (&ring == &f.consts) const_epoch_now_++;\n        draw_set_ = VK_NULL_HANDLE;\n    }\n    ring.used = at + size;\n    Buffer& b = ring.chunks[ring.at];\n    return {b.buffer, at, b.mem.map + at};\n}","Alloc VulkanBackend::Take(ChunkRing& ring, VkDeviceSize size, VkDeviceSize align, VkDeviceSize reach) {\n    Frame& f = CurrentFrame();\n    reach = std::max(reach, size);\n    if (!align || (align & (align - 1)) || ring.used > ring.size ||\n        (!ring.chunks.empty() && ring.at >= ring.chunks.size())) return {};\n    g_perf.upload_bytes += size;\n    if (reach > ring.size) {\n        Buffer b;\n        if (!CreateBuffer(reach, kChunkUsage, kHostWrite, b)) return {};\n        if (!b.buffer || !b.mem.map) { DestroyBuffer(b); return {}; }\n        f.garbage.buffers.push_back(b);\n        return {b.buffer, 0, b.mem.map};\n    }\n    VkDeviceSize at = (ring.used + align - 1) & ~(align - 1);\n    if (at < ring.used) return {};\n    if (ring.chunks.empty() || at > ring.size || reach > ring.size - at) {\n        // Commit the new chunk identity only after its allocation succeeds.\n        // A failed allocation must not strand ring.at past the vector.\n        const size_t next = ring.chunks.empty() ? 0 : ring.at + 1;\n        if (next >= ring.chunks.size()) {\n            Buffer b;\n            if (!CreateBuffer(ring.size, kChunkUsage, kHostWrite, b)) return {};\n            if (!b.buffer || !b.mem.map) { DestroyBuffer(b); return {}; }\n            ring.chunks.push_back(b);\n        }\n        ring.at = next;\n        at = 0;\n        if (&ring == &f.data) upload_epoch_++;\n        if (&ring == &f.consts) const_epoch_now_++;\n        draw_set_ = VK_NULL_HANDLE;\n    }\n    Buffer& b = ring.chunks[ring.at];\n    if (!b.buffer || !b.mem.map || at > b.size || reach > b.size - at) return {};\n    ring.used = at + size;\n    return {b.buffer, at, b.mem.map + at};\n}"],["bool VulkanBackend::UploadDirectIndices(const DrawArgs& a, uint32_t& min, uint32_t& max) {\n    uint32_t format = uint32_t(a.index32) | a.index_endian << 1;\n    KeptIndices& kept = kept_indices_[KeptSlot(a.indices, a.count, format)];\n    bool same = kept.epoch == upload_epoch_ && kept.data == a.indices && kept.count == a.count &&\n                kept.format == format;\n    if (a.fenced && same) {\n        min = kept.min;\n        max = kept.max;\n        index_offset_ = kept.offset;\n        return true;\n    }\n    Alloc ib = Take(CurrentFrame().data, a.count * 4, 4);\n    if (!ib.cpu) return false;\n    auto* out = reinterpret_cast<uint32_t*>(ib.cpu);\n    xenos::Endian e = xenos::Endian(a.index_endian);\n    bool swap16 = e == xenos::Endian::Swap8In16;  // of the swaps only 8 in 16 stays within a 16 bit index\n    IndexRange r = a.index32 ? CopyIndices32(a.indices, a.count, e, out)\n                             : CopyIndices16(a.indices, a.count, swap16, out);\n    if (r.min > r.max) return false;\n    min = r.min;\n    max = r.max;\n    index_buffer_ = ib.buffer;\n    index_offset_ = ib.offset;\n    if (a.fenced) kept = {a.indices, a.count, format, upload_epoch_, uint32_t(ib.offset), min, max};\n    return true;\n}","bool VulkanBackend::UploadDirectIndices(const DrawArgs& a, uint32_t& min, uint32_t& max) {\n    if (!a.indices || !a.count || a.count > UINT32_MAX / 4u) return false;\n    uint32_t format = uint32_t(a.index32) | a.index_endian << 1;\n    KeptIndices& kept = kept_indices_[KeptSlot(a.indices, a.count, format)];\n    bool same = kept.epoch == upload_epoch_ && kept.data == a.indices && kept.count == a.count &&\n                kept.format == format && kept.buffer;\n    if (a.fenced && same) {\n        min = kept.min;\n        max = kept.max;\n        index_buffer_ = kept.buffer;\n        index_offset_ = kept.offset;\n        return true;\n    }\n    Alloc ib = Take(CurrentFrame().data, VkDeviceSize(a.count) * 4u, 4);\n    if (!ib.cpu || !ib.buffer || ib.offset > UINT32_MAX) return false;\n    auto* out = reinterpret_cast<uint32_t*>(ib.cpu);\n    xenos::Endian e = xenos::Endian(a.index_endian);\n    bool swap16 = e == xenos::Endian::Swap8In16;  // of the swaps only 8 in 16 stays within a 16 bit index\n    IndexRange r = a.index32 ? CopyIndices32(a.indices, a.count, e, out)\n                             : CopyIndices16(a.indices, a.count, swap16, out);\n    if (r.min > r.max) return false;\n    min = r.min;\n    max = r.max;\n    index_buffer_ = ib.buffer;\n    index_offset_ = ib.offset;\n    if (a.fenced) kept = {a.indices, a.count, format, upload_epoch_, ib.buffer, uint32_t(ib.offset), min, max};\n    return true;\n}"]]
for path, _, pairs in PATCHES:
    if path == "runtime/gpu/vulkan.cpp":
        pairs.extend(VULKAN_UPLOAD_PAIRS)

# All vertex fetches of a draw share one native storage-buffer descriptor.
# Keep ordinary fenced cache hits; reserve the entire uncached footprint
# before publishing offsets and use a single dedicated buffer if required.
VULKAN_STREAM_PREVIOUS = "bool VulkanBackend::UploadStreams(const DrawArgs& a, const ShaderInfo& vs, uint32_t min, uint32_t max) {\n    auto& ring = CurrentFrame().data;\n    auto& fetch = stream_consts_;\n    fetch.assign(std::max<size_t>(vs.fetches.size(), 1), {});\n    auto& copies = stream_copies_;\n    copies.clear();\n    stream_copy_indices_.clear();\n    const VkDeviceSize align = ssbo_align_;\n    const VkDeviceSize limit = props_.limits.maxStorageBufferRange;\n    if (!align || (align & (align - 1)) || !limit || (!vs.fetches.empty() && !a.streams)) return false;\n    const auto advance = [align](VkDeviceSize& at, VkDeviceSize bytes) {\n        if (at > UINT64_MAX - (align - 1)) return false;\n        at = (at + align - 1) & ~(align - 1);\n        if (bytes > UINT64_MAX - at) return false;\n        at += bytes;\n        return true;\n    };\n    const auto bytes_for = [](const StreamCopy& copy) -> VkDeviceSize {\n        return std::max<uint64_t>(copy.end > copy.first ? copy.end - copy.first : 0, 16);\n    };\n    VkDeviceSize full = 0;\n    for (size_t k = 0; k < vs.fetches.size(); ++k) {\n        const StreamFetch& sf = a.streams[k];\n        VertexFetchConstant c = sf.fetch;\n        c.format |= sf.endian << 8;\n        const uint32_t stride = std::max(c.stride, 4u);\n        // Preserve the source fetch interval and signed base vertex semantics.\n        const int64_t low = vs.fetch_anywhere ? 0 : std::max<int64_t>(int64_t(min) + a.base_vertex, 0);\n        const int64_t high = vs.fetch_anywhere ? UINT32_MAX : std::max<int64_t>(int64_t(max) + a.base_vertex + 1, 0);\n        if (uint64_t(low) > UINT64_MAX / stride || uint64_t(high) > UINT64_MAX / stride) return false;\n        const uint64_t first = std::max<uint64_t>(uint64_t(low) * stride, sf.first);\n        const uint64_t end = std::min<uint64_t>(uint64_t(high) * stride, sf.size);\n        if (end > first && !sf.data) return false;\n        auto it = std::find_if(copies.begin(), copies.end(), [&](const StreamCopy& copy) {\n            return copy.data == sf.data && copy.stride == stride && copy.source_first == sf.first &&\n                   copy.first == first && copy.end == end;\n        });\n        if (it == copies.end()) {\n            copies.push_back({sf.data, stride, sf.first, first, end});\n            if (!advance(full, bytes_for(copies.back()))) return false;\n            it = copies.end() - 1;\n        }\n        stream_copy_indices_.push_back(size_t(it - copies.begin()));\n        fetch[k] = c;\n    }\n    // Even a vertex-ID-only shader needs a valid storage descriptor.\n    if (copies.empty()) {\n        if (limit < 16) return false;\n        if (!ring.chunks.empty() && ring.at < ring.chunks.size() && ring.chunks[ring.at].buffer &&\n            ring.chunks[ring.at].size <= limit) {\n            vertex_buffer_ = ring.chunks[ring.at].buffer;\n        } else {\n            const auto dummy = Take(ring, 16, align);\n            if (!dummy.cpu || !dummy.buffer || ring.size > limit) return false;\n            std::memset(dummy.cpu, 0, 16);\n            vertex_buffer_ = dummy.buffer;\n        }\n        BindBuffer(kCbFetch, fetch.data(), uint32_t(fetch.size() * sizeof(VertexFetchConstant)));\n        return true;\n    }\n    if (full > limit || full > UINT32_MAX || ring.size > limit) return false;\n    const bool has_chunk = !ring.chunks.empty() && ring.at < ring.chunks.size() && ring.chunks[ring.at].buffer;\n    const VkBuffer current = has_chunk ? ring.chunks[ring.at].buffer : VK_NULL_HANDLE;\n    VkDeviceSize needed = ring.used;\n    // Snapshot cache hits before writing any cache slot: two streams may\n    // hash to the same slot, but both old byte ranges remain live.\n    for (auto& copy : copies) {\n        const auto& kept = kept_vertices_[KeptSlot(copy.data, copy.first, copy.end)];\n        copy.reused = a.fenced && current && kept.buffer == current && kept.epoch == upload_epoch_ &&\n                      kept.data == copy.data && kept.source_first == copy.source_first &&\n                      kept.first == copy.first && kept.end == copy.end &&\n                      kept.offset <= ring.size && bytes_for(copy) <= ring.size - kept.offset;\n        if (copy.reused) copy.offset = kept.offset;\n        else if (!advance(needed, bytes_for(copy))) return false;\n    }\n    const bool same_chunk = has_chunk && needed <= ring.size;\n    Alloc dedicated{};\n    if (!same_chunk) {\n        for (auto& copy : copies) copy.reused = false;\n        if (full > ring.size) {\n            // One combined allocation is necessary: the shader ABI has\n            // one storage-buffer descriptor for all its vertex elements.\n            dedicated = Take(ring, full, align);\n            if (!dedicated.cpu || !dedicated.buffer || dedicated.offset != 0) return false;\n            vertex_buffer_ = dedicated.buffer;\n        } else {\n            const auto reserved = Take(ring, 0, align, full);\n            if (!reserved.cpu || !reserved.buffer) return false;\n            vertex_buffer_ = reserved.buffer;\n        }\n    } else {\n        vertex_buffer_ = current;\n    }\n    VkDeviceSize cursor = 0;\n    for (auto& copy : copies) {\n        if (copy.reused) continue;\n        const VkDeviceSize size = bytes_for(copy);\n        Alloc v{};\n        if (dedicated.buffer) {\n            if (!advance(cursor, size) || cursor > full) return false;\n            v = {dedicated.buffer, cursor - size, dedicated.cpu + cursor - size};\n        } else {\n            v = Take(ring, size, align);\n        }\n        if (!v.cpu || v.buffer != vertex_buffer_ || v.offset > UINT32_MAX) return false;\n        const uint64_t bytes = copy.end > copy.first ? copy.end - copy.first : 0;\n        if (bytes) std::memcpy(v.cpu, copy.data + (copy.first - copy.source_first), size_t(bytes));\n        if (size > bytes) std::memset(v.cpu + bytes, 0, size_t(size - bytes));\n        copy.offset = uint32_t(v.offset);\n        if (a.fenced && !dedicated.buffer) {\n            auto& kept = kept_vertices_[KeptSlot(copy.data, copy.first, copy.end)];\n            kept = {copy.data, copy.first, copy.end, upload_epoch_, copy.source_first, v.buffer, copy.offset};\n        }\n    }\n    for (size_t k = 0; k < vs.fetches.size(); ++k) {\n        const auto& copy = copies[stream_copy_indices_[k]];\n        // Intentional modulo-32-bit adjustment: original shader fetch\n        // addresses are uint32_t, including negative rebased vertices.\n        fetch[k].address += uint32_t(uint64_t(copy.offset) - copy.first);\n    }\n    BindBuffer(kCbFetch, fetch.data(), uint32_t(fetch.size() * sizeof(VertexFetchConstant)));\n    return true;\n}"
VULKAN_STREAM_PAIRS = [["struct KeptVertices {\n    const uint8_t* data = nullptr;\n    uint64_t first = 0;\n    uint64_t end = 0;\n    uint64_t epoch = 0;\n    uint32_t offset = 0;  // in the data chunk\n};","struct KeptVertices {\n    const uint8_t* data = nullptr;\n    uint64_t first = 0;\n    uint64_t end = 0;\n    uint64_t epoch = 0;\n    uint32_t source_first = 0;\n    VkBuffer buffer = VK_NULL_HANDLE;\n    uint32_t offset = 0;  // in the exact owning data chunk\n};"],["    void UploadStreams(const DrawArgs& a, const ShaderInfo& vs, uint32_t min, uint32_t max);","    bool UploadStreams(const DrawArgs& a, const ShaderInfo& vs, uint32_t min, uint32_t max);"],["    std::vector<std::pair<std::pair<const uint8_t*, uint32_t>, uint32_t>> stream_copies_;","    struct StreamCopy {\n        const uint8_t* data = nullptr;\n        uint32_t stride = 0, source_first = 0;\n        uint64_t first = 0, end = 0;\n        uint32_t offset = 0;\n        bool reused = false;\n    };\n    std::vector<StreamCopy> stream_copies_;\n    std::vector<size_t> stream_copy_indices_;\n    VkBuffer vertex_buffer_ = VK_NULL_HANDLE;"],["void VulkanBackend::UploadStreams(const DrawArgs& a, const ShaderInfo& vs, uint32_t min, uint32_t max) {\n    std::vector<VertexFetchConstant>& fetch = stream_consts_;\n    fetch.assign(std::max<size_t>(vs.fetches.size(), 1), {});\n    auto& copied = stream_copies_;  // stream and stride to chunk offset of vertex 0\n    copied.clear();\n    for (size_t k = 0; k < vs.fetches.size(); k++) {\n        const StreamFetch& sf = a.streams[k];\n        VertexFetchConstant c = sf.fetch;\n        c.format |= sf.endian << 8;\n        uint32_t stride = std::max(c.stride, 4u);\n        auto key = std::make_pair(sf.data, stride);\n        auto it = std::find_if(copied.begin(), copied.end(), [&](const auto& c) { return c.first == key; });\n        if (it == copied.end()) {\n            // a shader computing its fetch indices may read any vertex of a stream\n            int64_t low = vs.fetch_anywhere ? 0 : std::max<int64_t>(int64_t(min) + a.base_vertex, 0);\n            int64_t high = vs.fetch_anywhere ? UINT32_MAX : std::max<int64_t>(int64_t(max) + a.base_vertex + 1, 0);\n            uint64_t first = std::max<uint64_t>(uint64_t(low) * stride, sf.first);\n            uint64_t end = std::min<uint64_t>(uint64_t(high) * stride, sf.size);\n            uint64_t bytes = end > first ? end - first : 0;\n            KeptVertices& kept = kept_vertices_[KeptSlot(sf.data, first, end)];\n            bool same = kept.epoch == upload_epoch_ && kept.data == sf.data && kept.first == first &&\n                        kept.end == end;\n            if (a.fenced && same) {\n                copied.emplace_back(key, uint32_t(kept.offset - first));\n            } else {\n                Alloc v = Take(CurrentFrame().data, std::max<uint64_t>(bytes, 16), ssbo_align_);\n                if (a.fenced) kept = {sf.data, first, end, upload_epoch_, uint32_t(v.offset)};\n                if (bytes && v.cpu) std::memcpy(v.cpu, sf.data + (first - sf.first), size_t(bytes));\n                copied.emplace_back(key, uint32_t(v.offset - first));\n            }\n            it = copied.end() - 1;\n        }\n        c.address += it->second;\n        fetch[k] = c;\n    }\n    BindBuffer(kCbFetch, fetch.data(), uint32_t(fetch.size() * sizeof(VertexFetchConstant)));\n}","bool VulkanBackend::UploadStreams(const DrawArgs& a, const ShaderInfo& vs, uint32_t min, uint32_t max) {\n    auto& ring = CurrentFrame().data;\n    auto& fetch = stream_consts_;\n    fetch.assign(std::max<size_t>(vs.fetches.size(), 1), {});\n    auto& copies = stream_copies_;\n    copies.clear();\n    stream_copy_indices_.clear();\n    const VkDeviceSize align = ssbo_align_;\n    const VkDeviceSize limit = props_.limits.maxStorageBufferRange;\n    if (!align || (align & (align - 1)) || !limit || (!vs.fetches.empty() && !a.streams)) return false;\n    const auto advance = [align](VkDeviceSize& at, VkDeviceSize bytes) {\n        if (at > UINT64_MAX - (align - 1)) return false;\n        at = (at + align - 1) & ~(align - 1);\n        if (bytes > UINT64_MAX - at) return false;\n        at += bytes;\n        return true;\n    };\n    const auto bytes_for = [](const StreamCopy& copy) -> VkDeviceSize {\n        return std::max<uint64_t>(copy.end > copy.first ? copy.end - copy.first : 0, 16);\n    };\n    VkDeviceSize full = 0;\n    for (size_t k = 0; k < vs.fetches.size(); ++k) {\n        const StreamFetch& sf = a.streams[k];\n        VertexFetchConstant c = sf.fetch;\n        c.format |= sf.endian << 8;\n        const uint32_t stride = std::max(c.stride, 4u);\n        // Preserve the source fetch interval and signed base vertex semantics.\n        const int64_t low = vs.fetch_anywhere ? 0 : std::max<int64_t>(int64_t(min) + a.base_vertex, 0);\n        const int64_t high = vs.fetch_anywhere ? UINT32_MAX : std::max<int64_t>(int64_t(max) + a.base_vertex + 1, 0);\n        if (uint64_t(low) > UINT64_MAX / stride || uint64_t(high) > UINT64_MAX / stride) return false;\n        const uint64_t first = std::max<uint64_t>(uint64_t(low) * stride, sf.first);\n        const uint64_t end = std::min<uint64_t>(uint64_t(high) * stride, sf.size);\n        if (end > first && !sf.data) return false;\n        auto it = std::find_if(copies.begin(), copies.end(), [&](const StreamCopy& copy) {\n            return copy.data == sf.data && copy.stride == stride && copy.source_first == sf.first &&\n                   copy.first == first && copy.end == end;\n        });\n        if (it == copies.end()) {\n            copies.push_back({sf.data, stride, sf.first, first, end});\n            if (!advance(full, bytes_for(copies.back()))) return false;\n            it = copies.end() - 1;\n        }\n        stream_copy_indices_.push_back(size_t(it - copies.begin()));\n        fetch[k] = c;\n    }\n    // Even a vertex-ID-only shader needs a valid storage descriptor.\n    if (copies.empty()) {\n        if (limit < 16) return false;\n        if (!ring.chunks.empty() && ring.at < ring.chunks.size() && ring.chunks[ring.at].buffer &&\n            ring.chunks[ring.at].size <= limit) {\n            vertex_buffer_ = ring.chunks[ring.at].buffer;\n        } else {\n            const auto dummy = Take(ring, 16, align);\n            if (!dummy.cpu || !dummy.buffer || ring.size > limit) return false;\n            std::memset(dummy.cpu, 0, 16);\n            vertex_buffer_ = dummy.buffer;\n        }\n        return true;\n    }\n    if (full > limit || full > UINT32_MAX || ring.size > limit) return false;\n    const bool has_chunk = !ring.chunks.empty() && ring.at < ring.chunks.size() && ring.chunks[ring.at].buffer;\n    const VkBuffer current = has_chunk ? ring.chunks[ring.at].buffer : VK_NULL_HANDLE;\n    VkDeviceSize needed = ring.used;\n    // Snapshot cache hits before writing any cache slot: two streams may\n    // hash to the same slot, but both old byte ranges remain live.\n    for (auto& copy : copies) {\n        const auto& kept = kept_vertices_[KeptSlot(copy.data, copy.first, copy.end)];\n        copy.reused = a.fenced && current && kept.buffer == current && kept.epoch == upload_epoch_ &&\n                      kept.data == copy.data && kept.source_first == copy.source_first &&\n                      kept.first == copy.first && kept.end == copy.end &&\n                      kept.offset <= ring.size && bytes_for(copy) <= ring.size - kept.offset;\n        if (copy.reused) copy.offset = kept.offset;\n        else if (!advance(needed, bytes_for(copy))) return false;\n    }\n    const bool same_chunk = has_chunk && needed <= ring.size;\n    Alloc dedicated{};\n    if (!same_chunk) {\n        for (auto& copy : copies) copy.reused = false;\n        if (full > ring.size) {\n            // One combined allocation is necessary: the shader ABI has\n            // one storage-buffer descriptor for all its vertex elements.\n            dedicated = Take(ring, full, align);\n            if (!dedicated.cpu || !dedicated.buffer || dedicated.offset != 0) return false;\n            vertex_buffer_ = dedicated.buffer;\n        } else {\n            const auto reserved = Take(ring, 0, align, full);\n            if (!reserved.cpu || !reserved.buffer) return false;\n            vertex_buffer_ = reserved.buffer;\n        }\n    } else {\n        vertex_buffer_ = current;\n    }\n    VkDeviceSize cursor = 0;\n    for (auto& copy : copies) {\n        if (copy.reused) continue;\n        const VkDeviceSize size = bytes_for(copy);\n        Alloc v{};\n        if (dedicated.buffer) {\n            if (!advance(cursor, size) || cursor > full) return false;\n            v = {dedicated.buffer, cursor - size, dedicated.cpu + cursor - size};\n        } else {\n            v = Take(ring, size, align);\n        }\n        if (!v.cpu || v.buffer != vertex_buffer_ || v.offset > UINT32_MAX) return false;\n        const uint64_t bytes = copy.end > copy.first ? copy.end - copy.first : 0;\n        if (bytes) std::memcpy(v.cpu, copy.data + (copy.first - copy.source_first), size_t(bytes));\n        if (size > bytes) std::memset(v.cpu + bytes, 0, size_t(size - bytes));\n        copy.offset = uint32_t(v.offset);\n        if (a.fenced && !dedicated.buffer) {\n            auto& kept = kept_vertices_[KeptSlot(copy.data, copy.first, copy.end)];\n            kept = {copy.data, copy.first, copy.end, upload_epoch_, copy.source_first, v.buffer, copy.offset};\n        }\n    }\n    for (size_t k = 0; k < vs.fetches.size(); ++k) {\n        const auto& copy = copies[stream_copy_indices_[k]];\n        // Intentional modulo-32-bit adjustment: original shader fetch\n        // addresses are uint32_t, including negative rebased vertices.\n        fetch[k].address += uint32_t(uint64_t(copy.offset) - copy.first);\n    }\n    return true;\n}"],["    Frame& f = CurrentFrame();\n    VkBuffer consts = f.consts.chunks[f.consts.at].buffer;\n    VkBuffer data = f.data.chunks[f.data.at].buffer;","    Frame& f = CurrentFrame();\n    if (f.consts.chunks.empty() || f.consts.at >= f.consts.chunks.size() || !vertex_buffer_)\n        return VK_NULL_HANDLE;\n    VkBuffer consts = f.consts.chunks[f.consts.at].buffer;\n    VkBuffer data = vertex_buffer_;"],["    UploadStreams(a, vs->info, min, max);","    if (!UploadStreams(a, vs->info, min, max)) return;"]]
for path, _, pairs in PATCHES:
    if path == "runtime/gpu/vulkan.cpp":
        pairs.extend(VULKAN_STREAM_PAIRS)

# Prepare all five dynamic uniform bindings only after the last target
# pass. Allocation failure must never publish cached constant offsets.
VULKAN_UNIFORM_PAIRS = [["constexpr uint32_t kDrawConsts = 64u << 10;        // a draw's constant buffers, at most","// Draw constant capacity is calculated after texture/target work."],["    void BindConstants(const State& s, const DrawConstants& c);","    bool BindConstants(const State& s, const DrawConstants& c);"],["    void BindFloats(ShaderStage stage, const uint8_t* be, const uint64_t (&read)[2]);","    bool BindFloats(ShaderStage stage, const uint8_t* be, const uint64_t (&read)[2]);"],["    void BindBuffer(uint32_t slot, const void* data, uint32_t size);","    bool BindBuffer(uint32_t slot, const void* data, uint32_t size);"],["void VulkanBackend::BindBuffer(uint32_t slot, const void* data, uint32_t size) {\n    Held& h = held_[slot];\n    bool same = h.epoch == const_epoch_now_ && h.bytes.size() == size && std::memcmp(h.bytes.data(), data, size) == 0;\n    if (!same) {\n        Alloc a = Take(CurrentFrame().consts, size, ubo_align_, kCbRange[slot]);\n        if (a.cpu) std::memcpy(a.cpu, data, size);\n        auto* p = static_cast<const uint8_t*>(data);\n        h.bytes.assign(p, p + size);\n        h.offset = uint32_t(a.offset);\n        h.epoch = const_epoch_now_;\n    }\n    offsets_[slot] = h.offset;\n}","bool VulkanBackend::BindBuffer(uint32_t slot, const void* data, uint32_t size) {\n    if (slot >= kDrawBuffers || !data || !size || size > kCbRange[slot]) return false;\n    Held& h = held_[slot];\n    bool same = h.epoch == const_epoch_now_ && h.bytes.size() == size && std::memcmp(h.bytes.data(), data, size) == 0;\n    if (!same) {\n        auto& ring = CurrentFrame().consts;\n        Alloc a = Take(ring, size, ubo_align_, kCbRange[slot]);\n        if (!a.cpu || !a.buffer || a.offset > UINT32_MAX || ring.chunks.empty() ||\n            ring.at >= ring.chunks.size() || a.buffer != ring.chunks[ring.at].buffer) return false;\n        std::memcpy(a.cpu, data, size);\n        auto* p = static_cast<const uint8_t*>(data);\n        h.bytes.assign(p, p + size);\n        h.offset = uint32_t(a.offset);\n        h.epoch = const_epoch_now_;\n    }\n    offsets_[slot] = h.offset;\n    return true;\n}"],["void VulkanBackend::BindFloats(ShaderStage stage, const uint8_t* be, const uint64_t (&read)[2]) {\n    constexpr uint32_t kBlock = 32;  // two constants, a bit of read\n    uint32_t side = stage == ShaderStage::Vertex ? 0 : 1;\n    uint32_t slot = side == 0 ? kCbFloats : kCbPsFloats;\n    uint64_t(&held)[2] = const_held_[side];\n    bool same = const_valid_[side] && const_epoch_[side] == const_epoch_now_ && !(read[0] & ~held[0]) &&\n                !(read[1] & ~held[1]);\n    for (uint32_t w = 0; w < 2 && same; w++) {\n        for (uint64_t m = read[w]; m && same; m &= m - 1) {\n            uint32_t at = (w * 64 + uint32_t(std::countr_zero(m))) * kBlock;\n            same = std::memcmp(const_last_[side] + at, be + at, kBlock) == 0;\n        }\n    }\n    if (!same) {\n        uint32_t hi = 0;\n        if (read[0] | read[1]) hi = read[1] ? 128 - std::countl_zero(read[1]) : 64 - std::countl_zero(read[0]);\n        uint32_t end = std::max(hi * kBlock, kBlock);\n        Alloc a = Take(CurrentFrame().consts, end, ubo_align_, kConstBytes);\n        for (uint32_t w = 0; w < 2 && a.cpu; w++) {\n            for (uint64_t m = read[w]; m; m &= m - 1) {\n                uint32_t at = (w * 64 + uint32_t(std::countr_zero(m))) * kBlock;\n                for (uint32_t i = 0; i < kBlock; i += 4) {\n                    uint32_t v = Be32(be + at + i);\n                    std::memcpy(a.cpu + at + i, &v, 4);\n                }\n                std::memcpy(const_last_[side] + at, be + at, kBlock);\n            }\n        }\n        held[0] = read[0];\n        held[1] = read[1];\n        const_offset_[side] = uint32_t(a.offset);\n        const_valid_[side] = true;\n        const_epoch_[side] = const_epoch_now_;\n    }\n    offsets_[slot] = const_offset_[side];\n}","bool VulkanBackend::BindFloats(ShaderStage stage, const uint8_t* be, const uint64_t (&read)[2]) {\n    if (!be) return false;\n    constexpr uint32_t kBlock = 32;  // two constants, a bit of read\n    uint32_t side = stage == ShaderStage::Vertex ? 0 : 1;\n    uint32_t slot = side == 0 ? kCbFloats : kCbPsFloats;\n    uint64_t(&held)[2] = const_held_[side];\n    bool same = const_valid_[side] && const_epoch_[side] == const_epoch_now_ && !(read[0] & ~held[0]) &&\n                !(read[1] & ~held[1]);\n    for (uint32_t w = 0; w < 2 && same; w++) {\n        for (uint64_t m = read[w]; m && same; m &= m - 1) {\n            uint32_t at = (w * 64 + uint32_t(std::countr_zero(m))) * kBlock;\n            same = std::memcmp(const_last_[side] + at, be + at, kBlock) == 0;\n        }\n    }\n    if (!same) {\n        uint32_t hi = 0;\n        if (read[0] | read[1]) hi = read[1] ? 128 - std::countl_zero(read[1]) : 64 - std::countl_zero(read[0]);\n        uint32_t end = std::max(hi * kBlock, kBlock);\n        auto& ring = CurrentFrame().consts;\n        Alloc a = Take(ring, end, ubo_align_, kConstBytes);\n        if (!a.cpu || !a.buffer || a.offset > UINT32_MAX || ring.chunks.empty() ||\n            ring.at >= ring.chunks.size() || a.buffer != ring.chunks[ring.at].buffer) return false;\n        for (uint32_t w = 0; w < 2; w++) {\n            for (uint64_t m = read[w]; m; m &= m - 1) {\n                uint32_t at = (w * 64 + uint32_t(std::countr_zero(m))) * kBlock;\n                for (uint32_t i = 0; i < kBlock; i += 4) {\n                    uint32_t v = Be32(be + at + i);\n                    std::memcpy(a.cpu + at + i, &v, 4);\n                }\n                std::memcpy(const_last_[side] + at, be + at, kBlock);\n            }\n        }\n        held[0] = read[0];\n        held[1] = read[1];\n        const_offset_[side] = uint32_t(a.offset);\n        const_valid_[side] = true;\n        const_epoch_[side] = const_epoch_now_;\n    }\n    offsets_[slot] = const_offset_[side];\n    return true;\n}"],["void VulkanBackend::BindConstants(const State& s, const DrawConstants& c) {\n    static const uint64_t kNone[2] = {};\n    BindFloats(ShaderStage::Vertex, s.consts, s.vs->info.constants);\n    BindFloats(ShaderStage::Pixel, s.consts + kConstBytes, s.ps ? s.ps->info.constants : kNone);\n    uint32_t flow[sizeof(FlowConstants) / 4];\n    for (uint32_t i = 0; i < 8; i++) flow[i] = Be32(s.bools + i * 4);\n    for (uint32_t i = 0; i < 32; i++) flow[8 + i] = Be32(s.loops + i * 4);\n    BindBuffer(kCbFlow, flow, sizeof(flow));\n    BindBuffer(kCbDraw, &c, sizeof(c));\n}","bool VulkanBackend::BindConstants(const State& s, const DrawConstants& c) {\n    if (!s.vs || !s.consts || !s.bools || !s.loops || stream_consts_.empty() ||\n        stream_consts_.size() > kCbRange[kCbFetch] / sizeof(VertexFetchConstant)) return false;\n    auto& ring = CurrentFrame().consts;\n    const auto align = ubo_align_;\n    if (!align || (align & (align - 1)) || ring.size > UINT32_MAX || align > ring.size) return false;\n    // All five dynamic bindings must refer to one actual constant chunk.\n    // Reserve AFTER any texture/target pass, which may use this same ring.\n    constexpr VkDeviceSize ranges = kCbRange[kCbFetch] + kCbRange[kCbFloats] +\n        kCbRange[kCbPsFloats] + kCbRange[kCbFlow] + kCbRange[kCbDraw];\n    const VkDeviceSize reach = ranges + 5u * (align - 1u);\n    if (reach > ring.size) return false;\n    const auto reserved = Take(ring, 0, 1, reach);\n    if (!reserved.cpu || !reserved.buffer || ring.chunks.empty() || ring.at >= ring.chunks.size() ||\n        reserved.buffer != ring.chunks[ring.at].buffer) return false;\n    const auto epoch = const_epoch_now_;\n    static const uint64_t kNone[2] = {};\n    if (!BindBuffer(kCbFetch, stream_consts_.data(), uint32_t(stream_consts_.size() * sizeof(VertexFetchConstant))) ||\n        !BindFloats(ShaderStage::Vertex, s.consts, s.vs->info.constants) ||\n        !BindFloats(ShaderStage::Pixel, s.consts + kConstBytes, s.ps ? s.ps->info.constants : kNone)) return false;\n    uint32_t flow[sizeof(FlowConstants) / 4];\n    for (uint32_t i = 0; i < 8; i++) flow[i] = Be32(s.bools + i * 4);\n    for (uint32_t i = 0; i < 32; i++) flow[8 + i] = Be32(s.loops + i * 4);\n    return BindBuffer(kCbFlow, flow, sizeof(flow)) && BindBuffer(kCbDraw, &c, sizeof(c)) &&\n        epoch == const_epoch_now_;\n}"],["    Take(CurrentFrame().consts, 0, 1, kDrawConsts);","    // Constants are allocated together after texture and target passes."],["    BindConstants(s, c);","    if (!BindConstants(s, c)) return;"]]
for path, _, pairs in PATCHES:
    if path == "runtime/gpu/vulkan.cpp":
        pairs.extend(VULKAN_UNIFORM_PAIRS)

# Previous D3D12 event-only patch, normalized before the new split-query ABI.
D3D12_PREVIOUS_EVENT = "bool D3D12Backend::WaitForEventQuery() {\n    // An open D3D12 occlusion query cannot span command lists.\n    if (lost_ || open_queries_) return false;\n    if (FAILED(L().cl->Close())) { lost_ = true; return false; }\n    ID3D12CommandList* lists[] = {L().cl.Get()};\n    latency::Executed();\n    queue_->ExecuteCommandLists(1, lists);\n    const uint64_t value = ++fence_value_;\n    if (FAILED(queue_->Signal(fence_.Get(), value))) { lost_ = true; return false; }\n    CurrentFrame().fence = value;\n    // Same allocator/recording lifetime as upstream Kick, without\n    // resetting or recycling the allocator while work is in flight.\n    if (FAILED(L().cl->Reset(CurrentFrame().alloc.Get(), nullptr))) { lost_ = true; return false; }\n    Rebind();\n    const uint64_t until = GetTickCount64() + 5000u;\n    do {\n        const uint64_t done = fence_->GetCompletedValue();\n        if (done == UINT64_MAX || FAILED(dev_->GetDeviceRemovedReason())) { lost_ = true; return false; }\n        if (done >= value) return true;\n        Sleep(1);\n    } while (GetTickCount64() < until);\n    return false;\n}\n\nbool D3D12Backend::QueryResult(uint32_t q, uint32_t& samples) {"
D3D12_EVENT_ANCHOR = "bool D3D12Backend::QueryResult(uint32_t q, uint32_t& samples) {"

# Applied after the event/query changes; reversed before checking upstream.
VULKAN_RECORDING_PAIRS = [
  [
    "void VulkanBackend::Submit(bool wait, const Presenting* p) {\n    if (lost_) return;\n    EndRendering();",
    "void VulkanBackend::Submit(bool wait, const Presenting* p) {\n    if (lost_) return;\n    // A timeline value is committed only after Vulkan accepts the submission.\n    if (value_ == UINT64_MAX) { lost_ = true; return; }\n    const uint64_t next = value_ + 1;\n    EndRendering();"
  ],
  [
    "signals[0] = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, timeline_, ++value_,",
    "signals[0] = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, timeline_, next,"
  ],
  [
    "    f.value = value_;\n    for (uint32_t q : open_queries_) title_queries_[q].value = value_;",
    "    value_ = next;\n    f.value = value_;\n    for (uint32_t q : open_queries_) title_queries_[q].value = value_;"
  ],
  [
    "    void Begin();",
    "    bool Begin();"
  ],
  [
    "void VulkanBackend::Begin() {\n    Frame& f = CurrentFrame();\n    if (f.used + 2 > f.buffers.size()) {\n        VkCommandBuffer cbs[2];\n        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};\n        ai.commandPool = f.pool;\n        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;\n        ai.commandBufferCount = 2;\n        vkAllocateCommandBuffers(device_, &ai, cbs);\n        f.buffers.insert(f.buffers.end(), std::begin(cbs), std::end(cbs));\n    }\n    f.upload = f.buffers[f.used];\n    f.cmd = f.buffers[f.used + 1];\n    f.used += 2;\n    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};\n    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;\n    vkBeginCommandBuffer(f.upload, &bi);\n    vkBeginCommandBuffer(f.cmd, &bi);\n    Unbind();\n}",
    "bool VulkanBackend::Begin() {\n    if (lost_) return false;\n    Frame& f = CurrentFrame();\n    if (f.used > f.buffers.size()) {\n        lost_ = true;\n        return false;\n    }\n    if (f.buffers.size() - f.used < 2) {\n        VkCommandBuffer cbs[2]{};\n        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};\n        ai.commandPool = f.pool;\n        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;\n        ai.commandBufferCount = 2;\n        if (vkAllocateCommandBuffers(device_, &ai, cbs) != VK_SUCCESS) {\n            lost_ = true;\n            LOGE(\"Vulkan: native command buffer allocation failed\");\n            return false;\n        }\n        f.buffers.insert(f.buffers.end(), std::begin(cbs), std::end(cbs));\n    }\n    const VkCommandBuffer upload = f.buffers[f.used];\n    const VkCommandBuffer cmd = f.buffers[f.used + 1];\n    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};\n    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;\n    if (vkBeginCommandBuffer(upload, &bi) != VK_SUCCESS ||\n        vkBeginCommandBuffer(cmd, &bi) != VK_SUCCESS) {\n        lost_ = true;\n        LOGE(\"Vulkan: native command buffer begin failed\");\n        return false;\n    }\n    // Publish only a complete recording pair. On partial failure the pool\n    // retains ownership; no further recording or recycling is permitted.\n    f.upload = upload;\n    f.cmd = cmd;\n    f.used += 2;\n    Unbind();\n    return true;\n}"
  ],
  [
    "    LoadPipelineCache();\n    Begin();\n    CreateDummies();",
    "    LoadPipelineCache();\n    if (!Begin()) return false;\n    CreateDummies();"
  ],
  [
    "    const uint64_t value = value_;\n    Begin();\n    VkSemaphoreWaitInfo",
    "    const uint64_t value = value_;\n    if (!Begin()) return false;\n    VkSemaphoreWaitInfo"
  ],
  [
    "        if (lost_) return false;\n        Begin();\n    }\n    const uint64_t completed",
    "        if (lost_ || !Begin()) return false;\n    }\n    const uint64_t completed"
  ],
  [
    "                if (lost_) return;\n                Begin();\n            }\n            VkSemaphoreWaitInfo",
    "                if (lost_ || !Begin()) return;\n            }\n            VkSemaphoreWaitInfo"
  ],
  [
    "    if (!RecycleFrame(CurrentFrame())) return;\n    Begin();",
    "    if (!RecycleFrame(CurrentFrame()) || !Begin()) return;"
  ],
  [
    "    Begin();\n    std::vector<uint8_t> px(readback.mem.map,",
    "    if (!Begin()) {\n        Retire(copy);\n        Retire(readback);\n        return;\n    }\n    std::vector<uint8_t> px(readback.mem.map,"
  ]
]

VULKAN_WSI_PAIRS = [
  [
    "    const VkResult result = vkWaitSemaphores(device_, &wi, UINT64_MAX);",
    "    // Match the existing native event wait budget; never certify a timeout.\n    const VkResult result = vkWaitSemaphores(device_, &wi, 5000000000ull);"
  ],
  [
    "bool VulkanBackend::WaitForEventQuery() {\n    if (lost_) return false;\n    // Existing Submit records both uploads and draws before signaling\n    // the timeline. Start a fresh recording, retaining all resources.\n    Submit(false);\n    if (lost_) return false;\n    const uint64_t value = value_;\n    if (!Begin()) return false;\n    VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};\n    wi.semaphoreCount = 1;\n    wi.pSemaphores = &timeline_;\n    wi.pValues = &value;\n    const VkResult result = vkWaitSemaphores(device_, &wi, 5000000000ull);\n    if (result == VK_ERROR_DEVICE_LOST) lost_ = true;\n    return result == VK_SUCCESS;\n}",
    "bool VulkanBackend::WaitForEventQuery() {\n    if (lost_) return false;\n    // Existing Submit records both uploads and draws before signaling\n    // the timeline. Start a fresh recording, retaining all resources.\n    const uint64_t previous = value_;\n    Submit(false);\n    if (lost_) return false;\n    const uint64_t value = value_;\n    if (value <= previous) { lost_ = true; return false; }\n    if (!Begin()) return false;\n    return WaitValue(value);\n}"
  ],
  [
    "    VkSurfaceCapabilitiesKHR caps;\n    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_, surface_, &caps);",
    "    VkSurfaceCapabilitiesKHR caps{};\n    if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_, surface_, &caps) != VK_SUCCESS) {\n        lost_ = true;\n        return false;\n    }"
  ],
  [
    "    for (int i = 0; i < kTries && r == VK_ERROR_NATIVE_WINDOW_IN_USE_KHR; i++) {\n        if (i) Sleep(25);\n        r = vkCreateSwapchainKHR(device_, &ci, nullptr, &swapchain_);\n    }\n    if (r != VK_SUCCESS) {\n        swapchain_ = old;\n        LOGE(\"Vulkan: no swap chain (%d)\", int(r));\n        return false;\n    }\n    DestroySwapImages();",
    "    VkSwapchainKHR next = VK_NULL_HANDLE;\n    // oldSwapchain is retired by the first create attempt, even on error.\n    // Retain its handle only for destruction by the render owner.\n    for (int i = 0; i < (old ? 1 : kTries) && r == VK_ERROR_NATIVE_WINDOW_IN_USE_KHR; i++) {\n        if (i) Sleep(25);\n        r = vkCreateSwapchainKHR(device_, &ci, nullptr, &next);\n    }\n    if (r != VK_SUCCESS) {\n        lost_ = true;\n        LOGE(\"Vulkan: no swap chain (%d)\", int(r));\n        return false;\n    }\n    swapchain_ = next;\n    DestroySwapImages();"
  ],
  [
    "    vkGetSwapchainImagesKHR(device_, swapchain_, &count, nullptr);\n    std::vector<VkImage> images(count);\n    vkGetSwapchainImagesKHR(device_, swapchain_, &count, images.data());\n    for (VkImage image : images) {",
    "    if (vkGetSwapchainImagesKHR(device_, swapchain_, &count, nullptr) != VK_SUCCESS || !count) {\n        lost_ = true;\n        return false;\n    }\n    std::vector<VkImage> images(count);\n    if (vkGetSwapchainImagesKHR(device_, swapchain_, &count, images.data()) != VK_SUCCESS ||\n        !count || count > images.size()) {\n        lost_ = true;\n        return false;\n    }\n    images.resize(count);\n    for (VkImage image : images) {"
  ],
  [
    "        vkCreateImageView(device_, &vi, nullptr, &i.attach);\n        swap_images_.push_back(i);\n        VkSemaphore s = VK_NULL_HANDLE;\n        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};\n        vkCreateSemaphore(device_, &si, nullptr, &s);\n        rendered_.push_back(s);",
    "        if (vkCreateImageView(device_, &vi, nullptr, &i.attach) != VK_SUCCESS) {\n            lost_ = true;\n            return false;\n        }\n        swap_images_.push_back(i);\n        VkSemaphore s = VK_NULL_HANDLE;\n        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};\n        if (vkCreateSemaphore(device_, &si, nullptr, &s) != VK_SUCCESS) {\n            lost_ = true;\n            return false;\n        }\n        rendered_.push_back(s);"
  ],
  [
    "    vkDeviceWaitIdle(device_);\n    return CreateSwapChain() && swapchain_;",
    "    if (vkDeviceWaitIdle(device_) != VK_SUCCESS) {\n        lost_ = true;\n        return false;\n    }\n    return CreateSwapChain() && !lost_ && swapchain_ && !swap_images_.empty() &&\n        swap_images_.size() == rendered_.size();"
  ],
  [
    "bool VulkanBackend::Acquire(uint32_t& index) {\n    VkResult r = vkAcquireNextImageKHR(device_, swapchain_, UINT64_MAX, CurrentFrame().acquired, VK_NULL_HANDLE,\n                                       &index);\n    if (r == VK_ERROR_OUT_OF_DATE_KHR) {\n        swap_stale_ = true;\n        return false;\n    }\n    if (r == VK_SUBOPTIMAL_KHR) swap_stale_ = true;\n    if (r == VK_ERROR_DEVICE_LOST && !lost_.exchange(true)) LOGE(\"Vulkan: the GPU is lost\");\n    return r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR;\n}",
    "bool VulkanBackend::Acquire(uint32_t& index) {\n    if (lost_) return false;\n    if (!swapchain_ || swap_images_.empty() || swap_images_.size() != rendered_.size()) {\n        lost_ = true;\n        return false;\n    }\n    // Finite wait: minimized/occluded windows need not guarantee progress.\n    VkResult r = vkAcquireNextImageKHR(device_, swapchain_, 100000000ull, CurrentFrame().acquired, VK_NULL_HANDLE,\n                                       &index);\n    if (r == VK_ERROR_OUT_OF_DATE_KHR) {\n        swap_stale_ = true;\n        return false;\n    }\n    if (r == VK_TIMEOUT || r == VK_NOT_READY) return false;\n    if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {\n        lost_ = true;\n        LOGE(\"Vulkan: acquire failed (%d)\", int(r));\n        return false;\n    }\n    if (index >= swap_images_.size() || !swap_images_[index].attach || !rendered_[index]) {\n        lost_ = true;\n        return false;\n    }\n    if (r == VK_SUBOPTIMAL_KHR) swap_stale_ = true;\n    return true;\n}"
  ],
  [
    "    bool shown = ResizeSwap() && Acquire(index);\n    if (!shown) {",
    "    bool shown = ResizeSwap() && Acquire(index);\n    if (lost_) return;\n    if (!shown) {"
  ],
  [
    "    if (failed && !std::exchange(present_failed_, true)) LOGE(\"Vulkan: present failed (%d)\", int(r));",
    "    if (failed) {\n        // A failed present need not have consumed the render semaphore.\n        // Never reuse it in this backend generation without proof.\n        lost_ = true;\n        if (!std::exchange(present_failed_, true)) LOGE(\"Vulkan: present failed (%d)\", int(r));\n    }"
  ],
  [
    "struct CpuRead {\n    uint32_t fetch[6] = {};  // from its lock, host order\n    Buffer staging[kReadSlots];\n    uint64_t value[kReadSlots] = {};  // the submit that copies it, 0 for none\n    float scale[kReadSlots] = {};     // host texels per title texel in the copy\n    uint32_t row[kReadSlots] = {};    // bytes per row\n    uint32_t next = 0;\n};",
    "struct CpuRead {\n    uint32_t fetch[6] = {};  // from its lock, host order\n    Buffer staging[kReadSlots];\n    uint64_t value[kReadSlots] = {};  // the submit that copies it, 0 for none\n    float scale[kReadSlots] = {};     // host texels per title texel in the copy\n    uint32_t row[kReadSlots] = {};    // bytes per row\n    uint32_t next = 0;\n    uint64_t generation = 0, slot_generation[kReadSlots] = {};\n    bool active = false;\n};"
  ],
  [
    "    void LandCpuReads();",
    "    void LandCpuReads(uint64_t done);"
  ],
  [
    "void VulkanBackend::LatchCpuRead(const uint32_t fetch[6]) {\n    xenos::TextureFetch t = xenos::DecodeTextureFetch(fetch);\n    const xenos::FormatInfo& fi = xenos::Info(t.format);\n    bool same_bytes = fi.block == 1 && fi.convert == xenos::Convert::None && fi.host_bytes == fi.bytes;\n    if (!t.base || t.mip_min || t.dimension != xenos::Dimension::D2 || !same_bytes) return;\n    std::memcpy(cpu_reads_[t.base].fetch, fetch, sizeof(CpuRead::fetch));\n}",
    "void VulkanBackend::LatchCpuRead(const uint32_t fetch[6]) {\n    if (lost_) return;\n    xenos::TextureFetch t = xenos::DecodeTextureFetch(fetch);\n    const xenos::FormatInfo& fi = xenos::Info(t.format);\n    bool same_bytes = fi.block == 1 && fi.convert == xenos::Convert::None && fi.host_bytes == fi.bytes;\n    if (!t.base) return;\n    const bool active = !t.mip_min && t.dimension == xenos::Dimension::D2 && same_bytes;\n    auto it = cpu_reads_.find(t.base);\n    if (it == cpu_reads_.end()) {\n        if (!active) return;\n        it = cpu_reads_.try_emplace(t.base).first;\n    }\n    auto& read = it->second;\n    if (read.active == active && !std::memcmp(read.fetch, fetch, sizeof(read.fetch))) return;\n    if (read.generation == UINT64_MAX) { lost_ = true; return; }\n    ++read.generation;\n    read.active = active;\n    std::memcpy(read.fetch, fetch, sizeof(read.fetch));\n}"
  ],
  [
    "void VulkanBackend::ReadBackResolve(CpuRead& read, Resolved& from) {\n    uint32_t slot = read.next;\n    xenos::TextureFetch t = xenos::DecodeTextureFetch(read.fetch);\n    // another texture took the address\n    if (read.value[slot] || !from.img.image || from.faces != 1 || xenos::Info(t.format).host != from.format) return;\n    uint32_t texel = TexelBytes(from.img.format);\n    VkDeviceSize bytes = VkDeviceSize(from.img.w) * from.img.h * texel;\n    Buffer& staging = read.staging[slot];\n    if (staging.size < bytes) {\n        Retire(staging);\n        if (!CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHostRead, staging)) return;\n    }\n    Transition(from.img, kCopySource);\n    VkBufferImageCopy c{};\n    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};\n    c.imageExtent = {from.img.w, from.img.h, 1};\n    vkCmdCopyImageToBuffer(Cmd(), from.img.image, kCopySource, staging.buffer, 1, &c);\n    HostBarrier();\n    // the copy goes in the submit at the present\n    read.value[slot] = value_ + 1;\n    read.scale[slot] = from.scale;\n    read.row[slot] = from.img.w * texel;\n    read.next = (slot + 1) % kReadSlots;\n}",
    "void VulkanBackend::ReadBackResolve(CpuRead& read, Resolved& from) {\n    uint32_t slot = read.next;\n    if (lost_ || !read.active || !read.generation || read.value[slot]) return;\n    xenos::TextureFetch t = xenos::DecodeTextureFetch(read.fetch);\n    // A different surface may reuse the same address. The staging extent\n    // must cover every texel WriteTexels will sample at the captured scale.\n    if (!from.img.image || from.faces != 1 || xenos::Info(t.format).host != from.format ||\n        !t.width || !t.height || !std::isfinite(from.scale) || from.scale <= 0) return;\n    uint32_t texel = TexelBytes(from.img.format);\n    const uint64_t row = uint64_t(from.img.w) * texel;\n    if (!texel || texel != xenos::Info(t.format).bytes || row > UINT32_MAX ||\n        double((float(t.width - 1u) + 0.5f) * from.scale) >= from.img.w ||\n        double((float(t.height - 1u) + 0.5f) * from.scale) >= from.img.h) return;\n    if (value_ == UINT64_MAX) { lost_ = true; return; }\n    VkDeviceSize bytes = row * from.img.h;\n    Buffer& staging = read.staging[slot];\n    if (staging.size < bytes) {\n        Retire(staging);\n        if (!CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHostRead, staging)) return;\n    }\n    if (!staging.buffer || !staging.mem.map) return;\n    Transition(from.img, kCopySource);\n    VkBufferImageCopy c{};\n    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};\n    c.imageExtent = {from.img.w, from.img.h, 1};\n    vkCmdCopyImageToBuffer(Cmd(), from.img.image, kCopySource, staging.buffer, 1, &c);\n    HostBarrier();\n    // The next native submission owns this copy, even before Present.\n    read.slot_generation[slot] = read.generation;\n    read.value[slot] = value_ + 1;\n    read.scale[slot] = from.scale;\n    read.row[slot] = uint32_t(row);\n    read.next = (slot + 1) % kReadSlots;\n}"
  ],
  [
    "void VulkanBackend::LandCpuReads() {\n    uint64_t done = Completed();\n    if (lost_) return;\n    for (auto& [base, read] : cpu_reads_) {\n        xenos::TextureFetch t = xenos::DecodeTextureFetch(read.fetch);\n        for (uint32_t i = 0; i < kReadSlots; i++) {\n            uint32_t slot = (read.next + i) % kReadSlots;\n            if (!read.value[slot]) continue;\n            if (read.value[slot] > done) break;\n            read.value[slot] = 0;\n            const uint8_t* p = read.staging[slot].mem.map;\n            if (p) WriteTexels(p, read.row[slot], read.scale[slot], t);\n        }\n    }\n}",
    "void VulkanBackend::LandCpuReads(uint64_t done) {\n    if (lost_) return;\n    if (done > value_) { lost_ = true; return; }\n    for (auto& [base, read] : cpu_reads_) {\n        xenos::TextureFetch t = xenos::DecodeTextureFetch(read.fetch);\n        for (uint32_t i = 0; i < kReadSlots; i++) {\n            uint32_t slot = (read.next + i) % kReadSlots;\n            if (!read.value[slot]) continue;\n            if (read.value[slot] > done) break;\n            // A stale copy remains owned until GPU completion, but cannot\n            // write through a newer texture's layout, even after A/B/A reuse.\n            if (read.active && read.slot_generation[slot] == read.generation) {\n                const uint8_t* p = read.staging[slot].mem.map;\n                if (!p) { lost_ = true; return; }\n                WriteTexels(p, read.row[slot], read.scale[slot], t);\n            }\n            read.value[slot] = 0;\n        }\n    }\n}"
  ],
  [
    "bool VulkanBackend::WaitForEventQuery() {\n    if (lost_) return false;\n    // Existing Submit records both uploads and draws before signaling\n    // the timeline. Start a fresh recording, retaining all resources.\n    const uint64_t previous = value_;\n    Submit(false);\n    if (lost_) return false;\n    const uint64_t value = value_;\n    if (value <= previous) { lost_ = true; return false; }\n    if (!Begin()) return false;\n    return WaitValue(value);\n}",
    "bool VulkanBackend::WaitForEventQuery() {\n    if (lost_) return false;\n    // Existing Submit records both uploads and draws before signaling\n    // the timeline. Start a fresh recording, retaining all resources.\n    const uint64_t previous = value_;\n    Submit(false);\n    if (lost_) return false;\n    const uint64_t value = value_;\n    if (value <= previous) { lost_ = true; return false; }\n    if (!Begin()) return false;\n    if (!WaitValue(value)) return false;\n    // The guest may read resolved texture data as soon as its fence passes.\n    // Publish completed staging copies before the event/writeback is visible.\n    LandCpuReads(value);\n    return !lost_;\n}"
  ],
  [
    "    LandCpuReads();\n    if (texturedumper::Update())",
    "    LandCpuReads(Completed());\n    if (lost_) return;\n    if (texturedumper::Update())"
  ],
  [
    "void VulkanBackend::ReadBackResolve(CpuRead& read, Resolved& from) {\n    uint32_t slot = read.next;\n    if (lost_ || !read.active || !read.generation || read.value[slot]) return;\n    xenos::TextureFetch t = xenos::DecodeTextureFetch(read.fetch);\n    // A different surface may reuse the same address. The staging extent\n    // must cover every texel WriteTexels will sample at the captured scale.\n    if (!from.img.image || from.faces != 1 || xenos::Info(t.format).host != from.format ||\n        !t.width || !t.height || !std::isfinite(from.scale) || from.scale <= 0) return;\n    uint32_t texel = TexelBytes(from.img.format);\n    const uint64_t row = uint64_t(from.img.w) * texel;\n    if (!texel || texel != xenos::Info(t.format).bytes || row > UINT32_MAX ||\n        double((float(t.width - 1u) + 0.5f) * from.scale) >= from.img.w ||\n        double((float(t.height - 1u) + 0.5f) * from.scale) >= from.img.h) return;\n    if (value_ == UINT64_MAX) { lost_ = true; return; }\n    VkDeviceSize bytes = row * from.img.h;\n    Buffer& staging = read.staging[slot];\n    if (staging.size < bytes) {\n        Retire(staging);\n        if (!CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHostRead, staging)) return;\n    }\n    if (!staging.buffer || !staging.mem.map) return;\n    Transition(from.img, kCopySource);\n    VkBufferImageCopy c{};\n    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};\n    c.imageExtent = {from.img.w, from.img.h, 1};\n    vkCmdCopyImageToBuffer(Cmd(), from.img.image, kCopySource, staging.buffer, 1, &c);\n    HostBarrier();\n    // The next native submission owns this copy, even before Present.\n    read.slot_generation[slot] = read.generation;\n    read.value[slot] = value_ + 1;\n    read.scale[slot] = from.scale;\n    read.row[slot] = uint32_t(row);\n    read.next = (slot + 1) % kReadSlots;\n}",
    "void VulkanBackend::ReadBackResolve(CpuRead& read, Resolved& from) {\n    uint32_t slot = read.next;\n    if (lost_ || !read.active || !read.generation) return;\n    xenos::TextureFetch t = xenos::DecodeTextureFetch(read.fetch);\n    // A different surface may reuse the same address. The staging extent\n    // must cover every texel WriteTexels will sample at the captured scale.\n    if (!from.img.image || from.faces != 1 || xenos::Info(t.format).host != from.format ||\n        !t.width || !t.height || !std::isfinite(from.scale) || from.scale <= 0) return;\n    uint32_t texel = TexelBytes(from.img.format);\n    const uint64_t row = uint64_t(from.img.w) * texel;\n    if (!texel || texel != xenos::Info(t.format).bytes || row > UINT32_MAX ||\n        double((float(t.width - 1u) + 0.5f) * from.scale) >= from.img.w ||\n        double((float(t.height - 1u) + 0.5f) * from.scale) >= from.img.h) return;\n    if (value_ == UINT64_MAX) { lost_ = true; return; }\n    // This is the Resolve boundary, after CopyResolve and before the\n    // optional ClearTarget. Never drop an authenticated CPU-visible copy\n    // just because its fixed staging ring is full.\n    if (read.value[slot]) {\n        LandCpuReads(Completed());\n        if (lost_) return;\n        if (read.value[slot]) {\n            const uint64_t pending = read.value[slot];\n            if (pending > value_) {\n                // Only the currently recording submission can own it.\n                if (pending != value_ + 1) { lost_ = true; return; }\n                if (!WaitForEventQuery()) return;\n            } else {\n                // The copy was already submitted. No new submission is needed.\n                if (!WaitValue(pending)) return;\n                LandCpuReads(pending);\n            }\n            if (lost_ || read.value[slot]) { lost_ = true; return; }\n        }\n    }\n    if (value_ == UINT64_MAX) { lost_ = true; return; }\n    VkDeviceSize bytes = row * from.img.h;\n    Buffer& staging = read.staging[slot];\n    if (staging.size < bytes) {\n        Retire(staging);\n        if (!CreateBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, kHostRead, staging)) { lost_ = true; return; }\n    }\n    if (!staging.buffer || !staging.mem.map) { lost_ = true; return; }\n    Transition(from.img, kCopySource);\n    VkBufferImageCopy c{};\n    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};\n    c.imageExtent = {from.img.w, from.img.h, 1};\n    vkCmdCopyImageToBuffer(Cmd(), from.img.image, kCopySource, staging.buffer, 1, &c);\n    HostBarrier();\n    // The next native submission owns this copy, even before Present.\n    read.slot_generation[slot] = read.generation;\n    read.value[slot] = value_ + 1;\n    read.scale[slot] = from.scale;\n    read.row[slot] = uint32_t(row);\n    read.next = (slot + 1) % kReadSlots;\n}"
  ],
  [
    "        if (read != cpu_reads_.end()) ReadBackResolve(read->second, dst);\n    } else if (src) {",
    "        if (read != cpu_reads_.end()) ReadBackResolve(read->second, dst);\n        if (lost_) return;\n    } else if (src) {"
  ]
]

def apply(source, expected, pairs):
    original = source
    if expected == "2a14ec1933a6f6da7121ba59eb5edd13e1feda52":
        for before, after in reversed(VULKAN_WSI_PAIRS):
            if original.count(after) == 1:
                original = original.replace(after, before)
        for before, after in reversed(VULKAN_RECORDING_PAIRS):
            if original.count(after) == 1:
                original = original.replace(after, before)
    # Normalize the older vertex-stream method on a cached SDK configure.
    if expected == "2a14ec1933a6f6da7121ba59eb5edd13e1feda52" and original.count(VULKAN_STREAM_PREVIOUS) == 1:
        original = original.replace(VULKAN_STREAM_PREVIOUS, VULKAN_STREAM_PAIRS[3][0])
    # Normalize previous Vulkan completion anchors before checking the pin.
    if expected == "2a14ec1933a6f6da7121ba59eb5edd13e1feda52":
        for previous, before in [["uint32_t VulkanBackend::BeginCountedDraw() {\n    if (open_queries_.empty()) return UINT32_MAX;\n    const auto unavailable = [&]() -> uint32_t {\n        // Do not fabricate a visibility count. Pool exhaustion needs\n        // separate recovery; keep any affected result uncertified.\n        for (uint32_t open : open_queries_) {\n            if (title_queries_[open].complete)\n                LOGE(\"Vulkan: incomplete title occlusion measurement\");\n            title_queries_[open].complete = false;\n        }\n        return UINT32_MAX;\n    };\n    if (!query_pool_) return unavailable();\n    const uint32_t q = query_next_;\n    const uint64_t completed = Completed();\n    auto read = [&](uint32_t slot) -> std::optional<uint64_t> {\n        uint64_t samples = 0;\n        if (vkGetQueryPoolResults(device_, query_pool_, slot, 1, sizeof(samples), &samples,\n                                  sizeof(samples), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return {};\n        return samples;\n    };\n    // This executes inside rendering: never submit/rewind its command\n    // buffer here. A title's retained generation owns the old sample.\n    if (!::hulk::xex6534::Reusable(query_samples_[q], completed, read)) return unavailable();\n    query_next_ = (query_next_ + 1) % kQueries;\n    auto sample = std::make_shared<::hulk::xex6534::QuerySample>(\n        ::hulk::xex6534::QuerySample{q, value_ + 1, {}});\n    query_samples_[q] = sample;\n    vkCmdResetQueryPool(UploadCmd(), query_pool_, q, 1);\n    vkCmdBeginQuery(Cmd(), query_pool_, q, precise_ ? VK_QUERY_CONTROL_PRECISE_BIT : 0);\n    for (uint32_t open : open_queries_) {\n        title_queries_[open].draws.push_back(sample);\n        title_queries_[open].value = value_ + 1;\n    }\n    return q;\n}","uint32_t VulkanBackend::BeginCountedDraw() {\n    if (open_queries_.empty() || !query_pool_) return UINT32_MAX;\n    uint32_t q = query_next_;\n    if (query_value_[q] > Completed()) return UINT32_MAX;\n    query_next_ = (query_next_ + 1) % kQueries;\n    vkCmdResetQueryPool(UploadCmd(), query_pool_, q, 1);\n    query_value_[q] = value_ + 1;\n    vkCmdBeginQuery(Cmd(), query_pool_, q, precise_ ? VK_QUERY_CONTROL_PRECISE_BIT : 0);\n    for (uint32_t open : open_queries_) {\n        title_queries_[open].draws.push_back(q);\n        title_queries_[open].value = value_ + 1;\n    }\n    return q;\n}"],["    if (lost_ || t.open || !t.complete) return false;\n    // A GetData poll can be the last command before the title waits.\n    // Submit outstanding draws now, not only when Present arrives.\n    if (t.value > value_) {\n        Submit(false);\n        if (lost_) return false;\n        Begin();\n    }\n    const uint64_t completed = Completed();\n    if (t.value > completed) return false;\n    auto read = [&](uint32_t slot) -> std::optional<uint64_t> {\n        uint64_t n = 0;\n        if (vkGetQueryPoolResults(device_, query_pool_, slot, 1, sizeof(n), &n, sizeof(n),\n                                  VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return {};\n        return n;\n    };\n    const auto sum = ::hulk::xex6534::Sum(t.draws, completed, read);\n    if (!sum) return false;\n    samples = *sum;\n    return true;","    if (t.open || t.value > Completed()) return false;\n    uint64_t sum = 0;\n    for (uint32_t d : t.draws) {\n        uint64_t n = 0;\n        VkQueryResultFlags flags = VK_QUERY_RESULT_64_BIT;\n        if (vkGetQueryPoolResults(device_, query_pool_, d, 1, sizeof(n), &n, sizeof(n), flags) == VK_SUCCESS) sum += n;\n    }\n    samples = uint32_t(std::min<uint64_t>(sum, UINT32_MAX));\n    return true;"],["void VulkanBackend::Draw(const State& s, const DrawArgs& a) {\n    if (!s.vs || !s.consts || !s.fetch || !a.count) return;\n    // a cull of both faces draws nothing\n    if (Bits(s.Reg(kPaSuScModeCntl), 0, 2) == 3) return;\n    // The oldest physical query slot must finish before it can be\n    // reset. Do this before preparing any resources for this draw:\n    // Submit closes an earlier rendering scope, never a live draw.\n    if (!open_queries_.empty() && query_pool_) {\n        const auto& prior = query_samples_[query_next_];\n        if (prior && prior->submission > Completed()) {\n            const uint64_t value = prior->submission;\n            if (value > value_) {\n                Submit(false);\n                if (lost_) return;\n                Begin();\n            }\n            VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};\n            wi.semaphoreCount = 1;\n            wi.pSemaphores = &timeline_;\n            wi.pValues = &value;\n            const VkResult result = vkWaitSemaphores(device_, &wi, 5000000000ull);\n            if (result == VK_ERROR_DEVICE_LOST) { lost_ = true; return; }\n            // For a timeout or failed read BeginCountedDraw will\n            // explicitly mark the result incomplete, never invent it.\n        }\n    }","void VulkanBackend::Draw(const State& s, const DrawArgs& a) {\n    if (!s.vs || !s.consts || !s.fetch || !a.count) return;\n    // a cull of both faces draws nothing\n    if (Bits(s.Reg(kPaSuScModeCntl), 0, 2) == 3) return;"]]:
            if original.count(previous) == 1:
                original = original.replace(previous, before)
    # Normalize the prior Vulkan query-generation patch on repeated configure.
    if expected == "2a14ec1933a6f6da7121ba59eb5edd13e1feda52":
        previous = "    if (t.open) return;\n    t.open = true;\n    t.complete = true;\n    t.draws.clear();\n    t.value = 0;\n    open_queries_.push_back(q);"
        if original.count(previous) == 1:
            original = original.replace(previous, "    if (t.open) return;\n    t.open = true;\n    t.draws.clear();\n    t.value = 0;\n    open_queries_.push_back(q);")
    if expected == "da4859b44a90e7215f53385295044c5a55d9f33c" and original.count(D3D12_PREVIOUS_EVENT) == 1:
        original = original.replace(D3D12_PREVIOUS_EVENT, D3D12_EVENT_ANCHOR)
    for before, after in pairs:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if blob_hash(original) != expected or any(original.count(before) != 1 for before, _ in pairs):
        raise ValueError("Unexpected renderer source")
    for before, after in pairs:
        original = original.replace(before, after)
    if expected == "2a14ec1933a6f6da7121ba59eb5edd13e1feda52":
        for before, after in VULKAN_RECORDING_PAIRS:
            if original.count(before) != 1:
                raise ValueError("Unexpected Vulkan recording source")
            original = original.replace(before, after)
        for before, after in VULKAN_WSI_PAIRS:
            if original.count(before) != 1:
                raise ValueError("Unexpected Vulkan WSI source")
            original = original.replace(before, after)
    return original

def main():
    sdk = Path(sys.argv[1])
    # Validate every file before writing any of them.
    changes = []
    for path, expected, pairs in PATCHES:
        p = sdk / path
        src = p.read_text(encoding="utf-8")
        result = apply(src, expected, pairs)
        if result != src:
            changes.append((p, result))
    for p, result in changes:
        p.write_text(result, encoding="utf-8", newline="\n")
    print("Pinned DX11/DX12/Vulkan event completion patches verified")

if __name__ == "__main__":
    main()
