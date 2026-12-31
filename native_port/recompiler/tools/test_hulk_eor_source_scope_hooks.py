#!/usr/bin/env python3
"""Guard source-authenticated EoR PPC call-through scopes in direct XEXRecomp."""
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[3]
GAME = ROOT / "native_port/recompiler/config/game.toml"
HOOKS = ROOT / "native_port/recompiler/src/game/tu1_hooks.cpp"
DRAW = ROOT / "native_port/src/eor_xdk_draw_capture.h"
ITEM = ROOT / "native_port/src/eor_original_item_draw_owner.h"
STATE = ROOT / "native_port/src/eor_xdk_source_scope_state.h"
LEGACY = ROOT / "native_port/src/eor_xdk_hook_bridge.cpp"
ADDRESS_BOOK = ROOT / "native_port/native_hook_addresses.txt"

def fail(message):
    raise AssertionError(message)

def function_cases(source, function_name):
    start = source.find("inline constexpr bool " + function_name)
    if start < 0:
        fail(f"missing source proof function: {function_name}")
    brace = source.find("{", start)
    depth = 0
    end = None
    for i in range(brace, len(source)):
        if source[i] == "{":
            depth += 1
        elif source[i] == "}":
            depth -= 1
            if depth == 0:
                end = i
                break
    if end is None:
        fail(f"unterminated proof function: {function_name}")
    body = source[brace:end + 1]
    return {int(x, 16) for x in re.findall(r"case\s+0x([0-9a-fA-F]{8})u", body)}

def wrapper_body(source, address):
    name = f"{address:08X}"
    pattern = rf"PPC_EXTERN_FUNC\(__imp__sub_{name}\);\s*PPC_FUNC\(sub_{name}\)\s*\{{(.*?)\n\}}"
    match = re.search(pattern, source, re.S | re.I)
    if not match:
        fail(f"XEX source override missing literal PPC_FUNC(sub_{name})")
    body = match.group(1)
    if len(re.findall(rf"\b__imp__sub_{name}\s*\(\s*ctx\s*,\s*base\s*\)", body, re.I)) != 1:
        fail(f"sub_{name} must call its original generated body exactly once")
    return body

