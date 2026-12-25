#include "equix.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shlwapi.h>

HINSTANCE g_hInstance = NULL;
LONG g_dllRefCount = 0;
EquixAppState g_equix = {
    .app = NULL,
    .host = EQUIX_HOST_UNKNOWN,
    .isChinese = false,
    .chapterPrefix = false,
    .hostHwnd = NULL,
    .msgHwnd = NULL,
    .kbdHook = NULL,
    .lastFont = L"Cambria Math",
    .lastFontSizePt = 11.0
};

static CRITICAL_SECTION g_logCs;
static volatile LONG g_logInit = 0;

static void ensure_log_cs(void) {
    if (InterlockedCompareExchange(&g_logInit, 1, 0) == 0) {
        InitializeCriticalSection(&g_logCs);
    }
}

void equix_log(const char *fmt, ...) {
    wchar_t tmpDir[MAX_PATH];
    wchar_t logPath[MAX_PATH];
    char buf[2048];
    va_list ap;

    ensure_log_cs();
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof(buf) - 2) n = (int)(sizeof(buf) - 2);
    buf[n++] = '\n';
    buf[n] = '\0';

    if (GetTempPathW(MAX_PATH, tmpDir) == 0) return;
    _snwprintf(logPath, MAX_PATH, L"%sequix.log", tmpDir);
    logPath[MAX_PATH - 1] = L'\0';

    EnterCriticalSection(&g_logCs);
    HANDLE h = CreateFileW(logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
        SYSTEMTIME st;
        char prefix[64];
        DWORD written = 0;
        GetLocalTime(&st);
        int pn = snprintf(prefix, sizeof(prefix), "[%04u-%02u-%02u %02u:%02u:%02u] ",
                          st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        if (pn > 0) WriteFile(h, prefix, (DWORD)pn, &written, NULL);
        WriteFile(h, buf, (DWORD)n, &written, NULL);
        CloseHandle(h);
    }
    LeaveCriticalSection(&g_logCs);
}

void equix_log_hr(const char *context, HRESULT hr) {
    if (FAILED(hr)) {
        equix_log("ERR %s: HRESULT=0x%08lX", context ? context : "?", (unsigned long)hr);
    }
}

char *equix_strdup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *out = (char *)malloc(len + 1);
    if (!out) return NULL;
    memcpy(out, s, len + 1);
    return out;
}

char *equix_strndup(const char *s, size_t n) {
    if (!s) return NULL;
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

wchar_t *equix_utf8_to_wide(const char *s) {
    if (!s) return NULL;
    int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (len <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)len * sizeof(wchar_t));
    if (!w) return NULL;
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, len);
    return w;
}

char *equix_wide_to_utf8(const wchar_t *w) {
    if (!w) return NULL;
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (len <= 0) return NULL;
    char *s = (char *)malloc((size_t)len);
    if (!s) return NULL;
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, len, NULL, NULL);
    return s;
}

char *equix_bstr_to_utf8(BSTR b) {
    if (!b) return equix_strdup("");
    return equix_wide_to_utf8(b);
}

BSTR equix_utf8_to_bstr(const char *s) {
    if (!s) return SysAllocString(L"");
    wchar_t *w = equix_utf8_to_wide(s);
    if (!w) return NULL;
    BSTR b = SysAllocString(w);
    free(w);
    return b;
}

bool equix_get_dll_dir(wchar_t *buf, DWORD cap) {
    if (!buf || cap == 0) return false;
    DWORD n = GetModuleFileNameW(g_hInstance, buf, cap);
    if (n == 0 || n >= cap) return false;
    PathRemoveFileSpecW(buf);
    return true;
}

bool equix_get_ui_dir(wchar_t *buf, DWORD cap) {
    wchar_t dir[MAX_PATH];
    if (!equix_get_dll_dir(dir, MAX_PATH)) return false;
    _snwprintf(buf, cap, L"%s\\ui", dir);
    buf[cap - 1] = L'\0';
    return true;
}

