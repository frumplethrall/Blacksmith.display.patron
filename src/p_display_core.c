/*
 * Blacksmith/patrons/patron_display/src/p_display_core.c
 * Tier-1 Forge subsystem "display.v1": owns Mac window & input events and produces
 * finished Win32 commands delivered cleanly through the registered p_display_cmd_cb_t sink.
 *
 * Pure C11 — ZERO Metal, AppKit, Win32, Vulkan, or legacy ring headers. ZERO mutable globals.
 */
#include "p_display_contract.h"
#include "p_display_internal.h"
#include "bs_forge_runtime_contract.h"
#include "bs_abi_window_types.h"

#include "bs_bellows_lock.h"
#include <string.h>

/* ---- Win32 values the commands carry (winuser.h) ---- */
#define DW_WM_ACTIVATE    0x0006u
#define DW_WM_SETFOCUS    0x0007u
#define DW_WM_CLOSE       0x0010u
#define DW_WM_ACTIVATEAPP 0x001Cu
#define DW_WM_KEYDOWN     0x0100u
#define DW_WM_KEYUP       0x0101u
#define DW_WM_SYSCOMMAND  0x0112u
#define DW_WM_MOUSEMOVE   0x0200u
#define DW_SC_CLOSE       0xF060u
#define DW_WA_ACTIVE      1u
#define DW_MK_LBUTTON     0x0001u
#define DW_MK_RBUTTON     0x0002u
#define DW_MK_MBUTTON     0x0010u
#define DW_KEYEVENTF_EXTENDEDKEY 0x0001u
#define DW_KEYEVENTF_KEYUP       0x0002u
#define DW_MOUSEEVENTF_MOVE      0x0001u
#define DW_MOUSEEVENTF_WHEEL     0x0800u

#define DW_VK_BACK      0x08u
#define DW_VK_TAB       0x09u
#define DW_VK_RETURN    0x0Du
#define DW_VK_SHIFT     0x10u
#define DW_VK_CONTROL   0x11u
#define DW_VK_MENU      0x12u
#define DW_VK_CAPITAL   0x14u
#define DW_VK_ESCAPE    0x1Bu
#define DW_VK_SPACE     0x20u
#define DW_VK_PRIOR     0x21u
#define DW_VK_NEXT      0x22u
#define DW_VK_END       0x23u
#define DW_VK_HOME      0x24u
#define DW_VK_LEFT      0x25u
#define DW_VK_UP        0x26u
#define DW_VK_RIGHT     0x27u
#define DW_VK_DOWN      0x28u
#define DW_VK_DELETE    0x2Eu
#define DW_VK_F1        0x70u
#define DW_VK_LSHIFT    0xA0u
#define DW_VK_RSHIFT    0xA1u
#define DW_VK_LCONTROL  0xA2u
#define DW_VK_RCONTROL  0xA3u
#define DW_VK_LMENU     0xA4u
#define DW_VK_RMENU     0xA5u
#define DW_VK_OEM_1     0xBAu
#define DW_VK_OEM_PLUS  0xBBu
#define DW_VK_OEM_COMMA 0xBCu
#define DW_VK_OEM_MINUS 0xBDu
#define DW_VK_OEM_PERIOD 0xBEu
#define DW_VK_OEM_2     0xBFu
#define DW_VK_OEM_3     0xC0u
#define DW_VK_OEM_4     0xDBu
#define DW_VK_OEM_5     0xDCu
#define DW_VK_OEM_6     0xDDu
#define DW_VK_OEM_7     0xDEu

#define DW_CODE_CAPTURED 0x80000000u

typedef struct dw_key_map {
    uint8_t vk;
    uint8_t sc;
    uint8_t ext;
} dw_key_map_t;

typedef struct dw_ctx {
    bs_mem_t                             *mem;
    bs_nibbler_t                         *nibbler;
    const bs_forge_resource_service_v1_t *res_svc;
    const bs_forge_display_service_v1_t  *disp_svc;
    const bs_forge_sync_service_v1_t     *sync_svc;
    const bs_forge_temper_service_v1_t   *temper_svc;
    const bs_forge_window_service_v1_t   *win_svc;
    p_dxgi_kit_t                         *dxgi_kit;
    p_display_selftest_t                 *selftest;
    bs_forge_services_v1_t                forge_svc;
    p_display_service_v1_t                pub_svc;
    bs_lock_t                             lock;

    p_display_cmd_cb_t     cmd_cb;
    void                   *cmd_ctx;

    /* Facts */
    uint32_t surface;
    int      winemac;
    int      sdl;
    int      headless;
    int      gdi;
    uint32_t sdl_relative;
    int      use_warp_mm;
    int      no_ghost;
    uint32_t swap_w;
    uint32_t swap_h;
    uint32_t view_w;
    uint32_t view_h;
    uint64_t present_n;

    /* Delivery state */
    int      activated_once;
    int      has_mouse_pos;
    int32_t  mouse_x;
    int32_t  mouse_y;
    uint32_t btn_mask;
    uint32_t deferred_btn_up_mask;
    uint8_t  btn_down_captured[3];
    uint64_t btn_down_frame[3];
    uint64_t shift_down_frame;
    uint64_t last_key_down_frame;
    uint32_t deferred_shift_up_mask;
    uint64_t deferred_shift_up_frame;
    uint64_t deferred_key_up_lo;
    uint64_t deferred_key_up_hi;
    uint64_t key_down_frame[128];
    uint8_t  vk_down[256];
    int32_t  accum_dx;
    int32_t  accum_dy;
    uint32_t accum_mask;
    int      pending_abs_move;
    int32_t  pending_abs_x;
    int32_t  pending_abs_y;
} dw_ctx_t;

#define DW_CMD_BATCH_CAP 320u

