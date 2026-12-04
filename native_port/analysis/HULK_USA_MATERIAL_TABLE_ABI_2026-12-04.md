# USA material table ABI and sampled archive identities — 2026-12-04

Original PC HULK.EXE SHA-256 6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233.
Original mapped USA XEX SHA-256 aeb9ff9e6a16f5867b69c0cb626aa8e56d9bd96f820ddd34ab5b25f6faadde29.
Both hashes rechecked locally; the following instruction addresses were
disassembled directly from the original mapped USA image, not inferred
from the native implementation.

- 825F84C0: pass record index = state - 1, record stride 92; table
  context+112. 825F8570/78 reads sampler-state record count and first
  record from pass+87/+80. 825F8590 reads context+196. 825F859C..85FC
  consumes four-byte sampler STATE records, including two setter calls
  and a copy into context+236+4*slot. This does not read texture assets.
- 825F87B0: row = byte(context+99)*word(context+232)+selector[0].
  825F87E8 computes row*12; 825F87F8 selects pixel row context+184.
  825F895C onward begins the pixel group sequence; its equivalent
  parameter binding loop at 825F888C..8900 uses the other row at
  context+172. Original 825F9D48..9E0C independently walks texture
  groups. Low 9 bits of second BE16 select first slot; high 7 count;
  first BE16 selects the 16-byte parameter record. At 825F9DA4..9DC0
  a non-null asset supplies its wrapper at +20, otherwise raw parameter
  word +4 is used. 82675DD0..5DFC resolves wrapper+24 and forwards
  the actual texture object.
- The existing material reader already validates the row, bounds and
  ERTexture identity against live XDK binding. The generic fallback
  then incorrectly intersected those identities with the sampler
  STATE-write mask, discarding real inherited-state slots. Remove
  only that incorrect mask restriction. Current effect, actual shader
  sampling, live fetch registers and resource ownership remain required.
- Archive prefetch now forms the complete key from actual sampled
  slots, excluding known Resolve destinations where the existing
  target graph permits. No unknown hash is inferred; no missing
  sampled asset is treated as complete. The optional async prefetch
  route uses the same sampled-key logic and does not certify ownership.
  No changes to final archive material admission.

The new test models one state write and two independently bound
textures, plus stale object rejection. This is a source-confirmed
inconsistency, not evidence that #320 was rejected for this reason.
No game data, original executable bytes, or workflow changes.

## Draw-time active pass selector

Original mapped USA SHA-256 rechecked. 825F84D0 computes r11=r4-1,
825F84DC (917F00E8) stores it at context+232. 825F87D0 (813F00E8)
reads the same field and multiplies by the context+99 byte to choose
the material row. A source pass observed at function entry must not
be treated as the current pass merely because both shader objects
are still bound. At Draw, compare the actual BE field against the
observed one-based selector minus one. Reject stale or unreadable
ownership, including the font scope fallback. The generic pass refresh
also removes its same-index/same-stage early return: re-read the record
and sampler table, as already done in the inline font path. No new
shader, texture, geometry or target admission. This is a recovered
source ABI invariant, not proof that #320 hit this failure. Integrated
Windows compilation and gameplay remain outstanding.

## Follow-through: actual native material admission

Previous 9ffd39aa5ee3 corrected texture recovery/prefetch, but
HasOriginalLiveSampledPixelSlots and OriginalScalarImages still used the
state-write mask as a required sampling subset. That contradicted the
source ABI documented above and could reject the same recovered asset at
final binding. Preserve validation of the observed pass record. Permit
inherited state only with independent captured shader sampled-slot and
live fetch-register witnesses, and a nonzero bound object. The final
scalar binder requires exact original shader SHA, CTAB, reflection,
fetch, texture residency or verified Resolve ownership as before; the
special Font_Main path still requires exactly sampled mask 1. No
change to font-specific source scope admission. The archive surface
intersection still requires a unique owner. New integration regression
covers a read with no setter, absent shader/fetch proof and missing object.
No claims about the occurrence frequency of this issue in #320.
