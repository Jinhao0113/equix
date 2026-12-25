#include "equix.h"

static const wchar_t *WORD_RIBBON_XML_ZH =
    L"<customUI xmlns=\"http://schemas.microsoft.com/office/2009/07/customui\">"
    L"  <ribbon>"
    L"    <tabs>"
    L"      <tab id=\"EquixWordTab\" label=\"Equix\">"
    L"        <group id=\"EquixInsertGroup\" label=\"插入公式\">"
    L"          <button id=\"BtnInline\" label=\"行内公式\" size=\"large\" imageMso=\"EquationInsertNew\" onAction=\"OnInsertInline\" screentip=\"插入行内公式 (Ctrl+Alt+Q)\" supertip=\"打开 Equix 公式编辑器并插入与正文同行对齐的原生 OMML 公式。\"/>"
    L"          <button id=\"BtnDisplay\" label=\"居中公式\" size=\"large\" imageMso=\"EquationProfessional\" onAction=\"OnInsertDisplay\" screentip=\"插入居中公式\" supertip=\"插入独立成行且居中排版的原生 OMML 公式。\"/>"
    L"          <button id=\"BtnRightNum\" label=\"右编号\" size=\"large\" imageMso=\"NumberingGallery\" onAction=\"OnInsertRightNumbered\" screentip=\"插入右编号公式\" supertip=\"使用无边框三列表格插入居中公式与右侧自动编号 (SEQ 域)。\"/>"
    L"          <button id=\"BtnLeftNum\" label=\"左编号\" size=\"large\" imageMso=\"AlignLeft\" onAction=\"OnInsertLeftNumbered\" screentip=\"插入左编号公式\" supertip=\"使用无边框三列表格插入左侧自动编号与居中公式。\"/>"
    L"          <button id=\"BtnEdit\" label=\"编辑选中\" size=\"large\" imageMso=\"EquationLinearFormat\" onAction=\"OnEditSelected\" screentip=\"编辑选中公式\" supertip=\"回读当前选中的 OMML 或旧版 MathType 公式并打开编辑器修改。\"/>"
    L"        </group>"
    L"        <group id=\"EquixNumGroup\" label=\"编号与引用\">"
    L"          <button id=\"BtnRef\" label=\"插入引用\" size=\"large\" imageMso=\"CrossReferenceInsert\" onAction=\"OnInsertRef\" screentip=\"插入公式交叉引用\" supertip=\"从文档已有的 Equix 编号公式中选择并插入可跳转的 REF 域。\"/>"
    L"          <button id=\"BtnUpdate\" label=\"更新编号\" size=\"large\" imageMso=\"FieldsUpdate\" onAction=\"OnUpdateNumbers\" screentip=\"更新所有编号与引用\" supertip=\"刷新文档正文和表格中的所有 SEQ、STYLEREF 和 REF 域。\"/>"
    L"          <toggleButton id=\"TglChapter\" label=\"章节前缀\" size=\"large\" imageMso=\"TableOfContentsGallery\" getPressed=\"GetChapterPrefix\" onAction=\"OnToggleChapterPrefix\" screentip=\"章节编号前缀\" supertip=\"开启后自动编号将使用“章节号.序号”格式 (STYLEREF 1 \\s)。\"/>"
    L"        </group>"
    L"        <group id=\"EquixTexGroup\" label=\"TeX 与格式\">"
    L"          <button id=\"BtnToggleTex\" label=\"切换 TeX\" size=\"large\" imageMso=\"ReplaceDialog\" onAction=\"OnToggleTeX\" screentip=\"切换 TeX / OMML (Alt+\\)\" supertip=\"将选中的 LaTeX 文本转为 Word 原生公式，或将公式还原为 $...$ / $$...$$。\"/>"
    L"          <button id=\"BtnFormat\" label=\"批量格式\" size=\"large\" imageMso=\"FontDialog\" onAction=\"OnFormatEquations\" screentip=\"批量设置公式样式\" supertip=\"统一修改选区或全文内 OMML 公式的字体与字号。\"/>"
    L"        </group>"
    L"        <group id=\"EquixMtGroup\" label=\"MathType 迁移\">"
    L"          <button id=\"BtnConvertSel\" label=\"转换选中\" size=\"large\" imageMso=\"Refresh\" onAction=\"OnConvertSelectedMathType\" screentip=\"转换选中的 MathType 公式\" supertip=\"将选区内的旧版 MathType OLE 对象解析并替换为可编辑的原生 OMML 公式。\"/>"
    L"          <button id=\"BtnConvertAll\" label=\"转换全文\" size=\"large\" imageMso=\"AcceptInvitation\" onAction=\"OnConvertAllMathType\" screentip=\"转换全文 MathType 公式\" supertip=\"批量将文档内全部旧版 MathType OLE 对象转为原生 OMML 公式。\"/>"
    L"        </group>"
    L"        <group id=\"EquixAboutGroup\" label=\"帮助\">"
    L"          <button id=\"BtnWordAbout\" label=\"关于 Equix\" size=\"large\" imageMso=\"Info\" onAction=\"OnAbout\" screentip=\"关于 Equix\" supertip=\"查看版本信息与常用快捷键。\"/>"
    L"        </group>"
    L"      </tab>"
    L"    </tabs>"
    L"  </ribbon>"
    L"</customUI>";

