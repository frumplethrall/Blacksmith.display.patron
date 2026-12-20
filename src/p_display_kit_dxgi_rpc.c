/* display.patron/src/p_display_kit_dxgi_rpc.c — guest.rpc.dxgi host adapters. */
#include "p_display_kit_dxgi_internal.h"
#include "bs_forge_services_contract.h"
static int rpc_get_adapter(void *c, uint32_t idx, void *out, uint32_t cap, int32_t *ret) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)c;
    if (!out || cap < (uint32_t)sizeof(p_dxgi_adapter_desc_t)) { *ret = BS_FORGE_ERR_INVALID; return BS_FORGE_OK; }
    *ret = k->svc.get_adapter_desc(k, idx, (p_dxgi_adapter_desc_t *)out);
    return BS_FORGE_OK;
}
static int rpc_query_vmem(void *c, uint32_t idx, void *out, uint32_t cap, int32_t *ret) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)c;
    if (!out || cap < (uint32_t)sizeof(p_dxgi_vmem_info_t)) { *ret = BS_FORGE_ERR_INVALID; return BS_FORGE_OK; }
    *ret = k->svc.query_video_memory(k, idx, (p_dxgi_vmem_info_t *)out);
    return BS_FORGE_OK;
}
static int rpc_get_output(void *c, uint32_t a, uint32_t o, void *out, uint32_t cap, int32_t *ret) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)c;
    if (!out || cap < (uint32_t)sizeof(p_dxgi_output_desc_t)) { *ret = BS_FORGE_ERR_INVALID; return BS_FORGE_OK; }
    *ret = k->svc.get_output_desc(k, a, o, (p_dxgi_output_desc_t *)out);
    return BS_FORGE_OK;
}
static int rpc_enum_modes(void *c, uint32_t a, uint32_t o, uint32_t fmt, void *out, uint32_t max_m, uint32_t *cnt, int32_t *ret) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)c;
    *ret = k->svc.enum_modes(k, a, o, fmt, (p_dxgi_mode_desc_t *)out, max_m, cnt);
    return BS_FORGE_OK;
}
static int rpc_sc_create(void *c, const void *d, uint32_t n, uint32_t *sc, int32_t *ret) {
    if (!d || n < (uint32_t)sizeof(p_dxgi_swapchain_desc_t)) { *ret = BS_FORGE_ERR_INVALID; return BS_FORGE_OK; }
    *ret = p_dxgi_sc_create(c, (const p_dxgi_swapchain_desc_t *)d, sc);
    return BS_FORGE_OK;
}
static int rpc_sc_destroy(void *c, uint32_t sc, int32_t *ret) { *ret = p_dxgi_sc_destroy(c, sc); return BS_FORGE_OK; }
static int rpc_sc_resize(void *c, uint32_t sc, uint32_t w, uint32_t h, uint32_t cnt, uint32_t fmt, int32_t *ret) {
    *ret = p_dxgi_sc_resize(c, sc, w, h, cnt, fmt); return BS_FORGE_OK;
}
static int rpc_sc_present(void *c, uint32_t sc, uint32_t si, uint32_t fl, int32_t *ret) {
    *ret = p_dxgi_sc_present(c, sc, si, fl); return BS_FORGE_OK;
}
static int rpc_sc_get_idx(void *c, uint32_t sc, uint32_t *idx, int32_t *ret) {
    *ret = p_dxgi_sc_get_index(c, sc, idx); return BS_FORGE_OK;
}
static int rpc_sc_get_stats(void *c, uint32_t sc, void *out, uint32_t cap, int32_t *ret) {
    if (!out || cap < (uint32_t)sizeof(p_dxgi_frame_stats_t)) { *ret = BS_FORGE_ERR_INVALID; return BS_FORGE_OK; }
    *ret = p_dxgi_sc_get_stats(c, sc, (p_dxgi_frame_stats_t *)out); return BS_FORGE_OK;
}
static int rpc_sc_set_cs(void *c, uint32_t sc, uint32_t cs, int32_t *ret) { *ret = p_dxgi_sc_set_cs(c, sc, cs); return BS_FORGE_OK; }
static int rpc_sc_chk_cs(void *c, uint32_t sc, uint32_t cs, uint32_t *sup, int32_t *ret) {
    *ret = p_dxgi_sc_check_cs(c, sc, cs, sup); return BS_FORGE_OK;
}
void p_dxgi_rpc_bind(p_dxgi_kit_t *k) {
    static const p_dxgi_wine_ops_t kOps = {
        rpc_get_adapter, rpc_query_vmem, rpc_get_output, rpc_enum_modes,
        rpc_sc_create, rpc_sc_destroy, rpc_sc_resize, rpc_sc_present,
        rpc_sc_get_idx, rpc_sc_get_stats, rpc_sc_set_cs, rpc_sc_chk_cs,
    };
    p_dxgi_wine_init_rpc(&k->rpc, &kOps, k);
}
