#include "equix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WM_EQUIX_TOGGLE_TEX    (WM_APP + 101)
#define WM_EQUIX_INSERT_INLINE (WM_APP + 102)

static const wchar_t *MSG_WND_CLASS = L"EquixWordMsgWnd";

static IDispatch *get_word_selection(void) {
    if (!g_equix.app) return NULL;
    return equix_disp_get_dispatch(g_equix.app, L"Selection");
}

static IDispatch *get_active_doc(void) {
    if (!g_equix.app) return NULL;
    return equix_disp_get_dispatch(g_equix.app, L"ActiveDocument");
}

static bool insert_xml_into_target(IDispatch *target, const char *flatOpcXml) {
    if (!target || !flatOpcXml) return false;
    VARIANT arg;
    VariantInit(&arg);
    V_VT(&arg) = VT_BSTR;
    V_BSTR(&arg) = equix_utf8_to_bstr(flatOpcXml);
    HRESULT hr = equix_disp_invoke(target, L"InsertXML", DISPATCH_METHOD, 1, &arg, NULL);
    VariantClear(&arg);
    return SUCCEEDED(hr);
}

static bool set_range_text(IDispatch *target, const char *utf8Text) {
    if (!target || !utf8Text) return false;
    return SUCCEEDED(equix_disp_put_bstr(target, L"Text", utf8Text));
}

static char *get_range_omml_xml(IDispatch *range) {
    if (!range) return NULL;
    return equix_disp_get_utf8(range, L"WordOpenXML");
}

static bool rpc_omml_to_latex(const char *xml, char **outLatex, bool *outDisplay) {
    *outLatex = NULL;
    *outDisplay = false;
    EquixStrBuf params;
    equix_sb_init(&params);
    equix_sb_append(&params, "{\"xml\":");
    equix_sb_append_json_str(&params, xml);
    equix_sb_append_char(&params, '}');
    char *data = NULL, *err = NULL;
    bool ok = equix_webview_rpc("ommlToLatex", params.data, &data, &err);
    equix_sb_free(&params);
    if (ok && data) {
        *outLatex = equix_json_get_string(data, "latex");
        *outDisplay = equix_json_get_bool(data, "isDisplay", false);
    } else if (err) {
        equix_log("ommlToLatex failed: %s", err);
    }
    free(data);
    free(err);
    return ok && *outLatex != NULL;
}

static bool rpc_latex_to_ooxml(const char *latex, const char *mode, char **outOoxml, bool *outDisplay) {
    *outOoxml = NULL;
    if (outDisplay) *outDisplay = false;
    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
    EquixStrBuf params;
    equix_sb_init(&params);
    equix_sb_append(&params, "{\"latex\":");
    equix_sb_append_json_str(&params, latex);
    if (mode && *mode) {
        equix_sb_append(&params, ",\"mode\":");
        equix_sb_append_json_str(&params, mode);
    }
    equix_sb_append(&params, ",\"chapterPrefix\":");
    equix_sb_append(&params, g_equix.chapterPrefix ? "true" : "false");
    if (fontUtf8) {
        equix_sb_append(&params, ",\"fontFamily\":");
        equix_sb_append_json_str(&params, fontUtf8);
    }
    equix_sb_append_printf(&params, ",\"fontSizePt\":%.2f}", g_equix.lastFontSizePt > 0 ? g_equix.lastFontSizePt : 11.0);
    free(fontUtf8);

    char *data = NULL, *err = NULL;
    bool ok = equix_webview_rpc("latexToOmml", params.data, &data, &err);
    equix_sb_free(&params);
    if (ok && data) {
        *outOoxml = equix_json_get_string(data, "ooxml");
        if (outDisplay) *outDisplay = equix_json_get_bool(data, "display", false);
    } else if (err) {
        equix_log("latexToOmml failed: %s", err);
    }
    free(data);
    free(err);
    return ok && *outOoxml != NULL;
}

