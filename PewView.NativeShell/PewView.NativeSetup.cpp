#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objbase.h>
#include <string>
#include "NativeCommon.hpp"
#include "NativeIconTint.hpp"

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

static const wchar_t* clsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}";
static const wchar_t* contextMenuClsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A03}";
static const wchar_t* infoTipClsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A04}";
static const wchar_t* explorerCmdClsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A05}";
static const wchar_t* oldClsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A01}";
static const wchar_t* thumbnailId = L"{E357FCCD-A995-4576-B01F-234630154E96}";
static const wchar_t* infoTipId = L"{00021500-0000-0000-C000-000000000046}";

static bool FileExistsSetup(const std::wstring& path);

static std::wstring ProgIdForCategory(const std::wstring& id) {
    std::wstring s = id;
    if (!s.empty()) s[0] = static_cast<wchar_t>(towupper(s[0]));
    if (s.empty()) s = L"Custom";
    return L"PewView." + s;
}

static std::wstring FriendlyNameForCategory(const PewCategory& cat) {
    std::wstring name = cat.name.empty() ? cat.id : cat.name;
    if (_wcsnicmp(name.c_str(), L"PewView", 7) == 0) return name;
    return L"PewView " + name;
}

static std::wstring ResolveCategoryIconPath(const std::wstring& dir, const PewCategory& cat) {
    if (IsPewIconPathValue(cat.icon) && FileExistsSetup(cat.icon)) {
        return cat.icon;
    }
    std::wstring key = PewBuiltinIconKeyForCategory(cat);
    std::wstring src = PewBuiltinIconFilePath(dir, key);
    if (!FileExistsSetup(src)) src = PewBuiltinIconFilePath(dir, L"txt");
    if (!FileExistsSetup(src)) return {};

    uint32_t rgb = 0;
    if (!ParseHexColor(cat.color, rgb)) ParseHexColor(L"#6366f1", rgb);
    std::wstring iconsDir = dir + L"\\icons";
    CreateDirectoryW(iconsDir.c_str(), nullptr);
    std::wstring tinted = iconsDir + L"\\tinted-" + cat.id + L".ico";
    if (PewIconTint::WriteTintedIco(src, tinted, rgb & 0xFFFFFFu)) {
        return tinted;
    }
    return src;
}

static void RemoveTintedIcons(const std::wstring& dir) {
    WIN32_FIND_DATAW data{};
    std::wstring pattern = dir + L"\\icons\\tinted-*.ico";
    HANDLE files = FindFirstFileW(pattern.c_str(), &data);
    if (files == INVALID_HANDLE_VALUE) return;
    do {
        DeleteFileW((dir + L"\\icons\\" + data.cFileName).c_str());
    } while (FindNextFileW(files, &data));
    FindClose(files);
}

static bool IsCategoryExtRegistered(const std::wstring& ext) {
    // Keep Explorer's native icon and association for .ico/.cur files.
    return !(ext == L".ico" || ext == L".cur");
}

static std::wstring Directory() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    PathRemoveFileSpecW(path);
    return path;
}

static bool SetValue(HKEY root, const std::wstring& keyPath, const wchar_t* name, const std::wstring& value) {
    HKEY key{};
    if (RegCreateKeyExW(root, keyPath.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    auto result = RegSetValueExW(key, name, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(value.c_str()),
        static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

static bool TryReadStringValue(HKEY root, const std::wstring& keyPath, const wchar_t* name, std::wstring& outValue) {
    HKEY key{};
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    wchar_t buffer[1024]{};
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    bool ok = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer), &size) == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ);
    RegCloseKey(key);
    if (ok) {
        outValue = buffer;
    }
    return ok;
}

static bool SetDwordValue(HKEY root, const std::wstring& keyPath, const wchar_t* name, DWORD value) {
    HKEY key{};
    if (RegCreateKeyExW(root, keyPath.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    auto result = RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

static bool TryReadDwordValue(HKEY root, const std::wstring& keyPath, const wchar_t* name, DWORD& outValue) {
    HKEY key{};
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD size = sizeof(outValue);
    DWORD type = 0;
    bool ok = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&outValue), &size) == ERROR_SUCCESS
        && type == REG_DWORD;
    RegCloseKey(key);
    return ok;
}

static bool KeyExists(HKEY root, const std::wstring& keyPath) {
    HKEY key{};
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(key);
    return true;
}

static void CreateStartMenuShortcut(const std::wstring& dir) {
    PWSTR programsDir = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &programsDir)) || !programsDir) {
        return;
    }
    std::wstring folder = std::wstring(programsDir) + L"\\PewView";
    CoTaskMemFree(programsDir);
    CreateDirectoryW(folder.c_str(), nullptr);

    std::wstring lnkPath = folder + L"\\PewView Settings.lnk";
    std::wstring target = dir + L"\\PewView.Settings.exe";

    if (SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {
        IShellLinkW* link = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&link))) && link) {
            link->SetPath(target.c_str());
            link->SetWorkingDirectory(dir.c_str());
            link->SetDescription(L"Configure PewView thumbnails, file icons, and viewer routing");
            IPersistFile* pf = nullptr;
            if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
                pf->Save(lnkPath.c_str(), TRUE);
                pf->Release();
            }
            link->Release();
        }
        CoUninitialize();
    }
}