typedef struct dw_cmd_batch {
    bs_display_cmd_t    cmds[DW_CMD_BATCH_CAP];
    uint32_t            count;
    p_display_cmd_cb_t cb;
    void               *cb_ctx;
    bs_nibbler_t       *nibbler;
} dw_cmd_batch_t;

static void dw_batch_init_locked(dw_cmd_batch_t *b, const dw_ctx_t *s) {
    b->count   = 0u;
    b->cb      = s->cmd_cb;
    b->cb_ctx  = s->cmd_ctx;
    b->nibbler = s->nibbler;
}

static void dw_batch_deliver(const dw_cmd_batch_t *b) {
    if (!b || !b->cb) return;
    for (uint32_t i = 0u; i < b->count; i++) {
        b->cb(b->cb_ctx, &b->cmds[i]);
    }
}

static void dw_cmd(dw_cmd_batch_t *b, uint32_t op, uint32_t a, uint32_t b_val, uint32_t c, int32_t x, int32_t y) {
    if (!b || !b->cb) return;
    if (b->count >= DW_CMD_BATCH_CAP) {
        bs_nibbler_fault(b->nibbler, "patron.display", BS_NIB_LEVEL_WARN, "display_batch_overflow",
                         __func__, op, b->count, BS_NIB_FMT_U32, "op_arg", a);
        return;
    }
    bs_display_cmd_t cmd = { op, a, b_val, c, x, y };
    b->cmds[b->count++] = cmd;
}

static dw_key_map_t dw_map_mac_keycode(uint32_t kc) {
    static constexpr dw_key_map_t tbl[128] = {
        [0x00] = { 'A', 0x1Eu, 0u }, [0x01] = { 'S', 0x1Fu, 0u }, [0x02] = { 'D', 0x20u, 0u },
        [0x03] = { 'F', 0x21u, 0u }, [0x04] = { 'H', 0x23u, 0u }, [0x05] = { 'G', 0x22u, 0u },
        [0x06] = { 'Z', 0x2Cu, 0u }, [0x07] = { 'X', 0x2Du, 0u }, [0x08] = { 'C', 0x2Eu, 0u },
        [0x09] = { 'V', 0x2Fu, 0u }, [0x0B] = { 'B', 0x30u, 0u }, [0x0C] = { 'Q', 0x10u, 0u },
        [0x0D] = { 'W', 0x11u, 0u }, [0x0E] = { 'E', 0x12u, 0u }, [0x0F] = { 'R', 0x13u, 0u },
        [0x10] = { 'Y', 0x15u, 0u }, [0x11] = { 'T', 0x14u, 0u },
        [0x12] = { '1', 0x02u, 0u }, [0x13] = { '2', 0x03u, 0u }, [0x14] = { '3', 0x04u, 0u },
        [0x15] = { '4', 0x05u, 0u }, [0x16] = { '6', 0x07u, 0u }, [0x17] = { '5', 0x06u, 0u },
        [0x18] = { DW_VK_OEM_PLUS, 0x0Du, 0u }, [0x19] = { '9', 0x0Au, 0u },
        [0x1A] = { '7', 0x08u, 0u }, [0x1B] = { DW_VK_OEM_MINUS, 0x0Cu, 0u },
        [0x1C] = { '8', 0x09u, 0u }, [0x1D] = { '0', 0x0Bu, 0u },
        [0x1E] = { DW_VK_OEM_6, 0x1Bu, 0u }, [0x1F] = { 'O', 0x18u, 0u },
        [0x20] = { 'U', 0x16u, 0u }, [0x21] = { DW_VK_OEM_4, 0x1Au, 0u },
        [0x22] = { 'I', 0x17u, 0u }, [0x23] = { 'P', 0x19u, 0u },
        [0x24] = { DW_VK_RETURN, 0x1Cu, 0u }, [0x25] = { 'L', 0x26u, 0u },
        [0x26] = { 'J', 0x24u, 0u }, [0x27] = { DW_VK_OEM_7, 0x28u, 0u },
        [0x28] = { 'K', 0x25u, 0u }, [0x29] = { DW_VK_OEM_1, 0x27u, 0u },
        [0x2A] = { DW_VK_OEM_5, 0x2Bu, 0u }, [0x2B] = { DW_VK_OEM_COMMA, 0x33u, 0u },
        [0x2C] = { DW_VK_OEM_2, 0x35u, 0u }, [0x2D] = { 'N', 0x31u, 0u },
        [0x2E] = { 'M', 0x32u, 0u }, [0x2F] = { DW_VK_OEM_PERIOD, 0x34u, 0u },
        [0x30] = { DW_VK_TAB, 0x0Fu, 0u }, [0x31] = { DW_VK_SPACE, 0x39u, 0u },
        [0x32] = { DW_VK_OEM_3, 0x29u, 0u }, [0x33] = { DW_VK_BACK, 0x0Eu, 0u },
        [0x35] = { DW_VK_ESCAPE, 0x01u, 0u },
        [0x38] = { DW_VK_LSHIFT, 0x2Au, 0u }, [0x39] = { DW_VK_CAPITAL, 0x3Au, 0u },
        [0x3A] = { DW_VK_LMENU, 0x38u, 0u }, [0x3B] = { DW_VK_LCONTROL, 0x1Du, 0u },
        [0x3C] = { DW_VK_RSHIFT, 0x36u, 0u }, [0x3D] = { DW_VK_RMENU, 0x38u, 1u },
        [0x3E] = { DW_VK_RCONTROL, 0x1Du, 1u },
        [0x4C] = { DW_VK_RETURN, 0x1Cu, 1u },
        [0x60] = { DW_VK_F1 + 4u, 0x3Fu, 0u }, [0x61] = { DW_VK_F1 + 5u, 0x40u, 0u },
        [0x62] = { DW_VK_F1 + 6u, 0x41u, 0u }, [0x63] = { DW_VK_F1 + 2u, 0x3Du, 0u },
        [0x64] = { DW_VK_F1 + 7u, 0x42u, 0u }, [0x65] = { DW_VK_F1 + 8u, 0x43u, 0u },
        [0x67] = { DW_VK_F1 + 10u, 0x57u, 0u }, [0x6D] = { DW_VK_F1 + 9u, 0x44u, 0u },
        [0x6F] = { DW_VK_F1 + 11u, 0x58u, 0u },
        [0x73] = { DW_VK_HOME, 0x47u, 1u }, [0x74] = { DW_VK_PRIOR, 0x49u, 1u },
        [0x75] = { DW_VK_DELETE, 0x53u, 1u }, [0x76] = { DW_VK_F1 + 3u, 0x3Eu, 0u },
        [0x77] = { DW_VK_END, 0x4Fu, 1u }, [0x78] = { DW_VK_F1 + 1u, 0x3Cu, 0u },
        [0x79] = { DW_VK_NEXT, 0x51u, 1u }, [0x7A] = { DW_VK_F1, 0x3Bu, 0u },
        [0x7B] = { DW_VK_LEFT, 0x4Bu, 1u }, [0x7C] = { DW_VK_RIGHT, 0x4Du, 1u },
        [0x7D] = { DW_VK_DOWN, 0x50u, 1u }, [0x7E] = { DW_VK_UP, 0x48u, 1u },
    };
    if (kc < 128u) return tbl[kc];
    dw_key_map_t none = { 0u, 0u, 0u };
    return none;
}

