/*
 * display.patron/src/p_display_internal.h
 * Private opaque module boundaries inside display.patron.
 *
 * Pure C23 — ZERO static inline, ZERO Metal/ObjC/Win32/OS headers.
 */
#ifndef P_DISPLAY_INTERNAL_H
#define P_DISPLAY_INTERNAL_H

#include "bs_abi_guest_rpc.h"
#include "bs_abi_patron_services.h"
#include "bs_abi_selftest.h"
#include "bs_bellows_mem_ops.h"
#include "bs_forge_display_contract.h"
#include "bs_forge_resource_contract.h"
#include "bs_forge_sync_contract.h"
#include "bs_forge_temper_contract.h"
#include "bs_forge_window_contract.h"
#include "bs_nibbler.h"

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct p_dxgi_kit         p_dxgi_kit_t;
typedef struct p_display_selftest p_display_selftest_t;

typedef struct p_dxgi_kit_deps {
    const bs_forge_resource_service_v1_t *res;
    const bs_forge_display_service_v1_t  *disp;
    const bs_forge_sync_service_v1_t     *sync;
    const bs_forge_temper_service_v1_t   *temper;
    const bs_forge_window_service_v1_t   *win;
    const p_display_service_v1_t         *disp_svc;
    bs_nibbler_t                         *nibbler;
    bs_mem_t                             *mem;
} p_dxgi_kit_deps_t;

p_dxgi_kit_t                      *p_dxgi_kit_create(const p_dxgi_kit_deps_t *deps);
void                               p_dxgi_kit_destroy(p_dxgi_kit_t *kit);
const p_dxgi_service_v1_t         *p_dxgi_kit_get_service_v1(p_dxgi_kit_t *kit);
const bs_guest_rpc_service_v1_t   *p_dxgi_kit_get_rpc_v1(p_dxgi_kit_t *kit);

p_display_selftest_t              *p_display_selftest_create(const p_dxgi_service_v1_t *dxgi,
                                                             const bs_forge_resource_service_v1_t *res,
                                                             bs_mem_t *mem);
void                               p_display_selftest_destroy(p_display_selftest_t *st);
const bs_selftest_gfx_service_v1_t *p_display_selftest_get_service_v1(p_display_selftest_t *st);

#ifdef __cplusplus
}
#endif

#endif /* P_DISPLAY_INTERNAL_H */
