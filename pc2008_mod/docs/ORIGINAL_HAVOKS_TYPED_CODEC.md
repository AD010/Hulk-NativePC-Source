# Original HAVOKS typed physics resource codec — 2026-12-03

Continuation of mopp_codec.py, not a replacement for the native PC physics
runtime. The original packfile envelope in HAVOKS differs from HAVOKMOP:
six zero bytes, NUL-terminated CRC resource name, endian-specific length,
one-byte flag 1, then the Havok packfile.

The original PC reflection table confirms a 48-byte hkMatrix3 at +16
in hkpRagdollMotorConstraintAtom, followed by three motor pointers at +64.
Other member types use the same audited reflection decoder as MOPP.
All virtual objects are allocated in distinct serialized ranges, local
array/string extents validated, object relocations checked against the
original native class inheritance, and every root must be reachable from
hkpPhysicsData. The exact 75 class-name/signature entries in the PC corpus
also cover the Xbox corpus. A byte roundtrip does not prove runtime
simulation equivalence.

Local real original-corpus run:
- 465 PC and 1582 Xbox records converted in both directions; exact roundtrip
  for all 2047. 1582 private candidate records produced.
- 6053 Xbox rigid bodies, 5209 boxes, 1631 translated convex shapes, 7
  transformed convex shapes, 561 convex vertex shapes, 150 capsules,
  123 cylinders, 236 constraint instances, 149 limited hinge and 87
  ragdoll constraint data records. These are serialized virtual object counts.
- 321 shared resource IDs: zero byte-identical PC counterparts after
  conversion. Do not overwrite original PC collision owners blindly.
- Seven mutations on a pinned original sample rejected: endian flag,
  resource tag, section size, root class offset, incompatible object
  relocation, empty system array with retained fixup, class-name marker.

The 1018 previously converted MOPP records and 1582 HAVOKS records are
separate offline candidates. Destruction QuickData, resource association
with visible models, and native loader/game acceptance still need work.
No original game bytes published; no default ASI settings or other
project files changed. CLI help documents required private original inputs.

Skeleton search: the three private banks
Hulk_EoR_Original_AOT_SourceBank_PRIVATE.zip,
Hulk_USA_EoR_runtime_bank_PRIVATE.zip and
Hulk_USA_EoR_Vulkan_AOT_2026-11-22_PRIVATE.zip contain shaders/material
banks, no file named Skeleton or 7e17163e. The hulk-cloud release
asset inventory likewise lists no separate skeleton. The existing
PC SKELETON.ARC is not an Xbox input. Full disc acquisition via existing
Drive connector remains blocked by size; do not change sharing or
substitute another index. The previously verified older-index
sky animation and the USA disc must each be checked independently.
