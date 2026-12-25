#include "equix.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static IDispatch *get_active_window(void) {
    if (!g_equix.app) return NULL;
    return equix_disp_get_dispatch(g_equix.app, L"ActiveWindow");
}

static IDispatch *get_selection(void) {
    IDispatch *win = get_active_window();
    if (!win) return NULL;
    IDispatch *sel = equix_disp_get_dispatch(win, L"Selection");
    IDispatch_Release(win);
    return sel;
}

static IDispatch *get_active_slide(void) {
    IDispatch *win = get_active_window();
    if (!win) return NULL;
    IDispatch *view = equix_disp_get_dispatch(win, L"View");
    IDispatch_Release(win);
    if (!view) return NULL;
    IDispatch *slide = equix_disp_get_dispatch(view, L"Slide");
    IDispatch_Release(view);
    return slide;
}

static IDispatch *get_selected_shape(void) {
    IDispatch *sel = get_selection();
    if (!sel) return NULL;
    IDispatch *range = equix_disp_get_dispatch(sel, L"ShapeRange");
    IDispatch_Release(sel);
    if (!range) return NULL;
    LONG cnt = equix_disp_get_i4(range, L"Count", 0);
    IDispatch *shape = (cnt > 0) ? equix_disp_item_i4(range, 1) : NULL;
    IDispatch_Release(range);
    return shape;
}

static char *shape_get_tag(IDispatch *shape, const char *key) {
    if (!shape || !key) return NULL;
    IDispatch *tags = equix_disp_get_dispatch(shape, L"Tags");
    if (!tags) return NULL;
    VARIANT arg, res;
    VariantInit(&arg);
    V_VT(&arg) = VT_BSTR;
    V_BSTR(&arg) = equix_utf8_to_bstr(key);
    HRESULT hr = equix_disp_invoke(tags, L"Item", DISPATCH_METHOD | DISPATCH_PROPERTYGET, 1, &arg, &res);
    VariantClear(&arg);
    IDispatch_Release(tags);
    if (FAILED(hr)) return NULL;
    char *out = NULL;
    if (V_VT(&res) == VT_BSTR && V_BSTR(&res) && SysStringLen(V_BSTR(&res)) > 0) {
        out = equix_bstr_to_utf8(V_BSTR(&res));
    }
    VariantClear(&res);
    return out;
}

static void shape_set_tag(IDispatch *shape, const char *key, const char *val) {
    if (!shape || !key || !val) return;
    IDispatch *tags = equix_disp_get_dispatch(shape, L"Tags");
    if (!tags) return;
    /* Add(Name, Value) -> COM reverse arg order */
    VARIANT args[2];
    VariantInit(&args[0]);
    VariantInit(&args[1]);
    V_VT(&args[0]) = VT_BSTR;
    V_BSTR(&args[0]) = equix_utf8_to_bstr(val);
    V_VT(&args[1]) = VT_BSTR;
    V_BSTR(&args[1]) = equix_utf8_to_bstr(key);
    equix_disp_invoke(tags, L"Add", DISPATCH_METHOD, 2, args, NULL);
    VariantClear(&args[0]);
    VariantClear(&args[1]);
    IDispatch_Release(tags);
}

static void tag_equation_shape(IDispatch *shape, const char *latex, const char *format,
                               const char *fontFamily, double fontSizePt, const char *color) {
    if (!shape) return;
    if (latex) {
        shape_set_tag(shape, "EQUIX_LATEX", latex);
        equix_disp_put_bstr(shape, L"AlternativeText", latex);
    }
    if (format) shape_set_tag(shape, "EQUIX_FORMAT", format);
    if (fontFamily && *fontFamily) shape_set_tag(shape, "EQUIX_FONT", fontFamily);
    if (color && *color) shape_set_tag(shape, "EQUIX_COLOR", color);
    char szBuf[32];
    snprintf(szBuf, sizeof(szBuf), "%.2f", fontSizePt > 0 ? fontSizePt : 28.0);
    shape_set_tag(shape, "EQUIX_FONTSIZE", szBuf);
}

static COLORREF parse_hex_rgb(const char *hex) {
    unsigned int r = 0, g = 0, b = 0;
    if (hex) {
        const char *p = (hex[0] == '#') ? hex + 1 : hex;
        if (sscanf(p, "%02x%02x%02x", &r, &g, &b) != 3) {
            r = g = b = 0;
        }
    }
    return RGB(r, g, b);
}