static const wchar_t *WORD_RIBBON_XML_EN =
    L"<customUI xmlns=\"http://schemas.microsoft.com/office/2009/07/customui\">"
    L"  <ribbon>"
    L"    <tabs>"
    L"      <tab id=\"EquixWordTab\" label=\"Equix\">"
    L"        <group id=\"EquixInsertGroup\" label=\"Insert\">"
    L"          <button id=\"BtnInline\" label=\"Inline\" size=\"large\" imageMso=\"EquationInsertNew\" onAction=\"OnInsertInline\" screentip=\"Insert Inline Equation (Ctrl+Alt+Q)\" supertip=\"Open Equix editor and insert an inline native OMML equation.\"/>"
    L"          <button id=\"BtnDisplay\" label=\"Display\" size=\"large\" imageMso=\"EquationProfessional\" onAction=\"OnInsertDisplay\" screentip=\"Insert Display Equation\" supertip=\"Insert a centered standalone native OMML equation.\"/>"
    L"          <button id=\"BtnRightNum\" label=\"Right-Num\" size=\"large\" imageMso=\"NumberingGallery\" onAction=\"OnInsertRightNumbered\" screentip=\"Insert Right-Numbered Equation\" supertip=\"Insert a centered equation with automatic right-aligned numbering.\"/>"
    L"          <button id=\"BtnLeftNum\" label=\"Left-Num\" size=\"large\" imageMso=\"AlignLeft\" onAction=\"OnInsertLeftNumbered\" screentip=\"Insert Left-Numbered Equation\" supertip=\"Insert a centered equation with automatic left-aligned numbering.\"/>"
    L"          <button id=\"BtnEdit\" label=\"Edit\" size=\"large\" imageMso=\"EquationLinearFormat\" onAction=\"OnEditSelected\" screentip=\"Edit Selected Equation\" supertip=\"Load the selected OMML or MathType equation into Equix.\"/>"
    L"        </group>"
    L"        <group id=\"EquixNumGroup\" label=\"Numbering\">"
    L"          <button id=\"BtnRef\" label=\"Insert Ref\" size=\"large\" imageMso=\"CrossReferenceInsert\" onAction=\"OnInsertRef\" screentip=\"Insert Cross-Reference\" supertip=\"Insert a hyperlinked REF field pointing to an Equix equation.\"/>"
    L"          <button id=\"BtnUpdate\" label=\"Update\" size=\"large\" imageMso=\"FieldsUpdate\" onAction=\"OnUpdateNumbers\" screentip=\"Update Numbers &amp; Refs\" supertip=\"Refresh all SEQ, STYLEREF, and REF fields in the document.\"/>"
    L"          <toggleButton id=\"TglChapter\" label=\"Chapter #\" size=\"large\" imageMso=\"TableOfContentsGallery\" getPressed=\"GetChapterPrefix\" onAction=\"OnToggleChapterPrefix\" screentip=\"Chapter Prefix\" supertip=\"Prefix equation numbers with the current Heading 1 number.\"/>"
    L"        </group>"
    L"        <group id=\"EquixTexGroup\" label=\"TeX &amp;&amp; Format\">"
    L"          <button id=\"BtnToggleTex\" label=\"Toggle TeX\" size=\"large\" imageMso=\"ReplaceDialog\" onAction=\"OnToggleTeX\" screentip=\"Toggle TeX / OMML (Alt+\\)\" supertip=\"Convert selected LaTeX text to OMML or vice versa.\"/>"
    L"          <button id=\"BtnFormat\" label=\"Format\" size=\"large\" imageMso=\"FontDialog\" onAction=\"OnFormatEquations\" screentip=\"Batch Format Equations\" supertip=\"Update font family and size for selected or all OMML equations.\"/>"
    L"        </group>"
    L"        <group id=\"EquixMtGroup\" label=\"MathType\">"
    L"          <button id=\"BtnConvertSel\" label=\"Convert One\" size=\"large\" imageMso=\"Refresh\" onAction=\"OnConvertSelectedMathType\" screentip=\"Convert Selected MathType\" supertip=\"Convert selected legacy MathType OLE object(s) to editable OMML.\"/>"
    L"          <button id=\"BtnConvertAll\" label=\"Convert All\" size=\"large\" imageMso=\"AcceptInvitation\" onAction=\"OnConvertAllMathType\" screentip=\"Convert All MathType\" supertip=\"Convert all legacy MathType OLE equations in this document to OMML.\"/>"
    L"        </group>"
    L"        <group id=\"EquixAboutGroup\" label=\"About\">"
    L"          <button id=\"BtnWordAbout\" label=\"About\" size=\"large\" imageMso=\"Info\" onAction=\"OnAbout\" screentip=\"About Equix\" supertip=\"Version details and keyboard shortcuts.\"/>"
    L"        </group>"
    L"      </tab>"
    L"    </tabs>"
    L"  </ribbon>"
    L"</customUI>";

