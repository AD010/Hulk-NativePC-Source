#!/usr/bin/env python3
"""Apply the USA-specific CPU shadow replacement to a pinned private SDK copy."""
import hashlib
from pathlib import Path
import sys

BLOB = "bd5c68091c64fcd62b005dacad9e2a2c93b4e137"
INCLUDE = "#include \"xdk/layout.h\"\n"
INCLUDE_NEW = INCLUDE + '#include "hulk_6534_predication.h"\n'
INCLUDE_PREV = INCLUDE_NEW
INCLUDE_NEW += '#include "hulk_6534_indexed_up.h"\n'
INCLUDE_INDEXED = INCLUDE_NEW
INCLUDE_NEW += '#include "hulk_6534_event.h"\n'
OLD = "    uint32_t select = uint32_t(ctx.r[4]);\n    GUEST_ORIG(D3DDevice_SetPredication)(ctx, base);\n    std::lock_guard lock(g_lock);\n    g_tiling.select = select;"
NEW = "    (void)base;\n    uint32_t select = uint32_t(ctx.r[4]);\n    std::lock_guard lock(g_lock);\n    ::hulk::xex6534::SetPredication(uint32_t(ctx.r[3]), select,\n        [](uint32_t a) { return R8(a); },\n        [](uint32_t a) { return R32(a); },\n        [](uint32_t a, uint8_t v) { W8(a, v); },\n        [](uint32_t a, uint32_t v) { W32(a, v); });\n    g_tiling.select = select;"

REGISTER_OLD = "            for (uint32_t k = 0; k < regs; k++) s.regs[at + k] = R32(dev + kDevBanks[b] + (i + k) * 4);"
REGISTER_NEW = "            for (uint32_t k = 0; k < regs; k++) {\n                // 6534 emits zero PA_SC_WINDOW_OFFSET outside tiling\n                // (8287BDA0), or negative tile origin in its EDRAM path\n                // (8287BE74..8287BED0). Native tiling uses full surfaces\n                // and SelectedTiles scissoring instead of local tiles.\n                // Keep the real shadow scissor TL/BR; never read a tile\n                // displacement from an unproved guest device word.\n                s.regs[at + k] = (b == 1 && i + k == 0) ? 0u :\n                    R32(dev + kDevBanks[b] + (i + k) * 4);\n            }"