static char *read_clipboard_format_base64(const wchar_t *fmtName) {
    UINT fmt = RegisterClipboardFormatW(fmtName);
    if (!fmt) return NULL;
    if (!OpenClipboard(NULL)) return NULL;
    char *b64 = NULL;
    if (IsClipboardFormatAvailable(fmt)) {
        HANDLE hData = GetClipboardData(fmt);
        if (hData) {
            SIZE_T sz = GlobalSize(hData);
            const uint8_t *ptr = (const uint8_t *)GlobalLock(hData);
            if (ptr && sz > 0) {
                b64 = equix_base64_encode(ptr, (size_t)sz);
            }
            if (ptr) GlobalUnlock(hData);
        }
    }
    CloseClipboard();
    return b64;
}

static bool rpc_ppt_zip_to_latex(const char *b64Zip, char **outLatex, bool *outDisplay) {
    *outLatex = NULL;
    if (outDisplay) *outDisplay = false;
    if (!b64Zip || !*b64Zip) return false;

    EquixStrBuf params;
    equix_sb_init(&params);
    equix_sb_append(&params, "{\"base64\":");
    equix_sb_append_json_str(&params, b64Zip);
    equix_sb_append_char(&params, '}');

    char *data = NULL, *err = NULL;
    bool ok = equix_webview_rpc("pptZipToLatex", params.data, &data, &err);
    equix_sb_free(&params);
    if (ok && data) {
        *outLatex = equix_json_get_string(data, "latex");
        if (outDisplay) *outDisplay = equix_json_get_bool(data, "isDisplay", false);
    } else if (err) {
        equix_log("pptZipToLatex: %s", err);
    }
    free(data);
    free(err);
    return ok && *outLatex != NULL;
}

static bool rpc_latex_to_ppt_omml(const char *latex, bool display, const char *fontFamily,
                                  double fontSizePt, const char *color, char **outPptxB64, bool *outDisplay) {
    *outPptxB64 = NULL;
    if (outDisplay) *outDisplay = display;

    EquixStrBuf params;
    equix_sb_init(&params);
    equix_sb_append(&params, "{\"latex\":");
    equix_sb_append_json_str(&params, latex);
    equix_sb_append(&params, ",\"display\":");
    equix_sb_append(&params, display ? "true" : "false");
    equix_sb_append(&params, ",\"fontFamily\":");
    equix_sb_append_json_str(&params, (fontFamily && *fontFamily) ? fontFamily : "Cambria Math");
    equix_sb_append(&params, ",\"color\":");
    equix_sb_append_json_str(&params, (color && *color) ? color : "#000000");
    equix_sb_append_printf(&params, ",\"fontSizePt\":%.2f}", fontSizePt > 0 ? fontSizePt : 28.0);

    char *data = NULL, *err = NULL;
    bool ok = equix_webview_rpc("latexToPptOmml", params.data, &data, &err);
    equix_sb_free(&params);
    if (ok && data) {
        *outPptxB64 = equix_json_get_string(data, "pptxBase64");
        if (outDisplay) *outDisplay = equix_json_get_bool(data, "display", display);
    } else if (err) {
        equix_log("latexToPptOmml failed: %s", err);
    }
    free(data);
    free(err);
    return ok && *outPptxB64 != NULL;
}

static bool extract_latex_from_copied_clipboard(char **outLatex, bool *outDisplay) {
    const wchar_t *formats[] = { L"Art::GVML ClipFormat", L"Art::Text ClipFormat" };
    for (int i = 0; i < 2; i++) {
        char *b64 = read_clipboard_format_base64(formats[i]);
        if (b64) {
            bool ok = rpc_ppt_zip_to_latex(b64, outLatex, outDisplay);
            free(b64);
            if (ok) return true;
        }
    }
    return false;
}

