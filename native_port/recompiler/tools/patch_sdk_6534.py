#!/usr/bin/env python3
"""Apply the USA-specific CPU shadow replacement to a pinned private SDK copy."""
import hashlib
from pathlib import Path
import sys
import tomllib

SDK_REV = "f1893f38e089cff4c3e60e44d6e0c8a8f0a0066e"
BLOB = "bd5c68091c64fcd62b005dacad9e2a2c93b4e137"  # runtime/xdk/d3d9.cpp Git blob at SDK_REV
INCLUDE = "#include \"xdk/layout.h\"\n"
INCLUDE_NEW = INCLUDE + '#include "hulk_6534_predication.h"\n'
INCLUDE_PREV = INCLUDE_NEW
INCLUDE_NEW += '#include "hulk_6534_indexed_up.h"\n'
INCLUDE_INDEXED = INCLUDE_NEW
INCLUDE_NEW += '#include "hulk_6534_event.h"\n'
INCLUDE_EVENT = INCLUDE_NEW
INCLUDE_NEW += '#include "eor_native_gpu_watchdog.h"\n'
INCLUDE_WATCHDOG = INCLUDE_NEW
INCLUDE_NEW += '#include "eor_engine_index_allocation.h"\n'
INCLUDE_EOR_GUEST_PREVIOUS = INCLUDE_NEW
INCLUDE_NEW += '#include "hulk_eor_guest_bridge.h"\n'
OLD = "    uint32_t select = uint32_t(ctx.r[4]);\n    GUEST_ORIG(D3DDevice_SetPredication)(ctx, base);\n    std::lock_guard lock(g_lock);\n    g_tiling.select = select;"
NEW = "    (void)base;\n    uint32_t select = uint32_t(ctx.r[4]);\n    std::lock_guard lock(g_lock);\n    ::hulk::xex6534::SetPredication(uint32_t(ctx.r[3]), select,\n        [](uint32_t a) { return R8(a); },\n        [](uint32_t a) { return R32(a); },\n        [](uint32_t a, uint8_t v) { W8(a, v); },\n        [](uint32_t a, uint32_t v) { W32(a, v); });\n    g_tiling.select = select;"

REGISTER_OLD = "            for (uint32_t k = 0; k < regs; k++) s.regs[at + k] = R32(dev + kDevBanks[b] + (i + k) * 4);"
REGISTER_NEW = "            for (uint32_t k = 0; k < regs; k++) {\n                // 6534 emits zero PA_SC_WINDOW_OFFSET outside tiling\n                // (8287BDA0), or negative tile origin in its EDRAM path\n                // (8287BE74..8287BED0). Native tiling uses full surfaces\n                // and SelectedTiles scissoring instead of local tiles.\n                // Keep the real shadow scissor TL/BR; never read a tile\n                // displacement from an unproved guest device word.\n                s.regs[at + k] = (b == 1 && i + k == 0) ? 0u :\n                    R32(dev + kDevBanks[b] + (i + k) * 4);\n            }"

BOUND_INDEX_OLD = "HLE_FUNC(D3DDevice_DrawIndexedVertices) {\n    uint32_t ib = R32(a[0] + kDevIndices);\n    if (!ib) return 0;\n    uint32_t format = R32(ib + XDK_IndexBuffer_Format);\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.base_vertex = int32_t(a[2]);\n    d.count = a[4];\n    d.index32 = format >> 31 & 1;\n    // the format's endian where the library keeps one, else the index size's\n    if (XDK_IndexBuffer_Endian != xdk::kUnknown) {\n        d.index_endian = format >> XDK_IndexBuffer_Endian & 3;\n    } else {\n        d.index_endian = d.index32 ? 2 : 1;\n    }\n    // the buffer keeps its CPU address, the library converts it for the GPU itself\n    uint32_t first = R32(ib + XDK_IndexBuffer_Address) + a[3] * (d.index32 ? 4 : 2);\n    d.indices = static_cast<const uint8_t*>(HostPtr(first));\n    Draw(a[0], d);\n    return 0;\n}"
BOUND_INDEX_NEW = "HLE_FUNC(D3DDevice_DrawIndexedVertices) {\n    // USA 8288E5CC..8288E654: use the same source allocation\n    // contract as EoR. No unchecked 32-bit pointer arithmetic.\n    using namespace ::hulk::eor::native;\n    const uint64_t field = uint64_t(a[0]) + kDevIndices;\n    if (!a[0] || !HulkShaderRange(field, 4)) return 0;\n    const uint32_t ib = R32(uint32_t(field));\n    if (!HulkShaderRange(ib, 32)) return 0;\n    const auto allocation = DecodeEngineIndexAllocation(ib, R32(ib + XDK_IndexBuffer_Format),\n        R32(ib + XDK_IndexBuffer_Address), R32(ib + 28u));\n    if (!allocation || !EngineIndexRangeFits(*allocation, a[3], a[4])) return 0;\n    const uint64_t first = uint64_t(allocation->address) + uint64_t(a[3]) * allocation->element_bytes;\n    const uint64_t bytes = uint64_t(a[4]) * allocation->element_bytes;\n    const uint32_t last = uint32_t(uint64_t(a[3]) + a[4] - 1u);\n    const uint64_t physical_first = uint64_t(allocation->address) + *EngineIndexElementOffset(*allocation, a[3]);\n    const uint64_t physical_last = uint64_t(allocation->address) + *EngineIndexElementOffset(*allocation, last);\n    const uint64_t begin = std::min(first, std::min(physical_first, physical_last));\n    const uint64_t end = std::max(first + bytes,\n        std::max(physical_first, physical_last) + allocation->element_bytes);\n    if (!HulkShaderRange(begin, end - begin)) return 0;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.base_vertex = int32_t(a[2]);\n    d.count = a[4];\n    d.index32 = allocation->element_bytes == 4u;\n    d.index_endian = allocation->endian;\n    // The backend still owns byte-order conversion and fenced memory\n    // lifetime. Preserve its existing representation, including the\n    // independently unresolved 16-bit lane-exchange modes.\n    d.indices = static_cast<const uint8_t*>(HostPtr(uint32_t(first)));\n    Draw(a[0], d);\n    return 0;\n}"

