#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objbase.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef EQUIX_VERSION_W
#define EQUIX_VERSION_W L"0.2.0"
#endif

#define PAYLOAD_RES_ID 101
#define UNINSTALL_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Equix"

typedef HRESULT (STDAPICALLTYPE *PFN_DllReg)(void);

static bool g_isZh = false;

static bool detect_chinese_ui(void) {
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

static uint16_t read_u16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool get_install_dir(wchar_t *buf, DWORD cap) {
    wchar_t base[MAX_PATH];
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base))) {
        return false;
    }
    _snwprintf(buf, cap, L"%s\\Equix", base);
    buf[cap - 1] = L'\0';
    return true;
}

static bool set_hkcu_sz(const wchar_t *subkey, const wchar_t *name, const wchar_t *val) {
    HKEY hk = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE, NULL, &hk, NULL) != ERROR_SUCCESS) {
        return false;
    }
    DWORD bytes = (DWORD)((wcslen(val) + 1) * sizeof(wchar_t));
    LONG rc = RegSetValueExW(hk, name, 0, REG_SZ, (const BYTE *)val, bytes);
    RegCloseKey(hk);
    return rc == ERROR_SUCCESS;
}

static bool set_hkcu_dword(const wchar_t *subkey, const wchar_t *name, DWORD val) {
    HKEY hk = NULL;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey, 0, NULL, REG_OPTION_NON_VOLATILE,
                        KEY_WRITE, NULL, &hk, NULL) != ERROR_SUCCESS) {
        return false;
    }
    LONG rc = RegSetValueExW(hk, name, 0, REG_DWORD, (const BYTE *)&val, sizeof(val));
    RegCloseKey(hk);
    return rc == ERROR_SUCCESS;
}

static void show_err(bool silent, const wchar_t *zhMsg, const wchar_t *enMsg) {
    if (!silent) {
        MessageBoxW(NULL, g_isZh ? zhMsg : enMsg, g_isZh ? L"Equix 安装程序" : L"Equix Setup", MB_ICONERROR | MB_OK);
    }
}

static bool is_safe_relpath(const wchar_t *rel) {
    if (!rel || !*rel) return false;
    if (rel[0] == L'\\' || rel[0] == L'/' || (rel[1] == L':')) return false;
    const wchar_t *p = rel;
    while (*p) {
        if (p[0] == L'.' && p[1] == L'.' && (p[2] == L'\\' || p[2] == L'/' || p[2] == L'\0')) {
            return false;
        }
        while (*p && *p != L'\\' && *p != L'/') p++;
        while (*p == L'\\' || *p == L'/') p++;
    }
    return true;
}