static const wchar_t *PPT_RIBBON_XML_ZH =
    L"<customUI xmlns=\"http://schemas.microsoft.com/office/2009/07/customui\">"
    L"  <ribbon>"
    L"    <tabs>"
    L"      <tab id=\"EquixPptTab\" label=\"Equix\">"
    L"        <group id=\"EquixPptEqGroup\" label=\"插入公式\">"
    L"          <button id=\"BtnPptOmml\" label=\"原生公式\" size=\"large\" imageMso=\"EquationInsertNew\" onAction=\"OnPptInsertOmml\" screentip=\"插入可编辑原生公式 (OMML)\" supertip=\"插入 PowerPoint 原生可编辑数学公式对象（支持在任意电脑直接双击修改，兼容 Alt+\\）。\"/>"
    L"          <button id=\"BtnPptInline\" label=\"行内公式\" size=\"large\" imageMso=\"EquationProfessional\" onAction=\"OnPptInsertInline\" screentip=\"插入行内原生公式 (Ctrl+Alt+Q)\" supertip=\"在当前文本框光标处直接插入原生可编辑公式。\"/>"
    L"          <button id=\"BtnPptEdit\" label=\"编辑选中\" size=\"large\" imageMso=\"EquationLinearFormat\" onAction=\"OnPptEditSelected\" screentip=\"编辑选中的公式\" supertip=\"读取选中原生 OMML 公式（包括 PowerPoint 自带插入的公式）或 Equix 图片公式并打开编辑器修改。\"/>"
    L"        </group>"
    L"        <group id=\"EquixPptTexGroup\" label=\"TeX 与格式\">"
    L"          <button id=\"BtnPptToggleTex\" label=\"切换 TeX\" size=\"large\" imageMso=\"ReplaceDialog\" onAction=\"OnPptToggleTeX\" screentip=\"切换 TeX / 原生公式 (Alt+\\)\" supertip=\"将选中的 LaTeX 文本转为原生可编辑公式，或将原生公式还原为 LaTeX 源码。\"/>"
    L"          <button id=\"BtnPptFormat\" label=\"批量格式\" size=\"large\" imageMso=\"FontDialog\" onAction=\"OnPptFormatEquations\" screentip=\"批量设置公式格式\" supertip=\"统一修改当前幻灯片或整个演示文稿内原生公式的字体、字号与颜色。\"/>"
    L"        </group>"
    L"        <group id=\"EquixPptImgGroup\" label=\"图片导出\">"
    L"          <button id=\"BtnPptSvg\" label=\"矢量 SVG\" size=\"large\" imageMso=\"ShapesInsertGallery\" onAction=\"OnPptInsertEquation\" screentip=\"插入矢量 SVG 图片公式\" supertip=\"作为备选导出：插入可无损缩放且内置 LaTeX 标签的 SVG 图形。\"/>"
    L"          <button id=\"BtnPptPng\" label=\"高清 PNG\" size=\"large\" imageMso=\"PictureInsertFromFile\" onAction=\"OnPptInsertPng\" screentip=\"插入 600 DPI 透明 PNG 公式\" supertip=\"作为备选导出：插入适合跨设备展示的高清透明背景 PNG 图片。\"/>"
    L"        </group>"
    L"        <group id=\"EquixPptAboutGroup\" label=\"帮助\">"
    L"          <button id=\"BtnPptAbout\" label=\"关于 Equix\" size=\"large\" imageMso=\"Info\" onAction=\"OnAbout\" screentip=\"关于 Equix\" supertip=\"查看版本信息与常用快捷键。\"/>"
    L"        </group>"
    L"      </tab>"
    L"    </tabs>"
    L"  </ribbon>"
    L"</customUI>";