DRAW_UP_OLD = "HLE_FUNC(D3DDevice_DrawIndexedVerticesUP) {\n    constexpr uint32_t kIndex32 = 4;  // the format's bit for D3DFMT_INDEX32\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    if (!a[5]) return 0;\n    d.indices = static_cast<const uint8_t*>(HostPtr(a[5]));\n    d.index32 = a[6] & kIndex32;\n    // the title's own big endian indices\n    d.index_endian = d.index32 ? 2 : 1;\n    uint32_t stride = a[8];\n    Draw(a[0], d, a[7], (a[2] + a[3]) * stride, stride);\n    return 0;\n}"
DRAW_UP_PREV = "HLE_FUNC(D3DDevice_DrawIndexedVerticesUP) {\n    // 6534 wrapper 8288DE90 copies min*stride onward, and subtracts min\n    // from the original indices by passing a negative base vertex.\n    const auto p = ::hulk::xex6534::PlanIndexedUp(a[2], a[3], a[8],\n        a[4], a[6], a[7], a[5]);\n    if (!p) return 0;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = p->base_vertex;\n    d.indices = static_cast<const uint8_t*>(HostPtr(a[5]));\n    d.index32 = p->room.index32;\n    d.index_endian = p->room.index_endian;\n    Draw(a[0], d, p->vertex_address, p->room.vertex_bytes, a[8]);\n    return 0;\n}"
DRAW_UP_NEW = "HLE_FUNC(D3DDevice_DrawIndexedVerticesUP) {\n    // 6534 wrapper 8288DE90 copies min*stride onward, and subtracts min\n    // from the original indices by passing a negative base vertex.\n    const auto p = ::hulk::xex6534::PlanIndexedUp(a[2], a[3], a[8],\n        a[4], a[6], a[7], a[5]);\n    // Arithmetic bounds alone do not prove that the title's pages exist.\n    // Check both exact byte spans before obtaining either host pointer.\n    if (!p || !HulkShaderRange(p->vertex_address, p->room.vertex_bytes) ||\n        !HulkShaderRange(a[5], p->room.index_bytes)) return 0;\n    using namespace ::hulk::eor::native;\n    const uint32_t index_flags = (p->room.index32 ? 0x80000000u : 0u) |\n        (p->room.index_endian << 29);\n    const auto allocation = DecodeEngineIndexAllocation(1u, index_flags,\n        a[5], p->room.index_bytes);\n    if (!allocation) return 0;\n    const auto* index_bytes = static_cast<const std::byte*>(HostPtr(a[5]));\n    if (!index_bytes) return 0;\n    const std::span<const std::byte> index_data(index_bytes, p->room.index_bytes);\n    const uint64_t vertex_end = uint64_t(a[2]) + a[3];\n    for (uint32_t i = 0; i < a[4]; ++i) {\n        const auto index = ReadEngineIndex(*allocation, index_data, i);\n        if (!index || *index < a[2] || uint64_t(*index) >= vertex_end) return 0;\n    }\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = p->base_vertex;\n    d.indices = reinterpret_cast<const uint8_t*>(index_bytes);\n    d.index32 = p->room.index32;\n    d.index_endian = p->room.index_endian;\n    Draw(a[0], d, p->vertex_address, p->room.vertex_bytes, a[8]);\n    return 0;\n}"
BEGIN_UP_OLD = "HLE_FUNC(D3DDevice_BeginIndexedVertices) {\n    constexpr uint32_t kIndex32 = 4;  // the format's bit for D3DFMT_INDEX32\n    constexpr uint32_t kIndexAlign = 16;\n    uint32_t dev = a[0];\n    uint32_t stride = a[6];\n    bool index32 = a[5] & kIndex32;\n    uint32_t bytes = (a[2] + a[3]) * stride;\n    uint32_t index_at = (bytes + kIndexAlign - 1) & ~(kIndexAlign - 1);\n    uint32_t index_bytes = a[4] * (index32 ? 4 : 2);\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);\n    uint32_t room = RoomFor(dev, index_at + index_bytes);\n    W32(a[7], room + index_at);\n    W32(a[8], room);\n    uint32_t ring_at = R32(dev + kDevRingWrite);\n    W32(dev + kDevVerticesEnd, ring_at + 4);\n    PendingVertices p;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = int32_t(a[2]);\n    d.index32 = index32;\n    // the title's own big endian indices\n    d.index_endian = index32 ? 2 : 1;\n    if (!Snapshot(dev, d, room, bytes, stride, p.draw)) return 0;\n    p.buffer = RecordingTo(dev);\n    p.ring_at = ring_at;\n    p.data = room;\n    p.bytes = bytes;\n    p.index_data = room + index_at;\n    p.index_bytes = index_bytes;\n    g_pending[dev] = std::move(p);\n    g_pending_count.store(g_pending.size(), std::memory_order_release);\n    return 0;\n}"
BEGIN_UP_PREV = "HLE_FUNC(D3DDevice_BeginIndexedVertices) {\n    // USA 8288D950: allocation length is vertex count * stride, NOT\n    // (signed base vertex + count) * stride; outputs are index, vertex.\n    constexpr uint32_t kOutOfMemory = 0x8007000E;\n    if (!a[7] || !a[8]) return kOutOfMemory;\n    const auto plan = ::hulk::xex6534::PlanIndexedRoom(a[3], a[6], a[4], a[5]);\n    auto fail = [&]() -> uint64_t {\n        W32(a[7], 0);\n        W32(a[8], 0);\n        return kOutOfMemory;\n    };\n    if (!plan) return fail();\n    uint32_t dev = a[0];\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);\n    uint32_t room = RoomFor(dev, plan->total_bytes);\n    if (!room || uint64_t(room) + plan->total_bytes > 0x100000000ull) return fail();\n    W32(a[7], room + plan->index_offset);\n    W32(a[8], room);\n    uint32_t ring_at = R32(dev + kDevRingWrite);\n    W32(dev + kDevVerticesEnd, ring_at + 4);\n    PendingVertices p;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = int32_t(a[2]);\n    d.index32 = plan->index32;\n    d.index_endian = plan->index_endian;\n    if (!Snapshot(dev, d, room, plan->vertex_bytes, a[6], p.draw)) return 0;\n    p.buffer = RecordingTo(dev);\n    p.ring_at = ring_at;\n    p.data = room;\n    p.bytes = plan->vertex_bytes;\n    p.index_data = room + plan->index_offset;\n    p.index_bytes = plan->index_bytes;\n    g_pending[dev] = std::move(p);\n    g_pending_count.store(g_pending.size(), std::memory_order_release);\n    return 0;\n}"
BEGIN_UP_NEW = "HLE_FUNC(D3DDevice_BeginIndexedVertices) {\n    // USA 8288D950: allocation length is vertex count * stride, NOT\n    // (signed base vertex + count) * stride; outputs are index, vertex.\n    constexpr uint32_t kOutOfMemory = 0x8007000E;\n    if (!HulkShaderRange(a[7], 4) || !HulkShaderRange(a[8], 4)) return kOutOfMemory;\n    const auto plan = ::hulk::xex6534::PlanIndexedRoom(a[3], a[6], a[4], a[5]);\n    auto fail = [&]() -> uint64_t {\n        W32(a[7], 0);\n        W32(a[8], 0);\n        return kOutOfMemory;\n    };\n    if (!plan) return fail();\n    uint32_t dev = a[0];\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);\n    uint32_t room = RoomFor(dev, plan->total_bytes);\n    if (!::hulk::xex6534::ValidVertexRange(room, plan->total_bytes) ||\n        !HulkShaderRange(room, plan->total_bytes)) return fail();\n    W32(a[7], room + plan->index_offset);\n    W32(a[8], room);\n    uint32_t ring_at = R32(dev + kDevRingWrite);\n    W32(dev + kDevVerticesEnd, ring_at + 4);\n    PendingVertices p;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = int32_t(a[2]);\n    d.index32 = plan->index32;\n    d.index_endian = plan->index_endian;\n    if (gpu::g_calls) gpu::g_calls.Add(\"begin vertices prim %u count %u, drawn at the next call\", d.prim, d.count);\n    if (!Snapshot(dev, d, room, plan->vertex_bytes, a[6], p.draw)) {\n        NoteLeftOut(dev, d);\n        return 0;\n    }\n    p.buffer = RecordingTo(dev);\n    p.ring_at = ring_at;\n    p.data = room;\n    p.bytes = plan->vertex_bytes;\n    p.index_data = room + plan->index_offset;\n    p.index_bytes = plan->index_bytes;\n    g_pending[dev] = std::move(p);\n    g_pending_count.store(g_pending.size(), std::memory_order_release);\n    return 0;\n}"
ROOM_OLD = "    if (room.bytes < bytes) {\n        if (room.at) mem::FreeSystem(room.at);\n        room.bytes = std::max(bytes, kMinRoom);\n        room.at = mem::AllocSystem(room.bytes);\n    }"
ROOM_NEW = "    if (!room.at || room.bytes < bytes) {\n        const uint32_t size = std::max(bytes, kMinRoom);\n        const uint32_t at = mem::AllocSystem(size);\n        if (!at) return 0;\n        if (room.at) mem::FreeSystem(room.at);\n        room.bytes = size;\n        room.at = at;\n    }"
VERT_OLD = "    uint32_t room = RoomFor(dev, bytes);\n    // the title's own end"
VERT_PREV = "    uint32_t room = RoomFor(dev, bytes);\n    if (!room) return 0;\n    // the title's own end"
VERT_NEW = "    uint32_t room = RoomFor(dev, bytes);\n    if (!::hulk::xex6534::ValidVertexRange(room, bytes) || !HulkShaderRange(room, bytes)) return 0;\n    // the title's own end"
VERT_BYTES_OLD = "    uint32_t bytes = a[2] * a[3];\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);"
VERT_BYTES_NEW = "    const auto planned_bytes = ::hulk::xex6534::PlanVertexBytes(a[2], a[3]);\n    if (!planned_bytes) return 0;\n    const uint32_t bytes = *planned_bytes;\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);"
VERT_DRAW_OLD = "HLE_FUNC(D3DDevice_DrawVerticesUP) {\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[2];\n    Draw(a[0], d, a[3], a[2] * a[4], a[4]);\n    return 0;\n}"
VERT_DRAW_NEW = "HLE_FUNC(D3DDevice_DrawVerticesUP) {\n    const auto bytes = ::hulk::xex6534::PlanVertexBytes(a[2], a[4]);\n    if (!bytes || !::hulk::xex6534::ValidVertexRange(a[3], *bytes) ||\n        !HulkShaderRange(a[3], *bytes)) return 0;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[2];\n    Draw(a[0], d, a[3], *bytes, a[4]);\n    return 0;\n}"

