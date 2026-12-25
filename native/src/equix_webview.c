#include "equix.h"
#include "webview2_mingw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shlobj.h>

typedef HRESULT (STDAPICALLTYPE *PFN_CreateCoreWebView2EnvironmentWithOptions)(
    PCWSTR browserExecutableFolder,
    PCWSTR userDataFolder,
    ICoreWebView2EnvironmentOptions *environmentOptions,
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *handler);

typedef struct EquixWebViewState {
    HWND hwnd;
    HMODULE hLoader;
    ICoreWebView2Environment *env;
    ICoreWebView2Controller *controller;
    ICoreWebView2 *webview;
    ICoreWebView2_3 *webview3;
    EventRegistrationToken msgToken;

    bool initStarted;
    bool initFailed;
    HRESULT initHr;
    bool pageReady;

    bool dialogActive;
    bool dialogDone;
    char *dialogResultJson;

    bool rpcPending;
    bool rpcDone;
    char rpcId[64];
    char *rpcResultJson;
    LONG rpcCounter;
} EquixWebViewState;

static EquixWebViewState g_wv = { 0 };
static const wchar_t *EQUIX_WV_CLASS = L"EquixEditorWndClass";
static bool g_classRegistered = false;

static void resize_webview(void) {
    if (!g_wv.controller || !g_wv.hwnd) return;
    RECT rc;
    GetClientRect(g_wv.hwnd, &rc);
    g_wv.controller->lpVtbl->put_Bounds(g_wv.controller, rc);
}

static void handle_web_message(const char *json) {
    if (!json) return;
    char *type = equix_json_get_string(json, "type");
    if (!type) return;

    if (strcmp(type, "ready") == 0) {
        g_wv.pageReady = true;
        equix_log("WebView2 UI ready");
    } else if (strcmp(type, "rpcResult") == 0) {
        char *id = equix_json_get_string(json, "id");
        if (g_wv.rpcPending && id && strcmp(id, g_wv.rpcId) == 0) {
            free(g_wv.rpcResultJson);
            g_wv.rpcResultJson = equix_strdup(json);
            g_wv.rpcDone = true;
        }
        free(id);
    } else if (strcmp(type, "submit") == 0) {
        if (g_wv.dialogActive) {
            free(g_wv.dialogResultJson);
            g_wv.dialogResultJson = equix_strdup(json);
            g_wv.dialogDone = true;
            ShowWindow(g_wv.hwnd, SW_HIDE);
        }
    } else if (strcmp(type, "cancel") == 0) {
        if (g_wv.dialogActive) {
            free(g_wv.dialogResultJson);
            g_wv.dialogResultJson = NULL;
            g_wv.dialogDone = true;
            ShowWindow(g_wv.hwnd, SW_HIDE);
        }
    }

    free(type);
}

/* --- COM Callback: ICoreWebView2WebMessageReceivedEventHandler --- */

typedef struct MsgHandler {
    ICoreWebView2WebMessageReceivedEventHandler iface;
    LONG refs;
} MsgHandler;

