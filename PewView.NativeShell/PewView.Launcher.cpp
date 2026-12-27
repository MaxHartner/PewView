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
    const PewCategory* category = nullptr;
    std::wstring preview = ResolveFilePreview(settings, filePath, &category);

    auto universalBrowser = [&]() {
        return FindFirstExistingPath({
            L"Microsoft\\Edge\\Application\\msedge.exe",
            L"Google\\Chrome\\Application\\chrome.exe",
            L"Mozilla Firefox\\firefox.exe",
            L"BraveSoftware\\Brave-Browser\\Application\\brave.exe"
        });
    };

    std::vector<std::wstring> candidates;
    auto add = [&](const std::wstring& p) {
        if (p.empty() || IsPewViewExecutable(p)) return;
        candidates.push_back(p);
    };

    // 1. Category apps (and explicit overrides) in user order
    for (const auto& p : ResolveAllViewers(settings, filePath)) add(p);
    // 2. Detected Windows defaults for this category / preview type
    if (category) {
        add(GetLegacyPrimaryViewer(settings, category->id));
        add(ReadDetectedDefaultViewer(DetectedDefaultsKeyForCategory(category->id).c_str()));
    }
    if (const PewCategory* samePreview = FindCategoryByPreview(settings, preview)) {
        if (samePreview != category) {
            for (const auto& p : samePreview->apps) add(p);
        }
    }
    add(ReadDetectedDefaultViewer(DetectedDefaultsKeyForPreview(preview).c_str()));
    // 3. Legacy single-app settings fields
    if (preview == L"pdf") add(settings.pdfViewer);
    else if (preview == L"xml") add(settings.xmlViewer);
    else if (preview == L"html") add(settings.htmlViewer);
    else if (preview == L"text") add(settings.textViewer);
    else if (preview == L"image") add(ResolveImageViewer(settings, filePath));
    else add(settings.codeViewer);
    // 4. Built-in Windows fallbacks
    if (preview == L"pdf" || preview == L"html") add(universalBrowser());
    else if (preview == L"image") add(SystemAppPath(L"mspaint.exe"));
    add(SystemAppPath(L"notepad.exe"));

    std::wstring target;
    for (const auto& candidate : candidates) {
        if (!IsPewViewExecutable(candidate) && FileExists(candidate)) {
            target = candidate;
            break;
        }
    }

    std::wstring missingLabel = category ? category->name : (preview != L"none" ? preview : L"file");
    if (target.empty()) {
        std::wstring msg = L"No viewer is set for " + missingLabel + L" in PewView Settings.";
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