EVENT_PAIRS = [["std::unordered_map<uint32_t, uint32_t> g_queries;  // the library's query to its own host slot, kept for life","std::unordered_map<uint32_t, uint32_t> g_queries;  // the library's query to its own host slot, kept for life\n::hulk::xex6534::EventTable g_events;\n\n// Called under g_lock on the title thread. The queued job is dispatched\n// after all preceding draws/copies/resolves by ThreadedBackend::Run.\n// The job only publishes to its own generation, never to guest RAM.\nauto QueueHulkEvent(uint32_t query, uint32_t dev) {\n    auto ticket = g_events.Issue(query);\n    if (g_pending.find(dev) != g_pending.end()) {\n        if (!VerticesEnded(dev)) {\n            ticket->Finish(false);\n            return ticket;\n        }\n        FlushVertices(dev);\n    }\n    Backend()->Run([ticket](gpu::Backend& renderer, uint64_t) {\n        ticket->Finish(renderer.WaitForEventQuery());\n    });\n    return ticket;\n}"],["    uint32_t flags = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {","    uint32_t flags = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) == 8u) {\n        std::lock_guard lock(g_lock);\n        const uint32_t dev = R32(query);\n        // Original 828823A0..828823E8 gives BEGIN precedence.\n        if (flags & 2u) {\n            W32(query + 0x94u, (R8(dev + 0x2ABCu) & 0x20u) ? R32(dev + 0x31CCu) : 1u);\n        } else if (flags & 1u) {\n            W8(query + 0x10u, 1u);\n            W32(query + 0x18u, R32(dev + kDevFence)); // original ticket metadata only\n            QueueHulkEvent(query, dev);\n        }\n        return; // guest void method; no PM4 or guest fence kick\n    }\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {"],["    uint32_t data = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {","    uint32_t data = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) == 8u) {\n        using namespace ::hulk::xex6534;\n        std::lock_guard lock(g_lock);\n        const uint32_t size = uint32_t(ctx.r[5]);\n        auto result = ReadEvent(EventStatus::Pending, data, size);\n        if (!result.write) { ctx.r[3] = result.result; return; }\n        auto ticket = g_events.Find(query);\n        // Creation initializes state 2 and the current issued fence.\n        // The original first GetData can kick that fence; queue a real\n        // marker now instead of declaring it completed from CPU state.\n        if (!ticket && R8(query + 0x10u) == 2u)\n            ticket = QueueHulkEvent(query, R32(query));\n        result = ReadEvent(ticket ? ticket->Status() : EventStatus::Failed, data, size);\n        if (result.write) W32(data, result.value);\n        ctx.r[3] = result.result;\n        return;\n    }\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {"],["PPC_EXTERN_FUNC(GUEST_ORIG(D3DQuery_GetData));","PPC_EXTERN_FUNC(GUEST_ORIG(D3DQuery_GetData));\n\n#ifdef SUB_D3DQuery_Release\nPPC_EXTERN_FUNC(GUEST_ORIG(D3DQuery_Release));\nPPC_FUNC(GUEST(D3DQuery_Release)) {\n    const uint32_t query = uint32_t(ctx.r[3]);\n    ::hulk::xex6534::EventTable::Ticket ticket;\n    {\n        std::lock_guard lock(g_lock);\n        ticket = g_events.Find(query);\n    }\n    GUEST_ORIG(D3DQuery_Release)(ctx, base);\n    // The original body returns the remaining reference count.\n    // Do not erase a newer generation at a reused guest address.\n    if (!uint32_t(ctx.r[3]) && ticket) {\n        std::lock_guard lock(g_lock);\n        g_events.Release(query, ticket);\n    }\n}\n#endif"]]

WAIT_OLD = "HLE_FUNC(D3D_WaitForGpu) {\n    thread_local uint32_t passed = UINT32_MAX;\n    uint32_t signals = g_signals.load(std::memory_order_acquire);\n    if (signals == passed) return 1;\n    std::lock_guard lock(g_lock);\n    if (g_backend) g_backend->PassSignals();\n    passed = signals;\n    return 1;\n}"
WAIT_PREV = "HLE_FUNC(D3D_WaitForGpu) {\n    // Check sticky completion failure even if no new signal was queued.\n    // This is still the upstream generic watchdog ABI, not the final\n    // USA 6534 watchdog replacement.\n    std::lock_guard lock(g_lock);\n    if (g_backend) g_backend->PassSignals();\n    return 1;\n}"
WAIT_NEW = "PPC_EXTERN_FUNC(GUEST_ORIG(D3D_WaitForGpu));\n\nnamespace {\n// Use the shared, source-matched watchdog from the existing EoR port.\n// Preflight reads and all writes before committing any stack mutation.\nbool HulkWatchdogRange(uint32_t address, uint32_t bytes, bool write) {\n    if (!address || !bytes || uint64_t(address) + bytes > 0x100000000ull) return false;\n    const uintptr_t at = reinterpret_cast<uintptr_t>(HostPtr(address));\n    MEMORY_BASIC_INFORMATION info{};\n    if (VirtualQuery(reinterpret_cast<const void*>(at), &info, sizeof(info)) != sizeof(info) ||\n        info.State != MEM_COMMIT || (info.Protect & PAGE_GUARD)) return false;\n    const DWORD protection = info.Protect & 0xff;\n    const bool writable = protection == PAGE_READWRITE || protection == PAGE_WRITECOPY ||\n                          protection == PAGE_EXECUTE_READWRITE || protection == PAGE_EXECUTE_WRITECOPY;\n    const bool readable = writable || protection == PAGE_READONLY || protection == PAGE_EXECUTE_READ;\n    const uintptr_t begin = reinterpret_cast<uintptr_t>(info.BaseAddress);\n    return (write ? writable : readable) && at >= begin &&\n           at - begin <= info.RegionSize && bytes <= info.RegionSize - (at - begin);\n}\n}\n\nPPC_FUNC(GUEST(D3D_WaitForGpu)) {\n    using namespace ::hulk::eor::xdk;\n    {\n        std::lock_guard lock(g_lock);\n        if (g_backend) g_backend->PassSignals();\n    }\n    const uint32_t watchdog = uint32_t(ctx.r[3]);\n    // The ordinary watchdog shortcut only covers the no-CPU-fence path.\n    // In CPU-fence mode the original PPC must compare this exact requested\n    // ticket with the real writeback and retain its timeout/recovery logic.\n    const auto cpu_fence_active = [&]() noexcept {\n        if (!HulkWatchdogRange(watchdog, 4, false)) return true;\n        const uint32_t device = R32(watchdog);\n        if (!device || (device & 3u) ||\n            uint64_t(device) + 10942u > 0x100000000ull ||\n            !HulkWatchdogRange(device + 10941u, 1, false)) return true;\n        return (R8(device + 10941u) & 0x02u) != 0;\n    };\n    if (!cpu_fence_active() && !g_hulk_gpu_fence_failed.load(std::memory_order_acquire) &&\n        NativeWatchdogCallMatches(ctx.lr, uint32_t(ctx.r[1]), watchdog)) {\n        unsigned local_reads = 0;\n        const auto word = [&](uint32_t address) -> std::optional<uint32_t> {\n            if (address == watchdog + 8u || address == watchdog + 12u) {\n                const unsigned bit = address == watchdog + 8u ? 1u : 2u;\n                if (local_reads & bit) return {};\n                local_reads |= bit;\n            }\n            if ((address & 3u) || !HulkWatchdogRange(address, 4, false)) return {};\n            return R32(address);\n        };\n        const auto byte = [](uint32_t address) -> std::optional<uint8_t> {\n            if (!HulkWatchdogRange(address, 1, false)) return {};\n            return R8(address);\n        };\n        const auto step = PlanNativeWatchdogStep(watchdog, uint32_t(ctx.r[13]), word, byte);\n        if (step) {\n            // Re-read before committing staged stack writes: the device flag\n            // may have switched to CPU-fence mode after the initial preflight.\n            if (cpu_fence_active()) {\n                GUEST_ORIG(D3D_WaitForGpu)(ctx, base);\n                return;\n            }\n            bool valid = true;\n            for (size_t i = 0; i < step->count; ++i)\n                valid &= HulkWatchdogRange(step->writes[i].address, 4, true);\n            if (valid) {\n                for (size_t i = 0; i < step->count; ++i)\n                    W32(step->writes[i].address, step->writes[i].value);\n                ctx.r[3] = step->keep_waiting ? 1u : 0u;\n                return;\n            }\n        }\n    }\n    // Preserve the original recovery on genuine timeout or an unproved\n    // callsite. This remaining fallback is not a native completion proof.\n    GUEST_ORIG(D3D_WaitForGpu)(ctx, base);\n}"
PASS_OLD = "void PassFence(uint32_t writeback, uint32_t fence) {\n    if (!kFencesFollowDraws || !g_backend) {\n        W32(writeback, fence);\n        return;\n    }\n    std::lock_guard lock(g_lock);\n    g_backend->Signal(static_cast<uint32_t*>(HostPtr(writeback)), __builtin_bswap32(fence));\n    g_signals.fetch_add(1, std::memory_order_release);\n}"
PASS_NEW = "std::atomic<bool> g_hulk_gpu_fence_failed{false};\nuint32_t g_hulk_gpu_fence_barrier = 0;\nstd::atomic<uint32_t> g_hulk_gpu_fence_barrier_value{0};\n\n// A guest fence is not published when the render thread merely drains its\n// queue. The queued owner job waits for the selected native backend's\n// D3D11 event / D3D12 fence / Vulkan timeline before publishing it.\nvoid PassFence(uint32_t writeback, uint32_t fence) {\n    if (!writeback || (writeback & 3u)) {\n        g_hulk_gpu_fence_failed.store(true, std::memory_order_release);\n        return;\n    }\n    const uint32_t guest_value = __builtin_bswap32(fence);\n    std::lock_guard lock(g_lock);\n    Backend()->Run([writeback, guest_value](gpu::Backend& renderer, uint64_t) {\n        if (g_hulk_gpu_fence_failed.load(std::memory_order_acquire)) return;\n        if (!renderer.WaitForEventQuery()) {\n            g_hulk_gpu_fence_failed.store(true, std::memory_order_release);\n            return;\n        }\n        auto* where = static_cast<uint32_t*>(HostPtr(writeback));\n        if (!where || (reinterpret_cast<uintptr_t>(where) & 3u)) {\n            g_hulk_gpu_fence_failed.store(true, std::memory_order_release);\n            return;\n        }\n        std::atomic_ref<uint32_t> at(*where);\n        uint32_t now = at.load(std::memory_order_relaxed);\n        const auto later = [&] {\n            return int32_t(__builtin_bswap32(guest_value) - __builtin_bswap32(now)) > 0;\n        };\n        while (later() && !at.compare_exchange_weak(\n                   now, guest_value, std::memory_order_release, std::memory_order_relaxed)) {\n        }\n    });\n    // PassSignals() only waits when a Signal has registered a barrier pointer.\n    // This marker is private runtime storage; the guest writeback above is\n    // still published solely after native GPU completion.\n    const uint32_t marker = g_hulk_gpu_fence_barrier_value.fetch_add(1, std::memory_order_relaxed) + 1;\n    Backend()->Signal(&g_hulk_gpu_fence_barrier, __builtin_bswap32(marker));\n    g_signals.fetch_add(1, std::memory_order_release);\n}"

