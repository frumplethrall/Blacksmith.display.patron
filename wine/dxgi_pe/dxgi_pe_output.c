/* display.patron/wine/dxgi_pe/dxgi_pe_output.c — IDXGIOutput6 COM object. */
#include "dxgi_pe_internal.h"

typedef struct dxgi_pe_output {
    IDXGIOutput6         iface;
    LONG                 refcount;
    IDXGIAdapter        *parent;
    uint32_t             ad_idx, out_idx;
    dxgi_pe_priv_store_t priv;
} dxgi_pe_output_t;

static HRESULT STDMETHODCALLTYPE out_qi(IDXGIOutput6 *T, REFIID r, void **p) {
    if (!p) return E_POINTER;
    *p = NULL;
    if (dxgi_pe_guid_eq(r, &IID_IUnknown) || dxgi_pe_guid_eq(r, &IID_IDXGIObject) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIOutput) || dxgi_pe_guid_eq(r, &IID_IDXGIOutput1) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIOutput2) || dxgi_pe_guid_eq(r, &IID_IDXGIOutput3) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIOutput4) || dxgi_pe_guid_eq(r, &IID_IDXGIOutput5) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIOutput6)) {
        T->lpVtbl->AddRef(T); *p = T; return S_OK;
    }
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE out_add(IDXGIOutput6 *T) { return (ULONG)InterlockedIncrement(&((dxgi_pe_output_t *)T)->refcount); }
static ULONG STDMETHODCALLTYPE out_rel(IDXGIOutput6 *T) {
    dxgi_pe_output_t *o = (dxgi_pe_output_t *)T;
    ULONG ref = (ULONG)InterlockedDecrement(&o->refcount);
    if (ref == 0u) { dxgi_pe_priv_free(&o->priv); if (o->parent) o->parent->lpVtbl->Release(o->parent); bs_wine_patron_free(o); }
    return ref;
}
static HRESULT STDMETHODCALLTYPE out_setp(IDXGIOutput6 *T, REFGUID g, UINT s, const void *d) { return dxgi_pe_priv_set(&((dxgi_pe_output_t *)T)->priv, g, s, d); }
static HRESULT STDMETHODCALLTYPE out_setpi(IDXGIOutput6 *T, REFGUID g, const IUnknown *u) { return dxgi_pe_priv_set_iface(&((dxgi_pe_output_t *)T)->priv, g, u); }
static HRESULT STDMETHODCALLTYPE out_getp(IDXGIOutput6 *T, REFGUID g, UINT *s, void *d) { return dxgi_pe_priv_get(&((dxgi_pe_output_t *)T)->priv, g, s, d); }
static HRESULT STDMETHODCALLTYPE out_parent(IDXGIOutput6 *T, REFIID r, void **p) {
    dxgi_pe_output_t *o = (dxgi_pe_output_t *)T;
    if (!p) { return E_POINTER; }
    *p = NULL;
    return o->parent ? o->parent->lpVtbl->QueryInterface(o->parent, r, p) : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE out_desc1(IDXGIOutput6 *T, DXGI_OUTPUT_DESC1 *d) {
    if (!d) return E_INVALIDARG;
    dxgi_pe_output_t *o = (dxgi_pe_output_t *)T;
    p_dxgi_output_desc_t hd; bs_wine_patron_zero(&hd, sizeof(hd));
    if (DxgiRpcGetOutput(o->ad_idx, o->out_idx, &hd, (uint32_t)sizeof(hd)) != 0) return DXGI_ERROR_NOT_FOUND;
    bs_wine_patron_zero(d, sizeof(*d));
    dxgi_pe_utf8_to_utf16(hd.device_name, d->DeviceName, 32u);
    d->DesktopCoordinates.left = hd.left; d->DesktopCoordinates.top = hd.top;
    d->DesktopCoordinates.right = hd.right; d->DesktopCoordinates.bottom = hd.bottom;
    d->AttachedToDesktop = hd.attached ? TRUE : FALSE;
    d->Rotation = DXGI_MODE_ROTATION_IDENTITY; d->Monitor = (HMONITOR)(uintptr_t)0x1u;
    d->BitsPerColor = hd.bits_per_color; d->ColorSpace = (DXGI_COLOR_SPACE_TYPE)hd.color_space;
    d->RedPrimary[0] = 0.64f; d->RedPrimary[1] = 0.33f; d->GreenPrimary[0] = 0.30f; d->GreenPrimary[1] = 0.60f;
    d->BluePrimary[0] = 0.15f; d->BluePrimary[1] = 0.06f; d->WhitePoint[0] = 0.3127f; d->WhitePoint[1] = 0.3290f;
    d->MinLuminance = hd.min_luminance; d->MaxLuminance = hd.max_luminance; d->MaxFullFrameLuminance = hd.max_full_frame_luminance;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE out_desc(IDXGIOutput6 *T, DXGI_OUTPUT_DESC *d) {
    if (!d) return E_INVALIDARG;
    DXGI_OUTPUT_DESC1 d1; HRESULT hr = out_desc1(T, &d1);
    if (FAILED(hr)) return hr;
    bs_wine_patron_zero(d, sizeof(*d));
    bs_wine_patron_copy(d->DeviceName, d1.DeviceName, sizeof(d->DeviceName));
    d->DesktopCoordinates = d1.DesktopCoordinates; d->AttachedToDesktop = d1.AttachedToDesktop;
    d->Rotation = d1.Rotation; d->Monitor = d1.Monitor;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE out_modes1(IDXGIOutput6 *T, DXGI_FORMAT fmt, UINT fl, UINT *n, DXGI_MODE_DESC1 *m) {
    (void)fl;
    if (!n) return E_INVALIDARG;
    dxgi_pe_output_t *o = (dxgi_pe_output_t *)T;
    p_dxgi_mode_desc_t hm[P_DXGI_MAX_MODES]; uint32_t cnt = 0u;
    bs_wine_patron_zero(hm, sizeof(hm));
    if (DxgiRpcEnumModes(o->ad_idx, o->out_idx, (uint32_t)fmt, hm, P_DXGI_MAX_MODES, &cnt) != 0) return DXGI_ERROR_NOT_FOUND;
    if (!m) { *n = cnt; return S_OK; }
    uint32_t cap = *n, out_n = (cnt < cap) ? cnt : cap;
    for (uint32_t i = 0u; i < out_n; i++) {
        bs_wine_patron_zero(&m[i], sizeof(m[i]));
        m[i].Width = hm[i].width; m[i].Height = hm[i].height;
        m[i].RefreshRate.Numerator = hm[i].refresh_num; m[i].RefreshRate.Denominator = hm[i].refresh_den;
        m[i].Format = (DXGI_FORMAT)hm[i].dxgi_format; m[i].ScanlineOrdering = (DXGI_MODE_SCANLINE_ORDER)hm[i].scanline_order;
    }
    *n = out_n;
    return (cap < cnt) ? DXGI_ERROR_MORE_DATA : S_OK;
}
static HRESULT STDMETHODCALLTYPE out_modes(IDXGIOutput6 *T, DXGI_FORMAT fmt, UINT fl, UINT *n, DXGI_MODE_DESC *m) {
    if (!n) return E_INVALIDARG;
    if (!m) return out_modes1(T, fmt, fl, n, NULL);
    DXGI_MODE_DESC1 tmp[P_DXGI_MAX_MODES]; UINT cap = (*n < P_DXGI_MAX_MODES) ? *n : P_DXGI_MAX_MODES;
    HRESULT hr = out_modes1(T, fmt, fl, &cap, tmp);
    for (UINT i = 0u; i < cap; i++) {
        bs_wine_patron_zero(&m[i], sizeof(m[i]));
        m[i].Width = tmp[i].Width; m[i].Height = tmp[i].Height; m[i].RefreshRate = tmp[i].RefreshRate;
        m[i].Format = tmp[i].Format; m[i].ScanlineOrdering = tmp[i].ScanlineOrdering; m[i].Scaling = tmp[i].Scaling;
    }
    *n = cap; return hr;
}
static HRESULT STDMETHODCALLTYPE out_match1(IDXGIOutput6 *T, const DXGI_MODE_DESC1 *in, DXGI_MODE_DESC1 *out, IUnknown *dev) {
    (void)dev; if (!in || !out) return E_INVALIDARG;
    DXGI_MODE_DESC1 list[P_DXGI_MAX_MODES]; UINT n = P_DXGI_MAX_MODES;
    (void)out_modes1(T, in->Format ? in->Format : DXGI_FORMAT_B8G8R8A8_UNORM, 0u, &n, list);
    if (n == 0u) return DXGI_ERROR_NOT_FOUND;
    uint32_t best = 0u; uint64_t best_d = ~0ull;
    for (uint32_t i = 0u; i < n; i++) {
        int64_t dw = (int64_t)list[i].Width - (int64_t)(in->Width ? in->Width : list[0].Width);
        int64_t dh = (int64_t)list[i].Height - (int64_t)(in->Height ? in->Height : list[0].Height);
        uint64_t d = (uint64_t)(dw * dw + dh * dh);
        if (d < best_d) { best_d = d; best = i; }
    }
    bs_wine_patron_copy(out, &list[best], sizeof(*out));
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE out_match(IDXGIOutput6 *T, const DXGI_MODE_DESC *in, DXGI_MODE_DESC *out, IUnknown *dev) {
    if (!in || !out) return E_INVALIDARG;
    DXGI_MODE_DESC1 q, r; bs_wine_patron_zero(&q, sizeof(q));
    q.Width = in->Width; q.Height = in->Height; q.RefreshRate = in->RefreshRate; q.Format = in->Format;
    HRESULT hr = out_match1(T, &q, &r, dev);
    if (SUCCEEDED(hr)) { bs_wine_patron_zero(out, sizeof(*out)); out->Width = r.Width; out->Height = r.Height; out->RefreshRate = r.RefreshRate; out->Format = r.Format; }
    return hr;
}
static HRESULT STDMETHODCALLTYPE out_vblank(IDXGIOutput6 *T) { (void)T; return S_OK; }
static HRESULT STDMETHODCALLTYPE out_own(IDXGIOutput6 *T, IUnknown *d, WINBOOL e) { (void)T; (void)d; (void)e; return S_OK; }
static void    STDMETHODCALLTYPE out_rel_own(IDXGIOutput6 *T) { (void)T; }
static HRESULT STDMETHODCALLTYPE out_gcap(IDXGIOutput6 *T, DXGI_GAMMA_CONTROL_CAPABILITIES *c) {
    (void)T; if (!c) return E_INVALIDARG; bs_wine_patron_zero(c, sizeof(*c)); c->MaxConvertedValue = 1.0f; return S_OK;
}
static HRESULT STDMETHODCALLTYPE out_setg(IDXGIOutput6 *T, const DXGI_GAMMA_CONTROL *g) { (void)T; (void)g; return S_OK; }
static HRESULT STDMETHODCALLTYPE out_getg(IDXGIOutput6 *T, DXGI_GAMMA_CONTROL *g) { (void)T; if (!g) return E_INVALIDARG; bs_wine_patron_zero(g, sizeof(*g)); return S_OK; }
static HRESULT STDMETHODCALLTYPE out_sets(IDXGIOutput6 *T, IDXGISurface *s) { (void)T; (void)s; return S_OK; }
static HRESULT STDMETHODCALLTYPE out_gets(IDXGIOutput6 *T, IDXGISurface *s) { (void)T; (void)s; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE out_stats(IDXGIOutput6 *T, DXGI_FRAME_STATISTICS *s) { (void)T; if (!s) return E_INVALIDARG; bs_wine_patron_zero(s, sizeof(*s)); return S_OK; }
static HRESULT STDMETHODCALLTYPE out_gets1(IDXGIOutput6 *T, IDXGIResource *r) { (void)T; (void)r; return E_NOTIMPL; }
static HRESULT STDMETHODCALLTYPE out_dup(IDXGIOutput6 *T, IUnknown *d, IDXGIOutputDuplication **o) { (void)T; (void)d; if (o) *o = NULL; return DXGI_ERROR_UNSUPPORTED; }
static WINBOOL STDMETHODCALLTYPE out_ovl(IDXGIOutput6 *T) { (void)T; return FALSE; }
static HRESULT STDMETHODCALLTYPE out_ovl_sup(IDXGIOutput6 *T, DXGI_FORMAT f, IUnknown *d, UINT *fl) { (void)T; (void)f; (void)d; if (fl) *fl = 0u; return S_OK; }
static HRESULT STDMETHODCALLTYPE out_ovl_cs(IDXGIOutput6 *T, DXGI_FORMAT f, DXGI_COLOR_SPACE_TYPE c, IUnknown *d, UINT *fl) { (void)T; (void)f; (void)c; (void)d; if (fl) *fl = 0u; return S_OK; }
static HRESULT STDMETHODCALLTYPE out_dup1(IDXGIOutput6 *T, IUnknown *d, UINT f, UINT n, const DXGI_FORMAT *fmts, IDXGIOutputDuplication **o) { (void)T; (void)d; (void)f; (void)n; (void)fmts; if (o) *o = NULL; return DXGI_ERROR_UNSUPPORTED; }
static HRESULT STDMETHODCALLTYPE out_hwcomp(IDXGIOutput6 *T, UINT *fl) { (void)T; if (!fl) return E_INVALIDARG; *fl = DXGI_HARDWARE_COMPOSITION_SUPPORT_FLAG_FULLSCREEN | DXGI_HARDWARE_COMPOSITION_SUPPORT_FLAG_WINDOWED; return S_OK; }

static const IDXGIOutput6Vtbl kOutput6Vtbl = {
    out_qi, out_add, out_rel, out_setp, out_setpi, out_getp, out_parent,
    out_desc, out_modes, out_match, out_vblank, out_own, out_rel_own,
    out_gcap, out_setg, out_getg, out_sets, out_gets, out_stats,
    out_modes1, out_match1, out_gets1, out_dup, out_ovl, out_ovl_sup,
    out_ovl_cs, out_dup1, out_desc1, out_hwcomp,
};

HRESULT dxgi_pe_output_create(IDXGIAdapter *parent, uint32_t ad_idx, uint32_t out_idx, REFIID riid, void **ppv) {
    if (!ppv) { return E_POINTER; }
    *ppv = NULL;
    p_dxgi_output_desc_t hd; bs_wine_patron_zero(&hd, sizeof(hd));
    if (DxgiRpcGetOutput(ad_idx, out_idx, &hd, (uint32_t)sizeof(hd)) != 0) return DXGI_ERROR_NOT_FOUND;
    dxgi_pe_output_t *o = (dxgi_pe_output_t *)bs_wine_patron_calloc(1u, sizeof(*o));
    if (!o) return E_OUTOFMEMORY;
    o->iface.lpVtbl = (IDXGIOutput6Vtbl *)(uintptr_t)&kOutput6Vtbl; o->refcount = 1;
    o->parent = parent; o->ad_idx = ad_idx; o->out_idx = out_idx;
    if (parent) parent->lpVtbl->AddRef(parent);
    HRESULT hr = o->iface.lpVtbl->QueryInterface(&o->iface, riid, ppv);
    o->iface.lpVtbl->Release(&o->iface);
    return hr;
}
