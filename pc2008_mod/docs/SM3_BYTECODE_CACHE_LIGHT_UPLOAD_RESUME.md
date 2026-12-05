# SM3 continuation: verified CPU bytecode cache and PC light upload witness

Started from 876170fb6a778b5de47e7086972a3e5749d69614. Preserved concurrent
e55c036c2b801e3d9e1d6bf60ce117e4c25d0166 ScreenRect dynamic Draw route
and native animation checkpoint 14. Private checkpoint a3824157667806b4eefbd571aa7af783bd8f9d3f
documents complete logical compressed USA vector/quaternion sample paths,
not a recovered PC skin matrix ABI. No archives re-extracted or replaced.

NativeShaderBank::Ensure now caches only authenticated CPU bytecode
after ReadProgram succeeds. The per-bank bounded LRU (32 programs,
at most 16 MiB of bytecode) survives draw-local Clear() of COM objects,
and is invalidated after a successfully authenticated Open of a new ABI
and program root. No device reference retained by this cache; shader
creation and bytecode read-span analysis still occur on driver cache misses.
No newly enabled pass or measured in-game FPS gain. Integration commit
79115226165cf5e7cceb69a332e503d583e43ce1.

Original model-owner capture now checks the authenticated active PC group-2
float route against actual D3D9 VS/PS constants, bit-for-bit, with another
CPU light and route snapshot. It records only verified physical uploads,
once per model/surface/effect/ordinal; known keys avoid repeated full reads.
Original raw PC light observations retained. This is source evidence, not
a PC-to-Xbox lighting translation. The 7-vector original PC and 34-vector
Xbox layouts must not be equated. Integration 2f31cc56e527 and f2f1ed7e0a61.

Actual standalone GCC and Clang C++20 -O2 -Wall -Wextra -Werror
-fsanitize=undefined -fno-sanitize-recover=all passed both new regressions
(each 10000 loop cases plus explicit edge cases). Matching tested Git blobs:
cache 2dd9d42ea756aa42388287b9c7a9859624406bd9,
cache test a837da8c49044088bfaca3bdfad6aea730d57a5c,
light 3f95dea535884fae8cd5c4bf5b320577456b8864,
light test 4ded15e3d3e68a4cd7c1d6b30fddc62626420eb6.
Registered both in the existing CMake regression loop. Full Win32 build,
real D3D9 draw and game validation not run; DNS blocks direct git checkout
and the local environment lacks Windows SDK. No workflow or release ZIP changes.

Remaining: full live SM3 material/geometry/texture admission; source-backed
Xbox lighting producer mapping; PC active-track/bone palette producer and
its actual D3D9 upload, then verified use of checkpoint 14 decoder;
original Xbox merged-cloud model/object and render target graph;
postprocessing beyond ScreenRect; destruction closure still 181/818
(last verified checkpoint, not remeasured). Do not infer completion from
portable tests. Preserve original fallback for unproved routes.
