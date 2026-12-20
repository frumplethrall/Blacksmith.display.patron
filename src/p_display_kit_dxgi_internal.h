/*
 * display.patron/src/p_display_kit_dxgi_internal.h
 * Private state shared strictly among p_display_kit_dxgi*.c TUs.
 * Pure C23 — ZERO static inline, ZERO Metal/ObjC/OS headers.
 */
#ifndef P_DISPLAY_KIT_DXGI_INTERNAL_H
#define P_DISPLAY_KIT_DXGI_INTERNAL_H

#include "p_display_internal.h"
#include "bs_bellows_lock.h"
#include "dxgi_wine_host.h"

typedef struct p_dxgi_sc_slot {
    uint32_t  active;
    uint32_t  width, height, buf_count, cur_idx;
    uint32_t  dxgi_fmt, core_fmt, swap_effect, flags, color_space, hwnd;
    uint64_t  present_count, last_qpc_ns;
    bs_tex_id bufs[P_DXGI_MAX_BUFFERS];
} p_dxgi_sc_slot_t;

struct p_dxgi_kit {
    p_dxgi_kit_deps_t  deps;
    bs_lock_t          lock;
    p_dxgi_service_v1_t svc;
    p_dxgi_wine_rpc_t  rpc;
    uint64_t           frame_seq;
    p_dxgi_sc_slot_t   scs[P_DXGI_MAX_SWAPCHAINS];
};

int  p_dxgi_sc_create(void *ctx, const p_dxgi_swapchain_desc_t *desc, uint32_t *out_sc_id);
int  p_dxgi_sc_destroy(void *ctx, uint32_t sc_id);
int  p_dxgi_sc_resize(void *ctx, uint32_t sc_id, uint32_t w, uint32_t h, uint32_t cnt, uint32_t fmt);
int  p_dxgi_sc_get_buffer(void *ctx, uint32_t sc_id, uint32_t idx, p_dxgi_backbuffer_t *out_bb);
int  p_dxgi_sc_get_index(void *ctx, uint32_t sc_id, uint32_t *out_idx);
int  p_dxgi_sc_present(void *ctx, uint32_t sc_id, uint32_t sync_interval, uint32_t flags);
int  p_dxgi_sc_get_stats(void *ctx, uint32_t sc_id, p_dxgi_frame_stats_t *out_stats);
int  p_dxgi_sc_set_cs(void *ctx, uint32_t sc_id, uint32_t dxgi_cs);
int  p_dxgi_sc_check_cs(void *ctx, uint32_t sc_id, uint32_t dxgi_cs, uint32_t *out_support);
void p_dxgi_sc_destroy_all(p_dxgi_kit_t *k);
void p_dxgi_rpc_bind(p_dxgi_kit_t *k);

#endif /* P_DISPLAY_KIT_DXGI_INTERNAL_H */
