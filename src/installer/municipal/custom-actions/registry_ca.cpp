#define UNICODE
#define _UNICODE

#include <windows.h>
#include <msi.h>
#include <msiquery.h>

static void Log(MSIHANDLE hInstall, const wchar_t* message)
{
    MSIHANDLE record = MsiCreateRecord(1);

    if (record) {
        MsiRecordSetStringW(record, 0, message);
        MsiProcessMessage(hInstall, INSTALLMESSAGE_INFO, record);
        MsiCloseHandle(record);
    }
}

extern "C" __declspec(dllexport)
UINT __stdcall TestRegistryCA(MSIHANDLE hInstall)
{
    Log(hInstall, L"Gmail MAPI custom action loaded successfully.");
    return ERROR_SUCCESS;
}