static bool insert_ppt_native_omml(const char *pptxBase64, const char *latex, const char *fontFamily,
                                   double fontSizePt, const char *color, bool inlineMode,
                                   float leftPt, float topPt, IDispatch *replaceShape) {
    if (!pptxBase64 || !*pptxBase64 || !g_equix.app) return false;

    size_t binLen = 0;
    uint8_t *pptxBytes = equix_base64_decode(pptxBase64, &binLen);
    if (!pptxBytes || binLen < 64) {
        free(pptxBytes);
        return false;
    }

    wchar_t tempPath[MAX_PATH] = { 0 };
    bool wrote = equix_write_temp_file_bytes(L"pptx", pptxBytes, binLen, tempPath, MAX_PATH);
    free(pptxBytes);
    if (!wrote) return false;

    IDispatch *presentations = equix_disp_get_dispatch(g_equix.app, L"Presentations");
    if (!presentations) {
        DeleteFileW(tempPath);
        return false;
    }

    /* Presentations.Open(FileName, ReadOnly, Untitled, WithWindow) — reverse COM order */
    VARIANT openArgs[4];
    for (int i = 0; i < 4; i++) VariantInit(&openArgs[i]);
    V_VT(&openArgs[0]) = VT_I4; V_I4(&openArgs[0]) = 0;   /* WithWindow = msoFalse */
    V_VT(&openArgs[1]) = VT_I4; V_I4(&openArgs[1]) = 0;   /* Untitled   = msoFalse */
    V_VT(&openArgs[2]) = VT_I4; V_I4(&openArgs[2]) = -1;  /* ReadOnly   = msoTrue */
    V_VT(&openArgs[3]) = VT_BSTR; V_BSTR(&openArgs[3]) = SysAllocString(tempPath);

    VARIANT openRes;
    HRESULT hr = equix_disp_invoke(presentations, L"Open", DISPATCH_METHOD, 4, openArgs, &openRes);
    for (int i = 0; i < 4; i++) VariantClear(&openArgs[i]);
    IDispatch_Release(presentations);

    if (FAILED(hr) || V_VT(&openRes) != VT_DISPATCH || !V_DISPATCH(&openRes)) {
        equix_log_hr("Presentations.Open(temp pptx)", hr);
        VariantClear(&openRes);
        DeleteFileW(tempPath);
        return false;
    }

    IDispatch *tempPres = V_DISPATCH(&openRes);
    IDispatch_AddRef(tempPres);
    VariantClear(&openRes);

    bool copied = false;
    IDispatch *slides = equix_disp_get_dispatch(tempPres, L"Slides");
    if (slides) {
        IDispatch *srcSlide = equix_disp_item_i4(slides, 1);
        if (srcSlide) {
            IDispatch *srcShapes = equix_disp_get_dispatch(srcSlide, L"Shapes");
            if (srcShapes) {
                IDispatch *srcShape = equix_disp_item_i4(srcShapes, 1);
                if (srcShape) {
                    if (inlineMode) {
                        IDispatch *tf2 = equix_disp_get_dispatch(srcShape, L"TextFrame2");
                        if (tf2) {
                            IDispatch *tr2 = equix_disp_get_dispatch(tf2, L"TextRange");
                            if (tr2) {
                                copied = SUCCEEDED(equix_disp_invoke(tr2, L"Copy", DISPATCH_METHOD, 0, NULL, NULL));
                                IDispatch_Release(tr2);
                            }
                            IDispatch_Release(tf2);
                        }
                        if (!copied) {
                            IDispatch *tf = equix_disp_get_dispatch(srcShape, L"TextFrame");
                            if (tf) {
                                IDispatch *tr = equix_disp_get_dispatch(tf, L"TextRange");
                                if (tr) {
                                    copied = SUCCEEDED(equix_disp_invoke(tr, L"Copy", DISPATCH_METHOD, 0, NULL, NULL));
                                    IDispatch_Release(tr);
                                }
                                IDispatch_Release(tf);
                            }
                        }
                    } else {
                        copied = SUCCEEDED(equix_disp_invoke(srcShape, L"Copy", DISPATCH_METHOD, 0, NULL, NULL));
                    }
                    IDispatch_Release(srcShape);
                }
                IDispatch_Release(srcShapes);
            }
            IDispatch_Release(srcSlide);
        }
        IDispatch_Release(slides);
    }

    equix_disp_invoke(tempPres, L"Close", DISPATCH_METHOD, 0, NULL, NULL);
    IDispatch_Release(tempPres);
    DeleteFileW(tempPath);

    if (!copied) {
        equix_log("Failed to copy native OMML equation from temp PPTX");
        return false;
    }

    bool pasted = false;
    if (inlineMode) {
        IDispatch *sel = get_selection();
        if (sel) {
            IDispatch *tr2 = equix_disp_get_dispatch(sel, L"TextRange2");
            if (tr2) {
                pasted = SUCCEEDED(equix_disp_invoke(tr2, L"Paste", DISPATCH_METHOD, 0, NULL, NULL));
                IDispatch_Release(tr2);
            }
            if (!pasted) {
                IDispatch *tr = equix_disp_get_dispatch(sel, L"TextRange");
                if (tr) {
                    pasted = SUCCEEDED(equix_disp_invoke(tr, L"Paste", DISPATCH_METHOD, 0, NULL, NULL));
                    IDispatch_Release(tr);
                }
            }
            IDispatch_Release(sel);
        }
    } else {
        IDispatch *targetSlide = get_active_slide();
        if (targetSlide) {
            IDispatch *shapes = equix_disp_get_dispatch(targetSlide, L"Shapes");
            if (shapes) {
                VARIANT pasteRes;
                hr = equix_disp_invoke(shapes, L"Paste", DISPATCH_METHOD, 0, NULL, &pasteRes);
                if (SUCCEEDED(hr) && V_VT(&pasteRes) == VT_DISPATCH && V_DISPATCH(&pasteRes)) {
                    IDispatch *pastedRange = V_DISPATCH(&pasteRes);
                    LONG pcnt = equix_disp_get_i4(pastedRange, L"Count", 0);
                    IDispatch *newShape = (pcnt > 0) ? equix_disp_item_i4(pastedRange, 1) : NULL;
                    if (newShape) {
                        equix_disp_put_r4(newShape, L"Left", leftPt);
                        equix_disp_put_r4(newShape, L"Top", topPt);
                        tag_equation_shape(newShape, latex, "omml", fontFamily, fontSizePt, color);
                        IDispatch_Release(newShape);
                    }
                    pasted = true;
                    if (replaceShape) {
                        equix_disp_invoke(replaceShape, L"Delete", DISPATCH_METHOD, 0, NULL, NULL);
                    }
                } else {
                    equix_log_hr("Shapes.Paste", hr);
                }
                VariantClear(&pasteRes);
                IDispatch_Release(shapes);
            }
            IDispatch_Release(targetSlide);
        }
    }

    return pasted;
}