static void RemoveStartMenuShortcut() {
    PWSTR programsDir = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Programs, 0, nullptr, &programsDir)) || !programsDir) {
        return;
    }
    std::wstring folder = std::wstring(programsDir) + L"\\PewView";
    CoTaskMemFree(programsDir);
    DeleteFileW((folder + L"\\PewView Settings.lnk").c_str());
    RemoveDirectoryW(folder.c_str());
}

static bool StartsWithInsensitive(const std::wstring& value, const wchar_t* prefix) {
    size_t len = wcslen(prefix);
    return value.size() >= len && _wcsnicmp(value.c_str(), prefix, len) == 0;
}


static void BackupFileType(const std::wstring& extension) {
    auto backupKey = std::wstring(L"Software\\PewView\\Backup\\") + extension;
    if (KeyExists(HKEY_CURRENT_USER, backupKey)) {
        return; // Preserve original pre-PewView backup across upgrades
    }

    SetDwordValue(HKEY_CURRENT_USER, backupKey, L"BackedUp", 1);

    std::wstring existingClassDefault;
    if (TryReadStringValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + extension, nullptr, existingClassDefault)
        && !existingClassDefault.empty() && !StartsWithInsensitive(existingClassDefault, L"PewView.")) {
        SetDwordValue(HKEY_CURRENT_USER, backupKey, L"HasClassDefault", 1);
        SetValue(HKEY_CURRENT_USER, backupKey, L"ClassDefault", existingClassDefault);
    }

    std::wstring existingAssocIcon;
    if (TryReadStringValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\DefaultIcon", nullptr, existingAssocIcon)
        && !existingAssocIcon.empty() && existingAssocIcon.find(L"PewView") == std::wstring::npos) {
        SetDwordValue(HKEY_CURRENT_USER, backupKey, L"HasAssocIcon", 1);
        SetValue(HKEY_CURRENT_USER, backupKey, L"AssocIcon", existingAssocIcon);
    }
}