def main():
    hooks = HOOKS.read_text(encoding="utf-8")
    draw = DRAW.read_text(encoding="utf-8")
    item = ITEM.read_text(encoding="utf-8")
    state = STATE.read_text(encoding="utf-8")
    legacy = LEGACY.read_text(encoding="utf-8")
    game = GAME.read_text(encoding="utf-8")

    shader_methods = function_cases(draw, "ProvenUsaEorShaderMethodEntry")
    item_methods = function_cases(draw, "ProvenUsaEorRenderItemMethodEntry")
    if len(shader_methods) != 20:
        fail(f"expected 20 source-verified shader methods, found {len(shader_methods)}")
    if len(item_methods) != 22:
        fail(f"expected 22 source-verified per-item methods, found {len(item_methods)}")

    draw_methods = {0x82667648, 0x826676C0, 0x8268BF98}
    pass_and_material = {0x825F84C0, 0x825F8A50}
    end_vertices_helpers = {0x8288D8F8}
    all_methods = shader_methods | item_methods | draw_methods | pass_and_material | end_vertices_helpers

    for address in shader_methods:
        body = wrapper_body(hooks, address)
        if "DirectEorShaderMethodScope" not in body:
            fail(f"sub_{address:08X} does not hold an EoR shader scope across original PPC")
    for address in item_methods | draw_methods:
        body = wrapper_body(hooks, address)
        if "DirectEorRenderItemScope" not in body:
            fail(f"sub_{address:08X} does not hold an EoR render-item/geometry scope")
    for address, observer in (
        (0x825F84C0, "ObserveDirectEorShaderPass"),
        (0x825F8A50, "ObserveDirectEorMaterialDescriptor"),
    ):
        body = wrapper_body(hooks, address)
        if observer not in body:
            fail(f"sub_{address:08X} omits its source setter observer")

    end_vertices_body = wrapper_body(hooks, 0x8288D8F8)
    original_call = "__imp__sub_8288D8F8(ctx, base)"
    capture_call = "HulkCaptureEndVerticesAfterOriginal(ctx, base)"
    if end_vertices_body.count(original_call) != 1 or end_vertices_body.count(capture_call) != 1:
        fail("EndVertices function override must call the original helper once and capture once")
    if end_vertices_body.index(original_call) > end_vertices_body.index(capture_call):
        fail("EndVertices capture must execute after the original guest helper body")

    # These are real generated-function overrides, not macro-generated
    # names: upstream FindOverrides scans literal PPC_FUNC(sub_XXXXXXXX).
    found = {int(x, 16) for x in re.findall(
        r"PPC_FUNC\(sub_([0-9a-fA-F]{8})\)", hooks)}
    if found != all_methods:
        fail("literal XEX override inventory differs from source evidence: "
             f"missing={sorted(all_methods-found)}, extra={sorted(found-all_methods)}")

    config_functions = {int(x, 16) for x in re.findall(
        r"(?m)^\[\[function\]\]\s*\n\s*at\s*=\s*0x([0-9a-fA-F]{8})\s*$", game)}
    if not all_methods <= config_functions:
        fail(f"game.toml omits source entries: {sorted(all_methods-config_functions)}")

    for symbol in (
        "g_source_shader_method_stack", "g_source_shader_method_depth",
        "g_source_shader_rejected_nesting", "g_applied_item_material",
        "g_source_pass_history", "g_source_material_history", "g_last_source_pass",
        "g_engine_geometry_entry", "g_engine_geometry_base",
    ):
        if "inline thread_local" not in state or symbol not in state:
            fail(f"shared ReX-free TLS state missing: {symbol}")
    if '#include "eor_xdk_source_scope_state.h"' not in legacy:
        fail("legacy NativePC producer is not using the shared TLS state")
    for symbol in ("g_source_shader_method_stack", "g_source_shader_method_depth",
                   "g_source_shader_rejected_nesting", "g_applied_item_material",
                   "g_source_pass_history", "g_source_material_history", "g_last_source_pass",
                   "g_engine_geometry_entry", "g_engine_geometry_base"):
        if re.search(rf"\bthread_local\b[^;\n]*\b{symbol}\b", legacy):
            fail(f"legacy file still owns a duplicate TLS instance: {symbol}")

    if "guest_memory::Read" not in hooks or "ProvenUsaEorShaderMethodVtablePair" not in hooks:
        fail("direct scope validation does not use checked guest reads and live shader vtables")
    if "ProvenUsaEorRenderItemMethodVtablePair" not in hooks:
        fail("per-item scope does not validate the original shader/item vtable pair")
    if "0x82642BD8u" not in hooks or "0x82642C30u" not in item or "0x82642C44u" not in item:
        fail("verified USA source LR/mesh ownership checks are missing")
    # Fingerprints are FNV-1a over the section-mapped USA loaded image.
    # The previous raw-file VA-ImageBase values were invalid for .text.
    for pin in ("0x463268e7d83483f1ull", "0xd34f839f3b155fd4ull",
                "0x72a12b5eecbee6edull"):
        if pin not in item:
            fail("section-mapped USA item draw code pin missing: " + pin)
    for stale in ("0x808f65319777b5e6ull", "0x3dd4ad253a230bdfull",
                  "0x849996e1c3529135ull"):
        if stale in item:
            fail("legacy raw-file image fingerprint remains active: " + stale)

    print(f"[HULK/XEX-EOR-SOURCE-SCOPES] {len(shader_methods)} shader methods, "
          f"{len(item_methods)} item methods, {len(draw_methods)} mesh/geometry entries, "
          "2 material/pass setters, and 1 EndVertices helper have literal original call-through overrides.")
    return 0

if __name__ == "__main__":
    try:
        sys.exit(main())
    except AssertionError as exc:
        print(f"[HULK/XEX-EOR-SOURCE-SCOPES] FAIL: {exc}", file=sys.stderr)
        sys.exit(1)