static void insert_ppt_asset_from_result(const char *resJson, bool inlineMode,
                                         float leftPt, float topPt, IDispatch *replaceShape) {
    char *format = equix_json_get_string(resJson, "format");
    char *latex = equix_json_get_string(resJson, "latex");
    char *fontFamily = equix_json_get_string(resJson, "fontFamily");
    char *color = equix_json_get_string(resJson, "color");
    double fontSizePt = equix_json_get_number(resJson, "fontSizePt", 28.0);
    double widthPt = equix_json_get_number(resJson, "widthPt", -1.0);

    if (!format || strcmp(format, "omml") == 0) {
        char *pptxB64 = equix_json_get_string(resJson, "pptxBase64");
        bool ok = insert_ppt_native_omml(pptxB64, latex, fontFamily, fontSizePt, color,
                                         inlineMode, leftPt, topPt, replaceShape);
        free(pptxB64);
        if (!ok) {
            MessageBoxW(g_equix.hostHwnd,
                        g_equix.isChinese
                            ? L"插入原生 OMML 公式失败，请确认当前已打开幻灯片编辑视图（或改用矢量 SVG 格式）。"
                            : L"Failed to insert native OMML equation. Make sure a slide is active (or try Vector SVG).",
                        L"Equix", MB_ICONERROR);
        }
        free(format);
        free(latex);
        free(fontFamily);
        free(color);
        return;
    }

    wchar_t tempPath[MAX_PATH] = { 0 };
    bool wrote = false;

    if (strcmp(format, "png") == 0) {
        char *b64 = equix_json_get_string(resJson, "pngBase64");
        if (b64) {
            size_t len = 0;
            uint8_t *bytes = equix_base64_decode(b64, &len);
            if (bytes && len > 0) {
                wrote = equix_write_temp_file_bytes(L"png", bytes, len, tempPath, MAX_PATH);
            }
            free(bytes);
            free(b64);
        }
    } else {
        char *svg = equix_json_get_string(resJson, "svg");
        if (svg) {
            wrote = equix_write_temp_file_utf8(L"svg", svg, tempPath, MAX_PATH);
            free(svg);
        }
    }

    if (!wrote) {
        MessageBoxW(g_equix.hostHwnd,
                    g_equix.isChinese ? L"写入临时公式图片失败。" : L"Failed to write temporary equation image.",
                    L"Equix", MB_ICONERROR);
        free(format);
        free(latex);
        free(fontFamily);
        free(color);
        return;
    }

    IDispatch *slide = get_active_slide();
    if (slide) {
        IDispatch *shapes = equix_disp_get_dispatch(slide, L"Shapes");
        if (shapes) {
            /* Shapes.AddPicture(FileName, LinkToFile, SaveWithDocument, Left, Top, Width, Height)
               COM DISPPARAMS order is reversed (arg 0 = Height, arg 6 = FileName). */
            VARIANT args[7];
            for (int i = 0; i < 7; i++) VariantInit(&args[i]);
            V_VT(&args[0]) = VT_R4; V_R4(&args[0]) = -1.0f; /* preserve aspect ratio */
            V_VT(&args[1]) = VT_R4; V_R4(&args[1]) = (widthPt > 0) ? (float)widthPt : -1.0f;
            V_VT(&args[2]) = VT_R4; V_R4(&args[2]) = topPt;
            V_VT(&args[3]) = VT_R4; V_R4(&args[3]) = leftPt;
            V_VT(&args[4]) = VT_I4; V_I4(&args[4]) = -1; /* msoTrue SaveWithDocument */
            V_VT(&args[5]) = VT_I4; V_I4(&args[5]) = 0;  /* msoFalse LinkToFile */
            V_VT(&args[6]) = VT_BSTR; V_BSTR(&args[6]) = SysAllocString(tempPath);

            VARIANT out;
            HRESULT hr = equix_disp_invoke(shapes, L"AddPicture", DISPATCH_METHOD, 7, args, &out);
            for (int i = 0; i < 7; i++) VariantClear(&args[i]);

            if (SUCCEEDED(hr) && V_VT(&out) == VT_DISPATCH && V_DISPATCH(&out)) {
                IDispatch *newShape = V_DISPATCH(&out);
                tag_equation_shape(newShape, latex, format, fontFamily, fontSizePt, color);
                if (replaceShape) {
                    equix_disp_invoke(replaceShape, L"Delete", DISPATCH_METHOD, 0, NULL, NULL);
                }
            }
            VariantClear(&out);
            IDispatch_Release(shapes);
        }
        IDispatch_Release(slide);
    }

    DeleteFileW(tempPath);
    free(format);
    free(latex);
    free(fontFamily);
    free(color);
}

