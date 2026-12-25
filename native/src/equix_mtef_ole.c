#include "equix.h"
#include <stdlib.h>
#include <string.h>

bool equix_is_mathtype_progid(const char *progId) {
    if (!progId) return false;
    return (_strnicmp(progId, "Equation.DSMT", 13) == 0) ||
           (_strnicmp(progId, "Equation.3", 10) == 0) ||
           (_strnicmp(progId, "Equation.2", 10) == 0);
}

/**
 * Extract the base64 payload of a <pkg:binaryData> part inside Word Flat OPC XML.
 * If preferredSubstr is supplied (e.g. "oleObject"), prefer the matching <pkg:part>.
 */
char *equix_opc_extract_binary_base64(const char *flatOpcXml, const char *preferredSubstr) {
    if (!flatOpcXml) return NULL;

    const char *search = flatOpcXml;
    const char *fallbackStart = NULL;
    const char *fallbackEnd = NULL;

    while ((search = strstr(search, "<pkg:part")) != NULL) {
        const char *tagEnd = strchr(search, '>');
        if (!tagEnd) break;
        const char *partEnd = strstr(tagEnd, "</pkg:part>");
        if (!partEnd) break;

        const char *binOpen = strstr(tagEnd, "<pkg:binaryData>");
        if (binOpen && binOpen < partEnd) {
            const char *dataStart = binOpen + strlen("<pkg:binaryData>");
            const char *binClose = strstr(dataStart, "</pkg:binaryData>");
            if (binClose && binClose < partEnd) {
                bool matched = true;
                if (preferredSubstr && *preferredSubstr) {
                    matched = false;
                    size_t subLen = strlen(preferredSubstr);
                    for (const char *p = search; p + subLen <= tagEnd; p++) {
                        if (_strnicmp(p, preferredSubstr, subLen) == 0) {
                            matched = true;
                            break;
                        }
                    }
                }
                if (matched) {
                    return equix_strndup(dataStart, (size_t)(binClose - dataStart));
                }
                if (!fallbackStart) {
                    fallbackStart = dataStart;
                    fallbackEnd = binClose;
                }
            }
        }
        search = partEnd + strlen("</pkg:part>");
    }

    if (fallbackStart && fallbackEnd && fallbackEnd > fallbackStart) {
        return equix_strndup(fallbackStart, (size_t)(fallbackEnd - fallbackStart));
    }
    return NULL;
}