static void DeleteDefaultIfMatches(HKEY root, const std::wstring& keyPath, const wchar_t* expected) {
    HKEY key{};
    if (RegOpenKeyExW(root, keyPath.c_str(), 0, KEY_READ | KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return;
    }
    wchar_t current[256]{};
    DWORD size = sizeof(current);
    DWORD type = 0;
    if (RegQueryValueExW(key, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(current), &size) == ERROR_SUCCESS
        && type == REG_SZ && _wcsicmp(current, expected) == 0) {
        RegDeleteValueW(key, nullptr);
    }
    RegCloseKey(key);
}

static bool RegisterFileType(
    const std::wstring& extension,
    const std::wstring& progId,
    const std::wstring& friendlyName,
    const std::wstring& iconPath,
    const std::wstring& launcher) {
    auto machineExtensionShellEx = std::wstring(L"Software\\Classes\\") + extension + L"\\ShellEx\\" + thumbnailId;
    auto machineAssocShellEx = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\ShellEx\\" + thumbnailId;
    auto userExtensionShellEx = std::wstring(L"Software\\Classes\\") + extension + L"\\ShellEx\\" + thumbnailId;
    auto userAssocShellEx = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\ShellEx\\" + thumbnailId;
    auto userAssocDefaultIcon = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\DefaultIcon";
    auto progIdKey = std::wstring(L"Software\\Classes\\") + progId;
    auto progIdShellExKey = progIdKey + L"\\ShellEx\\" + thumbnailId;
    auto openWithProgIdKey = std::wstring(L"Software\\Classes\\") + extension + L"\\OpenWithProgids";
    auto capabilitiesAssociationsKey = std::wstring(L"Software\\PewView\\Capabilities\\FileAssociations");

    RegDeleteTreeW(HKEY_CURRENT_USER, userExtensionShellEx.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, userAssocShellEx.c_str());

    bool ok = SetValue(HKEY_LOCAL_MACHINE, machineExtensionShellEx, nullptr, clsid)
        && SetValue(HKEY_LOCAL_MACHINE, machineAssocShellEx, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, userExtensionShellEx, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, userAssocShellEx, nullptr, clsid);

    if (!ok) return false;

    BackupFileType(extension);

    RegDeleteTreeW(HKEY_CURRENT_USER, (progIdKey + L"\\shell\\PewViewOpenWith").c_str());

    return SetValue(HKEY_CURRENT_USER, userAssocDefaultIcon, nullptr, iconPath)
        && SetValue(HKEY_CURRENT_USER, progIdKey, nullptr, friendlyName)
        && SetValue(HKEY_CURRENT_USER, progIdKey + L"\\DefaultIcon", nullptr, iconPath)
        && SetValue(HKEY_CURRENT_USER, progIdKey + L"\\shell\\open\\command", nullptr, L"\"" + launcher + L"\" \"%1\"")
        && SetValue(HKEY_CURRENT_USER, progIdKey + L"\\shellex\\ContextMenuHandlers\\PewView", nullptr, contextMenuClsid)
        && SetValue(HKEY_CURRENT_USER, progIdShellExKey, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, progIdKey + L"\\shellex\\" + infoTipId, nullptr, infoTipClsid)
        && SetValue(HKEY_CURRENT_USER, openWithProgIdKey, progId.c_str(), L"")
        && SetValue(HKEY_CURRENT_USER, capabilitiesAssociationsKey, extension.c_str(), progId)
        && SetValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + extension, nullptr, progId);
}

static void UnregisterFileType(const std::wstring& extension, const std::wstring& progId) {
    auto backupKey = std::wstring(L"Software\\PewView\\Backup\\") + extension;

    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + progId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());

    DWORD hasAssocIcon = 0;
    std::wstring prevAssocIcon;
    auto assocIconKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\DefaultIcon";
    if (TryReadDwordValue(HKEY_CURRENT_USER, backupKey, L"HasAssocIcon", hasAssocIcon) && hasAssocIcon == 1
        && TryReadStringValue(HKEY_CURRENT_USER, backupKey, L"AssocIcon", prevAssocIcon) && !prevAssocIcon.empty()) {
        SetValue(HKEY_CURRENT_USER, assocIconKey, nullptr, prevAssocIcon);
    } else {
        RegDeleteTreeW(HKEY_CURRENT_USER, assocIconKey.c_str());
    }

    DWORD hasClassDefault = 0;
    std::wstring prevClassDefault;
    auto classExtKey = std::wstring(L"Software\\Classes\\") + extension;
    if (TryReadDwordValue(HKEY_CURRENT_USER, backupKey, L"HasClassDefault", hasClassDefault) && hasClassDefault == 1
        && TryReadStringValue(HKEY_CURRENT_USER, backupKey, L"ClassDefault", prevClassDefault) && !prevClassDefault.empty()) {
        SetValue(HKEY_CURRENT_USER, classExtKey, nullptr, prevClassDefault);
    } else {
        DeleteDefaultIfMatches(HKEY_CURRENT_USER, classExtKey, progId.c_str());
    }

    auto userChoiceKey = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\") + extension + L"\\UserChoice";
    std::wstring currentUserChoice;
    if (TryReadStringValue(HKEY_CURRENT_USER, userChoiceKey, L"ProgId", currentUserChoice)
        && StartsWithInsensitive(currentUserChoice, L"PewView.")) {
        RegDeleteTreeW(HKEY_CURRENT_USER, userChoiceKey.c_str());
    }

    HKEY openWithKey{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + extension + L"\\OpenWithProgids").c_str(),
        0, KEY_SET_VALUE, &openWithKey) == ERROR_SUCCESS) {
        RegDeleteValueW(openWithKey, progId.c_str());
        RegCloseKey(openWithKey);
    }
}