# Run 392: missing named constructor imports. The pinned renderer already
# reads shader objects at Draw for the verified USA object layout.
SHADER_HOOKS_OLD = "HLE_AFTER(D3DDevice_CreateVertexShader) { CreateShader(a[0], uint32_t(ctx.r[3]), true); }\nHLE_AFTER(D3DDevice_CreatePixelShader) { CreateShader(a[0], uint32_t(ctx.r[3]), false); }"
SHADER_HOOKS_PREV = "// Some layouts (including Hulk 6534) use lazy ObjectShader at Draw.\n// Only wrap constructors when codegen actually named their original bodies.\n#ifdef SUB_D3DDevice_CreateVertexShader\nHLE_AFTER(D3DDevice_CreateVertexShader) { CreateShader(a[0], uint32_t(ctx.r[3]), true); }\n#endif\n#ifdef SUB_D3DDevice_CreatePixelShader\nHLE_AFTER(D3DDevice_CreatePixelShader) { CreateShader(a[0], uint32_t(ctx.r[3]), false); }\n#endif"
SHADER_HOOKS_NEW = "// Some layouts (including Hulk 6534) use lazy ObjectShader at Draw.\n// Only wrap constructors when codegen confirms their original bodies exist.\n#if defined(HAS_D3DDevice_CreateVertexShader) && HAS_D3DDevice_CreateVertexShader\nHLE_AFTER(D3DDevice_CreateVertexShader) { CreateShader(a[0], uint32_t(ctx.r[3]), true); }\n#endif\n#if defined(HAS_D3DDevice_CreatePixelShader) && HAS_D3DDevice_CreatePixelShader\nHLE_AFTER(D3DDevice_CreatePixelShader) { CreateShader(a[0], uint32_t(ctx.r[3]), false); }\n#endif"
SHADER_HELPER_OLD = "void CreateShader(uint32_t container, uint32_t object, bool vertex) {"
SHADER_HELPER_NEW = "[[maybe_unused]] void CreateShader(uint32_t container, uint32_t object, bool vertex) {"

# Exact profile used by the checked native container reader. Reject layout drift.
SHADER_OBJECT_FIELDS = {
    "PixelShader_Container": 0x28,
    "PixelShader_Code": 0x18,
    "VertexShader_Container": 0x368,
    "VertexShader_Code": 0x20,
    "Shader_Magic": 0x102a11,
    "Shader_Info": 0x18,
    "ShaderInfo_Code": 0x0,
    "ShaderInfo_CodeSize": 0x4,
    "ShaderInfo_ProgramControl": 0x8,
    "ShaderInfo_ContextMisc": 0xc,
    "ShaderInfo_Interpolators": 0x14,
    "PixelInfo_Inputs": 0x20,
    "VertexInfo_Skip": 0x18,
    "VertexInfo_ElementCount": 0x1c,
    "VertexInfo_Elements": 0x24,
}

def validate_shader_object_layout(layout):
    # The bound index draw shares the verified USA allocation reader.
    for field, expected in {"Device_IndexBuffer": 0x3094, "IndexBuffer_Format": 0,
                            "IndexBuffer_Address": 24, "IndexBuffer_Endian": 29}.items():
        if type(layout.get(field)) is not int or layout[field] != expected:
            raise ValueError(f"6534 index allocation layout mismatch: {field}")
    for field, expected in SHADER_OBJECT_FIELDS.items():
        if type(layout.get(field)) is not int or layout[field] != expected:
            raise ValueError(f"6534 shader layout mismatch: {field}")
    if "VertexInfo_OutputCount" in layout:
        raise ValueError("6534 uses the active interpolator word, not auxiliary VS output count")