static const wchar_t *PPT_RIBBON_XML_EN =
    L"<customUI xmlns=\"http://schemas.microsoft.com/office/2009/07/customui\">"
    L"  <ribbon>"
    L"    <tabs>"
    L"      <tab id=\"EquixPptTab\" label=\"Equix\">"
    L"        <group id=\"EquixPptEqGroup\" label=\"Insert\">"
    L"          <button id=\"BtnPptOmml\" label=\"Equation\" size=\"large\" imageMso=\"EquationInsertNew\" onAction=\"OnPptInsertOmml\" screentip=\"Insert Native Equation (OMML)\" supertip=\"Insert a genuine editable native PowerPoint equation box.\"/>"
    L"          <button id=\"BtnPptInline\" label=\"Inline\" size=\"large\" imageMso=\"EquationProfessional\" onAction=\"OnPptInsertInline\" screentip=\"Insert Inline Equation (Ctrl+Alt+Q)\" supertip=\"Insert a native editable equation directly at the text cursor.\"/>"
    L"          <button id=\"BtnPptEdit\" label=\"Edit\" size=\"large\" imageMso=\"EquationLinearFormat\" onAction=\"OnPptEditSelected\" screentip=\"Edit Selected Equation\" supertip=\"Load any selected native OMML or Equix equation into the editor.\"/>"
    L"        </group>"
    L"        <group id=\"EquixPptTexGroup\" label=\"TeX &amp;&amp; Format\">"
    L"          <button id=\"BtnPptToggleTeX\" label=\"Toggle TeX\" size=\"large\" imageMso=\"ReplaceDialog\" onAction=\"OnPptToggleTeX\" screentip=\"Toggle TeX / Equation (Alt+\\)\" supertip=\"Convert selected LaTeX text into a native equation or vice versa.\"/>"
    L"          <button id=\"BtnPptFormat\" label=\"Format\" size=\"large\" imageMso=\"FontDialog\" onAction=\"OnPptFormatEquations\" screentip=\"Batch Format Equations\" supertip=\"Update font, size, and color for equations on the slide or entire deck.\"/>"
    L"        </group>"
    L"        <group id=\"EquixPptImgGroup\" label=\"Image\">"
    L"          <button id=\"BtnPptSvg\" label=\"Vector SVG\" size=\"large\" imageMso=\"ShapesInsertGallery\" onAction=\"OnPptInsertEquation\" screentip=\"Insert Vector SVG\" supertip=\"Fallback export: scalable vector SVG tagged with LaTeX source.\"/>"
    L"          <button id=\"BtnPptPng\" label=\"PNG (600)\" size=\"large\" imageMso=\"PictureInsertFromFile\" onAction=\"OnPptInsertPng\" screentip=\"Insert 600 DPI PNG\" supertip=\"Fallback export: transparent high-DPI PNG image.\"/>"
    L"        </group>"
    L"        <group id=\"EquixPptAboutGroup\" label=\"About\">"
    L"          <button id=\"BtnPptAbout\" label=\"About\" size=\"large\" imageMso=\"Info\" onAction=\"OnAbout\" screentip=\"About Equix\" supertip=\"Version details and keyboard shortcuts.\"/>"
    L"        </group>"
    L"      </tab>"
    L"    </tabs>"
    L"  </ribbon>"
    L"</customUI>";

