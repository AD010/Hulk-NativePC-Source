#!/usr/bin/env python3
"""Generator unit test against synthetic guest mapping, without any game XEX."""
from pathlib import Path
import subprocess
import sys
import tempfile
s = Path(__file__).resolve().parents[1] / "native_port/tools/gen_native_x_hooks.py"
with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    addresses = root / "addresses.txt"
    mapping = root / "mapping.csv"
    generated = root / "hooks.cpp"
    mapping.write_text("guest_address,native_entry\n0x8289D730,0x140001000\n0x8289D888,0x140002000\n")
    # The old build allowed a profile to name hooks that were never compiled,
    # then silently returned to Xenos despite native_x_renderer=true.
    profile = root / "dev/legacy_native_x/hulk_native_x_profile.ini"
    profile.parent.mkdir(parents=True, exist_ok=True)
    profile.write_text("[hooks]\n0x8289D730=Clear\n0x8289D888=ClearF\n")
    addresses.write_text("8289D730\n8289D888\n")
    subprocess.run([sys.executable,str(s),str(addresses),str(mapping),str(generated),str(profile)],check=True)
    cpp = generated.read_text()
    assert "HULK_NATIVE_X_HOOK(8289D730,0)" in cpp
    assert "HULK_NATIVE_X_HOOK(8289D888,1)" in cpp
    assert "case 0x8289D888u: return native_x_renderer::Call::kClearF;" in cpp
    assert "case 0x8289D730u: return native_x_renderer::Call::kClear;" not in cpp
    assert "direct_eor || type==::native_x_renderer::Call::kCount" in cpp
    assert "direct_eor ? ::hulk::nx::CompiledEorCall" in cpp
    # The default release wrapper does not even link the PPC ABI
    # profiler; the original NativeX Enter/Leave call-through is kept.
    assert "#if defined(HULK_NATIVE_GPU_HOOK_PROBE)" in cpp
    assert "#define HULK_GPU_PROBE_HIT(index, addr, ctx) ((void)0)" in cpp
    assert "HULK_GPU_PROBE_HIT(index, 0x##addr, ctx)" in cpp
    assert "CapturePpcDraw" in cpp
    assert "CapturePpcCommand" in cpp
    assert "CommandKind::SetRenderTarget" in cpp
    assert "CommandKind::ClearF" in cpp
    assert "CommandKind::Resolve" in cpp
    assert "CommandKind::Present" in cpp
    assert "CommandKind::Clear, " not in cpp # nested Clear -> ClearF once
    assert "ctx, base);" in cpp
    assert "EndPpcHook(type)" in cpp
    # NativeX detail::Leave queues kPresent to its independent Vulkan render
    # worker. An EoR mailbox published afterwards races with that worker,
    # which can reach its only Present before the captured USA frame exists.
    # Keep the unhooked fallback intact, and publish the original PPC frame
    # after the guest function returns but before NativeX queues Present.
    guest = cpp.index("::native_x_renderer::detail::Enter(type,ctx,base);")
    original = cpp.index("__imp__sub_##addr(ctx,base);", guest)
    publish = cpp.index("::hulk::eor::xdk::EndPpcHook(type);", guest)
    native_leave = cpp.index("::native_x_renderer::detail::Leave(type,ctx,base);", guest)
    assert guest < original < publish < native_leave
    assert cpp.count("::hulk::eor::xdk::EndPpcHook(type);") == 2
    assert cpp.count("::native_x_renderer::detail::Leave(type,ctx,base);") == 1
    assert "frame to the worker" in cpp
    assert "eor_xdk_hook_bridge.h" in cpp
    assert "gpu_probe::Hit(index, addr, ctx)" in cpp
    cmake = (Path(__file__).resolve().parents[1] / "native_port/CMakeLists.txt").read_text()
    assert "option(HULK_NATIVE_GPU_HOOK_PROBE" in cmake
    assert "HULK_NATIVE_GPU_HOOK_PROBE=1" in cmake
    assert "if(HULK_NATIVE_GPU_HOOK_PROBE)" in cmake
    assert "dev/diagnostics/native_gpu_hook_probe.cpp" in cmake
    assert "ctx.r3.u32, ctx.r4.u32, ctx.r5.u32" not in cpp
    assert "__imp__sub_##addr(ctx,base)" in cpp
    assert "case 0x8289D730u: return true;" in cpp
    assert "case 0x8289D888u: return true;" in cpp
    # The actual USA PPC engine has a named EoR shader class vtable;
    # its method is NOT an XDK method and must never call NativeX Enter/
    # Leave. It only owns a read-only scope around the original call.
    mapping.write_text(
        "guest_address,native_entry\n"
        "0x8289D730,0x140001000\n"
        "0x8289D888,0x140002000\n"
        "0x8265B420,0x14025EDC0\n"
        "0x8266A0C0,0x142BE0180\n"
        "0x8264C798,0x1427F9EA0\n"
        "0x825F8A50,0x142B864A0\n"
        "0x825F84C0,0x1419FCDC0\n"
        "0x82642370,0x1404A3720\n"
        "0x8263DCD0,0x1408C14B0\n")
    addresses.write_text("8289D730\n8289D888\n8265B420\n"
                         "8266A0C0\n8264C798\n825F8A50\n"
                         "825F84C0\n82642370\n8263DCD0\n")
    subprocess.run([sys.executable,str(s),str(addresses),
                    str(mapping),str(generated),str(profile)],check=True)
    cpp = generated.read_text()
    assert "HULK_EOR_SHADER_TRACE_HOOK(8265B420)" in cpp
    assert "HULK_EOR_SHADER_TRACE_HOOK(8266A0C0)" in cpp
    assert "HULK_EOR_VM_STATE_TRACE_HOOK(8264C798)" in cpp
    assert "HULK_NATIVE_X_HOOK(8264C798" not in cpp
    assert "ObserveOriginalEorVmState_r(0x##addr,ctx,base)" in cpp
    assert "HULK_EOR_MATERIAL_TRACE_HOOK(825F8A50)" in cpp
    assert "HULK_NATIVE_X_HOOK(825F8A50" not in cpp
    assert "ObserveOriginalEorMaterialDescriptor(0x##addr,ctx,base)" in cpp
    assert "HULK_EOR_SHADER_PASS_TRACE_HOOK(825F84C0)" in cpp
    assert "HULK_NATIVE_X_HOOK(825F84C0" not in cpp
    assert "ObserveOriginalEorShaderPass(0x##addr,ctx,base)" in cpp
    assert "HULK_EOR_RENDER_ITEM_TRACE_HOOK(82642370)" in cpp
    assert "HULK_EOR_RENDER_ITEM_TRACE_HOOK(8263DCD0)" in cpp
    assert "HULK_NATIVE_X_HOOK(82642370" not in cpp
    assert "HULK_NATIVE_X_HOOK(8263DCD0" not in cpp
    assert "ScopedOriginalEorRenderItem source_render_item" in cpp
    assert cpp.index("ScopedOriginalEorRenderItem source_render_item") < (
        cpp.index("__imp__sub_##addr(ctx,base)",cpp.index(
            "#define HULK_EOR_RENDER_ITEM_TRACE_HOOK")))
    assert "HULK_NATIVE_X_HOOK(8265B420" not in cpp
    assert "HULK_NATIVE_X_HOOK(8266A0C0" not in cpp
    engine = cpp[cpp.index("#define HULK_EOR_SHADER_TRACE_HOOK"): ]
    assert "ScopedOriginalEorShaderMethod" in engine
    assert engine.index("ScopedOriginalEorShaderMethod") < engine.index(
        "__imp__sub_##addr(ctx,base)")
    assert "native_x_renderer::detail::Enter" not in engine.split(
        "HULK_EOR_SHADER_TRACE_HOOK(8265B420)",1)[0]
    profile.write_text("[hooks]\n0x8289D730=Clear\n"
                       "0x8289D888=ClearF\n"
                       "0x8265B420=DrawIndexedVertices\n")
    blocked = subprocess.run(
        [sys.executable,str(s),str(addresses),str(mapping),
         str(generated),str(profile)],capture_output=True,text=True)
    assert blocked.returncode
    assert "incorrectly declared an XDK profile entry" in (
        blocked.stdout+blocked.stderr)
    profile.write_text("[hooks]\n0x8289D730=Clear\n0x8289D888=ClearF\n")

    # Regression of Hulk #68: a missing Clear/ClearF strong hook must fail
    # the source generation step, not discover the omission during gameplay.
    addresses.write_text("8289D730\n")
    p = subprocess.run([sys.executable,str(s),str(addresses),
                        str(mapping),str(generated),str(profile)],
                       capture_output=True,text=True)
    assert p.returncode and "Profile has uncompiled NativeX PPC hooks" in p.stderr+p.stdout
    assert "0x8289D888=ClearF" in p.stderr+p.stdout

    addresses.write_text("8289D730\n8289D730\n")
    p = subprocess.run([sys.executable,str(s),str(addresses),str(mapping),str(generated)],
                       capture_output=True,text=True)
    assert p.returncode and "Duplicate hook" in p.stderr+p.stdout