static bool extract_payload_zip(const uint8_t *zip, size_t zipLen, const wchar_t *destDir, bool silent) {
    if (!zip || zipLen < 22) {
        show_err(silent, L"安装包数据损坏（ZIP 过短）。", L"Installer payload is corrupted (ZIP too short).");
        return false;
    }

    /* Locate EOCD signature scanning backwards */
    size_t eocdPos = (size_t)-1;
    size_t minPos = (zipLen > 22 + 65535) ? (zipLen - 22 - 65535) : 0;
    for (size_t i = zipLen - 22; ; i--) {
        if (read_u32(zip + i) == 0x06054b50U) {
            eocdPos = i;
            break;
        }
        if (i == minPos) break;
    }
    if (eocdPos == (size_t)-1) {
        show_err(silent, L"安装包数据损坏（未找到 ZIP 目录）。", L"Installer payload is corrupted (EOCD not found).");
        return false;
    }

    uint16_t totalEntries = read_u16(zip + eocdPos + 10);
    uint32_t cdOffset = read_u32(zip + eocdPos + 16);
    if (cdOffset >= zipLen) {
        show_err(silent, L"安装包目录偏移无效。", L"Invalid ZIP central directory offset.");
        return false;
    }

    SHCreateDirectoryExW(NULL, destDir, NULL);

    size_t pos = cdOffset;
    for (uint16_t i = 0; i < totalEntries && pos + 46 <= zipLen; i++) {
        if (read_u32(zip + pos) != 0x02014b50U) break;
        uint16_t method = read_u16(zip + pos + 10);
        uint32_t compSize = read_u32(zip + pos + 20);
        uint32_t uncompSize = read_u32(zip + pos + 24);
        uint16_t nameLen = read_u16(zip + pos + 28);
        uint16_t extraLen = read_u16(zip + pos + 30);
        uint16_t commentLen = read_u16(zip + pos + 32);
        uint32_t localOffset = read_u32(zip + pos + 42);

        if (pos + 46 + nameLen > zipLen) break;
        char nameUtf8[512];
        size_t copyName = nameLen < sizeof(nameUtf8) - 1 ? nameLen : sizeof(nameUtf8) - 1;
        memcpy(nameUtf8, zip + pos + 46, copyName);
        nameUtf8[copyName] = '\0';
        pos += 46 + nameLen + extraLen + commentLen;

        wchar_t relW[MAX_PATH];
        if (MultiByteToWideChar(CP_UTF8, 0, nameUtf8, -1, relW, MAX_PATH) <= 0) {
            continue;
        }
        size_t wlen = wcslen(relW);
        for (size_t k = 0; k < wlen; k++) {
            if (relW[k] == L'/') relW[k] = L'\\';
        }
        if (!is_safe_relpath(relW)) continue;

        wchar_t fullPath[MAX_PATH];
        _snwprintf(fullPath, MAX_PATH, L"%s\\%s", destDir, relW);
        fullPath[MAX_PATH - 1] = L'\0';

        /* Directory entry */
        if (wlen > 0 && relW[wlen - 1] == L'\\') {
            fullPath[wcslen(fullPath) - 1] = L'\0';
            SHCreateDirectoryExW(NULL, fullPath, NULL);
            continue;
        }

        if (method != 0) {
            show_err(silent, L"安装包压缩方式不受支持（需要 STORE）。", L"Unsupported payload compression method.");
            return false;
        }
        if (localOffset + 30 > zipLen || read_u32(zip + localOffset) != 0x04034b50U) {
            show_err(silent, L"安装包本地文件头损坏。", L"Corrupted ZIP local file header.");
            return false;
        }
        uint16_t lfhNameLen = read_u16(zip + localOffset + 26);
        uint16_t lfhExtraLen = read_u16(zip + localOffset + 28);
        size_t dataStart = (size_t)localOffset + 30 + lfhNameLen + lfhExtraLen;
        if (dataStart + compSize > zipLen || compSize != uncompSize) {
            show_err(silent, L"安装包文件数据截断。", L"Truncated payload entry.");
            return false;
        }

        /* Ensure parent directory exists */
        wchar_t parentDir[MAX_PATH];
        wcsncpy(parentDir, fullPath, MAX_PATH - 1);
        parentDir[MAX_PATH - 1] = L'\0';
        PathRemoveFileSpecW(parentDir);
        SHCreateDirectoryExW(NULL, parentDir, NULL);

        HANDLE h = CreateFileW(fullPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            DWORD err = GetLastError();
            if (err == ERROR_SHARING_VIOLATION || err == ERROR_ACCESS_DENIED) {
                show_err(silent,
                         L"文件正被占用，请先关闭 Microsoft Word 和 PowerPoint 后重试。",
                         L"A file is currently in use. Please close Microsoft Word and PowerPoint and try again.");
            } else {
                show_err(silent, L"无法写入安装文件。", L"Failed to write installed file.");
            }
            return false;
        }

        DWORD written = 0;
        BOOL ok = (compSize == 0) || WriteFile(h, zip + dataStart, compSize, &written, NULL);
        CloseHandle(h);
        if (!ok || written != compSize) {
            show_err(silent, L"写入安装文件失败（磁盘空间可能不足）。", L"Failed writing installed file (check disk space).");
            return false;
        }
    }

    return true;
}