bool equix_write_temp_file_bytes(const wchar_t *ext, const uint8_t *data, size_t len, wchar_t *outPath, DWORD outCap) {
    wchar_t tmpDir[MAX_PATH];
    if (GetTempPathW(MAX_PATH, tmpDir) == 0) return false;
    static volatile LONG counter = 0;
    LONG seq = InterlockedIncrement(&counter);
    _snwprintf(outPath, outCap, L"%sequix_%lu_%ld.%s",
               tmpDir, (unsigned long)GetTickCount(), seq, ext ? ext : L"bin");
    outPath[outCap - 1] = L'\0';

    HANDLE h = CreateFileW(outPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = (len == 0) || WriteFile(h, data, (DWORD)len, &written, NULL);
    CloseHandle(h);
    return ok && written == (DWORD)len;
}

bool equix_write_temp_file_utf8(const wchar_t *ext, const char *content, wchar_t *outPath, DWORD outCap) {
    if (!content) return false;
    return equix_write_temp_file_bytes(ext, (const uint8_t *)content, strlen(content), outPath, outCap);
}

static int b64_val(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

uint8_t *equix_base64_decode(const char *b64, size_t *outLen) {
    if (outLen) *outLen = 0;
    if (!b64) return NULL;
    size_t slen = strlen(b64);
    size_t cap = (slen * 3) / 4 + 4;
    uint8_t *out = (uint8_t *)malloc(cap);
    if (!out) return NULL;

    size_t n = 0;
    int buf = 0;
    int bits = 0;
    for (size_t i = 0; i < slen; i++) {
        unsigned char c = (unsigned char)b64[i];
        if (c == '=' || c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
        int v = b64_val(c);
        if (v < 0) continue;
        buf = (buf << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out[n++] = (uint8_t)((buf >> bits) & 0xFF);
        }
    }
    if (outLen) *outLen = n;
    return out;
}

char *equix_base64_encode(const uint8_t *data, size_t len) {
    static const char tbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    if (!data && len > 0) return NULL;
    size_t outLen = ((len + 2) / 3) * 4;
    char *out = (char *)malloc(outLen + 1);
    if (!out) return NULL;
    size_t j = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t a = data[i];
        uint32_t b = (i + 1 < len) ? data[i + 1] : 0;
        uint32_t c = (i + 2 < len) ? data[i + 2] : 0;
        uint32_t triple = (a << 16) | (b << 8) | c;
        out[j++] = tbl[(triple >> 18) & 0x3F];
        out[j++] = tbl[(triple >> 12) & 0x3F];
        out[j++] = (i + 1 < len) ? tbl[(triple >> 6) & 0x3F] : '=';
        out[j++] = (i + 2 < len) ? tbl[triple & 0x3F] : '=';
    }
    out[j] = '\0';
    return out;
}

bool equix_detect_chinese_ui(void) {
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Office\\16.0\\Common\\LanguageResources",
                      0, KEY_READ, &hk) == ERROR_SUCCESS) {
        wchar_t tag[64] = { 0 };
        DWORD type = 0, cb = sizeof(tag);
        if (RegQueryValueExW(hk, L"UILanguageTag", NULL, &type, (LPBYTE)tag, &cb) == ERROR_SUCCESS &&
            type == REG_SZ && (tag[0] == L'z' || tag[0] == L'Z') && (tag[1] == L'h' || tag[1] == L'H')) {
            RegCloseKey(hk);
            return true;
        }
        DWORD installLang = 0;
        cb = sizeof(installLang);
        if (RegQueryValueExW(hk, L"InstallLanguage", NULL, &type, (LPBYTE)&installLang, &cb) == ERROR_SUCCESS &&
            type == REG_DWORD && PRIMARYLANGID((LANGID)installLang) == LANG_CHINESE) {
            RegCloseKey(hk);
            return true;
        }
        RegCloseKey(hk);
    }
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE ||
           PRIMARYLANGID(GetUserDefaultLCID()) == LANG_CHINESE;
}
