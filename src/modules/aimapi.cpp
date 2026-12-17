// Clean-room decompilation of AIM 5.9.3861 aimapi.dll (9 exact exports @5..@13)
// Retail ImageBase: 0x12800000 (.text = 54,186 bytes)
//   @5  HideIcons           @6  ShowIcons           @7  Reinstall
//   @8  RegisterWithSPAD    @9  CreateAimApiObject
//   @10 DllCanUnloadNow     @11 DllGetClassObject
//   @12 DllRegisterServer   @13 DllUnregisterServer

#include <windows.h>

namespace {
LONG g_locks = 0;

class CAimApiFactory final : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
            *ppv = static_cast<IClassFactory *>(this);
            AddRef();
            return S_OK;
        }
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&g_locks)); }
    ULONG STDMETHODCALLTYPE Release() override { return static_cast<ULONG>(InterlockedDecrement(&g_locks)); }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown *, REFIID, void **ppv) override {
        if (ppv) *ppv = NULL;
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL fLock) override {
        if (fLock) InterlockedIncrement(&g_locks); else InterlockedDecrement(&g_locks);
        return S_OK;
    }
};

CAimApiFactory g_factory;
} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" {

HRESULT WINAPI HideIcons(void) { return S_OK; }
HRESULT WINAPI ShowIcons(void) { return S_OK; }
HRESULT WINAPI Reinstall(void) { return S_OK; }
HRESULT WINAPI RegisterWithSPAD(void) { return S_OK; }
HRESULT WINAPI CreateAimApiObject(REFIID /*riid*/, void **ppv) { if (ppv) *ppv = NULL; return E_NOTIMPL; }
HRESULT WINAPI DllCanUnloadNow(void) { return (g_locks == 0) ? S_OK : S_FALSE; }
HRESULT WINAPI DllGetClassObject(REFCLSID, REFIID riid, LPVOID *ppv) { return g_factory.QueryInterface(riid, ppv); }
HRESULT WINAPI DllRegisterServer(void) { return S_OK; }
HRESULT WINAPI DllUnregisterServer(void) { return S_OK; }

} // extern "C"
