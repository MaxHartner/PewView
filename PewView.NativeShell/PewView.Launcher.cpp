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

    auto firstNonEmpty = [](std::initializer_list<std::wstring> list) -> std::wstring {
        for (const auto& s : list) {
            if (!s.empty() && !IsPewViewExecutable(s) && FileExists(s)) return s;
        }
        return {};
    };

    auto universalBrowser = [&]() {
        return FindFirstExistingPath({
            L"Microsoft\\Edge\\Application\\msedge.exe",
            L"Google\\Chrome\\Application\\chrome.exe",
            L"Mozilla Firefox\\firefox.exe",
            L"BraveSoftware\\Brave-Browser\\Application\\brave.exe"
        });
    };

    switch (kind) {
        case PewFileKind::Xml:
            target = firstNonEmpty({ settings.xmlViewer, ReadDetectedDefaultViewer(L"Xml"), SystemAppPath(L"notepad.exe") });
            missingLabel = L"XML";
            break;
        case PewFileKind::Html:
            target = firstNonEmpty({ settings.htmlViewer, ReadDetectedDefaultViewer(L"Html"), settings.pdfViewer, universalBrowser(), SystemAppPath(L"notepad.exe") });
            missingLabel = L"HTML";
            break;
        case PewFileKind::Json:
        case PewFileKind::Yaml:
        case PewFileKind::Toml:
        case PewFileKind::Markdown:
        case PewFileKind::Css:
        case PewFileKind::JavaScript:
        case PewFileKind::Sql:
            target = firstNonEmpty({ settings.codeViewer, ReadDetectedDefaultViewer(L"Code"), settings.xmlViewer, SystemAppPath(L"notepad.exe") });
            missingLabel = L"code";
            break;
        case PewFileKind::ImageFast:
        case PewFileKind::ImageMagick: {
            std::wstring ext = GetFileExtensionLower(filePath);
            const wchar_t* detKey = L"Image";
            if (ext == L".svg" || ext == L".svgz") detKey = L"Vector";
            else if (ext == L".webp" || ext == L".gif") detKey = L"Web";
            else if (ext == L".jxl" || ext == L".avif" || ext == L".heic" || ext == L".heif" || ext == L".exr" || ext == L".hdr" || ext == L".dds") detKey = L"Modern";
            target = firstNonEmpty({ ResolveImageViewer(settings, filePath), ReadDetectedDefaultViewer(detKey), settings.imageViewer, ReadDetectedDefaultViewer(L"Image"), SystemAppPath(L"mspaint.exe") });
            missingLabel = L"image";
            break;
        }
        default:
            target = firstNonEmpty({ settings.pdfViewer, ReadDetectedDefaultViewer(L"Pdf"), universalBrowser() });
            missingLabel = L"PDF";
            break;
    }

    if (target.empty() || IsPewViewExecutable(target)) {
        std::wstring msg = std::wstring(L"No non-PewView ") + missingLabel + L" viewer is configured in PewView Settings.";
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