const wchar_t *equix_ribbon_get_xml_ex(const wchar_t *ribbonId, bool isChinese) {
    bool isPpt = (ribbonId && wcsstr(ribbonId, L"PowerPoint") != NULL);
    if (isPpt) {
        return isChinese ? PPT_RIBBON_XML_ZH : PPT_RIBBON_XML_EN;
    }
    return isChinese ? WORD_RIBBON_XML_ZH : WORD_RIBBON_XML_EN;
}

const wchar_t *equix_ribbon_get_xml(const wchar_t *ribbonId) {
    return equix_ribbon_get_xml_ex(ribbonId, g_equix.isChinese);
}

typedef struct CallbackEntry {
    const wchar_t *name;
    DISPID dispId;
} CallbackEntry;

static const CallbackEntry g_callbacks[] = {
    { L"OnInsertInline",            CB_INSERT_INLINE },
    { L"OnInsertDisplay",           CB_INSERT_DISPLAY },
    { L"OnInsertRightNumbered",     CB_INSERT_RIGHT_NUM },
    { L"OnInsertLeftNumbered",      CB_INSERT_LEFT_NUM },
    { L"OnEditSelected",            CB_EDIT_SELECTED },
    { L"OnInsertRef",               CB_INSERT_REF },
    { L"OnUpdateNumbers",           CB_UPDATE_NUMBERS },
    { L"OnToggleChapterPrefix",     CB_TOGGLE_CHAPTER },
    { L"GetChapterPrefix",          CB_GET_CHAPTER_PRESSED },
    { L"OnToggleTeX",               CB_TOGGLE_TEX },
    { L"OnFormatEquations",         CB_FORMAT_EQUATIONS },
    { L"OnConvertSelectedMathType", CB_CONVERT_SELECTED_MT },
    { L"OnConvertAllMathType",      CB_CONVERT_ALL_MT },
    { L"OnPptInsertOmml",         CB_PPT_INSERT_OMML },
    { L"OnPptInsertInline",       CB_PPT_INSERT_INLINE },
    { L"OnPptToggleTeX",          CB_PPT_TOGGLE_TEX },
    { L"OnPptFormatEquations",    CB_PPT_FORMAT_EQUATIONS },
    { L"OnPptInsertEquation",     CB_PPT_INSERT_SVG },
    { L"OnPptInsertPng",          CB_PPT_INSERT_PNG },
    { L"OnPptEditSelected",       CB_PPT_EDIT_SELECTED },
    { L"OnAbout",                 CB_ABOUT }
};

HRESULT equix_ribbon_get_dispids(const wchar_t *name, DISPID *outId) {
    if (!name || !outId) return E_POINTER;
    for (size_t i = 0; i < sizeof(g_callbacks) / sizeof(g_callbacks[0]); i++) {
        if (_wcsicmp(name, g_callbacks[i].name) == 0) {
            *outId = g_callbacks[i].dispId;
            return S_OK;
        }
    }
    return DISP_E_UNKNOWNNAME;
}

