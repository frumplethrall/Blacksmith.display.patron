/* display.patron/src/p_display_selftest.c — Live DXGI swapchain rotating-triangle self-test. */
#include "p_display_internal.h"
#include <math.h>
#include <stdio.h>
struct p_display_selftest {
    const p_dxgi_service_v1_t            *dxgi;
    const bs_forge_resource_service_v1_t *res;
    bs_mem_t                             *mem;
    bs_selftest_gfx_service_v1_t          svc;
    uint32_t                              sc_id, w, h;
    uint8_t                              *bgra;
};
static float dxgi_st_edge(float ax, float ay, float bx, float by, float px, float py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}
static void dxgi_st_draw_tri(uint8_t *bgra, uint32_t w, uint32_t h, float phase) {
    float cx = (float)w * 0.5f, cy = (float)h * 0.5f, r = ((w < h) ? (float)w : (float)h) * 0.36f;
    float vx[3], vy[3];
    for (int i = 0; i < 3; i++) {
        float a = phase + (float)i * 2.0943951f - 1.5707963f;
        vx[i] = cx + cosf(a) * r; vy[i] = cy + sinf(a) * r;
    }
    float area = dxgi_st_edge(vx[0], vy[0], vx[1], vy[1], vx[2], vy[2]);
    if (area == 0.0f) return;
    float inv = 1.0f / area;
    for (uint32_t y = 0u; y < h; y++) {
        uint8_t *row = bgra + (size_t)y * (size_t)w * 4u;
        float py = (float)y + 0.5f;
        for (uint32_t x = 0u; x < w; x++) {
            float px = (float)x + 0.5f;
            float w0 = dxgi_st_edge(vx[1], vy[1], vx[2], vy[2], px, py) * inv;
            float w1 = dxgi_st_edge(vx[2], vy[2], vx[0], vy[0], px, py) * inv;
            float w2 = dxgi_st_edge(vx[0], vy[0], vx[1], vy[1], px, py) * inv;
            uint8_t *p = row + (size_t)x * 4u;
            if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                p[0] = (uint8_t)(w2 * 255.0f); p[1] = (uint8_t)(w1 * 255.0f);
                p[2] = (uint8_t)(w0 * 255.0f); p[3] = 0xFFu;
            } else { p[0] = 34u; p[1] = 24u; p[2] = 18u; p[3] = 0xFFu; }
        }
    }
}

static void dxgi_st_cleanup(void *vctx) {
    p_display_selftest_t *st = (p_display_selftest_t *)vctx;
    if (!st) return;
    if (st->sc_id && st->dxgi && st->dxgi->swapchain_destroy) (void)st->dxgi->swapchain_destroy(st->dxgi->ctx, st->sc_id);
    bs_mem_host_free(st->mem, st->bgra);
    st->sc_id = 0u; st->bgra = NULL; st->w = 0u; st->h = 0u;
}

static int dxgi_st_render(void *vctx, const bs_selftest_gfx_frame_req_t *req, bs_tex_id *out_tex,
                          char *label, uint32_t lcap, char *detail, uint32_t dcap) {
    p_display_selftest_t *st = (p_display_selftest_t *)vctx;
    if (!st || !st->dxgi || !st->res || !req || !out_tex || !req->width || !req->height) return -1;
    if (label && lcap) (void)snprintf(label, lcap, "Display & DXGI Patron");
    p_dxgi_adapter_desc_t ad; p_dxgi_output_desc_t od;
    if (st->dxgi->get_adapter_desc(st->dxgi->ctx, 0u, &ad) != 0 ||
        st->dxgi->get_output_desc(st->dxgi->ctx, 0u, 0u, &od) != 0) return -2;
    if (!st->sc_id || st->w != req->width || st->h != req->height || !st->bgra) {
        dxgi_st_cleanup(st);
        p_dxgi_swapchain_desc_t sd = { req->width, req->height, 2u, 87u, 3u, P_DXGI_SC_FLAG_CPU_UPLOAD, 1u, 0u };
        if (st->dxgi->swapchain_create(st->dxgi->ctx, &sd, &st->sc_id) != 0) return -3;
        st->bgra = (uint8_t *)bs_mem_host_calloc(st->mem, (uint64_t)req->width * req->height, 4u);
        if (!st->bgra) { dxgi_st_cleanup(st); return -4; }
        st->w = req->width; st->h = req->height;
    }
    uint32_t idx = 0u; p_dxgi_backbuffer_t bb;
    if (st->dxgi->swapchain_get_current_index(st->dxgi->ctx, st->sc_id, &idx) != 0 ||
        st->dxgi->swapchain_get_buffer(st->dxgi->ctx, st->sc_id, idx, &bb) != 0 ||
        !BS_TEX_ID_IS_VALID(bb.tex_id)) return -5;
    dxgi_st_draw_tri(st->bgra, st->w, st->h, req->phase_rad);
    bs_core_upload_tex_desc_t ud = { 0u, 0u, st->w, st->h, st->w * 4u, 0u };
    if (st->res->vt->update_tex(st->res->res, bb.tex_id, &ud, st->bgra, st->w * st->h * 4u) != 0) return -6;
    if (st->dxgi->swapchain_present(st->dxgi->ctx, st->sc_id, 0u, P_DXGI_PRESENT_NO_SCANOUT) != 0) return -7;
    *out_tex = bb.tex_id;
    if (detail && dcap) (void)snprintf(detail, dcap, "DXGI swapchain RGB triangle OK (%s)", ad.description);
    return 0;
}
p_display_selftest_t *p_display_selftest_create(const p_dxgi_service_v1_t *dxgi,
                                                const bs_forge_resource_service_v1_t *res, bs_mem_t *mem) {
    if (!dxgi || !res) return NULL;
    p_display_selftest_t *st = (p_display_selftest_t *)bs_mem_host_calloc(mem, 1u, sizeof(*st));
    if (!st) return NULL;
    st->dxgi = dxgi; st->res = res; st->mem = mem;
    st->svc.size = (uint32_t)sizeof(st->svc); st->svc.abi_version = BS_SELFTEST_GFX_ABI_V1;
    st->svc.ctx = st; st->svc.render_frame = dxgi_st_render; st->svc.cleanup = dxgi_st_cleanup;
    return st;
}
void p_display_selftest_destroy(p_display_selftest_t *st) { if (st) { dxgi_st_cleanup(st); bs_mem_host_free(st->mem, st); } }
const bs_selftest_gfx_service_v1_t *p_display_selftest_get_service_v1(p_display_selftest_t *st) { return st ? &st->svc : NULL; }
