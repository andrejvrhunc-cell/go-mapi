#define UNICODE
#define _UNICODE

#include <windows.h>
#include <msi.h>
#include <msiquery.h>
#include <vector>
#include <string>
#include <objbase.h>

static constexpr wchar_t MAIL_KEY[] =
    L"SOFTWARE\\Clients\\Mail";

static constexpr wchar_t STATE_KEY[] =
    L"SOFTWARE\\ObcinaZelezniki\\GmailMapi";

struct RegistryValue {
    bool exists = false;
    DWORD type = REG_NONE;
    std::vector<BYTE> data;
};

static void Log(MSIHANDLE hInstall, const wchar_t* message)
{
    MSIHANDLE record = MsiCreateRecord(1);

    if (record) {
        MsiRecordSetStringW(record, 0, message);
        MsiProcessMessage(hInstall, INSTALLMESSAGE_INFO, record);
        MsiCloseHandle(record);
    }
}

static LONG ReadValue(
    const wchar_t* path,
    const wchar_t* name,
    RegistryValue& value)
{
    value = RegistryValue{};

    HKEY key = nullptr;

    LONG rc = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        path,
        0,
        KEY_QUERY_VALUE | KEY_WOW64_64KEY,
        &key);

    if (rc == ERROR_FILE_NOT_FOUND ||
        rc == ERROR_PATH_NOT_FOUND)
        return ERROR_SUCCESS;

    if (rc != ERROR_SUCCESS)
        return rc;

    DWORD size = 0;

    rc = RegQueryValueExW(
        key, name, nullptr,
        &value.type, nullptr, &size);

    if (rc == ERROR_FILE_NOT_FOUND) {
        RegCloseKey(key);
        return ERROR_SUCCESS;
    }

    if (rc == ERROR_SUCCESS) {
        value.data.resize(size);

        rc = RegQueryValueExW(
            key, name, nullptr,
            &value.type,
            value.data.data(),
            &size);

        if (rc == ERROR_SUCCESS) {
            value.exists = true;
            value.data.resize(size);
        }
    }

    RegCloseKey(key);
    return rc;
}

static LONG WriteValue(
    const wchar_t* path,
    const wchar_t* name,
    const RegistryValue& value)
{
    HKEY key = nullptr;
    LONG rc;

    if (!value.exists) {
        rc = RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            path, 0,
            KEY_SET_VALUE | KEY_WOW64_64KEY,
            &key);

        if (rc == ERROR_FILE_NOT_FOUND ||
            rc == ERROR_PATH_NOT_FOUND)
            return ERROR_SUCCESS;

        if (rc != ERROR_SUCCESS)
            return rc;

        rc = RegDeleteValueW(key, name);

        if (rc == ERROR_FILE_NOT_FOUND)
            rc = ERROR_SUCCESS;

    } else {
        rc = RegCreateKeyExW(
            HKEY_LOCAL_MACHINE,
            path, 0, nullptr,
            REG_OPTION_NON_VOLATILE,
            KEY_SET_VALUE | KEY_WOW64_64KEY,
            nullptr, &key, nullptr);

        if (rc != ERROR_SUCCESS)
            return rc;

        rc = RegSetValueExW(
            key, name, 0,
            value.type,
            value.data.data(),
            static_cast<DWORD>(value.data.size()));
    }

    RegCloseKey(key);
    return rc;
}

static RegistryValue StringValue(const wchar_t* text)
{
    RegistryValue value;

    value.exists = true;
    value.type = REG_SZ;

    const BYTE* start =
        reinterpret_cast<const BYTE*>(text);

    value.data.assign(
        start,
        start + (wcslen(text) + 1) * sizeof(wchar_t));

    return value;
}

static bool IsGoMapi(const RegistryValue& value)
{
    if (!value.exists || value.type != REG_SZ)
        return false;

    if (value.data.size() % sizeof(wchar_t) != 0)
        return false;

    std::wstring text;

    for (size_t i = 0;
         i < value.data.size();
         i += sizeof(wchar_t)) {

        wchar_t ch = 0;
        memcpy(&ch, value.data.data() + i, sizeof(ch));

        if (ch == 0)
            break;

        text.push_back(ch);
    }

    return _wcsicmp(text.c_str(), L"go-mapi") == 0;
}

extern "C" __declspec(dllexport)
UINT __stdcall TestRegistryCA(MSIHANDLE hInstall)
{
    RegistryValue current;

    LONG rc = ReadValue(MAIL_KEY, nullptr, current);

    if (rc != ERROR_SUCCESS) {
        Log(hInstall, L"Gmail MAPI: registry read failed.");
        return ERROR_INSTALL_FAILURE;
    }

    if (!current.exists)
        Log(hInstall, L"Gmail MAPI: no default mail client.");
    else if (IsGoMapi(current))
        Log(hInstall, L"Gmail MAPI: already default client.");
    else
        Log(hInstall, L"Gmail MAPI: another default client exists.");

    return ERROR_SUCCESS;
}