DRAW_UP_OLD = "HLE_FUNC(D3DDevice_DrawIndexedVerticesUP) {\n    constexpr uint32_t kIndex32 = 4;  // the format's bit for D3DFMT_INDEX32\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    if (!a[5]) return 0;\n    d.indices = static_cast<const uint8_t*>(HostPtr(a[5]));\n    d.index32 = a[6] & kIndex32;\n    // the title's own big endian indices\n    d.index_endian = d.index32 ? 2 : 1;\n    uint32_t stride = a[8];\n    Draw(a[0], d, a[7], (a[2] + a[3]) * stride, stride);\n    return 0;\n}"
DRAW_UP_NEW = "HLE_FUNC(D3DDevice_DrawIndexedVerticesUP) {\n    // 6534 wrapper 8288DE90 copies min*stride onward, and subtracts min\n    // from the original indices by passing a negative base vertex.\n    const auto p = ::hulk::xex6534::PlanIndexedUp(a[2], a[3], a[8],\n        a[4], a[6], a[7], a[5]);\n    if (!p) return 0;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = p->base_vertex;\n    d.indices = static_cast<const uint8_t*>(HostPtr(a[5]));\n    d.index32 = p->room.index32;\n    d.index_endian = p->room.index_endian;\n    Draw(a[0], d, p->vertex_address, p->room.vertex_bytes, a[8]);\n    return 0;\n}"
BEGIN_UP_OLD = "HLE_FUNC(D3DDevice_BeginIndexedVertices) {\n    constexpr uint32_t kIndex32 = 4;  // the format's bit for D3DFMT_INDEX32\n    constexpr uint32_t kIndexAlign = 16;\n    uint32_t dev = a[0];\n    uint32_t stride = a[6];\n    bool index32 = a[5] & kIndex32;\n    uint32_t bytes = (a[2] + a[3]) * stride;\n    uint32_t index_at = (bytes + kIndexAlign - 1) & ~(kIndexAlign - 1);\n    uint32_t index_bytes = a[4] * (index32 ? 4 : 2);\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);\n    uint32_t room = RoomFor(dev, index_at + index_bytes);\n    W32(a[7], room + index_at);\n    W32(a[8], room);\n    uint32_t ring_at = R32(dev + kDevRingWrite);\n    W32(dev + kDevVerticesEnd, ring_at + 4);\n    PendingVertices p;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = int32_t(a[2]);\n    d.index32 = index32;\n    // the title's own big endian indices\n    d.index_endian = index32 ? 2 : 1;\n    if (!Snapshot(dev, d, room, bytes, stride, p.draw)) return 0;\n    p.buffer = RecordingTo(dev);\n    p.ring_at = ring_at;\n    p.data = room;\n    p.bytes = bytes;\n    p.index_data = room + index_at;\n    p.index_bytes = index_bytes;\n    g_pending[dev] = std::move(p);\n    g_pending_count.store(g_pending.size(), std::memory_order_release);\n    return 0;\n}"
BEGIN_UP_NEW = "HLE_FUNC(D3DDevice_BeginIndexedVertices) {\n    // USA 8288D950: allocation length is vertex count * stride, NOT\n    // (signed base vertex + count) * stride; outputs are index, vertex.\n    constexpr uint32_t kOutOfMemory = 0x8007000E;\n    if (!a[7] || !a[8]) return kOutOfMemory;\n    const auto plan = ::hulk::xex6534::PlanIndexedRoom(a[3], a[6], a[4], a[5]);\n    auto fail = [&]() -> uint64_t {\n        W32(a[7], 0);\n        W32(a[8], 0);\n        return kOutOfMemory;\n    };\n    if (!plan) return fail();\n    uint32_t dev = a[0];\n    std::lock_guard lock(g_lock);\n    FlushVertices(dev);\n    uint32_t room = RoomFor(dev, plan->total_bytes);\n    if (!room || uint64_t(room) + plan->total_bytes > 0x100000000ull) return fail();\n    W32(a[7], room + plan->index_offset);\n    W32(a[8], room);\n    uint32_t ring_at = R32(dev + kDevRingWrite);\n    W32(dev + kDevVerticesEnd, ring_at + 4);\n    PendingVertices p;\n    gpu::DrawArgs d;\n    d.prim = a[1];\n    d.count = a[4];\n    d.base_vertex = int32_t(a[2]);\n    d.index32 = plan->index32;\n    d.index_endian = plan->index_endian;\n    if (!Snapshot(dev, d, room, plan->vertex_bytes, a[6], p.draw)) return 0;\n    p.buffer = RecordingTo(dev);\n    p.ring_at = ring_at;\n    p.data = room;\n    p.bytes = plan->vertex_bytes;\n    p.index_data = room + plan->index_offset;\n    p.index_bytes = plan->index_bytes;\n    g_pending[dev] = std::move(p);\n    g_pending_count.store(g_pending.size(), std::memory_order_release);\n    return 0;\n}"
ROOM_OLD = "    if (room.bytes < bytes) {\n        if (room.at) mem::FreeSystem(room.at);\n        room.bytes = std::max(bytes, kMinRoom);\n        room.at = mem::AllocSystem(room.bytes);\n    }"
ROOM_NEW = "    if (!room.at || room.bytes < bytes) {\n        const uint32_t size = std::max(bytes, kMinRoom);\n        const uint32_t at = mem::AllocSystem(size);\n        if (!at) return 0;\n        if (room.at) mem::FreeSystem(room.at);\n        room.bytes = size;\n        room.at = at;\n    }"
VERT_OLD = "    uint32_t room = RoomFor(dev, bytes);\n    // the title's own end"
VERT_NEW = "    uint32_t room = RoomFor(dev, bytes);\n    if (!room) return 0;\n    // the title's own end"