static bool is_text_selection_active(void) {
    IDispatch *sel = get_selection();
    if (!sel) return false;
    LONG t = equix_disp_get_i4(sel, L"Type", 0);
    IDispatch_Release(sel);
    return (t == 3); /* ppSelectionText */
}

void equix_ppt_insert_omml(bool forceInline) {
    bool inlineMode = forceInline || is_text_selection_active();
    double sizePt = 28.0;
    if (inlineMode) {
        IDispatch *sel = get_selection();
        if (sel) {
            IDispatch *tr2 = equix_disp_get_dispatch(sel, L"TextRange2");
            if (tr2) {
                IDispatch *font = equix_disp_get_dispatch(tr2, L"Font");
                if (font) {
                    float fsz = equix_disp_get_r4(font, L"Size", 24.0f);
                    if (fsz >= 8.0f && fsz <= 144.0f) sizePt = (double)fsz;
                    IDispatch_Release(font);
                }
                IDispatch_Release(tr2);
            }
            IDispatch_Release(sel);
        }
    }

    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"powerpoint\",\"dialog\":\"equation\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"format\":\"omml\",\"display\":");
    equix_sb_append(&openMsg, inlineMode ? "false" : "true");
    equix_sb_append(&openMsg, ",\"fontFamily\":");
    equix_sb_append_json_str(&openMsg, fontUtf8 ? fontUtf8 : "Cambria Math");
    equix_sb_append_printf(&openMsg, ",\"color\":\"#000000\",\"fontSizePt\":%.2f,\"latex\":\"\"}", sizePt);
    free(fontUtf8);

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);
    if (!res) return;

    insert_ppt_asset_from_result(res, inlineMode, 120.0f, 120.0f, NULL);
    free(res);
}

void equix_ppt_insert(const char *format) {
    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"powerpoint\",\"dialog\":\"equation\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"format\":");
    equix_sb_append_json_str(&openMsg, (format && strcmp(format, "png") == 0) ? "png" : "svg");
    equix_sb_append(&openMsg, ",\"display\":true,\"color\":\"#000000\",\"fontSizePt\":28,\"latex\":\"\"}");

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);
    if (!res) return;

    insert_ppt_asset_from_result(res, false, 120.0f, 120.0f, NULL);
    free(res);
}

