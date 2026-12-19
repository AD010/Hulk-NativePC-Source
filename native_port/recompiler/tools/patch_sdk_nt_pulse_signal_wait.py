#!/usr/bin/env python3
"""Install waiter-accurate NtPulseEvent and atomic NtSignalAndWaitForSingleObjectEx."""
from pathlib import Path
import sys

KERNEL_H = Path("runtime/kernel/kernel.h")
OBJECTS_CPP = Path("runtime/kernel/objects.cpp")
XBOXKRNL_CPP = Path("runtime/kernel/xboxkrnl.cpp")

HEADER_OLD = """uint32_t Wait(const std::vector<ObjectRef>& objs, bool wait_all, int64_t timeout_100ns, bool alertable);
int32_t SetEvent(Object& o);
int32_t ResetEvent(Object& o);
int32_t ReleaseSemaphore(Object& o, int32_t count, uint32_t& status);
"""
HEADER_NEW = """uint32_t Wait(const std::vector<ObjectRef>& objs, bool wait_all, int64_t timeout_100ns, bool alertable);
uint32_t SignalAndWait(const ObjectRef& signal, const ObjectRef& wait, bool alertable, int64_t timeout_100ns);
int32_t SetEvent(Object& o);
int32_t ResetEvent(Object& o);
int32_t PulseEvent(Object& o);
int32_t ReleaseSemaphore(Object& o, int32_t count, uint32_t& status);
"""

WAITER_OLD = """struct Waiter {
    std::condition_variable cv;
};
"""
WAITER_NEW = """struct Waiter {
    std::condition_variable cv;
    // g_dispatch protects this active wait description and its one-shot pulse result.
    std::vector<Object*> objects;
    bool wait_all = false;
    uint32_t thread_id = 0;
    uint32_t pulse_result = 0xFFFFFFFFu;
};
"""

QUEUED_OLD = """struct Queued {
    const std::vector<ObjectRef>& objs;
    Waiter w;
    bool on = false;
    void Add() {
        for (auto& o : objs) {
            if (o) o->waiters.push_back(&w);
        }
        g_waiters.push_back(&w);
        on = true;
    }
    void Remove() {
        if (!on) return;
        for (auto& o : objs) {
            if (o) std::erase(o->waiters, &w);
        }
        std::erase(g_waiters, &w);
        on = false;
    }
    ~Queued() { Remove(); }
};
"""
QUEUED_NEW = """struct Queued {
    const std::vector<ObjectRef>& objs;
    Waiter w;
    bool on = false;
    Queued(const std::vector<ObjectRef>& objects, bool all, uint32_t thread_id)
        : objs(objects) {
        w.wait_all = all;
        w.thread_id = thread_id;
        w.objects.reserve(objs.size());
        for (const auto& object : objs) w.objects.push_back(object.get());
    }
    void Add() {
        for (auto& o : objs) {
            if (o) o->waiters.push_back(&w);
        }
        g_waiters.push_back(&w);
        on = true;
    }
    void Remove() {
        if (!on) return;
        for (auto& o : objs) {
            if (o) std::erase(o->waiters, &w);
        }
        std::erase(g_waiters, &w);
        on = false;
    }
    ~Queued() { Remove(); }
};
"""

WAITFOR_OLD = """static uint32_t WaitFor(const std::vector<ObjectRef>& objs, bool wait_all, int64_t timeout, bool alertable) {
    using namespace std::chrono;
    Thread* self = Current();
    uint32_t me = Me();
    bool infinite = timeout == INT64_MAX;
    int64_t deadline = infinite ? 0 : ToDeadline(timeout);
    std::unique_lock<std::mutex> lock(g_dispatch);
    Queued queued{objs};
    for (;;) {
"""
WAITFOR_NEW = """static uint32_t WaitForLocked(const std::vector<ObjectRef>& objs, bool wait_all,
                              int64_t timeout, bool alertable,
                              std::unique_lock<std::mutex>& lock) {
    using namespace std::chrono;
    Thread* self = Current();
    uint32_t me = Me();
    bool infinite = timeout == INT64_MAX;
    int64_t deadline = infinite ? 0 : ToDeadline(timeout);
    Queued queued{objs, wait_all, me};
    for (;;) {
        // PulseEvent stores a one-shot completion for waiters eligible at the
        // instant of the pulse. The event and wait-all consumptions are done.
        if (queued.w.pulse_result != 0xFFFFFFFFu) return queued.w.pulse_result;
"""

