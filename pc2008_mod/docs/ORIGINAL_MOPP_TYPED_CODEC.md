# Original HavokMopps typed endian migration (2026-12-03)

Scope: original HAVOKMOP.ARC, not general Havoks, damage scripts, or a
second physics world. The original PC executable supplies hkClass reflection,
not guessed all-word endian swaps. Pinned original inputs only.

The original hkClass constructor at 0x667b90 copies the serialized class
descriptor from 12 stack arguments. Static initialization call witnesses
include hkpRigidBody at 0x7c65e1, hkpMoppCode at 0x7c6dc1,
hkpStorageExtendedMeshShape at 0x7c4a44 and its mesh subpart at 0x7c4981.
The corresponding native root sizes are 512, 64, 48, 224 and 80 bytes for
RigidBody, MoppBvTreeShape, MoppCode, StorageExtendedMeshShape and its
MeshSubpartStorage. Reflection member entries are 24 bytes. The extractor
recovers 230 class initializers from the pinned original PE32.

Both platform layouts are 32-bit with matching remaining layout rule
bytes. The second byte is 1 on PC, 0 on Xbox (little-endian flag).
Across all 360 PC and 1018 Xbox records, the exact same 45 class names
and signatures occur in identical order, and the five virtual object
classes and relocation graph agree. Numeric fields are migrated using
the native PC class hierarchy and reflected type, array and member
offset information. Serialized pointer placeholders remain zero;
all seven local and four global relocations per record are consumed.
Virtual fixups, section tables and class signature words are rewritten.
Serialized-ignored cache fields and padding are retained as opaque bytes,
not declared recovered runtime state. All original MOPP instruction bytes
are preserved without word swapping. The fourth index word in each
triangle record is not treated as a vertex index.

Actual local test on the original authenticated corpus:
- PC: 360 records, 35747 vertices, 48232 triangles, 851456 MOPP bytes.
- Xbox: 1018 records, 161343 vertices, 249928 triangles, 4578304 MOPP bytes.
- Every original record converted both ways with exact byte roundtrip.
- Every vertex and material index checked within its array (three vertex
  slots per four-word triangle), typed array extents checked for overlap.
- Six corruptions rejected: byte-order flag, user tag, class name marker,
  section extent, MOPP array count and global relocation target.
- Optional private output actually generated: 1018 candidate records,
  14281747 bytes. No game payloads committed.

Run pc2008_mod/tools/mopp_codec.py --help for arguments. The converter uses
audit_pc_world_witnesses.py for original index and ARC extent validation.
Output is intentionally not installable. The byte roundtrip is a
structural/serialization check, not native physics simulation or proof
of equivalent MOPP VM execution. Need original loader acceptance,
matching collision/visible models and object/QuickData dependencies,
and actual gameplay. No default settings, ASI code, release workflow,
or NativePC recomp changed in this commit.

The complete owner Xbox USA GameStop 7z was located in Drive. Both
authorized file materialization and raw-file connector retrieval refused
the 5814940958-byte archive with HTTP 413 (268435456-byte download
limit reported by the connector). Missing Xbox skeleton not extracted.
Continue with exact local uploaded originals, not a substituted revision.
