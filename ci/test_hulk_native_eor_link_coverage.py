#!/usr/bin/env python3
"""Prevent native EoR runtime/CI from silently dropping linked source files.

The last Windows Release attempt failed with LNK2019 after a test command
omitted the model materials and native mesh decoder implementations. The
actual native target can similarly compile a Vulkan backend yet omit its
packed VS/PS constants implementation, leaving dead, uncallable EoR code.
This runs before private game data is downloaded, without a release build.
"""
from pathlib import Path
import re
import importlib.util
import shutil
import subprocess
import textwrap
import unittest
from unittest import mock
import tempfile

from patch_sdk_native_only import (patch_presenter_ownership, patch_headless_provider_guard,
                                   patch_native_gpu_lifetime, patch_guest_vblank_clock, patch_sync_only_optional_features,
                                    patch_sync_only_shader_storage, patch_provider_free_eor_sync, remove_retired_developer_probes,
                                    patch_native_input_factory, patch_guest_memory_protection)

import patch_sdk_hulk_native_signals as native_signals

from patch_sdk_hulk_xaudio2_output import (patch_xma_loop, XMA_LOOP_LAYOUT,
                                           XMA_LOOP_OLD, XMA_LOOP_NEW)

ROOT = Path(__file__).resolve().parents[1]
TARGET = ROOT / "native_port" / "CMakeLists.txt"
WORKFLOW = ROOT / ".github" / "workflows" / "hulk-free-windows.yml"