void equix_ppt_edit_selected(void) {
    IDispatch *sel = get_selection();
    LONG selType = sel ? equix_disp_get_i4(sel, L"Type", 0) : 0;

    /* Case 1: Cursor / selection inside a text box (ppSelectionText == 3) */
    if (sel && selType == 3) {
        char *latex = NULL;
        bool isDisplay = false;
        IDispatch *tr2 = equix_disp_get_dispatch(sel, L"TextRange2");
        if (tr2) {
            equix_disp_invoke(tr2, L"Copy", DISPATCH_METHOD, 0, NULL, NULL);
            extract_latex_from_copied_clipboard(&latex, &isDisplay);
            IDispatch_Release(tr2);
        }
        IDispatch_Release(sel);
        if (!latex) {
            MessageBoxW(g_equix.hostHwnd,
                        g_equix.isChinese
                            ? L"未能从当前选中文本中识别到原生公式，请选中完整公式后再试。"
                            : L"No native equation found in the selected text.",
                        L"Equix", MB_ICONINFORMATION);
            return;
        }
        EquixStrBuf openMsg;
        equix_sb_init(&openMsg);
        equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"powerpoint\",\"dialog\":\"equation\",\"lang\":");
        equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
        equix_sb_append(&openMsg, ",\"format\":\"omml\",\"display\":");
        equix_sb_append(&openMsg, isDisplay ? "true" : "false");
        equix_sb_append(&openMsg, ",\"latex\":");
        equix_sb_append_json_str(&openMsg, latex);
        equix_sb_append(&openMsg, ",\"color\":\"#000000\",\"fontSizePt\":24}");
        free(latex);

        char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
        equix_sb_free(&openMsg);
        if (res) {
            insert_ppt_asset_from_result(res, true, 0.0f, 0.0f, NULL);
            free(res);
        }
        return;
    }
    if (sel) IDispatch_Release(sel);

    /* Case 2: Shape selected (ppSelectionShapes == 2) */
    IDispatch *shape = get_selected_shape();
    if (!shape) {
        MessageBoxW(g_equix.hostHwnd,
                    g_equix.isChinese ? L"请先在幻灯片中选中一个公式或文本框内的公式。" : L"Please select an equation shape or equation text first.",
                    L"Equix", MB_ICONINFORMATION);
        return;
    }

    char *latex = NULL;
    bool isDisplay = true;
    char *format = shape_get_tag(shape, "EQUIX_FORMAT");
    /* Try live extraction from Art::GVML ClipFormat first so native PPT equations always round-trip */
    if (SUCCEEDED(equix_disp_invoke(shape, L"Copy", DISPATCH_METHOD, 0, NULL, NULL))) {
        if (extract_latex_from_copied_clipboard(&latex, &isDisplay)) {
            if (!format) format = equix_strdup("omml");
        }
    }
    if (!latex) {
        latex = shape_get_tag(shape, "EQUIX_LATEX");
    }

    if (!latex) {
        free(format);
        IDispatch_Release(shape);
        MessageBoxW(g_equix.hostHwnd,
                    g_equix.isChinese ? L"当前选中的对象不是 Equix 或原生数学公式。" : L"The selected object is not a native or Equix equation.",
                    L"Equix", MB_ICONINFORMATION);
        return;
    }

    char *color = shape_get_tag(shape, "EQUIX_COLOR");
    char *font = shape_get_tag(shape, "EQUIX_FONT");
    char *sizeStr = shape_get_tag(shape, "EQUIX_FONTSIZE");
    double fontSizePt = sizeStr ? atof(sizeStr) : 28.0;
    float leftPt = equix_disp_get_r4(shape, L"Left", 120.0f);
    float topPt = equix_disp_get_r4(shape, L"Top", 120.0f);

    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"powerpoint\",\"dialog\":\"equation\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"latex\":");
    equix_sb_append_json_str(&openMsg, latex);
    equix_sb_append(&openMsg, ",\"color\":");
    equix_sb_append_json_str(&openMsg, color ? color : "#000000");
    equix_sb_append(&openMsg, ",\"fontFamily\":");
    equix_sb_append_json_str(&openMsg, font ? font : "Cambria Math");
    equix_sb_append(&openMsg, ",\"format\":");
    equix_sb_append_json_str(&openMsg, format ? format : "omml");
    equix_sb_append(&openMsg, ",\"display\":");
    equix_sb_append(&openMsg, isDisplay ? "true" : "false");
    equix_sb_append_printf(&openMsg, ",\"fontSizePt\":%.2f}", fontSizePt > 0 ? fontSizePt : 28.0);

    free(latex);
    free(color);
    free(font);
    free(format);
    free(sizeStr);

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);
    if (res) {
        insert_ppt_asset_from_result(res, false, leftPt, topPt, shape);
        free(res);
    }

    IDispatch_Release(shape);
}

