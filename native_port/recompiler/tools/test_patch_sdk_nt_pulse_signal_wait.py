import sys
import unittest
from pathlib import Path

SDK_ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else None
from patch_sdk_nt_pulse_signal_wait import (
    EVENT_EXPORT_NEW, HEADER_NEW, RESET_NEW, WAIT_EXPORT_NEW,
    WAITER_OLD, WAITER_NEW, QUEUED_OLD, WAITFOR_OLD, WAIT_WRAPPER_OLD, RESET_OLD,
    EVENT_EXPORT_OLD, WAIT_EXPORT_OLD, patch_header, patch_objects, patch_sdk, patch_xboxkrnl,
)

HEADER = """uint32_t Wait(const std::vector<ObjectRef>& objs, bool wait_all, int64_t timeout_100ns, bool alertable);
int32_t SetEvent(Object& o);
int32_t ResetEvent(Object& o);
int32_t ReleaseSemaphore(Object& o, int32_t count, uint32_t& status);
"""
OBJECTS = """#include <algorithm>
#include <chrono>
#include <queue>
#include <thread>
#include "kernel/kernel.h"
namespace kernel {
""" + WAITER_OLD + QUEUED_OLD + """
static bool Satisfied(Object& o, uint32_t me) {
    if (o.type == ObjType::Mutant) return o.signal > 0 || o.owner == me;
    return o.signal > 0;
}
static void Consume(Object& o, uint32_t me) {
    switch (o.type) {
        case ObjType::Event:
        case ObjType::Timer:
            if (!o.notification) SetSignal(o, 0);
            break;
        case ObjType::Semaphore:
            SetSignal(o, o.signal - 1);
            break;
        case ObjType::Mutant:
            if (o.owner == me) { o.recursion++; }
            else { o.owner = me; o.recursion = 1; SetSignal(o, 0); }
            break;
        default: break;
    }
}
""" + WAITFOR_OLD + """
    // Keep the existing wait-all path after the inserted pulse-result fast path.
    if (wait_all) {
        bool all_ready = true;
        for (const auto& object : objs) {
            if (!object || !Satisfied(*object, me)) {
                all_ready = false;
                break;
            }
        }
        if (!all_ready) continue;
    }
}
""" + WAIT_WRAPPER_OLD + RESET_OLD + "\n} // namespace kernel\n"
XBOXKRNL = EVENT_EXPORT_OLD + WAIT_EXPORT_OLD

