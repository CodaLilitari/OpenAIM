// Clean-room decompilation of AIM 5.9.3861 proto.ocm
// Retail ImageBase: 0x11080000 (.text = 21,794 bytes, 12 exact exports)
// Bridges AIM's OCM plugin bus to OpenAIM's clean-room OSCAR session & BUCP MD5 hash.

#include <winsock2.h>
#include <windows.h>

#include <cstring>
#include <string>

#include "md5.h"
#include "oscar_session.h"

namespace {
bool g_open = false;
bool g_online = false;
std::string g_screenName = "Vespera";
HINSTANCE g_hookInst = NULL;
openaim::oscar::OscarSession g_session;
} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) DisableThreadLibraryCalls(hinst);
    return TRUE;
}

extern "C" {

int WINAPI OCMClose(void) {
    g_session.disconnect();
    g_online = false;
    g_open = false;
    return 0;
}

int WINAPI OCMOpen(void * /*pContext*/) {
    g_open = true;
    return 0;
}

int WINAPI ProtoGetHashedPassWord(const char *authKey, const char *password, unsigned char *out16) {
    if (!authKey || !password || !out16) return -1;
    auto h = openaim::crypto::oscar_bucp_md5_hash(authKey, password, true);
    std::memcpy(out16, h.data(), 16);
    return 0;
}

void *WINAPI ProtoGetSession(void) {
    return &g_session;
}

const char *WINAPI ProtoGetUserScreenName(void) {
    return g_screenName.c_str();
}

BOOL WINAPI ProtoIsSessionOnline(void) {
    return (g_online || g_session.is_connected()) ? TRUE : FALSE;
}

int WINAPI ProtoReqSignoff(void) {
    g_session.disconnect();
    g_online = false;
    return 0;
}

int WINAPI ProtoReqSignon(const char *screenName, const char * /*password*/) {
    if (screenName && screenName[0]) g_screenName = screenName;
    g_online = true;
    return 0;
}

int WINAPI ProtoUser2NickWInfo(const void * /*pUser*/, void * /*pOut*/) { return 0; }
int WINAPI ProtoUserInfo2NickInfo(const void * /*pInfo*/, void * /*pOut*/) { return 0; }
void WINAPI SetHookInstance(HINSTANCE hInst) { g_hookInst = hInst; }
void WINAPI UnsetHookInstance(void) { g_hookInst = NULL; }

} // extern "C"
