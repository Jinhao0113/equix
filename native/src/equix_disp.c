#include "equix.h"
#include <stdlib.h>

HRESULT equix_disp_get_dispid(IDispatch *disp, const wchar_t *name, DISPID *outId) {
    if (!disp || !name || !outId) return E_POINTER;
    LPOLESTR names[1] = { (LPOLESTR)name };
    return IDispatch_GetIDsOfNames(disp, &IID_NULL, names, 1, LOCALE_USER_DEFAULT, outId);
}

static void log_excep(const wchar_t *name, HRESULT hr, EXCEPINFO *ei) {
    if (SUCCEEDED(hr)) return;
    char *wname = equix_wide_to_utf8(name);
    if (ei && ei->bstrDescription) {
        char *desc = equix_bstr_to_utf8(ei->bstrDescription);
        equix_log("IDispatch[%s] failed 0x%08lX: %s", wname ? wname : "?", (unsigned long)hr, desc ? desc : "");
        free(desc);
        SysFreeString(ei->bstrDescription);
    } else {
        equix_log("IDispatch[%s] failed 0x%08lX", wname ? wname : "?", (unsigned long)hr);
    }
    if (ei) {
        if (ei->bstrSource) SysFreeString(ei->bstrSource);
        if (ei->bstrHelpFile) SysFreeString(ei->bstrHelpFile);
    }
    free(wname);
}

HRESULT equix_disp_get_prop(IDispatch *disp, const wchar_t *name, VARIANT *outVal) {
    if (!disp || !name || !outVal) return E_POINTER;
    VariantInit(outVal);
    DISPID id = DISPID_UNKNOWN;
    HRESULT hr = equix_disp_get_dispid(disp, name, &id);
    if (FAILED(hr)) return hr;
    DISPPARAMS dp = { NULL, NULL, 0, 0 };
    EXCEPINFO ei = { 0 };
    hr = IDispatch_Invoke(disp, id, &IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_PROPERTYGET, &dp, outVal, &ei, NULL);
    log_excep(name, hr, &ei);
    return hr;
}

HRESULT equix_disp_put_prop(IDispatch *disp, const wchar_t *name, VARIANT *val) {
    if (!disp || !name || !val) return E_POINTER;
    DISPID id = DISPID_UNKNOWN;
    HRESULT hr = equix_disp_get_dispid(disp, name, &id);
    if (FAILED(hr)) return hr;
    DISPID dispidNamed = DISPID_PROPERTYPUT;
    DISPPARAMS dp = { val, &dispidNamed, 1, 1 };
    EXCEPINFO ei = { 0 };
    hr = IDispatch_Invoke(disp, id, &IID_NULL, LOCALE_USER_DEFAULT, DISPATCH_PROPERTYPUT, &dp, NULL, &ei, NULL);
    log_excep(name, hr, &ei);
    return hr;
}

HRESULT equix_disp_put_bstr(IDispatch *disp, const wchar_t *name, const char *utf8) {
    VARIANT v;
    VariantInit(&v);
    V_VT(&v) = VT_BSTR;
    V_BSTR(&v) = equix_utf8_to_bstr(utf8);
    HRESULT hr = equix_disp_put_prop(disp, name, &v);
    VariantClear(&v);
    return hr;
}

HRESULT equix_disp_put_r4(IDispatch *disp, const wchar_t *name, float val) {
    VARIANT v;
    VariantInit(&v);
    V_VT(&v) = VT_R4;
    V_R4(&v) = val;
    return equix_disp_put_prop(disp, name, &v);
}

HRESULT equix_disp_put_i4(IDispatch *disp, const wchar_t *name, LONG val) {
    VARIANT v;
    VariantInit(&v);
    V_VT(&v) = VT_I4;
    V_I4(&v) = val;
    return equix_disp_put_prop(disp, name, &v);
}