class PulseSignalWaitPatchTests(unittest.TestCase):
    def test_header_declarations(self):
        out = patch_header(HEADER)
        self.assertIn(HEADER_NEW, out)
        self.assertEqual(patch_header(out), out)

    def test_pulse_targets_queued_waiters_and_respects_reset_mode(self):
        out = patch_objects(OBJECTS)
        for token in ("std::vector<Object*> objects;",
                      "uint32_t pulse_result = 0xFFFFFFFFu;",
                      "const bool manual_reset = o.notification;",
                      "if (!manual_reset) break;",
                      "if (!waiter || waiter->pulse_result != 0xFFFFFFFFu) continue;",
                      "if (object != &o && (!object || !Satisfied(*object, waiter->thread_id)))",
                      "Consume(*object, waiter->thread_id)",
                      "SetSignal(o, 0);",
                      "const int32_t previous = o.signal;",
                      "return previous;"):
            self.assertIn(token, out)
        self.assertEqual(out.count(RESET_NEW), 1)
        self.assertEqual(patch_objects(out), out)

    def test_pulse_result_precedes_regular_wait_consumption(self):
        out = patch_objects(OBJECTS)
        core = out[out.index("static uint32_t WaitForLocked"):out.index("uint32_t Wait(")]
        self.assertLess(core.index("queued.w.pulse_result"), core.index("if (wait_all)"))
        self.assertIn("return queued.w.pulse_result;", core)

    def test_signal_and_wait_is_atomic_under_one_dispatcher_lock(self):
        out = patch_objects(OBJECTS)
        signal_core = out[out.index("static uint32_t SignalObjectLocked"):
                          out.index("uint32_t SignalAndWait(")]
        body = out[out.index("uint32_t SignalAndWait("):]
        self.assertIn("case ObjType::Semaphore:", signal_core)
        self.assertIn("case ObjType::Mutant:", signal_core)
        self.assertLess(body.index("std::unique_lock<std::mutex> lock(g_dispatch)"),
                        body.index("SignalObjectLocked(*signal)"))
        self.assertLess(body.index("SignalObjectLocked(*signal)"),
                        body.index("WaitForLocked(wait_objects, false, timeout_100ns, alertable, lock)"))
        self.assertIn("if (lock.owns_lock()) lock.unlock();", body)

    def test_exports_use_xdk_argument_registers(self):
        out = patch_xboxkrnl(XBOXKRNL)
        pulse = out[out.index("KERNEL_EXPORT(0xE2"):out.index("KERNEL_EXPORT(0xFB")]
        signal = out[out.index("KERNEL_EXPORT(0xFB"):]
        self.assertIn("FromHandle(a[0])", pulse)
        self.assertIn("if (a[1]) W32(a[1], uint32_t(previous));", pulse)
        self.assertIn("FromHandle(a[0])", signal)
        self.assertIn("FromHandle(a[1])", signal)
        self.assertIn("// (signal handle, wait handle, wait mode, alertable, timeout).\\nKERNEL_EXPORT(0xFB", out)
        self.assertIn("(a[3] & 0xFFu) != 0u", signal)
        self.assertIn("TimeoutOf(a[4])", signal)
        self.assertNotIn("(a[2] & 0xFFu) != 0u", signal)
        self.assertEqual(out.count(EVENT_EXPORT_NEW), 1)
        self.assertEqual(out.count(WAIT_EXPORT_NEW), 1)

    def test_crlf_idempotency_and_partial_patch_rejection(self):
        h = patch_header(HEADER.replace("\n", "\r\n"))
        self.assertNotIn("\r", h)
        self.assertEqual(patch_header(h), h)
        o = patch_objects(OBJECTS.replace("\n", "\r\n"))
        self.assertNotIn("\r", o)
        self.assertEqual(patch_objects(o), o)
        x = patch_xboxkrnl(XBOXKRNL.replace("\n", "\r\n"))
        self.assertNotIn("\r", x)
        self.assertEqual(patch_xboxkrnl(x), x)
        partial = OBJECTS.replace(WAITER_OLD, WAITER_NEW)
        with self.assertRaises(ValueError): patch_objects(partial)
        partial_export = XBOXKRNL.replace("KERNEL_EXPORT(0xCE, NtClearEvent)",
                                           "KERNEL_EXPORT(0xE2, NtPulseEvent) {}\nKERNEL_EXPORT(0xCE, NtClearEvent)")
        with self.assertRaises(ValueError): patch_xboxkrnl(partial_export)

    def test_pinned_sdk_patch_is_idempotent(self):
        if SDK_ROOT is None:
            self.skipTest("SDK root not supplied")
        paths = (SDK_ROOT / "runtime/kernel/kernel.h",
                 SDK_ROOT / "runtime/kernel/objects.cpp",
                 SDK_ROOT / "runtime/kernel/xboxkrnl.cpp")
        patch_sdk(SDK_ROOT)
        once = [path.read_text(encoding="utf-8") for path in paths]
        patch_sdk(SDK_ROOT)
        self.assertEqual([path.read_text(encoding="utf-8") for path in paths], once)
        self.assertIn("KERNEL_EXPORT(0xE2, NtPulseEvent)", once[2])
        self.assertIn("KERNEL_EXPORT(0xFB, NtSignalAndWaitForSingleObjectEx)", once[2])

if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0]])
