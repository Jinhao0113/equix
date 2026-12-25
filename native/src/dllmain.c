#include "equix.h"
#include <shlwapi.h>
#include <stdio.h>

BOOL WINAPI DllMain(HINSTANCE hInst, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_hInstance = hInst;
        DisableThreadLibraryCalls(hInst);
    } else if (reason == DLL_PROCESS_DETACH) {
        equix_word_remove_hotkeys();
    }
    return TRUE;
}

STDAPI DllCanUnloadNow(void) {
    return (g_dllRefCount == 0) ? S_OK : S_FALSE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID *ppv) {
    if (!ppv) return E_POINTER;
    *ppv = NULL;
    if (!IsEqualCLSID(rclsid, &CLSID_EquixConnect)) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    return equix_create_class_factory(riid, ppv);
}

static HRESULT set_reg_sz(HKEY root, const wchar_t *subkey, const wchar_t *valName, const wchar_t *data) {
    HKEY hk = NULL;
    LONG rc = RegCreateKeyExW(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                              KEY_WRITE, NULL, &hk, NULL);
    if (rc != ERROR_SUCCESS) return HRESULT_FROM_WIN32(rc);
    DWORD bytes = (DWORD)((wcslen(data) + 1) * sizeof(wchar_t));
    rc = RegSetValueExW(hk, valName, 0, REG_SZ, (const BYTE *)data, bytes);
    RegCloseKey(hk);
    return (rc == ERROR_SUCCESS) ? S_OK : HRESULT_FROM_WIN32(rc);
}

static HRESULT set_reg_dword(HKEY root, const wchar_t *subkey, const wchar_t *valName, DWORD data) {
    HKEY hk = NULL;
    LONG rc = RegCreateKeyExW(root, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                              KEY_WRITE, NULL, &hk, NULL);
    if (rc != ERROR_SUCCESS) return HRESULT_FROM_WIN32(rc);
    rc = RegSetValueExW(hk, valName, 0, REG_DWORD, (const BYTE *)&data, sizeof(data));
    RegCloseKey(hk);
    return (rc == ERROR_SUCCESS) ? S_OK : HRESULT_FROM_WIN32(rc);
}

static HRESULT register_classes_under(HKEY root, const wchar_t *dllPath) {
    HRESULT hr;
    /* ProgID */
    hr = set_reg_sz(root, L"Software\\Classes\\" EQUIX_PROGID_W, NULL, EQUIX_FRIENDLY_NAME_W);
    if (FAILED(hr)) return hr;
    hr = set_reg_sz(root, L"Software\\Classes\\" EQUIX_PROGID_W L"\\CLSID", NULL, EQUIX_CLSID_W);
    if (FAILED(hr)) return hr;

    /* CLSID */
    hr = set_reg_sz(root, L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W, NULL, EQUIX_FRIENDLY_NAME_W);
    if (FAILED(hr)) return hr;
    hr = set_reg_sz(root, L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W L"\\InprocServer32", NULL, dllPath);
    if (FAILED(hr)) return hr;
    hr = set_reg_sz(root, L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W L"\\InprocServer32", L"ThreadingModel", L"Apartment");
    if (FAILED(hr)) return hr;
    hr = set_reg_sz(root, L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W L"\\ProgID", NULL, EQUIX_PROGID_W);
    if (FAILED(hr)) return hr;
    hr = set_reg_sz(root, L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W L"\\Programmable", NULL, L"");
    if (FAILED(hr)) return hr;
    return S_OK;
}

static void delete_classes_under(HKEY root) {
    SHDeleteKeyW(root, L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W);
    SHDeleteKeyW(root, L"Software\\Classes\\" EQUIX_PROGID_W);
}

STDAPI DllRegisterServer(void) {
    wchar_t dllPath[MAX_PATH];
    if (GetModuleFileNameW(g_hInstance, dllPath, MAX_PATH) == 0) {
        return HRESULT_FROM_WIN32(GetLastError());
    }

    /* Required: per-user HKCU registration (zero-admin on native Windows) */
    HRESULT hr = register_classes_under(HKEY_CURRENT_USER, dllPath);
    if (FAILED(hr)) return hr;

    /* Best-effort: HKLM\Software\Classes (needed by Wine combase.dll which ignores HKCU CLSIDs;
       gracefully ignored if non-admin on native Windows returns E_ACCESSDENIED). */
    HRESULT hklmHr = register_classes_under(HKEY_LOCAL_MACHINE, dllPath);
    if (FAILED(hklmHr)) {
        equix_log("HKLM\\Software\\Classes registration skipped (hr=0x%08lX)", (unsigned long)hklmHr);
    }

    /* Word Add-in */
    const wchar_t *wordKey = L"Software\\Microsoft\\Office\\Word\\Addins\\" EQUIX_PROGID_W;
    set_reg_sz(HKEY_CURRENT_USER, wordKey, L"FriendlyName", EQUIX_FRIENDLY_NAME_W);
    set_reg_sz(HKEY_CURRENT_USER, wordKey, L"Description", EQUIX_DESCRIPTION_W);
    set_reg_dword(HKEY_CURRENT_USER, wordKey, L"LoadBehavior", 3);
    set_reg_dword(HKEY_CURRENT_USER, wordKey, L"CommandLineSafe", 0);

    /* PowerPoint Add-in */
    const wchar_t *pptKey = L"Software\\Microsoft\\Office\\PowerPoint\\Addins\\" EQUIX_PROGID_W;
    set_reg_sz(HKEY_CURRENT_USER, pptKey, L"FriendlyName", EQUIX_FRIENDLY_NAME_W);
    set_reg_sz(HKEY_CURRENT_USER, pptKey, L"Description", EQUIX_DESCRIPTION_W);
    set_reg_dword(HKEY_CURRENT_USER, pptKey, L"LoadBehavior", 3);
    set_reg_dword(HKEY_CURRENT_USER, pptKey, L"CommandLineSafe", 0);

    equix_log("DllRegisterServer succeeded: %ls", dllPath);
    return S_OK;
}

STDAPI DllUnregisterServer(void) {
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Office\\Word\\Addins\\" EQUIX_PROGID_W);
    SHDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Office\\PowerPoint\\Addins\\" EQUIX_PROGID_W);
    delete_classes_under(HKEY_CURRENT_USER);
    delete_classes_under(HKEY_LOCAL_MACHINE);
    equix_log("DllUnregisterServer succeeded");
    return S_OK;
}