# Source-anchored shader metadata and draw admission (USA 6534 only).
SHADER_METADATA_OLD = "bool ReadContainer(uint32_t c, uint32_t object_code, bool vertex, ShaderEntry& e) {\n    constexpr uint32_t kMaxBytes = 0x100000;\n    uint32_t virtual_size = R32(c + 4);\n    if (R32(c) >> 8 != XDK_Shader_Magic || virtual_size > kMaxBytes) return false;\n    uint32_t info = c + R32(c + XDK_Shader_Info);\n    uint32_t code_at = object_code ? object_code : c + virtual_size;\n    uint32_t code_bytes = 0;\n    if (XDK_ShaderInfo_Code != xdk::kUnknown) {\n        code_at += R32(info + XDK_ShaderInfo_Code);\n        code_bytes = R32(info + XDK_ShaderInfo_CodeSize);\n    } else {\n        code_bytes = R32(c + XDK_Shader_CodeSize);\n    }\n    if (code_bytes > kMaxBytes) return false;\n    std::vector<uint32_t> code = ReadWords(code_at, code_bytes / 4);\n    if (vertex) {\n        uint32_t elements = info + XDK_VertexInfo_Elements + R32(info + XDK_VertexInfo_Skip) * 4;\n        uint32_t count = std::min<uint32_t>(R32(info + XDK_VertexInfo_ElementCount), 64);\n        // the exports follow the elements, counted in their own field or the interpolator word\n        uint32_t outputs = 0;\n        if (XDK_VertexInfo_OutputCount != xdk::kUnknown) {\n            outputs = R32(info + XDK_VertexInfo_OutputCount);\n        } else {\n            outputs = R32(info + XDK_ShaderInfo_Interpolators) >> 5 & 31;\n        }\n        e.elements = ReadWords(elements, count);\n        e.outputs = ReadWords(elements + count * 4, std::min<uint32_t>(outputs, 16));\n    } else {\n        uint32_t count = R32(info + XDK_ShaderInfo_Interpolators) >> 5 & 31;\n        e.outputs = ReadWords(info + XDK_PixelInfo_Inputs, std::min<uint32_t>(count, 16));\n        // SQ_PROGRAM_CNTL param_gen, the register from SQ_CONTEXT_MISC\n        if (R32(info + XDK_ShaderInfo_ProgramControl) >> 18 & 1) {\n            e.vpos = int8_t(R32(info + XDK_ShaderInfo_ContextMisc) >> 8 & 0xFF);\n        }\n    }\n    e.shader = Backend()->CreateShader(vertex ? gpu::ShaderStage::Vertex : gpu::ShaderStage::Pixel, code.data(),\n                                       code.size());\n    return true;\n}"
SHADER_METADATA_NEW = "// 6534 container format: original USA shader archive audit, not a guessed XDK layout.\n// Use 64-bit intermediates before narrowing any guest address.\nbool HulkShaderRange(uint64_t at, uint64_t size) {\n    if (!at || at >= 0x100000000ull || size > 0x100000000ull - at) return false;\n    if (!size) return true;\n    const uint64_t end = at + size;\n    for (uint64_t page = at & ~0xfffull; page < end; page += 0x1000ull) {\n        if (!mem::IsCommitted(uint32_t(page))) return false;\n    }\n    return true;\n}\n\nbool ReadContainer(uint32_t c, uint32_t object_code, bool vertex, ShaderEntry& e) {\n    constexpr uint32_t kMaxBytes = 0x100000;\n    if (!HulkShaderRange(c, 36)) return false;\n    const uint32_t magic = R32(c);\n    const uint32_t virtual_size = R32(c + 4);\n    const uint32_t physical_size = R32(c + 8);\n    const uint32_t desc = R32(c + 0x18);\n    const uint32_t fixed = vertex ? 36u : 32u;\n    if (magic != (0x102a1100u | uint32_t(vertex)) ||\n        virtual_size < 36 || virtual_size > kMaxBytes || desc < 36 ||\n        uint64_t(desc) + fixed > virtual_size) return false;\n    const uint64_t info = uint64_t(c) + desc;\n    if (!HulkShaderRange(info, fixed)) return false;\n    const auto word = [&](uint32_t offset) { return R32(uint32_t(info + offset)); };\n    const uint32_t code_offset = word(0);\n    const uint32_t code_bytes = word(4);\n    if (!code_bytes || code_bytes > kMaxBytes || code_bytes % 12 ||\n        uint64_t(code_offset) + code_bytes > physical_size) return false;\n    const uint64_t code_at = (object_code ? uint64_t(object_code) : uint64_t(c) + virtual_size) + code_offset;\n    if (!HulkShaderRange(code_at, code_bytes)) return false;\n    const uint32_t outputs = word(0x14) >> 5 & 31u;\n    if (outputs > 16) return false;\n    uint32_t count = 0;\n    uint64_t elements = info + 32u;\n    if (vertex) {\n        count = word(0x1c);\n        if (count > 64) return false;\n        elements = info + 36u + uint64_t(word(0x18)) * 4u;\n    }\n    const uint64_t metadata_bytes = uint64_t(count + outputs) * 4u;\n    if (elements + metadata_bytes > uint64_t(c) + virtual_size ||\n        !HulkShaderRange(elements, metadata_bytes)) return false;\n    if (vertex) e.elements = ReadWords(uint32_t(elements), count);\n    e.outputs = ReadWords(uint32_t(elements + uint64_t(count) * 4u), outputs);\n    if (!vertex && (word(8) >> 18 & 1u)) e.vpos = int8_t(word(0xc) >> 8 & 0xffu);\n    const auto code = ReadWords(uint32_t(code_at), code_bytes / 4);\n    std::string hlsl;\n    e.shader = gpu::NewShader(vertex ? gpu::ShaderStage::Vertex : gpu::ShaderStage::Pixel,\n                              code.data(), code.size(), hlsl);\n    return e.shader != nullptr;\n}"
SHADER_DRAW_OLD = "    const ShaderEntry* ps = FindShader(R32(dev + kDevPixelShader), false);"
SHADER_DRAW_NEW = "    const uint32_t ps_object = R32(dev + kDevPixelShader);\n    const ShaderEntry* ps = FindShader(ps_object, false);\n    // A missing bound shader is not the title's intentional depth-only pass.\n    if (ps_object && !ps) return false;"
SHADER_OBJECT_OLD = "    uint32_t code = R32(object + (vertex ? kVsCode : kPsCode));"
SHADER_OBJECT_NEW = "    const uint64_t code_field = uint64_t(object) + (vertex ? kVsCode : kPsCode);\n    const uint64_t container_field = uint64_t(object) + (vertex ? kVsContainer : kPsContainer);\n    if (!HulkShaderRange(code_field, 4) || !HulkShaderRange(container_field, 36)) return nullptr;\n    const uint32_t code = R32(uint32_t(code_field));\n    if (!code) return nullptr; // object microcode is separate, not inline"
SHADER_KNOWN_OLD = "        return it != g_shaders.end() && it->second.code == R32(object + (vertex ? kVsCode : kPsCode));"
SHADER_KNOWN_PREV = "        const uint64_t field = uint64_t(object) + (vertex ? kVsCode : kPsCode);\n        return it != g_shaders.end() && HulkShaderRange(field, 4) &&\n               it->second.code == R32(uint32_t(field));"
SHADER_KNOWN_NEW = "        const uint64_t field = uint64_t(object) + (vertex ? kVsCode : kPsCode);\n        const uint64_t container_field = uint64_t(object) + (vertex ? kVsContainer : kPsContainer);\n        return it != g_shaders.end() && it->second.shader && it->second.vertex == vertex &&\n               HulkShaderRange(field, 4) && HulkShaderRange(container_field, 36) &&\n               SameObject(it->second, object, vertex);"
SHADER_STAGE_OLD = "    uint32_t code = 0;               // the object's microcode it was read from"
SHADER_STAGE_NEW = "    uint32_t code = 0;               // the object's microcode it was read from\n    bool vertex = false;              // shader stage is part of object identity"
SHADER_CTOR_STAGE_OLD = "    e.serial = ++g_shader_serial;\n    if (!ReadContainer(container, 0, vertex, e)) {"
SHADER_CTOR_STAGE_NEW = "    e.serial = ++g_shader_serial;\n    e.vertex = vertex;\n    if (!ReadContainer(container, 0, vertex, e)) {"
SHADER_CACHE_OLD = "    auto it = g_shaders.find(object);\n    if (it != g_shaders.end() && it->second.code == code) return it->second.shader ? &it->second : nullptr;\n    ShaderEntry e;\n    e.serial = ++g_shader_serial;\n    e.code = code;\n    uint32_t container = object + (vertex ? kVsContainer : kPsContainer);\n    if (!ReadContainer(container, code, vertex, e)) {\n        LOGR(\"d3d: %s shader object %08X not understood\", vertex ? \"vertex\" : \"pixel\", object);\n    }\n    ShaderEntry& kept = g_shaders[object] = std::move(e);\n    return kept.shader ? &kept : nullptr;"
SHADER_CACHE_NEW = "    auto it = g_shaders.find(object);\n    if (it != g_shaders.end() && it->second.shader && it->second.vertex == vertex &&\n        SameObject(it->second, object, vertex)) return &it->second;\n    ShaderEntry e;\n    e.serial = ++g_shader_serial;\n    e.code = code;\n    e.bound = BoundShader(object, vertex);\n    e.vertex = vertex;\n    uint32_t container = object + (vertex ? kVsContainer : kPsContainer);\n    if (!ReadContainer(container, code, vertex, e)) {\n        // Object construction or streaming may not have published all\n        // pages yet. Do not cache failure as a permanent missing shader.\n        if (it != g_shaders.end()) g_shaders.erase(it);\n        static uint64_t rejected = 0; // protected by g_shader_lock\n        if (++rejected <= 8u || (rejected & 1023u) == 0)\n            LOGR(\"d3d: %s shader object %08X not understood (retryable)\", vertex ? \"vertex\" : \"pixel\", object);\n        return nullptr;\n    }\n    ShaderEntry& kept = g_shaders[object] = std::move(e);\n    return &kept;"
SHADER_FIND_STAGE_OLD = "    return it != g_shaders.end() && it->second.shader ? &it->second : nullptr;"
SHADER_FIND_STAGE_NEW = "    return it != g_shaders.end() && it->second.shader && it->second.vertex == vertex ? &it->second : nullptr;"
SNAPSHOT_BACKEND_OLD = """        gpu::Backend* backend = Backend();
        ShaderEntry* vs = nullptr;
        if (!ReadShaders(dev, r.state, vs)) return false;
        const gpu::ShaderInfo& vs_info = backend->Info(r.state.vs);
        read[0] = vs_info.constants[0];
        read[1] = vs_info.constants[1];
        if (r.state.ps) {
            const gpu::ShaderInfo& ps_info = backend->Info(r.state.ps);
            read[2] = ps_info.constants[0];
            read[3] = ps_info.constants[1];
        }"""