# Check the checked-in USA profile against the ACTUAL compiled allowlist.
from configparser import ConfigParser
project = Path(__file__).resolve().parents[1] / "native_port"
cfg = ConfigParser(interpolation=None)
assert cfg.read(project / "dev/legacy_native_x/hulk_native_x_profile.ini", encoding="utf-8")
required = {key.removeprefix("0x").upper():method for key,method in cfg.items("hooks")}
compiled = {line.split("#",1)[0].strip().removeprefix("0x").upper()
            for line in (project / "native_hook_addresses.txt").read_text().splitlines()}
assert not (missing := (set(required) - compiled)), (
    "Missing compiled XDK method wrappers: " +
    ", ".join("0x"+key+"="+required[key] for key in sorted(missing)))
assert required.get("82888D68") == "Clear"
assert required.get("82888C40") == "ClearF"
# A checked-in address alone is not enough: the translator's guest->host
# map must contain the exact AOT entry the compiled XEX will call.
import csv
with (project / "analysis/guest_host_mapping.csv").open(encoding="utf-8-sig",
                                                       newline="") as stream:
    rows = list(csv.DictReader(stream))
registered = {r["guest_address"].removeprefix("0x").upper(): int(
                  r["native_entry"], 16) for r in rows}
# The two new source-pinned segment boundaries are validated against
# real generated DEFINE_REX_FUNC bodies in the actual Windows build.
# Do not fabricate historical host PE addresses for new functions.
segment_roles = {"82886428": "KickSegment", "82885FF8": "NewSegment"}
assert all(required.get(addr)==role for addr,role in segment_roles.items())
assert not (absent := (set(required)-set(registered)-set(segment_roles))), (
    "Profile guest functions missing from PPC host map: " +
    ", ".join(sorted(absent)))
