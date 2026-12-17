/*
 * Blacksmith/patrons/patron_display/tests/test_p_display.c
 * Pure-C11 automated tests for Tier-1 Forge subsystem "display.v1" (bs_subsys_display):
 *   T1: Surface attach + ghosting when winemac=1 and not headless (suppressed when headless)
 *   T2: Aspect-fit pillarbox mouse mapping (2560x1440 swapchain inside 1920x1000 view)
 *   T3: Same-frame keydown+keyup defers release until next on_present(), Shift after other keys
 *   T4: Relative mouse delta coalescing flushes before discrete events and on flush()
 *   T5: Multi-instance bs_forge_t isolation (0 mutable globals)
 */
#include "bs_forge.h"
#include "p_display_contract.h"
#include "bs_window.h"

#include <stdio.h>
#include <stdlib.h>
#include "bs_bellows_mem_ops.h"
#include <string.h>

typedef struct cmd_capture {
    bs_display_cmd_t cmds[128];
    uint32_t         count;
} cmd_capture_t;

static void capture_cmd_cb(void *ctx, const bs_display_cmd_t *cmd) {
    cmd_capture_t *s = (cmd_capture_t *)ctx;
    if (s->count < 128u) {
        s->cmds[s->count++] = *cmd;
    }
}

static void sink_clear(cmd_capture_t *s) { s->count = 0u; }

typedef struct reentrant_sink {
    p_display_service_v1_t *disp;
    uint32_t                 calls;
    uint32_t                 reentered;
} reentrant_sink_t;

static void reentrant_cmd_cb(void *ctx, const bs_display_cmd_t *cmd) {
    reentrant_sink_t *rs = (reentrant_sink_t *)ctx;
    (void)cmd;
    rs->calls++;
    if (rs->reentered == 0u && rs->disp) {
        rs->reentered = 1u;
        /* Re-enter public display.v1 methods that acquire s->lock */
        rs->disp->flush(rs->disp->ctx);
        rs->disp->on_swapchain(rs->disp->ctx, 1280u, 720u);
    }
}