static constexpr wchar_t ORIGINAL[] = L"OriginalClient";
static constexpr wchar_t TX_MAIL[] = L"TransactionMail";
static constexpr wchar_t TX_STATE[] = L"TransactionState";

static RegistryValue Pack(const RegistryValue& value)
{
    RegistryValue packed;
    packed.exists = true;
    packed.type = REG_BINARY;

    DWORD header[2] = {
        value.exists ? 1UL : 0UL,
        value.type
    };

    const BYTE* p =
        reinterpret_cast<const BYTE*>(header);

    packed.data.assign(p, p + sizeof(header));

    packed.data.insert(
        packed.data.end(),
        value.data.begin(),
        value.data.end());

    return packed;
}

static bool Unpack(
    const RegistryValue& packed,
    RegistryValue& value)
{
    if (!packed.exists ||
        packed.type != REG_BINARY ||
        packed.data.size() < 2 * sizeof(DWORD))
        return false;

    DWORD header[2];

    memcpy(header, packed.data.data(), sizeof(header));

    if (header[0] > 1)
        return false;

    value.exists = header[0] != 0;
    value.type = header[1];

    value.data.assign(
        packed.data.begin() + sizeof(header),
        packed.data.end());

    return true;
}

static UINT Fail(MSIHANDLE h, const wchar_t* message)
{
    Log(h, message);
    return ERROR_INSTALL_FAILURE;
}


static bool TransactionPath(
    MSIHANDLE h,
    std::wstring& path)
{
    wchar_t id[64] = {};
    DWORD size = 64;

    if (MsiGetPropertyW(
            h, L"CustomActionData", id, &size)
        != ERROR_SUCCESS)
        return false;

    if (size != 38)
        return false;

    GUID guid{};

    if (FAILED(CLSIDFromString(id, &guid)))
        return false;

    wchar_t canonical[40] = {};

    if (!StringFromGUID2(guid, canonical, 40))
        return false;

    path = std::wstring(STATE_KEY)
         + L"\\Transactions\\"
         + canonical;

    return true;
}

static LONG DeleteTransaction(
    const std::wstring& path)
{
    HKEY key = nullptr;

    LONG rc = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        STATE_KEY,
        0,
        KEY_WRITE | KEY_READ | KEY_WOW64_64KEY,
        &key);

    if (rc == ERROR_FILE_NOT_FOUND ||
        rc == ERROR_PATH_NOT_FOUND)
        return ERROR_SUCCESS;

    if (rc != ERROR_SUCCESS)
        return rc;

    std::wstring relative =
        path.substr(wcslen(STATE_KEY) + 1);

    rc = RegDeleteTreeW(key, relative.c_str());

    RegCloseKey(key);

    if (rc == ERROR_FILE_NOT_FOUND ||
        rc == ERROR_PATH_NOT_FOUND)
        return ERROR_SUCCESS;

    return rc;
}

extern "C" __declspec(dllexport)
UINT __stdcall PrepareRegistry(MSIHANDLE h)
{
    GUID guid{};

    if (FAILED(CoCreateGuid(&guid)))
        return Fail(h, L"Gmail MAPI: GUID creation failed.");

    wchar_t id[40] = {};

    if (!StringFromGUID2(guid, id, 40))
        return ERROR_INSTALL_FAILURE;

    const wchar_t* actions[] = {
        L"SnapshotRegistry",
        L"ActivateRegistry",
        L"RestoreRegistry",
        L"RollbackRegistry",
        L"CommitRegistry"
    };

    for (const auto* action : actions) {
        if (MsiSetPropertyW(h, action, id)
            != ERROR_SUCCESS)
            return ERROR_INSTALL_FAILURE;
    }

    return ERROR_SUCCESS;
}


