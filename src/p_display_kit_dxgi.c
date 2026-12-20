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

static void dxgi_push_mode(p_dxgi_mode_desc_t *out, uint32_t max_m, uint32_t *cnt,
                           uint32_t w, uint32_t h, uint32_t hz, uint32_t fmt) {
    if (*cnt >= P_DXGI_MAX_MODES) return;
    if (out && *cnt < max_m) {
        p_dxgi_mode_desc_t *m = &out[*cnt];
        m->width = w; m->height = h; m->refresh_num = hz * 1000u; m->refresh_den = 1000u;
        m->dxgi_format = fmt; m->scanline_order = 1u; m->scaling = 0u; m->_pad = 0u;
    }
    (*cnt)++;
}

static int dxgi_enum_modes(void *ctx, uint32_t ad_idx, uint32_t out_idx, uint32_t dxgi_fmt,
                           p_dxgi_mode_desc_t *out_modes, uint32_t max_modes, uint32_t *out_count) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out_count || ad_idx != 0u || out_idx != 0u) return BS_FORGE_ERR_NOENT;
    static constexpr uint32_t kStdModes[][2] = {
        { 3840u, 2160u }, { 2560u, 1440u }, { 1920u, 1200u }, { 1920u, 1080u },
        { 1600u,  900u }, { 1280u,  800u }, { 1280u,  720u }, { 1024u,  768u }, { 800u, 600u }
    };
    uint32_t nw = 0u, nh = 0u, nhz = 0u, cnt = 0u;
    dxgi_live_metrics(k, &nw, &nh, &nhz);
    uint32_t fmt = dxgi_fmt ? dxgi_fmt : 87u; /* DXGI_FORMAT_B8G8R8A8_UNORM */
    dxgi_push_mode(out_modes, max_modes, &cnt, nw, nh, nhz, fmt);
    if (nhz != 60u) dxgi_push_mode(out_modes, max_modes, &cnt, nw, nh, 60u, fmt);
    for (size_t i = 0u; i < sizeof(kStdModes) / sizeof(kStdModes[0]); i++) {
        uint32_t sw = kStdModes[i][0], sh = kStdModes[i][1];
        if (sw > nw || sh > nh || (sw == nw && sh == nh)) continue;
        dxgi_push_mode(out_modes, max_modes, &cnt, sw, sh, nhz, fmt);
        if (nhz != 60u) dxgi_push_mode(out_modes, max_modes, &cnt, sw, sh, 60u, fmt);
    }
    *out_count = cnt;
    return BS_FORGE_OK;
}

p_dxgi_kit_t *p_dxgi_kit_create(const p_dxgi_kit_deps_t *deps) {
    if (!deps) return NULL;
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)bs_mem_host_calloc(deps->mem, 1u, sizeof(*k));
    if (!k) return NULL;
    k->deps = *deps;
    k->lock = (bs_lock_t)BS_LOCK_INIT;
    k->svc.size                        = (uint32_t)sizeof(k->svc);
    k->svc.abi_version                 = P_DXGI_ABI_V1;
    k->svc.ctx                         = k;
    k->svc.get_adapter_desc            = dxgi_get_adapter_desc;
    k->svc.query_video_memory          = dxgi_query_vmem;
    k->svc.get_output_desc             = dxgi_get_output_desc;
    k->svc.enum_modes                  = dxgi_enum_modes;
    k->svc.swapchain_create            = p_dxgi_sc_create;
    k->svc.swapchain_destroy           = p_dxgi_sc_destroy;
    k->svc.swapchain_resize            = p_dxgi_sc_resize;
    k->svc.swapchain_get_buffer        = p_dxgi_sc_get_buffer;
    k->svc.swapchain_get_current_index = p_dxgi_sc_get_index;
    k->svc.swapchain_present           = p_dxgi_sc_present;
    k->svc.swapchain_get_stats         = p_dxgi_sc_get_stats;
    k->svc.swapchain_set_color_space   = p_dxgi_sc_set_cs;
    k->svc.swapchain_check_color_space = p_dxgi_sc_check_cs;
    p_dxgi_rpc_bind(k);
    return k;
}

void p_dxgi_kit_destroy(p_dxgi_kit_t *kit) {
    if (!kit) return;
    p_dxgi_sc_destroy_all(kit);
    bs_mem_host_free(kit->deps.mem, kit);
}

const p_dxgi_service_v1_t *p_dxgi_kit_get_service_v1(p_dxgi_kit_t *kit) {
    return kit ? &kit->svc : NULL;
}

const bs_guest_rpc_service_v1_t *p_dxgi_kit_get_rpc_v1(p_dxgi_kit_t *kit) {
    return kit ? &kit->rpc.service : NULL;
}