static bool rpc_parse_mtef(const char *b64, const char *mode, char **outLatex, char **outOoxml) {
    if (outLatex) *outLatex = NULL;
    if (outOoxml) *outOoxml = NULL;
    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
    EquixStrBuf params;
    equix_sb_init(&params);
    equix_sb_append(&params, "{\"base64\":");
    equix_sb_append_json_str(&params, b64);
    equix_sb_append(&params, ",\"mode\":");
    equix_sb_append_json_str(&params, mode ? mode : "inline");
    if (fontUtf8) {
        equix_sb_append(&params, ",\"fontFamily\":");
        equix_sb_append_json_str(&params, fontUtf8);
    }
    equix_sb_append_printf(&params, ",\"fontSizePt\":%.2f}", g_equix.lastFontSizePt > 0 ? g_equix.lastFontSizePt : 11.0);
    free(fontUtf8);

    char *data = NULL, *err = NULL;
    bool ok = equix_webview_rpc("parseMtef", params.data, &data, &err);
    equix_sb_free(&params);
    if (ok && data) {
        if (outLatex) *outLatex = equix_json_get_string(data, "latex");
        if (outOoxml) *outOoxml = equix_json_get_string(data, "ooxml");
    } else if (err) {
        equix_log("parseMtef failed: %s", err);
    }
    free(data);
    free(err);
    return ok;
}

static bool convert_inline_shape_mathtype(IDispatch *shape, bool quiet) {
    LONG type = equix_disp_get_i4(shape, L"Type", -1);
    /* wdInlineShapeEmbeddedOLEObject == 1 */
    if (type != 1) return false;

    IDispatch *ole = equix_disp_get_dispatch(shape, L"OLEFormat");
    if (!ole) return false;
    char *progId = equix_disp_get_utf8(ole, L"ProgID");
    bool isMt = equix_is_mathtype_progid(progId);
    free(progId);
    IDispatch_Release(ole);
    if (!isMt) return false;

    IDispatch *range = equix_disp_get_dispatch(shape, L"Range");
    if (!range) return false;
    char *opc = get_range_omml_xml(range);
    char *b64 = equix_opc_extract_binary_base64(opc, "oleObject");
    free(opc);

    if (!b64) {
        if (!quiet) {
            MessageBoxW(g_equix.hostHwnd,
                        g_equix.isChinese
                            ? L"无法读取 MathType 公式的嵌入 OLE 二进制数据。"
                            : L"Could not locate embedded OLE binary data for MathType equation.",
                        L"Equix", MB_ICONWARNING);
        }
        IDispatch_Release(range);
        return false;
    }

    char *latex = NULL, *ooxml = NULL;
    bool ok = rpc_parse_mtef(b64, "inline", &latex, &ooxml);
    free(b64);

    if (ok && ooxml) {
        ok = insert_xml_into_target(range, ooxml);
    }
    free(latex);
    free(ooxml);
    IDispatch_Release(range);
    return ok;
}