static uint32_t dw_btn_wparam(uint32_t mask) {
    uint32_t mk = 0u;
    if (mask & 1u) mk |= DW_MK_LBUTTON;
    if (mask & 2u) mk |= DW_MK_RBUTTON;
    if (mask & 4u) mk |= DW_MK_MBUTTON;
    return mk;
}

static uint32_t dw_point_lparam(int32_t x, int32_t y) {
    return ((uint32_t)(uint16_t)x) | ((uint32_t)(uint16_t)y << 16);
}

static uint8_t dw_generic_vk(uint8_t vk) {
    if (vk == DW_VK_LSHIFT || vk == DW_VK_RSHIFT) return DW_VK_SHIFT;
    if (vk == DW_VK_LCONTROL || vk == DW_VK_RCONTROL) return DW_VK_CONTROL;
    if (vk == DW_VK_LMENU || vk == DW_VK_RMENU) return DW_VK_MENU;
    return vk;
}

static uint8_t dw_other_side(uint8_t vk) {
    if (vk == DW_VK_LSHIFT) return DW_VK_RSHIFT;
    if (vk == DW_VK_RSHIFT) return DW_VK_LSHIFT;
    if (vk == DW_VK_LCONTROL) return DW_VK_RCONTROL;
    if (vk == DW_VK_RCONTROL) return DW_VK_LCONTROL;
    if (vk == DW_VK_LMENU) return DW_VK_RMENU;
    return DW_VK_LMENU;
}

static int dw_null_display(const dw_ctx_t *s) {
    return !s->winemac;
}

static void dw_target_dims(const dw_ctx_t *s, int32_t *out_w, int32_t *out_h) {
    *out_w = (int32_t)(s->swap_w ? s->swap_w : 1280u);
    *out_h = (int32_t)(s->swap_h ? s->swap_h : 720u);
}

/* WINDOWING.md P-03 / P-05: a view point through the aspect-fitted picture onto the surface's client area. */
static void dw_map_host_point(const dw_ctx_t *s, int32_t hx, int32_t hy, int32_t *out_x, int32_t *out_y) {
    int32_t tw = 0, th = 0;
    dw_target_dims(s, &tw, &th);
    int32_t vx = hx, vy = hy;
    if (s->view_w > 0u && s->view_h > 0u && tw > 0 && th > 0) {
        double ww = (double)s->view_w, wh = (double)s->view_h;
        double bw = (double)tw,        bh = (double)th;
        double pic_w = ww, pic_h = wh, pic_x = 0.0, pic_y = 0.0;
        if (ww * bh > wh * bw) {
            pic_w = wh * (bw / bh);
            pic_x = (ww - pic_w) * 0.5;
        } else if (wh * bw > ww * bh) {
            pic_h = ww * (bh / bw);
            pic_y = (wh - pic_h) * 0.5;
        }
        vx = (int32_t)(((double)hx - pic_x) * (double)tw / pic_w);
        vy = (int32_t)(((double)hy - pic_y) * (double)th / pic_h);
    }
    if (vx < 0) vx = 0;
    if (vy < 0) vy = 0;
    if (vx >= tw) vx = tw - 1;
    if (vy >= th) vy = th - 1;
    *out_x = vx;
    *out_y = vy;
}

static void dw_attach_locked(dw_ctx_t *s, dw_cmd_batch_t *b) {
    dw_cmd(b, BS_DISPLAY_OP_ATTACH, s->surface, 0u, 0u, 0, 0);
    if (!s->no_ghost && !s->headless && !s->gdi && !dw_null_display(s)) {
        dw_cmd(b, BS_DISPLAY_OP_GHOST, 0u, 0u, 0u, 0, 0);
    }
    if (dw_null_display(s)) {
        dw_cmd(b, BS_DISPLAY_OP_SET_FOREGROUND, 0u, 0u, 0u, 0, 0);
        dw_cmd(b, BS_DISPLAY_OP_SET_FOCUS, 0u, 0u, 0u, 0, 0);
    }
}