HRESULT equix_ribbon_invoke(DISPID dispId, WORD flags, DISPPARAMS *params, VARIANT *result) {
    (void)flags;
#ifdef EQUIX_UNIT_TEST
    (void)params;
    if (result) VariantInit(result);
    return (dispId >= CB_INSERT_INLINE && dispId <= CB_ABOUT) ? S_OK : DISP_E_MEMBERNOTFOUND;
#else
    if (result) VariantInit(result);

    switch (dispId) {
        case CB_INSERT_INLINE:        equix_word_insert_or_edit("inline", false); return S_OK;
        case CB_INSERT_DISPLAY:       equix_word_insert_or_edit("display", false); return S_OK;
        case CB_INSERT_RIGHT_NUM:     equix_word_insert_or_edit("right-numbered", false); return S_OK;
        case CB_INSERT_LEFT_NUM:      equix_word_insert_or_edit("left-numbered", false); return S_OK;
        case CB_EDIT_SELECTED:        equix_word_insert_or_edit("inline", true); return S_OK;
        case CB_INSERT_REF:           equix_word_insert_crossref(); return S_OK;
        case CB_UPDATE_NUMBERS:       equix_word_update_numbers(); return S_OK;
        case CB_TOGGLE_CHAPTER:
            /* Office passes (control, pressed) in reverse order in rgvarg */
            if (params && params->cArgs >= 1) {
                VARIANT b;
                VariantInit(&b);
                if (SUCCEEDED(VariantChangeType(&b, &params->rgvarg[0], 0, VT_BOOL))) {
                    g_equix.chapterPrefix = (V_BOOL(&b) == VARIANT_TRUE);
                }
            } else {
                g_equix.chapterPrefix = !g_equix.chapterPrefix;
            }
            return S_OK;
        case CB_GET_CHAPTER_PRESSED:
            if (result) {
                V_VT(result) = VT_BOOL;
                V_BOOL(result) = g_equix.chapterPrefix ? VARIANT_TRUE : VARIANT_FALSE;
            }
            return S_OK;
        case CB_TOGGLE_TEX:           equix_word_toggle_tex(); return S_OK;
        case CB_FORMAT_EQUATIONS:     equix_word_format_equations(); return S_OK;
        case CB_CONVERT_SELECTED_MT:  equix_word_convert_selected_mathtype(); return S_OK;
        case CB_CONVERT_ALL_MT:       equix_word_convert_all_mathtype(); return S_OK;
        case CB_PPT_INSERT_OMML:      equix_ppt_insert_omml(false); return S_OK;
        case CB_PPT_INSERT_INLINE:    equix_ppt_insert_omml(true); return S_OK;
        case CB_PPT_TOGGLE_TEX:       equix_ppt_toggle_tex(); return S_OK;
        case CB_PPT_FORMAT_EQUATIONS: equix_ppt_format_equations(); return S_OK;
        case CB_PPT_INSERT_SVG:       equix_ppt_insert("svg"); return S_OK;
        case CB_PPT_INSERT_PNG:       equix_ppt_insert("png"); return S_OK;
        case CB_PPT_EDIT_SELECTED:    equix_ppt_edit_selected(); return S_OK;
        case CB_ABOUT:
            if (g_equix.isChinese) {
                MessageBoxW(
                    g_equix.hostHwnd,
                    L"Equix 0.2.0\n\n"
                    L"原生 x64 Microsoft Word 与 PowerPoint 公式插件。\n"
                    L"支持原生可编辑 OMML 公式（Word & PowerPoint）、矢量 SVG 与 600 DPI PNG。\n"
                    L"引擎：Edge WebView2 + MathLive + MathJax 3（完全离线）\n\n"
                    L"快捷键（Word / PowerPoint）：\n"
                    L"  Alt+\\         切换 TeX 与原生公式\n"
                    L"  Ctrl+Alt+Q    插入行内公式",
                    L"关于 Equix",
                    MB_OK | MB_ICONINFORMATION);
            } else {
                MessageBoxW(
                    g_equix.hostHwnd,
                    L"Equix 0.2.0\n\n"
                    L"Native x64 COM Add-in for Microsoft Word & PowerPoint.\n"
                    L"Native editable OMML equations (Word & PowerPoint), SVG, and 600 DPI PNG.\n"
                    L"Engine: Edge WebView2 + MathLive + MathJax 3 (100% offline)\n\n"
                    L"Shortcuts (Word & PowerPoint):\n"
                    L"  Alt+\\         Toggle TeX <-> Equation\n"
                    L"  Ctrl+Alt+Q    Insert Inline Equation",
                    L"About Equix",
                    MB_OK | MB_ICONINFORMATION);
            }
            return S_OK;
        default:
            return DISP_E_MEMBERNOTFOUND;
    }
#endif
}