WAIT_WRAPPER_OLD = """uint32_t Wait(const std::vector<ObjectRef>& objs, bool wait_all, int64_t timeout, bool alertable) {
    SuspendPoint();
    uint32_t r = WaitFor(objs, wait_all, timeout, alertable);
    SuspendPoint();
    return r;
}
"""
WAIT_WRAPPER_NEW = """uint32_t Wait(const std::vector<ObjectRef>& objs, bool wait_all, int64_t timeout, bool alertable) {
    SuspendPoint();
    uint32_t result = 0;
    {
        std::unique_lock<std::mutex> lock(g_dispatch);
        result = WaitForLocked(objs, wait_all, timeout, alertable, lock);
    }
    SuspendPoint();
    return result;
}
"""

RESET_OLD = """int32_t ResetEvent(Object& o) {
    std::lock_guard<std::mutex> lock(g_dispatch);
    int32_t old = o.signal;
    SetSignal(o, 0);
    return old;
}
"""
RESET_NEW = RESET_OLD + """
// Release only waiters already queued on this event. A notification event
// releases all eligible waiters; a synchronization event releases one.
// Wait-all consumes its other objects atomically while g_dispatch is held.
int32_t PulseEvent(Object& o) {
    std::lock_guard<std::mutex> lock(g_dispatch);
    if (o.type != ObjType::Event) return 0;
    // NtPulseEvent exposes the state observed before the pulse.
    const int32_t previous = o.signal;
    const bool manual_reset = o.notification;
    SetSignal(o, 0);
    for (Waiter* waiter : o.waiters) {
        if (!waiter || waiter->pulse_result != 0xFFFFFFFFu) continue;
        uint32_t result = 0xFFFFFFFFu;
        if (waiter->wait_all) {
            bool all_ready = true;
            for (Object* object : waiter->objects) {
                if (object != &o && (!object || !Satisfied(*object, waiter->thread_id))) {
                    all_ready = false;
                    break;
                }
            }
            if (!all_ready) continue;
            for (Object* object : waiter->objects)
                if (object && object != &o) Consume(*object, waiter->thread_id);
            result = kWait0;
        } else {
            uint32_t index = 0;
            while (index < waiter->objects.size() && waiter->objects[index] != &o) ++index;
            if (index == waiter->objects.size()) continue;
            result = kWait0 + index;
        }
        waiter->pulse_result = result;
        waiter->cv.notify_one();
        if (!manual_reset) break;
    }
    return previous;
}

// Caller holds g_dispatch. Signalling and wait registration are indivisible.
static uint32_t SignalObjectLocked(Object& o) {
    switch (o.type) {
        case ObjType::Event:
            SetSignal(o, 1);
            Wake(o);
            return kSuccess;
        case ObjType::Semaphore:
            if (o.limit && o.signal >= o.limit) return kSemaphoreLimitExceeded;
            SetSignal(o, o.signal + 1);
            Wake(o);
            return kSuccess;
        case ObjType::Mutant:
            if (o.owner != Me() || !o.recursion) return kMutantNotOwned;
            if (--o.recursion == 0) {
                o.owner = 0;
                SetSignal(o, 1);
                Wake(o);
            }
            return kSuccess;
        default:
            return kInvalidHandle;
    }
}

uint32_t SignalAndWait(const ObjectRef& signal, const ObjectRef& wait,
                       bool alertable, int64_t timeout_100ns) {
    SuspendPoint();
    if (!signal || !wait) {
        SuspendPoint();
        return kInvalidHandle;
    }
    uint32_t result = kInvalidHandle;
    {
        std::unique_lock<std::mutex> lock(g_dispatch);
        const uint32_t status = SignalObjectLocked(*signal);
        if (status != kSuccess) {
            result = status;
        } else {
            const std::vector<ObjectRef> wait_objects{wait};
            result = WaitForLocked(wait_objects, false, timeout_100ns, alertable, lock);
        }
        if (lock.owns_lock()) lock.unlock();
    }
    SuspendPoint();
    return result;
}
"""

EVENT_EXPORT_OLD = """KERNEL_EXPORT(0xCE, NtClearEvent) {
    ObjectRef o = FromHandle(a[0]);
    if (!o) return kInvalidHandle;
    ResetEvent(*o);
    return kSuccess;
}

"""
EVENT_EXPORT_NEW = EVENT_EXPORT_OLD + """KERNEL_EXPORT(0xE2, NtPulseEvent) {
    ObjectRef o = FromHandle(a[0]);
    if (!o || o->type != ObjType::Event) return kInvalidHandle;
    const int32_t previous = PulseEvent(*o);
    if (a[1]) W32(a[1], uint32_t(previous));
    return kSuccess;
}

"""

