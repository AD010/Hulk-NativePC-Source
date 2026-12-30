#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HULK_XEX_GUEST_BRIDGE_ABI_V1 1u
#define HULK_XEX_GUEST_ADDRESS_SPACE_BYTES UINT64_C(0x100000000)
#define HULK_XEX_GUEST_PHYSICAL_4K_WINDOW UINT32_C(0xE0000000)
#define HULK_XEX_GUEST_PHYSICAL_4K_HOST_BIAS UINT32_C(0x00001000)

#define HULK_XEX_D3DDEVICE_DRAW_VERTICES UINT32_C(0x8288DF30)
#define HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES UINT32_C(0x8288E318)
#define HULK_XEX_D3DDEVICE_DRAW_INDEXED_VERTICES_UP UINT32_C(0x8288DE90)
#define HULK_XEX_D3DDEVICE_DRAW_VERTICES_UP UINT32_C(0x8288D908)
#define HULK_XEX_D3DDEVICE_SET_RENDER_TARGET UINT32_C(0x8287F2C0)
#define HULK_XEX_D3DDEVICE_SET_DEPTH_STENCIL_SURFACE UINT32_C(0x8287F628)
#define HULK_XEX_D3DDEVICE_CLEAR_F UINT32_C(0x82888C40)
#define HULK_XEX_D3DDEVICE_RESOLVE UINT32_C(0x828897F8)
#define HULK_XEX_D3DDEVICE_BEGIN_TILING UINT32_C(0x8288A900)
#define HULK_XEX_D3DDEVICE_END_TILING UINT32_C(0x8288AD98)
#define HULK_XEX_D3DDEVICE_SWAP UINT32_C(0x82880778)
#define HULK_XEX_D3DDEVICE_END_VERTICES UINT32_C(0x8288D8F8)

#define HULK_XEX_BRIDGE_OK 0
#define HULK_XEX_BRIDGE_UNHANDLED 1
#define HULK_XEX_BRIDGE_INVALID_ARGUMENT (-1)
#define HULK_XEX_BRIDGE_CAPTURE_DISABLED (-2)
#define HULK_XEX_BRIDGE_EXCEPTION (-3)

typedef struct HulkXexPpcRegistersV1 {
    /* Snapshot of the XEXRecomp guest registers needed by the EoR host. */
    uint64_t r[32];
    double f[32];
    uint64_t lr;
} HulkXexPpcRegistersV1;

/*
 * Valid only for the synchronous duration of the host callback. The token
 * is opaque: only nested_guest_call may dereference it inside the XEX module.
 */
typedef int32_t (*HulkXexNestedGuestCallV1)(
    void* guest_thread_token,
    uint32_t guest_function,
    const uint32_t* arguments,
    uint32_t argument_count,
    uint32_t* result);

typedef struct HulkXexGuestCallV1 {
    uint32_t struct_size;
    uint32_t abi_version;
    uint32_t guest_function;
    uint32_t reserved;
    HulkXexPpcRegistersV1 registers;
    void* guest_memory_base;
    uint64_t guest_memory_size;
    void* guest_thread_token;
    HulkXexNestedGuestCallV1 nested_guest_call;
} HulkXexGuestCallV1;

typedef int32_t (*HulkXexSourceCallV1)(
    void* host_user,
    const HulkXexGuestCallV1* guest_call);

typedef struct HulkXexHostServicesV1 {
    uint32_t struct_size;
    uint32_t abi_version;
    void* host_user;
    HulkXexSourceCallV1 source_call;
} HulkXexHostServicesV1;

/* Implemented by the existing NativePC host, not the XEX guest module. */
int32_t HulkNativeBuildXexHostServicesV1(HulkXexHostServicesV1* services);
/* Call only after HulkXexRuntimeInstallHostServicesV1 succeeds and before kernel::Boot. */
int32_t HulkNativeEnableXexHostServicesV1(void);
/* Disable direct host mode on guest-runtime shutdown or failed startup. */
int32_t HulkNativeDisableXexHostServicesV1(void);

/* Implemented inside the XEXRecomp runtime module. */
int32_t HulkXexRuntimeInstallHostServicesV1(const HulkXexHostServicesV1* services);
int32_t HulkXexRuntimeDisableHostServicesV1(void);

#ifdef __cplusplus
} /* extern "C" */
#endif

#ifdef __cplusplus
#include <type_traits>

static_assert(std::is_standard_layout_v<HulkXexPpcRegistersV1>);
static_assert(std::is_trivially_copyable_v<HulkXexPpcRegistersV1>);
static_assert(offsetof(HulkXexPpcRegistersV1, r) == 0);
static_assert(offsetof(HulkXexPpcRegistersV1, f) == sizeof(uint64_t) * 32);
static_assert(offsetof(HulkXexPpcRegistersV1, lr) ==
              sizeof(uint64_t) * 32 + sizeof(double) * 32);
static_assert(std::is_standard_layout_v<HulkXexGuestCallV1>);
static_assert(std::is_trivially_copyable_v<HulkXexGuestCallV1>);
#endif