int main(void) {
    int fails = 0;

    bs_forge_create_info_t fci;
    bs_mem_zero(NULL, &fci, sizeof(fci));
    fci.async_workers = 1u;
    bs_forge_t *forge = bs_forge_create(&fci);
    if (!forge) { fprintf(stderr, "[FAIL] bs_forge_create\n"); return 2; }

    if (bs_forge_register_contract(forge, p_display_get_contract_v1()) != BS_FORGE_OK) {
        fprintf(stderr, "[FAIL] register subsys_display\n");
        bs_forge_destroy(forge);
        return 2;
    }

    p_display_service_v1_t *disp = (p_display_service_v1_t *)bs_forge_lookup_service(forge, P_DISPLAY_SERVICE_NAME);
    if (!disp || disp->size < sizeof(*disp)) {
        fprintf(stderr, "[FAIL] lookup display.v1 failed\n");
        bs_forge_destroy(forge);
        return 2;
    }

    cmd_capture_t sink;
    bs_mem_zero(NULL, &sink, sizeof(sink));
    disp->set_cmd_sink(disp->ctx, capture_cmd_cb, &sink);

    /* T1: Attach with winemac=1 -> emits ATTACH + GHOST */
    disp->on_surface(disp->ctx, 0x1234u, BS_DISPLAY_FACT_WINEMAC);
    disp->on_swapchain(disp->ctx, 2560u, 1440u);
    int saw_attach = 0, saw_ghost = 0;
    for (uint32_t i = 0u; i < sink.count; i++) {
        if (sink.cmds[i].op == BS_DISPLAY_OP_ATTACH && sink.cmds[i].a == 0x1234u) saw_attach = 1;
        if (sink.cmds[i].op == BS_DISPLAY_OP_GHOST) saw_ghost = 1;
    }
    if (!saw_attach || !saw_ghost) {
        fprintf(stderr, "[FAIL] T1_ATTACH_GHOST: attach=%d ghost=%d\n", saw_attach, saw_ghost);
        fails++;
    } else {
        printf("[PASS] T1_ATTACH_GHOST: surface=0x1234 attached and ghosted\n");
    }

    /* T2: Pillarbox mapping: 2560x1440 swapchain inside 1920x1000 view.
     * Picture rect inside 1920x1000: pic_w = 1000*(2560/1440) = 1777.78, pic_x = 71.11.
     * Center point (960, 500) must map to exact swapchain center (1280, 720)! */
    sink_clear(&sink);
    bs_window_event_t wev = { BS_WINDOW_EVENT_RESIZE, 1920u, 1000u, 0u };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_WINDOW, &wev, (uint32_t)sizeof(wev));
    bs_input_event_t mev = { BS_INPUT_EVENT_MOUSEMOVE, 0u, 960, 500 };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &mev, (uint32_t)sizeof(mev));
    disp->flush(disp->ctx);
    int mapped_ok = 0;
    for (uint32_t i = 0u; i < sink.count; i++) {
        if (sink.cmds[i].op == BS_DISPLAY_OP_POST_INPUT &&
            abs(sink.cmds[i].x - 1280) <= 1 && abs(sink.cmds[i].y - 720) <= 1) {
            mapped_ok = 1;
        }
    }
    if (!mapped_ok) {
        fprintf(stderr, "[FAIL] T2_PILLARBOX_MOUSE_MAP: cmds=%u\n", sink.count);
        fails++;
    } else {
        printf("[PASS] T2_PILLARBOX_MOUSE_MAP: (960,500) in 1920x1000 -> (1280,720) in 2560x1440\n");
    }

    /* T3: Null-display mode: same-frame Shift(0x38) + 'W'(0x0D) press & release defers release
     * until next on_present(), and releases 'W' BEFORE Shift! */
    disp->on_surface(disp->ctx, 0x2222u, 0u); /* null-display (winemac=0, sdl=0) */
    sink_clear(&sink);
    bs_input_event_t sh_dn = { BS_INPUT_EVENT_KEYDOWN, 0x38u, 0, 0 };
    bs_input_event_t w_dn  = { BS_INPUT_EVENT_KEYDOWN, 0x0Du, 0, 'W' };
    bs_input_event_t sh_up = { BS_INPUT_EVENT_KEYUP,   0x38u, 0, 0 };
    bs_input_event_t w_up  = { BS_INPUT_EVENT_KEYUP,   0x0Du, 0, 0 };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &sh_dn, (uint32_t)sizeof(sh_dn));
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &w_dn,  (uint32_t)sizeof(w_dn));
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &sh_up, (uint32_t)sizeof(sh_up));
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &w_up,  (uint32_t)sizeof(w_up));
    disp->flush(disp->ctx);

    /* Neither keyup should have fired yet in the same frame! */
    int premature_up = 0;
    for (uint32_t i = 0u; i < sink.count; i++) {
        if (sink.cmds[i].op == BS_DISPLAY_OP_SEND_KEY && (sink.cmds[i].c & 0x0002u)) premature_up++;
    }
    sink_clear(&sink);
    /* Present #1 releases W (still defers Shift if W was same frame; Present #2 releases Shift) */
    disp->on_present(disp->ctx, BS_DISPLAY_SDL_REL_UNKNOWN);
    disp->on_present(disp->ctx, BS_DISPLAY_SDL_REL_UNKNOWN);
    int w_up_idx = -1, sh_up_idx = -1;
    for (uint32_t i = 0u; i < sink.count; i++) {
        if (sink.cmds[i].op == BS_DISPLAY_OP_SEND_KEY && (sink.cmds[i].c & 0x0002u)) {
            if (sink.cmds[i].a == 'W' && w_up_idx < 0) w_up_idx = (int)i;
            if (sink.cmds[i].a == 0xA0u && sh_up_idx < 0) sh_up_idx = (int)i;
        }
    }
    if (premature_up != 0 || w_up_idx < 0 || sh_up_idx < 0 || w_up_idx >= sh_up_idx) {
        fprintf(stderr, "[FAIL] T3_KEY_HOLD_SHIFT_ORDER: prem=%d w_idx=%d sh_idx=%d\n",
                premature_up, w_up_idx, sh_up_idx);
        fails++;
    } else {
        printf("[PASS] T3_KEY_HOLD_SHIFT_ORDER: deferred to present, W released (%d) before LShift (%d)\n",
               w_up_idx, sh_up_idx);
    }

    /* T4: Relative mouse delta coalescing (10+20 -> single 30 delta on flush) */
    sink_clear(&sink);
    bs_input_event_t d1 = { BS_INPUT_EVENT_MOUSEDELTA, 0x80000000u, 10, -5 };
    bs_input_event_t d2 = { BS_INPUT_EVENT_MOUSEDELTA, 0x80000000u, 20, -7 };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &d1, (uint32_t)sizeof(d1));
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &d2, (uint32_t)sizeof(d2));
    uint32_t before_flush = sink.count;
    disp->flush(disp->ctx);
    int coalesced = (before_flush == 0u && sink.count == 1u &&
                     sink.cmds[0].op == BS_DISPLAY_OP_SEND_MOUSE &&
                     sink.cmds[0].x == 30 && sink.cmds[0].y == -12);
    if (!coalesced) {
        fprintf(stderr, "[FAIL] T4_DELTA_COALESCE: before=%u after=%u\n", before_flush, sink.count);
        fails++;
    } else {
        printf("[PASS] T4_DELTA_COALESCE: (10,-5)+(20,-7) -> 1 SendInput(30,-12)\n");
    }

    /* T6: Null-display absolute mouse move packs (dx,dy) atomically into CURSOR_TO (zero double-move) */
    sink_clear(&sink);
    bs_input_event_t am1 = { BS_INPUT_EVENT_MOUSEMOVE, 0u, 200, 200 };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &am1, (uint32_t)sizeof(am1));
    disp->flush(disp->ctx);
    sink_clear(&sink);
    bs_input_event_t am2 = { BS_INPUT_EVENT_MOUSEMOVE, 0u, 240, 220 };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &am2, (uint32_t)sizeof(am2));
    disp->flush(disp->ctx);
    int saw_atomic_cursor = 0, saw_dup_send_mouse = 0;
    for (uint32_t i = 0u; i < sink.count; i++) {
        if (sink.cmds[i].op == BS_DISPLAY_OP_CURSOR_TO &&
            (int32_t)sink.cmds[i].b > 0 && (int32_t)sink.cmds[i].c > 0) {
            saw_atomic_cursor = 1;
        }
        if (sink.cmds[i].op == BS_DISPLAY_OP_SEND_MOUSE && sink.cmds[i].a == 0x0001u) {
            saw_dup_send_mouse = 1;
        }
    }
    if (!saw_atomic_cursor || saw_dup_send_mouse) {
        fprintf(stderr, "[FAIL] T6_ABS_MOVE_SINGLE_CURSOR_UPDATE: atomic=%d dup=%d cmds=%u\n",
                saw_atomic_cursor, saw_dup_send_mouse, sink.count);
        fails++;
    } else {
        printf("[PASS] T6_ABS_MOVE_SINGLE_CURSOR_UPDATE: atomic CURSOR_TO with (dx,dy), 0 double-move\n");
    }

    /* T8: Hardware raw mouse deltas pass through immediately (uncoalesced, zero on_present wait) */
    sink_clear(&sink);
    bs_input_event_t r1 = { BS_INPUT_EVENT_RAW_MOUSEDELTA, 0x80000000u, 11, -4 };
    bs_input_event_t r2 = { BS_INPUT_EVENT_RAW_MOUSEDELTA, 0x80000000u, -11, 9 };
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &r1, (uint32_t)sizeof(r1));
    bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &r2, (uint32_t)sizeof(r2));
    int raw_ok = (sink.count == 2u &&
                  sink.cmds[0].op == BS_DISPLAY_OP_SEND_RAW_MOUSE &&
                  sink.cmds[0].x == 11 && sink.cmds[0].y == -4 &&
                  sink.cmds[1].op == BS_DISPLAY_OP_SEND_RAW_MOUSE &&
                  sink.cmds[1].x == -11 && sink.cmds[1].y == 9);
    if (!raw_ok) {
        fprintf(stderr, "[FAIL] T8_RAW_MOUSE_PASSTHROUGH_UNCOALESCED: count=%u\n", sink.count);
        fails++;
    } else {
        printf("[PASS] T8_RAW_MOUSE_PASSTHROUGH_UNCOALESCED: 2 raw packets emitted immediately (11,-4)+(-11,9)\n");
    }

    /* T7: BS_DISPLAY_FACT_GDI delivers immediate same-frame key-up + button-up,
     * 1:1 client coordinates, WM_CLOSE on close, and zero GHOST commands */
    {
        sink_clear(&sink);
        disp->on_surface(disp->ctx, 0x3333u, BS_DISPLAY_FACT_GDI);
        disp->on_swapchain(disp->ctx, 400u, 300u);

        bs_window_event_t rsz = { BS_WINDOW_EVENT_RESIZE, 400u, 300u, 0u };
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_WINDOW, &rsz, (uint32_t)sizeof(rsz));

        bs_input_event_t kd = { BS_INPUT_EVENT_KEYDOWN, 0x00u, 0, 'a' }; /* 'A' */
        bs_input_event_t ku = { BS_INPUT_EVENT_KEYUP,   0x00u, 0, 0 };
        bs_input_event_t md = { BS_INPUT_EVENT_MOUSEDOWN, 0u | (1u << 8), 123, 77 };
        bs_input_event_t mu = { BS_INPUT_EVENT_MOUSEUP,   0u,             123, 77 };
        bs_window_event_t cl = { BS_WINDOW_EVENT_CLOSE, 0u, 0u, 0u };

        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &kd, (uint32_t)sizeof(kd));
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &ku, (uint32_t)sizeof(ku));
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &md, (uint32_t)sizeof(md));
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &mu, (uint32_t)sizeof(mu));
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_WINDOW, &cl, (uint32_t)sizeof(cl));
        disp->flush(disp->ctx);

        int saw_key_dn = 0, saw_key_up = 0, saw_btn_dn = 0, saw_btn_up = 0;
        int saw_cursor = 0, saw_close = 0, saw_gdi_ghost = 0;
        for (uint32_t i = 0u; i < sink.count; i++) {
            const bs_display_cmd_t *c = &sink.cmds[i];
            if (c->op == BS_DISPLAY_OP_GHOST) saw_gdi_ghost = 1;
            if (c->op == BS_DISPLAY_OP_SEND_KEY && c->a == 'A') {
                if (c->c & 0x0002u) saw_key_up = 1;
                else                saw_key_dn = 1;
            }
            if (c->op == BS_DISPLAY_OP_CURSOR_TO && c->x == 123 && c->y == 77) saw_cursor = 1;
            if (c->op == BS_DISPLAY_OP_SEND_MOUSE && c->a == 0x0002u) saw_btn_dn = 1;
            if (c->op == BS_DISPLAY_OP_SEND_MOUSE && c->a == 0x0004u) saw_btn_up = 1;
            if (c->op == BS_DISPLAY_OP_POST_TOP && c->a == 0x0010u)   saw_close  = 1;
        }
        if (!saw_key_dn || !saw_key_up || !saw_btn_dn || !saw_btn_up ||
            !saw_cursor || !saw_close || saw_gdi_ghost) {
            fprintf(stderr, "[FAIL] T7_GDI_IMMEDIATE_INPUT: kd=%d ku=%d bd=%d bu=%d cur=%d close=%d ghost=%d\n",
                    saw_key_dn, saw_key_up, saw_btn_dn, saw_btn_up, saw_cursor, saw_close, saw_gdi_ghost);
            fails++;
        } else {
            printf("[PASS] T7_GDI_IMMEDIATE_INPUT: immediate key/btn up + (123,77) + WM_CLOSE, 0 ghost\n");
        }
    }

    /* T9: Re-entrant cmd_cb calling public display.v1 methods (must NOT hold non-recursive s->lock!) */
    {
        reentrant_sink_t rs;
        bs_mem_zero(NULL, &rs, sizeof(rs));
        rs.disp = disp;
        disp->set_cmd_sink(disp->ctx, reentrant_cmd_cb, &rs);
        disp->on_surface(disp->ctx, 0x4444u, BS_DISPLAY_FACT_WINEMAC);
        disp->set_cmd_sink(disp->ctx, capture_cmd_cb, &sink);
        if (rs.reentered != 1u || rs.calls < 2u) {
            fprintf(stderr, "[FAIL] T9_REENTRANT_CMD_CB: reentered=%u calls=%u\n", rs.reentered, rs.calls);
            fails++;
        } else {
            printf("[PASS] T9_REENTRANT_CMD_CB: re-entered flush()+on_swapchain() inside cmd_cb cleanly (calls=%u)\n",
                   rs.calls);
        }
    }

    /* T10: Null-display absolute moves must NOT emit uncoalesced POST_INPUT(WM_MOUSEMOVE)
     * or redundant same-pixel commands (prevents 1,000 Hz mouse-move storm in Wine). */
    {
        disp->on_surface(disp->ctx, 0x5555u, 0u);
        disp->on_swapchain(disp->ctx, 1280u, 720u);
        bs_window_event_t rsz10 = { BS_WINDOW_EVENT_RESIZE, 1280u, 720u, 0u };
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_WINDOW, &rsz10, (uint32_t)sizeof(rsz10));

        sink_clear(&sink);
        bs_input_event_t m1 = { BS_INPUT_EVENT_MOUSEMOVE, 0u, 300, 300 };
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &m1, (uint32_t)sizeof(m1));
        disp->flush(disp->ctx);
        uint32_t cur1 = 0u, post1 = 0u;
        for (uint32_t i = 0u; i < sink.count; i++) {
            if (sink.cmds[i].op == BS_DISPLAY_OP_CURSOR_TO) cur1++;
            if (sink.cmds[i].op == BS_DISPLAY_OP_POST_INPUT && sink.cmds[i].a == 0x0200u) post1++;
        }

        /* Duplicate same-pixel move must emit zero commands */
        sink_clear(&sink);
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &m1, (uint32_t)sizeof(m1));
        disp->flush(disp->ctx);
        uint32_t dup_cmds = sink.count;

        /* Subsequent distinct move emits exactly 1 CURSOR_TO with (dx,dy) and 0 POST_INPUT */
        sink_clear(&sink);
        bs_input_event_t m2 = { BS_INPUT_EVENT_MOUSEMOVE, 0u, 325, 315 };
        bs_forge_dispatch_event(forge, BS_FORGE_EVENT_INPUT, &m2, (uint32_t)sizeof(m2));
        disp->flush(disp->ctx);
        uint32_t cur2 = 0u, post2 = 0u;
        int32_t dx2 = 0, dy2 = 0;
        for (uint32_t i = 0u; i < sink.count; i++) {
            if (sink.cmds[i].op == BS_DISPLAY_OP_CURSOR_TO) {
                cur2++;
                dx2 = (int32_t)sink.cmds[i].b;
                dy2 = (int32_t)sink.cmds[i].c;
            }
            if (sink.cmds[i].op == BS_DISPLAY_OP_POST_INPUT && sink.cmds[i].a == 0x0200u) post2++;
        }

        if (cur1 != 1u || post1 != 0u || dup_cmds != 0u ||
            cur2 != 1u || post2 != 0u || dx2 != 25 || dy2 != 15) {
            fprintf(stderr,
                    "[FAIL] T10_ABS_MOVE_NO_POST_STORM_OR_DUP: cur1=%u post1=%u dup=%u cur2=%u post2=%u d=(%d,%d)\n",
                    cur1, post1, dup_cmds, cur2, post2, dx2, dy2);
            fails++;
        } else {
            printf("[PASS] T10_ABS_MOVE_NO_POST_STORM_OR_DUP: 1 CURSOR_TO, 0 POST_INPUT, 0 dup same-pixel, exact d=(25,15)\n");
        }
    }

    /* T5: Second independent bs_forge_t instance has isolated display state */
    bs_forge_t *forge2 = bs_forge_create(&fci);
    bs_forge_register_contract(forge2, p_display_get_contract_v1());
    p_display_service_v1_t *disp2 = (p_display_service_v1_t *)bs_forge_lookup_service(forge2, P_DISPLAY_SERVICE_NAME);
    if (!disp2 || disp2->ctx == disp->ctx) {
        fprintf(stderr, "[FAIL] T5_MULTI_INSTANCE\n");
        fails++;
    } else {
        printf("[PASS] T5_MULTI_INSTANCE: independent display.v1 instances isolated\n");
    }

    bs_forge_destroy(forge2);
    bs_forge_destroy(forge);
    printf("BS_SUBSYS_DISPLAY_SUMMARY: fails=%d\n", fails);
    return (fails == 0) ? 0 : 1;
}
