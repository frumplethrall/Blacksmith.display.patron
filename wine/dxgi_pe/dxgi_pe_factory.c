/* display.patron/wine/dxgi_pe/dxgi_pe_factory.c — Renderer-agnostic IDXGIFactory7 COM object. */
#include "dxgi_pe_internal.h"
typedef struct dxgi_pe_factory {
    IDXGIFactory7 iface; LONG refcount; UINT flags; HWND assoc_hwnd; UINT assoc_flags; dxgi_pe_priv_store_t priv;
} dxgi_pe_factory_t;
static HRESULT STDMETHODCALLTYPE fac_qi(IDXGIFactory7 *T, REFIID r, void **p) {
    if (!p) { return E_POINTER; }
    *p = NULL;
    if (dxgi_pe_guid_eq(r, &IID_IUnknown) || dxgi_pe_guid_eq(r, &IID_IDXGIObject) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIFactory) || dxgi_pe_guid_eq(r, &IID_IDXGIFactory1) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIFactory2) || dxgi_pe_guid_eq(r, &IID_IDXGIFactory3) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIFactory4) || dxgi_pe_guid_eq(r, &IID_IDXGIFactory5) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIFactory6) || dxgi_pe_guid_eq(r, &IID_IDXGIFactory7)) {
        T->lpVtbl->AddRef(T); *p = T; return S_OK;
    }
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE fac_add(IDXGIFactory7 *T) { return (ULONG)InterlockedIncrement(&((dxgi_pe_factory_t *)T)->refcount); }
static ULONG STDMETHODCALLTYPE fac_rel(IDXGIFactory7 *T) {
    dxgi_pe_factory_t *f = (dxgi_pe_factory_t *)T; ULONG ref = (ULONG)InterlockedDecrement(&f->refcount);
    if (ref == 0u) { dxgi_pe_priv_free(&f->priv); bs_wine_patron_free(f); } return ref;
}
static HRESULT STDMETHODCALLTYPE fac_setp(IDXGIFactory7 *T, REFGUID g, UINT s, const void *d) { return dxgi_pe_priv_set(&((dxgi_pe_factory_t *)T)->priv, g, s, d); }
static HRESULT STDMETHODCALLTYPE fac_setpi(IDXGIFactory7 *T, REFGUID g, const IUnknown *u) { return dxgi_pe_priv_set_iface(&((dxgi_pe_factory_t *)T)->priv, g, u); }
static HRESULT STDMETHODCALLTYPE fac_getp(IDXGIFactory7 *T, REFGUID g, UINT *s, void *d) { return dxgi_pe_priv_get(&((dxgi_pe_factory_t *)T)->priv, g, s, d); }
static HRESULT STDMETHODCALLTYPE fac_parent(IDXGIFactory7 *T, REFIID r, void **p) { (void)T; (void)r; if (p) *p = NULL; return E_NOINTERFACE; }
static HRESULT STDMETHODCALLTYPE fac_enum(IDXGIFactory7 *T, UINT i, IDXGIAdapter **o) { return dxgi_pe_adapter_create((IDXGIFactory *)T, i, &IID_IDXGIAdapter, (void **)o); }
static HRESULT STDMETHODCALLTYPE fac_assoc(IDXGIFactory7 *T, HWND h, UINT fl) { dxgi_pe_factory_t *f = (dxgi_pe_factory_t *)T; f->assoc_hwnd = h; f->assoc_flags = fl; return S_OK; }
static HRESULT STDMETHODCALLTYPE fac_get_assoc(IDXGIFactory7 *T, HWND *h) { if (!h) return E_INVALIDARG; *h = ((dxgi_pe_factory_t *)T)->assoc_hwnd; return S_OK; }
static HRESULT fac_make_sc(IDXGIFactory7 *T, IUnknown *dev, HWND hwnd, const DXGI_SWAP_CHAIN_DESC1 *d1,
                           const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fsd, IDXGIOutput *out, IDXGISwapChain1 **pp) {
    if (!dev || !d1 || !pp) { return E_INVALIDARG; }
    *pp = NULL;
    bs_wine_dxgi_sc_factory_t *wsf = NULL;
    if (SUCCEEDED(dev->lpVtbl->QueryInterface(dev, &kDxgiIID_IWineDXGISwapChainFactory, (void **)&wsf)) && wsf) {
        HRESULT hr = wsf->lpVtbl->create_swapchain(wsf, (IDXGIFactory *)T, hwnd, d1, fsd, out, pp);
        wsf->lpVtbl->Release(wsf);
        return hr;
    }
    return dxgi_pe_swapchain_create((IDXGIFactory *)T, dev, hwnd, d1, fsd, pp);
}
static HRESULT STDMETHODCALLTYPE fac_create_sc(IDXGIFactory7 *T, IUnknown *dev, DXGI_SWAP_CHAIN_DESC *d, IDXGISwapChain **pp) {
    if (!dev || !d || !pp) { return E_INVALIDARG; }
    *pp = NULL;
    DXGI_SWAP_CHAIN_DESC1 d1; DXGI_SWAP_CHAIN_FULLSCREEN_DESC fsd;
    bs_wine_patron_zero(&d1, sizeof(d1)); bs_wine_patron_zero(&fsd, sizeof(fsd));
    d1.Width = d->BufferDesc.Width; d1.Height = d->BufferDesc.Height; d1.Format = d->BufferDesc.Format;
    d1.SampleDesc = d->SampleDesc; d1.BufferUsage = d->BufferUsage; d1.BufferCount = d->BufferCount;
    d1.SwapEffect = d->SwapEffect; d1.Flags = d->Flags;
    fsd.RefreshRate = d->BufferDesc.RefreshRate; fsd.Windowed = d->Windowed;
    IDXGISwapChain1 *sc1 = NULL;
    HRESULT hr = fac_make_sc(T, dev, d->OutputWindow, &d1, &fsd, NULL, &sc1);
    if (SUCCEEDED(hr) && sc1) { hr = sc1->lpVtbl->QueryInterface(sc1, &IID_IDXGISwapChain, (void **)pp); sc1->lpVtbl->Release(sc1); }
    return hr;
}
static HRESULT STDMETHODCALLTYPE fac_sw_ad(IDXGIFactory7 *T, HMODULE m, IDXGIAdapter **o) { (void)T; (void)m; if (o) *o = NULL; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE fac_enum1(IDXGIFactory7 *T, UINT i, IDXGIAdapter1 **o) { return dxgi_pe_adapter_create((IDXGIFactory *)T, i, &IID_IDXGIAdapter1, (void **)o); }
static WINBOOL STDMETHODCALLTYPE fac_curr(IDXGIFactory7 *T) { (void)T; return TRUE; }
static WINBOOL STDMETHODCALLTYPE fac_stereo(IDXGIFactory7 *T) { (void)T; return FALSE; }
static HRESULT STDMETHODCALLTYPE fac_sc_hwnd(IDXGIFactory7 *T, IUnknown *d, HWND h, const DXGI_SWAP_CHAIN_DESC1 *d1, const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *f, IDXGIOutput *o, IDXGISwapChain1 **pp) { return fac_make_sc(T, d, h, d1, f, o, pp); }
static HRESULT STDMETHODCALLTYPE fac_sc_cw(IDXGIFactory7 *T, IUnknown *d, IUnknown *w, const DXGI_SWAP_CHAIN_DESC1 *d1, IDXGIOutput *o, IDXGISwapChain1 **pp) { (void)w; return fac_make_sc(T, d, NULL, d1, NULL, o, pp); }
static HRESULT STDMETHODCALLTYPE fac_shared_luid(IDXGIFactory7 *T, HANDLE h, LUID *l) {
    (void)T; (void)h;
    if (!l) { return E_INVALIDARG; }
    p_dxgi_adapter_desc_t hd; bs_wine_patron_zero(&hd, sizeof(hd));
    if (DxgiRpcGetAdapter(0u, &hd, (uint32_t)sizeof(hd)) != 0) return E_FAIL;
    l->LowPart = hd.luid_low; l->HighPart = hd.luid_high; return S_OK;
}
static HRESULT STDMETHODCALLTYPE fac_reg_sw(IDXGIFactory7 *T, HWND h, UINT m, DWORD *c) { (void)T; (void)h; (void)m; if (c) *c = 1u; return S_OK; }
static HRESULT STDMETHODCALLTYPE fac_reg_se(IDXGIFactory7 *T, HANDLE e, DWORD *c) { (void)T; (void)e; if (c) *c = 2u; return S_OK; }
static void    STDMETHODCALLTYPE fac_unreg_s(IDXGIFactory7 *T, DWORD c) { (void)T; (void)c; }
static HRESULT STDMETHODCALLTYPE fac_reg_ow(IDXGIFactory7 *T, HWND h, UINT m, DWORD *c) { (void)T; (void)h; (void)m; if (c) *c = 3u; return S_OK; }
static HRESULT STDMETHODCALLTYPE fac_reg_oe(IDXGIFactory7 *T, HANDLE e, DWORD *c) { (void)T; (void)e; if (c) *c = 4u; return S_OK; }
static void    STDMETHODCALLTYPE fac_unreg_o(IDXGIFactory7 *T, DWORD c) { (void)T; (void)c; }
static HRESULT STDMETHODCALLTYPE fac_sc_comp(IDXGIFactory7 *T, IUnknown *d, const DXGI_SWAP_CHAIN_DESC1 *d1, IDXGIOutput *o, IDXGISwapChain1 **pp) { return fac_make_sc(T, d, NULL, d1, NULL, o, pp); }
static UINT    STDMETHODCALLTYPE fac_flags(IDXGIFactory7 *T) { return ((dxgi_pe_factory_t *)T)->flags; }
static HRESULT STDMETHODCALLTYPE fac_by_luid(IDXGIFactory7 *T, LUID l, REFIID r, void **pp) {
    p_dxgi_adapter_desc_t hd; bs_wine_patron_zero(&hd, sizeof(hd));
    if (DxgiRpcGetAdapter(0u, &hd, (uint32_t)sizeof(hd)) == 0 && hd.luid_low == l.LowPart && hd.luid_high == l.HighPart)
        return dxgi_pe_adapter_create((IDXGIFactory *)T, 0u, r, pp);
    if (pp) { *pp = NULL; }
    return DXGI_ERROR_NOT_FOUND;
}
static HRESULT STDMETHODCALLTYPE fac_warp(IDXGIFactory7 *T, REFIID r, void **pp) { return dxgi_pe_adapter_create((IDXGIFactory *)T, 0u, r, pp); }
static HRESULT STDMETHODCALLTYPE fac_chk_feat(IDXGIFactory7 *T, DXGI_FEATURE feat, void *data, UINT sz) {
    (void)T;
    if (!data || sz < sizeof(BOOL)) { return E_INVALIDARG; }
    *(BOOL *)data = (feat == DXGI_FEATURE_PRESENT_ALLOW_TEARING) ? TRUE : FALSE; return S_OK;
}
static HRESULT STDMETHODCALLTYPE fac_by_pref(IDXGIFactory7 *T, UINT i, DXGI_GPU_PREFERENCE pref, REFIID r, void **pp) { (void)pref; return dxgi_pe_adapter_create((IDXGIFactory *)T, i, r, pp); }
static HRESULT STDMETHODCALLTYPE fac_reg_chg(IDXGIFactory7 *T, HANDLE e, DWORD *c) { (void)T; (void)e; if (c) *c = 5u; return S_OK; }
static HRESULT STDMETHODCALLTYPE fac_unreg_chg(IDXGIFactory7 *T, DWORD c) { (void)T; (void)c; return S_OK; }
static const IDXGIFactory7Vtbl kFactory7Vtbl = {
    fac_qi, fac_add, fac_rel, fac_setp, fac_setpi, fac_getp, fac_parent, fac_enum, fac_assoc, fac_get_assoc,
    fac_create_sc, fac_sw_ad, fac_enum1, fac_curr, fac_stereo, fac_sc_hwnd, fac_sc_cw, fac_shared_luid,
    fac_reg_sw, fac_reg_se, fac_unreg_s, fac_reg_ow, fac_reg_oe, fac_unreg_o, fac_sc_comp, fac_flags,
    fac_by_luid, fac_warp, fac_chk_feat, fac_by_pref, fac_reg_chg, fac_unreg_chg,
};
HRESULT dxgi_pe_factory_create(UINT flags, REFIID riid, void **ppv) {
    if (!ppv) { return E_POINTER; }
    *ppv = NULL;
    dxgi_pe_factory_t *f = (dxgi_pe_factory_t *)bs_wine_patron_calloc(1u, sizeof(*f));
    if (!f) return E_OUTOFMEMORY;
    f->iface.lpVtbl = (IDXGIFactory7Vtbl *)(uintptr_t)&kFactory7Vtbl; f->refcount = 1; f->flags = flags;
    HRESULT hr = f->iface.lpVtbl->QueryInterface(&f->iface, riid, ppv);
    f->iface.lpVtbl->Release(&f->iface); return hr;
}
