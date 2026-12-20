/* display.patron/wine/dxgi_pe/dxgi_pe_exports.c — DXGI 1.6 DLL exports & COM helpers. */
#define INITGUID
#include "dxgi_pe_internal.h"

const GUID kDxgiIID_IWineDXGISwapChainFactory = {
    0x53cb4ff0u, 0xc25au, 0x4164u, { 0xa8, 0x91, 0x0e, 0x83, 0xdb, 0x0a, 0x7a, 0xac }
};

int dxgi_pe_guid_eq(const GUID *a, const GUID *b) {
    if (!a || !b) return 0;
    const uint8_t *pa = (const uint8_t *)a, *pb = (const uint8_t *)b;
    for (size_t i = 0u; i < sizeof(GUID); i++) {
        if (pa[i] != pb[i]) return 0;
    }
    return 1;
}

void dxgi_pe_utf8_to_utf16(const char *src, WCHAR *dst, size_t dst_chars) {
    if (!dst || dst_chars == 0u) return;
    size_t i = 0u;
    if (src) {
        while (src[i] != '\0' && i + 1u < dst_chars) {
            dst[i] = (WCHAR)(uint8_t)src[i];
            i++;
        }
    }
    dst[i] = 0;
}

static void priv_clear_entry(dxgi_pe_priv_entry_t *e) {
    if (!e || !e->data) return;
    if (e->is_iface) ((IUnknown *)e->data)->lpVtbl->Release((IUnknown *)e->data);
    else bs_wine_patron_free(e->data);
    bs_wine_patron_zero(e, sizeof(*e));
}

void dxgi_pe_priv_free(dxgi_pe_priv_store_t *st) {
    if (!st) return;
    for (uint32_t i = 0u; i < DXGI_PE_PRIV_MAX; i++) priv_clear_entry(&st->items[i]);
}

static dxgi_pe_priv_entry_t *priv_find_or_alloc(dxgi_pe_priv_store_t *st, REFGUID g, int allow_alloc) {
    dxgi_pe_priv_entry_t *empty = NULL;
    for (uint32_t i = 0u; i < DXGI_PE_PRIV_MAX; i++) {
        if (st->items[i].data && dxgi_pe_guid_eq(&st->items[i].guid, g)) return &st->items[i];
        if (!st->items[i].data && !empty) empty = &st->items[i];
    }
    return allow_alloc ? empty : NULL;
}

HRESULT dxgi_pe_priv_set(dxgi_pe_priv_store_t *st, REFGUID g, UINT sz, const void *data) {
    if (!st || !g || (sz > 0u && !data)) return E_INVALIDARG;
    dxgi_pe_priv_entry_t *e = priv_find_or_alloc(st, g, sz > 0u);
    if (!e) return (sz == 0u) ? S_OK : E_OUTOFMEMORY;
    priv_clear_entry(e);
    if (sz == 0u) return S_OK;
    void *cp = bs_wine_patron_calloc(1u, sz);
    if (!cp) return E_OUTOFMEMORY;
    bs_wine_patron_copy(cp, data, sz);
    e->guid = *g; e->size = sz; e->is_iface = 0u; e->data = cp;
    return S_OK;
}

HRESULT dxgi_pe_priv_set_iface(dxgi_pe_priv_store_t *st, REFGUID g, const IUnknown *iface) {
    if (!st || !g) return E_INVALIDARG;
    dxgi_pe_priv_entry_t *e = priv_find_or_alloc(st, g, iface != NULL);
    if (!e) return iface ? E_OUTOFMEMORY : S_OK;
    priv_clear_entry(e);
    if (!iface) return S_OK;
    IUnknown *u = (IUnknown *)(uintptr_t)iface;
    u->lpVtbl->AddRef(u);
    e->guid = *g; e->size = (uint32_t)sizeof(void *); e->is_iface = 1u; e->data = u;
    return S_OK;
}

HRESULT dxgi_pe_priv_get(const dxgi_pe_priv_store_t *st, REFGUID g, UINT *sz, void *data) {
    if (!st || !g || !sz) return E_INVALIDARG;
    dxgi_pe_priv_entry_t *e = priv_find_or_alloc((dxgi_pe_priv_store_t *)(uintptr_t)st, g, 0);
    if (!e) return DXGI_ERROR_NOT_FOUND;
    if (!data) { *sz = e->size; return S_OK; }
    if (*sz < e->size) { *sz = e->size; return DXGI_ERROR_MORE_DATA; }
    *sz = e->size;
    if (e->is_iface) {
        IUnknown *u = (IUnknown *)e->data;
        u->lpVtbl->AddRef(u);
        bs_wine_patron_copy(data, &u, sizeof(void *));
    } else {
        bs_wine_patron_copy(data, e->data, e->size);
    }
    return S_OK;
}

HRESULT WINAPI CreateDXGIFactory(REFIID r, void **p) { return dxgi_pe_factory_create(0u, r, p); }
HRESULT WINAPI CreateDXGIFactory1(REFIID r, void **p) { return dxgi_pe_factory_create(0u, r, p); }
HRESULT WINAPI CreateDXGIFactory2(UINT f, REFIID r, void **p) { return dxgi_pe_factory_create(f, r, p); }
HRESULT WINAPI DXGIDeclareAdapterRemovalSupport(void) { return S_OK; }
HRESULT WINAPI DXGIGetDebugInterface1(UINT f, REFIID r, void **p) {
    (void)f; (void)r; if (p) *p = NULL; return E_NOINTERFACE;
}
