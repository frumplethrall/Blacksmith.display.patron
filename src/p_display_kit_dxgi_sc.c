/* display.patron/src/p_display_kit_dxgi_sc.c — Option A Metal 4 DXGI swapchain ring. */
#include "p_display_kit_dxgi_internal.h"
#include "bs_forge_runtime_contract.h"
#include "bs_forge_services_contract.h"

typedef struct dxgi_fmt_ent { uint32_t dxgi_fmt, core_fmt; } dxgi_fmt_ent_t;

static const dxgi_fmt_ent_t kDxgiFmtTable[] = {
    { 87u, BS_CORE_FMT_BGRA8_UNORM      }, /* DXGI_FORMAT_B8G8R8A8_UNORM      */
    { 88u, BS_CORE_FMT_BGRA8_UNORM      }, /* DXGI_FORMAT_B8G8R8X8_UNORM      */
    { 91u, BS_CORE_FMT_BGRA8_UNORM_SRGB }, /* DXGI_FORMAT_B8G8R8A8_UNORM_SRGB */
    { 28u, BS_CORE_FMT_RGBA8_UNORM      }, /* DXGI_FORMAT_R8G8B8A8_UNORM      */
    { 29u, 71u                          }, /* DXGI_FORMAT_R8G8B8A8_UNORM_SRGB */
    { 24u, 90u                          }, /* DXGI_FORMAT_R10G10B10A2_UNORM   */
    { 10u, 115u                         }, /* DXGI_FORMAT_R16G16B16A16_FLOAT  */
};

static uint32_t dxgi_map_core_fmt(uint32_t dxgi_fmt) {
    for (size_t i = 0u; i < sizeof(kDxgiFmtTable) / sizeof(kDxgiFmtTable[0]); i++) {
        if (kDxgiFmtTable[i].dxgi_fmt == dxgi_fmt) return kDxgiFmtTable[i].core_fmt;
    }
    return BS_CORE_FMT_BGRA8_UNORM;
}

static uint64_t dxgi_retire_serial(const p_dxgi_kit_t *k) {
    if (k->deps.sync && k->deps.sync->vt && k->deps.sync->vt->submitted_serial) {
        return k->deps.sync->vt->submitted_serial(k->deps.sync->sync);
    }
    return 0ull;
}

static void dxgi_free_ring_locked(p_dxgi_kit_t *k, p_dxgi_sc_slot_t *s) {
    uint64_t ser = dxgi_retire_serial(k);
    for (uint32_t i = 0u; i < P_DXGI_MAX_BUFFERS; i++) {
        if (BS_TEX_ID_IS_VALID(s->bufs[i]) && k->deps.res && k->deps.res->vt && k->deps.res->vt->destroy_tex) {
            k->deps.res->vt->destroy_tex(k->deps.res->res, s->bufs[i], ser);
        }
        s->bufs[i].raw = 0ull;
    }
}

static int dxgi_alloc_ring_locked(p_dxgi_kit_t *k, p_dxgi_sc_slot_t *s, uint32_t w, uint32_t h,
                                  uint32_t cnt, uint32_t dxgi_fmt, uint32_t flags) {
    if (!k->deps.res || !k->deps.res->vt || !k->deps.res->vt->create_tex) return BS_FORGE_ERR_NOENT;
    if (k->deps.temper && k->deps.temper->vt && k->deps.temper->vt->validate_tex_dims &&
        !k->deps.temper->vt->validate_tex_dims(k->deps.temper->temper, BS_TEMPER_TEX_DIM_2D, w, h, 1u)) {
        return BS_FORGE_ERR_INVALID;
    }
    bs_core_texture_desc_t td;
    (void)bs_mem_zero(k->deps.mem, &td, sizeof(td));
    td.width = w; td.height = h; td.mip_levels = 1u; td.sample_count = 1u;
    td.pixel_format = dxgi_map_core_fmt(dxgi_fmt);
    td.usage_flags = 1u | 2u | 4u | ((flags & P_DXGI_SC_FLAG_CPU_UPLOAD) ? 8u : 0u);
    bs_tex_id tmp[P_DXGI_MAX_BUFFERS];
    (void)bs_mem_zero(k->deps.mem, tmp, sizeof(tmp));
    for (uint32_t i = 0u; i < cnt; i++) {
        tmp[i] = k->deps.res->vt->create_tex(k->deps.res->res, &td);
        if (!BS_TEX_ID_IS_VALID(tmp[i])) {
            uint64_t ser = dxgi_retire_serial(k);
            for (uint32_t j = 0u; j < i; j++) k->deps.res->vt->destroy_tex(k->deps.res->res, tmp[j], ser);
            return BS_FORGE_ERR_NOMEM;
        }
    }
    dxgi_free_ring_locked(k, s);
    for (uint32_t i = 0u; i < cnt; i++) s->bufs[i] = tmp[i];
    s->width = w; s->height = h; s->buf_count = cnt; s->cur_idx = 0u;
    s->dxgi_fmt = dxgi_fmt; s->core_fmt = td.pixel_format; s->flags = flags;
    return BS_FORGE_OK;
}