extern "C" __declspec(dllexport)
UINT __stdcall SnapshotRegistry(MSIHANDLE h)
{
    std::wstring path;

    if (!TransactionPath(h, path))
        return Fail(h, L"Gmail MAPI: invalid transaction ID.");

    RegistryValue mail, state, pending, legacyState;

    if (ReadValue(STATE_KEY, TX_MAIL, pending) != ERROR_SUCCESS ||
        ReadValue(STATE_KEY, TX_STATE, legacyState) != ERROR_SUCCESS ||
        pending.exists || legacyState.exists)
        return Fail(h, L"Gmail MAPI: unresolved legacy transaction.");

    if (ReadValue(MAIL_KEY, nullptr, mail) != ERROR_SUCCESS ||
        ReadValue(STATE_KEY, ORIGINAL, state) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: snapshot read failed.");

    if (WriteValue(path.c_str(), L"Mail", Pack(mail)) != ERROR_SUCCESS ||
        WriteValue(path.c_str(), L"State", Pack(state)) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: snapshot write failed.");

    if (WriteValue(path.c_str(), L"Ready",
                   StringValue(L"1")) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: snapshot marker failed.");

    Log(h, L"Gmail MAPI: transaction snapshot saved.");
    return ERROR_SUCCESS;
}

extern "C" __declspec(dllexport)
UINT __stdcall ActivateRegistry(MSIHANDLE h)
{
    RegistryValue current, original;

    if (ReadValue(MAIL_KEY, nullptr, current) != ERROR_SUCCESS ||
        ReadValue(STATE_KEY, ORIGINAL, original) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: activation read failed.");

    if (!original.exists) {
        if (IsGoMapi(current))
            return Fail(h, L"Gmail MAPI: unmanaged previous installation.");

        if (WriteValue(STATE_KEY, ORIGINAL, Pack(current)) != ERROR_SUCCESS)
            return Fail(h, L"Gmail MAPI: original client backup failed.");
    } else {
        RegistryValue validated;

        if (!Unpack(original, validated))
            return Fail(h, L"Gmail MAPI: invalid original client backup.");

        Log(h, L"Gmail MAPI: existing original client backup preserved.");
        return ERROR_SUCCESS;
    }

    if (WriteValue(MAIL_KEY, nullptr, StringValue(L"go-mapi")) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: activation failed.");

    Log(h, L"Gmail MAPI: default client activated.");
    return ERROR_SUCCESS;
}

extern "C" __declspec(dllexport)
UINT __stdcall RestoreRegistry(MSIHANDLE h)
{
    RegistryValue current, packed, original;

    if (ReadValue(MAIL_KEY, nullptr, current) != ERROR_SUCCESS ||
        ReadValue(STATE_KEY, ORIGINAL, packed) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: restore read failed.");

    if (!Unpack(packed, original))
        return Fail(h, L"Gmail MAPI: missing or invalid original backup.");

    if (IsGoMapi(current)) {
        if (WriteValue(MAIL_KEY, nullptr, original) != ERROR_SUCCESS)
            return Fail(h, L"Gmail MAPI: original client restore failed.");

        Log(h, L"Gmail MAPI: original client restored.");
    } else {
        Log(h, L"Gmail MAPI: current client preserved.");
    }

    if (WriteValue(STATE_KEY, ORIGINAL, RegistryValue{}) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: backup removal failed.");

    return ERROR_SUCCESS;
}


extern "C" __declspec(dllexport)
UINT __stdcall RollbackRegistry(MSIHANDLE h)
{
    std::wstring path;

    if (!TransactionPath(h, path))
        return ERROR_INSTALL_FAILURE;

    RegistryValue ready, mail, state, oldMail, oldState;

    if (ReadValue(path.c_str(), L"Ready", ready) != ERROR_SUCCESS)
        return ERROR_INSTALL_FAILURE;

    if (!ready.exists) {
        return DeleteTransaction(path) == ERROR_SUCCESS
            ? ERROR_SUCCESS : ERROR_INSTALL_FAILURE;
    }

    if (ReadValue(path.c_str(), L"Mail", mail) != ERROR_SUCCESS ||
        ReadValue(path.c_str(), L"State", state) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: rollback read failed.");

    if (!Unpack(mail, oldMail) || !Unpack(state, oldState))
        return Fail(h, L"Gmail MAPI: invalid rollback snapshot.");

    if (WriteValue(MAIL_KEY, nullptr, oldMail) != ERROR_SUCCESS ||
        WriteValue(STATE_KEY, ORIGINAL, oldState) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: rollback restore failed.");

    if (DeleteTransaction(path) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: rollback cleanup failed.");

    Log(h, L"Gmail MAPI: rollback completed.");
    return ERROR_SUCCESS;
}

extern "C" __declspec(dllexport)
UINT __stdcall CommitRegistry(MSIHANDLE h)
{
    std::wstring path;

    if (!TransactionPath(h, path))
        return ERROR_INSTALL_FAILURE;

    if (DeleteTransaction(path) != ERROR_SUCCESS)
        return Fail(h, L"Gmail MAPI: transaction cleanup failed.");

    Log(h, L"Gmail MAPI: transaction committed.");
    return ERROR_SUCCESS;
}
