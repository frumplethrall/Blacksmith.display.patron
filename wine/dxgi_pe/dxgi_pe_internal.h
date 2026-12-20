/* display.patron/wine/dxgi_pe/dxgi_pe_internal.h — Renderer-agnostic DXGI 1.6 PE COM internals. */
#ifndef DXGI_PE_INTERNAL_H
#define DXGI_PE_INTERNAL_H

#ifndef COBJMACROS
#define COBJMACROS
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dxgi1_6.h>
#include <stddef.h>
#include <stdint.h>

#include "bs_abi_patron_services.h"
#include "bs_wine_patron_bridge.h"

/* Generated internal RPC stubs (build/gen/dxgi_wine_pe_int.c). */
int32_t DxgiRpcGetAdapter(uint32_t idx, void *out_desc, uint32_t out_cap);
int32_t DxgiRpcQueryVmem(uint32_t idx, void *out_info, uint32_t out_cap);
int32_t DxgiRpcGetOutput(uint32_t ad_idx, uint32_t out_idx, void *out_desc, uint32_t out_cap);
int32_t DxgiRpcEnumModes(uint32_t ad_idx, uint32_t out_idx, uint32_t dxgi_fmt,
                         void *out_modes, uint32_t max_modes, uint32_t *out_count);
int32_t DxgiRpcScCreate(const void *desc, uint32_t desc_bytes, uint32_t *out_sc_id);
int32_t DxgiRpcScDestroy(uint32_t sc_id);
int32_t DxgiRpcScResize(uint32_t sc_id, uint32_t width, uint32_t height,
                        uint32_t buf_count, uint32_t dxgi_fmt);
int32_t DxgiRpcScPresent(uint32_t sc_id, uint32_t sync_interval, uint32_t flags);
int32_t DxgiRpcScGetIndex(uint32_t sc_id, uint32_t *out_idx);
int32_t DxgiRpcScGetStats(uint32_t sc_id, void *out_stats, uint32_t out_cap);
int32_t DxgiRpcScSetColorSpace(uint32_t sc_id, uint32_t dxgi_cs);
int32_t DxgiRpcScCheckColorSpace(uint32_t sc_id, uint32_t dxgi_cs, uint32_t *out_support);

/* Standard Wine/Blacksmith COM swapchain factory interface implemented by D3D10/11/12 devices/queues. */
typedef struct bs_wine_dxgi_sc_factory bs_wine_dxgi_sc_factory_t;
typedef struct bs_wine_dxgi_sc_factory_vtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(bs_wine_dxgi_sc_factory_t *This, REFIID riid, void **ppv);
    ULONG   (STDMETHODCALLTYPE *AddRef)(bs_wine_dxgi_sc_factory_t *This);
    ULONG   (STDMETHODCALLTYPE *Release)(bs_wine_dxgi_sc_factory_t *This);
    HRESULT (STDMETHODCALLTYPE *create_swapchain)(bs_wine_dxgi_sc_factory_t *This,
                                                  IDXGIFactory *factory, HWND window,
                                                  const DXGI_SWAP_CHAIN_DESC1 *desc,
                                                  const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fs_desc,
                                                  IDXGIOutput *output, IDXGISwapChain1 **out_sc);
} bs_wine_dxgi_sc_factory_vtbl_t;

struct bs_wine_dxgi_sc_factory { const bs_wine_dxgi_sc_factory_vtbl_t *lpVtbl; };

#define DXGI_PE_PRIV_MAX 8u
typedef struct dxgi_pe_priv_entry {
    GUID      guid;
    uint32_t  size;
    uint32_t  is_iface;
    void     *data;
} dxgi_pe_priv_entry_t;

typedef struct dxgi_pe_priv_store {
    dxgi_pe_priv_entry_t items[DXGI_PE_PRIV_MAX];
} dxgi_pe_priv_store_t;

int     dxgi_pe_guid_eq(const GUID *a, const GUID *b);
void    dxgi_pe_utf8_to_utf16(const char *src, WCHAR *dst, size_t dst_chars);
void    dxgi_pe_priv_free(dxgi_pe_priv_store_t *st);
HRESULT dxgi_pe_priv_set(dxgi_pe_priv_store_t *st, REFGUID g, UINT sz, const void *data);
HRESULT dxgi_pe_priv_set_iface(dxgi_pe_priv_store_t *st, REFGUID g, const IUnknown *iface);
HRESULT dxgi_pe_priv_get(const dxgi_pe_priv_store_t *st, REFGUID g, UINT *sz, void *data);

extern const GUID kDxgiIID_IWineDXGISwapChainFactory;

HRESULT dxgi_pe_factory_create(UINT flags, REFIID riid, void **ppv);
HRESULT dxgi_pe_adapter_create(IDXGIFactory *parent, uint32_t idx, REFIID riid, void **ppv);
HRESULT dxgi_pe_output_create(IDXGIAdapter *parent, uint32_t ad_idx, uint32_t out_idx,
                              REFIID riid, void **ppv);
HRESULT dxgi_pe_swapchain_create(IDXGIFactory *factory, IUnknown *device, HWND hwnd,
                                 const DXGI_SWAP_CHAIN_DESC1 *desc1,
                                 const DXGI_SWAP_CHAIN_FULLSCREEN_DESC *fs_desc,
                                 IDXGISwapChain1 **out_sc);

#endif /* DXGI_PE_INTERNAL_H */
