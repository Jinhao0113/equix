#include "equix.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_json(void) {
    const char *sample =
        "{\"type\":\"submit\",\"latex\":\"\\\\frac{\\\\alpha}{\\\\beta}\","
        "\"ok\":true,\"size\":14.5,\"nested\":{\"a\":1,\"b\":\"hi\"}}";

    char *t = equix_json_get_string(sample, "type");
    assert(t && strcmp(t, "submit") == 0);
    free(t);

    char *l = equix_json_get_string(sample, "latex");
    assert(l && strcmp(l, "\\frac{\\alpha}{\\beta}") == 0);
    free(l);

    assert(equix_json_get_bool(sample, "ok", false) == true);
    assert(equix_json_get_number(sample, "size", 0.0) == 14.5);

    char *n = equix_json_get_raw(sample, "nested");
    assert(n && strcmp(n, "{\"a\":1,\"b\":\"hi\"}") == 0);
    free(n);

    /* Unicode escape & surrogate pair */
    const char *uni = "{\"sym\":\"\\u03b1\\u0020\\ud835\\udc45\"}";
    char *s = equix_json_get_string(uni, "sym");
    assert(s && strlen(s) > 3);
    free(s);

    printf("PASS: test_json\n");
}

static void test_base64(void) {
    size_t len = 0;
    uint8_t *out = equix_base64_decode("RXF1aXg=", &len);
    assert(out && len == 5 && memcmp(out, "Equix", 5) == 0);
    char *enc = equix_base64_encode(out, len);
    assert(enc && strcmp(enc, "RXF1aXg=") == 0);
    free(enc);
    free(out);
    printf("PASS: test_base64\n");
}

static void test_opc_extract(void) {
    const char *opc =
        "<pkg:package>"
        "<pkg:part pkg:name=\"/word/media/image1.png\"><pkg:binaryData>QUJD</pkg:binaryData></pkg:part>"
        "<pkg:part pkg:name=\"/word/embeddings/oleObject1.bin\"><pkg:binaryData>0M8R4KGxGuE=</pkg:binaryData></pkg:part>"
        "</pkg:package>";
    char *b64 = equix_opc_extract_binary_base64(opc, "oleObject");
    assert(b64 && strcmp(b64, "0M8R4KGxGuE=") == 0);
    free(b64);

    assert(equix_is_mathtype_progid("Equation.DSMT4") == true);
    assert(equix_is_mathtype_progid("Equation.3") == true);
    assert(equix_is_mathtype_progid("Word.Document.12") == false);
    printf("PASS: test_opc_extract\n");
}

static void test_ribbon(void) {
    const wchar_t *wordZh = equix_ribbon_get_xml_ex(L"Microsoft.Word.Document", true);
    assert(wordZh && wcsstr(wordZh, L"EquixWordTab") && wcsstr(wordZh, L"插入公式") &&
           wcsstr(wordZh, L"imageMso=\"EquationInsertNew\"") && wcsstr(wordZh, L"imageMso=\"EquationLinearFormat\"") &&
           !wcsstr(wordZh, L"imageMso=\"InsertEquation\"") && !wcsstr(wordZh, L"size=\"normal\"") &&
           !wcsstr(wordZh, L"imageMso=\"ObjectEdit\"") && !wcsstr(wordZh, L"imageMso=\"ConvertToText\""));

    const wchar_t *wordEn = equix_ribbon_get_xml_ex(L"Microsoft.Word.Document", false);
    assert(wordEn && wcsstr(wordEn, L"EquixWordTab") && wcsstr(wordEn, L"TeX &amp;&amp; Format") &&
           wcsstr(wordEn, L"imageMso=\"EquationInsertNew\"") && !wcsstr(wordEn, L"imageMso=\"InsertEquation\"") &&
           wcsstr(wordEn, L"OnToggleTeX") && !wcsstr(wordEn, L"size=\"normal\""));

    const wchar_t *pptZh = equix_ribbon_get_xml_ex(L"Microsoft.PowerPoint.Presentation", true);
    assert(pptZh && wcsstr(pptZh, L"EquixPptTab") && wcsstr(pptZh, L"原生公式") &&
           wcsstr(pptZh, L"imageMso=\"EquationInsertNew\"") && wcsstr(pptZh, L"imageMso=\"ShapesInsertGallery\"") &&
           wcsstr(pptZh, L"imageMso=\"PictureInsertFromFile\"") && wcsstr(pptZh, L"OnPptInsertOmml") &&
           wcsstr(pptZh, L"OnPptToggleTeX") && wcsstr(pptZh, L"OnPptFormatEquations") &&
           !wcsstr(pptZh, L"imageMso=\"InsertEquation\"") && !wcsstr(pptZh, L"imageMso=\"InsertPicture\"") &&
           !wcsstr(pptZh, L"imageMso=\"PictureFormat\"") && !wcsstr(pptZh, L"size=\"normal\""));

    const wchar_t *pptEn = equix_ribbon_get_xml_ex(L"Microsoft.PowerPoint.Presentation", false);
    assert(pptEn && wcsstr(pptEn, L"EquixPptTab") && wcsstr(pptEn, L"imageMso=\"EquationInsertNew\"") &&
           wcsstr(pptEn, L"imageMso=\"ShapesInsertGallery\"") && wcsstr(pptEn, L"imageMso=\"PictureInsertFromFile\"") &&
           wcsstr(pptEn, L"OnPptInsertEquation") && wcsstr(pptEn, L"TeX &amp;&amp; Format") &&
           !wcsstr(pptEn, L"imageMso=\"InsertEquation\"") && !wcsstr(pptEn, L"imageMso=\"InsertPicture\"") &&
           !wcsstr(pptEn, L"imageMso=\"PictureFormat\"") && !wcsstr(pptEn, L"size=\"normal\""));

    DISPID id = 0;
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnInsertInline", &id)) && id == CB_INSERT_INLINE);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnToggleTeX", &id)) && id == CB_TOGGLE_TEX);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnConvertAllMathType", &id)) && id == CB_CONVERT_ALL_MT);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnPptInsertOmml", &id)) && id == CB_PPT_INSERT_OMML);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnPptInsertInline", &id)) && id == CB_PPT_INSERT_INLINE);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnPptToggleTeX", &id)) && id == CB_PPT_TOGGLE_TEX);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnPptFormatEquations", &id)) && id == CB_PPT_FORMAT_EQUATIONS);
    assert(SUCCEEDED(equix_ribbon_get_dispids(L"OnPptInsertEquation", &id)) && id == CB_PPT_INSERT_SVG);
    assert(FAILED(equix_ribbon_get_dispids(L"NoSuchCallback", &id)));
    printf("PASS: test_ribbon\n");
}

int main(void) {
    test_json();
    test_base64();
    test_opc_extract();
    test_ribbon();
    printf("ALL NATIVE UNIT TESTS PASSED\n");
    return 0;
}