assert registered["82888D68"] == 0x1410ECD70, "USA Clear PPC/AOT mapping drift"
assert registered["82888C40"] == 0x141FEC5A0, "USA ClearF PPC/AOT mapping drift"

with tempfile.TemporaryDirectory() as tmp:
    out = Path(tmp) / "hooks.cpp"
    subprocess.run([sys.executable, str(s), str(project / "native_hook_addresses.txt"),
        str(project / "analysis/guest_host_mapping.csv"), str(out),
        str(project / "dev/legacy_native_x/hulk_native_x_profile.ini")], check=True)
    cpp = out.read_text()
    for address in ("82338A00","82338A18"):
        assert "HULK_EOR_CAMERA_GETTER_HOOK(" + address + ")" in cpp
    assert "HULK_EOR_HAVOK_CATCHUP_HOOK(82738B58)" in cpp
    assert "HULK_EOR_HAVOK_CATCHUP_HOOK(82611740)" not in cpp
    assert "HULK_NATIVE_X_HOOK(82738B58" not in cpp
    for address, role in segment_roles.items():
        assert "HULK_NATIVE_X_HOOK(" + address + "," in cpp
        assert "case 0x" + address + "u: return true;" in cpp
        assert "case 0x" + address + "u: return OriginalSourceCall::" + role + ";" in cpp
        assert "case 0x" + address + "u: return native_x_renderer::Call::k" + role + ";" not in cpp
    assert "role==::hulk::eor::xdk::OriginalSourceCall::KickSegment || role==::hulk::eor::xdk::OriginalSourceCall::NewSegment" in cpp
# Seed preparation and actual hook generation must agree about new USA
# entrypoints which did not exist in the old PE mapping. Failure here is
# cheap, whereas discovering this drift on the private runner wastes a build.
from seed_hulk_ppc_tails import PINNED_SOURCE_HOOKS, PINNED_USA_SHA256, required_hook_targets
from unittest.mock import patch
import hashlib
expected_hooks = {0x82338A00,0x82338A18,0x82885FF8,0x82886428,
                  0x82339C18,0x82339C90,0x82338AE8,0x82338B20,0x82738B58,
                  0x825BAAC8,0x825BAC08,0x82667648,0x826676C0,0x8268BF98,0x82841DB0,0x825E7668,0x825B9FE8,0x825EA070,0x82676328,0x826B45B8,0x826B46B0,0x82640930,0x825F9D48,0x82688E98,0x82688980,0x82688B00,0x82688038,0x82687E58,0x826896A8}