void equix_word_insert_or_edit(const char *mode, bool tryEditSelection) {
    IDispatch *sel = get_word_selection();
    if (!sel) {
        MessageBoxW(g_equix.hostHwnd,
                    g_equix.isChinese ? L"当前没有打开的 Word 文档。" : L"No active Word document.",
                    L"Equix", MB_ICONWARNING);
        return;
    }

    char *initialLatex = NULL;
    const char *effectiveMode = mode ? mode : "inline";
    bool replaceRange = false;
    IDispatch *editRange = NULL;

    if (tryEditSelection) {
        /* 1. Check if selection contains an OMML equation */
        IDispatch *omaths = equix_disp_get_dispatch(sel, L"OMaths");
        if (omaths) {
            LONG cnt = equix_disp_get_i4(omaths, L"Count", 0);
            if (cnt > 0) {
                IDispatch *om = equix_disp_item_i4(omaths, 1);
                if (om) {
                    editRange = equix_disp_get_dispatch(om, L"Range");
                    if (editRange) {
                        char *xml = get_range_omml_xml(editRange);
                        bool isDisplay = false;
                        if (xml && rpc_omml_to_latex(xml, &initialLatex, &isDisplay)) {
                            effectiveMode = isDisplay ? "display" : "inline";
                            replaceRange = true;
                        }
                        free(xml);
                    }
                    IDispatch_Release(om);
                }
            }
            IDispatch_Release(omaths);
        }

        /* 2. Check if selection contains a legacy MathType OLE equation */
        if (!initialLatex) {
            IDispatch *shapes = equix_disp_get_dispatch(sel, L"InlineShapes");
            if (shapes) {
                LONG cnt = equix_disp_get_i4(shapes, L"Count", 0);
                if (cnt > 0) {
                    IDispatch *sh = equix_disp_item_i4(shapes, 1);
                    if (sh) {
                        IDispatch *ole = equix_disp_get_dispatch(sh, L"OLEFormat");
                        if (ole) {
                            char *progId = equix_disp_get_utf8(ole, L"ProgID");
                            if (equix_is_mathtype_progid(progId)) {
                                editRange = equix_disp_get_dispatch(sh, L"Range");
                                if (editRange) {
                                    char *opc = get_range_omml_xml(editRange);
                                    char *b64 = equix_opc_extract_binary_base64(opc, "oleObject");
                                    free(opc);
                                    if (b64) {
                                        rpc_parse_mtef(b64, "inline", &initialLatex, NULL);
                                        free(b64);
                                        if (initialLatex) replaceRange = true;
                                    }
                                }
                            }
                            free(progId);
                            IDispatch_Release(ole);
                        }
                        IDispatch_Release(sh);
                    }
                }
                IDispatch_Release(shapes);
            }
        }
    }

    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"word\",\"dialog\":\"equation\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"latex\":");
    equix_sb_append_json_str(&openMsg, initialLatex ? initialLatex : "");
    equix_sb_append(&openMsg, ",\"mode\":");
    equix_sb_append_json_str(&openMsg, effectiveMode);
    equix_sb_append(&openMsg, ",\"chapterPrefix\":");
    equix_sb_append(&openMsg, g_equix.chapterPrefix ? "true" : "false");
    if (fontUtf8) {
        equix_sb_append(&openMsg, ",\"fontFamily\":");
        equix_sb_append_json_str(&openMsg, fontUtf8);
    }
    equix_sb_append_printf(&openMsg, ",\"fontSizePt\":%.2f}", g_equix.lastFontSizePt > 0 ? g_equix.lastFontSizePt : 11.0);
    free(fontUtf8);
    free(initialLatex);

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);

    if (res) {
        char *ooxml = equix_json_get_string(res, "ooxml");
        char *chosenFont = equix_json_get_string(res, "fontFamily");
        double chosenSize = equix_json_get_number(res, "fontSizePt", g_equix.lastFontSizePt);
        g_equix.chapterPrefix = equix_json_get_bool(res, "chapterPrefix", g_equix.chapterPrefix);

        if (chosenFont && *chosenFont) {
            wchar_t *fw = equix_utf8_to_wide(chosenFont);
            if (fw) {
                wcsncpy(g_equix.lastFont, fw, 127);
                g_equix.lastFont[127] = L'\0';
                free(fw);
            }
        }
        if (chosenSize >= 6.0 && chosenSize <= 72.0) {
            g_equix.lastFontSizePt = chosenSize;
        }

        if (ooxml) {
            IDispatch *target = (replaceRange && editRange) ? editRange : sel;
            if (!insert_xml_into_target(target, ooxml)) {
                MessageBoxW(g_equix.hostHwnd,
                            g_equix.isChinese ? L"Word 未能接受生成的 OOXML 公式。" : L"Word rejected the generated OOXML equation.",
                            L"Equix", MB_ICONERROR);
            } else {
                char *submittedMode = equix_json_get_string(res, "mode");
                if (submittedMode && (strcmp(submittedMode, "right-numbered") == 0 ||
                                      strcmp(submittedMode, "left-numbered") == 0)) {
                    equix_word_update_numbers();
                }
                free(submittedMode);
            }
        }
        free(ooxml);
        free(chosenFont);
        free(res);
    }

    if (editRange) IDispatch_Release(editRange);
    IDispatch_Release(sel);
}

