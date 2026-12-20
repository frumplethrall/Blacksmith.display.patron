/* display.patron/tests/test_p_display_dxgi_gpu.c — GPU & Guest RPC verification for display.patron. */
#include "bs_abi_guest_rpc.h"
#include "bs_abi_patron_services.h"
#include "bs_abi_selftest.h"
#include "bs_bellows_mem_ops.h"
#include "bs_shopkeep_host.h"
#include <stdio.h>
#include <string.h>

#define CHK(cond, msg) do { if (!(cond)) { fprintf(stderr, "[FAIL] %s\n", msg); fails++; } } while (0)

int main(void) {
    int fails = 0;
    bs_host_create_info_t hi; (void)bs_mem_zero(NULL, &hi, sizeof(hi));
    hi.size = (uint32_t)sizeof(hi); hi.abi_version = BS_HOST_ABI_VERSION;
    hi.width = 256u; hi.height = 256u; hi.window_mode = BS_HOST_WINDOW_HEADLESS;
    bs_host_t *host = bs_host_create(&hi);
    if (!host) { fprintf(stderr, "[FAIL] bs_host_create\n"); return 2; }
    CHK(bs_host_load_plugin(host, "build/display.patron", NULL) == 0, "load build/display.patron");

    bs_cap_info_v1_t ci_d, ci_r, ci_s;
    (void)bs_mem_zero(NULL, &ci_d, sizeof(ci_d)); (void)bs_mem_zero(NULL, &ci_r, sizeof(ci_r)); (void)bs_mem_zero(NULL, &ci_s, sizeof(ci_s));
    int ok_d = bs_host_resolve_capability(host, BS_CAP_DOMAIN_DRIVER, "driver.dxgi", &ci_d);
    int ok_r = bs_host_resolve_capability(host, BS_CAP_DOMAIN_DRIVER, "guest.rpc.dxgi", &ci_r);
    int ok_s = bs_host_resolve_capability(host, BS_CAP_DOMAIN_FEATURE, "selftest.gfx.display", &ci_s);
    const p_dxgi_service_v1_t *dxgi = (ok_d == 0) ? (const p_dxgi_service_v1_t *)ci_d.service_ptr : NULL;
    const bs_guest_rpc_service_v1_t *rpc = (ok_r == 0) ? (const bs_guest_rpc_service_v1_t *)ci_r.service_ptr : NULL;
    const bs_selftest_gfx_service_v1_t *st = (ok_s == 0) ? (const bs_selftest_gfx_service_v1_t *)ci_s.service_ptr : NULL;
    CHK(dxgi && dxgi->size >= sizeof(*dxgi) && rpc && st, "T1 resolve driver.dxgi + guest.rpc.dxgi + selftest.gfx.display");

    if (dxgi) {
        const bs_temper_profile_t *tp = bs_host_get_temper_profile(host);
        p_dxgi_adapter_desc_t ad; p_dxgi_vmem_info_t vi; p_dxgi_output_desc_t od;
        p_dxgi_mode_desc_t modes[P_DXGI_MAX_MODES]; uint32_t mcnt = 0u;
        CHK(dxgi->get_adapter_desc(dxgi->ctx, 0u, &ad) == 0 && tp &&
            strcmp(ad.description, tp->win_gpu.gpu_name) == 0 &&
            ad.vendor_id == tp->win_gpu.vendor_id && ad.device_id == tp->win_gpu.device_id &&
            ad.dedicated_vram == tp->win_gpu.effective_vram_bytes, "T2a Temper RTX identity match");
        CHK(dxgi->get_adapter_desc(dxgi->ctx, 1u, &ad) != 0, "T2b adapter 1 returns NOENT");
        CHK(dxgi->query_video_memory(dxgi->ctx, 0u, &vi) == 0 && vi.budget > 0ull, "T2c live VRAM budget");
        CHK(dxgi->get_output_desc(dxgi->ctx, 0u, 0u, &od) == 0 && od.right > 0 && od.bottom > 0, "T2d output desc");
        CHK(dxgi->enum_modes(dxgi->ctx, 0u, 0u, 87u, modes, P_DXGI_MAX_MODES, &mcnt) == 0 && mcnt > 0u, "T2e enum modes");
        printf("[PASS] T2_DXGI_ADAPTER_OUTPUT: gpu='%s' vram=%lluMiB modes=%u\n",
               ad.description, (unsigned long long)(ad.dedicated_vram >> 20), mcnt);

        p_dxgi_swapchain_desc_t sd = { 256u, 256u, 3u, 87u, 3u, 0u, 1u, 0x100u };
        uint32_t sc = 0u, idx = 99u, sup = 0u; p_dxgi_backbuffer_t bb; p_dxgi_frame_stats_t fs;
        CHK(dxgi->swapchain_create(dxgi->ctx, &sd, &sc) == 0 && sc != 0u, "T3a swapchain create");
        CHK(dxgi->swapchain_get_buffer(dxgi->ctx, sc, 0u, &bb) == 0 && BS_TEX_ID_IS_VALID(bb.tex_id), "T3b get buffer 0");
        CHK(dxgi->swapchain_present(dxgi->ctx, sc, 0u, 0u) == 0 &&
            dxgi->swapchain_get_current_index(dxgi->ctx, sc, &idx) == 0 && idx == 1u, "T3c present -> idx 1");
        CHK(dxgi->swapchain_present(dxgi->ctx, sc, 0u, 0u) == 0 &&
            dxgi->swapchain_present(dxgi->ctx, sc, 0u, 0u) == 0 &&
            dxgi->swapchain_get_current_index(dxgi->ctx, sc, &idx) == 0 && idx == 0u, "T3d 3-buf ring wrap");
        CHK(dxgi->swapchain_get_stats(dxgi->ctx, sc, &fs) == 0 && fs.present_count == 3ull, "T3e present stats");
        CHK(dxgi->swapchain_resize(dxgi->ctx, sc, 512u, 512u, 2u, 28u) == 0 &&
            dxgi->swapchain_get_buffer(dxgi->ctx, sc, 1u, &bb) == 0 && bb.width == 512u && bb.core_pixel_format == 70u, "T3f resize");
        CHK(dxgi->swapchain_check_color_space(dxgi->ctx, sc, 12u, &sup) == 0 && sup == 1u &&
            dxgi->swapchain_set_color_space(dxgi->ctx, sc, 12u) == 0, "T3g HDR10 PQ color space");
        CHK(dxgi->swapchain_destroy(dxgi->ctx, sc) == 0, "T3h swapchain destroy");
        printf("[PASS] T3_DXGI_SWAPCHAIN_GPU: 3-buf ring, present wrap, resize 512x512, HDR10 PQ OK\n");
    }

    if (rpc) {
        p_dxgi_adapter_desc_t rad; (void)bs_mem_zero(NULL, &rad, sizeof(rad));
        struct { uint64_t ptr; uint32_t idx, cap; } in_p = { (uint64_t)(uintptr_t)&rad, 0u, (uint32_t)sizeof(rad) };
        int32_t ret = -1; uint32_t olen = 0u;
        CHK(rpc->call(rpc->ctx, 1u, &in_p, (uint32_t)sizeof(in_p), &ret, (uint32_t)sizeof(ret), &olen) == 0 &&
            ret == 0 && rad.vendor_id == 0x10DEu, "T4 guest.rpc.dxgi adapter round-trip");
        printf("[PASS] T4_DXGI_GUEST_RPC: adapter='%s' vendor=0x%04X\n", rad.description, rad.vendor_id);
    }

    bs_selftest_showcase_cfg_t scfg; (void)bs_mem_zero(NULL, &scfg, sizeof(scfg));
    scfg.size = (uint32_t)sizeof(scfg); scfg.width = 256u; scfg.height = 256u; scfg.frames_per_stage = 3u;
    bs_selftest_showcase_report_t rep;
    CHK(bs_host_run_gfx_showcase_on_host(host, &scfg, &rep) == 0 && rep.passed == 1u &&
        rep.stage_count == 1u && rep.stages[0].passed == 1u && rep.stages[0].non_black_texels > 1000u &&
        rep.stages[0].nan_texels == 0u && rep.stages[0].nibbler_faults == 0u, "T5 selftest.gfx.display showcase");
    printf("[PASS] T5_DXGI_SELFTEST_SHOWCASE: passed=%u px=%u/%u detail='%s'\n",
           rep.passed, rep.stages[0].non_black_texels, rep.stages[0].sampled_texels, rep.stages[0].detail);

    bs_host_fence_callbacks(host, 2000u); bs_host_destroy(host);
    printf("P_DISPLAY_DXGI_GPU_SUMMARY: fails=%d\n", fails);
    return (fails == 0) ? 0 : 1;
}