SNAPSHOT_BACKEND_NEW = """        ShaderEntry* vs = nullptr;
        if (!ReadShaders(dev, r.state, vs)) return false;
        const gpu::ShaderInfo& vs_info = r.state.vs->info;
        read[0] = vs_info.constants[0];
        read[1] = vs_info.constants[1];
        if (r.state.ps) {
            const gpu::ShaderInfo& ps_info = r.state.ps->info;
            read[2] = ps_info.constants[0];
            read[3] = ps_info.constants[1];
        }"""

BACKEND_OLD = """gpu::Backend* Backend() {
    if (g_backend) return g_backend.get();
    RequireLayout();
    g_backend = gpu::Threaded(app::Get().renderer);
    if (!g_backend->Init(kTitleWidth, kTitleHeight)) gpu::NoRenderer();
    // device creation (3215 825E2370) loads an identity ramp until the title sets its own
    std::array<uint16_t, kRampEntries> identity;
    for (uint32_t i = 0; i < kRampEntries; i++) identity[i] = uint16_t((i % 256 * 0x3FF / 0xFF) << 6);
    SendRamp(g_backend.get(), identity);
    return g_backend.get();
}"""
BACKEND_NEW = """[[noreturn]] void NativeEorCaptureRequired() noexcept {
    // A missing source-call owner is a renderer contract violation. Do not
    // initialize, fall back to, or present through the SDK's threaded GPU.
    ::RaiseFailFastException(nullptr, nullptr, 0);
    ::TerminateProcess(::GetCurrentProcess(), ERROR_UNHANDLED_EXCEPTION);
    for (;;) {}
}

gpu::Backend* Backend() {
    NativeEorCaptureRequired();
}"""

def _eor_dispatch_guard(address):
    return (
        "    const int32_t eor_dispatch = ::hulk::xex6534::DispatchSourceCall(\n"
        f"        {address}, ctx, mem::Base());\n"
        "    if (eor_dispatch == HULK_XEX_BRIDGE_OK) return 0;\n"
        "    NativeEorCaptureRequired();\n"
    )

def _with_eor_source_dispatch_at_entry(body, function, address):
    opening = f"HLE_FUNC({function}) {{\n"
    if body.count(opening) != 1:
        raise ValueError(f"USA 6534 HLE anchor mismatch: {function}")
    return body.replace(opening, opening + _eor_dispatch_guard(address), 1)

def _with_eor_source_dispatch(body, marker, function, address):
    if body.count(marker) != 1:
        raise ValueError(f"USA 6534 HLE operation anchor mismatch: {function}")
    return body.replace(marker, _eor_dispatch_guard(address) + marker, 1)

# Keep normalization for the previous entry-injected form. New routes go
# immediately before the GPU side effect, after the HLE's validation.
DRAW_VERTICES_OLD = "HLE_FUNC(D3DDevice_DrawVertices) {\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.start = a[2];\n    d.count = a[3];\n    Draw(a[0], d);\n    return 0;\n}"
DRAW_VERTICES_NEW = _with_eor_source_dispatch(
    DRAW_VERTICES_OLD, "    Draw(a[0], d);\n", "D3DDevice_DrawVertices", "HULK_XEX_D3DDEVICE_DRAW_VERTICES")
DRAW_VERTICES_EOR_ENTRY_PREVIOUS = _with_eor_source_dispatch_at_entry(
    DRAW_VERTICES_OLD, "D3DDevice_DrawVertices", "HULK_XEX_D3DDEVICE_DRAW_VERTICES")
BOUND_INDEX_EOR_ENTRY_PREVIOUS = _with_eor_source_dispatch_at_entry(
    BOUND_INDEX_NEW, "D3DDevice_DrawIndexedVertices", "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES")
DRAW_UP_EOR_ENTRY_PREVIOUS = _with_eor_source_dispatch_at_entry(
    DRAW_UP_NEW, "D3DDevice_DrawIndexedVerticesUP", "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP")
VERT_DRAW_EOR_ENTRY_PREVIOUS = _with_eor_source_dispatch_at_entry(
    VERT_DRAW_NEW, "D3DDevice_DrawVerticesUP", "HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP")
BOUND_INDEX_EOR_NEW = _with_eor_source_dispatch(
    BOUND_INDEX_NEW, "    Draw(a[0], d);\n", "D3DDevice_DrawIndexedVertices", "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES")
DRAW_UP_EOR_NEW = _with_eor_source_dispatch(
    DRAW_UP_NEW, "    Draw(a[0], d, p->vertex_address, p->room.vertex_bytes, a[8]);\n",
    "D3DDevice_DrawIndexedVerticesUP", "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP")
VERT_DRAW_EOR_NEW = _with_eor_source_dispatch(
    VERT_DRAW_NEW, "    Draw(a[0], d, a[3], *bytes, a[4]);\n", "D3DDevice_DrawVerticesUP", "HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP")
CLEAR_F_OLD = "HLE_FUNC(D3DDevice_ClearF) {\n    gpu::Rect rect{};\n    if (a[2]) rect = ReadRect(a[2]);\n    ClearBound(a[0], a[1], a[3], float(a.Float(0)), a[5], a[2] ? &rect : nullptr);\n    return 0;\n}"
CLEAR_F_ENTRY_PREVIOUS = _with_eor_source_dispatch_at_entry(
    CLEAR_F_OLD, "D3DDevice_ClearF", "HULK_XEX_D3DDEVICE_CLEAR_F")
CLEAR_F_NEW = _with_eor_source_dispatch(
    CLEAR_F_OLD, "    ClearBound(a[0], a[1], a[3], float(a.Float(0)), a[5], a[2] ? &rect : nullptr);\n", "D3DDevice_ClearF", "HULK_XEX_D3DDEVICE_CLEAR_F")
RESOLVE_OLD = "HLE_FUNC(D3DDevice_Resolve) {\n    constexpr uint32_t kClearStencilArg = 9;  // after the float's slot\n    gpu::Rect rect{};\n    if (a[2]) rect = ReadRect(a[2]);\n    ResolveCall c;\n    c.flags = a[1];\n    c.tex = a[3];\n    c.rect = a[2] ? &rect : nullptr;\n    if (a[4]) {\n        c.dst_x = int32_t(R32(a[4]));\n        c.dst_y = int32_t(R32(a[4] + 4));\n    }\n    c.face = a[6];\n    c.color = a[7];\n    c.z = float(a.Float(0));\n    c.stencil = a[kClearStencilArg];\n    ResolveTo(a[0], c);\n    return 0;\n}"
RESOLVE_ENTRY_PREVIOUS = _with_eor_source_dispatch_at_entry(
    RESOLVE_OLD, "D3DDevice_Resolve", "HULK_XEX_D3DDEVICE_RESOLVE")
RESOLVE_NEW = _with_eor_source_dispatch(
    RESOLVE_OLD, "    ResolveTo(a[0], c);\n", "D3DDevice_Resolve", "HULK_XEX_D3DDEVICE_RESOLVE")

