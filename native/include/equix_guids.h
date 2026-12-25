#ifndef EQUIX_GUIDS_H
#define EQUIX_GUIDS_H

#include <windows.h>
#include <objbase.h>

#ifdef __cplusplus
extern "C" {
#endif

extern const CLSID CLSID_EquixConnect;
extern const IID IID_IDTExtensibility2;
extern const IID IID_IRibbonExtensibility;
extern const IID IID_IRibbonControl;

#define EQUIX_PROGID_W  L"Equix.Connect"
#define EQUIX_CLSID_W   L"{E74A2C10-5B9E-4F2A-9D81-7C3E4A1B6F02}"
#define EQUIX_FRIENDLY_NAME_W L"Equix Equation Editor"
#define EQUIX_DESCRIPTION_W   L"Modern native equation editor for Word and PowerPoint (OMML, SVG/PNG, numbering, TeX toggle, MathType MTEF import)."

#ifdef __cplusplus
}
#endif

#endif
