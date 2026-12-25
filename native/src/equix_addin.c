#include "equix.h"
#include <stdlib.h>
#include <string.h>

/* Custom C vtables for IDTExtensibility2 and IRibbonExtensibility (both inherit IDispatch) */

typedef struct IDTExtensibility2Vtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppv);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG   (STDMETHODCALLTYPE *Release)(void *This);
    HRESULT (STDMETHODCALLTYPE *GetTypeInfoCount)(void *This, UINT *pctinfo);
    HRESULT (STDMETHODCALLTYPE *GetTypeInfo)(void *This, UINT iTInfo, LCID lcid, ITypeInfo **ppTInfo);
    HRESULT (STDMETHODCALLTYPE *GetIDsOfNames)(void *This, REFIID riid, LPOLESTR *rgszNames, UINT cNames, LCID lcid, DISPID *rgDispId);
    HRESULT (STDMETHODCALLTYPE *Invoke)(void *This, DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags, DISPPARAMS *pDispParams, VARIANT *pVarResult, EXCEPINFO *pExcepInfo, UINT *puArgErr);
    HRESULT (STDMETHODCALLTYPE *OnConnection)(void *This, IDispatch *Application, LONG ConnectMode, IDispatch *AddInInst, SAFEARRAY **custom);
    HRESULT (STDMETHODCALLTYPE *OnDisconnection)(void *This, LONG RemoveMode, SAFEARRAY **custom);
    HRESULT (STDMETHODCALLTYPE *OnAddInsUpdate)(void *This, SAFEARRAY **custom);
    HRESULT (STDMETHODCALLTYPE *OnStartupComplete)(void *This, SAFEARRAY **custom);
    HRESULT (STDMETHODCALLTYPE *OnBeginShutdown)(void *This, SAFEARRAY **custom);
} IDTExtensibility2Vtbl;

typedef struct IRibbonExtensibilityVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *This, REFIID riid, void **ppv);
    ULONG   (STDMETHODCALLTYPE *AddRef)(void *This);
    ULONG   (STDMETHODCALLTYPE *Release)(void *This);
    HRESULT (STDMETHODCALLTYPE *GetTypeInfoCount)(void *This, UINT *pctinfo);
    HRESULT (STDMETHODCALLTYPE *GetTypeInfo)(void *This, UINT iTInfo, LCID lcid, ITypeInfo **ppTInfo);
    HRESULT (STDMETHODCALLTYPE *GetIDsOfNames)(void *This, REFIID riid, LPOLESTR *rgszNames, UINT cNames, LCID lcid, DISPID *rgDispId);
    HRESULT (STDMETHODCALLTYPE *Invoke)(void *This, DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags, DISPPARAMS *pDispParams, VARIANT *pVarResult, EXCEPINFO *pExcepInfo, UINT *puArgErr);
    HRESULT (STDMETHODCALLTYPE *GetCustomUI)(void *This, BSTR RibbonID, BSTR *RibbonXml);
} IRibbonExtensibilityVtbl;

typedef struct EquixAddin {
    const IDTExtensibility2Vtbl *lpVtblExt;
    const IRibbonExtensibilityVtbl *lpVtblRibbon;
    LONG refs;
} EquixAddin;

#define ADDIN_FROM_RIBBON(ptr) \
    ((EquixAddin *)((char *)(ptr) - offsetof(EquixAddin, lpVtblRibbon)))