static HRESULT STDMETHODCALLTYPE msg_qi(ICoreWebView2WebMessageReceivedEventHandler *This, REFIID riid, void **ppv) {
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_ICoreWebView2WebMessageReceivedEventHandler)) {
        *ppv = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE msg_addref(ICoreWebView2WebMessageReceivedEventHandler *This) {
    return (ULONG)InterlockedIncrement(&((MsgHandler *)This)->refs);
}

static ULONG STDMETHODCALLTYPE msg_release(ICoreWebView2WebMessageReceivedEventHandler *This) {
    ULONG r = (ULONG)InterlockedDecrement(&((MsgHandler *)This)->refs);
    if (r == 0) free(This);
    return r;
}

static HRESULT STDMETHODCALLTYPE msg_invoke(
    ICoreWebView2WebMessageReceivedEventHandler *This,
    ICoreWebView2 *sender,
    ICoreWebView2WebMessageReceivedEventArgs *args)
{
    (void)This;
    (void)sender;
    LPWSTR jsonW = NULL;
    HRESULT hr = args->lpVtbl->get_WebMessageAsJson(args, &jsonW);
    if (SUCCEEDED(hr) && jsonW) {
        char *jsonUtf8 = equix_wide_to_utf8(jsonW);
        CoTaskMemFree(jsonW);
        if (jsonUtf8) {
            handle_web_message(jsonUtf8);
            free(jsonUtf8);
        }
    }
    return S_OK;
}

static const ICoreWebView2WebMessageReceivedEventHandlerVtbl g_msgVtbl = {
    msg_qi, msg_addref, msg_release, msg_invoke
};

static ICoreWebView2WebMessageReceivedEventHandler *create_msg_handler(void) {
    MsgHandler *h = (MsgHandler *)calloc(1, sizeof(MsgHandler));
    if (!h) return NULL;
    h->iface.lpVtbl = &g_msgVtbl;
    h->refs = 1;
    return &h->iface;
}

/* --- COM Callback: ICoreWebView2CreateCoreWebView2ControllerCompletedHandler --- */

typedef struct CtrlHandler {
    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler iface;
    LONG refs;
} CtrlHandler;

static HRESULT STDMETHODCALLTYPE ctrl_qi(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This, REFIID riid, void **ppv) {
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler)) {
        *ppv = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE ctrl_addref(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This) {
    return (ULONG)InterlockedIncrement(&((CtrlHandler *)This)->refs);
}

static ULONG STDMETHODCALLTYPE ctrl_release(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This) {
    ULONG r = (ULONG)InterlockedDecrement(&((CtrlHandler *)This)->refs);
    if (r == 0) free(This);
    return r;
}

static HRESULT STDMETHODCALLTYPE ctrl_invoke(
    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This,
    HRESULT errorCode,
    ICoreWebView2Controller *createdController)
{
    (void)This;
    if (FAILED(errorCode) || !createdController) {
        equix_log_hr("CreateCoreWebView2Controller", errorCode);
        g_wv.initFailed = true;
        g_wv.initHr = FAILED(errorCode) ? errorCode : E_FAIL;
        return S_OK;
    }

    g_wv.controller = createdController;
    g_wv.controller->lpVtbl->AddRef(g_wv.controller);

    HRESULT hr = g_wv.controller->lpVtbl->get_CoreWebView2(g_wv.controller, &g_wv.webview);
    if (FAILED(hr) || !g_wv.webview) {
        equix_log_hr("get_CoreWebView2", hr);
        g_wv.initFailed = true;
        g_wv.initHr = hr;
        return S_OK;
    }

    resize_webview();
    g_wv.controller->lpVtbl->put_IsVisible(g_wv.controller, TRUE);

    /* Register message handler */
    ICoreWebView2WebMessageReceivedEventHandler *mh = create_msg_handler();
    if (mh) {
        g_wv.webview->lpVtbl->add_WebMessageReceived(g_wv.webview, mh, &g_wv.msgToken);
        mh->lpVtbl->Release(mh);
    }

    /* Map offline virtual host https://equix.local/ -> <dll_dir>\ui\ */
    wchar_t uiDir[MAX_PATH];
    if (equix_get_ui_dir(uiDir, MAX_PATH)) {
        hr = g_wv.webview->lpVtbl->QueryInterface(g_wv.webview, &IID_ICoreWebView2_3, (void **)&g_wv.webview3);
        if (SUCCEEDED(hr) && g_wv.webview3) {
            hr = g_wv.webview3->lpVtbl->SetVirtualHostNameToFolderMapping(
                g_wv.webview3,
                L"equix.local",
                uiDir,
                COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
            equix_log_hr("SetVirtualHostNameToFolderMapping", hr);
            hr = g_wv.webview->lpVtbl->Navigate(g_wv.webview, L"https://equix.local/index.html");
            equix_log_hr("Navigate(equix.local)", hr);
        } else {
            /* Fallback: file:/// URL */
            wchar_t fileUrl[MAX_PATH + 32];
            _snwprintf(fileUrl, MAX_PATH + 32, L"file:///%s\\index.html", uiDir);
            for (wchar_t *p = fileUrl; *p; p++) {
                if (*p == L'\\') *p = L'/';
            }
            hr = g_wv.webview->lpVtbl->Navigate(g_wv.webview, fileUrl);
            equix_log_hr("Navigate(file://)", hr);
        }
    } else {
        g_wv.initFailed = true;
        g_wv.initHr = E_FAIL;
    }

    return S_OK;
}

static const ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl g_ctrlVtbl = {
    ctrl_qi, ctrl_addref, ctrl_release, ctrl_invoke
};

static ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *create_ctrl_handler(void) {
    CtrlHandler *h = (CtrlHandler *)calloc(1, sizeof(CtrlHandler));
    if (!h) return NULL;
    h->iface.lpVtbl = &g_ctrlVtbl;
    h->refs = 1;
    return &h->iface;
}

/* --- COM Callback: ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler --- */

typedef struct EnvHandler {
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler iface;
    LONG refs;
} EnvHandler;

static HRESULT STDMETHODCALLTYPE env_qi(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This, REFIID riid, void **ppv) {
    if (IsEqualIID(riid, &IID_IUnknown) || IsEqualIID(riid, &IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler)) {
        *ppv = This;
        This->lpVtbl->AddRef(This);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE env_addref(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This) {
    return (ULONG)InterlockedIncrement(&((EnvHandler *)This)->refs);
}

static ULONG STDMETHODCALLTYPE env_release(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This) {
    ULONG r = (ULONG)InterlockedDecrement(&((EnvHandler *)This)->refs);
    if (r == 0) free(This);
    return r;
}

static HRESULT STDMETHODCALLTYPE env_invoke(
    ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This,
    HRESULT errorCode,
    ICoreWebView2Environment *createdEnvironment)
{
    (void)This;
    if (FAILED(errorCode) || !createdEnvironment) {
        equix_log_hr("CreateCoreWebView2Environment", errorCode);
        g_wv.initFailed = true;
        g_wv.initHr = FAILED(errorCode) ? errorCode : E_FAIL;
        return S_OK;
    }

    g_wv.env = createdEnvironment;
    g_wv.env->lpVtbl->AddRef(g_wv.env);

    ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *ch = create_ctrl_handler();
    if (!ch) {
        g_wv.initFailed = true;
        g_wv.initHr = E_OUTOFMEMORY;
        return S_OK;
    }

    HRESULT hr = g_wv.env->lpVtbl->CreateCoreWebView2Controller(g_wv.env, g_wv.hwnd, ch);
    ch->lpVtbl->Release(ch);
    if (FAILED(hr)) {
        equix_log_hr("CreateCoreWebView2Controller call", hr);
        g_wv.initFailed = true;
        g_wv.initHr = hr;
    }
    return S_OK;
}

static const ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl g_envVtbl = {
    env_qi, env_addref, env_release, env_invoke
};

static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *create_env_handler(void) {
    EnvHandler *h = (EnvHandler *)calloc(1, sizeof(EnvHandler));
    if (!h) return NULL;
    h->iface.lpVtbl = &g_envVtbl;
    h->refs = 1;
    return &h->iface;
}

/* --- Win32 Host Window --- */

static LRESULT CALLBACK equix_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_SIZE:
            resize_webview();
            return 0;
        case WM_CLOSE:
            if (g_wv.dialogActive) {
                free(g_wv.dialogResultJson);
                g_wv.dialogResultJson = NULL;
                g_wv.dialogDone = true;
            }
            ShowWindow(hwnd, SW_HIDE);
            return 0;
        case WM_DESTROY:
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static bool pump_until(volatile bool *doneFlag, DWORD timeoutMs) {
    DWORD start = GetTickCount();
    MSG msg;
    while (!(*doneFlag) && !g_wv.initFailed) {
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (*doneFlag || g_wv.initFailed) break;
        }
        if (*doneFlag || g_wv.initFailed) break;
        if (timeoutMs > 0 && (GetTickCount() - start) >= timeoutMs) {
            return false;
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 25, QS_ALLINPUT);
    }
    return *doneFlag;
}

static HMODULE load_webview2_loader(void) {
    wchar_t dllDir[MAX_PATH];
    wchar_t candidate[MAX_PATH];
    if (equix_get_dll_dir(dllDir, MAX_PATH)) {
        _snwprintf(candidate, MAX_PATH, L"%s\\WebView2Loader.dll", dllDir);
        candidate[MAX_PATH - 1] = L'\0';
        HMODULE h = LoadLibraryW(candidate);
        if (h) return h;
    }
    return LoadLibraryW(L"WebView2Loader.dll");
}

bool equix_webview_ensure_ready(HWND parentHwnd) {
    if (g_wv.pageReady && g_wv.webview) return true;
    if (g_wv.initFailed) return false;

    if (!g_wv.initStarted) {
        g_wv.initStarted = true;

        if (!g_classRegistered) {
            WNDCLASSEXW wc = { 0 };
            wc.cbSize = sizeof(wc);
            wc.lpfnWndProc = equix_wnd_proc;
            wc.hInstance = g_hInstance;
            wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
            wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
            wc.lpszClassName = EQUIX_WV_CLASS;
            RegisterClassExW(&wc);
            g_classRegistered = true;
        }

        g_wv.hwnd = CreateWindowExW(
            WS_EX_DLGMODALFRAME,
            EQUIX_WV_CLASS,
            g_equix.isChinese ? L"Equix 公式编辑器" : L"Equix Equation Editor",
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, 840, 580,
            parentHwnd, NULL, g_hInstance, NULL);
        if (!g_wv.hwnd) {
            equix_log("CreateWindowExW failed: %lu", GetLastError());
            g_wv.initFailed = true;
            return false;
        }

        g_wv.hLoader = load_webview2_loader();
        if (!g_wv.hLoader) {
            equix_log("WebView2Loader.dll not found");
            g_wv.initFailed = true;
            return false;
        }

        PFN_CreateCoreWebView2EnvironmentWithOptions pfnCreate =
            (PFN_CreateCoreWebView2EnvironmentWithOptions)(void *)GetProcAddress(
                g_wv.hLoader, "CreateCoreWebView2EnvironmentWithOptions");
        if (!pfnCreate) {
            equix_log("CreateCoreWebView2EnvironmentWithOptions missing");
            g_wv.initFailed = true;
            return false;
        }

        wchar_t userData[MAX_PATH];
        if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, userData))) {
            wcscat(userData, L"\\Equix\\WebView2");
        } else {
            GetTempPathW(MAX_PATH, userData);
            wcscat(userData, L"EquixWebView2");
        }

        ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *eh = create_env_handler();
        if (!eh) {
            g_wv.initFailed = true;
            return false;
        }

        HRESULT hr = pfnCreate(NULL, userData, NULL, eh);
        eh->lpVtbl->Release(eh);
        if (FAILED(hr)) {
            equix_log_hr("CreateCoreWebView2EnvironmentWithOptions", hr);
            g_wv.initFailed = true;
            return false;
        }
    }

    if (!pump_until(&g_wv.pageReady, 20000)) {
        equix_log("Timed out waiting for WebView2 ready (failed=%d, hr=0x%08lX)",
                  g_wv.initFailed, (unsigned long)g_wv.initHr);
        return false;
    }
    return true;
}

