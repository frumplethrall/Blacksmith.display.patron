/* display.patron/wine/dxgi_pe/dxgi_pe_swapchain.c — Native DXGI 1.5 SwapChain4 fallback. */
#include "dxgi_pe_internal.h"
typedef struct dxgi_pe_sc {
    IDXGISwapChain4 iface; LONG refcount; uint32_t sc_id; IDXGIFactory *factory; IUnknown *device;
    HWND hwnd; DXGI_SWAP_CHAIN_DESC1 d1; DXGI_SWAP_CHAIN_FULLSCREEN_DESC fsd; DXGI_RGBA bg;
    DXGI_MODE_ROTATION rot; UINT max_lat; HANDLE lat_sem; dxgi_pe_priv_store_t priv;
} dxgi_pe_sc_t;
static HRESULT STDMETHODCALLTYPE sc_qi(IDXGISwapChain4 *T, REFIID r, void **p) {
    if (!p) { return E_POINTER; }
    *p = NULL;
    if (dxgi_pe_guid_eq(r, &IID_IUnknown) || dxgi_pe_guid_eq(r, &IID_IDXGIObject) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIDeviceSubObject) || dxgi_pe_guid_eq(r, &IID_IDXGISwapChain) ||
        dxgi_pe_guid_eq(r, &IID_IDXGISwapChain1) || dxgi_pe_guid_eq(r, &IID_IDXGISwapChain2) ||
        dxgi_pe_guid_eq(r, &IID_IDXGISwapChain3) || dxgi_pe_guid_eq(r, &IID_IDXGISwapChain4)) {
        T->lpVtbl->AddRef(T); *p = T; return S_OK;
    }
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE sc_add(IDXGISwapChain4 *T) { return (ULONG)InterlockedIncrement(&((dxgi_pe_sc_t *)T)->refcount); }
static ULONG STDMETHODCALLTYPE sc_rel(IDXGISwapChain4 *T) {
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T; ULONG ref = (ULONG)InterlockedDecrement(&s->refcount);
    if (ref == 0u) {
        if (s->sc_id) (void)DxgiRpcScDestroy(s->sc_id);
        if (s->lat_sem) CloseHandle(s->lat_sem);
        dxgi_pe_priv_free(&s->priv);
        if (s->factory) s->factory->lpVtbl->Release(s->factory);
        if (s->device)  s->device->lpVtbl->Release(s->device);
        bs_wine_patron_free(s);
    }
    return ref;
}
static HRESULT STDMETHODCALLTYPE sc_setp(IDXGISwapChain4 *T, REFGUID g, UINT sz, const void *d) { return dxgi_pe_priv_set(&((dxgi_pe_sc_t *)T)->priv, g, sz, d); }
static HRESULT STDMETHODCALLTYPE sc_setpi(IDXGISwapChain4 *T, REFGUID g, const IUnknown *u) { return dxgi_pe_priv_set_iface(&((dxgi_pe_sc_t *)T)->priv, g, u); }
static HRESULT STDMETHODCALLTYPE sc_getp(IDXGISwapChain4 *T, REFGUID g, UINT *sz, void *d) { return dxgi_pe_priv_get(&((dxgi_pe_sc_t *)T)->priv, g, sz, d); }
static HRESULT STDMETHODCALLTYPE sc_parent(IDXGISwapChain4 *T, REFIID r, void **p) {
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T;
    if (!p) { return E_POINTER; }
    *p = NULL;
    return s->factory ? s->factory->lpVtbl->QueryInterface(s->factory, r, p) : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE sc_dev(IDXGISwapChain4 *T, REFIID r, void **p) {
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T;
    if (!p) { return E_POINTER; }
    *p = NULL;
    return s->device ? s->device->lpVtbl->QueryInterface(s->device, r, p) : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE sc_present(IDXGISwapChain4 *T, UINT si, UINT fl) {
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T;
    if (DxgiRpcScPresent(s->sc_id, si, fl) != 0) return DXGI_ERROR_DEVICE_REMOVED;
    if (s->lat_sem && (fl & DXGI_PRESENT_TEST) == 0u) (void)ReleaseSemaphore(s->lat_sem, 1, NULL);
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_buf(IDXGISwapChain4 *T, UINT i, REFIID r, void **p) { (void)T; (void)i; (void)r; if (p) *p = NULL; return E_NOINTERFACE; }
static HRESULT STDMETHODCALLTYPE sc_set_fs(IDXGISwapChain4 *T, WINBOOL f, IDXGIOutput *o) { (void)T; (void)f; (void)o; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_get_fs(IDXGISwapChain4 *T, WINBOOL *f, IDXGIOutput **o) { (void)T; if (f) *f = FALSE; if (o) *o = NULL; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_desc(IDXGISwapChain4 *T, DXGI_SWAP_CHAIN_DESC *d) {
    if (!d) { return E_INVALIDARG; }
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T; bs_wine_patron_zero(d, sizeof(*d));
    d->BufferDesc.Width = s->d1.Width; d->BufferDesc.Height = s->d1.Height; d->BufferDesc.Format = s->d1.Format;
    d->BufferDesc.RefreshRate = s->fsd.RefreshRate; d->SampleDesc = s->d1.SampleDesc; d->BufferUsage = s->d1.BufferUsage;
    d->BufferCount = s->d1.BufferCount; d->OutputWindow = s->hwnd; d->Windowed = s->fsd.Windowed;
    d->SwapEffect = s->d1.SwapEffect; d->Flags = s->d1.Flags; return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_resize(IDXGISwapChain4 *T, UINT cnt, UINT w, UINT h, DXGI_FORMAT fmt, UINT fl) {
    (void)fl; dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T;
    if (DxgiRpcScResize(s->sc_id, w, h, cnt, (uint32_t)fmt) != 0) return E_FAIL;
    if (w) { s->d1.Width = w; }
    if (h) { s->d1.Height = h; }
    if (cnt) { s->d1.BufferCount = cnt; }
    if (fmt) { s->d1.Format = fmt; }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_res_tgt(IDXGISwapChain4 *T, const DXGI_MODE_DESC *m) { (void)T; (void)m; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_out(IDXGISwapChain4 *T, IDXGIOutput **o) { (void)T; return dxgi_pe_output_create(NULL, 0u, 0u, &IID_IDXGIOutput, (void **)o); }
static HRESULT STDMETHODCALLTYPE sc_stats(IDXGISwapChain4 *T, DXGI_FRAME_STATISTICS *st) {
    if (!st) { return E_INVALIDARG; }
    bs_wine_patron_zero(st, sizeof(*st));
    p_dxgi_frame_stats_t hs; bs_wine_patron_zero(&hs, sizeof(hs));
    if (DxgiRpcScGetStats(((dxgi_pe_sc_t *)T)->sc_id, &hs, (uint32_t)sizeof(hs)) == 0) {
        st->PresentCount = (UINT)hs.present_count; st->SyncRefreshCount = (UINT)hs.sync_refresh_count;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_last(IDXGISwapChain4 *T, UINT *c) {
    if (!c) { return E_INVALIDARG; }
    DXGI_FRAME_STATISTICS st; (void)sc_stats(T, &st); *c = st.PresentCount; return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_desc1(IDXGISwapChain4 *T, DXGI_SWAP_CHAIN_DESC1 *d) { if (!d) return E_INVALIDARG; bs_wine_patron_copy(d, &((dxgi_pe_sc_t *)T)->d1, sizeof(*d)); return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_fs_desc(IDXGISwapChain4 *T, DXGI_SWAP_CHAIN_FULLSCREEN_DESC *d) { if (!d) return E_INVALIDARG; bs_wine_patron_copy(d, &((dxgi_pe_sc_t *)T)->fsd, sizeof(*d)); return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_hwnd(IDXGISwapChain4 *T, HWND *h) { if (!h) return E_INVALIDARG; *h = ((dxgi_pe_sc_t *)T)->hwnd; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_cw(IDXGISwapChain4 *T, REFIID r, void **p) { (void)T; (void)r; if (p) *p = NULL; return E_NOINTERFACE; }
static HRESULT STDMETHODCALLTYPE sc_pres1(IDXGISwapChain4 *T, UINT si, UINT fl, const DXGI_PRESENT_PARAMETERS *pp) { (void)pp; return sc_present(T, si, fl); }
static WINBOOL STDMETHODCALLTYPE sc_mono(IDXGISwapChain4 *T) { (void)T; return FALSE; }
static HRESULT STDMETHODCALLTYPE sc_rest(IDXGISwapChain4 *T, IDXGIOutput **o) { (void)T; if (o) *o = NULL; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE sc_sbg(IDXGISwapChain4 *T, const DXGI_RGBA *c) { if (!c) return E_INVALIDARG; bs_wine_patron_copy(&((dxgi_pe_sc_t *)T)->bg, c, sizeof(*c)); return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_gbg(IDXGISwapChain4 *T, DXGI_RGBA *c) { if (!c) return E_INVALIDARG; bs_wine_patron_copy(c, &((dxgi_pe_sc_t *)T)->bg, sizeof(*c)); return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_srot(IDXGISwapChain4 *T, DXGI_MODE_ROTATION r) { ((dxgi_pe_sc_t *)T)->rot = r; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_grot(IDXGISwapChain4 *T, DXGI_MODE_ROTATION *r) { if (!r) return E_INVALIDARG; *r = ((dxgi_pe_sc_t *)T)->rot; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_ssrc(IDXGISwapChain4 *T, UINT w, UINT h) { (void)T; (void)w; (void)h; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_gsrc(IDXGISwapChain4 *T, UINT *w, UINT *h) { dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T; if (w) *w = s->d1.Width; if (h) *h = s->d1.Height; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_slat(IDXGISwapChain4 *T, UINT l) {
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)T;
    if (!l || l > 16u || !s->lat_sem) { return DXGI_ERROR_INVALID_CALL; }
    if (l > s->max_lat) { (void)ReleaseSemaphore(s->lat_sem, (LONG)(l - s->max_lat), NULL); }
    s->max_lat = l; return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_glat(IDXGISwapChain4 *T, UINT *l) { if (!l) return E_INVALIDARG; *l = ((dxgi_pe_sc_t *)T)->max_lat; return S_OK; }
static HANDLE  STDMETHODCALLTYPE sc_lobj(IDXGISwapChain4 *T) {
    HANDLE h = NULL, sem = ((dxgi_pe_sc_t *)T)->lat_sem;
    return (sem && DuplicateHandle(GetCurrentProcess(), sem, GetCurrentProcess(), &h, SYNCHRONIZE, FALSE, 0u)) ? h : NULL;
}
static HRESULT STDMETHODCALLTYPE sc_smat(IDXGISwapChain4 *T, const DXGI_MATRIX_3X2_F *m) { (void)T; (void)m; return S_OK; }
static HRESULT STDMETHODCALLTYPE sc_gmat(IDXGISwapChain4 *T, DXGI_MATRIX_3X2_F *m) { (void)T; if (!m) return E_INVALIDARG; bs_wine_patron_zero(m, sizeof(*m)); m->_11 = 1.0f; m->_22 = 1.0f; return S_OK; }
static UINT    STDMETHODCALLTYPE sc_idx(IDXGISwapChain4 *T) { uint32_t i = 0u; (void)DxgiRpcScGetIndex(((dxgi_pe_sc_t *)T)->sc_id, &i); return i; }
static HRESULT STDMETHODCALLTYPE sc_chkcs(IDXGISwapChain4 *T, DXGI_COLOR_SPACE_TYPE c, UINT *sup) {
    if (!sup) { return E_INVALIDARG; }
    uint32_t s = 0u; (void)DxgiRpcScCheckColorSpace(((dxgi_pe_sc_t *)T)->sc_id, (uint32_t)c, &s);
    *sup = s ? DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT : 0u; return S_OK;
}
static HRESULT STDMETHODCALLTYPE sc_setcs(IDXGISwapChain4 *T, DXGI_COLOR_SPACE_TYPE c) { return (DxgiRpcScSetColorSpace(((dxgi_pe_sc_t *)T)->sc_id, (uint32_t)c) == 0) ? S_OK : E_INVALIDARG; }
static HRESULT STDMETHODCALLTYPE sc_res1(IDXGISwapChain4 *T, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl, const UINT *m, IUnknown *const *q) { (void)m; (void)q; return sc_resize(T, n, w, h, f, fl); }
static HRESULT STDMETHODCALLTYPE sc_hdr(IDXGISwapChain4 *T, DXGI_HDR_METADATA_TYPE t, UINT sz, void *m) { (void)T; (void)t; (void)sz; (void)m; return S_OK; }

static const IDXGISwapChain4Vtbl kSwapChain4Vtbl = {
    sc_qi, sc_add, sc_rel, sc_setp, sc_setpi, sc_getp, sc_parent, sc_dev, sc_present, sc_buf,
    sc_set_fs, sc_get_fs, sc_desc, sc_resize, sc_res_tgt, sc_out, sc_stats, sc_last, sc_desc1,
    sc_fs_desc, sc_hwnd, sc_cw, sc_pres1, sc_mono, sc_rest, sc_sbg, sc_gbg, sc_srot, sc_grot,
    sc_ssrc, sc_gsrc, sc_slat, sc_glat, sc_lobj, sc_smat, sc_gmat, sc_idx, sc_chkcs, sc_setcs,
    sc_res1, sc_hdr,
};

HRESULT dxgi_pe_swapchain_create(IDXGIFactory *factory, IUnknown *device, HWND hwnd,
                                 const DXGI_SWAP_CHAIN_DESC1 *d1, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fsd,
                                 IDXGISwapChain1 **out_sc) {
    if (!d1 || !out_sc) { return E_INVALIDARG; }
    *out_sc = NULL;
    p_dxgi_swapchain_desc_t hd; bs_wine_patron_zero(&hd, sizeof(hd));
    hd.width = d1->Width ? d1->Width : 1280u; hd.height = d1->Height ? d1->Height : 720u;
    hd.buffer_count = d1->BufferCount ? d1->BufferCount : 2u;
    hd.dxgi_format = d1->Format ? (uint32_t)d1->Format : (uint32_t)DXGI_FORMAT_B8G8R8A8_UNORM;
    hd.swap_effect = (uint32_t)d1->SwapEffect; hd.sample_count = d1->SampleDesc.Count ? d1->SampleDesc.Count : 1u;
    hd.hwnd = (uint32_t)(uintptr_t)hwnd;
    uint32_t sc_id = 0u;
    if (DxgiRpcScCreate(&hd, (uint32_t)sizeof(hd), &sc_id) != 0 || !sc_id) return E_FAIL;
    dxgi_pe_sc_t *s = (dxgi_pe_sc_t *)bs_wine_patron_calloc(1u, sizeof(*s));
    if (!s) { (void)DxgiRpcScDestroy(sc_id); return E_OUTOFMEMORY; }
    s->iface.lpVtbl = (IDXGISwapChain4Vtbl *)(uintptr_t)&kSwapChain4Vtbl;
    s->refcount = 1; s->sc_id = sc_id; s->factory = factory; s->device = device; s->hwnd = hwnd;
    bs_wine_patron_copy(&s->d1, d1, sizeof(s->d1));
    s->d1.Width = hd.width; s->d1.Height = hd.height; s->d1.BufferCount = hd.buffer_count; s->d1.Format = (DXGI_FORMAT)hd.dxgi_format;
    if (fsd) bs_wine_patron_copy(&s->fsd, fsd, sizeof(s->fsd)); else s->fsd.Windowed = TRUE;
    s->rot = DXGI_MODE_ROTATION_IDENTITY;
    if (d1->Flags & DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) { s->max_lat = 1u; s->lat_sem = CreateSemaphoreA(NULL, 1, 16, NULL); }
    else s->max_lat = 3u;
    if (factory) factory->lpVtbl->AddRef(factory);
    if (device)  device->lpVtbl->AddRef(device);
    *out_sc = (IDXGISwapChain1 *)&s->iface; return S_OK;
}