static void dw_focus_gained_locked(dw_ctx_t *s, dw_cmd_batch_t *b) {
    if (dw_null_display(s)) {
        dw_cmd(b, BS_DISPLAY_OP_SET_FOREGROUND, 0u, 0u, 0u, 0, 0);
        dw_cmd(b, BS_DISPLAY_OP_SET_FOCUS, 0u, 0u, 0u, 0, 0);
    } else {
        dw_cmd(b, BS_DISPLAY_OP_POST_TOP, DW_WM_ACTIVATEAPP, 1u, 0u, 0, 0);
        dw_cmd(b, BS_DISPLAY_OP_POST_TOP, DW_WM_ACTIVATE, DW_WA_ACTIVE, 0u, 0, 0);
        dw_cmd(b, BS_DISPLAY_OP_POST_INPUT_RAW, DW_WM_SETFOCUS, 0u, 0u, 0, 0);
    }
}

static void dw_move_cursor_locked(dw_ctx_t *s, dw_cmd_batch_t *b, int32_t cx, int32_t cy) {
    int32_t dx = s->has_mouse_pos ? (cx - s->mouse_x) : 0;
    int32_t dy = s->has_mouse_pos ? (cy - s->mouse_y) : 0;
    s->has_mouse_pos = 1;
    s->mouse_x = cx;
    s->mouse_y = cy;
    if (dw_null_display(s)) {
        /* Pack optional raw (dx, dy) into CURSOR_TO (b, c) so Wine moves the desktop cursor
         * ONCE to (cx, cy) and delivers mergeable hardware WM_MOUSEMOVE + WM_INPUT with zero
         * uncoalesced PostMessage(WM_MOUSEMOVE) storm. */
        dw_cmd(b, BS_DISPLAY_OP_CURSOR_TO, 0u, (uint32_t)dx, (uint32_t)dy, cx, cy);
        return;
    }
    dw_cmd(b, BS_DISPLAY_OP_POST_INPUT, DW_WM_MOUSEMOVE, dw_btn_wparam(s->btn_mask), 0u, cx, cy);
}

static int dw_sdl_relative(const dw_ctx_t *s, int unknown_as) {
    if (!s->sdl) return unknown_as;
    if (s->sdl_relative == BS_DISPLAY_SDL_REL_UNKNOWN) return unknown_as;
    return s->sdl_relative ? 1 : 0;
}

static void dw_send_button_locked(dw_ctx_t *s, dw_cmd_batch_t *b, uint32_t btn, int is_down, int captured) {
    static constexpr uint32_t down_flag[3] = { 0x0002u, 0x0008u, 0x0020u };
    static constexpr uint32_t up_flag[3]   = { 0x0004u, 0x0010u, 0x0040u };
    static constexpr uint32_t down_msg[3]  = { 0x0201u, 0x0204u, 0x0207u };
    static constexpr uint32_t up_msg[3]    = { 0x0202u, 0x0205u, 0x0208u };
    if (btn >= 3u) {
        bs_nibbler_fault(s->nibbler, "patron.display", BS_NIB_LEVEL_WARN, "display_dropped_btn",
                         __func__, btn, (uint32_t)is_down, BS_NIB_FMT_HEX, "raw_code", btn);
        return;
    }
    int rel_mode = s->sdl ? dw_sdl_relative(s, 0) : 0;
    if (dw_null_display(s) || captured || rel_mode) {
        dw_cmd(b, BS_DISPLAY_OP_SEND_MOUSE, is_down ? down_flag[btn] : up_flag[btn], 0u, 0u, 0, 0);
        return;
    }
    dw_cmd(b, BS_DISPLAY_OP_POST_INPUT, is_down ? down_msg[btn] : up_msg[btn], dw_btn_wparam(s->btn_mask), 0u,
           s->mouse_x, s->mouse_y);
}

static void dw_send_key_locked(dw_ctx_t *s, dw_cmd_batch_t *b, dw_key_map_t km, int is_down, int is_repeat) {
    uint32_t flags = (km.ext ? DW_KEYEVENTF_EXTENDEDKEY : 0u) | (is_down ? 0u : DW_KEYEVENTF_KEYUP);
    dw_cmd(b, BS_DISPLAY_OP_SEND_KEY, km.vk, km.sc, flags, 0, 0);
    uint8_t gvk = dw_generic_vk(km.vk);
    if (!dw_null_display(s)) {
        uint32_t lp = 1u | ((uint32_t)km.sc << 16) | (km.ext ? (1u << 24) : 0u);
        uint32_t state = BS_DISPLAY_KEYSTATE_DOWN;
        if (!is_down) {
            lp |= (1u << 30) | (1u << 31);
            state = BS_DISPLAY_KEYSTATE_UP;
            if (gvk != km.vk && !s->vk_down[dw_other_side(km.vk)]) state |= BS_DISPLAY_KEYSTATE_GENERIC_UP;
        } else if (is_repeat) {
            lp |= (1u << 30);
        }
        dw_cmd(b, BS_DISPLAY_OP_POST_KEY, is_down ? DW_WM_KEYDOWN : DW_WM_KEYUP, gvk, lp,
               (int32_t)km.vk, (int32_t)state);
    }
    s->vk_down[km.vk] = (uint8_t)(is_down ? 1u : 0u);
}

static void dw_flush_abs_mouse_locked(dw_ctx_t *s, dw_cmd_batch_t *b) {
    if (!s->pending_abs_move) return;
    s->pending_abs_move = 0;
    if (s->has_mouse_pos && s->pending_abs_x == s->mouse_x && s->pending_abs_y == s->mouse_y) {
        return;
    }
    dw_move_cursor_locked(s, b, s->pending_abs_x, s->pending_abs_y);
}