static bool remove_dir_recursive(const wchar_t *dir) {
    wchar_t pattern[MAX_PATH];
    _snwprintf(pattern, MAX_PATH, L"%s\\*", dir);
    pattern[MAX_PATH - 1] = L'\0';

    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            wchar_t child[MAX_PATH];
            _snwprintf(child, MAX_PATH, L"%s\\%s", dir, fd.cFileName);
            child[MAX_PATH - 1] = L'\0';
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                remove_dir_recursive(child);
            } else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                if (!DeleteFileW(child)) {
                    MoveFileExW(child, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
                }
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (!RemoveDirectoryW(dir)) {
        MoveFileExW(dir, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
        return false;
    }
    return true;
}

static int do_install(bool silent) {
    wchar_t destDir[MAX_PATH];
    if (!get_install_dir(destDir, MAX_PATH)) {
        show_err(silent, L"无法获取 %LOCALAPPDATA% 目录。", L"Failed to resolve %LOCALAPPDATA%.");
        return 1;
    }

    if (!silent) {
        wchar_t prompt[512];
        if (g_isZh) {
            _snwprintf(prompt, 512,
                       L"即将安装 Equix v%s（Word 与 PowerPoint 原生公式插件）到：\n%s\n\n"
                       L"无需管理员权限。安装前请确保已关闭 Word 和 PowerPoint。\n是否继续？",
                       EQUIX_VERSION_W, destDir);
        } else {
            _snwprintf(prompt, 512,
                       L"Install Equix v%s (native Word & PowerPoint equation add-in) to:\n%s\n\n"
                       L"No administrator rights required. Please close Word and PowerPoint first.\nContinue?",
                       EQUIX_VERSION_W, destDir);
        }
        if (MessageBoxW(NULL, prompt, g_isZh ? L"Equix 安装程序" : L"Equix Setup",
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return 0;
        }
    }

    HRSRC hRes = FindResourceW(NULL, MAKEINTRESOURCEW(PAYLOAD_RES_ID), RT_RCDATA);
    if (!hRes) {
        show_err(silent, L"未找到内嵌安装包资源。", L"Embedded installer payload not found.");
        return 2;
    }
    HGLOBAL hMem = LoadResource(NULL, hRes);
    const uint8_t *zipData = hMem ? (const uint8_t *)LockResource(hMem) : NULL;
    DWORD zipSize = SizeofResource(NULL, hRes);
    if (!zipData || zipSize == 0) {
        show_err(silent, L"无法加载内嵌安装包资源。", L"Failed to load embedded payload.");
        return 2;
    }

    if (!extract_payload_zip(zipData, (size_t)zipSize, destDir, silent)) {
        return 3;
    }

    /* Copy self as uninstaller */
    wchar_t selfPath[MAX_PATH];
    wchar_t uninstPath[MAX_PATH];
    GetModuleFileNameW(NULL, selfPath, MAX_PATH);
    _snwprintf(uninstPath, MAX_PATH, L"%s\\Equix-Uninstall.exe", destDir);
    uninstPath[MAX_PATH - 1] = L'\0';
    if (_wcsicmp(selfPath, uninstPath) != 0) {
        CopyFileW(selfPath, uninstPath, FALSE);
    }

    /* Register Equix.dll directly in-process (zero regsvr32 popup) */
    wchar_t dllPath[MAX_PATH];
    _snwprintf(dllPath, MAX_PATH, L"%s\\Equix.dll", destDir);
    dllPath[MAX_PATH - 1] = L'\0';

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    HMODULE hDll = LoadLibraryW(dllPath);
    if (!hDll) {
        CoUninitialize();
        show_err(silent, L"无法加载 Equix.dll 进行注册。", L"Failed to load Equix.dll for registration.");
        return 4;
    }
    PFN_DllReg pfnReg = (PFN_DllReg)(void *)GetProcAddress(hDll, "DllRegisterServer");
    HRESULT hr = pfnReg ? pfnReg() : E_FAIL;
    FreeLibrary(hDll);
    CoUninitialize();

    if (FAILED(hr)) {
        show_err(silent, L"COM 插件注册失败。", L"COM add-in registration failed.");
        return 5;
    }

    /* Register Add/Remove Programs entry (HKCU) */
    wchar_t uninstCmd[MAX_PATH + 16];
    _snwprintf(uninstCmd, MAX_PATH + 16, L"\"%s\" /U", uninstPath);
    uninstCmd[MAX_PATH + 15] = L'\0';
    set_hkcu_sz(UNINSTALL_KEY, L"DisplayName", L"Equix Equation Editor");
    set_hkcu_sz(UNINSTALL_KEY, L"DisplayVersion", EQUIX_VERSION_W);
    set_hkcu_sz(UNINSTALL_KEY, L"Publisher", L"Equix");
    set_hkcu_sz(UNINSTALL_KEY, L"InstallLocation", destDir);
    set_hkcu_sz(UNINSTALL_KEY, L"UninstallString", uninstCmd);
    set_hkcu_dword(UNINSTALL_KEY, L"NoModify", 1);
    set_hkcu_dword(UNINSTALL_KEY, L"NoRepair", 1);

    if (!silent) {
        MessageBoxW(NULL,
                    g_isZh
                        ? L"Equix 安装完成！\n\n重新打开 Microsoft Word 或 PowerPoint 即可在顶部选项卡看到「Equix」。"
                        : L"Equix installation complete!\n\nRestart Microsoft Word or PowerPoint to see the Equix tab.",
                    g_isZh ? L"Equix 安装成功" : L"Equix Setup Complete",
                    MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

static int do_uninstall(bool silent) {
    wchar_t destDir[MAX_PATH];
    if (!get_install_dir(destDir, MAX_PATH)) {
        return 1;
    }

    if (!silent) {
        if (MessageBoxW(NULL,
                        g_isZh
                            ? L"确定要卸载 Equix 公式插件吗？\n卸载前请先关闭 Microsoft Word 和 PowerPoint。"
                            : L"Uninstall Equix Equation Editor?\nPlease close Microsoft Word and PowerPoint first.",
                        g_isZh ? L"卸载 Equix" : L"Uninstall Equix",
                        MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return 0;
        }
    }

    wchar_t dllPath[MAX_PATH];
    _snwprintf(dllPath, MAX_PATH, L"%s\\Equix.dll", destDir);
    dllPath[MAX_PATH - 1] = L'\0';

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    HMODULE hDll = LoadLibraryW(dllPath);
    if (hDll) {
        PFN_DllReg pfnUnreg = (PFN_DllReg)(void *)GetProcAddress(hDll, "DllUnregisterServer");
        if (pfnUnreg) pfnUnreg();
        FreeLibrary(hDll);
    }
    CoUninitialize();

    SHDeleteKeyW(HKEY_CURRENT_USER, UNINSTALL_KEY);
    remove_dir_recursive(destDir);

    if (!silent) {
        MessageBoxW(NULL,
                    g_isZh ? L"Equix 已卸载完成。" : L"Equix has been uninstalled.",
                    g_isZh ? L"Equix 卸载完成" : L"Equix Uninstalled",
                    MB_OK | MB_ICONINFORMATION);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmdLine, int showCmd) {
    (void)hInst; (void)hPrev; (void)showCmd;
    g_isZh = detect_chinese_ui();

    bool silent = false;
    bool uninstall = false;
    if (cmdLine && *cmdLine) {
        int argc = 0;
        LPWSTR *argv = CommandLineToArgvW(cmdLine, &argc);
        if (argv) {
            for (int i = 0; i < argc; i++) {
                if (_wcsicmp(argv[i], L"/S") == 0 || _wcsicmp(argv[i], L"/silent") == 0 || _wcsicmp(argv[i], L"--silent") == 0) {
                    silent = true;
                } else if (_wcsicmp(argv[i], L"/U") == 0 || _wcsicmp(argv[i], L"/uninstall") == 0 || _wcsicmp(argv[i], L"--uninstall") == 0) {
                    uninstall = true;
                }
            }
            LocalFree(argv);
        }
    }

    return uninstall ? do_uninstall(silent) : do_install(silent);
}