# Direct original widget routines must have codegen bodies but must not
# become XDK hooks. Seed them automatically from the menu dispatcher.
menu_calls = {0x825B8270,0x825BDEE0,0x825B9528,0x825B9D98,0x8271D340,0x8271AA60}
expected = expected_hooks | menu_calls
assert PINNED_SOURCE_HOOKS == expected
unmapped = {int(x,16) for x in compiled if x} - {int(x,16) for x in registered}
assert unmapped <= expected_hooks, (
    "Source-only hook absent from pinned seed set: " +
    ", ".join(f"0x{x:08X}" for x in sorted(unmapped-expected_hooks)))
for address in ("826B45B8","826B46B0"):
    assert f"HULK_EOR_SAVE_CRC_HOOK({address})" in cpp
    assert f"HULK_NATIVE_X_HOOK({address}," not in cpp
assert "TryNativeEorSaveCrc(0x##addr,ctx,base)" in cpp
for address in ("82688E98","82688980","82688B00","82688038"):
    assert f"HULK_EOR_TEXTURE_LIFECYCLE_HOOK({address})" in cpp
    assert f"HULK_NATIVE_X_HOOK({address}," not in cpp
lifecycle = cpp[cpp.index("#define HULK_EOR_TEXTURE_LIFECYCLE_HOOK"):cpp.index("#define HULK_EOR_TEXTURE_RELOCATION_HOOK")]
assert lifecycle.index("const auto asset=ctx.r3.u32") < lifecycle.index("__imp__sub_##addr(ctx,base)") < lifecycle.index("ObserveOriginalEorTextureLifecycle")
assert "native_x_renderer::detail::Enter" not in lifecycle
assert "HULK_EOR_TEXTURE_RELOCATION_HOOK(82687E58)" in cpp
assert "HULK_NATIVE_X_HOOK(82687E58," not in cpp
relocation = cpp[cpp.index("#define HULK_EOR_TEXTURE_RELOCATION_HOOK"):cpp.index("#define HULK_EOR_TEXTURE_DESTRUCTION_HOOK")]
assert relocation.index("CaptureOriginalEorTextureRelocation") < relocation.index("__imp__sub_##addr(ctx,base)") < relocation.index("FinishOriginalEorTextureRelocation")
assert "native_x_renderer::detail::Enter" not in relocation
assert "HULK_EOR_TEXTURE_DESTRUCTION_HOOK(826896A8)" in cpp
assert "HULK_NATIVE_X_HOOK(826896A8," not in cpp
destruction = cpp[cpp.index("#define HULK_EOR_TEXTURE_DESTRUCTION_HOOK"):cpp.index("#define HULK_EOR_RENDER_ITEM_TRACE_HOOK")]
assert destruction.index("const auto asset=ctx.r3.u32") < destruction.index("ForgetOriginalEorTextureDestruction") < destruction.index("__imp__sub_##addr(ctx,base)") < destruction.rindex("ForgetOriginalEorTextureDestruction")
assert "native_x_renderer::detail::Enter" not in destruction
assert "HULK_EOR_MATERIAL_TRACE_HOOK(825F9D48)" in cpp
assert "HULK_NATIVE_X_HOOK(825F9D48," not in cpp
assert "HULK_EOR_PARTICLE_TEXTURE_HOOK(82640930)" in cpp
assert "HULK_EOR_MATERIAL_TRACE_HOOK(82640930)" not in cpp
assert "HULK_NATIVE_X_HOOK(82640930," not in cpp
particle = cpp[cpp.index("#define HULK_EOR_PARTICLE_TEXTURE_HOOK"):cpp.index("#define HULK_EOR_MATERIAL_TRACE_HOOK")]
assert particle.index("const auto particle_data=ctx.r4.u32") < particle.index(
    "ObserveOriginalParticleTextureOwners(particle_data,base)") < particle.index(
    "__imp__sub_##addr(ctx,base)") < particle.rindex(
    "ObserveOriginalParticleTextureOwners(particle_data,base)")