int p_dxgi_sc_create(void *ctx, const p_dxgi_swapchain_desc_t *desc, uint32_t *out_sc_id) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !desc || !out_sc_id) return BS_FORGE_ERR_INVALID;
    uint32_t w = desc->width ? desc->width : 1280u, h = desc->height ? desc->height : 720u;
    uint32_t cnt = desc->buffer_count ? desc->buffer_count : 2u;
    if (cnt < 2u) cnt = 2u;
    if (cnt > P_DXGI_MAX_BUFFERS) cnt = P_DXGI_MAX_BUFFERS;
    uint32_t fmt = desc->dxgi_format ? desc->dxgi_format : 87u;
    bs_lock_lock(&k->lock);
    uint32_t slot = P_DXGI_MAX_SWAPCHAINS;
    for (uint32_t i = 0u; i < P_DXGI_MAX_SWAPCHAINS; i++) {
        if (!k->scs[i].active) { slot = i; break; }
    }
    if (slot >= P_DXGI_MAX_SWAPCHAINS) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_FULL; }
    p_dxgi_sc_slot_t *s = &k->scs[slot];
    (void)bs_mem_zero(k->deps.mem, s, sizeof(*s));
    int rc = dxgi_alloc_ring_locked(k, s, w, h, cnt, fmt, desc->flags);
    if (rc == BS_FORGE_OK) {
        s->active = 1u; s->swap_effect = desc->swap_effect; s->hwnd = desc->hwnd;
        *out_sc_id = slot + 1u;
    }
    bs_lock_unlock(&k->lock);
    if (rc == BS_FORGE_OK) {
        if (k->deps.disp && k->deps.disp->vt && k->deps.disp->vt->resize_layer)
            k->deps.disp->vt->resize_layer(k->deps.disp->display, w, h);
        if (k->deps.disp_svc && k->deps.disp_svc->on_swapchain)
            k->deps.disp_svc->on_swapchain(k->deps.disp_svc->ctx, w, h);
    }
    return rc;
}

static p_dxgi_sc_slot_t *dxgi_slot_locked(p_dxgi_kit_t *k, uint32_t sc_id) {
    if (!k || sc_id == 0u || sc_id > P_DXGI_MAX_SWAPCHAINS) return NULL;
    p_dxgi_sc_slot_t *s = &k->scs[sc_id - 1u];
    return s->active ? s : NULL;
}

int p_dxgi_sc_destroy(void *ctx, uint32_t sc_id) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    dxgi_free_ring_locked(k, s);
    (void)bs_mem_zero(k->deps.mem, s, sizeof(*s));
    bs_lock_unlock(&k->lock);
    return BS_FORGE_OK;
}

int p_dxgi_sc_resize(void *ctx, uint32_t sc_id, uint32_t w, uint32_t h, uint32_t cnt, uint32_t fmt) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k) return BS_FORGE_ERR_INVALID;
    if (k->deps.sync && k->deps.sync->vt && k->deps.sync->vt->wait_idle) {
        (void)k->deps.sync->vt->wait_idle(k->deps.sync->sync, 2000u);
    }
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    uint32_t nw = w ? w : s->width, nh = h ? h : s->height;
    uint32_t nc = cnt ? cnt : s->buf_count, nf = fmt ? fmt : s->dxgi_fmt;
    if (nc < 2u) nc = 2u;
    if (nc > P_DXGI_MAX_BUFFERS) nc = P_DXGI_MAX_BUFFERS;
    int rc = dxgi_alloc_ring_locked(k, s, nw, nh, nc, nf, s->flags);
    bs_lock_unlock(&k->lock);
    if (rc == BS_FORGE_OK) {
        if (k->deps.disp && k->deps.disp->vt && k->deps.disp->vt->resize_layer)
            k->deps.disp->vt->resize_layer(k->deps.disp->display, nw, nh);
        if (k->deps.disp_svc && k->deps.disp_svc->on_swapchain)
            k->deps.disp_svc->on_swapchain(k->deps.disp_svc->ctx, nw, nh);
    }
    return rc;
}

