#!/usr/bin/env python3
"""Synthetic guard tests for minimal SDK patch: not a full Windows build."""
from __future__ import annotations
import importlib.util
import pathlib
import tempfile

p = pathlib.Path(__file__).with_name("patch_sdk_hulk_fps_probe.py")
spec = importlib.util.spec_from_file_location("hulk_fps_probe", p)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

with tempfile.TemporaryDirectory() as temp:
    root = pathlib.Path(temp)
    source = root / "src/kernel/xboxkrnl/xboxkrnl_video.cpp"
    source.parent.mkdir(parents=True)
    text = ('#include <atomic>\n' +
            'void VdSwap_entry(mapped_void buffer_ptr,\n'
            '                   mapped_void fetch_ptr) {\n'
            '  // All of these parameters are REQUIRED.\n'
            '}\n')
    source.write_text(text, encoding="utf-8")
    module.patch_sdk(root)
    content = source.read_text()
    assert 'hulk_frame_probe' not in content
    assert 'REXCVAR_DEFINE_INT32(hulk_guest_swap_fps_cap' not in content
    assert 'rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap")' in content
    assert 'gpu_guest_fps_limit' not in content
    assert 'HULK/GUEST-FPS-CAP' in content
    assert 'std::this_thread::sleep_until(next_submit)' in content
    assert 'std::clamp(rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap"), 0, 240)' in content
    assert 'next_submit += interval;' in content
    assert 'if (next_submit <= submitted) next_submit = submitted + interval;' in content
    assert 'next_submit = Clock::now() + interval;' not in content
    assert 'probe_mutex' not in content
    assert '#include <thread>' in content
    assert '[HULK/FPS] VdSwap rate=' not in content
    assert "HULK_FRAME_PROBE_V1" not in content
    module.patch_sdk(root)
    assert content == source.read_text()
    # Cached SDK containing the previous diagnostic version must become
    # byte-identical to the clean retail build while preserving pacing.
    old = content.replace(module.CVAR_ANCHOR, module.CVAR + module.CVAR_ANCHOR)
    old = old.replace(module.FPS_PACER, module.FPS_PACER + module.PRELUDE)
    source.write_text(old, encoding="utf-8")
    module.patch_sdk(root)
    assert source.read_text() == content
    # Fail closed on partially applied or duplicate injected code, preserving
    # the original bytes for forensic inspection.
    for damaged in (
        content.replace("std::this_thread::sleep_until(next_submit)", "/* missing pacing */"),
        content.replace('rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap")',
                        'rex::cvar::Query<int32_t>("hulk_guest_swap_fps_cap_missing")'),
        content + '\n' + "std::this_thread::sleep_until(next_submit)" + '\n',
        old.replace(module.PRELUDE, ""),
        old.replace(module.CVAR, ""),
    ):
        source.write_text(damaged, encoding="utf-8")
        try:
            module.patch_sdk(root)
        except ValueError as exc:
            assert "Partial or duplicated" in str(exc)
        else:
            raise AssertionError("Partial VdSwap injection was silently accepted")
        assert source.read_text() == damaged
    source.write_text(text.replace("  // All of these parameters are REQUIRED.", "  // different version"), encoding="utf-8")
    try:
        module.patch_sdk(root)
    except ValueError:
        assert "HULK_FRAME_PROBE_V1" not in source.read_text()
    else:
        raise AssertionError("Unknown SDK version was not rejected")
with tempfile.TemporaryDirectory() as temp:
    root = pathlib.Path(temp)
    source = root / "src/graphics/command_processor.cpp"
    source.parent.mkdir(parents=True)
    prefix = "void Swap() {\n  ObserveSwap();\n"
    suffix = "\n  ++counter_;\n  return;\n}\n"
    original = prefix + module.CP_SWAP_PACER + suffix
    expected = prefix + module.CP_NATIVE_SWAP_PACER + suffix
    source.write_text(original, encoding="utf-8")
    module.patch_native_sync_swap_pacing(root)
    assert source.read_text() == expected
    assert "host_rendering() && fps_limit > 0" in expected
    module.patch_native_sync_swap_pacing(root)
    assert source.read_text() == expected
    for damaged in (original + module.CP_SWAP_PACER, original + module.CP_NATIVE_SWAP_PACER,
                    original.replace("fps_limit > 0", "fps_limit >= 0")):
        source.write_text(damaged, encoding="utf-8")
        try:
            module.patch_native_sync_swap_pacing(root)
        except ValueError:
            pass
        else:
            raise AssertionError("Partial or duplicate CP pacing patch accepted")
        assert source.read_text() == damaged
print("Hulk retail VdSwap pacing, native sync-only pacing and old probe removal tests passed")