static bool post_json(const char *utf8Json) {
    if (!g_wv.webview || !utf8Json) return false;
    wchar_t *w = equix_utf8_to_wide(utf8Json);
    if (!w) return false;
    HRESULT hr = g_wv.webview->lpVtbl->PostWebMessageAsJson(g_wv.webview, w);
    free(w);
    equix_log_hr("PostWebMessageAsJson", hr);
    return SUCCEEDED(hr);
}

bool equix_webview_rpc(const char *method, const char *paramsJson, char **outDataJson, char **outError) {
    if (outDataJson) *outDataJson = NULL;
    if (outError) *outError = NULL;

    if (!equix_webview_ensure_ready(g_equix.hostHwnd)) {
        if (outError) *outError = equix_strdup("Edge WebView2 runtime is unavailable.");
        return false;
    }

    LONG seq = InterlockedIncrement(&g_wv.rpcCounter);
    snprintf(g_wv.rpcId, sizeof(g_wv.rpcId), "rpc_%ld", seq);
    free(g_wv.rpcResultJson);
    g_wv.rpcResultJson = NULL;
    g_wv.rpcDone = false;
    g_wv.rpcPending = true;

    EquixStrBuf sb;
    equix_sb_init(&sb);
    equix_sb_append(&sb, "{\"type\":\"rpc\",\"id\":");
    equix_sb_append_json_str(&sb, g_wv.rpcId);
    equix_sb_append(&sb, ",\"method\":");
    equix_sb_append_json_str(&sb, method);
    equix_sb_append(&sb, ",\"params\":");
    equix_sb_append(&sb, (paramsJson && *paramsJson) ? paramsJson : "{}");
    equix_sb_append_char(&sb, '}');

    bool sent = post_json(sb.data);
    equix_sb_free(&sb);
    if (!sent) {
        g_wv.rpcPending = false;
        if (outError) *outError = equix_strdup("Failed to post RPC message to WebView2.");
        return false;
    }

    bool ok = pump_until(&g_wv.rpcDone, 15000);
    g_wv.rpcPending = false;
    if (!ok || !g_wv.rpcResultJson) {
        if (outError) *outError = equix_strdup("RPC timed out waiting for Equix UI.");
        return false;
    }

    bool rpcOk = equix_json_get_bool(g_wv.rpcResultJson, "ok", false);
    if (rpcOk) {
        if (outDataJson) *outDataJson = equix_json_get_raw(g_wv.rpcResultJson, "data");
    } else {
        if (outError) *outError = equix_json_get_string(g_wv.rpcResultJson, "error");
    }
    return rpcOk;
}