void equix_word_toggle_tex(void) {
    IDispatch *sel = get_word_selection();
    if (!sel) return;

    /* If selection contains an OMML equation -> convert to $...$ or $$...$$ */
    IDispatch *omaths = equix_disp_get_dispatch(sel, L"OMaths");
    if (omaths) {
        LONG cnt = equix_disp_get_i4(omaths, L"Count", 0);
        if (cnt > 0) {
            IDispatch *om = equix_disp_item_i4(omaths, 1);
            if (om) {
                IDispatch *range = equix_disp_get_dispatch(om, L"Range");
                if (range) {
                    char *xml = get_range_omml_xml(range);
                    char *latex = NULL;
                    bool isDisplay = false;
                    if (xml && rpc_omml_to_latex(xml, &latex, &isDisplay)) {
                        EquixStrBuf sb;
                        equix_sb_init(&sb);
                        if (isDisplay) equix_sb_append_printf(&sb, "$$%s$$", latex);
                        else equix_sb_append_printf(&sb, "$%s$", latex);
                        set_range_text(range, sb.data);
                        equix_sb_free(&sb);
                        free(latex);
                    }
                    free(xml);
                    IDispatch_Release(range);
                }
                IDispatch_Release(om);
            }
            IDispatch_Release(omaths);
            IDispatch_Release(sel);
            return;
        }
        IDispatch_Release(omaths);
    }

    /* Otherwise treat selected text as LaTeX -> convert to OMML */
    char *text = equix_disp_get_utf8(sel, L"Text");
    if (text) {
        /* Trim trailing CR/whitespace that Word appends to selections */
        size_t len = strlen(text);
        while (len > 0 && (text[len - 1] == '\r' || text[len - 1] == '\n' || text[len - 1] == ' ' || text[len - 1] == '\t')) {
            text[--len] = '\0';
        }
        if (len > 0) {
            char *ooxml = NULL;
            if (rpc_latex_to_ooxml(text, NULL, &ooxml, NULL) && ooxml) {
                insert_xml_into_target(sel, ooxml);
            }
            free(ooxml);
        }
        free(text);
    }
    IDispatch_Release(sel);
}

void equix_word_insert_crossref(void) {
    IDispatch *doc = get_active_doc();
    IDispatch *sel = get_word_selection();
    if (!doc || !sel) {
        if (doc) IDispatch_Release(doc);
        if (sel) IDispatch_Release(sel);
        return;
    }

    IDispatch *bookmarks = equix_disp_get_dispatch(doc, L"Bookmarks");
    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"word\",\"dialog\":\"crossref\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"bookmarks\":[");

    int added = 0;
    if (bookmarks) {
        LONG cnt = equix_disp_get_i4(bookmarks, L"Count", 0);
        for (LONG i = 1; i <= cnt; i++) {
            IDispatch *bm = equix_disp_item_i4(bookmarks, i);
            if (!bm) continue;
            char *name = equix_disp_get_utf8(bm, L"Name");
            if (name && strncmp(name, "EquixEq_", 8) == 0) {
                IDispatch *range = equix_disp_get_dispatch(bm, L"Range");
                char *txt = range ? equix_disp_get_utf8(range, L"Text") : NULL;
                if (added > 0) equix_sb_append_char(&openMsg, ',');
                equix_sb_append(&openMsg, "{\"name\":");
                equix_sb_append_json_str(&openMsg, name);
                equix_sb_append(&openMsg, ",\"text\":");
                equix_sb_append_json_str(&openMsg, txt ? txt : "(?)");
                equix_sb_append_char(&openMsg, '}');
                added++;
                free(txt);
                if (range) IDispatch_Release(range);
            }
            free(name);
            IDispatch_Release(bm);
        }
        IDispatch_Release(bookmarks);
    }
    equix_sb_append(&openMsg, "]}");

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);

    if (res) {
        char *ooxml = equix_json_get_string(res, "ooxml");
        if (ooxml) {
            if (insert_xml_into_target(sel, ooxml)) {
                equix_word_update_numbers();
            }
        }
        free(ooxml);
        free(res);
    }

    IDispatch_Release(sel);
    IDispatch_Release(doc);
}

