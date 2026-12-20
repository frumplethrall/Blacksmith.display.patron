/* display.patron/wine/dxgi_pe/dxgi_pe_adapter.c — IDXGIAdapter4 COM object. */
#include "dxgi_pe_internal.h"
typedef struct dxgi_pe_adapter {
    IDXGIAdapter4 iface; LONG refcount; IDXGIFactory *parent;
    uint32_t idx; uint64_t vmem_res_local, vmem_res_nonlocal; dxgi_pe_priv_store_t priv;
} dxgi_pe_adapter_t;
static HRESULT STDMETHODCALLTYPE ad_qi(IDXGIAdapter4 *T, REFIID r, void **p) {
    if (!p) { return E_POINTER; }
    *p = NULL;
    if (dxgi_pe_guid_eq(r, &IID_IUnknown) || dxgi_pe_guid_eq(r, &IID_IDXGIObject) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIAdapter) || dxgi_pe_guid_eq(r, &IID_IDXGIAdapter1) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIAdapter2) || dxgi_pe_guid_eq(r, &IID_IDXGIAdapter3) ||
        dxgi_pe_guid_eq(r, &IID_IDXGIAdapter4)) {
        T->lpVtbl->AddRef(T); *p = T; return S_OK;
    }
    return E_NOINTERFACE;
}
static ULONG STDMETHODCALLTYPE ad_add(IDXGIAdapter4 *T) { return (ULONG)InterlockedIncrement(&((dxgi_pe_adapter_t *)T)->refcount); }
static ULONG STDMETHODCALLTYPE ad_rel(IDXGIAdapter4 *T) {
    dxgi_pe_adapter_t *a = (dxgi_pe_adapter_t *)T;
    ULONG ref = (ULONG)InterlockedDecrement(&a->refcount);
    if (ref == 0u) { dxgi_pe_priv_free(&a->priv); if (a->parent) a->parent->lpVtbl->Release(a->parent); bs_wine_patron_free(a); }
    return ref;
}
static HRESULT STDMETHODCALLTYPE ad_setp(IDXGIAdapter4 *T, REFGUID g, UINT s, const void *d) { return dxgi_pe_priv_set(&((dxgi_pe_adapter_t *)T)->priv, g, s, d); }
static HRESULT STDMETHODCALLTYPE ad_setpi(IDXGIAdapter4 *T, REFGUID g, const IUnknown *u) { return dxgi_pe_priv_set_iface(&((dxgi_pe_adapter_t *)T)->priv, g, u); }
static HRESULT STDMETHODCALLTYPE ad_getp(IDXGIAdapter4 *T, REFGUID g, UINT *s, void *d) { return dxgi_pe_priv_get(&((dxgi_pe_adapter_t *)T)->priv, g, s, d); }
static HRESULT STDMETHODCALLTYPE ad_parent(IDXGIAdapter4 *T, REFIID r, void **p) {
    dxgi_pe_adapter_t *a = (dxgi_pe_adapter_t *)T;
    if (!p) { return E_POINTER; }
    *p = NULL;
    return a->parent ? a->parent->lpVtbl->QueryInterface(a->parent, r, p) : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE ad_enum_out(IDXGIAdapter4 *T, UINT oidx, IDXGIOutput **out) {
    dxgi_pe_adapter_t *a = (dxgi_pe_adapter_t *)T;
    return dxgi_pe_output_create((IDXGIAdapter *)&a->iface, a->idx, oidx, &IID_IDXGIOutput, (void **)out);
}
static HRESULT ad_fetch(dxgi_pe_adapter_t *a, p_dxgi_adapter_desc_t *hd) {
    bs_wine_patron_zero(hd, sizeof(*hd));
    return (DxgiRpcGetAdapter(a->idx, hd, (uint32_t)sizeof(*hd)) == 0) ? S_OK : DXGI_ERROR_NOT_FOUND;
}
static HRESULT STDMETHODCALLTYPE ad_desc3(IDXGIAdapter4 *T, DXGI_ADAPTER_DESC3 *d) {
    if (!d) return E_INVALIDARG;
    p_dxgi_adapter_desc_t hd; HRESULT hr = ad_fetch((dxgi_pe_adapter_t *)T, &hd);
    if (FAILED(hr)) return hr;
    bs_wine_patron_zero(d, sizeof(*d)); dxgi_pe_utf8_to_utf16(hd.description, d->Description, 128u);
    d->VendorId = hd.vendor_id; d->DeviceId = hd.device_id; d->SubSysId = hd.subsys_id; d->Revision = hd.revision;
    d->DedicatedVideoMemory = (SIZE_T)hd.dedicated_vram; d->DedicatedSystemMemory = (SIZE_T)hd.dedicated_sys_mem;
    d->SharedSystemMemory = (SIZE_T)hd.shared_sys_mem; d->AdapterLuid.LowPart = hd.luid_low; d->AdapterLuid.HighPart = hd.luid_high;
    d->Flags = (DXGI_ADAPTER_FLAG3)hd.flags; d->GraphicsPreemptionGranularity = DXGI_GRAPHICS_PREEMPTION_PRIMITIVE_BOUNDARY;
    d->ComputePreemptionGranularity = DXGI_COMPUTE_PREEMPTION_DISPATCH_BOUNDARY; return S_OK;
}
static HRESULT ad_copy_desc(IDXGIAdapter4 *T, void *dst, size_t sz) {
    if (!dst) return E_INVALIDARG;
    DXGI_ADAPTER_DESC3 d3; HRESULT hr = ad_desc3(T, &d3);
    if (SUCCEEDED(hr)) bs_wine_patron_copy(dst, &d3, sz);
    return hr;
}
static HRESULT STDMETHODCALLTYPE ad_desc2(IDXGIAdapter4 *T, DXGI_ADAPTER_DESC2 *d) { return ad_copy_desc(T, d, sizeof(*d)); }
static HRESULT STDMETHODCALLTYPE ad_desc1(IDXGIAdapter4 *T, DXGI_ADAPTER_DESC1 *d) { return ad_copy_desc(T, d, sizeof(*d)); }
static HRESULT STDMETHODCALLTYPE ad_desc(IDXGIAdapter4 *T, DXGI_ADAPTER_DESC *d)   { return ad_copy_desc(T, d, sizeof(*d)); }
static HRESULT STDMETHODCALLTYPE ad_chk_if(IDXGIAdapter4 *T, REFGUID r, LARGE_INTEGER *ver) {
    (void)r; p_dxgi_adapter_desc_t hd;
    if (ver) {
        int ok = SUCCEEDED(ad_fetch((dxgi_pe_adapter_t *)T, &hd)) && (hd.win_driver_ver_hi || hd.win_driver_ver_lo);
        ver->HighPart = ok ? (LONG)hd.win_driver_ver_hi : 0x00200000;
        ver->LowPart  = ok ? hd.win_driver_ver_lo : 0x000F1806u;
    }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ad_reg_hcp(IDXGIAdapter4 *T, HANDLE e, DWORD *c) { (void)T; (void)e; if (c) *c = 1u; return S_OK; }
static void    STDMETHODCALLTYPE ad_unreg_hcp(IDXGIAdapter4 *T, DWORD c) { (void)T; (void)c; }
static HRESULT STDMETHODCALLTYPE ad_q_vmem(IDXGIAdapter4 *T, UINT n, DXGI_MEMORY_SEGMENT_GROUP g, DXGI_QUERY_VIDEO_MEMORY_INFO *o) {
    (void)n; if (!o) return E_INVALIDARG;
    dxgi_pe_adapter_t *a = (dxgi_pe_adapter_t *)T; p_dxgi_vmem_info_t vi; bs_wine_patron_zero(&vi, sizeof(vi));
    (void)DxgiRpcQueryVmem(a->idx, &vi, (uint32_t)sizeof(vi));
    o->Budget = vi.budget; o->CurrentUsage = vi.current_usage; o->AvailableForReservation = vi.available_for_reservation;
    o->CurrentReservation = (g == DXGI_MEMORY_SEGMENT_GROUP_LOCAL) ? a->vmem_res_local : a->vmem_res_nonlocal;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ad_set_res(IDXGIAdapter4 *T, UINT n, DXGI_MEMORY_SEGMENT_GROUP g, UINT64 res) {
    (void)n; dxgi_pe_adapter_t *a = (dxgi_pe_adapter_t *)T;
    if (g == DXGI_MEMORY_SEGMENT_GROUP_LOCAL) a->vmem_res_local = res; else a->vmem_res_nonlocal = res;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE ad_reg_vmem(IDXGIAdapter4 *T, HANDLE e, DWORD *c) { (void)T; (void)e; if (c) *c = 2u; return S_OK; }
static void    STDMETHODCALLTYPE ad_unreg_vmem(IDXGIAdapter4 *T, DWORD c) { (void)T; (void)c; }
static const IDXGIAdapter4Vtbl kAdapter4Vtbl = {
    ad_qi, ad_add, ad_rel, ad_setp, ad_setpi, ad_getp, ad_parent, ad_enum_out, ad_desc, ad_chk_if,
    ad_desc1, ad_desc2, ad_reg_hcp, ad_unreg_hcp, ad_q_vmem, ad_set_res, ad_reg_vmem, ad_unreg_vmem, ad_desc3,
};
HRESULT dxgi_pe_adapter_create(IDXGIFactory *parent, uint32_t idx, REFIID riid, void **ppv) {
    if (!ppv) { return E_POINTER; }
    *ppv = NULL;
    p_dxgi_adapter_desc_t hd; bs_wine_patron_zero(&hd, sizeof(hd));
    if (DxgiRpcGetAdapter(idx, &hd, (uint32_t)sizeof(hd)) != 0) return DXGI_ERROR_NOT_FOUND;
    dxgi_pe_adapter_t *a = (dxgi_pe_adapter_t *)bs_wine_patron_calloc(1u, sizeof(*a));
    if (!a) return E_OUTOFMEMORY;
    a->iface.lpVtbl = (IDXGIAdapter4Vtbl *)(uintptr_t)&kAdapter4Vtbl; a->refcount = 1; a->parent = parent; a->idx = idx;
    if (parent) parent->lpVtbl->AddRef(parent);
    HRESULT hr = a->iface.lpVtbl->QueryInterface(&a->iface, riid, ppv);
    a->iface.lpVtbl->Release(&a->iface); return hr;
}
