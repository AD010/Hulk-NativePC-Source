# NativePC Dataset source boundary — 2026-12-29

This change adds two bounded native components to the canonical USA source path.

## Authenticated archive source

`OriginalDatasetArchive` selects a full-USA `INDEX.IND` paired with the exact same physical directory as the selected graphics archives, requires the full SHA-pinned USA global index, checks the exact 1,114-entry `Datasets` group, and verifies that every indexed extent is inside the selected archive. Resource reads return the exact packed bytes; they do not silently decompress or reinterpret them.

## Named-group framing codec

`ParseGroups` / `SerializeGroups` cover the observed system-resource framing:

- NUL-terminated group name;
- 32-bit group record count;
- repeated `resource_id, body_size, auxiliary, body[body_size]`;
- little-endian PC or big-endian Xbox numeric framing;
- original group and record order retained.

Bodies are deliberately opaque. This codec does not globally byte-swap bodies, infer class fields, fix pointers, or claim that an arbitrary Dataset resource has this group-stream layout. The caller must first supply the exact group-stream boundary; in particular, the `_engine_` wrapper has a distinct prefix.

## Evidence and remaining decoding boundaries

The 2026-12-26 archive audit records 1,114 USA Dataset resources and 71,952 nested entries. Its system-resource comparison found 13 Xbox `_app_` groups / 1,551 records, five `_engine_` groups / 21 records, and 233 Xbox `_shader_effects_` records. The 923 PC/Xbox common Dataset IDs are not byte-identical as a whole.

A separate strict scan accepted 65 chained raw-DEFLATE resources (11,245 blocks, 734,601,240 decoded bytes); 11 other resources containing incidental `PK` signatures did not pass that validator. The native runtime in this change does **not** yet include that chain decoder or the original codec boundary at USA `826AECB0`.

The five-word / 20-byte QDMetadata endian-prefix contract applies only to the 199 equal-size common records proven by the research audit. It is not a complete QDMetadata schema and is not applied globally here.

**This is not complete Dataset semantic integration.** Remaining work includes the native packed-stream decoder, per-class structure schemas tied to USA callsites, resource-reference resolution, and runtime consumers for Objects, QuickDatas, QDMetadata, Models, Havok/MOPP, animation, sound and ShaderEffects. No playable-game claim follows from this source layer alone.
