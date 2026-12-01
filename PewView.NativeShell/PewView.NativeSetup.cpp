#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <string>
#include <fstream>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "shlwapi.lib")

static const wchar_t* clsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}";
static const wchar_t* oldClsid = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A01}";
static const wchar_t* thumbnailId = L"{E357FCCD-A995-4576-B01F-234630154E96}";
static const wchar_t* progId = L"PewView.Pdf";

static std::wstring Directory() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, ARRAYSIZE(path));
    PathRemoveFileSpecW(path);
    return path;
}

static std::wstring ConfiguredViewerPath() {
    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) return {};
    auto path = std::wstring(localAppData) + L"\\PewView\\settings.json";
    int pathLength = WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (pathLength <= 0) return {};
    std::string utf8Path(pathLength, '\0');
    WideCharToMultiByte(CP_UTF8, 0, path.c_str(), -1, utf8Path.data(), pathLength, nullptr, nullptr);
    utf8Path.pop_back();
    std::ifstream file(utf8Path, std::ios::binary);
    if (!file) return {};
    std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const std::string key = "\"ExecutablePath\"";
    auto keyPosition = json.find(key);
    auto colon = keyPosition == std::string::npos ? std::string::npos : json.find(':', keyPosition + key.size());
    auto firstQuote = colon == std::string::npos ? std::string::npos : json.find('"', colon + 1);
    if (firstQuote == std::string::npos) return {};
    std::string value;
    for (size_t i = firstQuote + 1; i < json.size(); ++i) {
        if (json[i] == '"' && (i == 0 || json[i - 1] != '\\')) break;
        if (json[i] == '\\' && i + 1 < json.size() && json[i + 1] == '\\') {
            value.push_back('\\');
            ++i;
        } else {
            value.push_back(json[i]);
        }
    }
    int length = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring result(length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), result.data(), length);
    return result;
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

static bool RegisterProvider() {
    auto dll = Directory() + L"\\PewView.NativeShell.dll";
    auto launcher = Directory() + L"\\PewView.Launcher.exe";
    auto viewer = ConfiguredViewerPath();
    auto launcherApplicationKey = std::wstring(L"Software\\Classes\\Applications\\PewView.Launcher.exe");
    auto clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsid;
    auto inprocKey = clsidKey + L"\\InprocServer32";
    auto extensionKey = std::wstring(L"Software\\Classes\\.pdf\\ShellEx\\") + thumbnailId;
    auto associationsKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\.pdf\\ShellEx\\") + thumbnailId;
    auto progIdKey = std::wstring(L"Software\\Classes\\") + progId;
    auto progIdShellExKey = progIdKey + L"\\ShellEx\\" + thumbnailId;
    auto openWithProgIdKey = std::wstring(L"Software\\Classes\\.pdf\\OpenWithProgids");
    auto capabilitiesKey = std::wstring(L"Software\\PewView\\Capabilities");
    auto userExtensionKey = std::wstring(L"Software\\Classes\\.pdf\\ShellEx\\") + thumbnailId;
    auto userAssociationsKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\.pdf\\ShellEx\\") + thumbnailId;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\CLSID\\") + clsid).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\.pdf\\ShellEx\\") + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\.pdf\\ShellEx\\") + thumbnailId).c_str());
    return SetValue(HKEY_LOCAL_MACHINE, clsidKey, nullptr, L"PewView PDF Thumbnail Provider")
        && SetValue(HKEY_LOCAL_MACHINE, inprocKey, nullptr, dll)
        && SetValue(HKEY_LOCAL_MACHINE, inprocKey, L"ThreadingModel", L"Both")
        && SetValue(HKEY_LOCAL_MACHINE, extensionKey, nullptr, clsid)
        && SetValue(HKEY_LOCAL_MACHINE, associationsKey, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, userExtensionKey, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, userAssociationsKey, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + progId,
            nullptr, L"PewView PDF")
        && (viewer.empty() || SetValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + progId +
            L"\\DefaultIcon", nullptr, viewer + L",0"))
        && (viewer.empty() || SetValue(HKEY_CURRENT_USER, launcherApplicationKey +
            L"\\DefaultIcon", nullptr, viewer + L",0"))
        && SetValue(HKEY_CURRENT_USER, launcherApplicationKey, nullptr, L"PewView PDF")
        && SetValue(HKEY_CURRENT_USER, std::wstring(L"Software\\Classes\\") + progId +
            L"\\shell\\open\\command", nullptr, L"\"" + launcher + L"\" \"%1\"")
        && SetValue(HKEY_CURRENT_USER, progIdShellExKey, nullptr, clsid)
        && SetValue(HKEY_CURRENT_USER, openWithProgIdKey, progId, L"")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey, L"ApplicationName", L"PewView")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey, L"ApplicationDescription",
            L"PDF thumbnails with forwarding to your selected viewer")
        && SetValue(HKEY_CURRENT_USER, capabilitiesKey + L"\\FileAssociations", L".pdf", progId)
        && SetValue(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", L"PewView",
            capabilitiesKey)
        && SetValue(HKEY_CURRENT_USER, L"Software\\Classes\\.pdf", nullptr, progId);
}

static void UnregisterProvider() {
    auto clsidKey = std::wstring(L"Software\\Classes\\CLSID\\") + clsid;
    auto extensionKey = std::wstring(L"Software\\Classes\\.pdf\\ShellEx\\") + thumbnailId;
    auto associationsKey = std::wstring(L"Software\\Classes\\SystemFileAssociations\\.pdf\\ShellEx\\") + thumbnailId;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsidKey.c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, (std::wstring(L"Software\\Classes\\CLSID\\") + oldClsid).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, extensionKey.c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, associationsKey.c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\") + progId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\PewView.Launcher.exe");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\PewView");
    HKEY registeredApplications{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0,
        KEY_SET_VALUE, &registeredApplications) == ERROR_SUCCESS) {
        RegDeleteValueW(registeredApplications, L"PewView");
        RegCloseKey(registeredApplications);
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\.pdf\\ShellEx\\") + thumbnailId).c_str());
    RegDeleteTreeW(HKEY_CURRENT_USER, (std::wstring(L"Software\\Classes\\SystemFileAssociations\\.pdf\\ShellEx\\") + thumbnailId).c_str());
}

static void RefreshThumbnails() {
    // Explorer keeps the thumbnail databases open, so stop only the user's
    // Explorer processes before removing the cache files.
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
