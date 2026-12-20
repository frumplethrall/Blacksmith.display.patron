/* display.patron/src/p_display_kit_dxgi.c — Temper adapter, VRAM, output & mode queries. */
#include "p_display_kit_dxgi_internal.h"
#include "bs_forge_services_contract.h"
#include <stdio.h>
#include <string.h>

static void dxgi_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    if (n > 0u) (void)bs_mem_copy(NULL, dst, cap, src, n);
    dst[n] = '\0';
}

static int dxgi_get_adapter_desc(void *ctx, uint32_t idx, p_dxgi_adapter_desc_t *out) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out || idx != 0u) return BS_FORGE_ERR_NOENT;
    (void)bs_mem_zero(k->deps.mem, out, sizeof(*out));
    const bs_temper_profile_t *tp = (k->deps.temper && k->deps.temper->profile)
                                        ? k->deps.temper->profile : NULL;
    if (tp && tp->win_gpu.gpu_name[0]) {
        const bs_temper_win_gpu_t *g = &tp->win_gpu;
        dxgi_copy_str(out->description, sizeof(out->description), g->gpu_name);
        out->vendor_id         = g->vendor_id;
        out->device_id         = g->device_id;
        out->subsys_id         = g->subsys_id;
        out->revision          = g->revision;
        out->is_discrete       = (g->device_type == BS_TEMPER_GPU_TYPE_DISCRETE) ? 1u : 0u;
        out->dedicated_vram    = g->effective_vram_bytes ? g->effective_vram_bytes : g->nominal_vram_bytes;
        out->shared_sys_mem    = tp->phys_mem_bytes ? (tp->phys_mem_bytes / 2ull) : (8ull << 30);
        out->win_driver_ver_hi = g->win_driver_ver_hi;
        out->win_driver_ver_lo = g->win_driver_ver_lo;
    } else {
        dxgi_copy_str(out->description, sizeof(out->description), "Blacksmith Metal 4 Adapter");
        out->vendor_id      = 0x10DEu;
        out->device_id      = 0x2F04u;
        out->subsys_id      = (0x2F04u << 16u) | 0x10DEu;
        out->revision       = 0xA1u;
        out->is_discrete    = 1u;
        out->dedicated_vram = 12ull << 30;
        out->shared_sys_mem = 8ull << 30;
    }
    out->luid_low  = 0x0000B501u ^ (out->device_id & 0xFFFFu);
    out->luid_high = 0;
    return BS_FORGE_OK;
}

static int dxgi_query_vmem(void *ctx, uint32_t idx, p_dxgi_vmem_info_t *out) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out || idx != 0u) return BS_FORGE_ERR_NOENT;
    (void)bs_mem_zero(k->deps.mem, out, sizeof(*out));
    p_dxgi_adapter_desc_t ad;
    (void)dxgi_get_adapter_desc(k, 0u, &ad);
    uint64_t budget = ad.dedicated_vram, usage = 0ull;
    if (k->deps.res && k->deps.res->vt && k->deps.res->vt->get_budget_usage) {
        uint64_t live_b = 0ull, live_u = 0ull;
        k->deps.res->vt->get_budget_usage(k->deps.res->res, &live_b, &live_u);
        if (live_b > 0ull && (budget == 0ull || live_b < budget)) budget = live_b;
        usage = live_u;
    }
    out->budget                    = budget;
    out->current_usage             = (usage <= budget) ? usage : budget;
    out->available_for_reservation = budget / 2ull;
    return BS_FORGE_OK;
}

static void dxgi_live_metrics(const p_dxgi_kit_t *k, uint32_t *w, uint32_t *h, uint32_t *hz) {
    bs_display_metrics_t m;
    (void)bs_mem_zero(k->deps.mem, &m, sizeof(m));
    if (k->deps.win && k->deps.win->get_display_metrics) {
        k->deps.win->get_display_metrics(k->deps.win->ctx, &m);
    }
    *w  = m.display_w ? m.display_w : (m.window_w ? m.window_w : 1920u);
    *h  = m.display_h ? m.display_h : (m.window_h ? m.window_h : 1080u);
    *hz = m.refresh_hz ? m.refresh_hz : 60u;
}

static int dxgi_get_output_desc(void *ctx, uint32_t ad_idx, uint32_t out_idx, p_dxgi_output_desc_t *out) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out || ad_idx != 0u || out_idx != 0u) return BS_FORGE_ERR_NOENT;
    (void)bs_mem_zero(k->deps.mem, out, sizeof(*out));
    uint32_t w = 0u, h = 0u, hz = 0u;
    dxgi_live_metrics(k, &w, &h, &hz);
    dxgi_copy_str(out->device_name, sizeof(out->device_name), "\\\\.\\DISPLAY1");
    out->right                    = (int32_t)w;
    out->bottom                   = (int32_t)h;
    out->refresh_num              = hz * 1000u;
    out->refresh_den              = 1000u;
    out->bits_per_color           = 10u;
    out->attached                 = 1u;
    out->hdr_capable              = 1u;
    out->min_luminance            = 0.01f;
    out->max_luminance            = 1000.0f;
    out->max_full_frame_luminance = 500.0f;
    return BS_FORGE_OK;
}