int p_dxgi_sc_get_buffer(void *ctx, uint32_t sc_id, uint32_t idx, p_dxgi_backbuffer_t *out_bb) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out_bb) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s || idx >= s->buf_count) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    out_bb->tex_id = s->bufs[idx]; out_bb->width = s->width; out_bb->height = s->height;
    out_bb->dxgi_format = s->dxgi_fmt; out_bb->core_pixel_format = s->core_fmt;
    bs_lock_unlock(&k->lock);
    return BS_FORGE_OK;
}

int p_dxgi_sc_get_index(void *ctx, uint32_t sc_id, uint32_t *out_idx) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out_idx) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    *out_idx = s->cur_idx;
    bs_lock_unlock(&k->lock);
    return BS_FORGE_OK;
}

int p_dxgi_sc_present(void *ctx, uint32_t sc_id, uint32_t sync_interval, uint32_t flags) {
    (void)sync_interval;
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k) return BS_FORGE_ERR_INVALID;
    bs_tex_id tex = { 0ull }; uint64_t seq = 0ull;
    int is_test = (flags & 1u) ? 1 : 0; /* DXGI_PRESENT_TEST */
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    tex = s->bufs[s->cur_idx];
    if (!is_test) {
        s->present_count++; s->last_qpc_ns = bs_forge_now_ns();
        s->cur_idx = (s->cur_idx + 1u) % s->buf_count;
        seq = ++k->frame_seq;
    }
    bs_lock_unlock(&k->lock);
    if (!is_test && (flags & P_DXGI_PRESENT_NO_SCANOUT) == 0u &&
        BS_TEX_ID_IS_VALID(tex) && k->deps.disp && k->deps.disp->vt && k->deps.disp->vt->present_copy) {
        k->deps.disp->vt->present_copy(k->deps.disp->display, NULL, tex, seq);
    }
    if (!is_test && k->deps.disp_svc && k->deps.disp_svc->on_present)
        k->deps.disp_svc->on_present(k->deps.disp_svc->ctx, BS_DISPLAY_SDL_REL_UNKNOWN);
    return BS_FORGE_OK;
}

int p_dxgi_sc_get_stats(void *ctx, uint32_t sc_id, p_dxgi_frame_stats_t *out) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    if (!k || !out) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    out->present_count = s->present_count; out->sync_refresh_count = s->present_count;
    out->qpc_time = s->last_qpc_ns; out->width = s->width; out->height = s->height;
    out->current_idx = s->cur_idx; out->color_space = s->color_space;
    bs_lock_unlock(&k->lock);
    return BS_FORGE_OK;
}

int p_dxgi_sc_check_cs(void *ctx, uint32_t sc_id, uint32_t cs, uint32_t *out_sup) {
    (void)ctx; (void)sc_id;
    if (!out_sup) return BS_FORGE_ERR_INVALID;
    *out_sup = (cs == 0u || cs == 10u || cs == 12u) ? 1u : 0u;
    return BS_FORGE_OK;
}

int p_dxgi_sc_set_cs(void *ctx, uint32_t sc_id, uint32_t cs) {
    p_dxgi_kit_t *k = (p_dxgi_kit_t *)ctx;
    uint32_t sup = 0u;
    (void)p_dxgi_sc_check_cs(ctx, sc_id, cs, &sup);
    if (!k || !sup) return BS_FORGE_ERR_INVALID;
    bs_lock_lock(&k->lock);
    p_dxgi_sc_slot_t *s = dxgi_slot_locked(k, sc_id);
    if (!s) { bs_lock_unlock(&k->lock); return BS_FORGE_ERR_NOENT; }
    s->color_space = cs;
    bs_lock_unlock(&k->lock);
    return BS_FORGE_OK;
}

void p_dxgi_sc_destroy_all(p_dxgi_kit_t *k) {
    if (!k) return;
    bs_lock_lock(&k->lock);
    for (uint32_t i = 0u; i < P_DXGI_MAX_SWAPCHAINS; i++) {
        if (k->scs[i].active) { dxgi_free_ring_locked(k, &k->scs[i]); k->scs[i].active = 0u; }
    }
    bs_lock_unlock(&k->lock);
}