static HRESULT addin_qi_common(EquixAddin *self, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (IsEqualIID(riid, &IID_IUnknown) ||
        IsEqualIID(riid, &IID_IDispatch) ||
        IsEqualIID(riid, &IID_IDTExtensibility2)) {
        *ppv = &self->lpVtblExt;
        InterlockedIncrement(&self->refs);
        return S_OK;
    }
    if (IsEqualIID(riid, &IID_IRibbonExtensibility)) {
        *ppv = &self->lpVtblRibbon;
        InterlockedIncrement(&self->refs);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG addin_addref_common(EquixAddin *self) {
    return (ULONG)InterlockedIncrement(&self->refs);
}

static ULONG addin_release_common(EquixAddin *self) {
    ULONG r = (ULONG)InterlockedDecrement(&self->refs);
    if (r == 0) {
        free(self);
        InterlockedDecrement(&g_dllRefCount);
    }
    return r;
}

/* Primary vtable (IDTExtensibility2 / IDispatch / IUnknown) */
static HRESULT STDMETHODCALLTYPE ext_qi(void *This, REFIID riid, void **ppv) {
    return addin_qi_common((EquixAddin *)This, riid, ppv);
}

static ULONG STDMETHODCALLTYPE ext_addref(void *This) {
    return addin_addref_common((EquixAddin *)This);
}

static ULONG STDMETHODCALLTYPE ext_release(void *This) {
    return addin_release_common((EquixAddin *)This);
}

static HRESULT STDMETHODCALLTYPE ext_get_type_info_count(void *This, UINT *pctinfo) {
    (void)This;
    if (!pctinfo) return E_POINTER;
    *pctinfo = 0;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ext_get_type_info(void *This, UINT iTInfo, LCID lcid, ITypeInfo **ppTInfo) {
    (void)This; (void)iTInfo; (void)lcid;
    if (ppTInfo) *ppTInfo = NULL;
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE ext_get_ids_of_names(
    void *This, REFIID riid, LPOLESTR *rgszNames, UINT cNames, LCID lcid, DISPID *rgDispId)
{
    (void)This; (void)riid; (void)lcid;
    if (cNames == 0 || !rgszNames || !rgDispId) return E_INVALIDARG;
    HRESULT hr = S_OK;
    for (UINT i = 0; i < cNames; i++) {
        if (FAILED(equix_ribbon_get_dispids(rgszNames[i], &rgDispId[i]))) {
            rgDispId[i] = DISPID_UNKNOWN;
            hr = DISP_E_UNKNOWNNAME;
        }
    }
    return hr;
}

static HRESULT STDMETHODCALLTYPE ext_invoke(
    void *This, DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
    DISPPARAMS *pDispParams, VARIANT *pVarResult, EXCEPINFO *pExcepInfo, UINT *puArgErr)
{
    (void)This; (void)riid; (void)lcid; (void)pExcepInfo; (void)puArgErr;
    return equix_ribbon_invoke(dispIdMember, wFlags, pDispParams, pVarResult);
}

static HRESULT STDMETHODCALLTYPE ext_on_connection(
    void *This, IDispatch *Application, LONG ConnectMode, IDispatch *AddInInst, SAFEARRAY **custom)
{
    (void)This; (void)ConnectMode; (void)AddInInst; (void)custom;
    if (g_equix.app) {
        IDispatch_Release(g_equix.app);
        g_equix.app = NULL;
    }
    g_equix.app = Application;
    if (g_equix.app) IDispatch_AddRef(g_equix.app);

    char *name = equix_disp_get_utf8(Application, L"Name");
    if (name && strstr(name, "PowerPoint")) {
        g_equix.host = EQUIX_HOST_POWERPOINT;
    } else if (name && strstr(name, "Word")) {
        g_equix.host = EQUIX_HOST_WORD;
    } else {
        g_equix.host = EQUIX_HOST_UNKNOWN;
    }
    equix_log("OnConnection: host='%s' (%d)", name ? name : "?", (int)g_equix.host);
    free(name);
    g_equix.isChinese = equix_detect_chinese_ui();
    g_equix.hostHwnd = GetForegroundWindow();
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ext_on_disconnection(void *This, LONG RemoveMode, SAFEARRAY **custom) {
    (void)This; (void)RemoveMode; (void)custom;
    equix_log("OnDisconnection");
    equix_word_remove_hotkeys();
    equix_webview_shutdown();
    if (g_equix.app) {
        IDispatch_Release(g_equix.app);
        g_equix.app = NULL;
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ext_on_addins_update(void *This, SAFEARRAY **custom) {
    (void)This; (void)custom;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ext_on_startup_complete(void *This, SAFEARRAY **custom) {
    (void)This; (void)custom;
    g_equix.hostHwnd = GetForegroundWindow();
    if (g_equix.host == EQUIX_HOST_WORD || g_equix.host == EQUIX_HOST_POWERPOINT) {
        equix_word_install_hotkeys();
    }
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE ext_on_begin_shutdown(void *This, SAFEARRAY **custom) {
    (void)This; (void)custom;
    equix_word_remove_hotkeys();
    equix_webview_shutdown();
    return S_OK;
}

static const IDTExtensibility2Vtbl g_extVtbl = {
    ext_qi, ext_addref, ext_release,
    ext_get_type_info_count, ext_get_type_info, ext_get_ids_of_names, ext_invoke,
    ext_on_connection, ext_on_disconnection, ext_on_addins_update,
    ext_on_startup_complete, ext_on_begin_shutdown
};

/* Secondary vtable (IRibbonExtensibility) with CONTAINING_RECORD pointer adjustment */
static HRESULT STDMETHODCALLTYPE rib_qi(void *This, REFIID riid, void **ppv) {
    return addin_qi_common(ADDIN_FROM_RIBBON(This), riid, ppv);
}

static ULONG STDMETHODCALLTYPE rib_addref(void *This) {
    return addin_addref_common(ADDIN_FROM_RIBBON(This));
}

static ULONG STDMETHODCALLTYPE rib_release(void *This) {
    return addin_release_common(ADDIN_FROM_RIBBON(This));
}

static HRESULT STDMETHODCALLTYPE rib_get_type_info_count(void *This, UINT *pctinfo) {
    return ext_get_type_info_count(ADDIN_FROM_RIBBON(This), pctinfo);
}

static HRESULT STDMETHODCALLTYPE rib_get_type_info(void *This, UINT iTInfo, LCID lcid, ITypeInfo **ppTInfo) {
    return ext_get_type_info(ADDIN_FROM_RIBBON(This), iTInfo, lcid, ppTInfo);
}

static HRESULT STDMETHODCALLTYPE rib_get_ids_of_names(
    void *This, REFIID riid, LPOLESTR *rgszNames, UINT cNames, LCID lcid, DISPID *rgDispId)
{
    return ext_get_ids_of_names(ADDIN_FROM_RIBBON(This), riid, rgszNames, cNames, lcid, rgDispId);
}

static HRESULT STDMETHODCALLTYPE rib_invoke(
    void *This, DISPID dispIdMember, REFIID riid, LCID lcid, WORD wFlags,
    DISPPARAMS *pDispParams, VARIANT *pVarResult, EXCEPINFO *pExcepInfo, UINT *puArgErr)
{
    return ext_invoke(ADDIN_FROM_RIBBON(This), dispIdMember, riid, lcid, wFlags,
                      pDispParams, pVarResult, pExcepInfo, puArgErr);
}

static HRESULT STDMETHODCALLTYPE rib_get_custom_ui(void *This, BSTR RibbonID, BSTR *RibbonXml) {
    (void)This;
    if (!RibbonXml) return E_POINTER;
    g_equix.isChinese = equix_detect_chinese_ui();
    const wchar_t *xml = equix_ribbon_get_xml_ex(RibbonID, g_equix.isChinese);
    *RibbonXml = SysAllocString(xml);
    equix_log("GetCustomUI(%ls, zh=%d) -> %lu chars", RibbonID ? RibbonID : L"?", g_equix.isChinese ? 1 : 0, (unsigned long)wcslen(xml));
    return *RibbonXml ? S_OK : E_OUTOFMEMORY;
}

static const IRibbonExtensibilityVtbl g_ribVtbl = {
    rib_qi, rib_addref, rib_release,
    rib_get_type_info_count, rib_get_type_info, rib_get_ids_of_names, rib_invoke,
    rib_get_custom_ui
};

HRESULT equix_create_addin_instance(REFIID riid, void **ppv) {
    EquixAddin *obj = (EquixAddin *)calloc(1, sizeof(EquixAddin));
    if (!obj) return E_OUTOFMEMORY;
    obj->lpVtblExt = &g_extVtbl;
    obj->lpVtblRibbon = &g_ribVtbl;
    obj->refs = 1;
    InterlockedIncrement(&g_dllRefCount);

    HRESULT hr = addin_qi_common(obj, riid, ppv);
    addin_release_common(obj);
    return hr;
}

/* --- IClassFactory --- */

typedef struct EquixClassFactory {
    IClassFactory iface;
    LONG refs;
} EquixClassFactory;

static HRESULT STDMETHODCALLTYPE cf_qi(IClassFactory *This, REFIID riid, void **ppv) {
    if (!ppv) return E_POINTER;
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_IClassFactory)) {
        *ppv = This;
        InterlockedIncrement(&((EquixClassFactory *)This)->refs);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE cf_addref(IClassFactory *This) {
    return (ULONG)InterlockedIncrement(&((EquixClassFactory *)This)->refs);
}

static ULONG STDMETHODCALLTYPE cf_release(IClassFactory *This) {
    ULONG r = (ULONG)InterlockedDecrement(&((EquixClassFactory *)This)->refs);
    if (r == 0) {
        free(This);
        InterlockedDecrement(&g_dllRefCount);
    }
    return r;
}

static HRESULT STDMETHODCALLTYPE cf_create_instance(
    IClassFactory *This, IUnknown *pUnkOuter, REFIID riid, void **ppv)
{
    (void)This;
    if (!ppv) return E_POINTER;
    *ppv = NULL;
    if (pUnkOuter) return CLASS_E_NOAGGREGATION;
    return equix_create_addin_instance(riid, ppv);
}

static HRESULT STDMETHODCALLTYPE cf_lock_server(IClassFactory *This, BOOL fLock) {
    (void)This;
    if (fLock) InterlockedIncrement(&g_dllRefCount);
    else InterlockedDecrement(&g_dllRefCount);
    return S_OK;
}

static const IClassFactoryVtbl g_cfVtbl = {
    cf_qi, cf_addref, cf_release, cf_create_instance, cf_lock_server
};

HRESULT equix_create_class_factory(REFIID riid, void **ppv) {
    EquixClassFactory *cf = (EquixClassFactory *)calloc(1, sizeof(EquixClassFactory));
    if (!cf) return E_OUTOFMEMORY;
    cf->iface.lpVtbl = (IClassFactoryVtbl *)&g_cfVtbl;
    cf->refs = 1;
    InterlockedIncrement(&g_dllRefCount);

    HRESULT hr = cf_qi(&cf->iface, riid, ppv);
    cf_release(&cf->iface);
    return hr;
}
