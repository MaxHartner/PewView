#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
#include "NativeCommon.hpp"

static std::wstring SystemAppPath(const wchar_t* exeName) {
    wchar_t sysDir[MAX_PATH]{};
    GetSystemDirectoryW(sysDir, ARRAYSIZE(sysDir));
    return std::wstring(sysDir) + L"\\" + exeName;
}

static bool FileExists(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv || argc != 2) {
        if (argv) LocalFree(argv);
        MessageBoxW(nullptr, L"PewView Launcher expects one file path.", L"PewView", MB_OK | MB_ICONERROR);
        return 2;
    }

    std::wstring filePath = argv[1];
    LocalFree(argv);

    if (!FileExists(filePath)) {
        MessageBoxW(nullptr, L"The file could not be found.", L"PewView", MB_OK | MB_ICONERROR);
        return 1;
    }

    auto settings = LoadPewSettings();
    auto kind = DetectFileKind(filePath);
    std::wstring target;
    const wchar_t* missingLabel = L"PDF";

    switch (kind) {
        case PewFileKind::Xml:
            target = !settings.xmlViewer.empty() ? settings.xmlViewer : SystemAppPath(L"notepad.exe");
            missingLabel = L"XML";
            break;
        case PewFileKind::Html:
            target = !settings.htmlViewer.empty() ? settings.htmlViewer
                : (!settings.pdfViewer.empty() ? settings.pdfViewer : SystemAppPath(L"notepad.exe"));
            missingLabel = L"HTML";
            break;
        case PewFileKind::Json:
        case PewFileKind::Yaml:
        case PewFileKind::Toml:
        case PewFileKind::Markdown:
        case PewFileKind::Css:
        case PewFileKind::JavaScript:
            target = !settings.codeViewer.empty() ? settings.codeViewer
                : (!settings.xmlViewer.empty() ? settings.xmlViewer : SystemAppPath(L"notepad.exe"));
            missingLabel = L"code";
            break;
        case PewFileKind::ImageFast:
        case PewFileKind::ImageMagick:
            target = ResolveImageViewer(settings, filePath);
            if (target.empty()) target = SystemAppPath(L"mspaint.exe");
            missingLabel = L"image";
            break;
        default:
            target = settings.pdfViewer;
            missingLabel = L"PDF";
            break;
    }

    if (target.empty()) {
        std::wstring msg = std::wstring(L"No ") + missingLabel + L" viewer has been configured in PewView Settings.";
        MessageBoxW(nullptr, msg.c_str(), L"PewView", MB_OK | MB_ICONERROR);
        return 1;
    }

    if (!FileExists(target)) {
        std::wstring msg = std::wstring(L"The configured ") + missingLabel + L" viewer could not be found:\n" + target;
        MessageBoxW(nullptr, msg.c_str(), L"PewView", MB_OK | MB_ICONERROR);
        return 1;
    }

    std::wstring cmd = L"\"" + target + L"\" \"" + filePath + L"\"";
    std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        MessageBoxW(nullptr, L"Could not launch the configured viewer.", L"PewView", MB_OK | MB_ICONERROR);
        return 1;
    }

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 0;
}
