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