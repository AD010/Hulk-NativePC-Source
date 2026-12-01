# Original PC Stuff Pack: coherent world resource installation
The original engine's resource index identifies archive category and resource
CRC; a model is not a complete world object. The verified Xbox source schema
contains ZoneStreamManager/HiResDataset/ZoneLowLod, and BruceBreakableData
has its own LODDistSq. Original Objects/QuickDatas VM and Havok packfiles
are separate from geometry. See native_port/docs/HULK_CITY_LOD_FOG_2026-11-08.md
and HULK_US_HAVOK_51_PACKFILE_AUDIT_2026-11-15.md. These are source witnesses,
not confirmed PC runtime dependency edges.
 
The PC bridge now supports a single combined candidate index with converted
Models and ShaderEffects archives. Every changed record declares its
group-qualified dependencies; unresolved links abort before any package
is published. Original data are untouched. All groups share one final
index and individually revalidated internal ARC directory. Output is a
staged Data directory, not a live-installed package. Do not mix it with
the previous single-ARC HulkBridge.map or copy it over the installed game
until native visual and gameplay checks succeed. The old single-ARC mode
is unchanged. The final report explicitly distinguishes declared edge
closure from complete original VM/physics/streaming graph verification.
 
Next actual conversion prerequisites: typed object and QuickData fields,
normal/damaged/destroyed model ownership, PC vertex and material layout,
typed Havok class conversion, and actual zone load/unload sequence. Do not
treat matching CRCs or arbitrary binary word hits as proof of object links.
Synthetic multi-group regression added; not run because container access
returned ClientError. No actual translated model, object or physics assets
were produced in this pass.

## CPU feature restoration through the original PC ASI (2026-12-01)

User-approved extension: resource conversion alone is not sufficient when the
original PC engine lacks the consumer for an Xbox-only object, material,
destruction stage, or event. Keep original HULK.EXE (PE32/i386, SHA-256
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233)
as the executing game. Use the existing Xbox CPU recompile as a source
of function semantics and dependency evidence; do not restart codegen or
reverse engineering when previously generated source is available.
Implement only missing functionality in the existing PC x86 ASI target
or a strictly necessary native PC module. No Xbox runtime, guest memory
address space, XEX dependency, or x64 DLL loaded into the x86 process.

Priority of implementation:
1. Trace the real Xbox object/QuickData consumer and VM ownership, including
   intact/damaged/destroyed model IDs, breakable events and fragment lifetime.
   Compare with original PC consumer; transfer only the absent behavior.
2. Restore missing model/material and streaming/LOD consumers; use verified
   resource IDs, platform-correct record layouts, and original PC ownership,
   allocation and loading methods. Do not invent references by scanning CRCs.
3. Adapt missing collision/destruction behavior to the existing PC Havok
   world and scheduler. Never start a second simulation or apply the Xbox
   object offsets to a PC Havok pointer. Preserve save and mission semantics.
4. Add missing lighting/shadow/effect consumers only after proving the
   original PC shader bindings and valid D3D9 device state.

For each selected function recover the existing generated implementation,
guest entry and callers, reachable dependencies, memory reads/writes,
object layout and lifetime, globals and side effects. Translate semantics
into ordinary x86 C/C++ with explicit-width integers, native allocation,
verified PC calling conventions and typed resource handles. Resolve every
PC hook independently on the pinned executable, with expected instruction
bytes and ownership checks; unknown addresses disable that feature.
Exercise reference vectors against the original recovered implementation
before enabling a runtime hook. Keep feature gates conservative until a
real game scene and save/reload test pass. Do not ship raw generated game
code, private assets or dumps to the public source repository.

Verified starting evidence at 925fa39e109e1651a8e803d40dcd4cc6176ef2cb:
- native_port/analysis/guest_host_mapping.csv maps guest entry addresses to
  addresses in a particular x64 host image. It is not an x86 call table.
- native_port/generated/rexglue.cmake locates generated/default/sources.cmake
  and links the generated object target to rex::runtime. Only the build
  recipe is tracked in generated/ in the accessible source and input repos;
  generated function bodies must be recovered from existing private build
  outputs before a source-equivalent transfer can be claimed.
- native_port/analysis/hulk_usa_havok_step_abi_2026-11-25.json documents guest
  world step 0x82509C18 and split prepare 0x82508F60.
  hulk_usa_original_outer_physics_clock_2026-11-25.json identifies the
  Xbox outer update 0x82611740 and 60 Hz fixed-step constant. These establish
  Xbox ABI only, not PC offsets or proof that PC is missing these functions.
- native_port/src/eor_native_lod.cpp is host-side residency policy, not
  recovered original PPC logic. Use it as a reference only when its native
  PC resource ownership and streaming contracts can be demonstrated.

Keep all changes in pc2008_mod/ on main; read native_port/ and private
build provenance without modifying them. Maintain a single existing
workflow. This section records the cross-chat engineering direction;
no gameplay function transfer or x86/GPU verification is claimed by it.

## Large virtual texture packages

The world builder now replaces validated, equal-size PC TXFL records at
their original offset inside a separate virtual ARC copy. Original game
files are never opened for writing. Other records and the original index
remain byte-identical when only these textures change. Model/effect
replacements retain append semantics. The former 1000-entry batch limit
is replaced by bounded record counts and the existing runtime 512 MiB
ARC / 8 MiB index and directory limits. A regression with 1001 BC2 TXFL
replacements exercises the full world builder; execution is pending.