static void dw_flush_mouse_delta_locked(dw_ctx_t *s, dw_cmd_batch_t *b) {
    int32_t dx = s->accum_dx;
    int32_t dy = s->accum_dy;
    if (dx == 0 && dy == 0) return;
    s->accum_dx = 0;
    s->accum_dy = 0;
    int32_t tw = 0, th = 0;
    dw_target_dims(s, &tw, &th);
    if (!dw_sdl_relative(s, 1)) {
        int32_t nx = s->mouse_x + dx;
        int32_t ny = s->mouse_y + dy;
        if (nx < 0) nx = 0;
        if (ny < 0) ny = 0;
        if (nx >= tw) nx = tw - 1;
        if (ny >= th) ny = th - 1;
        dw_move_cursor_locked(s, b, nx, ny);
    } else if (s->use_warp_mm) {
        dw_cmd(b, BS_DISPLAY_OP_POST_INPUT_RAW, DW_WM_MOUSEMOVE, dw_btn_wparam(s->accum_mask),
               dw_point_lparam((tw / 2) + dx, (th / 2) + dy), 0, 0);
    } else {
        dw_cmd(b, BS_DISPLAY_OP_SEND_MOUSE, DW_MOUSEEVENTF_MOVE, 0u, 0u, dx, dy);
    }
}

static void dw_on_key_locked(dw_ctx_t *s, dw_cmd_batch_t *b, const bs_input_event_t *ev) {
    int      is_down = (ev->event_type == BS_INPUT_EVENT_KEYDOWN);
    int      is_rep  = (ev->x != 0);
    uint32_t kc      = ev->code;
    uint64_t pn      = s->present_n;
    dw_key_map_t km  = dw_map_mac_keycode(kc);
    if (km.vk == 0u) {
        bs_nibbler_fault(s->nibbler, "patron.display", BS_NIB_LEVEL_INFO, "display_unmapped_key",
                         __func__, kc, (uint32_t)is_down, BS_NIB_FMT_HEX, "mac_keycode", kc);
        return;
    }
    int allow_defer = !s->gdi && !(dw_null_display(s) && s->sdl);
    if (kc == 0x38u || kc == 0x3Cu) {
        uint32_t sbit = (kc == 0x3Cu) ? 2u : 1u;
        if (is_down) {
            s->deferred_shift_up_mask &= ~sbit;
            if (!is_rep) s->shift_down_frame = pn;
            dw_send_key_locked(s, b, km, 1, is_rep);
        } else if (allow_defer && (pn == s->shift_down_frame || pn == s->last_key_down_frame)) {
            s->deferred_shift_up_mask |= sbit;
            s->deferred_shift_up_frame = pn;
        } else {
            s->deferred_shift_up_mask &= ~sbit;
            dw_send_key_locked(s, b, km, 0, 0);
        }
        return;
    }
    if (kc >= 128u) {
        if (is_down && !is_rep) s->last_key_down_frame = pn;
        dw_send_key_locked(s, b, km, is_down, is_rep);
        return;
    }
    uint64_t *dmask = (kc < 64u) ? &s->deferred_key_up_lo : &s->deferred_key_up_hi;
    uint64_t  kbit  = 1ull << (kc & 63u);
    if (is_down) {
        if ((*dmask & kbit) != 0u) {
            *dmask &= ~kbit;
            dw_send_key_locked(s, b, km, 0, 0);
        }
        if (!is_rep) {
            s->last_key_down_frame = pn;
            s->key_down_frame[kc]  = pn;
        }
        dw_send_key_locked(s, b, km, 1, is_rep);
    } else if (allow_defer && pn == s->key_down_frame[kc]) {
        *dmask |= kbit;
    } else {
        *dmask &= ~kbit;
        dw_send_key_locked(s, b, km, 0, 0);
    }
}

static void dw_on_button_locked(dw_ctx_t *s, dw_cmd_batch_t *b, const bs_input_event_t *ev) {
    int      is_down  = (ev->event_type == BS_INPUT_EVENT_MOUSEDOWN);
    int      captured = (ev->code & DW_CODE_CAPTURED) != 0u;
    uint32_t btn      = ev->code & 0xFFu;
    uint64_t pn       = s->present_n;
    if (!captured) {
        s->pending_abs_move = 0;
        int32_t vx = 0, vy = 0;
        dw_map_host_point(s, ev->x, ev->y, &vx, &vy);
        if (!s->has_mouse_pos || vx != s->mouse_x || vy != s->mouse_y) {
            dw_move_cursor_locked(s, b, vx, vy);
        }
    } else {
        dw_flush_abs_mouse_locked(s, b);
    }
    if (btn >= 3u) {
        bs_nibbler_fault(s->nibbler, "patron.display", BS_NIB_LEVEL_WARN, "display_dropped_btn",
                         __func__, btn, (uint32_t)is_down, BS_NIB_FMT_HEX, "raw_code", ev->code);
        return;
    }
    uint32_t bit = 1u << btn;
    int allow_defer = !s->gdi && !(dw_null_display(s) && s->sdl);
    if (is_down) {
        s->deferred_btn_up_mask &= ~bit;
        s->btn_mask |= bit;
        s->btn_down_captured[btn] = (uint8_t)(captured ? 1u : 0u);
        s->btn_down_frame[btn] = pn;
        dw_send_button_locked(s, b, btn, 1, captured);
    } else if (allow_defer && pn == s->btn_down_frame[btn] && (s->btn_mask & bit)) {
        s->deferred_btn_up_mask |= bit;
    } else {
        s->deferred_btn_up_mask &= ~bit;
        s->btn_mask &= ~bit;
        dw_send_button_locked(s, b, btn, 0, captured || s->btn_down_captured[btn]);
    }
}

