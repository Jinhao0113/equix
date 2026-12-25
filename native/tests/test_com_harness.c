#include "equix_guids.h"
#include <stdio.h>
#include <stdlib.h>

typedef HRESULT (STDAPICALLTYPE *PFN_Reg)(void);

typedef struct IRibbonExtLiteVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppv);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG   (STDMETHODCALLTYPE *Release)(void *This);
    HRESULT (STDMETHODCALLTYPE *GetTypeInfoCount)(void *This, UINT *pctinfo);
    HRESULT (STDMETHODCALLTYPE *GetTypeInfo)(void *This, UINT iTInfo, LCID lcid, ITypeInfo **ppTInfo);
    HRESULT (STDMETHODCALLTYPE *GetIDsOfNames)(void *This, REFIID riid, LPOLESTR *rgszNames, UINT cNames, LCID lcid, DISPID *rgDispId);
    HRESULT (STDMETHODCALLTYPE *Invoke)(void *This, DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags, DISPPARAMS *pDispParams, VARIANT *pVarResult, EXCEPINFO *pExcepInfo, UINT *puArgErr);
    HRESULT (STDMETHODCALLTYPE *GetCustomUI)(void *This, BSTR RibbonID, BSTR *RibbonXml);
} IRibbonExtLiteVtbl;

typedef struct IRibbonExtLite {
    const IRibbonExtLiteVtbl *lpVtbl;
} IRibbonExtLite;

static int fail(const char *msg, HRESULT hr) {
    fprintf(stderr, "FAIL: %s (hr=0x%08lX)\n", msg, (unsigned long)hr);
    return 1;
}

static int check_reg_exists(const wchar_t *subkey) {
    HKEY hk = NULL;
    LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, subkey, 0, KEY_READ, &hk);
    if (rc == ERROR_SUCCESS) {
        RegCloseKey(hk);
        return 1;
    }
    return 0;
}

int wmain(int argc, wchar_t **argv) {
    const wchar_t *dllPath = (argc > 1) ? argv[1] : L"Equix.dll";
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return fail("CoInitializeEx", hr);

    HMODULE hDll = LoadLibraryW(dllPath);
    if (!hDll) {
        fprintf(stderr, "FAIL: LoadLibraryW(%ls) err=%lu\n", dllPath, GetLastError());
        return 1;
    }
    printf("PASS: LoadLibraryW succeeded\n");

    PFN_Reg pfnReg = (PFN_Reg)(void *)GetProcAddress(hDll, "DllRegisterServer");
    PFN_Reg pfnUnreg = (PFN_Reg)(void *)GetProcAddress(hDll, "DllUnregisterServer");
    if (!pfnReg || !pfnUnreg) return fail("GetProcAddress(DllRegisterServer/UnregisterServer)", E_FAIL);

    hr = pfnReg();
    if (FAILED(hr)) return fail("DllRegisterServer", hr);
    if (!check_reg_exists(L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W) ||
        !check_reg_exists(L"Software\\Microsoft\\Office\\Word\\Addins\\" EQUIX_PROGID_W) ||
        !check_reg_exists(L"Software\\Microsoft\\Office\\PowerPoint\\Addins\\" EQUIX_PROGID_W)) {
        return fail("Registry keys missing after DllRegisterServer", E_FAIL);
    }
    printf("PASS: DllRegisterServer + HKCU keys verified\n");

    IUnknown *unk1 = NULL;
    hr = CoCreateInstance(&CLSID_EquixConnect, NULL, CLSCTX_INPROC_SERVER, &IID_IUnknown, (void **)&unk1);
    if (FAILED(hr) || !unk1) return fail("CoCreateInstance(IID_IUnknown)", hr);

    IDispatch *extDisp = NULL;
    hr = IUnknown_QueryInterface(unk1, &IID_IDTExtensibility2, (void **)&extDisp);
    if (FAILED(hr) || !extDisp) return fail("QI(IID_IDTExtensibility2)", hr);

    IRibbonExtLite *ribbon = NULL;
    hr = IUnknown_QueryInterface(unk1, &IID_IRibbonExtensibility, (void **)&ribbon);
    if (FAILED(hr) || !ribbon) return fail("QI(IID_IRibbonExtensibility)", hr);

    /* COM identity check: QI(IUnknown) from secondary interface must equal unk1 */
    IUnknown *unk2 = NULL;
    hr = ribbon->lpVtbl->QueryInterface(ribbon, &IID_IUnknown, (void **)&unk2);
    if (FAILED(hr) || unk2 != unk1) {
        return fail("COM identity check failed (unk2 != unk1)", E_FAIL);
    }
    IUnknown_Release(unk2);
    printf("PASS: CoCreateInstance + dual-vtable COM identity verified\n");

    /* GetCustomUI for Word & PowerPoint */
    BSTR wordId = SysAllocString(L"Microsoft.Word.Document");
    BSTR wordXml = NULL;
    hr = ribbon->lpVtbl->GetCustomUI(ribbon, wordId, &wordXml);
    SysFreeString(wordId);
    if (FAILED(hr) || !wordXml || !wcsstr(wordXml, L"EquixWordTab")) {
        return fail("GetCustomUI(Word)", hr);
    }
    SysFreeString(wordXml);

    BSTR pptId = SysAllocString(L"Microsoft.PowerPoint.Presentation");
    BSTR pptXml = NULL;
    hr = ribbon->lpVtbl->GetCustomUI(ribbon, pptId, &pptXml);
    SysFreeString(pptId);
    if (FAILED(hr) || !pptXml || !wcsstr(pptXml, L"EquixPptTab")) {
        return fail("GetCustomUI(PowerPoint)", hr);
    }
    SysFreeString(pptXml);
    printf("PASS: GetCustomUI(Word & PowerPoint) verified\n");

    /* IDispatch::GetIDsOfNames */
    const wchar_t *names[] = {
        L"OnInsertInline", L"OnToggleTeX", L"OnConvertAllMathType", L"OnPptInsertEquation"
    };
    for (int i = 0; i < 4; i++) {
        LPOLESTR s = (LPOLESTR)names[i];
        DISPID id = DISPID_UNKNOWN;
        hr = IDispatch_GetIDsOfNames(extDisp, &IID_NULL, &s, 1, LOCALE_USER_DEFAULT, &id);
        if (FAILED(hr) || id == DISPID_UNKNOWN) return fail("GetIDsOfNames", hr);
    }
    printf("PASS: IDispatch::GetIDsOfNames verified\n");

    ribbon->lpVtbl->Release(ribbon);
    IDispatch_Release(extDisp);
    IUnknown_Release(unk1);

    hr = pfnUnreg();
    if (FAILED(hr)) return fail("DllUnregisterServer", hr);
    if (check_reg_exists(L"Software\\Classes\\CLSID\\" EQUIX_CLSID_W) ||
        check_reg_exists(L"Software\\Microsoft\\Office\\Word\\Addins\\" EQUIX_PROGID_W) ||
        check_reg_exists(L"Software\\Microsoft\\Office\\PowerPoint\\Addins\\" EQUIX_PROGID_W)) {
        return fail("Registry keys remained after DllUnregisterServer", E_FAIL);
    }
    printf("PASS: DllUnregisterServer + cleanup verified\n");

    FreeLibrary(hDll);
    CoUninitialize();
    printf("ALL WINE COM HARNESS CHECKS PASSED\n");
    return 0;
}