EVENT_PAIRS = [["std::unordered_map<uint32_t, uint32_t> g_queries;  // the library's query to its own host slot, kept for life","std::unordered_map<uint32_t, uint32_t> g_queries;  // the library's query to its own host slot, kept for life\n::hulk::xex6534::EventTable g_events;\n\n// Called under g_lock on the title thread. The queued job is dispatched\n// after all preceding draws/copies/resolves by ThreadedBackend::Run.\n// The job only publishes to its own generation, never to guest RAM.\nauto QueueHulkEvent(uint32_t query, uint32_t dev) {\n    auto ticket = g_events.Issue(query);\n    if (g_pending.find(dev) != g_pending.end()) {\n        if (!VerticesEnded(dev)) {\n            ticket->Finish(false);\n            return ticket;\n        }\n        FlushVertices(dev);\n    }\n    Backend()->Run([ticket](gpu::Backend& renderer, uint64_t) {\n        ticket->Finish(renderer.WaitForEventQuery());\n    });\n    return ticket;\n}"],["    uint32_t flags = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {","    uint32_t flags = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) == 8u) {\n        std::lock_guard lock(g_lock);\n        const uint32_t dev = R32(query);\n        // Original 828823A0..828823E8 gives BEGIN precedence.\n        if (flags & 2u) {\n            W32(query + 0x94u, (R8(dev + 0x2ABCu) & 0x20u) ? R32(dev + 0x31CCu) : 1u);\n        } else if (flags & 1u) {\n            W8(query + 0x10u, 1u);\n            W32(query + 0x18u, R32(dev + kDevFence)); // original ticket metadata only\n            QueueHulkEvent(query, dev);\n        }\n        return; // guest void method; no PM4 or guest fence kick\n    }\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {"],["    uint32_t data = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {","    uint32_t data = uint32_t(ctx.r[4]);\n    if (R32(query + XDK_Query_Type) == 8u) {\n        using namespace ::hulk::xex6534;\n        std::lock_guard lock(g_lock);\n        const uint32_t size = uint32_t(ctx.r[5]);\n        auto result = ReadEvent(EventStatus::Pending, data, size);\n        if (!result.write) { ctx.r[3] = result.result; return; }\n        auto ticket = g_events.Find(query);\n        // Creation initializes state 2 and the current issued fence.\n        // The original first GetData can kick that fence; queue a real\n        // marker now instead of declaring it completed from CPU state.\n        if (!ticket && R8(query + 0x10u) == 2u)\n            ticket = QueueHulkEvent(query, R32(query));\n        result = ReadEvent(ticket ? ticket->Status() : EventStatus::Failed, data, size);\n        if (result.write) W32(data, result.value);\n        ctx.r[3] = result.result;\n        return;\n    }\n    if (R32(query + XDK_Query_Type) != kQueryOcclusion) {"],["PPC_EXTERN_FUNC(GUEST_ORIG(D3DQuery_GetData));","PPC_EXTERN_FUNC(GUEST_ORIG(D3DQuery_GetData));\n\n#ifdef SUB_D3DQuery_Release\nPPC_EXTERN_FUNC(GUEST_ORIG(D3DQuery_Release));\nPPC_FUNC(GUEST(D3DQuery_Release)) {\n    const uint32_t query = uint32_t(ctx.r[3]);\n    ::hulk::xex6534::EventTable::Ticket ticket;\n    {\n        std::lock_guard lock(g_lock);\n        ticket = g_events.Find(query);\n    }\n    GUEST_ORIG(D3DQuery_Release)(ctx, base);\n    // The original body returns the remaining reference count.\n    // Do not erase a newer generation at a reused guest address.\n    if (!uint32_t(ctx.r[3]) && ticket) {\n        std::lock_guard lock(g_lock);\n        g_events.Release(query, ticket);\n    }\n}\n#endif"]]

WAIT_OLD = "HLE_FUNC(D3D_WaitForGpu) {\n    thread_local uint32_t passed = UINT32_MAX;\n    uint32_t signals = g_signals.load(std::memory_order_acquire);\n    if (signals == passed) return 1;\n    std::lock_guard lock(g_lock);\n    if (g_backend) g_backend->PassSignals();\n    passed = signals;\n    return 1;\n}"
WAIT_NEW = "HLE_FUNC(D3D_WaitForGpu) {\n    // Check sticky completion failure even if no new signal was queued.\n    // This is still the upstream generic watchdog ABI, not the final\n    // USA 6534 watchdog replacement.\n    std::lock_guard lock(g_lock);\n    if (g_backend) g_backend->PassSignals();\n    return 1;\n}"

def blob_hash(source):
    raw = source.encode("utf-8")
    return hashlib.sha1(b"blob " + str(len(raw)).encode() + b"\0" + raw).hexdigest()

def patch(source):
    # Accept the pristine pinned source, or the preceding verified
    # predication-only patch, or the complete current patch. Normalize
    # first, and reject all unrelated local SDK edits.
    original = source
    if original.count(INCLUDE_NEW) == 0:
        for previous in (INCLUDE_INDEXED, INCLUDE_PREV):
            if original.count(previous) == 1:
                original = original.replace(previous, INCLUDE)
                break
    pairs = ((INCLUDE, INCLUDE_NEW), (OLD, NEW), (REGISTER_OLD, REGISTER_NEW),
             (DRAW_UP_OLD, DRAW_UP_NEW), (BEGIN_UP_OLD, BEGIN_UP_NEW),
             (ROOM_OLD, ROOM_NEW), (VERT_OLD, VERT_NEW), (WAIT_OLD, WAIT_NEW)) + tuple(EVENT_PAIRS)
    for before, after in pairs:
        if original.count(after) == 1:
            original = original.replace(after, before)
    if blob_hash(original) != BLOB or any(original.count(before) != 1 for before, _ in pairs):
        raise ValueError("Unexpected upstream D3D9 source")
    for before, after in pairs:
        original = original.replace(before, after)
    return original

if __name__ == "__main__":
    p = Path(sys.argv[1]) / "runtime/xdk/d3d9.cpp"
    source = p.read_text(encoding="utf-8")
    result = patch(source)
    if result != source:
        p.write_text(result, encoding="utf-8", newline="\n")
    print("Pinned 6534 D3D9 source patches verified")
