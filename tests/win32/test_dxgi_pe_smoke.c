/* display.patron/tests/win32/test_dxgi_pe_smoke.c — 3-arch Win32 PE import link smoke test. */
#include <windows.h>
#include <dxgi1_6.h>
extern HRESULT WINAPI DXGIDeclareAdapterRemovalSupport(void);
int main(void) {
    IDXGIFactory7 *fac = NULL;
    (void)DXGIDeclareAdapterRemovalSupport();
    HRESULT hr = CreateDXGIFactory2(0u, &IID_IDXGIFactory7, (void **)&fac);
    if (SUCCEEDED(hr) && fac) fac->lpVtbl->Release(fac);
    return 0;
}