class NativeEorLinkCoverage(unittest.TestCase):

    def test_live_material_pipeline_uses_exact_xenos_attachment_formats(self):
        root = ROOT / "native_port" / "src"
        pipeline = (root / "eor_diligent_original_pipeline.h").read_text(encoding="utf-8")
        producer = (root / "eor_live_material_producer.h").read_text(encoding="utf-8")
        scene = (root / "eor_diligent_scene_targets.cpp").read_text(encoding="utf-8")
        self.assertIn("case 1u: return Diligent::TEX_FORMAT_RGBA16_UNORM;", pipeline)
        self.assertIn("XenosRenderTargetTextureFormat(1u)==Diligent::TEX_FORMAT_RGBA16_UNORM", pipeline)
        body = producer.split("inline VerifiedOriginalGraphicsPass OriginalScalarPass(", 1)[1].split(
            "inline std::vector<VerifiedNativeMaterialImage> OriginalScalarVertexImages(", 1
        )[0]
        self.assertIn("state.RTVFormats[0]=XenosRenderTargetTextureFormat(", body)
        self.assertIn("XenosColorEncodingFromNative(color)", body)
        self.assertIn("state.RTVFormats[slot]=XenosRenderTargetTextureFormat(", body)
        self.assertIn("XenosColorEncodingFromNative(mrt->formats[slot])", body)
        self.assertNotIn("TEX_FORMAT_RGBA16_FLOAT", body)
        self.assertIn("return XenosRenderTargetTextureFormat(XenosColorEncodingFromNative(format));", scene)


    def test_gamma_working_target_checks_real_vulkan_blend_usage_and_samples(self):
        root = ROOT / "native_port" / "src"
        header = (root / "eor_xenos_gamma_target_caps.h").read_text(encoding="utf-8")
        transfer_h = (root / "eor_vulkan_color_transfer.h").read_text(encoding="utf-8")
        transfer = (root / "eor_vulkan_color_transfer.cpp").read_text(encoding="utf-8")
        scene = (root / "eor_diligent_scene_targets.cpp").read_text(encoding="utf-8")
        self.assertIn("color_attachment_blend", header)
        self.assertIn("sampled_image", header)
        self.assertIn("required_image_usage", header)
        self.assertIn("sample_counts & samples", header)
        self.assertIn("SupportsXenosGammaTarget(uint32_t samples)", transfer_h)
        self.assertIn("VK_FORMAT_R16G16B16A16_UNORM", transfer)
        self.assertIn("VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT", transfer)
        self.assertIn("VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT", transfer)
        self.assertIn("VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT", transfer)
        self.assertIn("vkGetPhysicalDeviceImageFormatProperties", transfer)
        self.assertIn("VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT", transfer)
        self.assertIn("VK_IMAGE_USAGE_SAMPLED_BIT", transfer)
        self.assertIn("VK_IMAGE_USAGE_TRANSFER_SRC_BIT", transfer)
        self.assertIn("VK_IMAGE_USAGE_TRANSFER_DST_BIT", transfer)
        self.assertIn("SupportsXenosGammaTarget(samples)", scene)
        self.assertIn("graph.Samples(owner,frame.samples)", scene)
        self.assertIn("require_gamma_target(1u)", scene)

    def test_native_regional_resolve_pixel_fixture_uses_current_api(self):
        # #404: the Vulkan pixel fixture is outside core CTest.
        # Reject the obsolete scratch-buffer ABI before private codegen.
        root = ROOT / "native_port"
        header = (root / "src/eor_diligent_scene_targets.h").read_text(encoding="utf-8")
        self.assertRegex(header, r"bool ResolveOriginalIntermediate\(\s*uint32_t guest_destination,\s*const std::optional<xdk::OriginalResolveRegion>& source_region=std::nullopt\s*\);")
        def check_calls(source):
            calls = list(re.finditer(r"\.\s*ResolveOriginalIntermediate\s*\(", source))
            self.assertTrue(calls)
            for call in calls:
                depth = ["("]
                commas = 0
                for token in re.finditer(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|//[^\n]*|/\*[\s\S]*?\*/|[(){}\[\],]', source[call.end():]):
                    ch = token.group()
                    if ch in ("(", "{", "["):
                        depth.append(ch)
                    elif ch in (")", "}", "]"):
                        self.assertEqual(depth.pop(), {")":"(", "}":"{", "]":"["}[ch])
                        if not depth:
                            break
                    elif ch == "," and len(depth) == 1:
                        commas += 1
                self.assertFalse(depth, "Unclosed native color Resolve call")
                self.assertLessEqual(commas, 1, "Obsolete native color Resolve call")
        pixel = (root / "tests/eor_vulkan_original_ui_test.cpp").read_text(encoding="utf-8")
        timeline = (root / "src/eor_diligent_backend_timeline.cpp").read_text(encoding="utf-8")
        check_calls(pixel)
        check_calls(timeline)
        for region in ("region", "second_region"):
            self.assertIn("scene.ResolveOriginalIntermediate(4," + region + ")", pixel)
        self.assertIn("Partial MSAA Resolve changed pixels outside exact region", pixel)
        check_calls("scene.ResolveOriginalIntermediate(4, Region{{0,0,16,8},{16,8}})")
        for stale in ("scene.ResolveOriginalIntermediate(4,region,false,&scratch_ready)",
                      "scene.ResolveOriginalIntermediate(4,second_region,scratch_ready,&scratch_ready)"):
            with self.assertRaises(AssertionError):
                check_calls(stale)

    def test_native_segment_fences_follow_actual_native_recording(self):
        root = ROOT / "native_port/src"
        bridge = (root / "eor_aot_draw_bridge.cpp").read_text()
        executor = (root / "eor_native_frame_executor.cpp").read_text()
        capture = (root / "eor_xdk_hook_bridge.cpp").read_text()
        generator = (ROOT / "native_port/tools/gen_native_x_hooks.py").read_text()
        self.assertIn('SOURCE_EOR_FENCE_ISSUE = {"82885958"}', generator)
        self.assertIn("gpu::MatchesOriginalTicketIssue(issue.boundary.ticket,*issued)", capture)
        self.assertIn("g_source_scopes.Matches({issue.activity},g_source_local_segments)", capture)
        self.assertIn("OriginalFenceIssueCallMatches(source_lr,packet,*words)", capture)
        self.assertIn("role==::hulk::eor::xdk::OriginalSourceCall::KickSegment || role==::hulk::eor::xdk::OriginalSourceCall::NewSegment", generator)
        self.assertIn("g_source_scopes.Enter(segment_)", capture)
        self.assertIn("g_source_scopes.Leave(segment_)", capture)
        self.assertIn("g_collector.RecordNativeSegmentBoundary(issue.frame,issue.boundary)", capture)
        self.assertIn("if(!target_.ResolveScene(size))return false;", bridge)
        self.assertIn("terminal_copy_pending_=false;", bridge)
        self.assertIn("if(!target_.Composite(rect,size))return false;", bridge)
        self.assertIn("const bool exact_checkpoint=marks[next-1].prefix==prefix;", executor)
        self.assertIn("const bool early=open && exact_checkpoint &&", executor)
        self.assertIn("(recorded_draw || last.kind==xdk::CommandKind::ClearF);", executor)
        self.assertIn("const bool submit_now=intermediate || early;", executor)
        self.assertIn("if(!final && !submit_now)return;", executor)
        self.assertLess(executor.index("if(restore && !state->backend->SuspendForRecordedSegment())"),
                        executor.index("state->context->EnqueueSignal(state->segment_fence,signal)"))
        recorded = executor.split("state->context->EnqueueSignal(state->segment_fence,signal)",1)[1]
        self.assertLess(recorded.index("state->segment_completion.RecordSubmittedBatch("),
                        recorded.index("state->context->Flush();"))
        self.assertLess(recorded.index("state->context->Flush();"),
                        recorded.index("state->backend->ResumeAfterRecordedSegment()"))
        self.assertLess(executor.index("state->context->EnqueueSignal(state->segment_fence,signal)"),
                        executor.index("state->segment_completion.RecordSubmittedBatch("))
        self.assertIn("state->PollSegmentFence()", executor)
        self.assertIn("if(!segment_sync->Observe(segment_fence->GetCompletedValue()))return false;", executor)
        self.assertIn("segment_completion.VisitCompletedAfter(previous,source_observer)", executor)
        self.assertIn("TestRealCompletionWitness();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("HULK/EOR-SIGNAL-HOST", (root / "eor_xdk_hook_bridge.cpp").read_text())
        poll = executor.split("bool PollSegmentFence() noexcept",1)[1].split("bool CanSignalLiveMarks(",1)[0]
        self.assertLess(poll.index("if(!segment_sync->Observe(segment_fence->GetCompletedValue()))return false;"), poll.index("segment_completion.VisitCompletedAfter(previous,source_observer)"))
        self.assertIn("ci/eor_native_segment_completion_test.cpp", WORKFLOW.read_text())

    def test_discarded_source_checkpoints_revoke_writeback_authority(self):
        root = ROOT / "native_port/src"
        executor = (root / "eor_native_frame_executor.cpp").read_text()
        ledger = (root / "eor_native_segment_completion.h").read_text()
        self.assertIn("if(count)InvalidateSource();", ledger)
        self.assertIn("AbandonSourceCheckpoints(remaining.size());", executor)
        self.assertIn("s.EnsureSealedCheckpointCapacity(source.sequence,remaining)", executor)
        self.assertIn("state->EnsureSealedCheckpointCapacity(source.sequence,batch)", executor)
        capacity = executor.split("bool EnsureSealedCheckpointCapacity(",1)[1].split("void SignalLiveMarks(",1)[0]
        # Only a previously flushed host fence is eligible for capacity recovery.
        # Never use IDeviceFence::Wait or a guest ticket as completion proof.
        self.assertLess(capacity.index("*needed>segment_sync->flushed_signal"),
                        capacity.index("return WaitForNativeFence("))
        self.assertLess(capacity.index("return WaitForNativeFence("),
                        capacity.index("if(!PollSegmentFence())return {};"))
        self.assertLess(capacity.index("if(!PollSegmentFence())return {};"),
                        capacity.index("return segment_completion.LastCompleted()>=*needed;"))
        self.assertLess(capacity.index("return segment_completion.LastCompleted()>=*needed;"),
                        capacity.index("segment_completion.CanRecordBatch(frame,marks)"))
        self.assertNotIn("segment_fence->Wait(", capacity)
        self.assertIn("return WaitForObservedNativeFence(observe,[&] {", executor)
        host_poll = (root / "eor_native_fence_poll.h").read_text()
        self.assertIn("if(!complete)return false;", host_poll)
        self.assertIn("if(*complete)return true;", host_poll)
        self.assertNotIn("WaitForIdle",capacity)
        self.assertIn("TestSealedCheckpointCapacity();",(ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("AbandonSourceCheckpoints(marks.size());", executor)
        self.assertIn("AbandonSourceCheckpoints(segments.marks.size());", executor)
        self.assertIn("AbandonSourceCheckpoints(batch.size());", executor)
        # Live checkpoint admission may be retried; never revoke on
        # temporary saturation before the terminal frame arrives.
        live = executor.split("bool EorNativeFrameExecutor::SubmitLiveCheckpoints(",1)[1].split("NativeFrameSubmission EorNativeFrameExecutor::FinishLive(",1)[0]
        self.assertIn("CanRecordChronology(frame,marks)", live)
        self.assertIn("AbandonSourceCheckpoints(marks.size());return true;", live)
        self.assertIn("if(!s.segment_completion.CanRecordBatch(frame,marks))return false;", live)
        self.assertLess(live.index("AbandonSourceCheckpoints(marks.size());return true;"),
                        live.index("if(!s.segment_completion.CanRecordBatch(frame,marks))return false;"))
        bridge = (root / "eor_xdk_hook_bridge.cpp").read_text()
        drain = bridge.split("void Drain() noexcept {",1)[1]
        self.assertLess(drain.index("owner->native_executor->RetireCompleted();"),
                        drain.index("if(LiveFifoEnabled() && ActiveLiveFrame())SignalLiveMarks();"))
        self.assertIn("TestAbandonedSourceCheckpoints();",
                      (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())

    def test_native_segment_generation_survives_target_owner_replacement(self):
        root = ROOT / "native_port/src"
        executor = (root / "eor_native_frame_executor.cpp").read_text()
        capture = (root / "eor_xdk_hook_bridge.cpp").read_text()
        resources = capture.split("struct AutomaticEorResources {",1)[1].split("struct AutomaticEorOwner {",1)[0]
        self.assertIn("std::shared_ptr<gpu::NativeSegmentSync> segment_sync;", resources)
        self.assertEqual(capture.count("&resources->segment_sync"), 2)
        self.assertIn("AcquireNativeSegmentSyncGeneration(device,context,persistent_sync)", executor)
        self.assertIn("if(!state->segment_fence && !state->segment_sync->failed)", executor)
        live = executor.split("bool EorNativeFrameExecutor::SubmitLiveCheckpoints(",1)[1].split("NativeFrameSubmission EorNativeFrameExecutor::FinishLive(",1)[0]
        self.assertLess(live.index("s.SignalLiveMarks(marks);"), live.index("s.context->Flush();"))
        self.assertLess(live.index("s.context->Flush();"), live.index("s.segment_sync->MarkFlushed();"))
        closed = executor.split("struct SegmentSubmission {",1)[1].split("} segments{",1)[0]
        self.assertLess(closed.index("state->segment_sync->BeginSignal()"), closed.index("state->context->EnqueueSignal("))
        self.assertLess(closed.index("state->context->Flush();"), closed.index("state->segment_sync->MarkFlushed();"))
        shutdown = executor.split("void EorNativeFrameExecutor::Shutdown()",1)[1]
        self.assertLess(shutdown.index("AbortUnflushedSignal();"), shutdown.index("state_.reset();"))

    def test_original_recovery_revokes_source_completion_authority(self):
        root = ROOT / "native_port/src"
        executor = (root / "eor_native_frame_executor.cpp").read_text()
        capture = (root / "eor_xdk_hook_bridge.cpp").read_text()
        generator = (ROOT / "native_port/tools/gen_native_x_hooks.py").read_text()
        recovery_set = re.search(r'(?m)^SOURCE_EOR_FENCE_RECOVERY = \{([^\n]+)\}$', generator)
        self.assertIsNotNone(recovery_set)
        self.assertEqual(set(re.findall(r'"([0-9A-F]{8})"', recovery_set[1])),
                         {"828946A0", "828941E8"})
        self.assertIn("if required <= covered else []", generator)
        self.assertIn("fence_issue_hooks, fence_recovery_hooks = select_fence_authority_hooks(", generator)
        recovery = generator.split("#define HULK_EOR_FENCE_RECOVERY_HOOK(addr)",1)[1].split("#endif",1)[0]
        self.assertLess(recovery.index("g_original_segment_authority.Revoke();"), recovery.index("__imp__sub_##addr(ctx,base);"))
        self.assertIn(":Base(device,context,&g_original_segment_authority)", executor)
        self.assertIn("if(!segment_fence || !segment_sync->HasSourceAuthority())return false;", executor)
        self.assertIn("if(!state->segment_sync->HasSourceAuthority()) {", executor)
        self.assertIn("if(!segment_sync->HasSourceAuthority())return;", executor)
        ledger = (root / "eor_native_segment_completion.h").read_text()
        self.assertIn("previous.RetireForReplacement();", ledger)
        self.assertIn("completion.LastSubmitted()!=signal_pending", ledger)
        self.assertIn("TestRetiredGenerationSubmissionExclusion();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("TestExactNativeSignalFlush();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("if(!state->segment_fence || !state->segment_sync->HasSourceAuthority() || marks.empty())return;", executor)
        self.assertIn("if(!gpu::g_original_segment_authority.Valid())return;", capture)
        self.assertIn("if(!gpu::g_original_segment_authority.Valid() || !issue.frame", capture)

    def test_native_independent_image_epochs_bypass_legacy_backing_import(self):
        root = ROOT / "native_port/src"
        planner = (root / "eor_diligent_scene_targets.h").read_text()
        epochs = (root / "eor_original_surface_epochs.h").read_text()
        importer = (root / "eor_native_independent_surface_import.h").read_text()
        self.assertIn("const bool independent_epochs=open ?", planner)
        self.assertIn("HasIndependentOriginalOpenSurfaceEpochs(source,open->device,open->front,", planner)
        self.assertIn("&output.format.full_color_overwrites,OriginalFullColorOverwriteState) :", planner)
        self.assertIn("HasIndependentOriginalSurfaceEpochs(source,&output.format.full_color_overwrites,", planner)
        self.assertIn("HasIndependentOriginalSurfaceEpochs(source,&verified.full_color_overwrites,", planner)
        self.assertIn("!validate_overwrite(live,*fixed,xdk::IsOriginalRuntimeRectDraw(d))", importer)
        self.assertIn("!epochs.CreditFullColorOverwrite(extent(live.original_color_extent))", importer)
        self.assertIn('if(open && !independent_epochs)return reject("open prefix lacks independent surface lifetimes");', planner)
        self.assertIn("if(!independent_epochs)shared_color_evidence.Observe(", planner)
        self.assertIn("if(!independent_epochs)graph.identical_color_backing=", planner)
        self.assertIn("if(!independent_epochs && graph.identical_color_backing.empty())", planner)
        self.assertIn("if(!independent_epochs) {\n    auto handoffs=ImportOriginalSampleHandoffs(", planner)
        self.assertIn("independent?0u:(*info&0x7ffu)", epochs)
        # Logical lifetimes must not inspect EDRAM placement. Depth and
        # color masks describe which aspects a Draw consumes, never
        # where the console stored its images.
        for token in ("Original32BitSampleRange", "base_tile", "ImportOriginalSampleHandoffs"):
            self.assertNotIn(token, importer)
        # Raster cull and stencil masks are logical read dependencies,
        # not EDRAM addresses. Every accessed register must be listed.
        accesses = re.findall(r"ReadOriginalXenosRegister\(\s*(0x[0-9a-fA-F]+u)\s*\)", importer)
        self.assertEqual(importer.count("ReadOriginalXenosRegister"), len(accesses))
        self.assertEqual(set(accesses), {"0x2205u", "0x210du", "0x210cu", "0x2200u", "0x2104u"})
        self.assertIn("const bool upper_full=upper.Draw(color_mask,upper_extents,reads&0xeu);", importer)
        self.assertIn("if(!upper.Draw(color_mask,upper_extents,reads&0xeu,region))return false;", importer)
        self.assertIn("if(!verified_fixed || !has_control)return false;", importer)
        self.assertIn("if(!region)return false;", importer)
        self.assertIn("!same_extent(colors[slot].extent)", importer)
        self.assertIn("!same_extent(live.original_depth_extent)", importer)
        self.assertIn("OriginalIndependentRasterReadRegion(*live.raster,*raster_extent)", importer)
        self.assertIn("std::floor(x0)", importer)
        self.assertIn("std::ceil(x1)", importer)
        self.assertIn("if(!OriginalColorReadsPrior(*fixed,slot))reads&=~(1u<<slot);", importer)
        self.assertNotIn("inline bool OriginalColorReadsPrior(", planner)
        self.assertIn("!upper.Clear(slot,region,extent(attachment.extent))", importer)
        self.assertIn("!upper.Resolve(c.gpr[1],c.captured_resolve_color_owner,size)", importer)
        self.assertIn("!upper.ResolveRegion(c.gpr[1],c.captured_resolve_color_owner,size,region->source)", importer)
        self.assertIn("!epochs.ResolveRegion(c.gpr[1],size,region->source)", importer)
        self.assertIn("TestIndependentPartialResolve();", (ROOT / "ci/eor_native_independent_surface_epochs_test.cpp").read_text())
        self.assertIn("TestRegionalReads();", (ROOT / "ci/eor_native_independent_surface_epochs_test.cpp").read_text())
        self.assertIn("return coverage.Covers(r,size[0],size[1]);", (root / "eor_native_independent_surface_epochs.h").read_text())
        self.assertIn("regional_plan->format.original_independent_surface_epochs", (ROOT / "ci/eor_original_target_graph_test.cpp").read_text())
        self.assertIn("else if(!upper.Bind(c.gpr[1],c.gpr[2]))return false;", importer)
        self.assertIn("if(attachment.guest_object)owners.insert(attachment.guest_object);", importer)
        self.assertNotIn("inline constexpr bool OriginalUpperColorWritesDisabled(", planner)
        self.assertIn("if(fixed)if(const auto observed=fixed->ReadOriginalXenosRegister(0x2200u)) {", importer)
        self.assertIn("bool has_control=false;", importer)
        self.assertIn("control=*observed;has_control=true;", importer)
        self.assertIn("const bool main_full=verified_fixed && has_control ?", importer)
        self.assertIn("epochs.DrawWithDependencies(control,(reads&1u)!=0u,reads_depth,reads_stencil) :", importer)
        self.assertIn("epochs.Draw();", importer)
        self.assertIn("!epochs.DrawWithDependencies(control,(reads&1u)!=0u,reads_depth,reads_stencil,", importer)
        self.assertIn("region,extent(live.original_color_extent),extent(live.original_depth_extent)))return false;", importer)
        self.assertIn("epochs.ClearRegion(clear.flags,region,extent(live.original_color_extent)", importer)
        self.assertEqual(importer.count("epochs.MatchesClearExtents("), 2)
        self.assertNotIn("IsOriginalFullTargetClear(clear", importer)
        self.assertIn("IsValidOriginalTargetClear(clear", importer)
        self.assertIn("return open && !terminal &&", importer)
        self.assertIn("(epochs.ReadyForOpenPrefix() && upper.ReadyForOpenPrefix()) ||", importer)
        self.assertIn("(clear_only_prefix && observed_clear));", importer)
        self.assertIn("bool clear_only_prefix=open && source.calls.empty();", importer)
        self.assertIn("c.kind!=xdk::CommandKind::SetDepthStencilSurface)clear_only_prefix=false;", importer)
        logical = (root / "eor_native_independent_surface_epochs.h").read_text()
        self.assertIn("(!(control&3u) || depth_)", logical)
        self.assertIn("(!(control&2u) || !reads_depth || NativeClearRegionAllowsRead(depth_clear_,depth_ready_,depth,region))", logical)
        self.assertIn("return DrawWithDependencies(control,reads_color,OriginalDepthReadsPrior(control),(control&1u)!=0u);", logical)
        self.assertIn("return (control&2u) && compare!=0u && compare!=7u;", logical)
        self.assertNotIn("inline constexpr bool OriginalDepthReadsPrior(", planner)
        self.assertIn("TestConstantDepthComparisons();", (ROOT / "ci/eor_native_independent_surface_epochs_test.cpp").read_text())
        self.assertIn("TestUpperMrtContent();", (ROOT / "ci/eor_native_independent_surface_epochs_test.cpp").read_text())
        self.assertIn("TestDestinationIndependentColor();", (ROOT / "ci/eor_native_independent_surface_epochs_test.cpp").read_text())
        self.assertIn("TestFullColorOverwriteLifetime();", (ROOT / "ci/eor_native_independent_surface_epochs_test.cpp").read_text())
        self.assertIn("(!(control&1u) || !reads_stencil || NativeClearRegionAllowsRead(stencil_clear_,stencil_ready_,depth,region))", logical)
        self.assertIn("(!depth_ || (depth_ready_ && stencil_ready_))", logical)
        self.assertIn("ci/eor_native_independent_surface_epochs_test.cpp", WORKFLOW.read_text())

    def test_independent_clear_uses_logical_images_at_capture_and_planning(self):
        root = ROOT / "native_port/src"
        capture = (root / "eor_xdk_hook_bridge.cpp").read_text()
        planner = (root / "eor_diligent_scene_targets.h").read_text()
        timeline = (root / "eor_xdk_draw_capture.cpp").read_text()
        logical = (root / "eor_xdk_guest_constants.h").read_text()
        self.assertIn("fixed || ReadLogicalClearImages(*targets,event.captured_clear->flags)", capture)
        self.assertIn("independent_epochs && !cmd.captured_clear_fixed", planner)
        self.assertIn("xdk::ReadLogicalClearImages(live,flags)", planner)
        self.assertIn("else if(!cmd.captured_clear_fixed ||", planner)
        self.assertIn("event.captured_clear_fixed || ReadLogicalClearImages(*event.captured_clear_targets,event.captured_clear->flags)", timeline)
        helper = logical.split("inline std::optional<OriginalLogicalClearImages> ReadLogicalClearImages(", 1)[1].split("// RB_COLOR_INFO", 1)[0]
        self.assertNotIn("ReadOriginalXenosRegister", helper)
        self.assertIn("shape->samples!=result.colors[0]->samples", helper)
        self.assertIn("result.depth->samples!=result.colors[0]->samples", helper)
        test = (ROOT / "ci/eor_original_target_graph_test.cpp").read_text()
        self.assertIn("depth_clear_no_registers.commands[2].captured_clear_fixed.reset();", test)
        self.assertIn("clear_plan->format.original_graph==logical_plan->format.original_graph", test)
        self.assertIn("!gpu::PlanOriginalNativeTargets(bad_clear,1280,720)", test)

    def test_native_target_planner_consumes_only_imported_owner_relationships(self):
        root = ROOT / "native_port/src"
        planner = (root / "eor_diligent_scene_targets.h").read_text()
        native_grid = (root / "eor_native_sample_relayout.h").read_text()
        importer = (root / "eor_original_surface_handoff.h").read_text()
        for token in ("Original32BitSampleRange", "OriginalSampleLayout",
                      "base_tile", "backing_witnesses", "depth_source_ranges"):
            self.assertNotIn(token, planner)
            self.assertNotIn(token, native_grid)
        self.assertIn("graph.identical_color_backing=shared_color_evidence.SharedOwners(colors);", planner)
        self.assertIn("OriginalTerminalColorHandoff(source)", planner)
        self.assertIn("ImportOriginalSampleHandoffs(source,screen.guest_device,colors,depths", planner)
        self.assertIn("graph.color_sample_relayouts=std::move(handoffs.color);", planner)
        self.assertIn("graph.depth_sample_relayouts=std::move(handoffs.depth);", planner)
        self.assertIn("Original32BitSampleRange", importer)
        self.assertNotIn("Diligent::", importer)
        backend = (root / "eor_diligent_aot_backend.cpp").read_text()
        self.assertIn("s.format.original_graph.SharesNativeSampleGrid(target)", backend)
        self.assertNotIn("s.format.original_graph.RelayoutParticipant(target)", backend)
        scene = (root / "eor_diligent_scene_targets.cpp").read_text()
        self.assertEqual(scene.count("MatchesNativeFourSampleGrid({a.Width,a.Height},{b.Width,b.Height})"), 2)
        self.assertEqual(scene.count("MatchesNativeFourSampleGrid({b.Width,b.Height},{a.Width,a.Height})"), 2)
        self.assertEqual(scene.count("const uint32_t module=to_four?(padded?5u+i:i):4u;"), 2)
        self.assertIn("return NativeFourSampleGrid(physical);", native_grid)

    def test_native_fence_fast_paths_do_not_complete_pending_gpu_work(self):
        root = ROOT / "native_port/src"
        memory = (root / "eor_xdk_guest_memory.cpp").read_text()
        fence = (root / "eor_original_fence_pending.h").read_text()
        generator = (ROOT / "native_port/tools/gen_native_x_hooks.py").read_text()
        pending_set = re.search(r'(?m)^SOURCE_EOR_FENCE_PENDING = \{([^\n]+)\}$', generator)
        self.assertIsNotNone(pending_set)
        self.assertEqual(set(re.findall(r'"([0-9A-F]{8})"', pending_set[1])),
                         {"82885BC0", "82885C00", "82886530", "828865C8", "82885B20",
                          "8287B230", "82885B18", "82885150"})
        self.assertIn("ReadOriginalGlobalFenceWaitSatisfied(ctx.r3.u32,read)", memory)
        self.assertIn("ReadOriginalGpuWatchdogNoMutation(ctx.r3.u32,ctx.r13.u32,read)", memory)
        capture = (root / "eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn("BeginOriginalFenceIssue(ctx.r3.u32,ctx.r4.u32,ctx.lr,base)", generator)
        self.assertIn("EndOriginalFenceIssue(issue,ctx.r3.u32,base)", generator)
        begin = capture.split("OriginalFenceIssueObservation BeginOriginalFenceIssue(",1)[1].split("void EndOriginalFenceIssue(",1)[0]
        self.assertLess(begin.index("if(source_lr!=0x828863acull)return {};"), begin.index("gpu::OriginalSegmentIssueGuard preflight_guard("))
        self.assertLess(begin.index("gpu::OriginalSegmentIssueGuard preflight_guard("), begin.index("if(!base || !device"))
        self.assertLess(begin.index("gpu::OriginalSegmentIssueGuard preflight_guard("), begin.index("std::lock_guard lock(g_mutex)"))
        self.assertLess(begin.index("OriginalFenceIssueCallMatches(source_lr,packet,*words)"), begin.index("preflight_guard.Recorded();"))
        self.assertLess(begin.index("if(!issue.frame)return {};"), begin.index("preflight_guard.Recorded();"))
        self.assertLess(begin.index("preflight_guard.Recorded();"), begin.index("return issue;"))
        issue = capture.split("void EndOriginalFenceIssue(",1)[1].split("std::optional<DeliveredFrame>",1)[0]
        self.assertLess(issue.index("ConfirmOriginalFenceIssuePacket("), issue.index("g_collector.RecordNativeSegmentBoundary("))
        self.assertIn("gpu::OriginalSegmentIssueGuard issue_guard(", issue)
        self.assertLess(issue.index("g_collector.RecordNativeSegmentBoundary("), issue.index("issue_guard.Recorded();"))
        self.assertLess(issue.index("if(!g_collector.HasRecordedNativeSegmentBoundary(issue.boundary))return;"), issue.index("issue_guard.Recorded();"))
        self.assertIn("if(!confirmed || !after || !gpu::MatchesOriginalTicketIssue(issue.boundary.ticket,*after)", issue)
        self.assertIn("return satisfied && *satisfied;", memory)
        self.assertIn("if(!cursor || *cursor!=uint32_t(*start-4u))return {};", fence)
        self.assertIn("if(!ticket)return true;", fence)
        self.assertIn("ReadOriginalFenceOutstandingWithoutKick", memory)
        self.assertIn("ReadOriginalFencePollWithoutKick(ctx.r3.u32,read)", memory)
        self.assertIn("if(!first || requested==*first)return {};", fence)
        self.assertIn("TryNativeEorFencePending(0x##addr,ctx,base)", generator)
        self.assertIn("ci/eor_original_fence_pending_test.cpp", WORKFLOW.read_text())

    def test_native_logical_surface_description_is_consumed_by_target_planner(self):
        root = ROOT / "native_port/src"
        source = (root / "eor_original_surface_object.h").read_text()
        capture = (root / "eor_xdk_guest_constants.h").read_text()
        planner = (root / "eor_diligent_scene_targets.h").read_text()
        self.assertIn("ReadUsaSurfaceObject(attachment.guest_object,reader,reader_state)", capture)
        self.assertIn("ReadUsaSurfaceObject(result.original_depth_guest_object,reader,reader_state)", capture)
        self.assertIn("samples=rt0.description->samples;", planner)
        self.assertIn("color_code=rt0.description->color_encoding;", planner)
        self.assertIn("depth_code=guest.original_depth_description->depth_encoding;", planner)
        self.assertIn("MatchesLogicalSurface(*a.description", planner)
        self.assertNotIn("base_tile", source)
        self.assertIn("ci/eor_original_surface_object_test.cpp", WORKFLOW.read_text())

    def test_native_gpu_completion_uses_only_host_fence_progress(self):
        root = ROOT / "native_port/src"
        queue = (root / "eor_native_gpu_completion_queue.h").read_text()
        executor = (root / "eor_native_frame_executor.cpp").read_text()
        self.assertIn("NativeGpuCompletionQueue pending;", executor)
        # Retirement belongs to State::PollFrameFence, not to a guest XDK
        # completion callback; reject stale, foreign, or device-loss values.
        poll = executor.split("bool PollFrameFence() noexcept {",1)[1].split("\n  }",1)[0]
        self.assertLess(poll.index("const auto done=fence->GetCompletedValue();"),
                        poll.index("if(!pending.AcceptsObservation(done))"))
        self.assertLess(poll.index("if(!pending.AcceptsObservation(done))"),
                        poll.index("const auto last=pending.RetireThrough(done);"))
        self.assertIn("if(last)backend->RetireCompletedOriginalFontDraws(last);", poll)
        self.assertIn("return done!=UINT64_MAX && done<=last_signal_ && done>=observed_;", queue)
        self.assertIn("if(!AcceptsObservation(done))return 0;", queue)
        self.assertIn("state_->pending.CancelUnsubmitted(source.sequence)", executor)
        self.assertLess(executor.index("context->EnqueueSignal(state_->fence,signal)"),
                        executor.index("state_->pending.CommitFence(signal)"))
        self.assertIn("ci/eor_native_gpu_completion_queue_test.cpp", WORKFLOW.read_text())

    def test_native_transfer_executor_is_linked_without_console_headers(self):
        root = ROOT / "native_port/src"
        adapter = (root / "eor_diligent_scene_targets.cpp").read_text()
        executor = (root / "eor_diligent_native_transfer.cpp").read_text()
        for name in ("eor_native_image_transfer.h", "eor_diligent_native_transfer.h",
                     "eor_diligent_native_transfer.cpp"):
            content = (root / name).read_text()
            includes = re.findall(r'^\s*#include\s*[<"]([^>"]+)[>"]', content, re.M)
            self.assertFalse(any(re.search(r'rex/|xdk|xenos|pm4|edram|native_x_renderer', item, re.I)
                                 for item in includes), name)
        self.assertIn("src/eor_diligent_native_transfer.cpp", TARGET.read_text())
        self.assertIn("ci/eor_native_image_transfer_test.cpp", WORKFLOW.read_text())
        self.assertIn("context->ResolveTextureSubresource(", executor)
        self.assertIn("context->CopyTexture(args);", executor)
        self.assertIn("PlanNativeImageTransfer(TransferImage(source->GetDesc())", executor)
        self.assertNotIn("state_->context->ResolveTextureSubresource(", adapter)
        self.assertNotIn("state_->context->CopyTexture(args);", adapter)
        for entry, end in (("ResolveOriginalIntermediate(", "ResolveOriginalDepthIntermediate("),
                           ("ResolveOriginalDepthIntermediate(", "IntermediateColorSRV("),
                           ("ResolveScene()", "ResolvedColorSRV()")):
            body = adapter.split("DiligentSceneTargets::" + entry, 1)[1].split(
                "DiligentSceneTargets::" + end, 1)[0]
            self.assertIn("PlanNativeImageTransfer(", body)
            self.assertIn("SubmitNativeImageTransfer(", body)

    def test_native_resolve_reuse_tracks_all_packed_depth_writes(self):
        root = ROOT / "native_port/src"
        state = (root / "eor_diligent_backend_state.h").read_text()
        timeline = (root / "eor_diligent_backend_timeline.cpp").read_text()
        backend = (root / "eor_diligent_aot_backend.cpp").read_text()
        self.assertIn("OriginalResolveReuse resolve_reuse,depth_resolve_reuse;", state)
        self.assertIn("s.depth_resolve_reuse.Reset();", backend)
        draw = backend[backend.index("bool DiligentEorDirectBackend::DrawIndexed("):]
        self.assertLess(draw.index("s.context->DrawIndexed(command);"),
                        draw.index("s.depth_resolve_reuse.ColorWritten(s.scene.ActiveOriginalDepth());"))
        self.assertIn("graphics.DepthStencilDesc.DepthEnable && graphics.DepthStencilDesc.DepthWriteEnable", draw)
        self.assertIn("graphics.DepthStencilDesc.StencilEnable", draw)
        self.assertIn("if(s.format.original_graph.depth_sample_relayouts.contains(id))", timeline)
        self.assertIn("if(operation.clear.flags&0x30u)s.depth_resolve_reuse.ColorWritten(s.scene.ActiveOriginalDepth());", timeline)
        self.assertIn("if(cmd.captured_clear->flags&0x30u)s.depth_resolve_reuse.ColorWritten(s.scene.ActiveOriginalDepth());", timeline)
        self.assertIn("s.scene.IntermediatePackedDepthTexture(dest)", timeline)
        self.assertIn("s.scene.IntermediateColorSRV(dest,view)", timeline)
        self.assertLess(timeline.index("if(!s.scene.ResolveOriginalDepthIntermediate(dest,*id,region))return false;"),
                        timeline.index("s.depth_resolve_reuse.ResolvedExact(*id,dest,exact);"))
        workflow = WORKFLOW.read_text()
        for test in ("eor_original_resolve_reuse_test.cpp", "eor_native_sample_relayout_test.cpp"):
            self.assertIn("ci/" + test, workflow)

    def test_native_r8_retains_original_one_byte_texels_and_replicated_mip_views(self):
        root = ROOT / "native_port/src"
        upload = (root / "eor_diligent_xenos_textures.cpp").read_text()
        residency = (root / "eor_diligent_texture_residency.cpp").read_text()
        sampler = (root / "eor_diligent_material_textures.cpp").read_text()
        self.assertIn("return Diligent::TEX_FORMAT_R8_UNORM;", upload)
        self.assertIn("if(format_host==Diligent::TEX_FORMAT_R8_UNORM && !out.InitializeReplicatedR8View())", upload)
        self.assertIn("case 2:format=TEX_FORMAT_R8_UNORM;break;", residency)
        self.assertIn("if(format==TEX_FORMAT_R8_UNORM && !result.InitializeReplicatedR8View())", residency)
        self.assertNotIn("mip.blocks.size()*4u", upload)
        self.assertNotIn("image.pixels.size()*4u", residency)
        full = upload[upload.index("bool UploadedEorTexture::InitializeReplicatedR8View()"):
                      upload.index("UploadedEorTexture UploadExplicitOriginalTexture(")]
        self.assertIn("ReplicateOriginalR8(desc);", full)
        self.assertIn("if(r8)ReplicateOriginalR8(desc);", full)
        self.assertIn("MatchesReplicatedOriginalR8(fresh.RawPtr(),host_texture.RawPtr(),0,original_mip_levels)", full)
        self.assertIn("MatchesReplicatedOriginalR8(fresh.RawPtr(),host_texture.RawPtr(),base,count)", full)
        for channel in "GBA":
            self.assertIn(f"swizzle.{channel}==TEXTURE_COMPONENT_SWIZZLE_R", upload)
        self.assertIn("format==2 && image.Format==TEX_FORMAT_R8_UNORM", sampler)
        self.assertIn("texture.SRV()==texture.replicated_r8_srv.RawPtr()", sampler)

    def test_xma_loop_request_uses_original_twelve_byte_layout(self):
        source = XMA_LOOP_LAYOUT + "\n" + XMA_LOOP_OLD
        result = patch_xma_loop(source)
        self.assertEqual(result, XMA_LOOP_LAYOUT + "\n" + XMA_LOOP_NEW)
        self.assertEqual(patch_xma_loop(result), result)
        for bad in (source.replace("12);", "64);"),
                    source + "\n" + XMA_LOOP_OLD,
                    source.replace("context.loop_count = ", "unexpected = "),
                    result + "\n" + XMA_LOOP_OLD):
            with self.assertRaises(ValueError):
                patch_xma_loop(bad)

    def test_guest_memory_protection_returns_xdk_flags_and_checks_heap(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            path = sdk / "src/kernel/xboxkrnl/xboxkrnl_memory.cpp"
            path.parent.mkdir(parents=True)
            source = (
                "uint32_t ToXdkProtectFlags(uint32_t protect) { return protect; }\n"
                "u32 NtProtectVirtualMemory_entry(mapped_u32 base_addr_ptr) {\n"
                "  if (heap->heap_type() != memory::HeapType::kGuestVirtual) {\n"
                "    return X_STATUS_INVALID_PARAMETER;\n  }\n"
                "    *old_protect = tmp_old_protect;\n}\n"
                "u32 NtFreeVirtualMemory_entry(mapped_u32 base_addr_ptr) {\n"
                "  if (heap->heap_type() != memory::HeapType::kGuestVirtual) {\n"
                "    return X_STATUS_INVALID_PARAMETER;\n  }\n}\n"
            )
            path.write_text(source, encoding="utf-8")
            patch_guest_memory_protection(sdk)
            fixed = path.read_text(encoding="utf-8")
            self.assertEqual(fixed, source.replace(
                "  if (heap->heap_type()", "  if (!heap || heap->heap_type()", 1
            ).replace("*old_protect = tmp_old_protect;",
                      "*old_protect = ToXdkProtectFlags(tmp_old_protect);", 1))
            patch_guest_memory_protection(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), fixed)
            for bad in (source.replace("ToXdkProtectFlags", "OtherFlags"),
                        source.replace("*old_protect = tmp_old_protect;", "*old_protect = 0;"),
                        source.replace("  if (heap->heap_type()", "  if (!heap || heap->heap_type()", 1)):
                path.write_text(bad, encoding="utf-8")
                with self.assertRaises(ValueError):
                    patch_guest_memory_protection(sdk)
                self.assertEqual(path.read_text(encoding="utf-8"), bad)

    def test_native_input_factory_skips_unavailable_sdl_gamepad(self):
        # Exact upstream anchors; keep XInput and MnK constructors intact.
        old = "REXCVAR_DEFINE_STRING(input_backend, \"sdl\", \"Input\", \"Input backend: sdl, xinput\")\n    .allowed({\"sdl\", \"xinput\"});\n    if (REXCVAR_GET(input_backend) == \"sdl\") {\n      auto sdl_driver = std::make_unique<sdl::SDLInputDriver>(nullptr, 0);\n      if (sdl_driver->Setup() == X_STATUS_SUCCESS) {\n        input->AddDriver(std::move(sdl_driver));\n      }\n    }\n    auto xinput_driver = std::make_unique<xinput::XinputInputDriver>(nullptr, 0);\n    auto mnk_driver = std::make_unique<mnk::MnkInputDriver>(nullptr, 0);\n"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            path = root / "src" / "input" / "input_system.cpp"
            path.parent.mkdir(parents=True)
            path.write_text(old, encoding="utf-8")
            patch_native_input_factory(root)
            updated = path.read_text(encoding="utf-8")
            self.assertIn('input_backend, "native"', updated)
            self.assertNotIn("make_unique<sdl::SDLInputDriver>", updated)
            self.assertIn("make_unique<xinput::XinputInputDriver>", updated)
            self.assertIn("make_unique<mnk::MnkInputDriver>", updated)
            patch_native_input_factory(root)
            self.assertEqual(updated, path.read_text(encoding="utf-8"))
            broken = old.replace("sdl_driver->Setup()", "sdl_driver->UnknownSetup()")
            path.write_text(broken, encoding="utf-8")
            with self.assertRaises(ValueError):
                patch_native_input_factory(root)
            self.assertEqual(broken, path.read_text(encoding="utf-8"))

    def test_retired_exclusive_renderer_never_admits_another_frame(self):
        source=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        session=source.split("class ExclusiveEorSession",1)[1].split("g_exclusive_session;",1)[0]
        retire=session.split("void RetireLocked() noexcept {",1)[1].split("void NotifyLocked()",1)[0]
        self.assertIn("retired=true;pending=false;",retire)
        self.assertIn("StopCompletionTimerLocked();",retire)
        self.assertLess(retire.index("retired=true;pending=false;"),retire.index("StopCompletionTimerLocked();"))
        finish=session.split("void FinishDrain() noexcept",1)[1].split("void Drain() noexcept",1)[0]
        # Both queued and deferred source segments may request another drain,
        # but neither can re-arm an already retired exclusive session.
        rearm = re.search(r"more\s*=\s*more\s*\|\|\s*!g_native_prefixes\.Empty\(\)\s*\|\|\s*bool\(deferred_live_chunk_\)\s*\|\|\s*retry_live_prefix_\s*;", finish)
        self.assertIsNotNone(rearm)
        self.assertLess(finish.index("bool more=std::exchange(pending,false);"), rearm.start())
        self.assertLess(rearm.end(), finish.index("if(more && !retired)NotifyLocked();"))
        notify=session.split("void NotifyLocked() noexcept",1)[1].split("private:",1)[0]
        self.assertLess(notify.index("if(retired)return;"),notify.index("if(!post("))
        append=session.split("bool AppendLiveSource(",1)[1].split("owner->native_executor->AppendLivePrefix(",1)[0]
        self.assertLess(append.index("cancelled=retired;"),
                        append.index('if(cancelled)throw std::runtime_error("Live native session retired");'))
        drain=session.split("void Drain() noexcept",1)[1]
        self.assertLess(drain.index("if(retired)return;"),drain.index("ClaimLatestIndependentIfSequence("))
        self.assertLess(drain.index("if(cancelled)"),drain.index("native_executor->Submit("))
        start=source.split("bool StartExclusiveEorFrames(",1)[1].split("void StopExclusiveEorFrames()",1)[0]
        self.assertEqual(start.count("!g_exclusive_session.expired()"),2)
        stop=source.split("void StopExclusiveEorFrames()",1)[1].split("#endif",1)[0]
        self.assertLess(stop.index("session->RetireLocked()"),stop.index("retired.swap(g_notify_exclusive_frame)"))

    def test_live_prefix_admission_batches_only_available_contiguous_deltas(self):
        source=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        session=source.split("class ExclusiveEorSession",1)[1].split("g_exclusive_session;",1)[0]
        consume=session.split("bool ConsumeLiveChunk(",1)[1].split("void TryAdmitLiveSource()",1)[0]
        self.assertNotIn("TryAdmitLiveSource();",consume)
        self.assertIn("live_source_.Append(chunk.range,std::move(chunk.payload))",consume)
        drain=session.split("void Drain() noexcept",1)[1]
        gate=drain.index("if(admission.Before(chunk->range.frame,bool(chunk->checkpoint)))admit();")
        self.assertLess(gate,drain.index("deferred_live_chunk_=std::move(chunk);"))
        self.assertLess(gate,drain.index("if(chunk->checkpoint)"))
        self.assertIn("if(ConsumeLiveChunk(*chunk) && !admission.Append(chunk->range.frame))",drain)
        self.assertIn("(void)admission.Take();live_source_.Reject();",drain)
        self.assertLess(drain.index("    admit();\n#endif"),drain.index("ClaimLatestIndependentIfSequence("))

    def test_fullscreen_overwrite_projection_reuses_exact_frame_proof(self):
        source = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        gate = source.split("std::optional<AutomaticSceneContract> ProjectAutomaticSceneContract(", 1)[1].split("std::optional<AutomaticSceneContract> OriginalTargetContract(", 1)[0]
        closed = source.split("std::optional<AutomaticSceneContract> OriginalTargetContract(", 1)[1].split("struct AutomaticOpenContract", 1)[0]
        opened = source.split("std::optional<AutomaticOpenContract> OriginalOpenTargetContract(", 1)[1].split("bool SameAutomaticScene(", 1)[0]
        self.assertLess(closed.index("if(!target) {"), closed.index("return ProjectAutomaticSceneContract("))
        self.assertLess(opened.index("if(!plan) {"), opened.index("auto contract=ProjectAutomaticSceneContract("))
        proof = "result.format.full_color_overwrites.Contains(frame.sequence,static_cast<uint32_t>(ordinal))"
        self.assertEqual(gate.count(proof), 1)
        self.assertLess(gate.index("pack.effects->HasPair("), gate.index(proof))
        self.assertLess(gate.index(proof), gate.index("HasVerifiedPixelSpaceUi("))
        self.assertLess(gate.index(proof), gate.index("IdentifyLiveScalarProjection("))
        self.assertIn("contract.format.full_color_overwrites.Contains(frame.sequence,ordinal)", source)
        # A cached aspect proof intentionally sets vertex=nullptr. RECTLIST
        # coverage must still inspect the same original shader, rather than
        # misclassifying a full-output postprocess as a fitted HUD.
        self.assertIn("const auto* vertex=proof ? nullptr : pack.shaders->Find(digest,aot::Stage::Vertex)", source)
        self.assertIn("if(decoded.rect_list && pipeline.original_rect_list) {", source)
        self.assertIn("const auto* rect_vertex=vertex?vertex:pack.shaders->Find(digest,aot::Stage::Vertex)", source)
        self.assertIn("aot::OriginalRectFullscreenDepthProof(*rect_vertex)", source)
        self.assertIn("!xdk::MayCoverOriginalFullscreen(call) || IsVerifiedVertexOnlyDraw(call)", source)
        self.assertIn("if(resolved && xdk::MayCoverOriginalFullscreen(call)", source)
        self.assertNotIn("if(decoded.rect_list && pipeline.original_rect_list && vertex)", source)
        self.assertIn("aot::OriginalFullscreenVertexProof(*vertex)", source)
        self.assertIn("aot::OriginalFullscreenPixelProof(*pixel)", source)

    def test_standalone_input_tests_require_explicit_cpp_standard(self):
        # BUILD_WINDOWS configures native_port/tests as a separate CMake
        # project. It does not inherit the production CMAKE_CXX_STANDARD.
        # clang++ on Windows used its default C++14 for the new memory
        # range target, rejecting std::optional and std::bit_cast.
        cmake = (ROOT / "native_port/tests/CMakeLists.txt").read_text(encoding="utf-8")
        targets = re.findall(r"(?m)^\s*add_executable\(\s*(hulk_\w+)", cmake)
        self.assertGreaterEqual(len(targets), 12)
        for target in targets:
            with self.subTest(target=target):
                self.assertRegex(cmake, r"(?m)^\s*target_compile_features\(\s*" +
                                 re.escape(target) + r"\s+PRIVATE\s+cxx_std_(?:20|23|26)\s*\)")
        self.assertIn("target_compile_features(hulk_guest_memory_range_test PRIVATE cxx_std_20)", cmake)

    def test_every_eor_native_implementation_linked(self):
        cmake = TARGET.read_text(encoding="utf-8")
        sources = sorted((ROOT / "native_port" / "src").glob("eor_*.cpp"))
        self.assertGreaterEqual(len(sources), 40)
        target = cmake.partition("set(INCREDIBLEHULK_SOURCES")[2]
        target += cmake.partition("target_sources(incredible_hulk PRIVATE src/eor_diligent_mesh_buffers.cpp")[2]
        missing = [source.name for source in sources
                   if not re.search(r"\bsrc/" + re.escape(source.name) + r"\b", target)]
        self.assertEqual(missing, [], f"Native EoR source not linked into EXE: {missing}")

    def test_native_host_services_do_not_require_the_sdk(self):
        cmake = TARGET.read_text(encoding="utf-8")
        core = cmake.split("add_library(hulk_native_core STATIC", 1)[1].split("\n)", 1)[0]
        for source in ("eor_archive.cpp", "eor_frame_scheduler.cpp",
                       "native_pc_save_format.cpp", "native_pc_options_store.cpp",
                       "eor_fmod_catalog.cpp", "eor_native_lod.cpp"):
            self.assertIn("src/" + source, core)
            self.assertEqual(cmake.count("src/" + source), 1)
        self.assertLess(cmake.index("if(HULK_NATIVE_CORE_ONLY)"),
                        cmake.index("include(generated/rexglue.cmake)"))
        self.assertRegex(cmake, r"target_link_libraries\(incredible_hulk PRIVATE hulk_native_core(?:\s+hulk_eor_native_resources)?\)")
        for lib in ("hulk_eor_native_resources", "hulk_eor_native_gpu"):
            self.assertIn("target_link_libraries(incredible_hulk PRIVATE " + ("hulk_native_core " if lib.endswith("resources") else "") + lib, cmake)
        self.assertNotRegex(cmake, r"target_link_libraries\(hulk_native_core[^\n]*(?:rex::|native_x_renderer)")

    @staticmethod
    def regression_sources(workflow, variable):
        # Match the exact adjacent array and invocation, never another
        # test's arguments or a commented-out command.
        name = re.escape(variable)
        pattern = (rf"^[ \t]*\${name}[ \t]*=[ \t]*@\(([^)]*)\)[ \t]*\r?\n"
                   rf"[ \t]*(?:&[ \t]*cl\.exe|Invoke-HulkRegressionCl)[ \t]+@{name}[ \t]*\r?$")
        matches = re.findall(pattern, workflow, re.M)
        if len(matches) != 1:
            raise ValueError(f"Expected exactly one compile command for {variable}")
        return {token.strip()[1:-1] for token in matches[0].split(',')
                if re.fullmatch(r"'(?:native_port/src|ci)/[A-Za-z0-9_/]+\.cpp'", token.strip())}

    def test_regression_sources_reject_wrong_command_or_partial_path(self):
        fixture = ("  $args = @('/nologo', '/std:c++20',\n"
                   "            'native_port/src/example.cpp', 'ci/example_test.cpp')\n"
                   "  Invoke-HulkRegressionCl @args\n")
        expected = {'native_port/src/example.cpp', 'ci/example_test.cpp'}
        for source in (fixture, fixture.replace('Invoke-HulkRegressionCl', '& cl.exe'),
                       fixture.replace('\n', '\r\n')):
            self.assertEqual(self.regression_sources(source, 'args'), expected)
        for source in (fixture.replace(' @args\n', ' @other\n'), fixture + fixture,
                       fixture.replace('  Invoke-HulkRegressionCl @args',
                                       '  # Invoke-HulkRegressionCl @args'),
                       fixture.replace('  Invoke-HulkRegressionCl @args',
                                       "  $other = @('native_port/src/other.cpp')\n"
                                       '  Invoke-HulkRegressionCl @args')):
            with self.assertRaises(ValueError):
                self.regression_sources(source, 'args')
        self.assertNotIn('native_port/src/example.cpp', self.regression_sources(
            fixture.replace('native_port/src/example.cpp', 'native_port/src/example.cpp.bak'), 'args'))

    def test_private_build_model_adapter_links_its_dependents(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        model = self.regression_sources(workflow, "modelAssetsArgs")
        for source in (
            "native_port/src/eor_archive.cpp",
            "native_port/src/eor_model_resource.cpp",
            "native_port/src/eor_model_material_refs.cpp",
            "native_port/src/eor_model_surfaces.cpp",
            "native_port/src/eor_model_surface_materials.cpp",
            "native_port/src/eor_native_attributes.cpp",
            "native_port/src/eor_native_mesh_geometry.cpp",
            "native_port/src/eor_original_model_assets.cpp",
            "ci/eor_original_model_assets_test.cpp",
        ):
            self.assertIn(source, model,
                          f"Model adapter test cannot link original dependency: {source}")
        aot = self.regression_sources(workflow, "aotDrawArgs")
        for source in (
            "native_port/src/eor_native_frame.cpp",
            "native_port/src/eor_spirv_bank.cpp",
            "native_port/src/eor_xdk_draw_capture.cpp",
            "native_port/src/eor_verified_sampler_bindings.cpp",
            "native_port/src/eor_spirv_texture_bindings.cpp",
            "native_port/src/eor_aot_draw_bridge.cpp",
            "ci/eor_aot_draw_bridge_test.cpp",
        ):
            self.assertIn(source, aot,
                          f"AOT draw test cannot link dependency: {source}")

    def test_win32_vulkan_present_header_has_no_guest_dependency(self):
        root = ROOT / "native_port/src"
        seen = set()
        pending = [root / "eor_win32_vulkan_host.h"]
        while pending:
            path = pending.pop()
            if path in seen:
                continue
            seen.add(path)
            source = path.read_text(encoding="utf-8")
            for include in re.findall(r'(?m)^\s*#\s*include\s*"([^"]+)"', source):
                pending.append(path.parent / include)
        self.assertEqual({p.name for p in seen},
                         {"eor_win32_vulkan_host.h", "eor_native_present_contract.h"})
        frame = (root / "eor_native_frame.h").read_text(encoding="utf-8")
        self.assertIn('#include "eor_native_present_contract.h"', frame)
        self.assertNotIn("constexpr bool HasFullNativeCompositePixels(", frame)
        self.assertNotIn("struct Size {", frame)

    def test_host_vulkan_present_avoids_redundant_fullscreen_clear(self):
        host = (ROOT / "native_port" / "src" /
                "eor_diligent_host_output.cpp").read_text(encoding="utf-8")
        self.assertIn("HasFullNativeCompositePixels(", host)
        self.assertIn("desc.Width!=output.width || desc.Height!=output.height", host)
        self.assertIn("Blitter::Source::kColor,", host)
        self.assertIn("device_->Present();", host)
        self.assertRegex(host, r"SetRenderTargets\(0,nullptr,nullptr,\s*Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE\);")
        # Detachment is now a shared exception-safe lambda. Check its CALL
        # order, not the position of the lambda definition before the copy.
        self.assertLess(host.index("blitter_->Copy("), host.index("if(!detach())return false;"))
        self.assertLess(host.index("if(!detach())return false;"), host.index("device_->Present();"))
        self.assertIn("catch (...) {\n    detach();", host)
        self.assertNotIn("ClearRenderTarget(", host,
                         "Exact-size host copy must not pre-clear the full swapchain")

    def test_existing_vulkan_worker_owns_the_only_eor_present(self):
        host = (ROOT / "native_port/src/eor_diligent_host_output.cpp").read_text()
        api = (ROOT / "native_port/src/eor_diligent_host_output.h").read_text()
        blit = host.split("bool DiligentEorHostOutput::CompositeToBackbuffer(", 1)[1]
        blit = blit.split("bool DiligentEorHostOutput::CompositeAndPresent(", 1)[0]
        standalone = host.split("bool DiligentEorHostOutput::CompositeAndPresent(", 1)[1]
        standalone = standalone.split("NativeEorCompositeOutput BindNativeEorVulkanBackbuffer(", 1)[0]
        worker = host.split("NativeEorCompositeOutput BindNativeEorVulkanBackbuffer(", 1)[1]
        worker = worker.split("NativeEorCompositeOutput BindNativeEorVulkanPresentation(", 1)[0]
        self.assertIn("HasFullNativeCompositePixels(", blit)
        self.assertIn("blitter_->Copy(", blit)
        self.assertNotIn("device_->Present()", blit)
        self.assertNotIn("device_->Present()", worker)
        self.assertIn("host.CompositeToBackbuffer(", worker)
        self.assertIn("if(!CompositeToBackbuffer(source,dest,output))return false;", standalone)
        self.assertEqual(standalone.count("device_->Present();"), 1)
        self.assertIn("bool CompositeToBackbuffer(", api)
        self.assertIn("BindNativeEorVulkanBackbuffer(", api)
        # The pinned NativeX patch uses a separate worker decision:
        # kBackbufferReady -> existing worker FinishPresent, not another
        # EoR CompositeAndPresent.
        nx = (ROOT / "ci/patch_native_x_hulk_present_semantics.py").read_text()
        self.assertIn("HulkEorPresentResult::kBackbufferReady", nx)
        self.assertIn("FinishPresent();", nx)
        self.assertNotIn("CompositeAndPresent(", nx)

    def test_live_eor_draw_requires_original_frame_timeline(self):
        bridge = (ROOT / "native_port" / "src" /
                  "eor_aot_draw_bridge.cpp").read_text(encoding="utf-8")
        batch = bridge.split("std::vector<native::IndexedDraw> ValidateAotDrawBatch(", 1)[1].split("} // namespace", 1)[0]
        self.assertIn("value.draw.source_frame!=source_frame", batch)
        self.assertIn("value.draw.source_ordinal!=expected_draw_ordinal", batch)
        self.assertLess(batch.index("else if(value.draw.source_frame || value.draw.source_ordinal!=UINT32_MAX)"),
                        batch.index("Live original EoR Draw requires exact XDK frame timeline"))
        self.assertIn("if(!MatchesOriginalXdkDraw(original_draws[i],draws[i]))", batch)
        segment = bridge.split("std::vector<native::IndexedDraw> ValidateOriginalAotDrawSegment(", 1)[1].split("OriginalOpenAotRecorder::OriginalOpenAotRecorder(", 1)[0]
        self.assertIn("if(!source_frame)throw", segment)
        self.assertIn("return ValidateAotDrawBatch(source_frame,first_ordinal,original_draws,draws,bank,effects,reflection);", segment)
        replay = bridge.split("void ReplayAotScene(", 1)[1]
        for validation in ("ValidateOriginalAotDrawSegment(exact_original_timeline->sequence,0,",
                           "ValidateAotDrawBatch(0,0,{},draws,bank,effects,reflection)",
                           "xdk::ValidateOriginalCommandTimeline(source)"):
            self.assertLess(replay.index(validation),
                            replay.index("native::ReplayNativeScene(frame,commands,forward)"))
        begin = bridge.split("bool BeginScene(native::Size size,uint32_t samples) override {", 1)[1]
        begin = begin.split("void AbortScene()", 1)[0]
        self.assertLess(begin.index("target_.PreflightOriginalScene(draws_.first(first))"),
                        begin.index("return target_.BeginScene(size,samples);"))
        native_frame = (ROOT / "native_port/src/eor_native_frame.cpp").read_text()
        native_replay = native_frame.split("void ReplayNativeScene(", 1)[1]
        draw_validation = native_frame.split("void ValidateNativeIndexedDraws(", 1)[1].split("void ReplayNativeScene(", 1)[0]
        self.assertIn("for (const auto& draw : draws)", draw_validation)
        self.assertIn("throw std::invalid_argument", draw_validation)
        self.assertLess(native_replay.index("ValidateNativeSceneGeometry(frame)"), native_replay.index("scene.Begin()"))
        self.assertLess(native_replay.index("ValidateNativeIndexedDraws(draws)"), native_replay.index("scene.Begin()"))
        self.assertLess(native_replay.index("scene.Begin()"), native_replay.index("scene.Append(0,draws)"))
        submission = (ROOT / "native_port/src/eor_native_scene_submission.h").read_text()
        self.assertIn("backend_.BeginScene(frame_.world,frame_.samples)", submission)
        self.assertIn("if(first!=recorded_", submission)
        self.assertIn("if(recorded_!=expected_draws)", submission)
        self.assertNotIn("backend.PreflightOriginalScene(draws)", replay)

    def test_original_sampler_bijection_rejected_before_gpu_begin(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        self.assertIn("bool HasExactSourceSamplerBijection(", backend)
        function = backend.split("bool HasExactSourceSamplerBijection(", 1)[1]
        function = function.split("\n}", 1)[0]
        # The backend delegates to the shared allocation-free matcher.
        # Check its actual duplicate/identity guards, not the retired std::set.
        self.assertIn("ExactOriginalSamplerBijection(expected,resident,", function)
        self.assertIn("return value.identity;", function)
        sampler = (ROOT / "native_port/src/eor_verified_sampler_bindings.h").read_text(encoding="utf-8")
        matcher = sampler.split("bool ExactOriginalSamplerBijection(", 1)[1].split("\n}", 1)[0]
        self.assertIn("expected.size()!=resident.size()", matcher)
        self.assertIn("expected.size()>kMaxOriginalEorSamplers", matcher)
        self.assertIn("slot==identity(resident[i])", matcher)
        self.assertIn("if(unique!=resident.size())return false;", matcher)
        self.assertIn("if(unique==resident.size() || matched[unique])return false;", matcher)
        self.assertIn("matched.set(unique);", matcher)
        self.assertIn("return matched.count()==resident.size();", matcher)
        self.assertIn("bool operator==(const VerifiedEorSampler&) const = default;", sampler)
        preflight = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1]
        preflight = preflight.split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        self.assertIn("HasExactSourceSamplerBijection(", preflight)
        self.assertLess(preflight.index("HasExactSourceSamplerBijection("),
                        preflight.index("CreateOriginalVulkanPipeline("))
        bind = backend.split("bool DiligentEorDirectBackend::BindOriginalSamplers(", 1)[1]
        bind = bind.split("bool DiligentEorDirectBackend::DrawIndexed(", 1)[0]
        self.assertIn("HasExactSourceSamplerBijection(expected,textures)", bind)

    def test_original_material_owners_are_indexed_for_live_vulkan_draws(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        state = (ROOT / "native_port/src/eor_diligent_backend_state.h").read_text(encoding="utf-8")
        constructor = state.split("struct DiligentEorDirectBackend::State {", 1)[1]
        self.assertIn("material_lookup.emplace(key,&original)", constructor)
        self.assertIn("std::map<MaterialKey,const NativeEorPassResources*> material_lookup", constructor)
        preflight = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1]
        preflight = preflight.split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        self.assertIn("s.material_lookup.find(", preflight)
        self.assertIn("s.material_lookup.find(key)", preflight)
        self.assertNotIn("for(const auto& material:s.passes)", preflight)
        bind_surface = backend.split("bool DiligentEorDirectBackend::BindOriginalSurface(", 1)[1]
        bind_surface = bind_surface.split("bool DiligentEorDirectBackend::BindOriginalEffect(", 1)[0]
        self.assertIn("s.material_lookup.lower_bound(", bind_surface)
        self.assertIn("std::get<0>(item->first)!=model", bind_surface)
        self.assertIn("std::get<1>(item->first)!=ordinal", bind_surface)
        bind_effect = backend.split("bool DiligentEorDirectBackend::BindOriginalEffect(", 1)[1]
        bind_effect = bind_effect.split("bool DiligentEorDirectBackend::BindOriginalConstants(", 1)[0]
        self.assertIn("s.material_lookup.find(", bind_effect)
        self.assertIn("s.selected=item->second;", bind_effect)

    def test_live_draw_accepts_multiple_attributes_per_original_vertex_stream(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        draw = backend.split("bool DiligentEorDirectBackend::DrawIndexed(", 1)[1]
        draw = draw.split("bool DiligentEorDirectBackend::ResolveScene(", 1)[0]
        helper = backend.split("uint32_t SourceVertexSlotMask(", 1)[1]
        helper = helper.split("\n}", 1)[0]
        self.assertNotIn("slots.size()!=layout.size()", draw,
                         "Layout elements are attributes, not distinct GPU streams")
        self.assertIn("SourceVertexSlotMask(layout,slots)", draw)
        self.assertIn("HasVerifiedHostAttributeLayout(layout)", helper)
        self.assertIn("element.BufferSlot>=slots.size() || !slots[element.BufferSlot]", helper)
        self.assertIn("mask |= 1u << element.BufferSlot", helper)
        self.assertIn("if(!(used_slots & (1u << i)))continue", draw)
        self.assertIn("SetVertexBuffers(0,binding_count", draw)
        # The constructor and preflight must agree with live DrawIndexed:
        # one source-proven GPU buffer can supply multiple vertex attributes.
        constructor = backend.split("DiligentEorDirectBackend::DiligentEorDirectBackend(", 1)[1]
        constructor = constructor.split("DiligentEorDirectBackend::~DiligentEorDirectBackend(", 1)[0]
        self.assertNotIn("(used_slots & (1u << v.BufferSlot))", constructor)
        validator = backend.split("static void ValidateSourceOriginalMaterialPass(", 1)[1]
        validator = validator.split("DiligentEorDirectBackend::DiligentEorDirectBackend(", 1)[0]
        self.assertIn("ValidateSourceOriginalMaterialPass(owner,bank,effects,frame,formats,state_->original_image_reflection)", constructor)
        self.assertIn("ValidateSourceOriginalMaterialPass(pass,s.bank,s.effects,s.frame,s.format,s.original_image_reflection)", backend)
        self.assertIn("OriginalImageReflectionCache& image_cache", validator)
        self.assertIn("else if(!HasVerifiedHostAttributeLayout(pass.exact_host_input_layout))", validator)
        self.assertIn("!SourceRuntimeSlotMask(pass.exact_host_input_layout,symbolic)", validator)
        preflight = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1]
        preflight = preflight.split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        self.assertRegex(preflight, r"if\(!\(is_font \?\s*SourceFontSlotMask\([^)]+\)\s*:\s*runtime \?\s*SourceRuntimeSlotMask\([^)]+\)\s*:\s*SourceVertexSlotMask\([^)]+\)\) \|\|\s*!s\.meshes\.IndexWindowInRange\(")
        self.assertNotIn("mesh->second.host_vertex_slots.size()!=", preflight)


    def test_native_original_host_layout_is_checked_before_pipeline_preparation(self):
        backend = (ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        validator = (ROOT / "native_port/src/eor_host_vertex_layout.h").read_text()
        self.assertIn('#include "eor_host_vertex_layout.h"', backend)
        self.assertIn("bool HasVerifiedHostAttributeLayout(", backend)
        self.assertIn("ValidateHostVertexLayout(", backend)
        self.assertIn("occupied[slot] & byte_mask", validator)
        self.assertIn("offset > width || offset % 4u || size > width - offset", validator)
        self.assertIn("highest_end[slot] != (slot == 0 ? 12u : 16u)", validator)
        self.assertIn("slot == 0 && (attribute.components != 3 || offset != 0)", validator)
        preflight = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1]
        preflight = preflight.split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        self.assertRegex(preflight, r"if\(!\(is_font \?\s*SourceFontSlotMask\([^)]+\)\s*:\s*runtime \?\s*SourceRuntimeSlotMask\([^)]+\)\s*:\s*SourceVertexSlotMask\([^)]+\)\) \|\|\s*!s\.meshes\.IndexWindowInRange\(")
        draw = backend.split("bool DiligentEorDirectBackend::DrawIndexed(", 1)[1]
        self.assertIn("SourceVertexSlotMask(layout,slots)", draw)
        uploaded = (ROOT / "ci/eor_native_mesh_upload_test.cpp").read_text()
        self.assertIn("ValidateHostVertexLayout(", uploaded)

    def test_runtime_uint_vertex_storage_matches_upload_preflight_and_draw(self):
        backend = (ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        mask = backend.split("uint32_t SourceRuntimeSlotMask(", 1)[1].split("\n}", 1)[0]
        self.assertIn("e.ValueType==Diligent::VT_UINT32", mask)
        self.assertIn("e.InputIndex==1u || e.InputIndex==2u || e.InputIndex==9u", mask)
        storage = (ROOT / "native_port/src/eor_host_vertex_layout.h").read_text()
        self.assertIn("if(location==9u)return 4u;", storage)
        self.assertIn("if(location==1u || location==2u)return 3u;", storage)
        self.assertIn("return location==9u?UINT32_MAX:3u;", storage)
        self.assertRegex(backend, r"const auto storage=OriginalVertexStorageKind\(e.BufferSlot,e.InputIndex,\s*e.ValueType==Diligent::VT_UINT32,true,false\);")
        self.assertIn("if(storage==4u) {", backend)
        self.assertIn("UploadDecodedIntegerAttributes(cpu.integer_attributes[i])", backend)
        self.assertIn("UploadRuntimeDecodedAttributes(cpu.attributes[i])", backend)
        producer=(ROOT / "native_port/src/eor_live_material_producer.h").read_text()
        self.assertIn("model::DecodeRuntimeAttributeBytes(it->second.view", producer)
        decoder=(ROOT / "native_port/src/eor_native_attributes.cpp").read_text()
        self.assertIn("DecodeAttributeBytes(source,stride,vertex_count,layout,false)", decoder)
        self.assertIn("DecodeAttributeBytes(source,stride,vertex_count,layout,true)", decoder)
        self.assertIn("OriginalVertexFloatFinite(std::bit_cast<uint32_t>(lane))", producer)
        upload=(ROOT / "native_port/src/eor_diligent_mesh_buffers.cpp").read_text()
        finite=upload.split("DiligentMeshUploadBackend::UploadDecodedAttributes(",1)[1].split("\n}",1)[0]
        self.assertIn("if(!std::isfinite(value))return 0;",finite)
        preflight = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1].split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        self.assertRegex(preflight, r"OriginalVertexStorageKind\(slot,element.InputIndex,\s*element.ValueType==Diligent::VT_UINT32,runtime,is_font\)")
        self.assertIn("s.meshes.KindOf(mesh->second.host_vertex_slots[slot])!=kind", preflight)
        self.assertLess(preflight.index("OriginalVertexStorageKind("), preflight.index("CreateOriginalVulkanPipeline("))
        draw = backend.split("bool DiligentEorDirectBackend::DrawIndexed(", 1)[1].split("bool DiligentEorDirectBackend::ResolveScene(", 1)[0]
        self.assertRegex(draw, r"OriginalVertexStorageKind\(i,e.InputIndex,\s*e.ValueType==Diligent::VT_UINT32,runtime,is_font\)")
        self.assertIn("if(expected==UINT32_MAX || expected!=kind)return false;", draw)
        self.assertLess(draw.index("OriginalVertexStorageKind("), draw.index("SetVertexBuffers("))
        regression = (ROOT / "ci/eor_runtime_vertex_compaction_test.cpp").read_text()
        self.assertIn("OriginalVertexStorageKind(1,1,true,runtime,false)==3", regression)
        self.assertIn("OriginalVertexStorageKind(2,2,true,runtime,false)==3", regression)
        self.assertIn("OriginalVertexStorageKind(3,9,true,runtime,false)==4", regression)

    def test_failed_shader_pair_skips_unusable_heavy_capture(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        capture=hook.split("void CapturePpcDraw(",1)[1].split("void CapturePpcCommand(",1)[0]
        # A previous failed Draw must not hide later authentic shader
        # identities. It must stop expensive register/VB copies unless
        # explicit mesh research is enabled.
        self.assertLess(capture.index("g_original_texture_owners.Remember"),
                        capture.index("ObserveBoundShaderIdentity("))
        self.assertLess(capture.index("ObserveBoundShaderIdentity("),
                        capture.index("g_frame_shader_complete.exchange("))
        # The cheap rejected-frame vertex-only path must still authenticate
        # the source VS. The heavy replay gate remains after authentication.
        self.assertIn("CaptureUsaShaderObjects(ctx.r3.u32,ReadGuest,guest_base)",capture)
        self.assertIn("if(objects && objects->vertex)identity_only=objects;",capture)
        self.assertIn("if(!identity_only)",capture)
        self.assertIn("ObserveBoundShaderIdentity(draw,identity_only->vertex,identity_only->pixel",capture)
        self.assertLess(capture.index("ObserveBoundShaderIdentity("),
                        capture.index("const bool capture_heavy="))
        gate=capture.split("const bool verified_draw_program=",1)[1].split(";",1)[0]
        self.assertIn("draw.observed_vs_matrices",gate)
        self.assertIn("HasOriginalDrawProgram(draw)",gate)
        raw=(ROOT / "native_port/src/eor_xdk_draw_capture.h").read_text()
        programs=raw.split("bool HasOriginalDrawProgram(",1)[1].split("\n}",1)[0]
        for field in ("observed_live_vertex_shader_header","observed_live_pixel_shader_header",
                      "observed_live_eor_effect_pass"):
            self.assertIn("draw."+field,programs)
        self.assertIn("IsVerifiedVertexOnlyDraw(draw)",programs)
        self.assertRegex(capture,r"capture_heavy=diagnostic_mesh\s*\|\|\s*\(replay && verified_draw_program &&")
        self.assertIn("g_frame_shader_complete.load(std::memory_order_relaxed)",capture)
        self.assertIn("replay && capture_heavy && verified_draw_program",capture)
        worker=hook.split("native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(",1)[1]
        self.assertLess(worker.index("RecordObservedOriginalAotPairDemand(*source_snapshot)"),
                        worker.index("!std::all_of(source_snapshot->calls.begin()"))
        self.assertLess(worker.index("!std::all_of(source_snapshot->calls.begin()"),
                        worker.index("owner_catalog->accepts_live_source(*source_snapshot"))
        self.assertLess(capture.index("if(capture_heavy && draw.observed_vs_matrices)"),
                        capture.index("CaptureUsaAllShaderRegisters("))
        self.assertIn("const bool diagnostic_mesh=!replay",capture)
        self.assertIn("g_collector.Record(std::move(draw))",capture)
        self.assertIn("g_frame_shader_complete=true;",hook.split("void EndPpcHook(",1)[1])

    def test_original_font_payload_not_gated_by_full_mesh_capture(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        capture=hook.split("void CapturePpcDraw(",1)[1].split("void CapturePpcCommand(",1)[0]
        inline=capture.split("if(kind==Kind::EndVertices && draw.observed_vs_matrices &&",1)[1]
        self.assertIn("(!replay || diagnostic_mesh || replay_geometry)",inline)
        branch=inline.split("if(kind!=Kind::EndVertices && (diagnostic_mesh || replay_geometry)",1)[0]
        self.assertIn("CaptureUsaInlineGlyphs(",branch)
        self.assertEqual(capture.count("CaptureUsaInlineGlyphs("),1)
        self.assertLess(capture.index("CaptureUsaInlineGlyphs("),capture.index("HasRequiredReplaySnapshot(draw)"))
        # The generic immediate stream recovery must be reachable even
        # when the optional EFont parent is stale. A real wrapper entry
        # only defers the parent gate; it never waives final admission.
        self.assertIn("!may_recover_inline_owner && !OriginalGeometryWrapperHasValidParent(draw)",capture)
        self.assertIn("ProvenUsaXdkDirectBlCaller(draw.function,draw.lr)==0x82676328u",capture)
        self.assertIn("!draw.inline_glyphs || !OriginalGeometryWrapperHasValidParent(draw)",branch)
        self.assertIn("draw.original_font_fetch && ui::ResolveUsaInlineFontLayout(draw)",branch)
        self.assertIn("!specialized_font_ready",branch)
        self.assertIn("draw.inline_glyphs.reset();",branch)
        self.assertLess(branch.index("CaptureUsaInlineRuntimeVertices("),
                        branch.index("draw.original_engine_shader_method.reset()"))
        self.assertIn("!OriginalGeometryWrapperHasValidParent(draw) || !HasRequiredReplaySnapshot(draw)",capture)

    def test_runtime_scalar_draw_reuses_only_its_own_descriptor_binding(self):
        host=(ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        block=host.split("// A runtime material is already owned exclusively",1)[1].split("uint16_t bound=0;",1)[0]
        self.assertIn("material->pipeline.original_runtime_frame!=item.draw.source_frame",block)
        self.assertIn("material->original_surface_ordinal!=item.draw.source_ordinal",block)
        self.assertIn("s.runtime_uploads.contains({item.draw.source_frame,item.draw.source_ordinal})",block)
        self.assertIn("if(!prepared.variant)binding=s.material_bindings.at(key);",block)
        self.assertIn("} else {\n        binding.Release();\n        pipeline->CreateShaderResourceBinding(&binding,true);",block)
        self.assertIn("if(!binding)return false;",block)

    def test_mrt_retains_compatible_physical_binding_without_skipping_draws(self):
        host=(ROOT / "native_port/src/eor_diligent_scene_targets.cpp").read_text()
        backend=(ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        bind=host.split("bool DiligentSceneTargets::BindOriginalDrawColorTargets(",1)[1].split("bool DiligentSceneTargets::RestoreOriginalDrawColorTargets(",1)[0]
        self.assertIn("state_->physical_mrt_owners!=plan->owners",bind)
        self.assertLess(bind.index("pipeline.DSVFormat"),bind.index("state_->physical_mrt_count!=plan->count"))
        restore=host.split("bool DiligentSceneTargets::RestoreOriginalDrawColorTargets(",1)[1].split("bool DiligentSceneTargets::EnsureOriginalSingleDrawTarget(",1)[0]
        self.assertNotIn("BindOriginalAttachments()",restore)
        clear=host.split("bool DiligentSceneTargets::ClearVerifiedOriginalXdk(",1)[1]
        self.assertIn("if(!EnsureOriginalSingleDrawTarget())return false;",clear)
        self.assertIn("else if(!s.scene.EnsureOriginalSingleDrawTarget())return false;",backend)
        self.assertIn("s.context->DrawIndexed(command);",backend)

    def test_native_pipeline_samples_use_graph_for_cached_and_new_pso(self):
        root = ROOT / "native_port/src"
        producer = (root / "eor_live_material_producer.h").read_text()
        backend = (root / "eor_diligent_aot_backend.cpp").read_text()
        pipeline = (root / "eor_diligent_original_pipeline.cpp").read_text()
        self.assertIn("PlanOriginalNativePipelineSamples(format.original_graph,*call.observed_vs_matrices,*count)", producer)
        self.assertIn("xdk::IsOriginalRuntimeRectDraw(call),*native_samples", producer)
        font = backend.split("DiligentEorDirectBackend::StageVerifiedOriginalFontDraw(", 1)[1]
        self.assertLess(font.index("PlanOriginalNativePipelineSamples"), font.index("CreateOriginalVulkanPipeline"))
        batch = backend.split("DiligentEorDirectBackend::PreflightOriginalDrawBatch(", 1)[1]
        self.assertLess(batch.index("PlanOriginalNativePipelineSamples"), batch.index("if(!same_attachments || !MatchesOriginalXdkGraphicsState"))
        self.assertIn("attachments.SmplDesc.Count==pass.exact_render_state.SmplDesc.Count", batch)
        self.assertIn("live_state,attachments,pass.original_rect_list,*native_samples", batch)
        self.assertIn("xdk::OriginalPipelineSamples(source,native_samples)", pipeline)

    def test_original_vertex_only_pipeline_preserves_null_pixel_semantics(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        modules=(ROOT / "native_port/src/eor_diligent_spirv_shaders.cpp").read_text()
        pipeline=(ROOT / "native_port/src/eor_diligent_original_pipeline.cpp").read_text()
        self.assertIn("CaptureUsaPixelStageKind",bridge)
        self.assertIn("vertex_only_depth_stencil={}",bridge)
        self.assertIn("unresolved={}",bridge)
        self.assertIn("COLOR_MASK_NONE",modules)
        self.assertIn("CreateOrReuseOriginalGraphicsPipeline(vertex,nullptr",pipeline)
        self.assertIn("ResolveOriginalLiveXdkShaderSource(identities,witness",pipeline)
        self.assertIn("IsOriginalVertexOnlyStage(xdk::ClassifyOriginalPixelStage",pipeline)
        self.assertIn("(!ds.DepthEnable && ds.DepthWriteEnable)",modules)
        raw=(ROOT / "native_port/src/eor_xdk_draw_capture.h").read_text()
        self.assertIn("MatchesOriginalVertexOnlyFixedState",raw)
        self.assertIn("==draw.original_pixel_stage",raw)
        producer=(ROOT / "native_port/src/eor_live_material_producer.h").read_text()
        backend=(ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        replay=(ROOT / "native_port/src/eor_aot_draw_bridge.cpp").read_text()
        self.assertIn("ProduceOriginalVertexOnlyMaterial(call,frame.sequence,ordinal",bridge)
        self.assertIn("DecodeOriginalRuntimeGeometry(call,analysis.interface)",producer)
        vertex_only=producer.split("ProduceOriginalVertexOnlyMaterial(",1)[1].split("ProduceOriginalRuntimeMaterial(",1)[0]
        self.assertIn("!xdk::DecodeOriginalRuntimeInlineVertices(call) &&",vertex_only)
        self.assertIn("DecodeOriginalRuntimeGeometry(call,analysis.interface)",vertex_only)
        self.assertIn("result.draw.original_vertex_only=bool(pass.original_vertex_only)",backend)
        self.assertIn("packed.ps_abi=d.original_vertex_only ? FloatRegisterAbi::Unused",backend)
        self.assertIn("target_.BindOriginalVertexOnlyProgram(",replay)
        self.assertIn("target_.DrawIndexed(draw)",replay)

    def test_built_in_eor_claims_before_archive_and_target_work(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        worker=hook.split("native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(",1)[1]
        self.assertLess(worker.index("ClaimLatestIndependentIfSequence(source_sequence)"),
                        worker.index("RecordObservedOriginalAotPairDemand(*source_snapshot)"))
        self.assertIn("BuildAutomaticOriginalOwnerCatalogForFrame(host,source_snapshot)",worker)
        self.assertIn("source_sequence,independent_claimed",worker)
        self.assertIn("owner_catalog->accepts_live_source(*source_snapshot",worker)
        mixed=hook.split("HulkEorPresentResult ReplayVerifiedMixedOriginalFrame(",1)[1]
        self.assertIn("if(!independent_claimed)",mixed)
        self.assertLess(mixed.index("owner->gpu->CanReplayOriginalXdkTimeline(*snapshot)"),
                        mixed.index("aot::ReplayAotScene("))

    def test_asset_locator_is_a_native_host_service(self):
        locator=(ROOT / "native_port/src/assets_locator.cpp").read_text()
        header=(ROOT / "native_port/src/assets_locator.h").read_text()
        cmake=(ROOT / "native_port/CMakeLists.txt").read_text()
        core=cmake.split("add_library(hulk_native_core STATIC",1)[1].split(")",1)[0]
        for code in (locator,header):
            self.assertNotIn("#include <rex/",code)
            self.assertNotIn("rex::",code)
        self.assertIn("src/assets_locator.cpp",core)
        self.assertIn("GetModuleFileNameW",locator)
        self.assertIn("GetOpenFileNameW",locator)
        self.assertIn("BCryptFinishHash",locator)
        self.assertIn("config::SaveGameDataRoot",locator)
        self.assertIn("if (ContainsXex(candidate))",locator)

    def test_exclusive_startup_guard_precedes_runtime_and_preserves_config(self):
        app=(ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        finalize=app.split("OnFinalizePaths(",1)[1].split("void OnPostLoadXexImage()",1)[0]
        self.assertNotIn('std::getenv("HULK_EXPERIMENTAL_EXCLUSIVE_VULKAN")',finalize)
        self.assertIn('SetFlagByName("hulk_eor_exclusive_vulkan","true")',finalize)
        self.assertIn('SetFlagByName("native_x_renderer","false")',finalize)
        self.assertLess(finalize.index('SetFlagByName("hulk_eor_exclusive_vulkan","true")'),
                        finalize.index("LocateOrSelectGameData("))
        self.assertNotIn("SaveLiveOption",finalize)
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        drain=bridge.split("void Drain() noexcept",1)[1].split("bool presented_",1)[0]
        for reason in ("no original XDK Draw calls", "incomplete original XDK command timeline",
                       "original target contract incomplete", "incomplete original GPU source"):
            self.assertIn(reason,drain)

    def test_native_present_skips_cumulative_callsite_research_by_default(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        producer=hook.split("void FinishOriginalPresent() {",1)[1].split("bool InstallOriginalShaderCaptureIndex(",1)[0]
        self.assertIn("REXCVAR_DEFINE_BOOL(hulk_eor_xdk_callsite_ledger, false",hook)
        self.assertIn("const bool callsite_ledger=!REXCVAR_GET(hulk_eor_vulkan_replay) ||",producer)
        self.assertIn("REXCVAR_GET(hulk_eor_xdk_callsite_ledger);",producer)
        self.assertIn("if(callsite_ledger)g_callsite_evidence.Observe(frame);",producer)
        self.assertIn("if(callsite_ledger && (frame.sequence<=5 || frame.sequence%600==0))",producer)
        self.assertIn("const auto sample = callsite_ledger ? std::find_if",producer)
        self.assertEqual(producer.count("ValidateOriginalCommandTimeline(frame)"),1)
        self.assertIn("complete_timeline=coverage.complete_xdk_timeline=",producer)
        self.assertIn("g_original_source_coverage=coverage;",producer)
        self.assertLess(producer.index("ValidateOriginalCommandTimeline(frame)"),
                        producer.index("g_frames_for_native.Publish(std::move(frame))"))
        drain=hook.split("void Drain() noexcept",1)[1].split("bool presented_",1)[0]
        self.assertIn("!ValidateOriginalCommandTimeline(*frame)",drain)

    def test_source_shader_demand_survives_mailbox_overwrite(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        producer=hook.split("void FinishOriginalPresent() {",1)[1].split("bool InstallOriginalShaderCaptureIndex(",1)[0]
        self.assertLess(producer.index("RecordObservedOriginalAotPairDemand(frame)"),
                        producer.index("g_frames_for_native.Publish(std::move(frame))"))
        demand=hook.split("void RecordObservedOriginalAotPairDemand(const Frame& snapshot) noexcept {",1)[1].split("bool AdoptNewPrivateOriginalSpirvIfSafe",1)[0]
        self.assertNotIn("snapshot.dropped || snapshot.dropped_commands",demand)
        self.assertIn("catalog->HasPair(effect.effect_hash,effect.pass_index,*vs,*ps)",demand)
        self.assertIn("!shaders->Find(*vs,aot::Stage::Vertex)",demand)
        self.assertIn("!shaders->Find(*ps,aot::Stage::Pixel)",demand)
        self.assertIn("requested.assign(g_original_shader_aot_requests.begin(),g_original_shader_aot_requests.end());",demand)
        self.assertIn("std::binary_search(requested.begin(),requested.end(),key)",demand)
        pair=demand.split("const auto& effect=*draw.observed_live_eor_effect_pass;",1)[1]
        self.assertLess(pair.index("if(already_requested({effect.effect_hash,effect.pass_index}))continue;"),
                        pair.index("ResolveOriginalLiveXdkShaderSource("))
        self.assertLess(pair.index("catalog->HasPair("),pair.index("observed.emplace("))
        self.assertLess(demand.index("private_file.flush();"),
                        demand.index("g_original_shader_aot_requests.insert(item);"))
        self.assertIn("if(!private_file)return;",demand.split("private_file.flush();",1)[1])
        self.assertIn("g_original_shader_aot_demand_path!=demand_path",demand)
        drain=hook.split("void Drain() noexcept",1)[1].split("bool presented_",1)[0]
        self.assertIn("if(latest->dropped || latest->dropped_commands)",drain)
        self.assertIn("!ValidateOriginalCommandTimeline(*frame)",drain)

    def test_exclusive_window_feeds_incremental_shaders_before_replay(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        drain=hook.split("void Drain() noexcept",1)[1].split("bool presented_",1)[0]
        order=("ClaimLatestIndependentIfSequence", "RecordObservedOriginalAotPairDemand(*frame)",
               "AdoptNewPrivateOriginalSpirvIfSafe(frame->sequence,host->Context())",
               "current=g_offline_shader_pack", "owner.reset()", "resources->shaders.Clear()",
               "resources->pack=*current", "owner->Prepare(*frame", "native_executor->Submit(")
        positions=[drain.index(step) for step in order]
        self.assertEqual(positions,sorted(positions))
        startup=hook.split("bool StartExclusiveEorFrames(",1)[1].split("void StopExclusiveEorFrames",1)[0]
        self.assertIn("!g_original_effect_capture_catalog",startup)
        self.assertNotIn("!g_offline_shader_pack",startup)

    def test_live_game_uses_native_frame_executor_without_second_present(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        cmake=(ROOT / "native_port/CMakeLists.txt").read_text()
        executor=(ROOT / "native_port/src/eor_native_frame_executor.cpp").read_text()
        self.assertIn("target_sources(hulk_eor_native_gpu PRIVATE src/eor_native_frame_executor.cpp)",cmake)
        self.assertIn("target_link_libraries(incredible_hulk PRIVATE hulk_eor_native_gpu",cmake)
        self.assertIn("hulk_add_eor_native_gpu_target()",cmake)
        self.assertIn("native_executor=std::make_unique<gpu::EorNativeFrameExecutor>(",hook)
        self.assertIn("if(!owned->SameWorkerHandles())return Result::kNotReady;",hook)
        self.assertIn("owner_swapchain==worker_host.swap_chain()",hook)
        self.assertIn("owned->native_executor->Submit(",hook)
        mixed=hook.split("HulkEorPresentResult ReplayVerifiedMixedOriginalFrame(",1)[1]
        self.assertLess(mixed.index("PrepareOriginalMixedDraws(*snapshot,*owner,pack)"),
                        mixed.index("owner->execute_original_frame("))
        self.assertLess(mixed.index("owner->execute_original_frame("),
                        mixed.index("aot::ReplayAotScene("))
        self.assertIn("*snapshot,prepared.ordered,prepared.world",mixed)
        self.assertIn("state_->host && !state_->host->ResizeToClient()",executor)
        self.assertNotIn("->Present(",executor)
        self.assertLess(executor.index("state_->pending.Reserve(source.sequence,retained)"),
                        executor.index("aot::ReplayAotScene(frame,draws"))
        
    def test_original_archive_graphics_indices_include_real_texstreams(self):
        index = (ROOT / "native_port/src/eor_usa_index.cpp").read_text()
        texture = (ROOT / "native_port/src/eor_original_texture_usa.cpp").read_text()
        worker = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn("Index::LoadPinnedUsaGraphicsArchive", index)
        self.assertIn('find("TexStreams")', index)
        self.assertIn("size()!=5836u", index)
        self.assertIn("Index::LoadPinnedUsaGraphicsArchive(index)", texture)
        source = (ROOT / "native_port/src/eor_native_archive_source.cpp").read_text()
        self.assertIn("FindGraphicsArchivesWithIndex(root,Index::LoadPinnedUsaGraphicsArchive)", source)
        self.assertEqual(worker.count("FindGraphicsArchives(root)"), 2)
        self.assertNotIn("FindAutomaticArchives(", worker)
        layout = (ROOT / "native_port/src/eor_original_archive_layout.h").read_text()
        self.assertIn('OriginalArchiveLocations(root)', layout)
        self.assertIn('const auto& index=location.index;', layout)
        self.assertIn('"index(2).ind"', layout)
        self.assertIn('add(root/name,base)', layout)
        streams = layout.split("inline std::filesystem::path OriginalTextureStreamArchive(", 1)[1].split("inline std::filesystem::path OriginalWaveArchive(", 1)[0]
        for name in ("TEXSTREAMS.ARC", "TEXSTREAM.ARC", "TexStreams.arc", "TEXSTREA.ARC"):
            self.assertIn('"' + name + '"', streams)
        self.assertIn("location.directory/name", streams)
        self.assertIn("IsArchiveFile(candidate)", streams)
        find = layout.split("std::optional<GraphicsArchivePaths> FindGraphicsArchivesWithIndex(", 1)[1].split("inline std::filesystem::path OriginalWaveArchive(", 1)[0]
        self.assertIn("OriginalTextureStreamArchive(location)", find)
        self.assertIn("ArchiveCoversIndexedGroup", find)
        self.assertLess(find.index("load_index(index)"),
                        find.index("if(!streams.empty())return candidate;"))
        self.assertLess(find.index("if(!streams.empty())return candidate;"),
                        find.index("return resident_only;"))
        self.assertIn('OpenPinnedUsa(paths.index,paths.textures,paths.streams)', worker)

    def test_portable_eor_pack_root_shared_between_app_and_worker(self):
        header = (ROOT / "native_port/src/eor_source_pack_paths.h").read_text()
        app = (ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        worker = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn('HULK_EOR_SOURCE_BANK_DIR', header)
        self.assertIn('config_dir/"eor_offline"', header)
        self.assertLess(header.index("if(HasCompletePack(root))"), header.index('if(!root.empty() && HasEither'))
        self.assertIn("eor_source_pack_root_=offline;", app)
        self.assertIn("eor_source_pack_root_);", app)
        self.assertIn("source_root.empty() ?", worker)
        self.assertIn("PairCount()!=2597u", app)
        self.assertIn("PairCount()!=2597u", bridge)
        self.assertIn("loader rejected source bank", bridge)

    def test_live_draw_vertex_slot_count_cannot_overrun_host_arrays(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        # The native Draw path uses fixed 16-entry buffer/offset arrays.
        # DILIGENT_MAX_LAYOUT_ELEMENTS is not necessarily 16.
        self.assertIn("std::array<Diligent::IBuffer*,16> buffers{}", backend)
        self.assertIn("std::array<Diligent::Uint64,16> offsets{}", backend)
        self.assertRegex(
            backend,
            r"slots\.size\(\)>16",
        )


    def test_active_vulkan_scene_preflight_is_nondestructive(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        initial = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1].split("bool DiligentEorDirectBackend::AppendOriginalScenePreflight(", 1)[0]
        append = backend.split("bool DiligentEorDirectBackend::AppendOriginalScenePreflight(", 1)[1].split("bool DiligentEorDirectBackend::PreflightOriginalDrawBatch(", 1)[0]
        self.assertIn("return PreflightOriginalDrawBatch(draws,0u,0u,false);", initial)
        self.assertIn("return PreflightOriginalDrawBatch(draws,frame,first,true);", append)
        prepare = backend.split("bool DiligentEorDirectBackend::PreflightOriginalDrawBatch(", 1)[1]
        prepare = prepare.split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        initial_guard = "if(s.scene_open || first || frame)return false;"
        self.assertLess(prepare.index(initial_guard), prepare.index("s.frame_preflight_ready=false;"))
        self.assertLess(prepare.index(initial_guard), prepare.index("s.packed_constants.clear();"))
        continuation = prepare.split("if(append) {", 1)[1].split("} else {", 1)[0]
        self.assertIn("if(!s.scene_open || s.finished || s.source_resolve_recorded ||", continuation)
        self.assertIn("!frame || frame!=s.prepared_frame || first!=s.packed_constants.size() ||", continuation)
        self.assertIn("first!=s.recorded_draws)return false;", continuation)
        self.assertNotIn("s.packed_constants.clear()", continuation)
        self.assertNotIn("s.frame_preflight_ready=false", continuation)

    def test_indexed_source_windows_do_not_assume_triangle_aligned_start(self):
        # D3D triangle-list index COUNT must be divisible by three, not the
        # offset within a verified shared GPU index buffer.
        geometry = (ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        upload = (ROOT / "native_port/src/eor_diligent_mesh_buffers.cpp").read_text()
        self.assertIn("src.index_count % 3u", geometry)
        self.assertNotIn("src.first_index % 3u", geometry)
        self.assertNotIn("host_first%3", geometry)
        window = upload.split("DiligentMeshUploadBackend::IndexWindowInRange(", 1)[1]
        self.assertRegex(window, r"group\s*=\s*point_list\s*\?\s*1u\s*:\s*line_list\s*\?\s*2u\s*:\s*3u")
        self.assertRegex(window, r"count\s*%\s*group")
        self.assertNotRegex(window, r"first\s*%\s*(?:3u?|group)\b")
        self.assertIn("count>indices.size()-first", window)
        self.assertIn("!expected.index_buffer || !observed.index_buffer", geometry)
        cpp = (ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("offset.first_index=1;", cpp)
        self.assertIn("later.calls[0].gpr[3]=121u;", cpp)
        self.assertIn("invalidIbWitness[0].original_resources.index_buffer=0;", cpp)

    def test_native_draw_binding_is_single_use_even_on_failure(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        draw = backend.split("bool DiligentEorDirectBackend::DrawIndexed(", 1)[1]
        draw = draw.split("bool DiligentEorDirectBackend::ResolveScene(", 1)[0]
        self.assertRegex(draw, r"const bool source_bindings_ready\s*=\s*"
                         r"s\.constants_ready\s*&&\s*s\.program_ready\s*&&"
                         r"\s*s\.textures_ready;")
        self.assertLess(draw.index("s.constants_ready=s.program_ready=s.textures_ready=false;"),
                        draw.index("if(!s.scene_open"),
                        "A failing Draw must consume previous material/matrix bindings")
        self.assertIn("!source_bindings_ready", draw)

    def test_rejected_native_pass_switch_invalidates_previous_material(self):
        backend = (ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        effect = backend.split("bool DiligentEorDirectBackend::BindOriginalEffect(", 1)[1]
        effect, vertex = effect.split("bool DiligentEorDirectBackend::BindOriginalVertexOnlyProgram(", 1)
        vertex = vertex.split("bool DiligentEorDirectBackend::BindOriginalConstants(", 1)[0]
        for bind in (effect, vertex):
            reject = bind.index("if(!s.scene_open")
            self.assertLess(bind.index("s.selected=nullptr;s.active={};"), reject)
            self.assertLess(bind.index("s.constants_ready=s.program_ready=s.textures_ready=false;"), reject)
        self.assertLess(vertex.index("!pipeline->second.pipeline || !binding->second"),
                        vertex.index("s.selected=item->second;"))
        self.assertLess(vertex.index("s.selected=item->second;"),
                        vertex.index("s.constants_ready=true;"))

    def test_live_vulkan_begin_scene_detaches_after_partial_bind_failure(self):
        source = (ROOT / "native_port" / "src" /
                  "eor_diligent_scene_targets.cpp").read_text(encoding="utf-8")
        begin = source.split("bool DiligentSceneTargets::BeginScene() {", 1)[1]
        begin = begin.split("bool DiligentSceneTargets::ClearVerifiedOriginalXdk(", 1)[0]
        abort = source.split("void DiligentSceneTargets::AbortScene() noexcept {", 1)[1]
        abort = abort.split("void DiligentSceneTargets::Reset() noexcept {", 1)[0]
        self.assertLess(begin.index("state_->bound=true;"),
                        begin.index("state_->context->SetRenderTargets(1,"),
                        "Even a partially successful, throwing Vulkan bind must be detached")
        self.assertIn("catch (...) {AbortScene();return false;}", begin)
        self.assertIn("if (state_->bound)", abort)
        self.assertIn("state_->context->SetRenderTargets(0,nullptr,nullptr,", abort)

    def test_native_eor_actual_worker_backbuffer_feedback(self):
        hook = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        header = (ROOT / "native_port/src/eor_xdk_hook_bridge.h").read_text()
        menu = (ROOT / "native_port/dev/legacy_native_x/pc_menu.cpp").read_text()
        options = (ROOT / "native_port/src/native_pc_options_store.cpp").read_text()
        self.assertIn("EorWorkerStatus GetEorWorkerStatus() noexcept", header)
        self.assertIn("g_eor_ready_backbuffers.fetch_add(1", hook)
        self.assertIn("g_eor_gpu_failures.fetch_add(1", hook)
        self.assertIn('key == "hulk_eor_vulkan_replay"', options)
        self.assertIn("GetEorWorkerStatus()", menu)
        for start in ("RetireCompletedOriginalFontDraws(source_sequence);", "if(submitted) {"):
            success=hook.index("g_eor_ready_backbuffers.fetch_add(1", hook.index(start))
            self.assertLess(success, hook.index("return Result::kBackbufferReady", hook.index(start)))

    def test_real_usa_menu_quad_strip_reaches_verified_vulkan_topology(self):
        bridge=(ROOT / "native_port/src/eor_aot_draw_bridge.cpp").read_text()
        geometry=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        topology=(ROOT / "native_port/src/eor_xenos_topology.h").read_text()
        capture=(ROOT / "native_port/src/eor_xdk_draw_capture.h").read_text()
        cpp=(ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("xdk::VerifiedTriangleListCount(",bridge)
        self.assertIn("OriginalTriangleListSourcePosition(actual->primitive,j)",geometry)
        self.assertRegex(topology,r"kOriginalTriangleStrip\s*=\s*6u")
        self.assertIn("case kOriginalTriangleStrip:return OriginalTriangleStripVertex(",topology)
        self.assertIn("primitive!=kOriginalTriangleStrip",capture)
        self.assertIn("0x8268BFE4u",cpp)
        self.assertIn("fanGpuDraw[0].draw.index_count==6",cpp)
        self.assertIn("badFanSource.decoded_meshes[0].triangle_list_indices=",cpp)

    def test_live_original_xdk_buffer_bytes_match_original_gpu_resident_mesh(self):
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        geom=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        source=(ROOT / "native_port/src/eor_native_mesh_upload.cpp").read_text()
        test=(ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("draw.source_ib=SourceIndexBuffer(",hook)
        self.assertIn("capture_stream(0);",hook)
        self.assertIn("state.original_vertex_buffer_guest_objects[slot]",hook)
        self.assertIn("binding=ReadUsaVertexStreamBinding(",hook)
        self.assertIn("binding->allocation_address,binding->allocation_bytes,ReadGuest,guest_base",hook)
        self.assertIn("state.original_index_buffer_guest_object",hook)
        self.assertIn("g_original_buffers.BeginFrame();",hook)
        self.assertIn("g_original_buffers.Capture(object,binding->address,binding->bytes,ReadGuest,guest_base)",hook)
        self.assertIn("rec.original_source_vertex_bytes=m.original_vertex_stream;",source)
        self.assertIn("IdentifyExactOriginalGuestMesh(",geom)
        # Actual XDK buffer may be BE16/LE16 or BE32/LE32. Accept only
        # a unique byte-exact original model source index window.
        self.assertIn("for(uint32_t index_bytes:{2u,4u})",geom)
        self.assertIn("if(unique)return std::nullopt;",geom)
        self.assertIn("indexed->first_index)+indexed->index_count>",geom)
        self.assertIn("guest_vertex>=origin+mesh.vertex_count",geom)
        self.assertIn("guest_vertex>=limit",geom)
        self.assertIn("Actual original XDK buffer bytes disprove engine mesh owner",geom)
        self.assertIn("wrongIb->bytes[0]=std::byte{0xFA};",test)

    def test_live_draw_shader_guest_objects_match_real_usa_pass_catalog(self):
        source=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        header=(ROOT / "native_port/src/eor_effect_catalog.h").read_text()
        cpp=(ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("ValidateLiveOriginalShaderPasses(captured,source,effects);",source)
        self.assertIn("effects.FindOriginalPass(",source)
        identities=(ROOT / "native_port/src/eor_original_virtual_shader_identity.cpp").read_text()
        resolver=identities.split("std::optional<OriginalEffectPass> ResolveOriginalLiveEorEffectPass(",1)[1].split("bool MatchesOriginalLiveXdkShaderSource(",1)[0]
        self.assertIn("effects.UniquePixelForVertex(*vs)",resolver)
        self.assertIn("if(pixel.alias_paired_pixel_source)",resolver)
        self.assertIn("if(!paired || *paired!=*ps || *paired!=*pixel.alias_paired_pixel_source)",resolver)
        self.assertLess(resolver.index("effects.UniquePixelForVertex(*vs)"),resolver.rindex("return effects.FindOriginalPass(*vs,*ps)"))
        for stage in ("Pixel", "Vertex"):
            self.assertIn(f"count_unambiguous(metadata,Stage::{stage})",identities)
            self.assertIn(f"count_unambiguous(next,Stage::{stage})",identities)
        self.assertIn("effects.UniqueVertexForPixel(*ps)",resolver)
        self.assertIn("effects.UniqueLivePair(v,p)",resolver)
        self.assertIn("joint->first!=*vs || joint->second!=*ps",resolver)
        self.assertIn("vertex_admitted!=2595u || vertex_metadata!=1598u",identities)
        self.assertIn("admitted!=2595u || metadata_admitted!=1601u",identities)
        self.assertIn("draw.observed_live_eor_effect_pass->effect_hash",source)
        self.assertIn("draw.observed_live_eor_effect_pass->pass_index",source)
        hook=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        observe=hook.split("static void ObserveBoundShaderIdentity(",1)[1].split("void CapturePpcDraw(",1)[0]
        # Exactly one live observation of each stage. Subsequent alias selection
        # and effect verification must use those same authenticated snapshots.
        self.assertEqual(observe.count("aot::ObserveOriginalBoundXdkShader("),2)
        self.assertIn("const auto& effects=*g_original_effect_capture_catalog;",observe)
        self.assertIn("effects.UniquePixelForVertex(*vs)",observe)
        self.assertIn("effects.UniqueVertexForPixel(*ps)",observe)
        self.assertIn("aot::SelectJointOriginalLiveAliasPair(",observe)
        self.assertIn("aot::ResolveOriginalLiveEorEffectPass(",observe)
        self.assertIn("if(!draw.observed_live_eor_effect_pass)",observe)
        self.assertLess(observe.index("aot::ResolveOriginalLiveEorEffectPass("),
                        observe.index("draw.observed_live_vertex_shader_header=std::move(v)"))
        self.assertIn("state.original_vs_guest_object",source)
        self.assertIn("state.original_ps_guest_object",source)
        self.assertIn("Same live XDK VS guest object claimed two original source shaders",source)
        self.assertIn("Same live XDK PS guest object claimed two original source shaders",source)
        self.assertIn("distinctShaderObjects.original_vs_guest_object^=4u;",cpp)
        self.assertIn("std::map<std::pair<Digest,Digest>,OriginalEffectPass> reverse_",header)

    def test_verified_material_texture_owner_matches_original_surface(self):
        geometry=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        cpp=(ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("IdentifyOriginalMaterialSurface(",geometry)
        self.assertIn("surface.indexed_texture_references",geometry)
        self.assertIn("*archive_material_surface!=src.original_surface_ordinal",geometry)
        self.assertIn("wrongMaterial.original_surface_name=",cpp)
        self.assertIn("ambiguous,original.original_sampler_slots",cpp)

    def test_original_shared_xdk_buffer_windows_and_draw_rebase(self):
        geometry=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        header=(ROOT / "native_port/src/eor_native_draw_geometry.h").read_text()
        cpp=(ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("boyer_moore_horspool_searcher",geometry)
        self.assertIn("int64_t guest_first_vertex=0",header)
        self.assertIn("uint32_t guest_first_index=0",header)
        self.assertIn("original->first_index-exact->guest_first_index",geometry)
        self.assertIn("source.first_index!=",geometry)
        self.assertIn("original->base_vertex)-exact->guest_first_vertex",geometry)
        self.assertIn("sharedVb->bytes.insert(",cpp)
        self.assertIn("sharedIb->bytes.insert(",cpp)
        self.assertIn("for(uint32_t index_bytes:{2u,4u})",geometry)
        self.assertIn("original_index_element_bytes==4",cpp)
        self.assertIn("wrongSharedBase.gpr[2]=0",cpp)

    def test_live_exact_gpu_bytes_filter_ambiguous_engine_mesh_witnesses(self):
        geo=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        cxx=(ROOT / "ci/eor_native_draw_geometry_test.cpp").read_text()
        self.assertIn("FrameMeshLookup mesh_lookup(residents)",geo)
        self.assertIn("candidate_source.original_model_hash!=exact->model_hash",geo)
        self.assertIn("exact=mesh_lookup.Find(call)",geo)
        self.assertIn("twoResidences",cxx)
        self.assertIn("recoveredOwner[0].original_model_hash==0xCAFE",cxx)
        self.assertIn("sourceFrame.calls[0].source_vb0.reset();",cxx)

    def test_independent_eor_startup_has_no_legacy_translation_unit(self):
        cmake = (ROOT / "native_port/CMakeLists.txt").read_text()
        app = (ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text()
        native = (ROOT / "native_port/src/eor_win32_startup.cpp").read_text()
        legacy = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        self.assertIn("target_sources(incredible_hulk PRIVATE src/eor_win32_startup.cpp)", cmake)
        self.assertIn("target_sources(incredible_hulk PRIVATE dev/legacy_native_x/native_x_hulk_profile.cpp dev/legacy_native_x/native_x_renderer_hulk.cpp)", cmake)
        self.assertNotIn("src/eor_xdk_hook_bridge.cpp src/native_x_renderer_hulk.cpp", cmake)
        self.assertIn("'eor_native_frame_executor.cpp', 'eor_win32_startup.cpp'", build)
        self.assertIn("hulk::EorInitialize(", app)
        adapter = (ROOT / "native_port/src/main.cpp").read_text()
        boundary = (ROOT / "native_port/src/eor_native_startup.h").read_text()
        self.assertIn("bool EorInitialize(", adapter)
        self.assertIn("graphics->provider()", adapter)
        self.assertIn("graphics->SetHostRendering(false)", adapter)
        self.assertIn("bool StartNativeEorHost(", native)
        self.assertIn("StartNativeEorHost(std::move(services)", adapter)
        for source in (native, boundary):
            self.assertNotIn("#include <rex/", source)
            self.assertNotIn("rex::", source)
        self.assertNotIn('eor_xdk_hook_bridge.h', native)
        self.assertLess(native.index("if(!services.relinquish_previous_graphics())"),
                        native.index("host->Create(hwnd)"))
        self.assertIn("StartExclusiveEorFrames(", native)
        self.assertNotIn("native_x_renderer::", native)
        self.assertNotIn("native_x_renderer/", native)
        self.assertIn("#error Legacy compatibility startup", legacy)
        self.assertNotIn("independent Vulkan host initialized without NativeX renderer linkage", legacy)

    def test_direct_eor_request_never_forces_native_x(self):
        source=(ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        self.assertIn('rex::cvar::Query<bool>("hulk_eor_vulkan_replay")',source)
        block=source.split("if(direct_eor_requested && !native_requested)",1)[1].split("const bool verify_only",1)[0]
        self.assertIn("refusing NativeX fallback",block)
        self.assertIn("return false;",block)
        self.assertNotIn('SetFlagByName',block)

    def native_release_job(self, workflow):
        # A workflow-level trigger applies to every candidate job, but
        # the build job's own condition decides whether NativePC runs.
        # PC2008's temporary sparse-material push must not change this
        # job's cloud QA policy. Scope checks to this job only.
        jobs = re.search(r"(?m)^jobs:[ \t]*$", workflow)
        self.assertIsNotNone(jobs, "Missing workflow jobs")
        job = re.search(r"(?ms)^  build:[ \t]*\n(.*?)(?=^  [\w-]+:[ \t]*\n|\Z)",
                        workflow[jobs.end():])
        self.assertIsNotNone(job, "Missing NativePC build job")
        return job.group(1)

    def assert_native_release_cloud_policy(self, workflow):
        job = self.native_release_job(workflow)
        guard = ("    if: github.repository == 'AD010/Hulk-NativePC-Source' && "
                 "github.ref == 'refs/heads/main' && "
                 "github.event_name == 'workflow_dispatch' && inputs.target == 'xbox_nativepc'")
        # A manually requested remote launch may temporarily arm exactly this
        # marker-only push. Reject arbitrary commits, branches, and broad push
        # triggers; normal Release remains manual after the marker is consumed.
        prefix, manual = guard.split("github.event_name", 1)
        manual = "github.event_name" + manual
        request = "Owner-requested one-time Windows Release 2026-12-09 after 408 native corrections"
        armed = (prefix + "((" + manual + ") || (github.event_name == 'push' && "
                 "github.event.head_commit.message == '" + request + "'))")
        guards = [line for line in job.splitlines() if line.startswith("    if:")]
        self.assertEqual(len(guards), 1)
        self.assertIn(guards[0], (guard, armed))
        if guards[0] == armed:
            trigger = ("  push:\n    branches: [main]\n"
                       "    paths: ['ci/hulk-release-request-2026-11-30.txt']\n")
            self.assertIn(trigger, workflow.split("jobs:", 1)[0])
            self.assertEqual(len(re.findall(r"(?m)^  push:", workflow)), 1)
            self.assertIn("      HULK_EMBEDDED_SYNC_QA: ${{ inputs.embedded_guest_sync || false }}",
                          job.splitlines())
            cloud_env = "          HULK_RELEASE_CLOUD_QA: ${{ inputs.cloud_visual_test || false }}"
        else:
            cloud_env = "          HULK_RELEASE_CLOUD_QA: ${{ inputs.cloud_visual_test }}"
        self.assertIn(cloud_env, job.splitlines())
        for name, condition in (
            ("Prepare optional owner-only full game data for cloud visual test",
             "inputs.cloud_visual_test"),
            ("Verify original cloud game input before gameplay QA",
             "inputs.cloud_visual_test && steps.cloud_input_prepare.outcome == 'success'"),
            ("Free cloud Vulkan visual smoke test (not a Release certification)",
             "inputs.cloud_visual_test"),
            ("Save cloud visual diagnostics privately",
             "always() && inputs.cloud_visual_test"),
        ):
            with self.subTest(step=name):
                # Step metadata (id, shell, etc.) may appear before if.
                # Match the step's own condition, not a different step.
                step = re.search(r"(?ms)^      - name: " + re.escape(name) +
                                 r"[ \t]*\n(.*?)(?=^      - |\Z)", job)
                self.assertIsNotNone(step, "Missing cloud QA step")
                self.assertIn("        if: " + condition, step.group(1).splitlines())
        return job

    def test_pc_bridge_push_does_not_change_native_cloud_policy(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        native = self.assert_native_release_cloud_policy(workflow)
        # Reproduce #337 without dispatching another Release. An unrelated
        # PC-only trigger/job must leave the native job's contract unchanged.
        temporary = workflow if re.search(r"(?m)^  push:", workflow) else workflow.replace(
            "on:\n", "on:\n  push:\n    branches: [main]\n", 1)
        temporary += ("\n  pc2008_temporary_regression:\n"
                      "    if: github.event_name == 'push'\n"
                      "    runs-on: windows-2022\n")
        self.assertEqual(self.assert_native_release_cloud_policy(temporary), native)
        # Real regressions remain fatal: no auto-build or forced cloud QA
        # may be silently accepted on the NativePC job.
        for broken in (
            workflow.replace("github.event_name == 'workflow_dispatch' && inputs.target == 'xbox_nativepc'",
                             "github.event_name == 'push' && inputs.target == 'xbox_nativepc'", 1),
            re.sub(r"HULK_RELEASE_CLOUD_QA: \$\{\{ inputs\.cloud_visual_test(?: \|\| false)? \}\}",
                   "HULK_RELEASE_CLOUD_QA: ${{ true }}", workflow, count=1),
        ):
            with self.assertRaises(AssertionError):
                self.assert_native_release_cloud_policy(broken)

    def test_owner_requested_release_marker_is_narrow_and_cloud_off(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        manual = "github.event_name == 'workflow_dispatch' && inputs.target == 'xbox_nativepc'"
        request = "Owner-requested one-time Windows Release 2026-12-09 after 408 native corrections"
        marker = "    paths: ['ci/hulk-release-request-2026-11-30.txt']"
        if request not in workflow:
            workflow = workflow.replace("  workflow_dispatch:\n",
                                        "  push:\n    branches: [main]\n" + marker + "\n  workflow_dispatch:\n", 1)
            workflow = workflow.replace(manual, "((" + manual + ") || (github.event_name == 'push' && "
                                        "github.event.head_commit.message == '" + request + "'))", 1)
            workflow = workflow.replace("inputs.embedded_guest_sync }}", "inputs.embedded_guest_sync || false }}", 1)
            workflow = workflow.replace("inputs.cloud_visual_test }}", "inputs.cloud_visual_test || false }}", 1)
        self.assert_native_release_cloud_policy(workflow)
        for broken in (
            workflow.replace(marker, "    paths: ['**']", 1),
            workflow.replace("branches: [main]", "branches: ['**']", 1),
            workflow.replace("github.event.head_commit.message == '" + request + "'", "true", 1),
            workflow.replace("inputs.cloud_visual_test || false", "true", 1),
            workflow.replace("inputs.embedded_guest_sync || false", "true", 1),
        ):
            self.assertNotEqual(broken, workflow)
            with self.assertRaises(AssertionError):
                self.assert_native_release_cloud_policy(broken)

    def test_release_config_package_and_cloud_link_preflight_precede_expensive_build(self):
        workflow=self.assert_native_release_cloud_policy(WORKFLOW.read_text(encoding="utf-8"))
        build=(ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        early=workflow.index("Preflight actual Release config and source-only package tests")
        private=workflow.index("Pin Release source revision and verify required private EoR banks")
        self.assertLess(early,private)
        for command in ("python ci/verify_hulk_release.py --config-only native_port/incredible_hulk.toml",
                        "python ci/test_verify_hulk_release.py",
                        "python ci/test_configure_hulk_cloud_case.py"):
            self.assertIn(command,workflow[early:private])
        self.assertIn("$NativeXLink -and $env:HULK_RELEASE_CLOUD_QA -eq 'true'",build)
        self.assertLess(build.index("Invoke-Checked 'cmake' @('--build', $BuildDir, '--target', 'hulk_cloud_vulkan_probe', '--parallel', '4') $Source"),
                        build.index("Invoke-Checked 'cmake' @('--build', $BuildDir, '--parallel') $Source"))
        self.assertIn("python ci/verify_hulk_release.py artifacts/Hulk-NativePC-Vulkan.zip",workflow)

    def test_renderer_units_are_linked_without_including_cpp(self):
        cmake = TARGET.read_text(encoding="utf-8")
        root = ROOT / "native_port/src"
        original = (root / "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        timeline = (root / "eor_diligent_backend_timeline.cpp").read_text(encoding="utf-8")
        materials = (root / "eor_diligent_backend_materials.cpp").read_text(encoding="utf-8")
        guest = (root / "eor_xdk_guest_memory.cpp").read_text(encoding="utf-8")
        bridge = (root / "eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        for unit in ("eor_diligent_backend_timeline.cpp",
                     "eor_diligent_backend_materials.cpp", "eor_xdk_guest_memory.cpp",
                     "eor_xdk_fmod_bridge.cpp"):
            self.assertIn("src/" + unit, cmake)
            self.assertNotIn('#include "' + unit + '"', original + bridge)
        self.assertNotIn("bool DiligentEorDirectBackend::CanReplayOriginalXdkTimeline(", original)
        self.assertIn("bool DiligentEorDirectBackend::CanReplayOriginalXdkTimeline(", timeline)
        self.assertIn("PositionOnlyDrawBuffersFromOriginalModels(", materials)
        self.assertNotIn("bool ReadGuest(", bridge)
        self.assertIn("bool ReadGuest(", guest)
        self.assertIn("NativeSaveCrcRoute(method,ctx.lr", guest)
        audio = (root / "eor_xdk_fmod_bridge.cpp").read_text(encoding="utf-8")
        self.assertNotIn("g_native_fmod_", bridge)
        self.assertIn("void HulkOriginalPcmActivity(uint32_t activity) noexcept", audio)
        self.assertIn("void FinishOriginalFmodUpdate(", audio)
        self.assertIn("std::lock_guard lock(g_native_fmod_mutex)", audio)

    def test_commit_metadata_does_not_invalidate_all_game_objects(self):
        cmake = TARGET.read_text(encoding="utf-8")
        app = (ROOT / "native_port/src/incredible_hulk_app.h").read_text(encoding="utf-8")
        main = (ROOT / "native_port/src/main.cpp").read_text(encoding="utf-8")
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        self.assertNotIn("target_compile_definitions(incredible_hulk PRIVATE HULK_SOURCE_REVISION", cmake)
        self.assertIn("set_property(SOURCE src/main.cpp APPEND PROPERTY COMPILE_DEFINITIONS", cmake)
        self.assertIn("HULK_SOURCE_REVISION", main)
        self.assertNotIn("#ifdef HULK_SOURCE_REVISION", app)
        self.assertIn("hulk::BuildSourceRevision()", app)
        self.assertIn("$env:SOURCE_DATE_EPOCH = $SdkSourceEpoch", build)
        self.assertLess(build.index("$env:SOURCE_DATE_EPOCH = $SdkSourceEpoch"),
                        build.index("$SdkConfigArgs ="))

    def test_native_sdk_bootstrap_reuses_final_ninja_graph(self):
        build = (ROOT / "native_port/BUILD_WINDOWS.ps1").read_text(encoding="utf-8")
        cmake = TARGET.read_text(encoding="utf-8")
        self.assertEqual(build.count("$BuildDir = Join-Path $Source 'out\\build\\win-amd64-release'"), 1)
        self.assertIn("'-DHULK_SDK_BOOTSTRAP_ONLY=ON'", build)
        self.assertIn("'-DHULK_SDK_BOOTSTRAP_ONLY=OFF'", build)
        self.assertIn("'--target', 'rexglue', '--parallel') $Source", build)
        self.assertIn("'--target', 'incredible_hulk_stage_dlls', '--parallel') $Source", build)
        self.assertIn("add_subdirectory(\"\${REXSDK_DIR}\" rexglue-sdk)".replace("\\$", "$"), cmake)
        self.assertIn('CONTENT "$<TARGET_FILE:rexglue>"', cmake)
        self.assertLess(build.index("'-DHULK_SDK_BOOTSTRAP_ONLY=ON'"),
                        build.index("'-DHULK_SDK_BOOTSTRAP_ONLY=OFF'"))
        self.assertIn("(Join-Path $SdkRuntimeDir $dll)", build)

    def test_release_preflight_compiles_actual_integration_objects_before_full_ppc(self):
        build=(ROOT / "native_port/BUILD_WINDOWS.ps1").read_text()
        stage=build.split("$targetLines = @(& ninja -C $BuildDir -t targets all)",1)[1]
        self.assertIn("Expected one Release compile target",stage)
        owner = re.search(r"\$nativeOwnerPattern = '([^']+)'", stage)
        self.assertIsNotNone(owner)
        # Exercise the exact CMake/Ninja object naming pattern for every
        # migrated library, including nested source paths and both suffixes.
        for target, unit in (
            ("incredible_hulk", "main.cpp"),
            ("hulk_native_core", "launcher/native_camera_direct.cpp"),
            ("hulk_eor_native_resources", "eor_xdk_draw_capture.cpp"),
            ("hulk_eor_native_gpu", "eor_native_frame_executor.cpp"),
            ("hulk_eor_win32_vulkan_host", "eor_win32_vulkan_host.cpp"),
        ):
            pattern = r"^CMakeFiles/" + owner.group(1) + r"[.]dir/src/" + re.escape(unit) + r"[.](obj|o):"
            for ext in ("obj", "o"):
                self.assertRegex(f"CMakeFiles/{target}.dir/src/{unit}.{ext}: CXX_COMPILER", pattern)
                self.assertNotRegex(f"CMakeFiles/incredible_hulk_recomp.dir/src/{unit}.{ext}: CXX_COMPILER", pattern)
        self.assertIn("$allNativePattern", stage)
        pixel = re.search(r"\$pixelObjectPattern = '([^']+)'", stage)
        self.assertIsNotNone(pixel)
        for ext in ("obj","o"):
            self.assertRegex(f"CMakeFiles/hulk_cloud_vulkan_pixel_test.dir/tests/eor_vulkan_original_ui_test.cpp.{ext}: CXX_COMPILER",pixel.group(1))
            self.assertNotRegex(f"CMakeFiles/other.dir/tests/eor_vulkan_original_ui_test.cpp.{ext}: CXX_COMPILER",pixel.group(1))
        self.assertIn("$nativeObjectTargets += (($pixelObjectHits[0] -split ': ', 2)[0])",stage)
        self.assertLess(stage.index("$pixelObjectPattern"),stage.index("Invoke-Checked 'ninja'"))
        self.assertIn("Select-Object -Unique", stage)
        self.assertLess(stage.index("Invoke-Checked 'ninja'"),stage.index("Invoke-Checked 'cmake' @('--build', $BuildDir"))
        for name in ("eor_xdk_hook_bridge.cpp","eor_diligent_aot_backend.cpp",
                     "eor_diligent_original_pipeline.cpp","eor_diligent_spirv_shaders.cpp",
                     "launcher/game_window.cpp","main.cpp"):
            self.assertIn("'"+name+"'",build)
        cmake=(ROOT / "native_port/CMakeLists.txt").read_text()
        self.assertIn("target_compile_definitions(incredible_hulk PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)",cmake)

    def test_headless_provider_guard_before_command_processor(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            path = sdk / "src/graphics/graphics_system.cpp"
            path.parent.mkdir(parents=True)
            original = "  // Headless path: no one set up presentation, so build a no-presentation\n  // provider just for the command processor.\n  if (!provider_) {\n    CreateProvider(false);\n    provider_supports_presentation_ = false;\n  }\n\n  // Create command processor. This will spin up a thread to process all\n  // incoming ringbuffer packets.\n  command_processor_ = CreateCommandProcessor();\n  if (!command_processor_->Initialize()) {"
            path.write_text(original, encoding="utf-8")
            patch_headless_provider_guard(sdk)
            result = path.read_text(encoding="utf-8")
            self.assertLess(result.index('REXGPU_ERROR("Unable to create headless graphics provider")'),
                            result.index("command_processor_ = CreateCommandProcessor();"))
            self.assertIn("if (!command_processor_ || !command_processor_->Initialize())", result)
            patch_headless_provider_guard(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), result)
            path.write_text("unexpected SDK", encoding="utf-8")
            with self.assertRaises(ValueError):
                patch_headless_provider_guard(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), "unexpected SDK")

    def test_optional_private_cache_miss_is_not_a_failed_workflow_step(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        for name, following in (
            ("Restore private content-addressed Windows compiler cache", "Restore private PPC Codegen candidate"),
            ("Restore private PPC Codegen candidate", "Compile independent Vulkan EoR Hulk"),
        ):
            block = workflow.split("      - name: " + name, 1)[1].split("      - name: " + following, 1)[0]
            self.assertIn("secrets.HULK_PRIVATE_REPO_TOKEN", block)
            self.assertIn("destination is not verified private", block)
            self.assertIn("gh release view hulk-ci-input-on-publish --repo AD010/hulk-cloud --json assets", block)
            self.assertIn("$listRc = $LASTEXITCODE", block)
            self.assertIn("elseif ($names -ccontains $asset)", block)
            self.assertIn("$downloadRc = $LASTEXITCODE", block)
            self.assertIn("Private cache inventory unavailable", block)
            self.assertIn("Private cache download failed", block)
            self.assertTrue(block.rstrip().endswith("exit 0"))
            self.assertLess(block.index("elseif ($names -ccontains $asset)"), block.index("gh release download"))
            self.assertLess(block.index("Add-Content -LiteralPath $env:GITHUB_ENV"), block.rindex("exit 0"))

    def test_private_cache_publication_precedes_packaging_and_ignores_handled_miss(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        for name, following, variable in (
            ("Retain verified PPC Codegen privately for next build", "Save bounded compiler cache to private release only", "HULK_CODEGEN_CACHE_OUTPUT"),
            ("Save bounded compiler cache to private release only", "Publish engine render call graph privately", "SCCACHE_DIR"),
        ):
            start = workflow.index("      - name: " + name)
            end = workflow.index("      - name: " + following, start)
            block = workflow[start:end]
            self.assertIn("if: ${{ !cancelled() }}", block)
            self.assertNotIn(".outcome", block)
            self.assertIn(variable, block)
            self.assertIn("Test-Path -LiteralPath", block)
            self.assertIn("destination is not verified private", block)
            self.assertIn("gh release upload hulk-ci-input-on-publish", block)
            self.assertLess(workflow.index("      - name: Compile independent Vulkan EoR Hulk"), start)
            self.assertLess(end, workflow.index("      - name: Verify source-free output ZIP"))

    def test_retail_removes_cached_developer_probes(self):
        import patch_sdk_hulk_thread_probe as thread_probe
        import patch_sdk_hulk_world_stream_trace as stream_trace
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            thread = sdk / thread_probe.SOURCE
            stream = sdk / "src/filesystem/devices/host_path_file.cpp"
            thread.parent.mkdir(parents=True)
            stream.parent.mkdir(parents=True)
            thread_original = thread_probe.DECL + thread_probe.CREATE_REPLACEMENT + "\n" + thread_probe.AFFINITY_REPLACEMENT
            stream_original = stream_trace.NEW_INCLUDES + stream_trace.NEW_READ
            thread.write_text(thread_original, encoding="utf-8")
            stream.write_text(stream_original, encoding="utf-8")
            remove_retired_developer_probes(sdk)
            self.assertEqual(thread.read_text(), thread_probe.CREATE + "\n" + thread_probe.AFFINITY)
            self.assertEqual(stream.read_text(), stream_trace.INCLUDES + stream_trace.OLD_READ)
            remove_retired_developer_probes(sdk)
            thread.write_text(thread_original, encoding="utf-8")
            stream.write_text("HULK/STREAM-LIFETIME", encoding="utf-8")
            with self.assertRaises(ValueError):
                remove_retired_developer_probes(sdk)
            self.assertEqual(thread.read_text(), thread_original)

    def test_native_guest_signal_delivery_preserves_sdk_order(self):
        sig = native_signals
        native = (ROOT / "native_port/src/eor_native_guest_signal_service.h").read_text()
        for forbidden in ("RingBuffer", "xenos::", "PM4_EVENT_WRITE_SHD", "Diligent::"):
            self.assertNotIn(forbidden, native)
        self.assertLess(native.index("write_initiator(event.initiator"), native.index("read_counter():"))
        self.assertLess(native.index("read_counter():"), native.index("store(event.encoded_address"))
        self.assertIn("native_signals.patch(sdk)", (ROOT / "ci/patch_sdk_native_only.py").read_text())
        self.assertIn("TestNativeGuestSignalDelivery();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("TestNativeGuestMemoryDelivery();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("TestNativeGuestWaitPoll();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("TestNativeGuestRegisterRmw();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        self.assertIn("TestOriginalIssueGuard();", (ROOT / "ci/eor_native_segment_completion_test.cpp").read_text())
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            cpp = sdk / "src/graphics/command_processor.cpp"
            header = sdk / "include/rex/graphics/hulk_native_guest_signal_service.h"
            cpp.parent.mkdir(parents=True)
            header.parent.mkdir(parents=True)
            originals = tuple(before for before, _ in sig.EXTRA_REPLACEMENTS)
            replacements = tuple(after for _, after in sig.EXTRA_REPLACEMENTS)
            original = "\n".join((sig.INCLUDE, sig.EVENT, sig.IRQ, sig.EVENT_GATE, sig.IRQ_GATE,
                                  *originals, *sig.EXTRA_GATES)) + "\n"
            cpp.write_text(original, encoding="utf-8")
            sig.patch(sdk)
            result = cpp.read_text()
            for required in (sig.NATIVE_INCLUDE, sig.NATIVE_EVENT, sig.NATIVE_IRQ, sig.EVENT_GATE, sig.IRQ_GATE,
                             *replacements, *sig.EXTRA_GATES):
                self.assertEqual(result.count(required), 1)
            self.assertEqual(header.read_bytes(), (ROOT / "native_port/src/eor_native_guest_signal_service.h").read_bytes())
            sig.patch(sdk)
            self.assertEqual(cpp.read_text(), result)
            for anchor in (sig.EVENT_GATE, sig.IRQ_GATE, sig.EVENT, sig.IRQ, sig.INCLUDE,
                           *originals, *sig.EXTRA_GATES):
                mutated = original.replace(anchor, "// SDK source drift\n", 1)
                cpp.write_text(mutated, encoding="utf-8")
                header.unlink(missing_ok=True)
                with self.assertRaises(ValueError):
                    sig.patch(sdk)
                self.assertEqual(cpp.read_text(), mutated)
                self.assertFalse(header.exists())
            cpp.write_text(original, encoding="utf-8")
            header.write_text("unexpected native signal service", encoding="utf-8")
            with self.assertRaises(ValueError):
                sig.patch(sdk)
            self.assertEqual(cpp.read_text(), original)
            self.assertEqual(header.read_text(), "unexpected native signal service")

    def test_provider_free_eor_keeps_existing_guest_command_processor(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            gs = sdk / "src/graphics/graphics_system.cpp"
            vk = sdk / "src/graphics/vulkan/graphics_system.cpp"
            gs.parent.mkdir(parents=True)
            vk.parent.mkdir(parents=True)
            gs_source = "  // Headless path: no one set up presentation, so build a no-presentation\n  // provider just for the command processor.\n  if (!provider_) {\n    CreateProvider(false);\n    provider_supports_presentation_ = false;\n  }\n  // VulkanCommandProcessor dereferences provider() in its constructor.\n  // A software or hardware adapter missing the legacy backend's required\n  // features must return a setup error, not an access violation.\n  if (!provider_) {\n    return X_STATUS_UNSUCCESSFUL;\n  }\nbool GraphicsSystem::SetHostRendering(bool enabled) {\n  if (!command_processor_) {\n    return false;\n  }\n}\n"
            vk_source = "#include <rex/graphics/vulkan/command_processor.h>\nstd::unique_ptr<CommandProcessor> VulkanGraphicsSystem::CreateCommandProcessor() {\n  return std::make_unique<VulkanCommandProcessor>(this, kernel_state_);\n}\n"
            gs.write_text(gs_source, encoding="utf-8")
            vk.write_text(vk_source, encoding="utf-8")
            patch_provider_free_eor_sync(sdk)
            first = gs.read_text(), vk.read_text()
            self.assertIn('name() == "Vulkan" && !provider_', first[0])
            self.assertIn("if (enabled && !provider_)", first[0])
            self.assertIn("class HulkSyncCommandProcessor final : public CommandProcessor", first[1])
            self.assertIn("CommandProcessor::SetupContext()", first[1])
            self.assertIn("std::make_unique<VulkanCommandProcessor>(this, kernel_state_)", first[1])
            self.assertIn("std::make_unique<Shader>(type, hash, code, count)", first[1])
            patch_provider_free_eor_sync(sdk)
            self.assertEqual(first, (gs.read_text(), vk.read_text()))
            gs.write_text(gs_source, encoding="utf-8")
            vk.write_text("unexpected SDK", encoding="utf-8")
            with self.assertRaises(ValueError):
                patch_provider_free_eor_sync(sdk)
            self.assertEqual(gs.read_text(), gs_source)

    def test_sync_only_shader_storage_preserves_legacy_rendering(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            path = sdk / "src/graphics/graphics_system.cpp"
            path.parent.mkdir(parents=True)
            original = "void GraphicsSystem::InitializeShaderStorage(const std::filesystem::path& cache_root,\n                                             uint32_t title_id, bool blocking) {\n  if (!REXCVAR_GET(store_shaders)) {\n    return;\n  }\n  if (blocking) { /* original storage path */ }\n}\n"
            path.write_text(original, encoding="utf-8")
            patch_sync_only_shader_storage(sdk)
            result = path.read_text(encoding="utf-8")
            self.assertIn("command_processor_ && !command_processor_->host_rendering()", result)
            self.assertIn('rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")', result)
            self.assertLess(result.index("!command_processor_->host_rendering()"),
                            result.index("REXCVAR_GET(store_shaders)"))
            self.assertIn("if (blocking) { /* original storage path */ }", result)
            patch_sync_only_shader_storage(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), result)
            path.write_text("unknown SDK", encoding="utf-8")
            with self.assertRaises(ValueError):
                patch_sync_only_shader_storage(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), "unknown SDK")

    def test_sync_only_optional_vulkan_features(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            device = sdk / "src/ui/vulkan/vulkan_device.cpp"
            cp = sdk / "src/graphics/vulkan/command_processor.cpp"
            device.parent.mkdir(parents=True)
            cp.parent.mkdir(parents=True)
            device_original = "    if (REXCVAR_GET(vulkan_require_geometry_shader) && !supported_features.geometryShader) {\n    }\n    if (REXCVAR_GET(vulkan_require_fill_mode_non_solid) && !supported_features.fillModeNonSolid) {\n    }\n"
            cp_original = "    if (REXCVAR_GET(vulkan_require_geometry_shader)) {\n    }\n    if (REXCVAR_GET(vulkan_require_fill_mode_non_solid)) {\n    }\n"
            device.write_text(device_original, encoding="utf-8")
            cp.write_text(cp_original, encoding="utf-8")
            patch_sync_only_optional_features(sdk)
            first = device.read_text(), cp.read_text()
            self.assertIn("!with_swapchain &&", first[0])
            self.assertIn('rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")', first[0])
            self.assertEqual(first[0].count("!hulk_sync_only && REXCVAR_GET("), 2)
            self.assertEqual(first[1].count("host_rendering() && REXCVAR_GET("), 2)
            patch_sync_only_optional_features(sdk)
            self.assertEqual(first, (device.read_text(), cp.read_text()))
            device.write_text(device_original, encoding="utf-8")
            cp.write_text("unexpected SDK", encoding="utf-8")
            with self.assertRaises(ValueError):
                patch_sync_only_optional_features(sdk)
            self.assertEqual(device.read_text(), device_original)

    def test_guest_vblank_clock_independent_of_host_vsync(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            path = sdk / "src/graphics/graphics_system.cpp"
            path.parent.mkdir(parents=True)
            source = (
                "        uint64_t no_vsync_interval_ticks = std::max(uint64_t(1), guest_tick_frequency / 1000);\n"
                "          if (REXCVAR_GET(vsync) && REXCVAR_GET(vblank_follows_display)) {}\n"
                "          uint64_t interval_ticks =\n"
                "              REXCVAR_GET(vsync) ? vsync_interval_ticks : no_vsync_interval_ticks;\n"
                "          if (!REXCVAR_GET(vsync) || next <= current_time) {\n"
                "            rex::thread::Sleep(std::chrono::milliseconds(REXCVAR_GET(vsync) ? 0 : 1));\n"
                "          }\n"
                "          rex::thread::PreciseSleep(std::chrono::microseconds(sleep_us));\n"
            )
            path.write_text(source, encoding="utf-8")
            patch_guest_vblank_clock(sdk)
            result = path.read_text(encoding="utf-8")
            self.assertNotIn("no_vsync_interval_ticks", result)
            self.assertIn("const uint64_t interval_ticks = vsync_interval_ticks;", result)
            self.assertIn("if (next <= current_time)", result)
            self.assertIn("REXCVAR_GET(vsync) && REXCVAR_GET(vblank_follows_display)", result)
            self.assertIn("rex::thread::PreciseSleep", result)
            patch_guest_vblank_clock(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), result)
            for broken in (source.replace("guest_tick_frequency / 1000", "unknown"),
                           source + source, result.replace("if (next <= current_time)",
                                                            "if (unexpected)")):
                path.write_text(broken, encoding="utf-8")
                with self.assertRaises(ValueError):
                    patch_guest_vblank_clock(sdk)
                self.assertEqual(path.read_text(encoding="utf-8"), broken)

    def test_native_gpu_worker_lifetime(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk = Path(directory)
            path = sdk / "src/graphics/graphics_system.cpp"
            path.parent.mkdir(parents=True)
            source = "  command_processor_ = CreateCommandProcessor();\n  if (!command_processor_ || !command_processor_->Initialize()) {\n}\n\nvoid GraphicsSystem::Shutdown() {\n  if (command_processor_) {\n    command_processor_->Shutdown();\n    command_processor_.reset();\n  }\n\n  if (vsync_worker_thread_) {\n    vsync_worker_running_ = false;\n    vsync_worker_thread_->Wait(0, 0, 0, nullptr);\n    vsync_worker_thread_.reset();\n  }\n\n  if (presenter_) {"
            path.write_text(source, encoding="utf-8")
            patch_native_gpu_lifetime(sdk)
            result = path.read_text(encoding="utf-8")
            self.assertLess(result.index("SetHostRendering(false)"), result.index("command_processor_->Initialize()"))
            self.assertLess(result.index("vsync_worker_thread_->Wait"), result.index("command_processor_.reset()"))
            patch_native_gpu_lifetime(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), result)
            path.write_text(source.replace("void GraphicsSystem::Shutdown()", "unexpected"), encoding="utf-8")
            before = path.read_text(encoding="utf-8")
            with self.assertRaises(ValueError):
                patch_native_gpu_lifetime(sdk)
            self.assertEqual(path.read_text(encoding="utf-8"), before)

    def test_original_settings_rebuild_recovers_without_closing_owned_page(self):
        view=(ROOT / "native_port/src/eor_original_pc_page_view.h").read_text()
        show=view.split("bool Show(uint32_t owner,",1)[1].split(" private:",1)[0]
        self.assertIn("if(Active() && !slots_owned())",show)
        self.assertIn('else if(!RestoreOwned(read,paint,hide))return Fail("previous page restore failed");',show)
        self.assertIn('if(!slots_owned())return Fail("captured page ownership changed");',show)
        fail=view.split("bool Fail(const char* reason",1)[1].split("\n  }",1)[0]
        self.assertIn("last_failure_=reason;",fail)
        self.assertIn("return false;",fail)
        self.assertLess(show.index("RestoreOwned(read,paint,hide)"),show.index("Capture(owner,read,find)"))
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        retry=bridge.split("void RetryOriginalPcSettingsEntry(",1)[1].split("bool InstallOriginalFrontendExit(",1)[0]
        self.assertLess(retry.index("g_original_pc_storage_menu.Owns(root,row->object)"),
                        retry.index("g_original_pc_page_view.RestoreOwned("))

    def test_exclusive_startup_covers_both_sdk_presenter_entry_points(self):
        with tempfile.TemporaryDirectory() as directory:
            sdk=Path(directory)
            app=sdk / "src/ui/rex_app.cpp"
            runtime=sdk / "src/system/runtime.cpp"
            for file in (app,runtime):
                file.parent.mkdir(parents=True)
            app.write_text("if (config_.graphics) {\n    X_STATUS status = config_.graphics->SetupPresentation(ctx);")
            runtime.write_text("bool with_presentation = true;")
            before=app.read_text()
            with self.assertRaises(ValueError):
                patch_presenter_ownership(sdk)
            self.assertEqual(app.read_text(),before)
            runtime.write_text("bool with_presentation = (app_context_ != nullptr);")
            patch_presenter_ownership(sdk)
            first=(app.read_text(),runtime.read_text())
            patch_presenter_ownership(sdk)
            self.assertEqual(first,(app.read_text(),runtime.read_text()))
            app.write_text('if (config_.graphics && !rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")) {\n'
                           '    X_STATUS status = config_.graphics->SetupPresentation(ctx);')
            runtime.write_text('bool with_presentation = app_context_ != nullptr &&\n'
                               '        !rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan");')
            patch_presenter_ownership(sdk)
            self.assertEqual(first,(app.read_text(),runtime.read_text()))
            for initialization in first:
                self.assertIn('rex::cvar::Query<bool>("hulk_eor_exclusive_vulkan")',initialization)
                self.assertIn('rex::cvar::Query<bool>("hulk_eor_vulkan_replay")',initialization)
                self.assertIn('!rex::cvar::Query<bool>("native_x_renderer")',initialization)
                self.assertNotIn('std::getenv("HULK_EXPERIMENTAL_EXCLUSIVE_VULKAN")',initialization)
                self.assertIn("#include <cstdlib>",initialization)

    def test_original_menu_short_taps_match_held_action_bindings(self):
        source=(ROOT / "native_port/src/launcher/native_input_win.cpp").read_text()
        queue=source.split("void NativeInputQueueMenuKeyPress(",1)[1].split("// Called only by an authenticated",1)[0]
        held=source.split("const auto add = [&](std::string_view name, uint32_t bit)",1)[1]
        for binding, action in (("start","Enter"),("confirm","Space"),
                                ("menu_up","Up"),("menu_down","Down"),
                                ("menu_left","Left"),("menu_right","Right"),
                                ("back","E"),("alt_back","MouseRight"),
                                ("lb","Q"),("rb","R")):
            self.assertIn(f"AnyBindingKey(REXCVAR_GET(hulk_bind_{binding}),matches)) actions|=input::{action};",queue)
            self.assertIn(f"add(REXCVAR_GET(hulk_bind_{binding}), input::{action});",held)
        self.assertIn("g_menu_events.Queue(actions,frontend,pause)",queue)
        self.assertIn("f.keys |= snapshot.actions",held)
        self.assertIn("!HostWindowAcceptsInput() || PcMenuIsOpen()",queue)

    def test_original_menu_is_default_and_exit_posts_real_window_close(self):
        app=(ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        overlay=(ROOT / "native_port/dev/legacy_native_x/pc_menu.h").read_text()
        window=(ROOT / "native_port/src/launcher/game_window.cpp").read_text()
        self.assertIn("if(!hulk::PcDebugOverlayEnabled())return;",app)
        self.assertIn("HULK_DEBUG_IMGUI_MENU",overlay)
        self.assertIn("#if defined(HULK_EOR_ONLY)",overlay)
        self.assertIn("inline bool PcMenuIsOpen() noexcept {return false;}",overlay)
        self.assertIn("if(NOT HULK_EOR_ONLY)\n    target_sources(incredible_hulk PRIVATE dev/legacy_native_x/pc_menu.cpp)",TARGET.read_text())
        self.assertIn("PcDebugOverlayEnabled() && key_down && wp == VK_F10",window)
        self.assertIn("PostMessageW(hwnd,WM_CLOSE,0,0)",window)
        self.assertIn("if(hulk::GameWindowRequestClose())",bridge)
        settings=bridge.split("void DispatchOriginalPcMenu(",1)[1].split("CaptureOriginalCameraMenuOption(",1)[0]
        self.assertNotIn("GameWindowRequestClose()",settings)
        settings_escape=bridge.split("bool TickOriginalPcSettingsEscape(",1)[1].split("void RetryOriginalPcSettingsEntry(",1)[0]
        self.assertIn("g_original_pc_storage_menu.Escape(root,row,paint);",settings_escape)
        self.assertNotIn("GameWindowRequestClose()",settings_escape)
        settings_model=(ROOT / "native_port/src/eor_original_pc_menu.h").read_text()
        self.assertNotIn("request_exit",settings_model)
        self.assertNotIn("PcSettingsSection::Exit",settings_model)
        self.assertNotIn("Exit to Windows",settings_model)
        tick=bridge.split("bool TickOriginalFrontendExit(",1)[1].split("const auto down=",1)[0]
        self.assertIn("OriginalFrontendExitStateAllowed",tick)
        self.assertIn("ReadOriginalCommittedState",tick)
        self.assertIn("actual->size()==label.size()",bridge)

    def test_settings_recovery_checks_live_session_not_only_reused_address(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        observe=bridge.split("void ObserveOriginalEorVmState_r(",1)[1].split("static void ReadOriginalPassAtSource(",1)[0]
        self.assertIn("g_original_pc_storage_menu.Owns(page.object,installed.row.id.object)",observe)
        self.assertIn("OriginalPcOwnerStillOwned(installed.root,read)",observe)
        self.assertIn("OriginalPcOwnerStillOwned(installed.row,read)",observe)
        self.assertIn("if(owner && source_fields::OriginalSettingsRequestMayBeQueued(",observe)
        self.assertIn("true,requested,installed_live,same_live_pending,pending.required_state)",observe)
        dispatch=bridge.split("void DispatchOriginalPcMenu(",1)[1].split("CaptureOriginalCameraMenuOption(",1)[0]
        self.assertIn("const bool session_live=g_original_pc_storage_menu.Owns(event->root,row->object)",dispatch)
        self.assertIn("OriginalPcOwnerStillOwned(installed.root,read)",dispatch)
        self.assertIn("OriginalPcOwnerStillOwned(installed.row,read)",dispatch)
        self.assertLess(dispatch.index("PC settings owner changed during entry"),dispatch.index("g_original_pc_storage_menu.Handle("))
        retry=bridge.split("void RetryOriginalPcSettingsEntry(",1)[1].split("bool InstallOriginalFrontendExit(",1)[0]
        self.assertIn("installed.base==base",retry)
        self.assertIn("OriginalPcOwnerStillOwned(installed.root,read)",retry)
        self.assertIn("OriginalPcOwnerStillOwned(installed.row,read)",retry)

    def test_frontend_exit_revalidates_owner_across_reentrant_widget_setters(self):
        view=(ROOT / "native_port/src/eor_original_frontend_exit.h").read_text()
        restore=view.split("bool Restore(Read&",1)[1].split("bool Show(",1)[0]
        self.assertIn("RootStillOwned(read,false)",restore)
        self.assertIn("OriginalPcTextSlotStillOwned(*slot,read)",restore)
        self.assertIn("WriteStillOwnedPcWidget(owned,",restore)
        self.assertIn("RestoreSlotComplete(owned(),painted && visibility)",restore)
        show=view.split("bool Show(",1)[1].split(" private:",1)[0]
        self.assertIn("Owned(read) && (!HasTitleRow() || TitleStillOwned(read))",show)
        self.assertEqual(show.count("WriteStillOwnedPcWidget(owned,"),2)
        body=show.split("if(HasTitleRow()) {",1)[1]
        self.assertNotIn("PaintOriginalPcTextIfChanged(",body)
        self.assertNotIn("hide(",body)
    def test_native_frontend_exit_retries_title_without_duplicate_creation(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        attach=bridge.split("bool TryAttachOriginalFrontendTitle(",1)[1].split("bool InstallOriginalFrontendExit(",1)[0]
        self.assertIn("g_frontend_exit_view.Owned(read)",attach)
        self.assertLess(attach.index('find(root,ui::WidgetSymbol("NativePC_ExitChoice"))'),
                        attach.index("creator.CreateFrontendExitRow"))
        self.assertIn("g_frontend_exit_view.AttachTitle",attach)
        tick=bridge.split("bool TickOriginalFrontendExit(",1)[1].split("const auto down=",1)[0]
        self.assertIn("now>g_frontend_title_retry_until",tick)
        self.assertIn("g_frontend_title_retry_next=now+100u",tick)
        self.assertIn("g_frontend_exit_state.Mode()==ui::FrontendExitMode::Idle",tick)
        self.assertIn("TryAttachOriginalFrontendTitle(scratch,g_frontend_exit_view.Owner(),read)",tick)
        self.assertIn("PaintFrontendExit(scratch,read)",tick)

    def test_confirmed_pc_exit_uses_real_notification_response_before_cleanup(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        body=bridge.split("bool CompleteFrontendNotification(",1)[1].split("void ForgetFrontendExit()",1)[0]
        self.assertIn('if(!g_frontend_notification.RequestOwned(read))return fail("request-owner");', body)
        self.assertLess(body.index('if(!g_frontend_notification.RequestOwned(read))return fail("request-owner");'),
                        body.index("kNotificationAccept"))
        self.assertIn('!g_frontend_notification.RequestOwned(read))return fail("commit-owner")', body)
        self.assertLess(body.index("OriginalNotificationMayDeliver(*reply)"),body.index("hulk::GameWindowRequestClose()"))
        self.assertLess(body.index("kNotificationCommitResponse"),body.index("OriginalNotificationCommitted(*reply,result)"))
        self.assertLess(body.index("OriginalNotificationCommitted(*reply,result)"),body.index("hulk::GameWindowRequestClose()"))
        generator=(ROOT / "native_port/tools/gen_native_x_hooks.py").read_text()
        self.assertIn("pinned |= SOURCE_EOR_PC_MENU_CALLS | SOURCE_EOR_NOTIFICATION_CALLS",generator)
        self.assertLess(body.index("hulk::GameWindowRequestClose()"),body.index("kNotificationUpdate"))
        self.assertIn("if(update_now)(void)scratch.Invoke(ui::kNotificationUpdate",body)
        update=bridge.split("void DispatchOriginalNotificationUpdate(",1)[1].split("bool TickOriginalFrontendExit(",1)[0]
        self.assertIn("!g_pc_menu_dispatching",update)
        self.assertLess(update.index("OriginalNotificationMayDeliver(*reply)"),
                        update.index("CompleteFrontendNotification(scratch,read,std::nullopt,false)"))
        self.assertLess(update.index("CompleteFrontendNotification(scratch,read,std::nullopt,false)"),
                        update.index("(*original)(ctx,base);"))
        self.assertEqual(update.count("(*original)(ctx,base);"),1)
        self.assertLess(update.index("(*original)(ctx,base);"),update.index("PaintFrontendExit(scratch,read)"))
        self.assertIn('notification_update_hooks = ["8234B400"]',generator)
        self.assertIn("DispatchOriginalNotificationUpdate(ctx,base,&__imp__sub_##addr)",generator)
        opening=bridge.split("bool OpenFrontendNotification(",1)[1].split("bool CompleteFrontendNotification(",1)[0]
        self.assertLess(opening.index("kNotificationCreate"),opening.index("PaintFrontendNotification(scratch,read)"))
        self.assertLess(opening.index("PaintFrontendNotification(scratch,read)"),opening.index("kNotificationInitialize"))
        self.assertIn("VerifyOriginalNotificationAbi(read)",opening)
        self.assertIn("kNotificationQueue",opening)
        view=(ROOT / "native_port/src/eor_original_frontend_exit.h").read_text()
        self.assertNotIn("Exit to Windows?",view)
        self.assertNotIn("No (N / Esc)",view)

    def test_frontend_exit_never_owns_input_before_independent_title_exists(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        install=bridge.split("bool InstallOriginalFrontendExit(",1)[1].split("bool DispatchFrontendExit(",1)[0]
        pending=install.split("if(!TryAttachOriginalFrontendTitle(scratch,root,read))",1)[1].split("if(!PaintFrontendExit",1)[0]
        self.assertIn("return true;",pending)
        dispatch=bridge.split("bool DispatchFrontendExit(",1)[1].split("bool TickOriginalFrontendExit(",1)[0]
        self.assertIn("if(direct_method || !g_frontend_exit_view.HasTitleRow())return false;",dispatch)
        tick=bridge.split("bool TickOriginalFrontendExit(",1)[1]
        self.assertLess(tick.index("if(!g_frontend_exit_view.HasTitleRow() && !owned_modal)return false;"),
                        tick.index("const auto down="))
        view=(ROOT / "native_port/src/eor_original_frontend_exit.h").read_text()
        show=view.split("bool Show(",1)[1].split(" private:",1)[0]
        self.assertNotIn("Exit to Windows (Esc)",show)
        self.assertNotIn("Exit (Esc)",show)
        self.assertIn("set_text(back_.id.object,back_.text)",show)
        self.assertIn("set_hidden(back_.id.object,back_.hidden)",show)

    def test_optional_cloud_input_cannot_block_compiled_candidate_delivery(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        names = (
            "Compile independent Vulkan EoR Hulk under Windows (PRIVATE diagnostic logs)",
            "Verify source-free output ZIP",
            "Assemble versioned private game ZIP for cloud verification",
            "Deliver verified compiled candidate ZIP before optional cloud QA, PRIVATE only",
            "Prepare optional owner-only full game data for cloud visual test",
            "Verify original cloud game input before gameplay QA",
            "Free cloud Vulkan visual smoke test (not a Release certification)",
            "Save cloud visual diagnostics privately",
        )
        positions = []
        for name in names:
            matches = list(re.finditer(r"(?m)^      - name: " + re.escape(name) + r"[ \t]*$", workflow))
            self.assertEqual(len(matches), 1, name)
            positions.append(matches[0].start())
        self.assertEqual(positions, sorted(positions))

        package = workflow[positions[2]:positions[3]]
        delivery = workflow[positions[3]:positions[4]]
        prepare = workflow[positions[4]:positions[5]]
        verify = workflow[positions[5]:positions[6]]
        smoke = workflow[positions[6]:positions[7]]

        self.assertNotIn("gh release upload", package)
        self.assertIn("continue-on-error: true", prepare)
        self.assertIn("continue-on-error: true", verify)
        self.assertIn("steps.cloud_input_prepare.outcome == 'success'", verify)
        self.assertIn("steps.cloud_input_verify.outcome", smoke)
        self.assertIn("-HostOnly:$hostOnly", smoke)
        self.assertNotIn("continue-on-error: true", smoke)
        self.assertNotIn("continue-on-error: true", delivery)

        # Package validation and private publication are required.
        # No optional cloud input, GPU result or skipped QA may gate delivery.
        guards = re.findall(r"(?m)^        if: \$\{\{ (.+) \}\}[ \t]*$", delivery)
        self.assertEqual(len(guards), 1)
        self.assertCountEqual(
            [part.strip() for part in guards[0].split("&&")],
            [
                "success()",
                "!inputs.embedded_guest_sync",
                "steps.package_private_release.outcome == 'success'",
            ],
        )
        self.assertIn("gh release upload hulk-ci-input-on-publish $versioned --repo AD010/hulk-cloud", delivery)
        self.assertIn("ci/stage_hulk_private_eor_pack.py --verify-final $versioned", delivery)
        self.assertIn("gh api repos/AD010/hulk-cloud --jq '.private'", delivery)
        self.assertIn("Compiled candidate only;", delivery)
        self.assertLess(delivery.index("--verify-final $versioned"), delivery.index("gh release upload"))
        self.assertLess(delivery.index("Private candidate destination could not be verified"), delivery.index("gh release upload"))
        self.assertNotIn("--clobber", delivery)

        script = (ROOT / "ci/run_hulk_cloud_visual.ps1").read_text(encoding="utf-8")
        self.assertLess(script.index("if($HostOnly)"), script.index("$dataZip ="))
        self.assertIn("blocked_unverified_full_game_data", script)
        self.assertIn("if(-not $sourceGate){throw", script)

    @unittest.skipUnless(shutil.which("pwsh"), "PowerShell required for switch binding")
    def test_cloud_visual_invocation_binds_real_host_only_switch(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        smoke = workflow.split("- name: Free cloud Vulkan visual smoke test", 1)[1].split("- name:", 1)[0]
        invocation = textwrap.dedent(smoke.split("throw 'Cloud QA test configuration regression failed' }", 1)[1])
        script = (ROOT / "ci/run_hulk_cloud_visual.ps1").read_text(encoding="utf-8")
        parameters, separator, _ = script.partition("$ErrorActionPreference")
        self.assertTrue(separator)
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / "ci").mkdir()
            (root / "ci/run_hulk_cloud_visual.ps1").write_text(
                parameters + "Write-Output ('host-only=' + $HostOnly.IsPresent)", encoding="utf-8")
            for outcome in ("success", "failure", "skipped"):
                with self.subTest(outcome=outcome):
                    body = invocation.replace("${{ steps.cloud_input_verify.outcome }}", outcome)
                    entry = root / "invoke.ps1"
                    entry.write_text("$ErrorActionPreference='Stop'\n$env:GITHUB_WORKSPACE=$PWD.Path\n"
                                     "$env:RUNNER_TEMP=$PWD.Path\n" + body, encoding="utf-8")
                    result = subprocess.run(["pwsh", "-NoProfile", "-File", str(entry)], cwd=root,
                                            capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stderr)
                    self.assertIn("host-only=" + str(outcome != "success"), result.stdout)

    def test_windows_eor_only_link_excludes_compatibility_renderer(self):
        cmake=TARGET.read_text()
        self.assertIn('option(HULK_EOR_ONLY',cmake)
        # There are independent legacy-only blocks for the overlay and the
        # renderer. Locate the guarded link itself, not the first if().
        link_target='target_link_libraries(incredible_hulk PRIVATE native_x_renderer::native_x_renderer)'
        copy_runtime='native_x_renderer_copy_runtime(incredible_hulk)'
        legacy_blocks=re.findall(
            r"(?m)^[ \t]*if\(NOT HULK_EOR_ONLY\)[ \t]*\r?\n([\s\S]*?)^[ \t]*endif\(\)[ \t]*$",
            cmake)
        links=[block for block in legacy_blocks if link_target in block]
        self.assertEqual(len(links),1)
        self.assertEqual(cmake.count(link_target),1)
        self.assertEqual(cmake.count(copy_runtime),1)
        self.assertIn(copy_runtime,links[0])
        self.assertTrue(any("target_sources(incredible_hulk PRIVATE dev/legacy_native_x/pc_menu.cpp)" in block
                            for block in legacy_blocks))
        self.assertNotIn("target_sources(incredible_hulk PRIVATE dev/legacy_native_x/pc_menu.cpp)",links[0])
        self.assertIn('if(WIN32 AND NOT HULK_EOR_ONLY)',cmake)
        generator=(ROOT / "native_port/tools/gen_native_x_hooks.py").read_text()
        direct=generator.split('#if defined(HULK_EOR_ONLY)',1)[1].split('#else',1)[0]
        self.assertIn('CompiledSourceCall',direct)
        self.assertIn('FinishOriginalPresent()',direct)
        self.assertNotIn('native_x_renderer::detail',direct)
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        self.assertIn('#if !defined(HULK_EOR_ONLY)\n#include "device.h"',bridge)
        self.assertIn('void FinishOriginalPresent()',bridge)
        build=(ROOT / "native_port/BUILD_WINDOWS.ps1").read_text()
        self.assertIn("'-DHULK_EOR_ONLY=ON'",build)
        self.assertIn("Independent Windows Release unexpectedly contains NativeX compatibility renderer targets",build)
        # Release 209: the old blacklist text was removed when staging
        # switched to an exact allowlist. Check the stronger invariant.
        # Both runtime modes must use the same closed inventory for copying
        # and validation. The default Release still requires both DLLs.
        self.assertIn("$RuntimeDlls = @('rexruntime.dll')",build)
        self.assertIn("if (-not $EmbeddedGuestSync) { $RuntimeDlls += 'rexgpu-xenos.dll' }",build)
        self.assertIn("foreach ($dll in $RuntimeDlls)",build)
        self.assertIn("$ExpectedFiles = @('incredible_hulk.exe','incredible_hulk.toml') + $RuntimeDlls",build)
        self.assertEqual(len(re.findall(r"(?m)^\s*\$RuntimeDlls\s*=", build)),1)
        self.assertEqual(len(re.findall(r"(?m)^\s*\$ExpectedFiles\s*=", build)),1)
        self.assertIn("$ReleaseFiles.Count -ne $ExpectedFiles.Count",build)
        self.assertIn("$_.Length -eq 0",build)
        self.assertLess(build.index("$RuntimeDlls ="),build.index("foreach ($dll in $RuntimeDlls)"))
        self.assertLess(build.index("foreach ($dll in $RuntimeDlls)"),build.index("$ExpectedFiles ="))
        self.assertIn("$_.Name -cnotin $ExpectedFiles",build)
        self.assertNotIn("Get-ChildItem -LiteralPath $BuildDir -Filter '*.dll'",build)
        # The production host affinity policy shares a source tool with the
        # retired guest observer. Permit precisely the policy-only invocation;
        # a bare call or an additional invocation must still fail this gate.
        thread_patch_calls = [
            line.strip() for line in build.splitlines()
            if "patch_sdk_hulk_thread_probe.py" in line
            and "test_patch_sdk_hulk_thread_probe.py" not in line
            and not line.lstrip().startswith("#")
        ]
        self.assertEqual(thread_patch_calls, [
            "Invoke-Checked 'python' @((Join-Path (Split-Path $Source -Parent) "
            "'ci/patch_sdk_hulk_thread_probe.py'), $Sdk, '--affinity-policy') $Source"
        ])
        self.assertNotIn("'ci/patch_sdk_hulk_world_stream_trace.py'), $Sdk",build)
        self.assertIn("HULK_NATIVE_DILIGENT_SOURCE_DIR",cmake)
        self.assertIn("prepare_diligent_vulkan.py",cmake)
        self.assertIn("https://github.com/DiligentGraphics/DiligentCore.git",build)
        self.assertIn("if ($LegacyRendererQA)",build)
        self.assertIn('074060cfd1db73064d7a18cf40df86af6531520c',build)
        workflow=(ROOT / ".github/workflows/hulk-free-windows.yml").read_text()
        self.assertIn("-EorNative @syncArgs *> $log",workflow)
        self.assertIn("$syncArgs = @()",workflow)
        self.assertIn("if ($env:HULK_EMBEDDED_SYNC_QA -eq 'true') { $syncArgs += '-EmbeddedGuestSync' }",workflow)
        self.assertIn("if ($env:HULK_LEGACY_RENDERER_QA -eq '1')",workflow)
        prepare=(ROOT / "native_port/tools/prepare_diligent_vulkan.py").read_text()
        self.assertIn("diff_digest(root)",prepare)
        self.assertIn("reversed(applied)",prepare)
        self.assertIn("temporary.replace(stamp)",prepare)
        self.assertEqual(cmake.count("HULK_DILIGENT_PRESENT_RESULT=1"),2)

    def test_diligent_reviewed_patch_series_upgrade(self):
        # Exercise the actual installer with a synthetic pinned Git tree.
        # No original game files, external dependencies or network required.
        script=ROOT / "native_port/tools/prepare_diligent_vulkan.py"
        spec=importlib.util.spec_from_file_location("hulk_diligent_prepare_test",script)
        prepare=importlib.util.module_from_spec(spec)
        spec.loader.exec_module(prepare)
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            repo=root / "repo"
            repo.mkdir()
            patches_dir=root / "patches"
            patches_dir.mkdir()
            def git(*args):
                return subprocess.run(["git","-C",str(repo),*args],check=True,
                                      capture_output=True).stdout
            def commit():
                git("-c","user.name=Hulk test","-c","user.email=test@example.invalid",
                    "-c","commit.gpgsign=false","commit","-qm","fixture")
            git("init","-q")
            git("config","core.autocrlf","false")
            source=repo / "fixture.txt"
            def put(value):
                source.write_bytes(f"depth {value}\n".encode("ascii"))
            put(0)
            git("add","fixture.txt")
            commit()
            pin=git("rev-parse","HEAD").decode().strip()
            # Use the reviewed series' names, but synthetic payloads so the
            # upgrade and rollback exercise real git without SDK downloads.
            names=[patch.name for patch in sorted(prepare.PATCHES.glob("*.patch"))]
            self.assertEqual(len(names),13)
            patches=[]
            for i,name in enumerate(names,1):
                put(i)
                patch=patches_dir / name
                patch.write_bytes(git("diff","--binary","--no-ext-diff"))
                patches.append(patch)
                git("add","fixture.txt")
                commit()
            stamp=repo / ".git" / "hulk-vulkan-patches.stamp"
            def reset_to(count):
                git("reset","--hard",pin)
                if stamp.exists(): stamp.unlink()
                for patch in patches[:count]:
                    git("apply",str(patch))
                if count:
                    stamp.write_text(prepare.series_digest(patches[:count])+"\n"+
                                     prepare.diff_digest(repo)+"\n",encoding="ascii")
            with mock.patch.object(prepare,"PIN",pin), mock.patch.object(prepare,"PATCHES",patches_dir), \
                 mock.patch.object(prepare.sys,"argv",[str(script),str(repo)]):
                for count in (0,9,10,11,12):
                    with self.subTest(previous_patches=count):
                        reset_to(count)
                        prepare.main()
                        self.assertEqual(source.read_bytes(),f"depth {len(names)}\n".encode("ascii"))
                        self.assertEqual(stamp.read_text().strip(),prepare.series_digest(patches)+"\n"+prepare.diff_digest(repo))
                        before=stamp.read_bytes()
                        prepare.main()
                        self.assertEqual(stamp.read_bytes(),before)
                reset_to(10)
                before=stamp.read_bytes()
                put(99)
                with self.assertRaisesRegex(SystemExit,"unreviewed tracked changes"):
                    prepare.main()
                self.assertEqual(source.read_bytes(),b"depth 99\n")
                self.assertEqual(stamp.read_bytes(),before)
                reset_to(8)
                with self.assertRaisesRegex(SystemExit,"unreviewed tracked changes"):
                    prepare.main()
                self.assertEqual(source.read_bytes(),b"depth 8\n")
                reset_to(10)
                before=stamp.read_bytes()
                patches[-1].write_bytes(b"invalid patch\n")
                with self.assertRaises(subprocess.CalledProcessError):
                    prepare.main()
                self.assertEqual(source.read_bytes(),b"depth 10\n")
                self.assertEqual(stamp.read_bytes(),before)

    def test_native_win32_acquires_backbuffer_only_at_presentation(self):
        host=(ROOT / "native_port/src/eor_win32_vulkan_host.cpp").read_text()
        resize=host.split("bool EorWin32VulkanHost::ResizeToClient()",1)[1].split("bool EorWin32VulkanHost::Present(",1)[0]
        self.assertNotIn("state_->swapchain->GetCurrentBackBufferRTV()",resize)
        self.assertIn("return actual.Width==w && actual.Height==h;",resize)
        color=host.split("bool EorWin32VulkanHost::PresentOriginalColor(",1)[1].split("void EorWin32VulkanHost::Shutdown()",1)[0]
        self.assertLess(color.index("GetCurrentBackBufferRTV()"),color.index("const auto& acquired="))
        self.assertLess(color.index("if(!current || acquired.Width"),color.index("state_->color_transfer.Copy("))
        # The acquired image must still be the same after the GPU copy and
        # any QA readback. Calling the generic Present helper can acquire
        # another RTV, so verify the direct submission and its ordering.
        copy=color.index("state_->color_transfer.Copy(")
        identity=color.index("GetCurrentBackBufferRTV()!=acquired_view.RawPtr()")
        submit=color.index("state_->swapchain->Present(vsync?1u:0u)")
        self.assertLess(color.index("acquired_view{current}"),copy)
        self.assertLess(copy,identity)
        self.assertLess(identity,color.index("acquired_view.Release()"))
        self.assertLess(color.index("acquired_view.Release()"),submit)
        self.assertLess(identity,submit)
        self.assertLess(submit,color.index("state_->vulkan_swapchain->GetLastPresentResult()"))
        self.assertLess(color.index("if(result!=VK_SUCCESS && result!=VK_SUBOPTIMAL_KHR)return false;"),
                        color.index("state_->capture.Save(evidence)"))
        self.assertLess(submit,color.index("state_->capture.Save(evidence)"))
        self.assertNotIn("Present(vsync);",color)

    def test_full_world_mips_require_source_and_translated_shader_proof(self):
        root=ROOT / "native_port/src"
        backend=(root / "eor_diligent_aot_backend.cpp").read_text()
        binder=(root / "eor_diligent_material_textures.cpp").read_text()
        source=(root / "eor_original_virtual_shader_identity.cpp").read_text()
        bank=(root / "eor_spirv_bank.cpp").read_text()
        self.assertIn("world && mip_program && mip_program->scalar_implicit_texture_samples",backend)
        self.assertIn("(controls->implicit_2d_slots&bit)!=0",backend)
        self.assertIn("gradient_helper?0u:static_cast<uint16_t>(controls.sampled_slots&~unsafe_implicit)",source)
        self.assertIn("blob.scalar_implicit_texture_samples=OnlyImplicitTextureSamples(blob.spirv)",bank)
        self.assertIn("texture.MipSuffixSRV(native_mips.window.base,native_mips.window.count)",binder)
        self.assertIn("!texture.original_runtime_texture_guest_object && !verified_pc_prompt",binder)
        self.assertIn("!xbox_gamma_lowered && !force_point && linear && mip==1u",binder)
        for file in ("native_pc_menu_rows.h","native_pc_menu_actions.h","native_pc_options_store.cpp","eor_xdk_hook_bridge.cpp"):
            self.assertIn('"hulk_world_full_mips"',(root / file).read_text())

    def test_native_spatial_aa_has_real_present_consumer(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        host=(ROOT / "native_port/src/eor_win32_vulkan_host.cpp").read_text()
        transfer=(ROOT / "native_port/src/eor_vulkan_color_transfer.cpp").read_text()
        rows=(ROOT / "native_port/src/native_pc_menu_rows.h").read_text()
        actions=(ROOT / "native_port/src/native_pc_menu_actions.h").read_text()
        store=(ROOT / "native_port/src/native_pc_options_store.cpp").read_text()
        self.assertIn('REXCVAR_DEFINE_BOOL(hulk_eor_spatial_aa,true',bridge)
        self.assertIn('const bool requested=rex::cvar::Query<bool>("hulk_eor_spatial_aa")',bridge)
        self.assertIn('window->SetSpatialAa(requested)',bridge)
        self.assertIn('presented && requested && window->SpatialAaUnavailable()',bridge)
        self.assertIn('state_->color_transfer.SpatialAaUnavailable()',host)
        self.assertIn('spatial_aa_unavailable_=false;',transfer)
        self.assertLess(transfer.index('if(DrawSpatialAa(source,destination))'),transfer.index('spatial_aa_unavailable_=true;'))
        self.assertIn('SetFlagByName("hulk_eor_spatial_aa","false")',bridge)
        self.assertIn('state_->color_transfer.Copy(source,current,state_->spatial_aa)',host)
        self.assertIn('if(DrawSpatialAa(source,destination))',transfer)
        self.assertIn('spatial_aa_applied_=true;return true;',transfer)
        draw=transfer.split("bool VulkanColorTransfer::DrawSpatialAa(",1)[1].split("bool VulkanColorTransfer::Copy(",1)[0]
        self.assertNotIn("return false;",draw.split("context_->SetRenderTargets(",1)[1])
        self.assertIn('BuildNativeSpatialAaSpirv()',transfer)
        self.assertIn('context_->Draw(DrawAttribs{3,DRAW_FLAG_NONE});',transfer)
        for content in (rows,actions,store):
            self.assertIn('"hulk_eor_spatial_aa"',content)

    def test_original_pc_settings_retries_only_authenticated_enter(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        retry=bridge.split("void RetryOriginalPcSettingsEntry(",1)[1].split("bool InstallOriginalFrontendExit(",1)[0]
        self.assertIn("OriginalPcOwnerStillOwned(candidate.owner,read)",retry)
        self.assertIn("now>candidate.expires",retry)
        self.assertLess(retry.index("if(candidate.base!=base)"),retry.index("OriginalPcOwnerStillOwned(candidate.owner,read)"))
        self.assertLess(retry.index("if(now<candidate.next)return;"),retry.index("OriginalPcOwnerStillOwned(candidate.owner,read)"))
        self.assertIn("if(!flags || (*flags&0x20000000u))return;",retry)
        self.assertIn("g_original_pc_page_view.Active()",retry)
        self.assertIn("VerifySettingsEventAbi(read)",retry)
        self.assertIn("InstallOriginalPcSettingsShortcut(base,root,*row,read,paint)",retry)
        install=bridge.split("bool InstallOriginalPcSettingsShortcut(",1)[1].split("struct PendingOriginalPcSettings",1)[0]
        self.assertIn("g_original_pc_storage_menu.EnterOwned(root,row.object,paint,owned)",install)
        self.assertIn("OriginalPcOwnerStillOwned(*a,read)",install)
        self.assertIn("OriginalPcOwnerStillOwned(*b,read)",install)
        self.assertLess(install.index("EnterOwned("),install.index("g_pc_settings_shortcut={base,*a,*b};"))
        dispatch=bridge.split("void DispatchOriginalPcMenu(",1)[1].split("CaptureOriginalCameraMenuOption(",1)[0]
        self.assertLess(dispatch.index("OriginalSettingsEntrySucceeded(direct_method,ctx.r3.u32)"),
                        dispatch.index("g_pending_pc_settings={base,*owner,now+3000u,now+100u}"))
        self.assertIn("event->event==ui::PcEvent::Back",dispatch)
        self.assertIn("RetryOriginalPcSettingsEntry(ctx,base,read)",bridge)

    def test_existing_native_menu_does_not_require_unused_construction_abi(self):
        widget=(ROOT / "native_port/src/eor_original_widget_api.h").read_text()
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        existing=widget.split("bool VerifyExistingWidgetAbi(",1)[1].split("struct OriginalWidgetIdentity",1)[0]
        self.assertIn("kWidgetCodePins[1],kWidgetCodePins[9]",existing)
        self.assertIn("!creation_allowed_ ||",widget)
        self.assertIn("OriginalWidgetApi api(read,invoke,true)",bridge)
        self.assertIn("native PC settings entry installed",bridge)
        self.assertIn("original StorageOption row hidden",bridge)

    def test_native_backend_resets_viewport_and_scissor_per_actual_eor_draw(self):
        source=(ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text()
        start=source.index("bool DiligentEorDirectBackend::DrawIndexed(")
        end=source.index("bool DiligentEorDirectBackend::ResolveScene(",start)
        render=source[start:end]
        preflight=source[source.index("bool DiligentEorDirectBackend::PreflightOriginalScene("):start]
        self.assertIn("VerifiedOriginalViewSpace::OriginalAspectHud",preflight)
        self.assertIn("native::MapOriginalRasterWindow(",preflight)
        # The dense source-ordinal table replaces the old map iterator.
        # Keep exact source-frame ownership and per-Draw raster validation.
        self.assertIn("draw.source_frame!=s.prepared_frame",render)
        self.assertIn("draw.source_ordinal>=s.packed_constants.size()",render)
        self.assertIn("const auto& constants=s.packed_constants[draw.source_ordinal];",render)
        self.assertIn("const auto& raster=constants.raster;",render)
        self.assertLess(render.index("draw.source_ordinal>=s.packed_constants.size()"),
                        render.index("s.packed_constants[draw.source_ordinal]"))
        self.assertLess(render.index("const auto& raster=constants.raster;"),
                        render.index("SetViewports("))
        self.assertIn("raster.min_depth,raster.max_depth",render)
        self.assertIn("s.context->SetViewports(1,&original_viewport",render)
        self.assertIn("s.context->SetScissorRects(1,&original_scissor",render)
        self.assertLess(render.index("SetViewports("),
                        render.index("SetPipelineState("))
        self.assertNotIn("if(s.frame.widescreen_camera) {",render)

    def test_opt_in_original_xdk_capture_preserves_every_vertex_stream(self):
        src=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        header=(ROOT / "native_port/src/eor_xdk_draw_capture.h").read_text()
        geo=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        self.assertIn("source_vertex_streams{}",header)
        self.assertIn("draw.source_vertex_streams[slot]=g_original_buffers.Capture(",src)
        self.assertIn("draw.source_vb0=draw.source_vertex_streams[0]",src)
        self.assertIn("draw.source_vertex_streams={};",src)
        # Under the fixed per-Present budget the required indexed buffer
        # MUST be captured ahead of stale secondary vertex bindings.
        start=src.index("void CapturePpcDraw(")
        end=src.index("void CapturePpcCommand(",start)
        capture=src[start:end]
        self.assertLess(capture.index("draw.source_ib=SourceIndexBuffer("),
                        capture.index("if(streams&1u)capture_stream(0)"))
        self.assertLess(capture.index("HasRequiredReplayIndexPayload(draw)"),
                        capture.index("if(streams&1u)capture_stream(0)"))
        self.assertLess(capture.index("draw.source_ib=SourceIndexBuffer("),
                        capture.index("for(uint32_t slot=1;"))
        self.assertIn("call.source_vertex_streams[slot]",geo)
        self.assertIn("source_streams_present=false;break;",geo)
        self.assertIn("if(!source_streams_present)continue;",geo)

    def test_live_original_mesh_cache_is_keyed_to_guest_buffer_generations(self):
        source=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        producer=(ROOT / "native_port/src/eor_live_material_producer.h").read_text()
        self.assertIn("mesh_lookup.Find(call)",producer)
        self.assertIn("mesh_lookup.Find(call)",source)
        self.assertLess(source.index("matches.find(key)"),
                        source.index("exact=IdentifyExactOriginalGuestMesh(call,residents_)"))
        self.assertIn("reinterpret_cast<uintptr_t>(call.source_vb0.get())",source)
        self.assertIn("reinterpret_cast<uintptr_t>(call.source_ib.get())",source)
        self.assertIn("call.gpr[1],call.gpr[2],call.gpr[3],call.gpr[4]",source)
        self.assertIn("BindVerifiedArchiveDrawAtCall(source,ordinal,witness",producer)

    def test_native_worker_fallback_only_suppressed_after_gpu_begin_attempt(self):
        bridge = (ROOT / "native_port/src/eor_aot_draw_bridge.cpp").read_text()
        worker = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        source = (ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        begin = bridge.split("bool BeginScene(native::Size size,uint32_t samples) override {", 1)[1]
        begin = begin.split("void AbortScene()", 1)[0]
        self.assertLess(begin.index("if(scene_begin_attempted_)*scene_begin_attempted_=true;"),
                        begin.index("return target_.BeginScene(size,samples);"))
        replay = bridge.split("void ReplayAotScene(", 1)[1]
        self.assertLess(replay.index("if(scene_begin_attempted)*scene_begin_attempted=false;"),
                        replay.index("native::ReplayNativeScene(frame,commands,forward)"))
        for preflight in ("target_.PreflightOriginalScene(draws_.first(first))",
                          "target_.PreflightOriginalOpenClearPrefix(prefix)",
                          "target_.PreflightOriginalClearOnlyScene(*source_)"):
            self.assertLess(begin.index(preflight), begin.index("if(!prepared)"))
        self.assertLess(begin.index("if(!prepared)"),
                        begin.index("if(scene_begin_attempted_)*scene_begin_attempted_=true;"))
        self.assertIn("throw std::runtime_error(detail && *detail?detail:", begin)
        worker = worker.split("bool ReplayNextVerifiedPpcFrame(", 1)[1]
        worker = worker.split("void CapturePpcDraw(", 1)[0]
        self.assertNotIn("if(reached_gpu)*reached_gpu=true;", worker)
        self.assertIn("reached_gpu);", worker)
        self.assertIn("&captured,scene_begin_attempted);", source)
        self.assertIn("bank,effects,reflection,backend,scene_begin_attempted);", source)

    def test_native_index_window_uses_immutable_block_extrema(self):
        backend = (ROOT / "native_port/src/eor_diligent_mesh_buffers.cpp").read_text()
        upload = backend.split("uint64_t DiligentMeshUploadBackend::UploadIndices(", 1)[1]
        upload = upload.split("uint64_t DiligentMeshUploadBackend::UploadDecodedAttributes(", 1)[0]
        window = backend.split("bool DiligentMeshUploadBackend::IndexWindowInRange(", 1)[1]
        window = window.split("size_t DiligentMeshUploadBackend::LiveBufferCount(", 1)[0]
        self.assertIn("mirror.assign(v.begin(),v.end());", upload)
        self.assertIn("extrema.emplace_back(*bounds.first,*bounds.second);", upload)
        self.assertIn("std::shared_ptr<const IndexMetadata> indices;", backend)
        self.assertIn("auto& extrema=metadata->index_block_extrema;", upload)
        self.assertIn("record.indices=metadata;", upload)
        self.assertIn("state_->index_metadata.insert_or_assign(physical,metadata)", upload)
        self.assertIn("record.indices=std::move(shared);", upload)
        self.assertIn("const auto& metadata=*it->second.indices;", window)
        self.assertIn("const auto& indices=metadata.immutable_indices;", window)
        self.assertIn("count>indices.size()-first", window)
        self.assertIn("pos%kIndexBlockElements!=0", window)
        self.assertIn("metadata.index_block_extrema[pos/kIndexBlockElements]", window)
        self.assertIn("int64_t(minimum)+base>=0", window)

    def test_native_eor_dense_constants_keep_exact_frame_ordinal(self):
        backend = (ROOT / "native_port/src/eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        state = (ROOT / "native_port/src/eor_diligent_backend_state.h").read_text(encoding="utf-8")
        self.assertIn("std::vector<PackedConstants> packed_constants;", state)
        prepare = backend.split("bool DiligentEorDirectBackend::PreflightOriginalScene(", 1)[1]
        prepare = prepare.split("bool DiligentEorDirectBackend::BeginScene(", 1)[0]
        self.assertIn("d.source_ordinal!=next_original_ordinal", prepare)
        self.assertIn("d.source_ordinal!=size_t(first)+prepared_constants.size()", prepare)
        self.assertIn("prepared_constants.at(item.draw.source_ordinal-first)", prepare)
        self.assertIn("first!=s.packed_constants.size()", prepare)
        self.assertIn("first!=s.recorded_draws", prepare)
        self.assertIn("for(auto& packed:prepared_constants)s.packed_constants.push_back(std::move(packed));", prepare)
        self.assertIn("prepared_constants.reserve(draws.size())", prepare)
        self.assertIn("prepared_constants.push_back(std::move(packed));", prepare)
        self.assertIn("item.draw.source_frame!=captured_frame", prepare)
        self.assertLess(prepare.index("s.packed_constants=std::move(prepared_constants)"),
                        prepare.index("s.frame_preflight_ready=true"))
        draw = backend.split("bool DiligentEorDirectBackend::DrawIndexed(", 1)[1]
        self.assertIn("draw.source_frame!=s.prepared_frame", draw)
        self.assertIn("draw.source_ordinal>=s.packed_constants.size()", draw)
        self.assertLess(draw.index("draw.source_ordinal>=s.packed_constants.size()"),
                        draw.index("s.packed_constants[draw.source_ordinal]"))
        self.assertNotIn("s.packed_constants.find(", draw)

    def test_native_eor_one_present_attempt_per_source_frame(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        state = (ROOT / "native_port/src/eor_diligent_backend_state.h").read_text(encoding="utf-8")
        self.assertIn("bool composite_attempted=false;", state)
        for name, end in (("BeginScene", "AbortScene"),
                          ("AbortScene", "BindOriginalSurface")):
            segment = backend.split(
                f"void DiligentEorDirectBackend::{name}(", 1)[1] if name == "AbortScene" else backend.split(
                "bool DiligentEorDirectBackend::BeginScene(", 1)[1]
            segment = segment.split(f"DiligentEorDirectBackend::{end}(", 1)[0]
            self.assertIn("s.composite_attempted=false;", segment)
        present = backend.split(
            "bool DiligentEorDirectBackend::Composite(", 1)[1]
        self.assertIn("s.composite_attempted ||", present)
        self.assertLess(present.index("s.composite_attempted ||"),
                        present.index("s.scene.ResolvedColorSRV()"))
        self.assertLess(present.index("if(!image)return false;"),
                        present.index("s.composite_attempted=true;"))
        self.assertLess(present.index("s.composite_attempted=true;"),
                        present.index("s.composite(image,dest,output)"))
        self.assertLess(present.index("s.composite(image,dest,output)"),
                        present.index("s.scene_open=false;"))

    def test_live_vulkan_resolve_waits_for_original_source_resolve(self):
        backend = (ROOT / "native_port" / "src" /
                   "eor_diligent_aot_backend.cpp").read_text(encoding="utf-8")
        resolve = backend.split("bool DiligentEorDirectBackend::ResolveScene(", 1)[1]
        resolve = resolve.split("bool DiligentEorDirectBackend::Composite(", 1)[0]
        self.assertIn("s.source_timeline_active && !s.source_resolve_recorded", resolve)
        self.assertLess(resolve.index("!s.source_resolve_recorded"),
                        resolve.index("s.scene.ResolveScene()"))

    def test_draw_identity_checked_before_replaying_xdk_gpu_side_effects(self):
        bridge = (ROOT / "native_port" / "src" /
                  "eor_aot_draw_bridge.cpp").read_text(encoding="utf-8")
        draw = bridge.split("bool DrawIndexed(const native::IndexedDraw& draw) override {", 1)[1]
        draw = draw.split("bool ResolveScene(", 1)[0]
        self.assertLess(draw.index("EoR command/shader sequence mismatch"),
                        draw.index("if(!ReplayBeforeDraw(draw))"),
                        "Unmatched Draw must not replay XDK GPU commands")

    def test_shader_evidence_checked_before_live_xdk_replay(self):
        bridge = (ROOT / "native_port" / "src" /
                  "eor_aot_draw_bridge.cpp").read_text(encoding="utf-8")
        draw = bridge.split("bool DrawIndexed(const native::IndexedDraw& draw) override {", 1)[1]
        draw = draw.split("bool ResolveScene(", 1)[0]
        self.assertLess(draw.index("Unknown original Xenos shader or constant layout"),
                        draw.index("if(!ReplayBeforeDraw(draw))"),
                        "Unknown shader or reflection must not mutate live GPU state")
        self.assertLess(draw.index("if(!ReplayBeforeDraw(draw))"),
                        draw.index("++position_"),
                        "Rejected source chronology must not consume a paired Draw")

    def test_msvc_shared_regression_objects_preserve_independent_tests(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        step = workflow.split("      - name: Compile and run native EoR Windows C++ regressions\n", 1)[1].split("\n      - name:", 1)[0]
        helper = (ROOT / "ci/hulk_msvc_regression_objects.ps1").read_text(encoding="utf-8")
        self.assertIn(". ./ci/hulk_msvc_regression_objects.ps1", step)
        self.assertGreaterEqual(step.count("Invoke-HulkRegressionCl "), 50)
        self.assertNotIn("& cl.exe ", step)
        self.assertIn("if (-not $canReuse)", helper)
        self.assertIn("& $script:HulkRegressionCl @original", helper)
        self.assertIn("& $script:HulkRegressionCl @flags /c $source", helper)
        self.assertIn("if ($rc -ne 0)", helper)
        self.assertIn("& $script:HulkRegressionCl @link", helper)
        self.assertIn("$global:LASTEXITCODE = $LASTEXITCODE", helper)
        self.assertIn("$cppFailures.Count -gt 0", step)

    def test_decoded_original_mesh_attribute_link_dependencies(self):
        workflow = WORKFLOW.read_text(encoding="utf-8")
        for call in workflow.split("'native_port/src/eor_native_mesh_upload.cpp',")[1:]:
            self.assertIn("'native_port/src/eor_native_attributes.cpp',",
                          re.split(r"& cl\.exe|Invoke-HulkRegressionCl", call, maxsplit=1)[0])
        native = (ROOT / "native_port" / "src" /
                  "eor_diligent_backend_materials.cpp").read_text(encoding="utf-8")
        upload = (ROOT / "native_port" / "src" /
                  "eor_native_mesh_upload.cpp").read_text(encoding="utf-8")
        self.assertIn("mesh.decoded_attribute_buffers", native)
        self.assertIn("const auto& layout=layouts[i][j];", upload)
        self.assertIn("DecodeVerifiedAttribute(meshes[i],layout)", upload)
        self.assertIn("backend.UploadDecodedIntegerAttributes(indices)", upload)
        self.assertIn("backend.UploadDecodedAttributes(decoded[mesh_id][i])", upload)

    def test_shader_constant_packer_is_both_linked_and_tested(self):
        cmake = TARGET.read_text(encoding="utf-8")
        workflow = WORKFLOW.read_text(encoding="utf-8")
        self.assertIn("src/eor_native_shader_constants.cpp", cmake)
        self.assertIn("native_port/src/eor_native_shader_constants.cpp", workflow)
        self.assertIn("ci/eor_native_shader_constants_test.cpp", workflow)


    def test_live_game_loads_matching_private_original_pass_and_shader_registers(self):
        app = (ROOT / "native_port" / "src" / "incredible_hulk_app.h").read_text(encoding="utf-8")
        for input_name in ("hulk_shader_bank.bin", "hulk_effect_ledger.bin",
                           "hulk_shader_reflection.bin"):
            self.assertIn(input_name, app)
        self.assertIn("effects->Load(private_effects);", app)
        self.assertIn("reflection->Load(private_reflection);", app)
        self.assertIn("effects->ShaderCount() != bank->expected()", app)
        self.assertIn("reflection->size() != bank->expected()", app)
        # All private products must validate before they can be published as
        # one coherent material/pass/shader set at actual game initialization.
        self.assertLess(app.index("reflection->size() != bank->expected()"),
                        app.index("eor_effects_ = std::move(effects);"))
        self.assertLess(app.index("eor_reflection_ = std::move(reflection);"),
                        app.index("eor_aot_ = std::move(bank);"))
        self.assertIn("eor_reflection_.reset();", app)
        self.assertIn("eor_effects_.reset();", app)
        self.assertNotIn("ReplayAotScene(", app,
                         "A bank without verified EoR draw ABI is NOT a real game frame")

    def test_verified_original_models_are_handed_to_live_vulkan_worker(self):
        bridge=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        header=(ROOT / "native_port/src/eor_xdk_hook_bridge.h").read_text()
        source=(ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text()
        streamer=(ROOT / "native_port/src/eor_native_world_stream.cpp").read_text()
        fn=bridge.split("bool InstallVerifiedWorkerEorFrameWithResidents(",1)[1]
        fn=fn.split("void ClearVerifiedWorkerEorFrame()",1)[0]
        self.assertIn("InstallVerifiedWorkerEorFrameWithResidents(", header)
        self.assertIn("native::RetainVerifiedOriginalFrameResidents(", fn)
        self.assertIn("g_frames_for_native.Peek()", fn)
        self.assertIn("source->sequence!=frame->original_frame_sequence", fn)
        self.assertIn("complete->residents=std::move(residents)", fn)
        self.assertIn("InstallVerifiedWorkerEorFrame(std::move(complete))", fn)
        self.assertIn("ResolveCapturedResourceDraws(frame,witnesses,borrowed)", source)
        self.assertIn("std::shared_ptr<const model::UploadedOriginalModel>", source)
        self.assertIn("ResidentShared(uint32_t hash)", streamer)
        self.assertLess(fn.index("native::RetainVerifiedOriginalFrameResidents("),
                        fn.index("InstallVerifiedWorkerEorFrame(std::move(complete))"))

    def test_private_shader_pack_reaches_existing_gpu_worker(self):
        game = (ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        header = (ROOT / "native_port/src/eor_xdk_hook_bridge.h").read_text()
        self.assertIn("auto bank = std::make_shared<hulk::eor::aot::ShaderBank>();", game)
        self.assertIn("auto effects = std::make_shared<hulk::eor::aot::EffectCatalog>();", game)
        self.assertIn("auto reflection = std::make_shared<hulk::eor::aot::ReflectionBank>();", game)
        self.assertIn("InstallVerifiedSourceShaderPack(", game)
        self.assertIn("InstallVerifiedSourceShaderPack(", header)
        self.assertIn("InstallVerifiedSourceShaderPack(", bridge)
        self.assertIn("g_offline_shader_pack=OfflineShaderPack{", bridge)
        self.assertIn("g_verified_worker_frame.reset();", bridge)
        self.assertIn("complete->shaders=pack.shaders;", bridge)
        self.assertIn("complete->effects=pack.effects;", bridge)
        self.assertIn("complete->reflection=pack.reflection;", bridge)
        self.assertIn("ClearVerifiedSourceShaderPack();", game)
        self.assertLess(game.index("InstallVerifiedSourceShaderPack("),
                        game.index("hulk::NativeXInitialize(",
                                   game.index("InstallVerifiedSourceShaderPack(")))
        self.assertNotIn("make_unique<hulk::eor::aot::ShaderBank>", game)
        self.assertIn("frame->witnesses.empty() || frame->residents.empty()", bridge)

    def test_diagnostic_eor_optin_uses_single_immediate_host_present(self):
        game = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        toml = (ROOT / "native_port/incredible_hulk.toml").read_text()
        upstream = (ROOT / "ci/patch_native_x_hulk_present_semantics.py").read_text()
        self.assertNotIn("native_x_renderer_present_with_swaps", toml)
        self.assertIn("hulk_eor_exclusive_vulkan = true", toml)
        self.assertIn('const bool requested_eor = rex::cvar::Query<bool>("hulk_eor_vulkan_replay");', game)
        self.assertIn('rex::cvar::SetFlagByName("hulk_eor_xdk_capture","true");', game)
        self.assertIn('rex::cvar::SetFlagByName("native_x_renderer_present_with_swaps","false");', game)
        self.assertIn("eor_worker_allowed ? &hulk::eor::xdk::TryWorkerEorFrame : nullptr", game)
        self.assertIn("!g_present_with_swaps && !g_frame_generation", upstream)

    def test_active_native_vulkan_worker_reaches_original_ppc_replay(self):
        hook = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        header = (ROOT / "native_port/src/eor_xdk_hook_bridge.h").read_text()
        game = (ROOT / "native_port/dev/legacy_native_x/native_x_renderer_hulk.cpp").read_text()
        app = (ROOT / "native_port/src/incredible_hulk_app.h").read_text()
        begin = game.index("native_x_renderer::SetHulkEorPresentCallback(")
        launch = game.index("native_x_renderer::Initialize(", begin)
        self.assertLess(begin, launch)
        self.assertIn("&hulk::eor::xdk::TryWorkerEorFrame", game)
        self.assertIn("native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(", header)
        self.assertIn("g_verified_worker_frame", hook)
        self.assertIn("ready->device!=&host", hook)
        self.assertIn("desc.Width!=ready->output.backbuffer.width", hook)
        worker = hook.split("native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(",1)[1]
        self.assertIn("ReplayNextVerifiedPpcFrame(", worker)
        self.assertIn("Result::kBackbufferReady", worker)
        self.assertIn("Result::kFailedAfterGpu", worker)
        self.assertIn("Result::kNotReady", worker)
        self.assertIn("ready->witnesses,ready->output,residents,", worker)
        self.assertIn("original_frame_sequence", header)
        self.assertIn("source_sequence!=ready->original_frame_sequence", worker)
        self.assertIn("original.native_draw.original_frame_sequence ==", hook)
        self.assertLess(worker.index("source_snapshot.reset();"),
                        worker.index("g_frames_for_native.DiscardIfSequence(source_sequence)"))
        self.assertLess(worker.index("g_frames_for_native.DiscardIfSequence(source_sequence)"),
                        worker.index("ReplayNextVerifiedPpcFrame("))
        self.assertNotIn("if(lost)return Result::kNotReady", worker)
        self.assertIn("native_x_renderer::SetHulkEorPresentCallback(nullptr);", app)
        self.assertIn("ClearVerifiedWorkerEorFrame();", app)

    def test_live_replay_denies_black_frame_on_clean_preflight_failure(self):
        bridge = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        header = (ROOT / "native_port/src/eor_xdk_hook_bridge.h").read_text()
        replay = bridge.split("bool ReplayNextVerifiedPpcFrame(", 1)[1]
        replay = replay.split("void CapturePpcDraw(", 1)[0]
        worker = bridge.split("native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(", 1)[1]
        self.assertIn("bool* reached_gpu=nullptr", header)
        self.assertIn("if(reached_gpu)*reached_gpu=false;", replay)
        # GPU mutation begins in the forwarding backend, after source
        # validation; setting true in this outer function would black-screen
        # harmless ownership rejections before BeginScene.
        self.assertNotIn("if(reached_gpu)*reached_gpu=true;", replay)
        self.assertLess(replay.index("if(reached_gpu)*reached_gpu=false;"),
                        replay.index("gpu.CanReplayOriginalXdkTimeline(*preview)"))
        self.assertLess(replay.index("g_frames_for_native.TakeIfSequence(sequence)"),
                        replay.index("native::ReplayDeliveredResourceScene("))
        self.assertIn("reached_gpu);", replay.split("native::ReplayDeliveredResourceScene(",1)[1])
        forwarding=(ROOT / "native_port/src/eor_aot_draw_bridge.cpp").read_text()
        begin=forwarding.split("bool BeginScene(",1)[1].split("\n  }",1)[0]
        self.assertLess(begin.index("if(scene_begin_attempted_)*scene_begin_attempted_=true;"),
                        begin.index("return target_.BeginScene(size,samples);"))
        self.assertIn("source_sequence,&reached_gpu);", worker)
        failed=worker.split("if(reached_gpu) {",1)[1]
        self.assertLess(failed.index("return Result::kFailedAfterGpu;"),
                        failed.index("return Result::kNotReady;"))
        self.assertNotIn("return submitted ? Result::kBackbufferReady : Result::kFailedAfterGpu;", worker)

    def test_exclusive_target_plan_precedes_resource_generation(self):
        source=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        session=source.split("class ExclusiveEorSession",1)[1].split("g_exclusive_session;",1)[0]
        drain=session.split("void Drain() noexcept",1)[1]
        prefix=session.split("void PrefetchNativePrefix(",1)[1].split("void SaveRejectedFrame(",1)[0]
        # Speculative immutable archive bootstrap is separate from target admission.
        bootstrap=prefix.index("std::make_shared<AutomaticEorResources>")
        self.assertLess(prefix.index("if(prefix_bootstrap_attempted_ || owner)return;"),bootstrap)
        self.assertLess(prefix.index("if(retired)return;"),bootstrap)
        self.assertLess(prefix.index("prefix_bootstrap_attempted_=true;"),bootstrap)
        self.assertNotIn("owner.reset()",prefix)
        self.assertNotIn("native_executor->Submit(",prefix)
        self.assertNotIn("std::make_unique<AutomaticEorOwner>",prefix)
        plan=drain.index("OriginalTargetContract(*frame,physical,*current,&target_rejection,&target_witness)")
        self.assertIn('original target contract incomplete: ',drain)
        self.assertIn("target_rejection?target_rejection:",drain)
        allocate=drain.index("std::make_shared<AutomaticEorResources>")
        update=drain.index("SelectNativeResourceUpdate")
        accept=drain.index("owner->Accepts(*frame,physical,&*contract)")
        self.assertLess(plan,update)
        self.assertLess(update,allocate)
        self.assertLess(allocate,accept)
        self.assertEqual(drain[:accept].count("OriginalTargetContract(*frame"),1)
        start=source.split("bool StartExclusiveEorFrames(",1)[1].split("void StopExclusiveEorFrames()",1)[0]
        self.assertNotIn("std::make_shared<AutomaticEorResources>",start)

    def test_worker_checks_real_guest_mesh_material_shader_before_vulkan(self):
        worker=(ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text()
        api=(ROOT / "native_port/src/eor_xdk_hook_bridge.h").read_text()
        start=worker.index("native_x_renderer::HulkEorPresentResult TryWorkerEorFrame(")
        source=worker[start:]
        self.assertIn("source_snapshot=g_frames_for_native.Peek();", source)
        self.assertIn("native::ResolveCapturedResourceDraws(", source)
        self.assertIn("native::BindVerifiedGeometryDraws(", source)
        self.assertIn("ready->shaders->Find(draw.vertex_source_sha256,aot::Stage::Vertex)", source)
        self.assertIn("ready->shaders->Find(draw.pixel_source_sha256,aot::Stage::Pixel)", source)
        self.assertIn("ready->gpu->CanReplayOriginalXdkTimeline(*source_snapshot)", source)
        self.assertIn("source_snapshot.reset();", source)
        self.assertIn("Result::kNotReady;", source)
        self.assertLess(source.index("native::ResolveCapturedResourceDraws("),
                        source.index("ReplayNextVerifiedPpcFrame("))
        self.assertLess(source.index("source_snapshot.reset();\n  try {"),
                        source.index("ReplayNextVerifiedPpcFrame("))
        self.assertIn("uint64_t expected_original_frame_sequence=0", api)
        self.assertIn("sequence!=expected_original_frame_sequence", worker)
        self.assertIn("source_sequence);", source)

    def test_actual_present_mailbox_can_feed_verified_native_eor_scene(self):
        hook = (ROOT / "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
        scene = (ROOT / "native_port/src/eor_native_draw_geometry.cpp").read_text(encoding="utf-8")
        self.assertIn("g_frames_for_native.TakeIfSequence(sequence)", hook)
        self.assertLess(hook.index("gpu.CanReplayOriginalXdkTimeline(*preview)"),
                        hook.rindex("g_frames_for_native.TakeIfSequence(sequence)"))
        # A dropped Present must NOT permanently disable native Vulkan
        # replay: consume the stale epoch before expensive PSO/frame preflight.
        self.assertIn("if(missed) {", hook)
        self.assertLess(hook.index("if(missed) {"),
                        hook.index("gpu.CanReplayOriginalXdkTimeline(*preview)"))
        self.assertLess(hook.index("preview.reset();", hook.index("if(missed) {")),
                        hook.index("g_frames_for_native.DiscardIfSequence(sequence)"))
        self.assertLess(hook.index("g_frames_for_native.DiscardIfSequence(sequence)"),
                        hook.index("if(!ValidateOriginalCommandTimeline(*preview))"))
        self.assertIn("native::ReplayDeliveredResourceScene(*delivered,witnesses", hook)
        self.assertIn("if(delivered.overwritten_since_take)", scene)
        self.assertIn("ReplayCapturedResourceScene(delivered.frame,verified,frame,residents,", scene)
        self.assertLess(scene.index("if(delivered.overwritten_since_take)"),
                        scene.index("ReplayCapturedResourceScene(delivered.frame"))
        # The original guest frame must thread the GPU BeginScene attempt.
        # The prior assertion expected an obsolete ReplayAotScene signature.
        self.assertRegex(scene, r"aot::ReplayAotScene\(frame,commands,bank,effects,reflection,backend,\s*&captured,scene_begin_attempted\);")
        cmake = TARGET.read_text(encoding="utf-8")
        self.assertIn("src/eor_xdk_hook_bridge.cpp", cmake)
        self.assertIn("src/eor_native_draw_geometry.cpp", cmake)
        self.assertIn("src/eor_diligent_aot_backend.cpp", cmake)


if __name__ == "__main__":
    unittest.main()
