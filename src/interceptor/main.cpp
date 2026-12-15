#include <windows.h>
#include "mapi_impl.h"
#include "mapi_types.h"

// Forward exports - these will be called through the .def file
extern "C" {

ULONG STDAPICALLTYPE MAPISendMail(
    LHANDLE lhSession,
    ULONG_PTR ulUIParam,
    LPMapiMessage lpMessage,
    FLAGS flFlags,
    ULONG ulReserved
) {
    return go_mapi::MapiImpl::MAPISendMailA(lhSession, ulUIParam, lpMessage, flFlags, ulReserved);
}

ULONG STDAPICALLTYPE MAPISendMailW(
    LHANDLE lhSession,
    ULONG_PTR ulUIParam,
    LPMapiMessageW lpMessage,
    FLAGS flFlags,
    ULONG ulReserved
) {
    return go_mapi::MapiImpl::MAPISendMailW(lhSession, ulUIParam, lpMessage, flFlags, ulReserved);
}

ULONG STDAPICALLTYPE MAPILogon(
    ULONG_PTR ulUIParam,
    LPSTR lpszProfileName,
    LPSTR lpszPassword,
    FLAGS flFlags,
    ULONG ulReserved,
    LPLHANDLE lphSession
) {
    return go_mapi::MapiImpl::MAPILogon(ulUIParam, lpszProfileName, lpszPassword, flFlags, ulReserved, lphSession);
}

ULONG STDAPICALLTYPE MAPILogoff(
    LHANDLE lhSession,
    ULONG_PTR ulUIParam,
    FLAGS flFlags,
    ULONG ulReserved
) {
    return go_mapi::MapiImpl::MAPILogoff(lhSession, ulUIParam, flFlags, ulReserved);
}

ULONG STDAPICALLTYPE MAPIFreeBuffer(LPVOID pv) {
    return go_mapi::MapiImpl::MAPIFreeBuffer(pv);
}

ULONG STDAPICALLTYPE MAPISendDocuments(
    ULONG_PTR ulUIParam,
    LPSTR lpszDelimChar,
    LPSTR lpszFilePaths,
    LPSTR lpszFileNames,
    ULONG ulReserved
) {
    return go_mapi::MapiImpl::MAPISendDocuments(ulUIParam, lpszDelimChar, lpszFilePaths, lpszFileNames, ulReserved);
}

// Legacy Simple MAPI clients may resolve all entry points at startup.
// These operations are not implemented; report MAPI_E_NOT_SUPPORTED (26).
// Never report success for an operation that was not performed.
ULONG STDAPICALLTYPE MAPIAddress(LHANDLE, ULONG_PTR, LPSTR, ULONG, LPSTR,
    ULONG, LPMapiRecipDesc, FLAGS, ULONG, ULONG* count, LPMapiRecipDesc* recips) {
    if (count) *count = 0;
    if (recips) *recips = nullptr;
    return 26;
}
ULONG STDAPICALLTYPE MAPIDeleteMail(LHANDLE, ULONG_PTR, LPSTR, FLAGS, ULONG) { return 26; }
ULONG STDAPICALLTYPE MAPIDetails(LHANDLE, ULONG_PTR, LPMapiRecipDesc, FLAGS, ULONG) { return 26; }
ULONG STDAPICALLTYPE MAPIFindNext(LHANDLE, ULONG_PTR, LPSTR, LPSTR, FLAGS, ULONG, LPSTR) { return 26; }
ULONG STDAPICALLTYPE MAPIReadMail(LHANDLE, ULONG_PTR, LPSTR, FLAGS, ULONG, LPMapiMessage* message) {
    if (message) *message = nullptr;
    return 26;
}
ULONG STDAPICALLTYPE MAPIResolveName(LHANDLE, ULONG_PTR, LPSTR, FLAGS, ULONG, LPMapiRecipDesc* recip) {
    if (recip) *recip = nullptr;
    return 26;
}
ULONG STDAPICALLTYPE MAPISaveMail(LHANDLE, ULONG_PTR, LPMapiMessage, FLAGS, ULONG, LPSTR) { return 26; }

}  // extern "C"

// DLL Entry Point
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH:
        // Never perform Shell32/filesystem I/O inside DllMain (loader lock).
        // Queue directories are created lazily when a MAPI entry point runs.
        DisableThreadLibraryCalls(hModule);
        break;
    case DLL_PROCESS_DETACH:
        // Cleanup on DLL unload
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        // Thread-specific initialization/cleanup
        break;
    }
    return TRUE;
}
