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
    parser.add_argument("--game-config", type=Path, required=True)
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
    with args.game_config.open("rb") as stream:
        game_config = tomllib.load(stream)
    symbols = game_config["symbols"]
    expected_symbols = {
        "D3DDevice_EndTiling": 0x8288AD98,
        "D3DDevice_Resolve": 0x828897F8,
        "D3DDevice_SetPredication": 0x8288A788,
        "D3DDevice_SetViewport": 0x8287F188,
        "D3D_MakeSpace": 0x82886428,
        "D3D_WaitForGpu": 0x8287B230,
    }
    for name, expected in expected_symbols.items():
        if symbols.get(name) != expected:
            raise SystemExit(f"USA 6534 EndTiling call-target mismatch: {name}")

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
    cpu_fence_guard = wait_body.find("const auto cpu_fence_active = [&]() noexcept")
    watchdog_guard = wait_body.find("if (!cpu_fence_active() && !g_hulk_gpu_fence_failed.load")
    if cpu_fence_guard < 0 or watchdog_guard <= cpu_fence_guard:
        raise SystemExit("CPU-fence mode must fall back to original WaitForGpu before watchdog emulation")
    if "R8(device + 10941u) & 0x02u" not in wait_body:
        raise SystemExit("WaitForGpu CPU-fence bit is not read from the USA 6534 device byte")
    if wait_body.count("if (cpu_fence_active())") != 1:
        raise SystemExit("WaitForGpu must recheck CPU-fence mode before committing watchdog writes")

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

    resolve_body = extract_body(source, "HLE_FUNC(D3DDevice_Resolve)")
    if "ResolveTo(a[0], c);" not in resolve_body:
        raise SystemExit("D3DDevice_Resolve no longer reaches the native ResolveTo path")
    resolve_to = extract_body(source, "void ResolveTo(uint32_t dev, const ResolveCall& c)")
    if "ReadRegisters(dev, s);" not in resolve_to or "Backend()->Resolve(s, r);" not in resolve_to:
        raise SystemExit("ResolveTo no longer imports guest state and submits a native resolve")

    read_registers = extract_body(source, "void ReadRegisters(uint32_t dev, gpu::State& s, uint32_t* raw = nullptr, bool tiling = true)")
    selected_tiles = extract_body(source, "gpu::Rect SelectedTiles()")
    draw_tiles = extract_body(source, "void DrawTiles(gpu::Backend* backend, gpu::State& s, const gpu::DrawArgs& a)")
    if "g_tiling.select >> (2 * i) & 3" not in selected_tiles:
        raise SystemExit("SelectedTiles no longer decodes the original tile-selection bits")
    if "s.predicated = g_tiling.on ? SelectedTiles() : gpu::Rect{};" not in read_registers:
        raise SystemExit("ReadRegisters no longer maps PPC predication into native draw state")
    if "gpu::Rect selected = s.predicated;" not in draw_tiles or "backend->Draw(s, a);" not in draw_tiles:
        raise SystemExit("DrawTiles no longer applies the selected tile rectangle to native draws")

    predication_body = extract_body(source, "PPC_FUNC(GUEST(D3DDevice_SetPredication))")
    predication_guest = predication_body.find("GUEST_ORIG(D3DDevice_SetPredication)(ctx, base);")
    predication_host = predication_body.find("g_tiling.select = select;")
    if predication_guest < 0 or predication_host <= predication_guest:
        raise SystemExit("SetPredication must execute original PPC before updating host tile selection")

    if "HLE_FUNC(D3DDevice_SetViewport)" in source:
        raise SystemExit("SetViewport should remain the original guest PPC function")
    read_device = extract_body(source, "void ReadDevice(uint32_t dev, gpu::State& s, uint32_t* raw, bool tiling)")
    draw_body = extract_body(source, "void Draw(uint32_t dev, gpu::DrawArgs& a, uint32_t up_data = 0, uint32_t up_bytes = 0, uint32_t up_stride = 0)")
    if "ReadRegisters(dev, s, raw, tiling);" not in read_device:
        raise SystemExit("ReadDevice no longer imports the guest register shadow")
    if "ReadDevice(dev, s, raw, true);" not in draw_body:
        raise SystemExit("Draw no longer consumes the guest viewport/register shadow")
    if "s.tiled_width" not in read_registers or "s.tiled_height" not in read_registers:
        raise SystemExit("ReadRegisters lost the tiled dimensions used by native Draw")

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