HRESULT equix_disp_invoke(IDispatch *disp, const wchar_t *name, WORD flags, UINT argc, VARIANT *argv, VARIANT *outVal) {
    if (!disp || !name) return E_POINTER;
    if (outVal) VariantInit(outVal);
    DISPID id = DISPID_UNKNOWN;
    HRESULT hr = equix_disp_get_dispid(disp, name, &id);
    if (FAILED(hr)) return hr;
    DISPPARAMS dp = { argv, NULL, argc, 0 };
    EXCEPINFO ei = { 0 };
    hr = IDispatch_Invoke(disp, id, &IID_NULL, LOCALE_USER_DEFAULT, flags, &dp, outVal, &ei, NULL);
    log_excep(name, hr, &ei);
    return hr;
}

IDispatch *equix_disp_get_dispatch(IDispatch *disp, const wchar_t *name) {
    VARIANT v;
    if (FAILED(equix_disp_get_prop(disp, name, &v))) return NULL;
    IDispatch *out = NULL;
    if (V_VT(&v) == VT_DISPATCH && V_DISPATCH(&v)) {
        out = V_DISPATCH(&v);
        IDispatch_AddRef(out);
    }
    VariantClear(&v);
    return out;
}

char *equix_disp_get_utf8(IDispatch *disp, const wchar_t *name) {
    VARIANT v;
    if (FAILED(equix_disp_get_prop(disp, name, &v))) return NULL;
    char *out = NULL;
    if (V_VT(&v) == VT_BSTR) {
        out = equix_bstr_to_utf8(V_BSTR(&v));
    } else if (SUCCEEDED(VariantChangeType(&v, &v, 0, VT_BSTR)) && V_VT(&v) == VT_BSTR) {
        out = equix_bstr_to_utf8(V_BSTR(&v));
    }
    VariantClear(&v);
    return out;
}

LONG equix_disp_get_i4(IDispatch *disp, const wchar_t *name, LONG fallback) {
    VARIANT v;
    if (FAILED(equix_disp_get_prop(disp, name, &v))) return fallback;
    LONG out = fallback;
    if (SUCCEEDED(VariantChangeType(&v, &v, 0, VT_I4))) {
        out = V_I4(&v);
    }
    VariantClear(&v);
    return out;
}

float equix_disp_get_r4(IDispatch *disp, const wchar_t *name, float fallback) {
    VARIANT v;
    if (FAILED(equix_disp_get_prop(disp, name, &v))) return fallback;
    float out = fallback;
    if (SUCCEEDED(VariantChangeType(&v, &v, 0, VT_R4))) {
        out = V_R4(&v);
    }
    VariantClear(&v);
    return out;
}

IDispatch *equix_disp_item_i4(IDispatch *coll, LONG index1) {
    if (!coll) return NULL;
    VARIANT arg, res;
    VariantInit(&arg);
    V_VT(&arg) = VT_I4;
    V_I4(&arg) = index1;
    if (FAILED(equix_disp_invoke(coll, L"Item", DISPATCH_METHOD | DISPATCH_PROPERTYGET, 1, &arg, &res))) {
        return NULL;
    }
    IDispatch *out = NULL;
    if (V_VT(&res) == VT_DISPATCH && V_DISPATCH(&res)) {
        out = V_DISPATCH(&res);
        IDispatch_AddRef(out);
    }
    VariantClear(&res);
    return out;
}

IDispatch *equix_disp_item_str(IDispatch *coll, const char *utf8Key) {
    if (!coll || !utf8Key) return NULL;
    VARIANT arg, res;
    VariantInit(&arg);
    V_VT(&arg) = VT_BSTR;
    V_BSTR(&arg) = equix_utf8_to_bstr(utf8Key);
    HRESULT hr = equix_disp_invoke(coll, L"Item", DISPATCH_METHOD | DISPATCH_PROPERTYGET, 1, &arg, &res);
    VariantClear(&arg);
    if (FAILED(hr)) return NULL;
    IDispatch *out = NULL;
    if (V_VT(&res) == VT_DISPATCH && V_DISPATCH(&res)) {
        out = V_DISPATCH(&res);
        IDispatch_AddRef(out);
    }
    VariantClear(&res);
    return out;
}