static bool FileExistsSetup(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

static bool IsUsableDefaultViewer(const std::wstring& exePath) {
    return !exePath.empty() && !IsPewViewExecutable(exePath) && FileExistsSetup(exePath);
}

static std::wstring QueryAssocExecutable(const wchar_t* assocTarget) {
    if (!assocTarget || !*assocTarget) return {};
    wchar_t buf[MAX_PATH * 2]{};
    DWORD len = ARRAYSIZE(buf);
    if (SUCCEEDED(AssocQueryStringW(ASSOCF_INIT_IGNOREUNKNOWN, ASSOCSTR_EXECUTABLE, assocTarget, L"open", buf, &len))) {
        std::wstring exe(buf);
        if (IsUsableDefaultViewer(exe)) return exe;
    }
    return {};
}

static std::wstring QueryPrePewViewDefaultForExtensions(const std::vector<std::wstring>& exts) {
    // 1. Query current live Windows association first (skips PewView / OpenWith stubs)
    for (const auto& ext : exts) {
        if (auto exe = QueryAssocExecutable(ext.c_str()); !exe.empty()) return exe;
    }

    // 2. If PewView already owns the extension (upgrade), check backed-up prior ProgId
    for (const auto& ext : exts) {
        std::wstring classDefault;
        std::wstring backupKey = std::wstring(L"Software\\PewView\\Backup\\") + ext;
        if (TryReadStringValue(HKEY_CURRENT_USER, backupKey, L"ClassDefault", classDefault)
            && !classDefault.empty() && !StartsWithInsensitive(classDefault, L"PewView.")) {
            if (auto exe = QueryAssocExecutable(classDefault.c_str()); !exe.empty()) return exe;
        }
    }

    // 3. Scan OpenWithProgids (HKCU then HKLM) skipping PewView.* and UWP AppX handlers
    for (const auto& ext : exts) {
        std::wstring subKey = std::wstring(L"Software\\Classes\\") + ext + L"\\OpenWithProgids";
        for (HKEY root : { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE }) {
            HKEY key{};
            if (RegOpenKeyExW(root, subKey.c_str(), 0, KEY_READ, &key) == ERROR_SUCCESS) {
                wchar_t progIdBuf[256]{};
                for (DWORD i = 0; ; ++i) {
                    DWORD len = ARRAYSIZE(progIdBuf);
                    if (RegEnumValueW(key, i, progIdBuf, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
                    if (StartsWithInsensitive(progIdBuf, L"PewView.") || StartsWithInsensitive(progIdBuf, L"AppX")) continue;
                    if (auto exe = QueryAssocExecutable(progIdBuf); !exe.empty()) {
                        RegCloseKey(key);
                        return exe;
                    }
                }
                RegCloseKey(key);
            }
        }
    }
    return {};
}


static std::vector<std::pair<std::wstring, std::wstring>> ReadRegisteredTypes() {
    std::vector<std::pair<std::wstring, std::wstring>> out;
    HKEY key{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\PewView\\RegisteredTypes", 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return out;
    }
    wchar_t name[256]{};
    wchar_t val[512]{};
    for (DWORD i = 0; ; ++i) {
        DWORD nameLen = ARRAYSIZE(name), valLen = sizeof(val), type = 0;
        if (RegEnumValueW(key, i, name, &nameLen, nullptr, &type, reinterpret_cast<BYTE*>(val), &valLen) != ERROR_SUCCESS) break;
        if (type == REG_SZ || type == REG_EXPAND_SZ) out.emplace_back(name, val);
    }
    RegCloseKey(key);
    return out;
}

static void CleanupStaleProgIds(const std::vector<std::wstring>& activeProgIds) {
    HKEY classes{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes", 0, KEY_READ, &classes) != ERROR_SUCCESS) return;
    std::vector<std::wstring> toDelete;
    wchar_t name[256]{};
    for (DWORD i = 0; ; ++i) {
        DWORD len = ARRAYSIZE(name);
        if (RegEnumKeyExW(classes, i, name, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        if (_wcsnicmp(name, L"PewView.", 8) != 0) continue;
        bool active = false;
        for (const auto& p : activeProgIds) {
            if (_wcsicmp(p.c_str(), name) == 0) { active = true; break; }
        }
        if (!active) toDelete.emplace_back(name);
    }
    RegCloseKey(classes);
    for (const auto& n : toDelete) {
        RegDeleteTreeW(HKEY_CURRENT_USER, (L"Software\\Classes\\" + n).c_str());
    }
}

static void CaptureWindowsDefaultsBeforeRegister(const PewSettings& settings) {
    const wchar_t* defaultsKey = L"Software\\PewView\\DetectedDefaults";
    for (const auto& cat : settings.categories) {
        if (cat.extensions.empty()) continue;
        std::wstring keyName = DetectedDefaultsKeyForCategory(cat.id);
        std::wstring live = QueryPrePewViewDefaultForExtensions(cat.extensions);
        if (!live.empty()) {
            SetValue(HKEY_CURRENT_USER, defaultsKey, keyName.c_str(), live);
        } else {
            // Preserve a valid previously detected default across upgrades; clear invalid ones.
            std::wstring existing;
            if (TryReadStringValue(HKEY_CURRENT_USER, defaultsKey, keyName.c_str(), existing) && !IsUsableDefaultViewer(existing)) {
                HKEY k{};
                if (RegOpenKeyExW(HKEY_CURRENT_USER, defaultsKey, 0, KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
                    RegDeleteValueW(k, keyName.c_str());
                    RegCloseKey(k);
                }
            }
        }
    }
}

static bool RegisterProvider() {
    auto settings = LoadPewSettings();
    // Snapshot user's existing Windows defaults BEFORE PewView registers its ProgIds
    CaptureWindowsDefaultsBeforeRegister(settings);
    auto dir = Directory();
    auto dll = dir + L"\\PewView.NativeShell.dll";
    auto launcher = dir + L"\\PewView.Launcher.exe";
    RemoveTintedIcons(dir);
    auto launcherApplicationKey = std::wstring(L"Software\\Classes\\Applications\\PewView.Launcher.exe");
    auto clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsid;
    auto inprocKey = clsidKey + L"\\InprocServer32";
    auto capabilitiesKey = std::wstring(L"Software\\PewView\\Capabilities");

    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, clsidKey.c_str());

    bool ok = SetValue(HKEY_LOCAL_MACHINE, clsidKey, nullptr, L"PewView Thumbnail Provider")
        && SetValue(HKEY_LOCAL_MACHINE, inprocKey, nullptr, dll)
        && SetValue(HKEY_LOCAL_MACHINE, inprocKey, L"ThreadingModel", L"Both")
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + contextMenuClsid, nullptr, L"PewView Context Menu")
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + contextMenuClsid + L"\\InprocServer32", nullptr, dll)
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + contextMenuClsid + L"\\InprocServer32", L"ThreadingModel", L"Both")
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + explorerCmdClsid, nullptr, L"PewView Explorer Command")
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + explorerCmdClsid + L"\\InprocServer32", nullptr, dll)
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + explorerCmdClsid + L"\\InprocServer32", L"ThreadingModel", L"Both")
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + infoTipClsid, nullptr, L"PewView InfoTip Provider")
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + infoTipClsid + L"\\InprocServer32", nullptr, dll)
        && SetValue(HKEY_LOCAL_MACHINE, std::wstring(L"Software\\Classes\\CLSID\\") + infoTipClsid + L"\\InprocServer32", L"ThreadingModel", L"Both")
        && SetValue(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", contextMenuClsid, L"PewView Context Menu")
        && SetValue(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", explorerCmdClsid, L"PewView Explorer Command")
        && SetValue(HKEY_CURRENT_USER, launcherApplicationKey, nullptr, L"PewView")
        && SetValue(HKEY_CURRENT_USER, launcherApplicationKey + L"\\DefaultIcon", nullptr,
            dir + L"\\icons\\pewview-pdf.ico,0")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey, L"ApplicationName", L"PewView")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey, L"ApplicationDescription",
            L"Custom file categories with thumbnails, InfoTips, icons and viewer routing")
        && SetValue(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"PewView", capabilitiesKey);

    if (!ok) return false;

    struct RegEntry {
        std::wstring ext;
        std::wstring progId;
        std::wstring friendly;
        std::wstring iconPath;
    };
    std::vector<RegEntry> entries;
    std::vector<std::wstring> activeProgIds;

    for (const auto& cat : settings.categories) {
        if (cat.extensions.empty()) continue;
        std::wstring baseProgId = ProgIdForCategory(cat.id);
        std::wstring progId = baseProgId;
        int suffix = 2;
        while (std::find(activeProgIds.begin(), activeProgIds.end(), progId) != activeProgIds.end()) {
            progId = baseProgId + std::to_wstring(suffix++);
        }
        activeProgIds.push_back(progId);
        std::wstring iconFile = ResolveCategoryIconPath(dir, cat);
        std::wstring iconFull = iconFile.empty() ? std::wstring{} : (iconFile + L",0");
        std::wstring friendly = FriendlyNameForCategory(cat);
        for (const auto& ext : cat.extensions) {
            if (!IsCategoryExtRegistered(ext)) continue;
            entries.push_back({ ext, progId, friendly, iconFull });
        }
    }

    // Remove extensions that were removed or moved to another category first
    auto oldEntries = ReadRegisteredTypes();
    for (const auto& old : oldEntries) {
        bool keep = false;
        for (const auto& e : entries) {
            if (e.ext == old.first && e.progId == old.second) { keep = true; break; }
        }
        if (!keep) UnregisterFileType(old.first, old.second);
    }

    for (const auto& e : entries) {
        if (!RegisterFileType(e.ext, e.progId, e.friendly, e.iconPath, launcher)) {
            return false;
        }
    }

    CleanupStaleProgIds(activeProgIds);
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\PewView\\RegisteredTypes");
    for (const auto& e : entries) {
        SetValue(HKEY_CURRENT_USER, L"Software\\PewView\\RegisteredTypes", e.ext.c_str(), e.progId);
    }

    CreateStartMenuShortcut(dir);
    return true;
}

