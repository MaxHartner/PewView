#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <string>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

static const wchar_t* clsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}";
static const wchar_t* oldClsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A01}";
static const wchar_t* thumbnailId = L"{E357FCCD-A995-4576-B01F-234630154E96}";

struct SupportedFileType {
    const wchar_t* extension;
    const wchar_t* progId;
    const wchar_t* friendlyName;
    const wchar_t* iconFileName;
    bool registerProgIdAndIcon;
};

static const SupportedFileType kSupportedTypes[] = {
    { L".pdf",  L"PewView.Pdf",   L"PewView PDF",   L"pewview-pdf.ico",   true },
    { L".xml",  L"PewView.Xml",   L"PewView XML",   L"pewview-xml.ico",   true },
    { L".html", L"PewView.Html",  L"PewView HTML",  L"pewview-html.ico",  true },
    { L".htm",  L"PewView.Html",  L"PewView HTML",  L"pewview-html.ico",  true },
    { L".png",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".jpg",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".jpeg", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".jpe",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".jfif", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".webp", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".jxl",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".avif", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".heic", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".heif", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".svg",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".svgz", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".gif",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".bmp",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".dib",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".tif",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".tiff", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".tga",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".psd",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".dds",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".exr",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".hdr",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".qoi",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".ppm",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".pgm",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".pbm",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".pnm",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".pcx",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".xbm",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".xpm",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".wbmp", L"PewView.Image", L"PewView Image", L"pewview-image.ico", true },
    { L".ico",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", false },
    { L".cur",  L"PewView.Image", L"PewView Image", L"pewview-image.ico", false }
};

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
    const SupportedFileType& type,
    const std::wstring& dir,
    const std::wstring& launcher) {
    auto extension = std::wstring(type.extension);
    auto progId = std::wstring(type.progId);
    auto iconPath = dir + L"\\icons\\" + type.iconFileName + L",0";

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
    if (!type.registerProgIdAndIcon) return true;

    return SetValue(HKEY_CURRENT_USER, userAssocDefaultIcon, nullptr, iconPath)
        && SetValue(HKEY_CURRENT_USER, progIdKey, nullptr, type.friendlyName)
        && SetValue(HKEY_CURRENT_USER, progIdKey + L"\\DefaultIcon", nullptr, iconPath)
        && SetValue(HKEY_CURRENT_USER, progIdKey + L"\\shell\\open\\command", nullptr, L"\"" + launcher + L"\" \"%1\"")
        && SetValue(HKEY_CURRENT_USER, progIdShellExKey, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, openWithProgIdKey, progId.c_str(), L"")
        && SetValue(HKEY_CURRENT_USER, capabilitiesAssociationsKey, extension.c_str(), progId)
        && SetValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + extension, nullptr, progId);
}

static void UnregisterFileType(const SupportedFileType& type) {
    auto extension = std::wstring(type.extension);
    auto progId = std::wstring(type.progId);

    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + progId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\ShellEx\\" + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\") + extension + L"\\DefaultIcon").c_str());
    DeleteDefaultIfMatches(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + extension, type.progId);

    HKEY openWithKey{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + extension + L"\\OpenWithProgids").c_str(),
        0, KEY_SET_VALUE, &openWithKey) == ERROR_SUCCESS) {
        RegDeleteValueW(openWithKey, progId.c_str());
        RegCloseKey(openWithKey);
    }
}

static bool RegisterProvider() {
    auto dir = Directory();
    auto dll = dir + L"\\PewView.NativeShell.dll";
    auto launcher = dir + L"\\PewView.Launcher.exe";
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
        && SetValue(HKEY_CURRENT_USER, launcherApplicationKey, nullptr, L"PewView")
        && SetValue(HKEY_CURRENT_USER, launcherApplicationKey + L"\\DefaultIcon", nullptr,
            dir + L"\\icons\\pewview-pdf.ico,0")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey, L"ApplicationName", L"PewView")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey, L"ApplicationDescription",
            L"PDF, XML, HTML, and image thumbnails with custom file icons and viewer forwarding")
        && SetValue(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"PewView", capabilitiesKey);

    if (!ok) return false;

    for (const auto& type : kSupportedTypes) {
        if (!RegisterFileType(type, dir, launcher)) {
            return false;
        }
    }

    return true;
}

static void UnregisterProvider() {
    auto clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsid;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsidKey.c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\PewView.Launcher.exe");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\PewView");

    HKEY registeredApplications{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0,
        KEY_SET_VALUE, &registeredApplications) == ERROR_SUCCESS) {
        RegDeleteValueW(registeredApplications, L"PewView");
        RegCloseKey(registeredApplications);
    }

    for (const auto& type : kSupportedTypes) {
        UnregisterFileType(type);
    }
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