static void dw_on_input_locked(dw_ctx_t *s, dw_cmd_batch_t *b, const bs_input_event_t *ev) {
    if (!s->surface) return;
    if (!s->activated_once) {
        s->activated_once = 1;
        dw_focus_gained_locked(s, b);
    }
    if (ev->event_type == BS_INPUT_EVENT_RAW_MOUSEDELTA) {
        if ((ev->code & DW_CODE_CAPTURED) && (ev->x != 0 || ev->y != 0)) {
            s->pending_abs_move = 0;
            int32_t tw = 0, th = 0;
            dw_target_dims(s, &tw, &th);
            if (!dw_sdl_relative(s, 1)) {
                int32_t nx = s->mouse_x + ev->x;
                int32_t ny = s->mouse_y + ev->y;
                if (nx < 0) nx = 0;
                if (ny < 0) ny = 0;
                if (nx >= tw) nx = tw - 1;
                if (ny >= th) ny = th - 1;
                dw_move_cursor_locked(s, b, nx, ny);
            } else if (s->use_warp_mm) {
                dw_cmd(b, BS_DISPLAY_OP_POST_INPUT_RAW, DW_WM_MOUSEMOVE,
                       dw_btn_wparam((ev->code & 0xFFu) | s->btn_mask),
                       dw_point_lparam((tw / 2) + ev->x, (th / 2) + ev->y), 0, 0);
            } else {
                /* Emit hardware raw delta immediately (zero on_present coalescing!). */
                dw_cmd(b, BS_DISPLAY_OP_SEND_RAW_MOUSE, ev->code & 0xFFu, 0u, 0u, ev->x, ev->y);
            }
        }
        return;
    }
    if (ev->event_type == BS_INPUT_EVENT_MOUSEDELTA) {
        if (ev->code & DW_CODE_CAPTURED) {
            s->pending_abs_move = 0;
            s->accum_dx  += ev->x;
            s->accum_dy  += ev->y;
            s->accum_mask = (ev->code & 0xFFu) | s->btn_mask;
        }
        return;
    }
    if (ev->event_type == BS_INPUT_EVENT_MOUSEMOVE) {
        dw_flush_mouse_delta_locked(s, b);
        int32_t vx = 0, vy = 0;
        dw_map_host_point(s, ev->x, ev->y, &vx, &vy);
        s->btn_mask         = (ev->code & 0xFFu) | s->deferred_btn_up_mask;
        s->pending_abs_x    = vx;
        s->pending_abs_y    = vy;
        s->pending_abs_move = 1;
        return;
    }
    dw_flush_mouse_delta_locked(s, b);
    if (ev->event_type == BS_INPUT_EVENT_KEYDOWN || ev->event_type == BS_INPUT_EVENT_KEYUP) {
        dw_on_key_locked(s, b, ev);
    } else if (ev->event_type == BS_INPUT_EVENT_MOUSEDOWN || ev->event_type == BS_INPUT_EVENT_MOUSEUP) {
        dw_on_button_locked(s, b, ev);
    } else if (ev->event_type == BS_INPUT_EVENT_MOUSEWHEEL) {
        dw_flush_abs_mouse_locked(s, b);
        int16_t delta = (int16_t)ev->y;
        if (dw_null_display(s)) {
            dw_cmd(b, BS_DISPLAY_OP_SEND_MOUSE, DW_MOUSEEVENTF_WHEEL, (uint32_t)(int32_t)delta, 0u, 0, 0);
        } else {
            uint32_t wp = dw_btn_wparam(s->btn_mask) | ((uint32_t)(uint16_t)delta << 16);
            dw_cmd(b, BS_DISPLAY_OP_POST_WHEEL, 0u, wp, 0u, s->mouse_x, s->mouse_y);
        }
    }
}

static void dw_on_window_locked(dw_ctx_t *s, dw_cmd_batch_t *b, const bs_window_event_t *ev) {
    if (ev->w > 0u && ev->h > 0u &&
        (ev->event_type == BS_WINDOW_EVENT_RESIZE || ev->event_type == BS_WINDOW_EVENT_FOCUS)) {
        s->view_w = ev->w;
        s->view_h = ev->h;
    }
    if (!s->surface) return;
    if (ev->event_type == BS_WINDOW_EVENT_CLOSE) {
        dw_cmd(b, BS_DISPLAY_OP_POST_TOP, DW_WM_SYSCOMMAND, DW_SC_CLOSE, 0u, 0, 0);
        dw_cmd(b, BS_DISPLAY_OP_POST_TOP, DW_WM_CLOSE, 0u, 0u, 0, 0);
    } else if (ev->event_type == BS_WINDOW_EVENT_FOCUS && ev->flags == 1u) {
        dw_focus_gained_locked(s, b);
    }
}

static void dw_release_deferred_keys_locked(dw_ctx_t *s, dw_cmd_batch_t *b, uint64_t *mask, uint32_t base) {
    uint64_t m = *mask;
    while (m != 0u) {
        uint32_t bit = (uint32_t)__builtin_ctzll(m);
        uint32_t kc  = base + bit;
        m &= (m - 1u);
        if (s->present_n > s->key_down_frame[kc]) {
            *mask &= ~(1ull << bit);
            dw_key_map_t km = dw_map_mac_keycode(kc);
            if (km.vk != 0u) dw_send_key_locked(s, b, km, 0, 0);
        }
    }
}

