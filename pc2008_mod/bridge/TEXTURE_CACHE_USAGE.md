# PC Xbox texture Stuff Pack: experimental cache integration

Use build_texture_cache.py with --pc-index, --pc-arc (original PC
TEXTURES.ARC), --xb-index, --xb-arc, --streams, --region, and
--out <original PC game directory>/HulkBridge/textures.
Output directory must not exist. Original archives are read-only.
Each eligible DXT1/DXT5 higher-resolution texture is stored under the
SHA256 of the complete original PC DDS. Inspect report.json and exclude
any visually incompatible content before enabling EnableXboxTextureCache=1
in HulkPC.ini. Delete or rename the cache and disable the option to revert.
No original PC index replacement is necessary.

The ASI hooks named D3DX9_35 in-memory texture imports only if found
and the current IAT slot matches the real export. This path is experimental:
the exact original game texture-load call has not been observed. If the
game uses a different loader, the hook may install zero slots or no
replacement may occur. No per-draw work; hashing and file reads occur
only during eligible texture creation. Explicit dimensions matching the original DDS are promoted to the higher
resolution; intentional resizing, mip truncation, format conversion and
metadata output requests are not changed. A refused or rescaled replacement falls back to the
original load. Original D3D9/DXVK DLL is untouched.

PC TXFL embedded DDS evidence: https://www.zenhax.com/viewtopic.php@t=9223.html
and https://reshax.com/topic/238-arc-files-from-the-incredible-hulk-game-2008/.
Architecture inspiration: NFS MW Xbox 360 Stuff Pack (texture conversion
and separate graphics ASI), reTHAWed (individual console assets/effects),
Saints Row 2 Juiced (converted assets and native PC patches).
No other game's code or assets copied.

Portable DDS parser and synthetic Python tests executed locally.
Win32 ASI compilation and actual game/GPU acceptance still required.

2026-11-30: The D3DX Ex source-sized request policy was compiled and executed
with GCC and Clang on synthetic cases. Existing opt-in remains unchanged.
No actual game texture-load call or Windows build was verified. This is not a
geometry/zone streaming or fog fix; see native_port/docs/HULK_CITY_LOD_FOG_2026-11-08.md
for independent Xbox source findings. The PC equivalents of HiResDataset and
ZoneLowLod must be verified separately. Do not increase camera far plane or
remove fog alone as a replacement for high-detail geometry.

## Restore original Xbox artwork without upscaling

The cache generator now optionally includes same-dimension DXT1/DXT5 resources
with distinct original BC mip contents and identical resource names/hashes.
Use `--include-same-resolution` and set `EnableXboxSameResolutionTextures=1`
in the existing ASI configuration. Default remains disabled for this new
class of replacements; higher-resolution behavior is unchanged. The engine
continues to reject format/shape changes, fewer mip levels, deliberate
resizing, ambiguous ownership and metadata-only differences. The builder
records `replacement_kind` for comparison. This permits original artwork
changes that were previously discarded solely due to equal resolution.
It does not add missing objects or shader passes. Regression cases added;
not executed in this session because both compute containers are returning
ClientError. No real cache generated, Win32 compilation or visual test.

## 2026-11-30: original PC input and selective stream source

Actual HULK.EXE PE import table confirms d3dx9_35.dll imports
D3DXCreateTextureFromFileInMemoryEx at IAT RVA 003CC320 (no basic 2D
in-memory import). This is static evidence for the existing hook, not
proof of execution. Actual original PC texture index and archive directory
end both 131661931; all 1365 records are TXFL with embedded DDS and matching
name CRCs. 783 DXT1, 398 DXT5, 184 other; 1180 BC DDS have exact mip extents
under the audited size formula, one has additional bytes. 729 shared IDs
with USA Xbox, 345 without linked streams. These are input counts, not
converted texture counts.

`--samples` accepts the retained Hulk_TexStreams_Samples.zip directly,
validating each manifest name CRC, offset, size, reserved field and stream
prefix against the pinned original Xbox index. Existing full ARC path
remains unchanged. Default now excludes ui_, hud_, frontend_, system_
resources from console artwork replacement to preserve PC input prompts
and menus; --include-platform-ui explicitly overrides. New regression
cases added, not executed: compute container stopped responding again
after materializing the two full TexStreams volumes. No actual output DDS
cache or Windows package generated in this pass. Original data untouched.

## Native PC archive path (experimental)

`stage_pc_texture_overrides.py --pc-index ... --pc-arc ... --cache ... --out ...`
converts verified cache entries to PC TXFL records when the format, dimensions,
mip count and full DDS size are unchanged. Original PC TXFL and DDS headers
are preserved exactly; only BC blocks are replaced. Combine the generated
world.json group with other PC-native archive groups, resolving payload paths
relative to the combined manifest. `build_hulk_pc_bridge.py --pc-index ...
--pc-data ... --manifest ... --output-dir ...` builds the coherent staged Data
package. No raw Xbox record or new texture without a verified PC template is
accepted. Higher resolution textures remain on the separate D3DX path until
PC TXFL metadata is decoded. No game install or original-file changes.
Synthetic regression added, not executed (compute unavailable); no real
texture cache or Windows gameplay verified.

### Exact original mip selection for native TXFL

When a higher-resolution Xbox DDS has an exact matching PC mip extent and
sufficient subsequent levels, the staging converter now copies that original
BC mip subset. It also accepts extra source mip levels at the original size.
It preserves the PC TXFL envelope, DDS header, format, dimensions, mip count
and byte length. It rejects missing levels, format/aspect mismatch, and
identical artwork. No BC recompression or resampling occurs. The full-size
Xbox DDS remains available via the existing separate D3DX replacement path;
this native ARC path restores artwork at the original PC resolution only.
See Microsoft DDS layout: https://learn.microsoft.com/en-us/windows/win32/direct3ddds/dds-file-layout-for-textures
Stage reports count source_mip_subsets separately. Real game visual acceptance
and high-resolution TXFL metadata changes remain unverified.
