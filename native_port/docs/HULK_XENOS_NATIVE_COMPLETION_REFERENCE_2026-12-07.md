# Xenos -> native Vulkan: completion, ownership and memory visibility

Scope: USA Hulk NativePC. Audited source snapshot 51d0d5c47c13e08e95b0cba10d85d2331131cf97. This is an engineering reference for the concurrent renderer migration, not a new runtime implementation or a GPU test result. Do not replace the existing verified code with this document.

## Evidence hierarchy

* Jeff Andrews and Nick Baker, Xbox 360 System Architecture, IEEE Micro 26(2), 2006, DOI https://doi.org/10.1109/mm.2006.45 (publication metadata/abstract consulted). High-level hardware context, not a PM4 programming specification.
* ATI-era explanation: https://www.beyond3d.com/content/articles/4/2 , https://www.beyond3d.com/content/articles/4/4 and https://www.beyond3d.com/content/articles/4/5 . Separate graphics core and EDRAM, resolve and tiling; no Hulk-specific ABI inferred.
* https://www.copetti.org/writings/consoles/xbox-360/ : secondary architecture explanation.
* https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/command_processor.cc and https://github.com/xenia-project/xenia/blob/master/src/xenia/gpu/xenos.h : comparative open-source implementation, not original silicon documentation. The public master reference is mutable; do not substitute its behavior for the pinned ReXGlue revision or original Hulk instructions.
* Normative host API: https://docs.vulkan.org/spec/latest/chapters/synchronization.html and https://docs.vulkan.org/spec/latest/chapters/memory.html ; practical readback example https://docs.vulkan.org/guide/latest/synchronization_examples.html .
* Original title ABI evidence remains native_port/analysis/native_surface_and_fence_migration_usa.md and native_port/src/eor_original_fence_pending.h. No new original PPC instruction bytes were acquired in this audit.

## Separate four events, not one generic completion flag

| Event | Meaning | Native route / condition |
|---|---|---|
| Ring read-pointer writeback | Command processor consumed a range of packet words | Advance native CPU-side ownership only after consumption/retention is proven. This does not imply shader completion. |
| Title fence ticket | Original title-visible completion dependency | Match source device, epoch, ticket, prefix, writeback address and both source fields to actual submitted host work. |
| GPU-produced payload | Resolve, query, memory export or other GPU data needed by CPU | Complete relevant copy/dispatch and memory visibility, not merely a host fence. |
| IRQ callback | CPU-side notification with source-specific identity and dispatch semantics | Deliver through the verified owning callback route at the correct point, independently of ring read-pointer progress. |

Comparative Xenia source: WorkerThreadMain updates the ring read pointer after ExecutePrimaryBuffer; its separate scratch-register writeback and PM4 interrupt dispatcher demonstrate distinct mechanisms. ExecutePacketType3_INTERRUPT reads a CPU mask and dispatches callbacks per selected logical CPU (0..5). This is a clue for recovering the original IRQ owner, not evidence that Hulk's particular IRQ has that mask or must always follow a fence.

The title-specific 82885958 issue builds two words, ticket and (segment & 3) | cursor; issued increments by two. The analysis ledger documents the conditional CPU-store path. Original 82885C00 may Kick before polling, and the exact 82886428 Kick path can wait on issued-2. Do not conflate the ring RPTR with device+10896's title completion pointer.

## Host visibility is an additional gate

The Vulkan synchronization specification explicitly distinguishes completion and visibility to the host. For actual GPU-written data that a CPU reader needs, establish a producer-to-HOST_READ memory dependency, then observe the relevant completed submission, then invalidate the mapped range if the memory is non-coherent (respect nonCoherentAtomSize). With Diligent, verify the corresponding copy/map/synchronization implementation in the pinned backend rather than mixing raw Vulkan calls into Diligent ownership. CPU-authored ticket metadata is a different case: no GPU readback barrier is needed for a value constructed entirely on CPU, but publishing it still requires proof of all title-visible side effects the original completion represents. Do not add a global WaitForIdle or readback per draw.

## Reuse current production code instead of replacing it

* eor_native_segment_completion.h: NativeSegmentBoundary and OriginalFenceWritebackIdentity already carry exact metadata. NativeSegmentCompletion correlates source records with monotonic host signals; NativeSegmentSyncGeneration rejects impossible observations and protects an unflushed signal. Do not reinterpret its CompletedWriteback result as permission to write memory.
* eor_native_frame_executor.cpp: CanSignalLiveMarks / SignalLiveMarks / PollSegmentFence and the actual Flush + MarkFlushed route already establish the source-to-host submission relation. CompletedSourceWriteback returns an optional authenticated witness; keep it read-only until the original memory/callback owner is recovered. The existing full-frame path may skip labels when the ledger is saturated; missing labels must not authorize success.
* eor_native_gpu_completion_queue.h is a separate resource-lifetime ledger, not a source-ticket ledger.
* eor_diligent_backend_timeline.cpp: the native attachment graph already distinguishes intermediate color/depth resolves and deferred final resolve; preserve region, sample count, format, backing/content generation and independent lifetimes. Hardware EDRAM placement can disappear only where logical content ownership and alias/handoff semantics are independently proved.
* ci/eor_native_segment_completion_test.cpp already exercises counter wrap, bounded record eviction, multi-checkpoint submissions, generation changes and unflushed signal rejection. Reuse these tests, do not fork them or count this audit as a new pass.

## Acceptance gates for the next owner migration

1. Identify the original producer and actual writer for each of the two title fence words, including the CPU-store branch and any reset/recovery path. Recover write order, byte order, pointer lifetime, and synchronization from original title evidence. Separately locate ring-pointer and IRQ writers in the pinned SDK.
2. On an original blocking wait before Present, demonstrate that all dependent commands are actually submitted by the native render owner before waiting; observe native completion without requiring future Present, without a lock cycle, and without a competing renderer. Capture frame, device, source ticket, prefix, host signal and observed result.
3. Demonstrate two independent cases: a CPU-authored ticket with no GPU payload and a GPU-produced payload that must be visible to CPU. For the latter prove memory visibility and check readback content before authorizing the source-visible completion. No fabricated payloads.
4. Demonstrate exactly-once callback/write ownership and ordered delivery, including rollover, multiple source checkpoints per submission, missing or evicted witnesses, stale generation, failed submit and aborted frame. No callback on an unverified or failed path. Preserve distinct interrupt reasons and thread/CPU dispatch requirements if original evidence proves them.
5. Verify actual Windows Vulkan execution and frame contents, then compare CPU waiting and submission count to the last known working build. Remove the obsolete service only once all its callers and side effects have replacements. Do not turn off Xenos fallback on the basis of a reference audit.

No Release workflow, runtime code, assets, or original binaries changed by this reference. No claims of successful Windows compilation, GPU execution, or completion of the native port.
