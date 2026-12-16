Standalone DiligentCore pin: 074060cfd1db73064d7a18cf40df86af6531520c.
The nine Vulkan-only patches are preserved verbatim from the previously reviewed upstream series at https://github.com/ElGuslml/NativeXRenderer/tree/fa19ea85fec5c7f7f8a2df82d6c4a86548817b52/diligent_patches .
Upstream MIT notice is retained in LICENSE.upstream.txt. DiligentCore itself retains its upstream license. SuperResolution patches 0003–0005 are intentionally omitted: the independent game has no DLSS/FSR module dependency. This directory contains no compatibility renderer code.

Local 0013 reports real vkQueuePresentKHR results and retries recoverable image acquisition failures. The nine upstream patches remain unchanged.
Local 0014 enables shaderClipDistance on supporting Vulkan devices for explicitly exported native EoR clip distances.

Local 0016 bounds nonblocking Vulkan image acquisition retries to 50 ms before returning a recoverable result. Patch 0013 retains deferred acquisition; no stale image is presented. Queue/fence synchronization is unchanged.

Local 0017 ports DiligentCore PR #697's clang-cl compatibility change: clang-cl uses the MSVC frontend options without also inheriting the pure-Clang warning bundle. This removes duplicated compiler diagnostics and preserves the existing portable ISA policy; no renderer/runtime behavior changes.