void equix_ppt_toggle_tex(void) {
    IDispatch *sel = get_selection();
    if (!sel) return;
    LONG selType = equix_disp_get_i4(sel, L"Type", 0);

    /* Case 1: Text selection (ppSelectionText == 3) */
    if (selType == 3) {
        IDispatch *tr2 = equix_disp_get_dispatch(sel, L"TextRange2");
        if (tr2) {
            /* Try OMML -> LaTeX first */
            equix_disp_invoke(tr2, L"Copy", DISPATCH_METHOD, 0, NULL, NULL);
            char *latex = NULL;
            bool isDisplay = false;
            if (extract_latex_from_copied_clipboard(&latex, &isDisplay) && latex) {
                EquixStrBuf sb;
                equix_sb_init(&sb);
                if (isDisplay) equix_sb_append_printf(&sb, "$$%s$$", latex);
                else equix_sb_append_printf(&sb, "$%s$", latex);
                equix_disp_put_bstr(tr2, L"Text", sb.data);
                equix_sb_free(&sb);
                free(latex);
            } else {
                /* Otherwise LaTeX text -> inline native OMML */
                char *text = equix_disp_get_utf8(tr2, L"Text");
                double fontSizePt = 24.0;
                IDispatch *font = equix_disp_get_dispatch(tr2, L"Font");
                if (font) {
                    float fsz = equix_disp_get_r4(font, L"Size", 24.0f);
                    if (fsz >= 8.0f && fsz <= 144.0f) fontSizePt = (double)fsz;
                    IDispatch_Release(font);
                }
                if (text) {
                    size_t len = strlen(text);
                    while (len > 0 && (text[len - 1] == '\r' || text[len - 1] == '\n' || text[len - 1] == ' ' || text[len - 1] == '\t')) {
                        text[--len] = '\0';
                    }
                    if (len > 0) {
                        char *pptxB64 = NULL;
                        bool outDisp = false;
                        char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
                        if (rpc_latex_to_ppt_omml(text, false, fontUtf8, fontSizePt, "#000000", &pptxB64, &outDisp) && pptxB64) {
                            insert_ppt_native_omml(pptxB64, text, fontUtf8, fontSizePt, "#000000", true, 0.0f, 0.0f, NULL);
                        }
                        free(fontUtf8);
                        free(pptxB64);
                    }
                    free(text);
                }
            }
            IDispatch_Release(tr2);
        }
        IDispatch_Release(sel);
        return;
    }
    IDispatch_Release(sel);

    /* Case 2: Shape selection (ppSelectionShapes == 2) */
    IDispatch *shape = get_selected_shape();
    if (!shape) return;
    float leftPt = equix_disp_get_r4(shape, L"Left", 120.0f);
    float topPt = equix_disp_get_r4(shape, L"Top", 120.0f);

    if (SUCCEEDED(equix_disp_invoke(shape, L"Copy", DISPATCH_METHOD, 0, NULL, NULL))) {
        char *latex = NULL;
        bool isDisplay = true;
        if (extract_latex_from_copied_clipboard(&latex, &isDisplay) && latex) {
            IDispatch *tf2 = equix_disp_get_dispatch(shape, L"TextFrame2");
            if (tf2) {
                IDispatch *tr2 = equix_disp_get_dispatch(tf2, L"TextRange");
                if (tr2) {
                    EquixStrBuf sb;
                    equix_sb_init(&sb);
                    equix_sb_append_printf(&sb, "$$%s$$", latex);
                    equix_disp_put_bstr(tr2, L"Text", sb.data);
                    equix_sb_free(&sb);
                    IDispatch_Release(tr2);
                }
                IDispatch_Release(tf2);
            }
            free(latex);
            IDispatch_Release(shape);
            return;
        }
    }

    /* Fallback: plain LaTeX shape -> convert to native OMML box */
    IDispatch *tf2 = equix_disp_get_dispatch(shape, L"TextFrame2");
    if (tf2) {
        IDispatch *tr2 = equix_disp_get_dispatch(tf2, L"TextRange");
        if (tr2) {
            char *text = equix_disp_get_utf8(tr2, L"Text");
            if (text && *text) {
                size_t len = strlen(text);
                while (len > 0 && (text[len - 1] == '\r' || text[len - 1] == '\n' || text[len - 1] == ' ' || text[len - 1] == '\t')) {
                    text[--len] = '\0';
                }
                if (len > 0) {
                    double fontSizePt = 28.0;
                    IDispatch *font = equix_disp_get_dispatch(tr2, L"Font");
                    if (font) {
                        float fsz = equix_disp_get_r4(font, L"Size", 28.0f);
                        if (fsz >= 8.0f && fsz <= 144.0f) fontSizePt = (double)fsz;
                        IDispatch_Release(font);
                    }
                    char *pptxB64 = NULL;
                    bool outDisp = true;
                    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
                    if (rpc_latex_to_ppt_omml(text, true, fontUtf8, fontSizePt, "#000000", &pptxB64, &outDisp) && pptxB64) {
                        insert_ppt_native_omml(pptxB64, text, fontUtf8, fontSizePt, "#000000", false, leftPt, topPt, shape);
                    }
                    free(fontUtf8);
                    free(pptxB64);
                }
            }
            free(text);
            IDispatch_Release(tr2);
        }
        IDispatch_Release(tf2);
    }
    IDispatch_Release(shape);
}

static bool shape_is_equation(IDispatch *shape) {
    char *fmt = shape_get_tag(shape, "EQUIX_FORMAT");
    if (fmt && strcmp(fmt, "omml") == 0) {
        free(fmt);
        return true;
    }
    free(fmt);

    IDispatch *tf2 = equix_disp_get_dispatch(shape, L"TextFrame2");
    if (!tf2) return false;
    bool hasMath = false;
    IDispatch *tr2 = equix_disp_get_dispatch(tf2, L"TextRange");
    if (tr2) {
        IDispatch *mz = equix_disp_get_dispatch(tr2, L"MathZones");
        if (mz) {
            hasMath = (equix_disp_get_i4(mz, L"Count", 0) > 0);
            IDispatch_Release(mz);
        }
        IDispatch_Release(tr2);
    }
    IDispatch_Release(tf2);
    return hasMath;
}

