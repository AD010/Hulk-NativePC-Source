# Actual original ScreenRect dynamic-stream submission

The six prior original indexed draw call sites are not the specialized
ScreenRect renderer. Direct disassembly of original HULK.EXE (SHA256
6d71e479de73a5e3ee5f3a924ed2dc6f79aea9f0aac43b5984b1f77193d3b233)
identifies EScreenRectShader class dc906809, factory constructor
005db8dd and vtable 008024cc, material constructor 005db872 and
vtable 00802490. Factory render loop 005dbb4d calls 005dba46 at
005dbb8b with factory ECX and list stack argument (ret 4). The
original list body uploads color and uses 005def97 to allocate
four 12-byte positions (z=0) for a triangle strip. 005df005
unlocks the dynamic VB, binds stream with original byte offset,
then calls D3D9 DrawPrimitive, return 005df040. Renderer+1c
is the buffer owner, +20 primitive type, +24 primitive count,
+28 stride, +2c byte offset. Declaration comes from factory+c4.
Original 005dea25 sets actual byte offset and updates allocator.
No indexed-model assumption for this route.

Added exact aligned atomic CALL replacement at 005dbb88
(508bcee8b6feffff). Eight original function digests independently
checked from PE image and checked before runtime patch. New
fastcall adapter calls the unchanged original thiscall body
with scoped factory/list. Live D3D9 OnDraw, not OnDrawIndexed,
now tries this opt-in route with exact factory class/mode,
specialized item vtable, original tagged getter and wrapper,
renderer/device identity, both snapshots, exact one-element
FLOAT3 POSITION0 declaration, real stream/offset/stride and
buffer bounds, exact PC shader pair and previously pinned
USA shader source hashes. Reuses authenticated shared material
and global executor, original net half-pixel correction and
state transaction. Original fallback only before submission
and successful state rollback. No new default or generation
11 replacement admission; state block recording excluded.

Actual local GCC and Clang C++20 strict warnings and UBSan
each passed eight synthetic original-object layouts and 360
malformed/changing-state rejections. Original PE instruction
bytes and code hashes obtained directly from saved HULK.EXE.
Tested portable header and regression Git blobs
1acda287c76c08ec1ef1906fb44493f73a8e710d and
b9857303b64b93803465775513b3d338673a9633.
Windows hook integration and actual game submission not tested.
This is a real additional execution callsite for an already
bounded shared pass, not a proof of world rendering, clouds,
lighting, skinning or 818 destruction closures. No archive
changes, workflow changes or ZIP. Prior candidate 181/818
retained. Parallel checkpoint 13 remains source-only animation
recovery; it does not supply live PC skin-matrix ABI.