# Preserve both original USA device-state setters. They update the guest XDK
# device/command state; the EoR renderer receives a source snapshot only after
# the original recompiled body has completed.
STATE_SETTER_HOOKS_OLD = "// (device, primitive, start vertex, vertex count)\n"
STATE_SETTER_HOOKS_NEW = r'''#ifdef SUB_D3DDevice_SetRenderTarget
PPC_EXTERN_FUNC(GUEST_ORIG(D3DDevice_SetRenderTarget));
PPC_FUNC(GUEST(D3DDevice_SetRenderTarget)) {
    PPCContext original = ctx;
    GUEST_ORIG(D3DDevice_SetRenderTarget)(ctx, base);
    const int32_t status = ::hulk::xex6534::DispatchSourceCall(
        HULK_XEX_D3DDEVICE_SET_RENDER_TARGET, original, base);
    if (status != HULK_XEX_BRIDGE_OK) NativeEorCaptureRequired();
}
#endif

#ifdef SUB_D3DDevice_SetDepthStencilSurface
PPC_EXTERN_FUNC(GUEST_ORIG(D3DDevice_SetDepthStencilSurface));
PPC_FUNC(GUEST(D3DDevice_SetDepthStencilSurface)) {
    PPCContext original = ctx;
    GUEST_ORIG(D3DDevice_SetDepthStencilSurface)(ctx, base);
    const int32_t status = ::hulk::xex6534::DispatchSourceCall(
        HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE, original, base);
    if (status != HULK_XEX_BRIDGE_OK) NativeEorCaptureRequired();
}
#endif

// (device, primitive, start vertex, vertex count)
'''


# The original runtime owns BeginVertices' temporary allocation. Once the
# source-verified EndVertices hook has captured it, remove the pending record
# before any later XEX FlushVertices can submit the same draw again.
PENDING_DISCARD_OLD = """// false while the title may still be writing the device's BeginVertices draw
bool VerticesEnded(uint32_t dev) {
    auto it = g_pending.find(dev);
    return it != g_pending.end() && R32(dev + kDevRingWrite) != it->second.ring_at;
}"""
PENDING_DISCARD_NEW = r'''// false while the title may still be writing the device's BeginVertices draw
bool VerticesEnded(uint32_t dev) {
    auto it = g_pending.find(dev);
    return it != g_pending.end() && R32(dev + kDevRingWrite) != it->second.ring_at;
}

// EoR owns the captured EndVertices draw. Remove the XEX runtime's pending
// copy before FlushVertices can submit it through the legacy GPU backend.
// A command-buffer recording is not in the EoR live timeline yet: discard
// its pending copy and reject the frame rather than replaying it twice.
int32_t DiscardCompletedPendingVertices(uint32_t dev, bool captured_by_eor) noexcept {
    if (!dev || (dev & 3u)) return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    try {
        std::lock_guard lock(g_lock);
        auto it = g_pending.find(dev);
        if (it == g_pending.end()) return HULK_XEX_BRIDGE_OK;
        const bool completed = VerticesEnded(dev);
        const bool recording = it->second.buffer != 0;
        g_pending.erase(it);
        g_pending_count.store(g_pending.size(), std::memory_order_release);
        return completed && !recording && captured_by_eor ?
            HULK_XEX_BRIDGE_OK : HULK_XEX_BRIDGE_UNHANDLED;
    } catch (...) {
        return HULK_XEX_BRIDGE_EXCEPTION;
    }
}'''
PENDING_EXPORT_OLD = "}  // namespace d3d\n"
PENDING_EXPORT_NEW = r'''}  // namespace d3d

extern "C" int32_t HulkXexConsumePendingVerticesV1(
    uint32_t dev, int32_t captured_by_eor) noexcept {
    if (captured_by_eor != 0 && captured_by_eor != 1)
        return HULK_XEX_BRIDGE_INVALID_ARGUMENT;
    return d3d::DiscardCompletedPendingVertices(dev, captured_by_eor != 0);
}
'''

SWAP_OLD = r'''// (device, front buffer texture, parameters)
HLE_FUNC(D3DDevice_Swap) {
    app::WaitWhileUnfocused();
    app::SplashFirstFrame();
    app::HandoverSwap();
    {
        std::lock_guard lock(g_lock);
        // another thread may swap while the title writes them
        if (VerticesEnded(a[0])) FlushVertices(a[0]);
        UseCpuFences(a[0]);
        if (a[1]) {
            uint32_t front[6];
            for (uint32_t i = 0; i < 6; i++) front[i] = R32(a[1] + XDK_Texture_FetchConstant + i * 4);
            front[1] = mem::PhysicalFromVirtual(front[1] & 0xFFFFF000) | (front[1] & 0xFFF);
            Backend()->Present(front);
        }
    }
    app::Pace();
    return 0;
}'''
SWAP_NEW = "// (device, front buffer texture, parameters)\nPPC_EXTERN_FUNC(GUEST_ORIG(D3DDevice_Swap));\nPPC_FUNC(GUEST(D3DDevice_Swap)) {\n    if (!::hulk::xex6534::g_host_services.Enabled())\n        NativeEorCaptureRequired();\n\n    const uint32_t dev = uint32_t(ctx.r[3]);\n    PPCContext original = ctx;\n    app::WaitWhileUnfocused();\n    app::SplashFirstFrame();\n    app::HandoverSwap();\n\n    // Preserve original USA flip/interrupt/fence state, but never present\n    // through the SDK renderer. EoR Vulkan is the sole physical presenter.\n    GUEST_ORIG(D3DDevice_Swap)(ctx, base);\n\n    const int32_t pending = ::HulkXexConsumePendingVerticesV1(dev, 0);\n    if (pending != HULK_XEX_BRIDGE_OK) NativeEorCaptureRequired();\n\n    const int32_t status = ::hulk::xex6534::DispatchSourceCall(\n        HULK_XEX_D3DDEVICE_SWAP, original, base);\n    if (status != HULK_XEX_BRIDGE_OK) NativeEorCaptureRequired();\n    // Preserve title vblank callbacks; only the SDK GPU presenter path is retired.\n    if (XDK_Device_FlipQueue != xdk::kUnknown)\n        SwapCallback(ctx, dev, original.r[4] != 0);\n    app::Pace(TitleRate(dev));\n}"
EOR_DISPATCH_ENTRY_PREVIOUS = (
    (DRAW_VERTICES_OLD, DRAW_VERTICES_EOR_ENTRY_PREVIOUS),
    (BOUND_INDEX_NEW, BOUND_INDEX_EOR_ENTRY_PREVIOUS),
    (DRAW_UP_NEW, DRAW_UP_EOR_ENTRY_PREVIOUS),
    (VERT_DRAW_NEW, VERT_DRAW_EOR_ENTRY_PREVIOUS),
    (CLEAR_F_OLD, CLEAR_F_ENTRY_PREVIOUS),
    (RESOLVE_OLD, RESOLVE_ENTRY_PREVIOUS),
)
EOR_DISPATCH_PAIRS = (
    (DRAW_VERTICES_OLD, DRAW_VERTICES_NEW),
    (BOUND_INDEX_NEW, BOUND_INDEX_EOR_NEW),
    (DRAW_UP_NEW, DRAW_UP_EOR_NEW),
    (VERT_DRAW_NEW, VERT_DRAW_EOR_NEW),
    (CLEAR_F_OLD, CLEAR_F_NEW),
    (RESOLVE_OLD, RESOLVE_NEW),
)


# Normalize these dependent edits before the base event patch.
OCCLUSION_PAIRS = [["std::unordered_map<uint32_t, uint32_t> g_queries;  // the library's query to its own host slot, kept for life","::hulk::xex6534::OcclusionSlots<gpu::kQuerySlots> g_queries;"],["    if (flags & 2) {\n        uint32_t slot = g_queries.try_emplace(query, uint32_t(g_queries.size())).first->second;\n        backend->BeginQuery(slot);\n    }\n    auto it = g_queries.find(query);\n    if (flags & 1 && it != g_queries.end()) backend->EndQuery(it->second);","    if (flags & 2) {\n        const auto lease = g_queries.Begin(query);\n        if (!lease) {\n            LOGE(\"Hulk: no free native occlusion slot\");\n            NativeEorCaptureRequired();\n        }\n        backend->BeginQuery(lease->slot);\n    }\n    if (flags & 1) {\n        const auto lease = g_queries.End(query);\n        if (lease) backend->EndQuery(lease->slot);\n    }"],["    auto it = g_queries.find(query);\n    uint32_t samples = 0;\n    bool done = it == g_queries.end() || Backend()->QueryResult(it->second, samples);","    const auto lease = g_queries.Find(query);\n    uint32_t samples = 0;\n    bool done = !lease || Backend()->QueryResult(lease->slot, samples);"],["    ::hulk::xex6534::EventTable::Ticket ticket;\n    {\n        std::lock_guard lock(g_lock);\n        ticket = g_events.Find(query);\n    }","    ::hulk::xex6534::EventTable::Ticket ticket;\n    std::optional<decltype(g_queries)::Lease> occlusion;\n    {\n        std::lock_guard lock(g_lock);\n        ticket = g_events.Find(query);\n        occlusion = g_queries.Find(query);\n    }"],["    if (!uint32_t(ctx.r[3]) && ticket) {\n        std::lock_guard lock(g_lock);\n        g_events.Release(query, ticket);\n    }","    if (!uint32_t(ctx.r[3])) {\n        std::lock_guard lock(g_lock);\n        if (ticket) g_events.Release(query, ticket);\n        if (occlusion) {\n            const auto released = g_queries.Release(query, *occlusion);\n            // Close a still-open native query before allowing this slot\n            // to be reused. The render FIFO keeps End before the next Begin.\n            if (released && released->open) Backend()->EndQuery(released->slot);\n        }\n    }"]]