assert "native_x_renderer::detail::Enter" not in particle
assert "HULK_EOR_CITY_LOD_FALLBACK_HOOK(825B9FE8)" in cpp
assert "HULK_NATIVE_X_HOOK(825B9FE8," not in cpp
assert "HULK_EOR_FOG_RENDER_HOOK(825E7668)" in cpp
assert "HULK_NATIVE_X_HOOK(825E7668," not in cpp
assert "HULK_EOR_FMOD_UPDATE_HOOK(82841DB0)" in cpp
assert "HULK_NATIVE_X_HOOK(82841DB0," not in cpp
fmod = cpp[cpp.index("#define HULK_EOR_FMOD_UPDATE_HOOK"):cpp.index("#define HULK_EOR_AUDIO_MENU_HOOK")]
assert fmod.index("CaptureOriginalFmodUpdate") < fmod.index("__imp__sub_##addr(ctx,base)") < fmod.index("FinishOriginalFmodUpdate")
assert "native_x_renderer::detail::Enter" not in fmod
assert "HULK_EOR_FONT_WRAPPER_HOOK(82676328)" in cpp
assert "HULK_NATIVE_X_HOOK(82676328," not in cpp
assert "DispatchOriginalFontEndWrapper(ctx,base,&__imp__sub_##addr)" in cpp
assert "HULK_EOR_VM_DISPATCH_HOOK(825EA070)" in cpp
assert "HULK_NATIVE_X_HOOK(825EA070," not in cpp
assert "DispatchOriginalEorVmNative(ctx,base,&__imp__sub_##addr)" in cpp
assert "HULK_EOR_PC_MENU_HOOK(825BAAC8)" in cpp
assert "HULK_NATIVE_X_HOOK(825BAAC8," not in cpp
assert "HULK_EOR_PC_MENU_HOOK(825BAC08)" in cpp
assert "HULK_NATIVE_X_HOOK(825BAC08," not in cpp
for address in ("82667648","826676C0","8268BF98"):
    assert f"HULK_EOR_RENDER_ITEM_TRACE_HOOK({address})" in cpp
    assert f"HULK_NATIVE_X_HOOK({address}," not in cpp
for address in menu_calls:
    assert f"{address:08X}" not in compiled
    assert f"HULK_NATIVE_X_HOOK({address:08X}," not in cpp
for address in ("82339C18","82339C90","82338AE8","82338B20"):
    assert "HULK_EOR_CAMERA_SPEED_HOOK(" + address + ")" in cpp
    assert "HULK_NATIVE_X_HOOK(" + address not in cpp
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    (root/"analysis").mkdir()
    (root/"src/launcher").mkdir(parents=True)
    (root/"game").mkdir()
    (root/"analysis/guest_host_mapping.csv").write_text(
        "guest_address,native_entry\n0x8289D730,0x140001000\n")
    (root/"src/launcher/input_hook.cpp").write_text("REX_HOOK_RAW(sub_8289D730)")
    hooks = root/"native_hook_addresses.txt"
    hooks.write_text("\n".join(f"{a:08X}" for a in sorted(expected_hooks)))
    (root/"game/default.xex").write_bytes(b"synthetic fixture only")
    try:
        required_hook_targets(root)
    except ValueError as exc:
        assert "pinned original USA XEX" in str(exc)
    else:
        raise AssertionError("Incorrect USA XEX accepted")
    with patch.object(hashlib, "sha256") as digest:
        digest.return_value.hexdigest.return_value = PINNED_USA_SHA256
        assert set(required_hook_targets(root)) == expected | {0x8289D730}
        for entry in (0x825BAAC8,0x825BAC08):
            hooks.write_text("\n".join(f"{a:08X}" for a in sorted(expected_hooks - {entry})))
            assert set(required_hook_targets(root)) == (expected - {entry}) | {0x8289D730}
        no_menu=expected_hooks - {0x825BAAC8,0x825BAC08}
        hooks.write_text("\n".join(f"{a:08X}" for a in sorted(no_menu)))
        assert set(required_hook_targets(root)) == no_menu | {0x8289D730}
        hooks.write_text("\n".join(f"{a:08X}" for a in sorted(expected_hooks))+"\n82738B5C\n")
        try:
            required_hook_targets(root)
        except ValueError as exc:
            assert "0x82738B5C" in str(exc)
        else:
            raise AssertionError("Unknown PPC hook accepted")
