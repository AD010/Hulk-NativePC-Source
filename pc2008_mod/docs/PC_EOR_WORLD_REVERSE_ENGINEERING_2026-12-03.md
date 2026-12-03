# PC EoR world, destruction, sky and Havok reverse-engineering witnesses (2026-12-03)

Read-only investigation of the owner's original private binaries and archives.
No game bytes or generated game code are published here. No runtime hooks
were installed in this pass. All addresses below are preferred-image VAs
for the pinned original PC HULK.EXE SHA-256
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233
(image base 0x400000, PE32/i386). Disassembly with GNU objdump -d -Mintel.
Use RVAs relative to the actual loaded base only after executable identity
and complete ABI/lifetime verification.

## Index-generation mismatch (new direct corpus finding)

The owner's Xbox index SHA 46e6c6ec9f7428ba3a1737ab7ebad564c1b027b006c3e35156d2e036ab8b2820
and index SHA ad22432b3484d079080047a5d6b8a0bffa54b7e8affba1d2273003d9b3c6090d
have identical resource counts, and identical Objects, Models, Havoks and
QDMetadatas records. They are **not interchangeable**: QuickDatas differs
in 2369 entries, Animations in 1849, Datasets in 32. For the authenticated
QuickDatas ARC SHA 1a18692e8161783758382e61ef693821837ac0ce9dbe6ee5f82546cddd7343db,
the little-endian internal directory offset is 0x31b080; only the former
index has this end. The latter gives 0x31afb8 (200 bytes earlier).
The tree_e_big_data record 0x8b185240 begins at 1647196 with the correct
index, not 1646996; the earlier offset starts inside preceding data.
The original PC QuickDatas SHA
03a6f92ae18dbe27e84f5eccac4304489c42754fd5f44271e1306372a73c65aa
matches PC index end 0x26b28c. Never silently rebase offsets or mix
different generations to make a conversion pass.

## Direct object corpus evidence

| Header class | PC | Xbox |
|---|---:|---:|
| EIBruceBreakable | 243 | 853 |
| EIBuilding | 128 | 244 |
| EIBuildingStoreFront | 2 | 277 |
| EICityBlock | 179 | 180 |
| EIInstanceLoadBalancerCluster | 76 | 137 |

Read 2443/2444 PC and 3937/3938 Xbox object headers with verified name CRC.
One record on each side is unsupported by the bounded header reader.
Of 1865 paired recognized headers, 140 use different class names.
These are object definitions, not counts of live game instances.
A shared resource ID is not proof of an identical class or layout.
Example city block 0x00f4e11d: 453 PC bytes vs 8747 Xbox bytes; the latter
contains storefront instance fields absent in the former.
Do not attribute the extra content to a draw distance setting alone.

## Actual dependency witnesses

The research tool audit_pc_world_witnesses.py validates exact SHA pins,
the little-endian ARC internal directory offset, record bounds, uppercase
CRC of object names, first property names and typed reference token for
two specific original records. It is not a generic EoR property parser.

- tree_d_big (0x0147936d, EIBruceBreakable): BreakableData field CRC
  0xec4d98de, PC target QuickDatas 0x64da397e (632 bytes), Xbox target
  0x8b185240 (784 bytes). Both named records checked against the original
  indexes and correct archive generations. The PC also has tree_e_big_data
  at that second ID, but its payload is 632 bytes, not 784. The Xbox
  record includes BruceBreakableParticle metadata absent from the
  selected PC record. These are dependency facts, not a typed payload
  conversion. Separate QDMetadatas schema records for BruceBreakableData
  (0x9e3a10af, 912 bytes), BruceBreakableStage (0x6bf3f4d9, 1424 bytes)
  and BruceBreakableParticle (0x52664003, 392 bytes) exist on both platforms.
  Named fields include stages, havok, model, health, chainDamage,
  breakParticles, LODDistSq and havokMoppOverride; field storage, arrays
  and fixups still require complete decoding.