void equix_word_update_numbers(void) {
    IDispatch *doc = get_active_doc();
    if (!doc) return;
    IDispatch *fields = equix_disp_get_dispatch(doc, L"Fields");
    if (fields) {
        equix_disp_invoke(fields, L"Update", DISPATCH_METHOD, 0, NULL, NULL);
        IDispatch_Release(fields);
    }
    /* Also update StoryRanges (tables, headers, footers) */
    IDispatch *stories = equix_disp_get_dispatch(doc, L"StoryRanges");
    if (stories) {
        LONG cnt = equix_disp_get_i4(stories, L"Count", 0);
        for (LONG i = 1; i <= cnt; i++) {
            IDispatch *st = equix_disp_item_i4(stories, i);
            if (!st) continue;
            IDispatch *sf = equix_disp_get_dispatch(st, L"Fields");
            if (sf) {
                equix_disp_invoke(sf, L"Update", DISPATCH_METHOD, 0, NULL, NULL);
                IDispatch_Release(sf);
            }
            IDispatch_Release(st);
        }
        IDispatch_Release(stories);
    }
    IDispatch_Release(doc);
}

void equix_word_format_equations(void) {
    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"word\",\"dialog\":\"format\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"fontFamily\":");
    equix_sb_append_json_str(&openMsg, fontUtf8 ? fontUtf8 : "Cambria Math");
    equix_sb_append_printf(&openMsg, ",\"fontSizePt\":%.2f,\"scope\":\"document\"}",
                           g_equix.lastFontSizePt > 0 ? g_equix.lastFontSizePt : 11.0);
    free(fontUtf8);

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);
    if (!res) return;

    char *font = equix_json_get_string(res, "fontFamily");
    double sizePt = equix_json_get_number(res, "fontSizePt", 11.0);
    char *scope = equix_json_get_string(res, "scope");
    free(res);

    IDispatch *root = (scope && strcmp(scope, "selection") == 0) ? get_word_selection() : get_active_doc();
    int updated = 0;
    if (root) {
        IDispatch *omaths = equix_disp_get_dispatch(root, L"OMaths");
        if (omaths) {
            LONG cnt = equix_disp_get_i4(omaths, L"Count", 0);
            for (LONG i = 1; i <= cnt; i++) {
                IDispatch *om = equix_disp_item_i4(omaths, i);
                if (!om) continue;
                IDispatch *range = equix_disp_get_dispatch(om, L"Range");
                if (range) {
                    IDispatch *f = equix_disp_get_dispatch(range, L"Font");
                    if (f) {
                        if (font && *font) equix_disp_put_bstr(f, L"Name", font);
                        if (sizePt >= 6.0 && sizePt <= 72.0) equix_disp_put_r4(f, L"Size", (float)sizePt);
                        updated++;
                        IDispatch_Release(f);
                    }
                    IDispatch_Release(range);
                }
                IDispatch_Release(om);
            }
            IDispatch_Release(omaths);
        }
        IDispatch_Release(root);
    }

    if (font && *font) {
        wchar_t *fw = equix_utf8_to_wide(font);
        if (fw) {
            wcsncpy(g_equix.lastFont, fw, 127);
            g_equix.lastFont[127] = L'\0';
            free(fw);
        }
    }
    if (sizePt >= 6.0 && sizePt <= 72.0) g_equix.lastFontSizePt = sizePt;

    wchar_t msg[128];
    if (g_equix.isChinese) {
        _snwprintf(msg, 128, L"已批量更新 %d 个公式的格式。", updated);
    } else {
        _snwprintf(msg, 128, L"Formatted %d equation(s).", updated);
    }
    MessageBoxW(g_equix.hostHwnd, msg, L"Equix", MB_OK | MB_ICONINFORMATION);

    free(font);
    free(scope);
}