WAIT_EXPORT_OLD = """KERNEL_EXPORT(0xFE, NtWaitForMultipleObjectsEx) {
    std::vector<ObjectRef> objs;
    for (uint32_t i = 0; i < a[0]; i++) {
        ObjectRef o = FromHandle(R32(a[1] + i * 4));
        if (!o) return kInvalidHandle;
        objs.push_back(o);
    }
    return Wait(objs, a[2] == 0, TimeoutOf(a[5]), a[4] & 0xFF);
}

"""
WAIT_EXPORT_NEW = WAIT_EXPORT_OLD + """// r6 is reserved/ignored by XDK; r7 is the optional 100-ns timeout pointer.
KERNEL_EXPORT(0xFB, NtSignalAndWaitForSingleObjectEx) {
    ObjectRef signal = FromHandle(a[0]);
    ObjectRef wait = FromHandle(a[1]);
    if (!signal || !wait) return kInvalidHandle;
    return SignalAndWait(signal, wait, (a[2] & 0xFFu) != 0u, TimeoutOf(a[4]));
}

"""

def replace_once(source: str, old: str, new: str, label: str) -> str:
    count = source.count(old)
    if count != 1:
        raise ValueError(f"Pinned event dispatcher {label} anchor mismatch (found {count}, expected 1)")
    return source.replace(old, new, 1)

def patch_header(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    if HEADER_NEW in source:
        return source
    if "SignalAndWait(const ObjectRef& signal" in source or "PulseEvent(Object& o);" in source:
        raise ValueError("Partial or conflicting PulseEvent/SignalAndWait declarations")
    return replace_once(source, HEADER_OLD, HEADER_NEW, "kernel.h declarations")

def patch_objects(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    full_markers = (WAITER_NEW, QUEUED_NEW, WAITFOR_NEW, WAIT_WRAPPER_NEW, RESET_NEW)
    marker_counts = [source.count(marker) for marker in full_markers]
    signatures = (
        "uint32_t SignalAndWait(const ObjectRef& signal, const ObjectRef& wait,",
        "int32_t PulseEvent(Object& o)",
        "static uint32_t WaitForLocked(",
        "uint32_t pulse_result = 0xFFFFFFFFu;",
    )
    signature_counts = [source.count(marker) for marker in signatures]
    if any(marker_counts) or any(signature_counts):
        if all(count == 1 for count in marker_counts) and all(count == 1 for count in signature_counts):
            return source
        raise ValueError("Partial, duplicated or conflicting PulseEvent/SignalAndWait dispatcher patch")
    source = replace_once(source, WAITER_OLD, WAITER_NEW, "Waiter state")
    source = replace_once(source, QUEUED_OLD, QUEUED_NEW, "Queued wait description")
    source = replace_once(source, WAITFOR_OLD, WAITFOR_NEW, "locked wait core")
    source = replace_once(source, WAIT_WRAPPER_OLD, WAIT_WRAPPER_NEW, "Wait wrapper")
    return replace_once(source, RESET_OLD, RESET_NEW, "pulse and atomic signal/wait implementations")

def patch_xboxkrnl(source: str) -> str:
    source = source.replace("\r\n", "\n").replace("\r", "\n")
    markers = (EVENT_EXPORT_NEW, WAIT_EXPORT_NEW)
    counts = [source.count(marker) for marker in markers]
    signatures = (
        "KERNEL_EXPORT(0xE2, NtPulseEvent)",
        "KERNEL_EXPORT(0xFB, NtSignalAndWaitForSingleObjectEx)",
    )
    signature_counts = [source.count(marker) for marker in signatures]
    if any(counts) or any(signature_counts):
        if all(count == 1 for count in counts) and all(count == 1 for count in signature_counts):
            return source
        raise ValueError("Partial, duplicated or conflicting USA event kernel export patch")
    source = replace_once(source, EVENT_EXPORT_OLD, EVENT_EXPORT_NEW, "NtPulseEvent export")
    return replace_once(source, WAIT_EXPORT_OLD, WAIT_EXPORT_NEW, "NtSignalAndWaitForSingleObjectEx export")

def patch_sdk(root: Path) -> None:
    paths = (root / KERNEL_H, root / OBJECTS_CPP, root / XBOXKRNL_CPP)
    originals = [path.read_text(encoding="utf-8") for path in paths]
    updated = [patch_header(originals[0]), patch_objects(originals[1]), patch_xboxkrnl(originals[2])]
    if [patch_header(updated[0]), patch_objects(updated[1]), patch_xboxkrnl(updated[2])] != updated:
        raise ValueError("PulseEvent/SignalAndWait patch is not idempotent")
    for path, content in zip(paths, updated):
        path.write_text(content, encoding="utf-8", newline="\n")

def main() -> None:
    if len(sys.argv) != 2:
        raise SystemExit("Usage: patch_sdk_nt_pulse_signal_wait.py SDK_ROOT")
    patch_sdk(Path(sys.argv[1]))
    print("USA NtPulseEvent and atomic NtSignalAndWaitForSingleObjectEx installed")

if __name__ == "__main__":
    main()