- skydomedynamic (0xdf45ec5d, EISkyDomeDynamic): StarModel field CRC
  0x39630464, PC target 0, Xbox target 0x1978ab74. The latter resolves
  to a 47071-byte original Xbox Models record named starmesh with
  StarField material; no matching Models ID in PC. Cannot enable the
  missing stars without a native mesh and compatible material.
  Both object definitions have TextureRepeats, ScrollSpeedX/Y, Roundness,
  CloudTexture, CloudNormalMap and other named properties. A property
  existing on PC does not establish correct rendering of it.

## Original PC function-level evidence

EIBruceBreakable registered at 0x7afef0 via 0x6055a0 with callbacks
0x425b90 (allocation and construction), 0x425bb0 (construction on supplied
storage), 0x425bc0 (destruction). Allocation size 0x124; constructor
0x4247e0, destructor 0x424b80. Multiple subobjects/vtables are initialized.
These are lifecycle functions, not yet proven damage or fracture hooks.

EISkyDomeDynamic registered at 0x7b5f40 with callbacks 0x4c35a0,
0x4c35c0 and 0x4c3340, constructor 0x4c33c0, destructor 0x4c3210.
Allocation size 0xbc. Constructor assigns original vtable 0x7e2abc,
allocates a separate 0x110-byte object and stores it at +0xb4;
global 0x871ab8 is set to the instance and cleared by the destructor.
Therefore the PC engine already has the dynamic sky class. It is not
necessary to invent a second sky manager. EISkyManager registration
xref 0x7b4586; a separate original initialization sequence at
0x4977a2..0x497812 resolves named sunlight, SkyDomeDynamic, SkyIrradiance_1,
FXData_Day and FXData_Night references. ESkyDomeDynamicShaderLow is
referenced by the original registration sequence at 0x5970ba.
BlendTimeOfDay_ff exists as a string, but a live call path was not
established. No time-controller hook or full high-detail shader pass
has been implemented.

Original settings read path: 0x4ac49b (havokKillHeight, float stored
at instance +0x30), 0x4ac4fe (maxHavokFragments, float at +0x34),
0x4ac566 (shadowsEnabled, boolean at +0x28). These are observed
writes, not proof of their downstream semantics or safe replacement.
Original havokWorld / Quickdata::Engine::HavokWorldSetup reference
at 0x4acc3b..0x4accaa; native call 0x4e1490. Preserve original world
ownership, do not create a second physics simulation.

## Havok actual PC binary reader, not a proposed third-party physics engine

MSVC RTTI chain verified from the original file:
hkBinaryPackfileReader TypeDescriptor 0x866cd4 -> CompleteObjectLocator
0x843b78 -> vftable 0x81d21c. Constructor 0x672430 installs that table;
original callers at 0x5ad5f5 and 0x5e93b8. ERHavok registration xref
0x5ad667; ERHavokMopp registration xref 0x5e932e.
The MOPP read routine at 0x5e9350 constructs the reader, stores it at
resource +0x1f4, reads the sized payload into native allocation, wraps
the stream, calls virtual slot +0x0c (0x672c90), then +0x14
(0x675ac0), and stores the resulting resource-related pointer at +0x1f8.
Do not infer full object type from this pointer yet.

0x672c90 loads the header (0x671640), section table (0x671740),
sections (0x672050), and performs final processing (0x6727e0).
The header loader reads 64 bytes and checks both Havok magic words;
the section table loader reads 48 bytes per section. These checks
do not prove a cross-platform layout conversion. PC and Xbox use
Havok-5.1.0-r1 but different packfile layout rules 04010001 vs 04000001.
Use the original PC reader's actual ownership and class reflection,
not a raw byte swap or an invented native solver.
Prior complete fixup inventories remain relevant.

## Verification performed

The read-only audit ran on all six pinned original inputs in the
container. Output: PC 2443 object headers, Xbox 3937; 1865 matched,
140 class changes; both tree QuickData identities and sizes correct;
PC StarModel empty and Xbox StarModel 1978ab74. Three negative controls
also executed: mismatched Xbox index/ARC rejected by checked_arc;
mutated property envelope rejected for both PC and Xbox sky objects.
The audit tool is not in the runtime or release path and no binaries
were built or modified. Still required: typed QD field and fixup
decoding, native object factory/serialization integration, real
destruction and sky update traces, compatible model/shader translation,
and live game acceptance. No new runtime readiness percentage inferred.
