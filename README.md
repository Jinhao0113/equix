# Equix

Repository: <https://github.com/Jinhao0113/equix>

A modern, 100% offline **native x64 Windows COM Add-in** for **Microsoft Word** and **Microsoft PowerPoint**, built to replace legacy MathType on both **native Windows Office (2016–2024/365)** and **offix (Linux + Wine Office 2024)**.

## Architecture

- **`Equix.dll`** — Pure native x64 C11 COM Add-in (`IDTExtensibility2` + `IRibbonExtensibility`), cross-compiled with `x86_64-w64-mingw32-gcc`. Zero `.NET`, zero `VSTO`, zero `vcruntime` dependencies; per-user `HKCU` registration (with best-effort `HKLM\Software\Classes` fallback for Wine `combase.dll`).
- **`ui/`** — Offline bundled **MathLive** WYSIWYG editor + **MathJax 3** engine served inside Edge WebView2 via `https://equix.local/` (auto-localized Simplified Chinese & English with live `中 / EN` toggle).
  - **Word**: `LaTeX ↔ MathML ↔ Word OMML` + Flat OPC templates (Inline, Display, Right/Left-Numbered `1×3` borderless tables with `SEQ` + optional `STYLEREF 1 \s` chapter prefix, hyperlinked `REF` cross-references).
  - **PowerPoint**: Genuine editable **native PowerPoint OMML equations** (standalone auto-sized equation boxes & inline cursor insertion) generated via a minimal 11-part `.pptx` package using DrawingML `<a14:m><m:oMath>`, live re-editing of any native equation via `Art::GVML ClipFormat` / `Art::Text ClipFormat` ZIP extraction (DEFLATE supported), plus fallback vector **SVG** and **600 DPI PNG** exports.
  - **Legacy MathType**: Self-contained **CFBF (OLE2 mini-stream) + MTEF v5/v3 parser** converting old `Equation.DSMT*` / `Equation.3` objects to native editable Word OMML.

## Features

| Host | Features |
|---|---|
| **Word** | Inline / Display / Right-Numbered / Left-Numbered OMML, Edit Selected (OMML or legacy MathType), Chapter Prefix (`STYLEREF 1 \s`), Insert Cross-Reference (`REF`), Update Numbers, Toggle TeX (`Alt+\`), Insert Inline (`Ctrl+Alt+Q`), Batch Format Equations, Convert Selected / All MathType OLE → OMML |
| **PowerPoint** | Native Editable OMML Equation Box, Inline OMML at text cursor (`Ctrl+Alt+Q`), Edit Selected (any native PowerPoint equation via `Art::GVML` or Equix-tagged image), Toggle TeX (`Alt+\`), Batch Format Equations (font, size, color across current slide or entire presentation), fallback Vector SVG & 600 DPI PNG |

## Download / Release

Pre-built packages are published on [GitHub Releases](https://github.com/Jinhao0113/equix/releases) whenever a `v*` tag is pushed:

- **`Equix-Setup-vX.Y.Z-x64.exe`** — Single-file Windows x64 GUI installer (zero admin required, registers in Word & PowerPoint and Windows Apps & Features). Supports `/S` (silent install) and `/U` (uninstall).
- **`Equix-vX.Y.Z-windows-x64.zip`** — Portable Windows x64 package (`scripts\install-windows.bat`).
- **`Equix-vX.Y.Z-offix-linux.tar.gz`** — Linux `offix` package (`./scripts/install-offix.sh`).
- **`SHA256SUMS.txt`** — SHA-256 checksums for all release assets.

## Build & Test (on Linux)

```bash
git clone https://github.com/Jinhao0113/equix.git
cd equix
make vendor          # Downloads official Microsoft.Web.WebView2 NuGet package
cd ui && npm install && cd ..
make test            # Runs Vitest math/MTEF/OOXML/PPTX/SVG tests + builds & checks Equix.dll
make dist            # Packages dist/
```

## Install

- **Windows (native x64 Office, no admin required)**: Copy `dist/` to Windows and run `scripts\install-windows.bat`.
- **offix (Linux + Wine Office 2024)**:
  ```bash
  chmod +x dist/scripts/*.sh
  ./dist/scripts/install-offix.sh
  ```
  Pass `--prefix <path> --wine <wine-bin>` to target a custom prefix.

## Uninstall

- Windows: run `scripts\uninstall-windows.bat`
- offix: `./dist/scripts/uninstall-offix.sh`

## License

MIT — see [LICENSE](LICENSE).
