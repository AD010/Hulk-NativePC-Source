#!/usr/bin/env python3
"""Install exact pinned host event completion implementations (all three backends)."""
from pathlib import Path
import sys
from patch_sdk_6534 import blob_hash

PATCHES = [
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
        "bool D3D12Backend::WaitForEventQuery() {\n    // An open D3D12 occlusion query cannot span command lists.\n    if (lost_ || open_queries_) return false;\n    if (FAILED(L().cl->Close())) { lost_ = true; return false; }\n    ID3D12CommandList* lists[] = {L().cl.Get()};\n    latency::Executed();\n    queue_->ExecuteCommandLists(1, lists);\n    const uint64_t value = ++fence_value_;\n    if (FAILED(queue_->Signal(fence_.Get(), value))) { lost_ = true; return false; }\n    CurrentFrame().fence = value;\n    // Same allocator/recording lifetime as upstream Kick, without\n    // resetting or recycling the allocator while work is in flight.\n    if (FAILED(L().cl->Reset(CurrentFrame().alloc.Get(), nullptr))) { lost_ = true; return false; }\n    Rebind();\n    const uint64_t until = GetTickCount64() + 5000u;\n    do {\n        const uint64_t done = fence_->GetCompletedValue();\n        if (done == UINT64_MAX || FAILED(dev_->GetDeviceRemovedReason())) { lost_ = true; return false; }\n        if (done >= value) return true;\n        Sleep(1);\n    } while (GetTickCount64() < until);\n    return false;\n}\n\nbool D3D12Backend::QueryResult(uint32_t q, uint32_t& samples) {"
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
      ]
    ]
  ]
]

def apply(source, expected, pairs):
    original = source
    for before, after in pairs:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if blob_hash(original) != expected or any(original.count(before) != 1 for before, _ in pairs):
        raise ValueError("Unexpected renderer source")
    for before, after in pairs:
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