def blob_hash(source):
    raw = source.encode("utf-8")
    return hashlib.sha1(b"blob " + str(len(raw)).encode() + b"\0" + raw).hexdigest()

def unpatch_eor_dispatch(source):
    # Strip only the exact dispatch guard inserted by this patcher. Do not
    # require the entire HLE body to match: later independent USA validation
    # edits may legitimately change the code around the dispatch point.
    handlers = (
        ("D3DDevice_DrawVertices", "HULK_XEX_D3DDEVICE_DRAW_VERTICES"),
        ("D3DDevice_DrawIndexedVertices", "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES"),
        ("D3DDevice_DrawIndexedVerticesUP", "HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP"),
        ("D3DDevice_DrawVerticesUP", "HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP"),
        ("D3DDevice_ClearF", "HULK_XEX_D3DDEVICE_CLEAR_F"),
        ("D3DDevice_Resolve", "HULK_XEX_D3DDEVICE_RESOLVE"),
    )
    original = source
    for function, address in handlers:
        opening = f"HLE_FUNC({function}) {{\n"
        if original.count(opening) != 1:
            raise ValueError(f"USA 6534 HLE unpatch anchor mismatch: {function}")
        guard = _eor_dispatch_guard(address)
        count = original.count(guard)
        if count > 1:
            raise ValueError(f"Duplicate USA 6534 EoR dispatch guard: {function}")
        if count == 1:
            original = original.replace(guard, "", 1)
    return original


def patch_eor_dispatch(source):
    original = source
    for before, after in EOR_DISPATCH_PAIRS:
        after_count = original.count(after)
        if after_count == 1:
            continue
        if after_count or original.count(before) != 1:
            raise ValueError("USA 6534 EoR HLE dispatch source mismatch")
        original = original.replace(before, after, 1)
    return original


def patch(source):
    # Accept the pristine pinned source, or the preceding verified
    # predication-only patch, or the complete current patch. Normalize
    # first, and reject all unrelated local SDK edits.
    # Native call-through guards are applied after this base patch and its
    # SDK checks. Remove only their verified wrappers on CMake reconfigure.
    from patch_sdk_native_make_space import unpatch as unpatch_make_space
    from patch_sdk_native_tiling import unpatch as unpatch_tiling
    original = unpatch_tiling(unpatch_make_space(source))
    original = unpatch_eor_dispatch(original)
    for before, after in OCCLUSION_PAIRS:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if original.count(INCLUDE_NEW) == 0:
        for previous in (INCLUDE_EOR_GUEST_PREVIOUS, INCLUDE_WATCHDOG, INCLUDE_EVENT, INCLUDE_INDEXED, INCLUDE_PREV):
            if original.count(previous) == 1:
                original = original.replace(previous, INCLUDE)
                break
    if original.count(VERT_NEW) == 0 and original.count(VERT_PREV) == 1:
        original = original.replace(VERT_PREV, VERT_OLD)
    if original.count(WAIT_NEW) == 0 and original.count(WAIT_PREV) == 1:
        original = original.replace(WAIT_PREV, WAIT_OLD)
    if original.count(SHADER_KNOWN_NEW) == 0 and original.count(SHADER_KNOWN_PREV) == 1:
        original = original.replace(SHADER_KNOWN_PREV, SHADER_KNOWN_OLD)
    if original.count(SHADER_HOOKS_PREV) == 1:
        original = original.replace(SHADER_HOOKS_PREV, SHADER_HOOKS_OLD)
    for before, previous, current in ((DRAW_UP_OLD, DRAW_UP_PREV, DRAW_UP_NEW),
                                      (BEGIN_UP_OLD, BEGIN_UP_PREV, BEGIN_UP_NEW)):
        if original.count(current) == 0 and original.count(previous) == 1:
            original = original.replace(previous, before)
    pairs = ((INCLUDE, INCLUDE_NEW), (OLD, NEW), (REGISTER_OLD, REGISTER_NEW),
             (BOUND_INDEX_OLD, BOUND_INDEX_NEW), (DRAW_UP_OLD, DRAW_UP_NEW), (BEGIN_UP_OLD, BEGIN_UP_NEW),
             (ROOM_OLD, ROOM_NEW), (VERT_OLD, VERT_NEW),
             (VERT_BYTES_OLD, VERT_BYTES_NEW), (VERT_DRAW_OLD, VERT_DRAW_NEW), (WAIT_OLD, WAIT_NEW), (PASS_OLD, PASS_NEW),
             (SHADER_HOOKS_OLD, SHADER_HOOKS_NEW),
             (SHADER_HELPER_OLD, SHADER_HELPER_NEW),
             (SHADER_METADATA_OLD, SHADER_METADATA_NEW),
             (SHADER_DRAW_OLD, SHADER_DRAW_NEW),
             (SHADER_OBJECT_OLD, SHADER_OBJECT_NEW),
             (SHADER_KNOWN_OLD, SHADER_KNOWN_NEW),
             (SHADER_STAGE_OLD, SHADER_STAGE_NEW),
             (SHADER_CTOR_STAGE_OLD, SHADER_CTOR_STAGE_NEW),
             (SHADER_CACHE_OLD, SHADER_CACHE_NEW),
             (SHADER_FIND_STAGE_OLD, SHADER_FIND_STAGE_NEW),
             ("const gpu::ShaderInfo& info = g_backend->Info(vs.shader);",
              "const gpu::ShaderInfo& info = vs.shader->info;"),
             (SNAPSHOT_BACKEND_OLD, SNAPSHOT_BACKEND_NEW),
             (BACKEND_OLD, BACKEND_NEW),
             (STATE_SETTER_HOOKS_OLD, STATE_SETTER_HOOKS_NEW),
             (PENDING_DISCARD_OLD, PENDING_DISCARD_NEW),
             (PENDING_EXPORT_OLD, PENDING_EXPORT_NEW),
             (SWAP_OLD, SWAP_NEW)) + tuple(EVENT_PAIRS)
    for before, after in pairs:
        if original.count(after) == 1:
            original = original.replace(after, before)
    normalized_hash = blob_hash(original)
    anchor_mismatches = [
        f"{index}:count={original.count(before)}:anchor={before[:96]!r}"
        for index, (before, _) in enumerate(pairs)
        if original.count(before) != 1
    ]
    if normalized_hash != BLOB or anchor_mismatches:
        raise ValueError(
            "Unexpected upstream D3D9 source: "
            f"raw_git_blob={blob_hash(source)}; "
            f"normalized_git_blob={normalized_hash}; expected_git_blob={BLOB}; "
            f"normalized_utf8_bytes={len(original.encode('utf-8'))}; "
            f"anchor_mismatches={anchor_mismatches!r}"
        )
    for before, after in pairs:
        original = original.replace(before, after)
    for before, after in OCCLUSION_PAIRS:
        if original.count(before) != 1:
            raise ValueError("Unexpected 6534 native query ownership source")
        original = original.replace(before, after)
    original = patch_eor_dispatch(original)
    return original

if __name__ == "__main__":
    sdk = Path(sys.argv[1])
    with (sdk / "xdk/6534/layout.toml").open("rb") as f:
        validate_shader_object_layout(tomllib.load(f)["layout"])
    p = sdk / "runtime/xdk/d3d9.cpp"
    source = p.read_text(encoding="utf-8")
    result = patch(source)
    if result != source:
        p.write_text(result, encoding="utf-8", newline="\n")
    print("Pinned 6534 D3D9 source patches verified")