static int format_slide_equations(IDispatch *slide, const char *fontFamily, double sizePt, const char *color) {
    int updated = 0;
    COLORREF rgb = parse_hex_rgb(color);
    IDispatch *shapes = equix_disp_get_dispatch(slide, L"Shapes");
    if (!shapes) return 0;
    LONG cnt = equix_disp_get_i4(shapes, L"Count", 0);
    for (LONG i = 1; i <= cnt; i++) {
        IDispatch *sh = equix_disp_item_i4(shapes, i);
        if (!sh) continue;
        if (shape_is_equation(sh)) {
            IDispatch *tf2 = equix_disp_get_dispatch(sh, L"TextFrame2");
            if (tf2) {
                IDispatch *tr2 = equix_disp_get_dispatch(tf2, L"TextRange");
                if (tr2) {
                    IDispatch *font = equix_disp_get_dispatch(tr2, L"Font");
                    if (font) {
                        if (fontFamily && *fontFamily) equix_disp_put_bstr(font, L"Name", fontFamily);
                        if (sizePt >= 6.0 && sizePt <= 144.0) equix_disp_put_r4(font, L"Size", (float)sizePt);
                        if (color && *color) {
                            IDispatch *fill = equix_disp_get_dispatch(font, L"Fill");
                            if (fill) {
                                IDispatch *fc = equix_disp_get_dispatch(fill, L"ForeColor");
                                if (fc) {
                                    equix_disp_put_i4(fc, L"RGB", (LONG)rgb);
                                    IDispatch_Release(fc);
                                }
                                IDispatch_Release(fill);
                            }
                        }
                        if (fontFamily && *fontFamily) shape_set_tag(sh, "EQUIX_FONT", fontFamily);
                        if (color && *color) shape_set_tag(sh, "EQUIX_COLOR", color);
                        char szBuf[32];
                        snprintf(szBuf, sizeof(szBuf), "%.2f", sizePt);
                        shape_set_tag(sh, "EQUIX_FONTSIZE", szBuf);
                        updated++;
                        IDispatch_Release(font);
                    }
                    IDispatch_Release(tr2);
                }
                IDispatch_Release(tf2);
            }
        }
        IDispatch_Release(sh);
    }
    IDispatch_Release(shapes);
    return updated;
}

void equix_ppt_format_equations(void) {
    char *fontUtf8 = equix_wide_to_utf8(g_equix.lastFont);
    EquixStrBuf openMsg;
    equix_sb_init(&openMsg);
    equix_sb_append(&openMsg, "{\"type\":\"open\",\"host\":\"powerpoint\",\"dialog\":\"format\",\"lang\":");
    equix_sb_append_json_str(&openMsg, g_equix.isChinese ? "zh" : "en");
    equix_sb_append(&openMsg, ",\"fontFamily\":");
    equix_sb_append_json_str(&openMsg, fontUtf8 ? fontUtf8 : "Cambria Math");
    equix_sb_append(&openMsg, ",\"fontSizePt\":28,\"color\":\"#000000\",\"scope\":\"presentation\"}");
    free(fontUtf8);

    char *res = equix_webview_open_dialog(g_equix.hostHwnd, openMsg.data);
    equix_sb_free(&openMsg);
    if (!res) return;

    char *font = equix_json_get_string(res, "fontFamily");
    double sizePt = equix_json_get_number(res, "fontSizePt", 28.0);
    char *color = equix_json_get_string(res, "color");
    char *scope = equix_json_get_string(res, "scope");
    free(res);

    int updated = 0;
    if (scope && strcmp(scope, "slide") == 0) {
        IDispatch *slide = get_active_slide();
        if (slide) {
            updated += format_slide_equations(slide, font, sizePt, color);
            IDispatch_Release(slide);
        }
    } else if (g_equix.app) {
        IDispatch *pres = equix_disp_get_dispatch(g_equix.app, L"ActivePresentation");
        if (pres) {
            IDispatch *slides = equix_disp_get_dispatch(pres, L"Slides");
            if (slides) {
                LONG cnt = equix_disp_get_i4(slides, L"Count", 0);
                for (LONG i = 1; i <= cnt; i++) {
                    IDispatch *slide = equix_disp_item_i4(slides, i);
                    if (slide) {
                        updated += format_slide_equations(slide, font, sizePt, color);
                        IDispatch_Release(slide);
                    }
                }
                IDispatch_Release(slides);
            }
            IDispatch_Release(pres);
        }
    }

    wchar_t msg[128];
    if (g_equix.isChinese) {
        _snwprintf(msg, 128, L"已批量更新 %d 个幻灯片公式的格式。", updated);
    } else {
        _snwprintf(msg, 128, L"Formatted %d PowerPoint equation(s).", updated);
    }
    MessageBoxW(g_equix.hostHwnd, msg, L"Equix", MB_OK | MB_ICONINFORMATION);

    free(font);
    free(color);
    free(scope);
}