static void dw_flush_locked(dw_ctx_t *s, dw_cmd_batch_t *b) {
    if (!s->surface) return;
    dw_flush_mouse_delta_locked(s, b);
    dw_flush_abs_mouse_locked(s, b);
    dw_release_deferred_keys_locked(s, b, &s->deferred_key_up_lo, 0u);
    dw_release_deferred_keys_locked(s, b, &s->deferred_key_up_hi, 64u);
    if (s->deferred_shift_up_mask && s->present_n > s->deferred_shift_up_frame) {
        if (s->deferred_shift_up_mask & 1u) {
            s->deferred_shift_up_mask &= ~1u;
            dw_send_key_locked(s, b, dw_map_mac_keycode(0x38u), 0, 0);
        }
        if (s->deferred_shift_up_mask & 2u) {
            s->deferred_shift_up_mask &= ~2u;
            dw_send_key_locked(s, b, dw_map_mac_keycode(0x3Cu), 0, 0);
        }
    }
    for (uint32_t btn = 0u; btn < 3u && s->deferred_btn_up_mask; btn++) {
        uint32_t bit = 1u << btn;
        if ((s->deferred_btn_up_mask & bit) && s->present_n > s->btn_down_frame[btn]) {
            s->deferred_btn_up_mask &= ~bit;
            s->btn_mask &= ~bit;
            dw_send_button_locked(s, b, btn, 0, (int)s->btn_down_captured[btn]);
        }
    }
}

/* ---- Published "display.v1" Service Methods ---- */

static void dw_svc_set_cmd_sink(void *ctx, p_display_cmd_cb_t cb, void *sink_ctx) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s) return;
    bs_lock_lock(&s->lock);
    s->cmd_cb  = cb;
    s->cmd_ctx = sink_ctx;
    bs_lock_unlock(&s->lock);
}

static void dw_svc_on_surface(void *ctx, uint32_t hwnd, uint32_t facts) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s) return;
    if (hwnd == 0u) {
        bs_nibbler_fault(s->nibbler, "patron.display", BS_NIB_LEVEL_WARN, "display_bad_event",
                         __func__, 0u, facts, BS_NIB_FMT_U32, "reason", 1u);
        return;
    }
    dw_cmd_batch_t batch;
    bs_lock_lock(&s->lock);
    dw_batch_init_locked(&batch, s);
    s->surface          = hwnd;
    s->has_mouse_pos    = 0;
    s->pending_abs_move = 0;
    s->winemac  = (facts & BS_DISPLAY_FACT_WINEMAC)  ? 1 : 0;
    s->sdl      = (facts & BS_DISPLAY_FACT_SDL)      ? 1 : 0;
    s->headless = (facts & BS_DISPLAY_FACT_HEADLESS) ? 1 : 0;
    s->gdi      = (facts & BS_DISPLAY_FACT_GDI)      ? 1 : 0;
    dw_attach_locked(s, &batch);
    bs_lock_unlock(&s->lock);
    dw_batch_deliver(&batch);
}

static void dw_svc_on_swapchain(void *ctx, uint32_t width, uint32_t height) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s) return;
    dw_cmd_batch_t batch;
    bs_lock_lock(&s->lock);
    dw_batch_init_locked(&batch, s);
    if (width > 0u)  s->swap_w = width;
    if (height > 0u) s->swap_h = height;
    if (s->surface) dw_attach_locked(s, &batch);
    bs_lock_unlock(&s->lock);
    dw_batch_deliver(&batch);
}

static void dw_svc_on_present(void *ctx, uint32_t sdl_relative) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s) return;
    dw_cmd_batch_t batch;
    bs_lock_lock(&s->lock);
    dw_batch_init_locked(&batch, s);
    s->present_n++;
    s->sdl_relative = sdl_relative;
    if (s->surface && !s->no_ghost && !s->headless && !s->gdi && !dw_null_display(s)) {
        dw_cmd(&batch, BS_DISPLAY_OP_GHOST, 0u, 0u, 0u, 0, 0);
    }
    dw_flush_locked(s, &batch);
    bs_lock_unlock(&s->lock);
    dw_batch_deliver(&batch);
}

static void dw_svc_flush(void *ctx) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s) return;
    dw_cmd_batch_t batch;
    bs_lock_lock(&s->lock);
    dw_batch_init_locked(&batch, s);
    dw_flush_locked(s, &batch);
    bs_lock_unlock(&s->lock);
    dw_batch_deliver(&batch);
}

/* ---- Tier-1 Forge Subsystem ABI ---- */