static void center_window_on_parent(HWND hwnd, HWND parent) {
    RECT wr, pr;
    GetWindowRect(hwnd, &wr);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    if (parent && IsWindow(parent) && GetWindowRect(parent, &pr)) {
        int x = pr.left + ((pr.right - pr.left) - w) / 2;
        int y = pr.top + ((pr.bottom - pr.top) - h) / 2;
        SetWindowPos(hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    } else {
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        SetWindowPos(hwnd, NULL, (sw - w) / 2, (sh - h) / 2, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

char *equix_webview_open_dialog(HWND parentHwnd, const char *openJson) {
    if (!equix_webview_ensure_ready(parentHwnd)) {
        MessageBoxW(parentHwnd,
                    g_equix.isChinese
                        ? L"Equix 需要 Microsoft Edge WebView2 运行时。\n请确认已安装 WebView2 Runtime（Office 2024 / offix 已内置）。"
                        : L"Equix requires the Microsoft Edge WebView2 Runtime.\nPlease install WebView2 Runtime (already bundled in Office 2024 / offix).",
                    L"Equix", MB_ICONERROR | MB_OK);
        return NULL;
    }

    SetWindowTextW(g_wv.hwnd, g_equix.isChinese ? L"Equix 公式编辑器" : L"Equix Equation Editor");

    free(g_wv.dialogResultJson);
    g_wv.dialogResultJson = NULL;
    g_wv.dialogDone = false;
    g_wv.dialogActive = true;

    post_json(openJson);
    center_window_on_parent(g_wv.hwnd, parentHwnd);
    ShowWindow(g_wv.hwnd, SW_SHOW);
    SetForegroundWindow(g_wv.hwnd);
    resize_webview();

    BOOL parentWasEnabled = FALSE;
    if (parentHwnd && IsWindow(parentHwnd)) {
        parentWasEnabled = IsWindowEnabled(parentHwnd);
        if (parentWasEnabled) EnableWindow(parentHwnd, FALSE);
    }

    pump_until(&g_wv.dialogDone, 0);

    if (parentHwnd && IsWindow(parentHwnd) && parentWasEnabled) {
        EnableWindow(parentHwnd, TRUE);
        SetForegroundWindow(parentHwnd);
    }

    g_wv.dialogActive = false;
    char *result = g_wv.dialogResultJson;
    g_wv.dialogResultJson = NULL;
    return result;
}

void equix_webview_shutdown(void) {
    if (g_wv.controller) {
        g_wv.controller->lpVtbl->Close(g_wv.controller);
        g_wv.controller->lpVtbl->Release(g_wv.controller);
        g_wv.controller = NULL;
    }
    if (g_wv.webview3) {
        g_wv.webview3->lpVtbl->Release(g_wv.webview3);
        g_wv.webview3 = NULL;
    }
    if (g_wv.webview) {
        g_wv.webview->lpVtbl->Release(g_wv.webview);
        g_wv.webview = NULL;
    }
    if (g_wv.env) {
        g_wv.env->lpVtbl->Release(g_wv.env);
        g_wv.env = NULL;
    }
    if (g_wv.hwnd && IsWindow(g_wv.hwnd)) {
        DestroyWindow(g_wv.hwnd);
        g_wv.hwnd = NULL;
    }
    if (g_wv.hLoader) {
        FreeLibrary(g_wv.hLoader);
        g_wv.hLoader = NULL;
    }
    free(g_wv.dialogResultJson);
    g_wv.dialogResultJson = NULL;
    free(g_wv.rpcResultJson);
    g_wv.rpcResultJson = NULL;
    g_wv.initStarted = false;
    g_wv.initFailed = false;
    g_wv.pageReady = false;
}
