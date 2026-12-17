// Clean-room COOL (Common Object Oriented Library) & AimCoreSvcs COM DLL host
// Matches exact 4 COM exports (@1..@4) of retail AIM 5.9.3861:
//   CoolBucky.DLL   (0x40140000, PDB C:\work\cool-369\dist\Win32\release\CoolBucky.pdb)
//   CoolBos.DLL     (0x40100000, PDB C:\work\cool-369\dist\Win32\release\CoolBos.pdb)
//   CoolPeer.DLL    (0x401B0000, PDB C:\work\cool-369\dist\Win32\release\CoolPeer.pdb)
//   CoolSocket.DLL  (0x40240000, PDB C:\work\cool-369\dist\Win32\release\CoolSocket.pdb)
//   CoolHttp.DLL    (0x402C0000, PDB C:\work\cool-369\dist\Win32\release\CoolHttp.pdb)
//   CoolSos.DLL     (0x40200000, PDB C:\work\cool-369\dist\Win32\release\CoolSos.pdb)
//   AimCoreSvcs.DLL (0x12880000, TAimBartManager / TAimSessions / TAimSmileySetManager)

#include <windows.h>

namespace {
LONG g_locks = 0;

class CCoolFactory final : public IClassFactory {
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

CCoolFactory g_factory;
} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" {
HRESULT WINAPI DllCanUnloadNow(void) { return (g_locks == 0) ? S_OK : S_FALSE; }
HRESULT WINAPI DllGetClassObject(REFCLSID, REFIID riid, LPVOID *ppv) { return g_factory.QueryInterface(riid, ppv); }
HRESULT WINAPI DllRegisterServer(void) { return S_OK; }
HRESULT WINAPI DllUnregisterServer(void) { return S_OK; }
}
