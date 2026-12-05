# Isolate native SM3 submission from original-PC enhancement hooks

This is a correction to the executing D3D9 path, not a new offline
catalog. In the previous source, NativeShaderBank::Ensure/EnsureGamma
called the same CreateVertexShader/CreatePixelShader virtual methods
hooked by the PC shader cache, allowing the optional cache to replace
a shader after its source bytecode had been authenticated. ExecuteBoundPass
called hooked CreateStateBlock, SetTexture, SetSamplerState and Apply.
The PC AF/MIP logic restores/replays sampler requests at those boundaries
and tracks successful engine requests. That could change native SM3
samplers, the captured driver state, and the original engine request
cache. NativeGeometry's future indexed submission through the device
also must not re-enter original Draw substitution or scoped PC HUD/FOV.

Added an allocation-free per-thread, per-device RAII stack. It is
active only during native shader creation and from immediately before
CreateStateBlock through the complete native pass restoration. While
active on that device, creation, texture/sampler binding, state-block
capture/apply and all four draw methods dispatch directly to their
real D3D9 functions. No PC cache mutations or enhancement replays.
For state blocks with a shared already-hooked vtable, GetDevice identifies
the active device, and the added reference is released. Regular game
draws outside this scope are unchanged. No global disabling or config
changes. Nested scopes for other devices are supported; no attempt to
make a multithreaded game device safe (existing original hook admission
continues to reject these devices).

Actual portable GCC and Clang C++20 -O2 -Wall -Wextra -Werror -pthread
-fsanitize=undefined -fno-sanitize-recover=all compiled and executed
the new test, each passing 10000 mock driver transactions, same/different
device nesting, exception unwinding, thread-local isolation, exact
snapshot/restore and resumption of normal sampler behavior. Tested Git
blobs 55d50cfbd34c0cdb87271630e08975e820e60fea and
b783fe743a21ea62ee4485186a74e71732bc9aa0.
This is a mock driver regression, not real D3D9 validation. Windows
integration and gameplay not compiled or exercised in this pass.
No newly enabled source pass, resource conversion, destruction closure,
Release workflow modification or ZIP. Run 349 failed its Xbox NativePC
Vulkan smoke test; PC ASI was skipped because the run explicitly
selected xbox_nativepc, not because it depends on that job.
