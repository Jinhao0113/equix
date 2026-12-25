#ifndef EQUIX_H
#define EQUIX_H

#include <windows.h>
#include <objbase.h>
#include <oaidl.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "equix_guids.h"

#ifdef __cplusplus
extern "C" {
#endif

extern HINSTANCE g_hInstance;
extern LONG g_dllRefCount;

/* Host detection */
typedef enum EquixHostKind {
    EQUIX_HOST_UNKNOWN = 0,
    EQUIX_HOST_WORD = 1,
    EQUIX_HOST_POWERPOINT = 2
} EquixHostKind;

/* Shared application state */
typedef struct EquixAppState {
    IDispatch *app;
    EquixHostKind host;
    bool isChinese;
    bool chapterPrefix;
    HWND hostHwnd;
    HWND msgHwnd;
    HHOOK kbdHook;
    wchar_t lastFont[128];
    double lastFontSizePt;
} EquixAppState;

extern EquixAppState g_equix;

/* equix_util.c */
void equix_log(const char *fmt, ...);
void equix_log_hr(const char *context, HRESULT hr);
wchar_t *equix_utf8_to_wide(const char *s);
char *equix_wide_to_utf8(const wchar_t *w);
char *equix_bstr_to_utf8(BSTR b);
BSTR equix_utf8_to_bstr(const char *s);
bool equix_get_dll_dir(wchar_t *buf, DWORD cap);
bool equix_get_ui_dir(wchar_t *buf, DWORD cap);
bool equix_write_temp_file_utf8(const wchar_t *ext, const char *content, wchar_t *outPath, DWORD outCap);
bool equix_write_temp_file_bytes(const wchar_t *ext, const uint8_t *data, size_t len, wchar_t *outPath, DWORD outCap);
uint8_t *equix_base64_decode(const char *b64, size_t *outLen);
char *equix_base64_encode(const uint8_t *data, size_t len);
char *equix_strdup(const char *s);
char *equix_strndup(const char *s, size_t n);
bool equix_detect_chinese_ui(void);

/* equix_json.c */
typedef struct EquixStrBuf {
    char *data;
    size_t len;
    size_t cap;
} EquixStrBuf;

void equix_sb_init(EquixStrBuf *sb);
void equix_sb_free(EquixStrBuf *sb);
bool equix_sb_append(EquixStrBuf *sb, const char *s);
bool equix_sb_append_n(EquixStrBuf *sb, const char *s, size_t n);
bool equix_sb_append_char(EquixStrBuf *sb, char c);
bool equix_sb_append_json_str(EquixStrBuf *sb, const char *s);
bool equix_sb_append_printf(EquixStrBuf *sb, const char *fmt, ...);

char *equix_json_get_string(const char *json, const char *key);
char *equix_json_get_raw(const char *json, const char *key);
bool equix_json_get_bool(const char *json, const char *key, bool fallback);
double equix_json_get_number(const char *json, const char *key, double fallback);

/* equix_disp.c */
HRESULT equix_disp_get_dispid(IDispatch *disp, const wchar_t *name, DISPID *outId);
HRESULT equix_disp_get_prop(IDispatch *disp, const wchar_t *name, VARIANT *outVal);
HRESULT equix_disp_put_prop(IDispatch *disp, const wchar_t *name, VARIANT *val);
HRESULT equix_disp_put_bstr(IDispatch *disp, const wchar_t *name, const char *utf8);
HRESULT equix_disp_put_r4(IDispatch *disp, const wchar_t *name, float val);
HRESULT equix_disp_put_i4(IDispatch *disp, const wchar_t *name, LONG val);
HRESULT equix_disp_invoke(IDispatch *disp, const wchar_t *name, WORD flags, UINT argc, VARIANT *argv, VARIANT *outVal);
IDispatch *equix_disp_get_dispatch(IDispatch *disp, const wchar_t *name);
char *equix_disp_get_utf8(IDispatch *disp, const wchar_t *name);
LONG equix_disp_get_i4(IDispatch *disp, const wchar_t *name, LONG fallback);
float equix_disp_get_r4(IDispatch *disp, const wchar_t *name, float fallback);
IDispatch *equix_disp_item_i4(IDispatch *coll, LONG index1);
IDispatch *equix_disp_item_str(IDispatch *coll, const char *utf8Key);

/* equix_mtef_ole.c */
char *equix_opc_extract_binary_base64(const char *flatOpcXml, const char *preferredSubstr);
bool equix_is_mathtype_progid(const char *progId);

/* equix_webview.c */
bool equix_webview_ensure_ready(HWND parentHwnd);
bool equix_webview_rpc(const char *method, const char *paramsJson, char **outDataJson, char **outError);
char *equix_webview_open_dialog(HWND parentHwnd, const char *openJson);
void equix_webview_shutdown(void);

/* equix_ribbon.c */
typedef enum EquixCallbackId {
    CB_INSERT_INLINE = 100,
    CB_INSERT_DISPLAY,
    CB_INSERT_RIGHT_NUM,
    CB_INSERT_LEFT_NUM,
    CB_EDIT_SELECTED,
    CB_INSERT_REF,
    CB_UPDATE_NUMBERS,
    CB_TOGGLE_CHAPTER,
    CB_GET_CHAPTER_PRESSED,
    CB_TOGGLE_TEX,
    CB_FORMAT_EQUATIONS,
    CB_CONVERT_SELECTED_MT,
    CB_CONVERT_ALL_MT,
    CB_PPT_INSERT_OMML,
    CB_PPT_INSERT_INLINE,
    CB_PPT_TOGGLE_TEX,
    CB_PPT_FORMAT_EQUATIONS,
    CB_PPT_INSERT_SVG,
    CB_PPT_INSERT_PNG,
    CB_PPT_EDIT_SELECTED,
    CB_ABOUT
} EquixCallbackId;

const wchar_t *equix_ribbon_get_xml(const wchar_t *ribbonId);
const wchar_t *equix_ribbon_get_xml_ex(const wchar_t *ribbonId, bool isChinese);
HRESULT equix_ribbon_get_dispids(const wchar_t *name, DISPID *outId);
HRESULT equix_ribbon_invoke(DISPID dispId, WORD flags, DISPPARAMS *params, VARIANT *result);

/* equix_word.c */
void equix_word_insert_or_edit(const char *mode, bool tryEditSelection);
void equix_word_toggle_tex(void);
void equix_word_insert_crossref(void);
void equix_word_update_numbers(void);
void equix_word_format_equations(void);
void equix_word_convert_selected_mathtype(void);
void equix_word_convert_all_mathtype(void);
void equix_word_install_hotkeys(void);
void equix_word_remove_hotkeys(void);

/* equix_ppt.c */
void equix_ppt_insert_omml(bool forceInline);
void equix_ppt_insert(const char *format);
void equix_ppt_edit_selected(void);
void equix_ppt_toggle_tex(void);
void equix_ppt_format_equations(void);

/* equix_addin.c */
HRESULT equix_create_addin_instance(REFIID riid, void **ppv);
HRESULT equix_create_class_factory(REFIID riid, void **ppv);

#ifdef __cplusplus
}
#endif

#endif