static int dw_init(const bs_forge_services_v1_t *svc, void **out_ctx) {
    if (!svc || !out_ctx) return BS_FORGE_ERR_INVALID;
    bs_mem_t *mem = NULL;
    dw_ctx_t *s = (dw_ctx_t *)bs_mem_host_calloc(mem, 1u, sizeof(dw_ctx_t));
    if (!s) return BS_FORGE_ERR_NOMEM;
    s->mem          = mem;
    s->nibbler      = bs_forge_lookup_nibbler_v1(svc);
    s->res_svc      = bs_forge_lookup_resource_v1(svc);
    s->disp_svc     = bs_forge_lookup_display_v1(svc);
    s->sync_svc     = bs_forge_lookup_sync_v1(svc);
    s->temper_svc   = bs_forge_lookup_temper_v1(svc);
    s->win_svc      = bs_forge_lookup_window_v1(svc);
    s->forge_svc    = *svc;
    s->sdl_relative = BS_DISPLAY_SDL_REL_UNKNOWN;
    s->use_warp_mm  = bs_forge_env_bool("SDL_MOUSE_RELATIVE_MODE_WARP", 0);
    s->no_ghost     = bs_forge_env_bool("MTLF_NO_GHOST_HWND", 0);
    s->lock = (bs_lock_t)BS_LOCK_INIT;

    s->pub_svc.size         = (uint32_t)sizeof(s->pub_svc);
    s->pub_svc.abi_version  = BS_FORGE_ABI_VERSION;
    s->pub_svc.ctx          = s;
    s->pub_svc.set_cmd_sink = dw_svc_set_cmd_sink;
    s->pub_svc.on_surface   = dw_svc_on_surface;
    s->pub_svc.on_swapchain = dw_svc_on_swapchain;
    s->pub_svc.on_present   = dw_svc_on_present;
    s->pub_svc.flush        = dw_svc_flush;

    p_dxgi_kit_deps_t ddeps = {
        s->res_svc, s->disp_svc, s->sync_svc, s->temper_svc,
        s->win_svc, &s->pub_svc, s->nibbler, s->mem,
    };
    s->dxgi_kit = p_dxgi_kit_create(&ddeps);

    if (svc->size >= (uint32_t)sizeof(bs_forge_services_v1_t) && svc->register_capability) {
        bs_cap_desc_v1_t cap = {
            (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_DRIVER,
            "driver.display", "display.patron.0.2", BS_CAP_VERSION(0u, 2u, 0u),
            BS_CAP_PRIO_DROPIN, BS_FORGE_ABI_VERSION, 0u, &s->pub_svc
        };
        (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &cap);
        if (s->dxgi_kit) {
            bs_cap_desc_v1_t dcap = {
                (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_DRIVER,
                "driver.dxgi", "display.dxgi.0.2", BS_CAP_VERSION(0u, 2u, 0u),
                BS_CAP_PRIO_DROPIN, P_DXGI_ABI_V1, 0u, (void *)p_dxgi_kit_get_service_v1(s->dxgi_kit)
            };
            bs_cap_desc_v1_t rcap = {
                (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_DRIVER,
                "guest.rpc.dxgi", "display.dxgi.rpc.0.2", BS_CAP_VERSION(0u, 2u, 0u),
                BS_CAP_PRIO_DROPIN, BS_GUEST_RPC_ABI_V1, 0u, (void *)p_dxgi_kit_get_rpc_v1(s->dxgi_kit)
            };
            (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &dcap);
            (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &rcap);
            s->selftest = p_display_selftest_create(p_dxgi_kit_get_service_v1(s->dxgi_kit),
                                                    s->res_svc, s->mem);
            if (s->selftest) {
                bs_cap_desc_v1_t scap = {
                    (uint32_t)sizeof(bs_cap_desc_v1_t), BS_CAP_DOMAIN_FEATURE,
                    "selftest.gfx.display", "display.selftest.0.2", BS_CAP_VERSION(0u, 2u, 0u),
                    BS_CAP_PRIO_DROPIN, BS_SELFTEST_GFX_ABI_V1, 0u,
                    (void *)p_display_selftest_get_service_v1(s->selftest)
                };
                (void)svc->register_capability(svc->host_ctx, svc->self_service_id, &scap);
            }
        }
    }

    *out_ctx = s;
    return BS_FORGE_OK;
}

static void dw_shutdown(void *ctx) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s) return;
    p_display_selftest_destroy(s->selftest);
    s->selftest = NULL;
    p_dxgi_kit_destroy(s->dxgi_kit);
    s->dxgi_kit = NULL;
    bs_mem_host_free(s->mem, s);
}

static int dw_on_event(void *ctx, uint32_t event_kind, const void *body, uint32_t body_len) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s || !body) {
        if (s) {
            bs_nibbler_fault(s->nibbler, "patron.display", BS_NIB_LEVEL_WARN, "display_bad_event",
                             __func__, event_kind, body_len, BS_NIB_FMT_U32, "reason", 2u);
        }
        return BS_FORGE_ERR_INVALID;
    }
    dw_cmd_batch_t batch;
    bs_lock_lock(&s->lock);
    dw_batch_init_locked(&batch, s);
    if (event_kind == BS_FORGE_EVENT_INPUT && body_len >= sizeof(bs_input_event_t)) {
        bs_input_event_t ev;
        (void)bs_mem_copy(s->mem, &ev, sizeof(ev), body, sizeof(ev));
        dw_on_input_locked(s, &batch, &ev);
    } else if (event_kind == BS_FORGE_EVENT_WINDOW && body_len >= sizeof(bs_window_event_t)) {
        bs_window_event_t ev;
        (void)bs_mem_copy(s->mem, &ev, sizeof(ev), body, sizeof(ev));
        dw_on_window_locked(s, &batch, &ev);
    } else if (event_kind == BS_FORGE_EVENT_INPUT || event_kind == BS_FORGE_EVENT_WINDOW) {
        bs_nibbler_fault(s->nibbler, "patron.display", BS_NIB_LEVEL_WARN, "display_bad_event",
                         __func__, event_kind, body_len, BS_NIB_FMT_U32, "reason", 3u);
    }
    bs_lock_unlock(&s->lock);
    dw_batch_deliver(&batch);
    return BS_FORGE_OK;
}

static void *dw_query_service(void *ctx, const char *service_name) {
    dw_ctx_t *s = (dw_ctx_t *)ctx;
    if (!s || !service_name) return NULL;
    if (strcmp(service_name, P_DISPLAY_SERVICE_NAME) == 0) return &s->pub_svc;
    if (strcmp(service_name, P_DXGI_SERVICE_NAME) == 0 && s->dxgi_kit) {
        return (void *)p_dxgi_kit_get_service_v1(s->dxgi_kit);
    }
    return NULL;
}

const bs_forge_services_contract_v1_t *p_display_get_contract_v1(void) {
    static const bs_forge_services_contract_v1_t kDisplayAbi = {
        (uint32_t)sizeof(bs_forge_services_contract_v1_t),
        BS_FORGE_ABI_VERSION,
        P_DISPLAY_PATRON_ID,
        P_DISPLAY_SERVICE_NAME,
        dw_init,
        dw_shutdown,
        dw_on_event,
        NULL,
        dw_query_service,
        BS_FORGE_PRIO_NORMAL,
        0u,
        "Blacksmith Display & Input Patron",
    };
    return &kDisplayAbi;
}