# Test the real optional-symbol selector without executing a synthetic
# input through the production XEX hash gate.
import ast
source_tree = ast.parse(s.read_text(encoding="utf-8"))
wanted_assignments = {"SOURCE_EOR_FENCE_ISSUE", "SOURCE_EOR_FENCE_RECOVERY"}
wanted_functions = {"select_optional_symbols", "select_fence_authority_hooks"}
nodes = [n for n in source_tree.body if
         (isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and
          t.id in wanted_assignments for t in n.targets)) or
         (isinstance(n, ast.FunctionDef) and n.name in wanted_functions)]
scope = {}
exec(compile(ast.Module(body=nodes, type_ignores=[]), str(s), "exec"), scope)
select = scope["select_fence_authority_hooks"]
issue, recovery, alternate = "82885958", "828946A0", "828941E8"
for issue_count in range(3):
    for recovery_count in range(3):
        for alternate_count in range(3):
            for mask in range(8):
                occupied = {a for i, a in enumerate((issue, recovery, alternate)) if mask & (1 << i)}
                symbols = {issue: [issue.lower()] * issue_count,
                           recovery: [recovery.lower()] * recovery_count,
                           alternate: [alternate.lower()] * alternate_count}
                selected_issue, selected_recovery = select(symbols, occupied)
                primary_ok = recovery_count == 1 and recovery not in occupied
                alternate_ok = alternate_count == 1 and alternate not in occupied
                expected_issue = primary_ok and (not alternate_count or alternate_ok) and issue_count == 1 and issue not in occupied
                expected_recovery = sorted([a.lower() for a, ok in ((recovery, primary_ok), (alternate, alternate_ok)) if ok])
                assert selected_recovery == expected_recovery
                assert selected_issue == ([issue.lower()] if expected_issue else [])
print("GPU strong-hook generator synthetic and full Hulk profile tests: OK")

# The EoR replay needs the authentic USA XDK SetTexture implementation.
# The generated wrapper must not be omitted merely because this source-only
# guest entry has no old NativeX PE mapping row.
hook_source = s.read_text(encoding="utf-8")
assert 'SOURCE_EOR_RETAINED_TEXTURE = {"82870A68"}' in hook_source
assert "HULK_EOR_RETAINED_TEXTURE_HOOK('+addr+')\\n' for addr in retained_texture_hooks" in hook_source
game_config = (Path(__file__).resolve().parents[1] /
               "native_port/recompiler/config/game.toml").read_text(encoding="utf-8")
assert "\n[[function]]\nat = 0x82870A68\n" in game_config
# Test exact-one codegen symbol selection. Missing, duplicate and occupied
# entries must never produce a wrapper.
wanted_assignments |= {"SOURCE_EOR_RETAINED_TEXTURE"}
wanted_functions |= {"select_optional_symbols"}
nodes = [n for n in source_tree.body if
         (isinstance(n, ast.Assign) and any(isinstance(t, ast.Name) and
          t.id in wanted_assignments for t in n.targets)) or
         (isinstance(n, ast.FunctionDef) and n.name in wanted_functions)]
scope = {}
exec(compile(ast.Module(body=nodes, type_ignores=[]), str(s), "exec"), scope)
selector = scope["select_optional_symbols"]
catalog = scope["SOURCE_EOR_RETAINED_TEXTURE"]
assert selector(catalog, {"82870A68": ["82870a68"]}, set()) == ["82870a68"]
assert selector(catalog, {}, set()) == []
assert selector(catalog, {"82870A68": ["82870A68", "82870A68"]}, set()) == []
assert selector(catalog, {"82870A68": ["82870A68"]}, {"82870A68"}) == []
# The capture path brackets the original PPC implementation with exact
# before/after owner snapshots, and the original call is always preserved.
bridge = (Path(__file__).resolve().parents[1] /
          "native_port/src/eor_xdk_hook_bridge.cpp").read_text(encoding="utf-8")
start = bridge.index("void DispatchOriginalRetainedSetTexture(")
end = bridge.index("\n}", start) + 2
dispatch = bridge[start:end]
call_state = dispatch.index("OriginalRetainedTextureHistory::Call call")
original_call = dispatch.index("try {(*original)(ctx,base);}", call_state)
assert call_state < original_call < dispatch.rindex("g_retained_texture_bindings.Finish")
assert "OriginalSetTextureBodyMatches(read)" in dispatch
print("Original USA retained XDK texture hook seed and fail-closed selection: OK")
