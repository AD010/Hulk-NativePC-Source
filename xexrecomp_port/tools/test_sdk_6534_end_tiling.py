#!/usr/bin/env python3
"""Verify the patched USA EndTiling wrapper preserves the original PPC body."""
import argparse
from pathlib import Path
import tomllib


def extract_body(source: str, marker: str) -> str:
    if source.count(marker) != 1:
        raise SystemExit(f"expected exactly one {marker!r}")
    start = source.index(marker)
    brace = source.index("{", start)
    depth = 0
    for index in range(brace, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[brace + 1:index]
    raise SystemExit("unterminated EndTiling wrapper")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--layout", type=Path, required=True)
    args = parser.parse_args()
    with args.layout.open("rb") as stream:
        layout = tomllib.load(stream)["layout"]
    expected_layout = {
        "Device_TilingFlags": 0x2ABC,
        "Device_GpuFlags": 0x2ABD,
        "Device_GpuFlagCpuFences": 0x02,
        "Device_Writeback": 0x2A90,
        "Device_Fence": 0x2A9C,
    }
    for key, expected in expected_layout.items():
        if layout.get(key) != expected:
            raise SystemExit(f"USA 6534 CPU-fence/tiling layout mismatch: {key}")

    source_path = args.sdk / "runtime" / "xdk" / "d3d9.cpp"
    source = source_path.read_text(encoding="utf-8")
    backend_header = (args.sdk / "runtime" / "gpu" / "backend.h").read_text(encoding="utf-8")
    d3d11 = (args.sdk / "runtime" / "gpu" / "d3d11.cpp").read_text(encoding="utf-8")
    d3d12 = (args.sdk / "runtime" / "gpu" / "d3d12.cpp").read_text(encoding="utf-8")
    vulkan = (args.sdk / "runtime" / "gpu" / "vulkan.cpp").read_text(encoding="utf-8")
    threaded = (args.sdk / "runtime" / "gpu" / "threaded.cpp").read_text(encoding="utf-8")

    fence_body = extract_body(source, "void PassFence(uint32_t writeback, uint32_t fence)")
    fence_required = (
        "Backend()->Run([writeback, guest_value](gpu::Backend& renderer, uint64_t)",
        "renderer.WaitForEventQuery()",
        "g_hulk_gpu_fence_failed.store(true, std::memory_order_release);",
        "std::atomic_ref<uint32_t> at(*where);",
        "if (!where || (reinterpret_cast<uintptr_t>(where) & 3u))",
        "at.compare_exchange_weak(",
        "uint32_t g_hulk_gpu_fence_barrier = 0;",
        "std::atomic<uint32_t> g_hulk_gpu_fence_barrier_value{0};",
        "Backend()->Signal(&g_hulk_gpu_fence_barrier, __builtin_bswap32(marker));",
    )
    if any(token not in fence_body and token not in source for token in fence_required):
        raise SystemExit("Hulk guest fence is not gated by native GPU completion")
    if fence_body.find("Backend()->Run(") > fence_body.find("Backend()->Signal(&g_hulk_gpu_fence_barrier"):
        raise SystemExit("private queue marker must be enqueued after the physical-wait job")

    wait_body = extract_body(source, "PPC_FUNC(GUEST(D3D_WaitForGpu))")
    if wait_body.find("g_backend->PassSignals();") < 0:
        raise SystemExit("D3D_WaitForGpu must drain the ordered render-owner job")
    if wait_body.find("g_backend->PassSignals();") > wait_body.find("g_hulk_gpu_fence_failed.load(std::memory_order_acquire)"):
        raise SystemExit("D3D_WaitForGpu checks native completion failure before the queue wait")
    if "!g_hulk_gpu_fence_failed.load(std::memory_order_acquire)" not in wait_body:
        raise SystemExit("D3D_WaitForGpu must fail closed after a native wait failure")

    if "gpu::Threaded(app::Get().renderer)" not in source:
        raise SystemExit("Hulk native backend must be the ordered ThreadedBackend")
    if "virtual bool WaitForEventQuery() { return false; }" not in backend_header:
        raise SystemExit("unsupported renderer must fail closed by default")

    d3d11_wait = extract_body(d3d11, "bool D3D11Backend::WaitForEventQuery()")
    for token in ("D3D11_QUERY_EVENT", "ctx_->End(event.Get())", "ctx_->Flush()",
                  "ctx_->GetData(event.Get()", "GetDeviceRemovedReason()"):
        if token not in d3d11_wait:
            raise SystemExit("D3D11 event-query wait is not a physical completion wait")

    d3d12_wait = extract_body(d3d12, "bool D3D12Backend::WaitForEventQuery()")
    d3d12_kick = extract_body(d3d12, "bool D3D12Backend::KickNative(bool wait)")
    d3d12_collect = extract_body(d3d12, "bool D3D12Backend::CollectOpenQuerySegments(uint64_t value)")
    d3d12_native = extract_body(d3d12, "bool D3D12Backend::WaitNativeFence(uint64_t value)")
    if "KickNative(true)" not in d3d12_wait:
        raise SystemExit("D3D12 event wait does not submit and wait")
    for token in ("CollectOpenQuerySegments(value)", "WaitNativeFence(value)"):
        if token not in d3d12_kick:
            raise SystemExit("D3D12 kick lost its physical fence wait path")
    if "WaitNativeFence(value)" not in d3d12_collect or "GetCompletedValue()" not in d3d12_native:
        raise SystemExit("D3D12 open-query path does not wait for native fence completion")

    vulkan_wait = extract_body(vulkan, "bool VulkanBackend::WaitForEventQuery()")
    for token in ("Submit(false)", "VkSemaphoreWaitInfo", "vkWaitSemaphores(device_, &wi, 5000000000ull)"):
        if token not in vulkan_wait:
            raise SystemExit("Vulkan event wait does not wait on the submitted timeline value")

    threaded_execute = extract_body(threaded, "void Execute(Command& c)")
    threaded_pass = extract_body(threaded, "void PassSignals() override")
    if "if (!signal_where_) return;" not in threaded_pass:
        raise SystemExit("ThreadedBackend::PassSignals no longer requires a marker signal")
    if threaded_pass.find("Flush()") > threaded_pass.find("if (!signal_where_) return;"):
        raise SystemExit("ThreadedBackend must flush before checking the marker")
    threaded_run = extract_body(threaded, "void Run(std::function<void(Backend&, uint64_t)> job) override")
    threaded_take = extract_body(threaded, "void Take(std::vector<std::unique_ptr<Command>>& batch, bool gather)")
    if "c->op == Op::Job) reading_ = c->seq" not in threaded_take:
        raise SystemExit("ThreadedBackend::Take no longer marks the job sequence as a read barrier")
    if "if (c->op == Op::Job) job = c->seq;" not in threaded_pass:
        raise SystemExit("PassSignals no longer selects the queued job sequence")
    if "reading = std::max(reading_, job);" not in threaded_pass:
        raise SystemExit("PassSignals no longer joins the queued job sequence")
    if "c.job(*inner_, fences_.load(std::memory_order_acquire))" not in threaded_execute:
        raise SystemExit("ThreadedBackend no longer runs the job on the selected native renderer")
    if "New(Op::Job)" not in threaded_run or "Push(std::move(c))" not in threaded_run:
        raise SystemExit("ThreadedBackend::Run no longer enqueues the completion job")
    for token in ("Flush()", "ran_.load(std::memory_order_acquire) < reading"):
        if token not in threaded_pass:
            raise SystemExit("ThreadedBackend::PassSignals no longer waits for ordered native job completion")

    marker = "PPC_FUNC(GUEST(D3DDevice_EndTiling))"
    body = extract_body(source, marker)
    make_space = extract_body(source, "PPC_FUNC(GUEST(D3D_MakeSpace))")

    if source.count("PPC_EXTERN_FUNC(GUEST_ORIG(D3DDevice_EndTiling));") != 1:
        raise SystemExit("original EndTiling import missing or duplicated")
    if source.count("PPC_EXTERN_FUNC(GUEST_ORIG(D3D_MakeSpace));") != 1:
        raise SystemExit("original MakeSpace import missing or duplicated")
    required_fence_source = (
        "XDK_VALUE kDevGpuFlags = XDK_Device_GpuFlags;",
        "XDK_VALUE kGpuFlagCpuFences = XDK_Device_GpuFlagCpuFences;",
        "void UseCpuFences(uint32_t dev) { W8(dev + kDevGpuFlags, R8(dev + kDevGpuFlags) | kGpuFlagCpuFences); }",
    )
    if any(token not in source for token in required_fence_source):
        raise SystemExit("pinned SDK CPU-fence field mapping changed")
    if "HLE_FUNC(D3D_MakeSpace)" in source:
        raise SystemExit("generic scratch-ring MakeSpace HLE must not remain active")
    make_space_required = (
        "const uint32_t dev = uint32_t(ctx.r[3]);",
        "UseCpuFences(dev);",
        "std::lock_guard lock(g_lock);",
        "FlushVertices(dev);",
        "GUEST_ORIG(D3D_MakeSpace)(ctx, base);",
        "if (XDK_Device_KickFences == 1)",
        "W32(dev + kDevFence, R32(dev + kDevFence) + 2);",
        "const uint32_t writeback = R32(dev + kDevWriteback);",
        "PassFence(writeback, R32(dev + kDevFence) - 2);",
    )
    make_space_positions = [make_space.find(token) for token in make_space_required]
    if any(position < 0 for position in make_space_positions):
        raise SystemExit("MakeSpace wrapper is missing original allocation or native fence stages")
    if make_space_positions != sorted(make_space_positions):
        raise SystemExit("MakeSpace allocation/fence ordering changed")
    if "ctx.r[3] =" in make_space or "return" in make_space:
        raise SystemExit("MakeSpace wrapper must preserve the guest return register")
    if "HLE_FUNC(D3DDevice_EndTiling)" in source:
        raise SystemExit("generic union-of-tiles HLE must not remain active")
    required = (
        "const uint32_t dev = uint32_t(ctx.r[3]);",
        "FlushVertices(dev);",
        "GUEST_ORIG(D3DDevice_EndTiling)(ctx, base);",
        "g_tiling = {};",
    )
    positions = [body.find(token) for token in required]
    if any(position < 0 for position in positions):
        raise SystemExit("EndTiling wrapper is missing a required stage")
    if positions != sorted(positions):
        raise SystemExit("EndTiling flush/original/cleanup order changed")
    if "Union(" in body or "ResolveTo(" in body:
        raise SystemExit("wrapper must leave per-tile resolve logic in original PPC")
    if "ctx.r[3] =" in body or "return 0" in body:
        raise SystemExit("wrapper must preserve the original PPC return value")
    print("USA EndTiling/MakeSpace wrappers: PPC semantics, physical GPU fence completion and 6534 ABI verified")


if __name__ == "__main__":
    main()