static void UnregisterProvider() {
    auto clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsid;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsidKey.c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + contextMenuClsid).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + explorerCmdClsid).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + infoTipClsid).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    HKEY approved{};
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved", 0, KEY_SET_VALUE, &approved) == ERROR_SUCCESS) {
        RegDeleteValueW(approved, contextMenuClsid);
        RegDeleteValueW(approved, explorerCmdClsid);
        RegCloseKey(approved);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\PewView.Launcher.exe");

    HKEY registeredApplications{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0,
        KEY_SET_VALUE, &registeredApplications) == ERROR_SUCCESS) {
        RegDeleteValueW(registeredApplications, L"PewView");
        RegCloseKey(registeredApplications);
    }

    auto oldEntries = ReadRegisteredTypes();
    for (const auto& e : oldEntries) {
        UnregisterFileType(e.first, e.second);
    }
    CleanupStaleProgIds({});
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\PewView");
    RemoveStartMenuShortcut();
}

static void RefreshThumbnails() {
    DWORD currentSession = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &currentSession);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W entry{ sizeof(entry) };
        if (Process32FirstW(snapshot, &entry)) {
            do {
                if (_wcsicmp(entry.szExeFile, L"explorer.exe") == 0) {
                    DWORD session = 0;
                    if (ProcessIdToSessionId(entry.th32ProcessID, &session) && session == currentSession) {
                        HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, entry.th32ProcessID);
                        if (process) {
                            TerminateProcess(process, 0);
                            CloseHandle(process);
                        }
                    }
                }
            } while (Process32NextW(snapshot, &entry));
        }
        CloseHandle(snapshot);
    }

    wchar_t localAppData[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) {
        auto cacheDirectory = std::wstring(localAppData) + L"\\Microsoft\\Windows\\Explorer";
        WIN32_FIND_DATAW data{};
        auto search = cacheDirectory + L"\\thumbcache_*.db";
        HANDLE files = FindFirstFileW(search.c_str(), &data);
        if (files != INVALID_HANDLE_VALUE) {
            do {
                DeleteFileW((cacheDirectory + L"\\" + data.cFileName).c_str());
            } while (FindNextFileW(files, &data));
            FindClose(files);
        }
    }

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    Sleep(500);
    wchar_t explorerPath[MAX_PATH]{};
    GetSystemDirectoryW(explorerPath, ARRAYSIZE(explorerPath));
    wcscat_s(explorerPath, L"\\explorer.exe");
    STARTUPINFOW startup{ sizeof(startup) };
    PROCESS_INFORMATION process{};
    if (CreateProcessW(explorerPath, nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

int main() {
    auto commandLine = GetCommandLineW();
    bool uninstall = commandLine && wcsstr(commandLine, L"--uninstall");
    bool refresh = commandLine && wcsstr(commandLine, L"--refresh-thumbnails");
    if (uninstall) {
        UnregisterProvider();
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        return 0;
    }
    if (refresh) {
        RefreshThumbnails();
        return 0;
    }
    if (!RegisterProvider()) {
        MessageBoxW(nullptr, L"PewView native registration failed. Run this program as administrator.",
            L"PewView", MB_OK | MB_ICONERROR);
        return 1;
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return 0;
}