void equix_word_convert_selected_mathtype(void) {
    IDispatch *sel = get_word_selection();
    if (!sel) return;
    IDispatch *shapes = equix_disp_get_dispatch(sel, L"InlineShapes");
    int converted = 0;
    if (shapes) {
        LONG cnt = equix_disp_get_i4(shapes, L"Count", 0);
        for (LONG i = cnt; i >= 1; i--) {
            IDispatch *sh = equix_disp_item_i4(shapes, i);
            if (!sh) continue;
            if (convert_inline_shape_mathtype(sh, false)) converted++;
            IDispatch_Release(sh);
        }
        IDispatch_Release(shapes);
    }
    IDispatch_Release(sel);
    wchar_t msg[128];
    if (g_equix.isChinese) {
        _snwprintf(msg, 128, L"已将 %d 个选中的 MathType 公式转换为 OMML。", converted);
    } else {
        _snwprintf(msg, 128, L"Converted %d MathType equation(s) to OMML.", converted);
    }
    MessageBoxW(g_equix.hostHwnd, msg, L"Equix", MB_OK | MB_ICONINFORMATION);
}

void equix_word_convert_all_mathtype(void) {
    IDispatch *doc = get_active_doc();
    if (!doc) return;
    IDispatch *shapes = equix_disp_get_dispatch(doc, L"InlineShapes");
    int converted = 0;
    if (shapes) {
        LONG cnt = equix_disp_get_i4(shapes, L"Count", 0);
        for (LONG i = cnt; i >= 1; i--) {
            IDispatch *sh = equix_disp_item_i4(shapes, i);
            if (!sh) continue;
            if (convert_inline_shape_mathtype(sh, true)) converted++;
            IDispatch_Release(sh);
        }
        IDispatch_Release(shapes);
    }
    IDispatch_Release(doc);
    wchar_t msg[128];
    if (g_equix.isChinese) {
        _snwprintf(msg, 128, L"已将全文 %d 个 MathType 公式转换为 OMML。", converted);
    } else {
        _snwprintf(msg, 128, L"Converted %d MathType equation(s) in document to OMML.", converted);
    }
    MessageBoxW(g_equix.hostHwnd, msg, L"Equix", MB_OK | MB_ICONINFORMATION);
}

/* --- Thread-local Hotkey Hook (Alt+\ and Ctrl+Alt+Q) --- */

static LRESULT CALLBACK msg_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_EQUIX_TOGGLE_TEX) {
        if (g_equix.host == EQUIX_HOST_POWERPOINT) equix_ppt_toggle_tex();
        else equix_word_toggle_tex();
        return 0;
    }
    if (msg == WM_EQUIX_INSERT_INLINE) {
        if (g_equix.host == EQUIX_HOST_POWERPOINT) equix_ppt_insert_omml(true);
        else equix_word_insert_or_edit("inline", false);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK kbd_hook_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && ((lp & (1L << 31)) == 0) && g_equix.msgHwnd) {
        bool altDown = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool ctrlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (altDown && !ctrlDown && wp == VK_OEM_5) { /* Alt+\ */
            PostMessageW(g_equix.msgHwnd, WM_EQUIX_TOGGLE_TEX, 0, 0);
            return 1;
        }
        if (altDown && ctrlDown && wp == 'Q') { /* Ctrl+Alt+Q */
            PostMessageW(g_equix.msgHwnd, WM_EQUIX_INSERT_INLINE, 0, 0);
            return 1;
        }
    }
    return CallNextHookEx(g_equix.kbdHook, code, wp, lp);
}

void equix_word_install_hotkeys(void) {
    if (g_equix.kbdHook) return;
    WNDCLASSEXW wc = { 0 };
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = msg_wnd_proc;
    wc.hInstance = g_hInstance;
    wc.lpszClassName = MSG_WND_CLASS;
    RegisterClassExW(&wc);

    g_equix.msgHwnd = CreateWindowExW(0, MSG_WND_CLASS, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, g_hInstance, NULL);
    g_equix.kbdHook = SetWindowsHookExW(WH_KEYBOARD, kbd_hook_proc, NULL, GetCurrentThreadId());
    equix_log("Word hotkeys installed (hook=%p)", (void *)g_equix.kbdHook);
}

void equix_word_remove_hotkeys(void) {
    if (g_equix.kbdHook) {
        UnhookWindowsHookEx(g_equix.kbdHook);
        g_equix.kbdHook = NULL;
    }
    if (g_equix.msgHwnd && IsWindow(g_equix.msgHwnd)) {
        DestroyWindow(g_equix.msgHwnd);
        g_equix.msgHwnd = NULL;
    }
}
