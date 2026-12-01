#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <thumbcache.h>
#include <winhttp.h>

#include "settings.h"
#include "NativeCommon.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace {

constexpr const char* kAppVersion = "2.0.0";

HWND GetSettingsHwnd() {
    HWND h = GetActiveWindow();
    if (!h) h = FindWindowW(nullptr, L"PewView Settings");
    return h;
}

std::wstring GetModuleDirectory(HMODULE mod) {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(mod, path, ARRAYSIZE(path));
    PathRemoveFileSpecW(path);
    return path;
}

std::wstring GetSettingsFilePath() {
    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) return {};
    std::wstring dir = std::wstring(localAppData) + L"\\PewView";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\settings.json";
}

bool FileExists(const std::wstring& path) {
    if (path.empty()) return false;
    DWORD attrs = GetFileAttributesW(path.c_str());
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring FindFirstExisting(const std::vector<std::wstring>& candidates) {
    std::wstring roots[4];
    wchar_t buf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, ARRAYSIZE(buf))) roots[0] = buf;
    if (GetEnvironmentVariableW(L"ProgramFiles", buf, ARRAYSIZE(buf))) roots[1] = buf;
    if (GetEnvironmentVariableW(L"ProgramFiles(x86)", buf, ARRAYSIZE(buf))) roots[2] = buf;
    GetSystemDirectoryW(buf, ARRAYSIZE(buf));
    roots[3] = buf;

    for (const auto& rel : candidates) {
        if (FileExists(rel)) return rel;
        for (const auto& root : roots) {
            if (root.empty()) continue;
            std::wstring full = root + L"\\" + rel;
            if (FileExists(full)) return full;
        }
    }
    return {};
}

slint::SharedString ToSlint(const std::wstring& w) {
    return slint::SharedString(WideToUtf8(w));
}

std::wstring FromSlint(const slint::SharedString& s) {
    return Utf8ToWide(std::string(s.data(), s.size()));
}

slint::Image HbitmapToSlintImage(HBITMAP hbmp) {
    if (!hbmp) return {};
    BITMAP bm{};
    if (!GetObjectW(hbmp, sizeof(bm), &bm) || bm.bmWidth <= 0 || bm.bmHeight <= 0) return {};

    slint::SharedPixelBuffer<slint::Rgba8Pixel> buf(bm.bmWidth, bm.bmHeight);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = bm.bmWidth;
    bmi.bmiHeader.biHeight = -bm.bmHeight;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    std::vector<uint8_t> bgra(static_cast<size_t>(bm.bmWidth) * bm.bmHeight * 4);
    HDC hdc = GetDC(nullptr);
    int rows = GetDIBits(hdc, hbmp, 0, bm.bmHeight, bgra.data(), &bmi, DIB_RGB_COLORS);
    ReleaseDC(nullptr, hdc);
    if (rows == 0) return {};

    auto* dst = buf.begin();
    for (int i = 0; i < bm.bmWidth * bm.bmHeight; ++i) {
        uint8_t b = bgra[i * 4 + 0], g = bgra[i * 4 + 1], r = bgra[i * 4 + 2], a = bgra[i * 4 + 3];
        if (a > 0 && a < 255) {
            r = static_cast<uint8_t>((std::min)(255, r * 255 / a));
            g = static_cast<uint8_t>((std::min)(255, g * 255 / a));
            b = static_cast<uint8_t>((std::min)(255, b * 255 / a));
        }
        dst[i] = slint::Rgba8Pixel{ r, g, b, a };
    }
    return slint::Image(buf);
}

slint::Image ExtractExeIcon(const std::wstring& exePath) {
    if (!FileExists(exePath)) return {};
    SHFILEINFOW sfi{};
    if (!SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) || !sfi.hIcon) {
        return {};
    }

    slint::Image result;
    ICONINFO ii{};
    if (GetIconInfo(sfi.hIcon, &ii)) {
        BITMAP bm{};
        if (ii.hbmColor && GetObjectW(ii.hbmColor, sizeof(bm), &bm) && bm.bmWidth > 0 && bm.bmHeight > 0) {
            int w = bm.bmWidth, h = bm.bmHeight;
            BITMAPINFO bmi{};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            std::vector<uint8_t> bgra(static_cast<size_t>(w) * h * 4);
            HDC hdc = GetDC(nullptr);
            if (GetDIBits(hdc, ii.hbmColor, 0, h, bgra.data(), &bmi, DIB_RGB_COLORS)) {
                slint::SharedPixelBuffer<slint::Rgba8Pixel> buf(w, h);
                auto* dst = buf.begin();
                bool anyAlpha = false;
                for (int i = 0; i < w * h; ++i) {
                    if (bgra[i * 4 + 3] != 0) { anyAlpha = true; break; }
                }
                for (int i = 0; i < w * h; ++i) {
                    uint8_t b = bgra[i * 4 + 0], g = bgra[i * 4 + 1], r = bgra[i * 4 + 2];
                    uint8_t a = anyAlpha ? bgra[i * 4 + 3] : 255;
                    dst[i] = slint::Rgba8Pixel{ r, g, b, a };
                }
                result = slint::Image(buf);
            }
            ReleaseDC(nullptr, hdc);
        }
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
    }
    DestroyIcon(sfi.hIcon);
    return result;
}

std::wstring UnquoteExePath(const std::wstring& raw) {
    std::wstring s = raw;
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    if (s.empty()) return {};
    if (s.front() == L'"') {
        size_t end = s.find(L'"', 1);
        return (end == std::wstring::npos) ? s.substr(1) : s.substr(1, end - 1);
    }
    auto exePos = ToLowerCopy(s).find(L".exe");
    if (exePos != std::wstring::npos) {
        return s.substr(0, exePos + 4);
    }
    return s;
}

struct DiscoveredApp {
    std::wstring name;
    std::wstring path;
    slint::Image icon;
};

std::vector<DiscoveredApp> DiscoverInstalledApps() {
    std::vector<DiscoveredApp> out;
    auto addUnique = [&](const std::wstring& rawPath) {
        std::wstring path = UnquoteExePath(rawPath);
        if (!FileExists(path)) return;
        std::wstring lower = ToLowerCopy(path);
        if (lower.find(L"pewview") != std::wstring::npos || lower.find(L"unins") != std::wstring::npos
            || lower.find(L"setup") != std::wstring::npos || lower.find(L"update") != std::wstring::npos) {
            return;
        }
        for (const auto& existing : out) {
            if (_wcsicmp(existing.path.c_str(), path.c_str()) == 0) return;
        }
        out.push_back({ FriendlyExeDisplayName(path), path, ExtractExeIcon(path) });
    };

    const std::vector<std::wstring> candidates = {
        L"BraveSoftware\\Brave-Browser\\Application\\brave.exe",
        L"Thorium\\Application\\thorium.exe",
        L"Microsoft\\Edge\\Application\\msedge.exe",
        L"Google\\Chrome\\Application\\chrome.exe",
        L"Mozilla Firefox\\firefox.exe",
        L"SumatraPDF\\SumatraPDF.exe",
        L"Adobe\\Acrobat DC\\Acrobat\\Acrobat.exe",
        L"Programs\\Microsoft VS Code\\Code.exe",
        L"Microsoft VS Code\\Code.exe",
        L"Programs\\cursor\\Cursor.exe",
        L"Notepad++\\notepad++.exe",
        L"Sublime Text\\sublime_text.exe",
        L"DBeaver\\dbeaver.exe",
        L"Programs\\DBeaver\\dbeaver.exe",
        L"HeidiSQL\\heidisql.exe",
        L"paint.net\\PaintDotNet.exe",
        L"Inkscape\\bin\\inkscape.exe",
        L"Inkscape\\inkscape.exe",
        L"IrfanView\\i_view64.exe",
        L"XnViewMP\\xnviewmp.exe",
        L"ImageGlass\\ImageGlass.exe",
        L"Honeyview\\Honeyview.exe",
        L"GIMP 2\\bin\\gimp-2.10.exe",
        L"notepad.exe",
        L"mspaint.exe"
    };

    wchar_t buf[MAX_PATH]{};
    std::vector<std::wstring> roots;
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, ARRAYSIZE(buf))) roots.emplace_back(buf);
    if (GetEnvironmentVariableW(L"ProgramFiles", buf, ARRAYSIZE(buf))) roots.emplace_back(buf);
    if (GetEnvironmentVariableW(L"ProgramFiles(x86)", buf, ARRAYSIZE(buf))) roots.emplace_back(buf);
    GetSystemDirectoryW(buf, ARRAYSIZE(buf));
    roots.emplace_back(buf);

    for (const auto& rel : candidates) {
        for (const auto& root : roots) {
            addUnique(root + L"\\" + rel);
        }
    }

    // Scan Registry App Paths and StartMenuInternet browsers
    for (HKEY root : { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE }) {
        HKEY appPaths{};
        if (RegOpenKeyExW(root, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths", 0, KEY_READ, &appPaths) == ERROR_SUCCESS) {
            wchar_t subName[256]{};
            for (DWORD i = 0; ; ++i) {
                DWORD subLen = ARRAYSIZE(subName);
                if (RegEnumKeyExW(appPaths, i, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
                HKEY sub{};
                if (RegOpenKeyExW(appPaths, subName, 0, KEY_READ, &sub) == ERROR_SUCCESS) {
                    wchar_t val[MAX_PATH * 2]{};
                    DWORD sz = sizeof(val), type = 0;
                    if (RegQueryValueExW(sub, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(val), &sz) == ERROR_SUCCESS
                        && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                        wchar_t expanded[MAX_PATH * 2]{};
                        ExpandEnvironmentStringsW(val, expanded, ARRAYSIZE(expanded));
                        addUnique(expanded);
                    }
                    RegCloseKey(sub);
                }
            }
            RegCloseKey(appPaths);
        }

        HKEY browsers{};
        if (RegOpenKeyExW(root, L"Software\\Clients\\StartMenuInternet", 0, KEY_READ, &browsers) == ERROR_SUCCESS) {
            wchar_t subName[256]{};
            for (DWORD i = 0; ; ++i) {
                DWORD subLen = ARRAYSIZE(subName);
                if (RegEnumKeyExW(browsers, i, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
                HKEY cmd{};
                std::wstring cmdKey = std::wstring(subName) + L"\\shell\\open\\command";
                if (RegOpenKeyExW(browsers, cmdKey.c_str(), 0, KEY_READ, &cmd) == ERROR_SUCCESS) {
                    wchar_t val[MAX_PATH * 2]{};
                    DWORD sz = sizeof(val), type = 0;
                    if (RegQueryValueExW(cmd, nullptr, nullptr, &type, reinterpret_cast<BYTE*>(val), &sz) == ERROR_SUCCESS
                        && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                        addUnique(val);
                    }
                    RegCloseKey(cmd);
                }
            }
            RegCloseKey(browsers);
        }
    }

    std::sort(out.begin(), out.end(), [](const DiscoveredApp& a, const DiscoveredApp& b) {
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    return out;
}

std::string JsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else out.push_back(c);
    }
    return out;
}

bool SavePewSettings(const PewSettings& s) {
    std::wstring path = GetSettingsFilePath();
    if (path.empty()) return false;

    std::string json = "{\n";
    auto writeStr = [&](const char* key, const std::wstring& val, bool comma = true) {
        if (val.empty()) json += "  \"" + std::string(key) + "\": null";
        else json += "  \"" + std::string(key) + "\": \"" + JsonEscape(WideToUtf8(val)) + "\"";
        if (comma) json += ",";
        json += "\n";
    };

    writeStr("ExecutablePath", s.pdfViewer);
    writeStr("XmlExecutablePath", s.xmlViewer);
    writeStr("HtmlExecutablePath", s.htmlViewer);
    json += "  \"HtmlPreviewMode\": \"" + std::string(s.htmlRenderedMode ? "RenderedPage" : "CodeSummary") + "\",\n";
    writeStr("ImageExecutablePath", s.imageViewer);
    writeStr("VectorImageExecutablePath", s.vectorImageViewer);
    writeStr("WebImageExecutablePath", s.webImageViewer);
    writeStr("ModernImageExecutablePath", s.modernImageViewer);

    if (s.imageExtensionViewers.empty()) {
        json += "  \"ImageExtensionViewers\": null,\n";
    } else {
        json += "  \"ImageExtensionViewers\": {\n";
        for (size_t i = 0; i < s.imageExtensionViewers.size(); ++i) {
            json += "    \"" + JsonEscape(WideToUtf8(s.imageExtensionViewers[i].first)) + "\": \""
                 + JsonEscape(WideToUtf8(s.imageExtensionViewers[i].second)) + "\"";
            if (i + 1 < s.imageExtensionViewers.size()) json += ",";
            json += "\n";
        }
        json += "  },\n";
    }

    writeStr("CodeExecutablePath", s.codeViewer);
    const char* badgeStr = "TopRightPill";
    if (s.pdfBadgeStyle == PdfBadgeStyle::BottomRightPill) badgeStr = "BottomRightPill";
    else if (s.pdfBadgeStyle == PdfBadgeStyle::BorderOnly) badgeStr = "BorderOnly";
    json += "  \"PdfBadgeStyle\": \"" + std::string(badgeStr) + "\",\n";

    if (s.additionalViewers.empty()) {
        json += "  \"AdditionalViewers\": null,\n";
    } else {
        json += "  \"AdditionalViewers\": {\n";
        for (size_t i = 0; i < s.additionalViewers.size(); ++i) {
            json += "    \"" + JsonEscape(WideToUtf8(s.additionalViewers[i].first)) + "\": [";
            const auto& arr = s.additionalViewers[i].second;
            for (size_t j = 0; j < arr.size(); ++j) {
                json += "\"" + JsonEscape(WideToUtf8(arr[j])) + "\"";
                if (j + 1 < arr.size()) json += ", ";
            }
            json += "]";
            if (i + 1 < s.additionalViewers.size()) json += ",";
            json += "\n";
        }
        json += "  },\n";
    }

    json += std::string("  \"EnablePdfThumbnails\": ") + (s.enablePdfThumbnails ? "true" : "false") + ",\n";
    json += std::string("  \"EnableXmlThumbnails\": ") + (s.enableXmlThumbnails ? "true" : "false") + ",\n";
    json += std::string("  \"EnableHtmlThumbnails\": ") + (s.enableHtmlThumbnails ? "true" : "false") + ",\n";
    json += std::string("  \"EnableCodeThumbnails\": ") + (s.enableCodeThumbnails ? "true" : "false") + ",\n";
    json += std::string("  \"EnableImageThumbnails\": ") + (s.enableImageThumbnails ? "true" : "false") + "\n";
    json += "}\n";

    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(file, json.data(), static_cast<DWORD>(json.size()), &written, nullptr);
    CloseHandle(file);
    return ok && written == json.size();
}

bool IsSystemDarkMode() {
    HKEY key{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD val = 1, size = sizeof(val), type = 0;
    bool dark = (RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<BYTE*>(&val), &size) == ERROR_SUCCESS
                 && type == REG_DWORD && val == 0);
    RegCloseKey(key);
    return dark;
}

std::wstring BrowseExeDialog(const wchar_t* title) {
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetSettingsHwnd();
    ofn.lpstrFilter = L"Applications (*.exe)\0*.exe\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = title;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring{};
}

std::wstring BrowseTestFileDialog() {
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetSettingsHwnd();
    ofn.lpstrFilter = L"Supported Files\0*.pdf;*.xml;*.html;*.htm;*.sql;*.json;*.yaml;*.yml;*.toml;*.md;*.css;*.js;*.png;*.jpg;*.jpeg;*.webp;*.jxl;*.avif;*.heic;*.svg;*.gif;*.bmp;*.qoi;*.psd\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = L"Choose a file to test PewView thumbnail & InfoTip";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring{};
}

void ApplyDefaultsIfEmpty(PewSettings& s) {
    SanitizePewSettings(s);

    auto browser = FindFirstExisting({
        L"Microsoft\\Edge\\Application\\msedge.exe",
        L"Google\\Chrome\\Application\\chrome.exe",
        L"Mozilla Firefox\\firefox.exe",
        L"BraveSoftware\\Brave-Browser\\Application\\brave.exe",
        L"Thorium\\Application\\thorium.exe"
    });
    auto codeEd = FindFirstExisting({
        L"Programs\\Microsoft VS Code\\Code.exe",
        L"Microsoft VS Code\\Code.exe",
        L"Notepad++\\notepad++.exe",
        L"notepad.exe"
    });
    auto imgEd = FindFirstExisting({
        L"paint.net\\PaintDotNet.exe",
        L"IrfanView\\i_view64.exe",
        L"XnViewMP\\xnviewmp.exe",
        L"ImageGlass\\ImageGlass.exe",
        L"mspaint.exe"
    });
    auto vecEd = FindFirstExisting({
        L"Inkscape\\bin\\inkscape.exe",
        L"Inkscape\\inkscape.exe"
    });

    auto pickDefault = [](std::wstring& field, const wchar_t* detectedKey, const std::wstring& fallback) {
        if (!field.empty() && !IsPewViewExecutable(field)) return;
        std::wstring detected = ReadDetectedDefaultViewer(detectedKey);
        field = !detected.empty() ? detected : fallback;
    };

    pickDefault(s.pdfViewer, L"Pdf", browser);
    pickDefault(s.xmlViewer, L"Xml", codeEd);
    pickDefault(s.htmlViewer, L"Html", !browser.empty() ? browser : codeEd);
    pickDefault(s.codeViewer, L"Code", codeEd);
    pickDefault(s.imageViewer, L"Image", imgEd);
    pickDefault(s.vectorImageViewer, L"Vector", !vecEd.empty() ? vecEd : (!browser.empty() ? browser : imgEd));
    pickDefault(s.webImageViewer, L"Web", !browser.empty() ? browser : imgEd);
    pickDefault(s.modernImageViewer, L"Modern", imgEd);
}

void UpdateHealthBanner(SettingsWindow& ui, int& healthMode) {
    HKEY clsidKey{};
    bool registered = (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Classes\\CLSID\\{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}", 0, KEY_READ, &clsidKey) == ERROR_SUCCESS);
    if (registered) RegCloseKey(clsidKey);

    bool hasDefault = false;
    const wchar_t* checkExts[] = { L".pdf", L".xml", L".html", L".png", L".jpg", L".webp", L".jxl", L".json", L".md", L".sql" };
    for (const auto* ext : checkExts) {
        std::wstring keyPath = std::wstring(L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\") + ext + L"\\UserChoice";
        HKEY uc{};
        if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_READ, &uc) == ERROR_SUCCESS) {
            wchar_t val[128]{};
            DWORD size = sizeof(val), type = 0;
            if (RegQueryValueExW(uc, L"ProgId", nullptr, &type, reinterpret_cast<BYTE*>(val), &size) == ERROR_SUCCESS
                && type == REG_SZ && _wcsnicmp(val, L"PewView.", 8) == 0) {
                hasDefault = true;
            }
            RegCloseKey(uc);
            if (hasDefault) break;
        }
    }

    if (!registered) {
        healthMode = 1;
        ui.set_health_title("Explorer integration needs registration");
        ui.set_health_detail("PewView.NativeShell.dll is not registered in HKLM. Click Repair to enable thumbnails, icons & menu.");
        ui.set_health_action_label("Repair");
        ui.set_show_health_action(true);
    } else if (!hasDefault) {
        healthMode = 2;
        ui.set_health_title("Thumbnails active • Set PewView as default app");
        ui.set_health_detail("Set PewView as your default app in Windows to enable custom file icons, double-click & menu.");
        ui.set_health_action_label("Default Apps...");
        ui.set_show_health_action(true);
    } else {
        healthMode = 0;
        ui.set_health_title("Healthy • Native C++17 thumbnails, icons & routing active");
        ui.set_health_detail("Shell extension is registered and PewView is set as default for your selected types.");
        ui.set_show_health_action(false);
    }
}

struct CategoryBinding {
    std::string uiKey;
    std::wstring routingKey;
    std::vector<std::wstring> paths;
    std::shared_ptr<slint::VectorModel<AssignedApp>> model;
    std::function<std::wstring&(PewSettings&)> primaryField;
    std::function<void(SettingsWindow&, std::shared_ptr<slint::VectorModel<AssignedApp>>, const slint::SharedString&)> applyUi;
};

void RebuildCategoryUi(CategoryBinding& cat, SettingsWindow& ui) {
    cat.model = std::make_shared<slint::VectorModel<AssignedApp>>();
    for (size_t i = 0; i < cat.paths.size(); ++i) {
        cat.model->push_back(AssignedApp{
            ToSlint(FriendlyExeDisplayName(cat.paths[i])),
            ToSlint(cat.paths[i]),
            ExtractExeIcon(cat.paths[i]),
            i == 0
        });
    }

    std::string summary;
    if (cat.paths.empty()) {
        summary = "No app assigned yet";
    } else if (cat.paths.size() == 1) {
        summary = "Double-click: " + WideToUtf8(FriendlyExeDisplayName(cat.paths[0])) + "  (add a 2nd app to enable hover menu)";
    } else {
        summary = "Double-click: " + WideToUtf8(FriendlyExeDisplayName(cat.paths[0])) + "  •  Hover menu: ";
        for (size_t i = 1; i < cat.paths.size(); ++i) {
            summary += WideToUtf8(FriendlyExeDisplayName(cat.paths[i]));
            if (i + 1 < cat.paths.size()) summary += ", ";
        }
    }
    cat.applyUi(ui, cat.model, slint::SharedString(summary));
}

void RebuildOverridesUi(const PewSettings& s, SettingsWindow& ui) {
    auto ovModel = std::make_shared<slint::VectorModel<OverrideItem>>();
    for (const auto& pair : s.imageExtensionViewers) {
        ovModel->push_back(OverrideItem{
            ToSlint(pair.first),
            ToSlint(FriendlyExeDisplayName(pair.second)),
            ToSlint(pair.second),
            ExtractExeIcon(pair.second)
        });
    }
    ui.set_overrides(ovModel);
}

std::vector<CategoryBinding> BuildCategoryBindings() {
    return {
        { "pdf", L"pdf", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.pdfViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_pdf_apps(m); u.set_pdf_summary(sum); } },
        { "code", L"code", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.codeViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_code_apps(m); u.set_code_summary(sum); } },
        { "xml", L"xml", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.xmlViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_xml_apps(m); u.set_xml_summary(sum); } },
        { "html", L"html", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.htmlViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_html_apps(m); u.set_html_summary(sum); } },
        { "raster", L"image.raster", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.imageViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_raster_apps(m); u.set_raster_summary(sum); } },
        { "vector", L"image.vector", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.vectorImageViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_vector_apps(m); u.set_vector_summary(sum); } },
        { "web", L"image.web", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.webImageViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_web_apps(m); u.set_web_summary(sum); } },
        { "modern", L"image.modern", {}, nullptr,
          [](PewSettings& s) -> std::wstring& { return s.modernImageViewer; },
          [](SettingsWindow& u, auto m, auto sum) { u.set_modern_apps(m); u.set_modern_summary(sum); } }
    };
}

void SyncUiFromSettings(SettingsWindow& ui, PewSettings& s, std::vector<CategoryBinding>& cats) {
    for (auto& cat : cats) {
        cat.paths.clear();
        auto addUnique = [&](const std::wstring& p) {
            if (p.empty()) return;
            for (const auto& ex : cat.paths) {
                if (_wcsicmp(ex.c_str(), p.c_str()) == 0) return;
            }
            cat.paths.push_back(p);
        };
        addUnique(cat.primaryField(s));
        for (const auto& pair : s.additionalViewers) {
            if (pair.first == cat.routingKey) {
                for (const auto& p : pair.second) addUnique(p);
            }
        }
        RebuildCategoryUi(cat, ui);
    }

    ui.set_pdf_badge_index(static_cast<int>(s.pdfBadgeStyle));
    ui.set_html_mode_index(s.htmlRenderedMode ? 1 : 0);
    ui.set_enable_pdf(s.enablePdfThumbnails);
    ui.set_enable_xml(s.enableXmlThumbnails);
    ui.set_enable_html(s.enableHtmlThumbnails);
    ui.set_enable_code(s.enableCodeThumbnails);
    ui.set_enable_image(s.enableImageThumbnails);
    RebuildOverridesUi(s, ui);
}

void SyncSettingsFromState(const SettingsWindow& ui, PewSettings& s, const std::vector<CategoryBinding>& cats) {
    // Preserve any non-category custom extension entries in additionalViewers
    std::vector<std::pair<std::wstring, std::vector<std::wstring>>> extraList;
    for (const auto& pair : s.additionalViewers) {
        bool isCat = false;
        for (const auto& cat : cats) {
            if (pair.first == cat.routingKey) { isCat = true; break; }
        }
        if (!isCat) extraList.push_back(pair);
    }

    for (const auto& cat : cats) {
        cat.primaryField(s) = cat.paths.empty() ? L"" : cat.paths[0];
        if (cat.paths.size() >= 2) {
            std::vector<std::wstring> alts(cat.paths.begin() + 1, cat.paths.end());
            extraList.emplace_back(cat.routingKey, std::move(alts));
        }
    }
    s.additionalViewers = std::move(extraList);

    int b = ui.get_pdf_badge_index();
    s.pdfBadgeStyle = (b == 1) ? PdfBadgeStyle::BottomRightPill : ((b == 2) ? PdfBadgeStyle::BorderOnly : PdfBadgeStyle::TopRightPill);
    s.htmlRenderedMode = (ui.get_html_mode_index() == 1);
    s.enablePdfThumbnails = ui.get_enable_pdf();
    s.enableXmlThumbnails = ui.get_enable_xml();
    s.enableHtmlThumbnails = ui.get_enable_html();
    s.enableCodeThumbnails = ui.get_enable_code();
    s.enableImageThumbnails = ui.get_enable_image();
}

std::tuple<int, int, int> ParseSemver(const std::string& raw) {
    std::string s = raw;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
    int maj = 0, min = 0, pat = 0;
    std::sscanf(s.c_str(), "%d.%d.%d", &maj, &min, &pat);
    return { maj, min, pat };
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    OleInitialize(nullptr);

    auto ui = SettingsWindow::create();
    ui->set_dark_mode(IsSystemDarkMode());

    PewSettings settings = LoadPewSettings();
    ApplyDefaultsIfEmpty(settings);
    auto categories = BuildCategoryBindings();
    SyncUiFromSettings(*ui, settings, categories);

    std::vector<DiscoveredApp> discoveredApps = DiscoverInstalledApps();
    std::vector<DiscoveredApp> filteredApps = discoveredApps;
    auto populateFilteredModel = [&](const std::string& queryUtf8) {
        std::wstring q = ToLowerCopy(Utf8ToWide(queryUtf8));
        filteredApps.clear();
        auto model = std::make_shared<slint::VectorModel<AppEntry>>();
        for (const auto& app : discoveredApps) {
            if (!q.empty() && ToLowerCopy(app.name).find(q) == std::wstring::npos
                && ToLowerCopy(app.path).find(q) == std::wstring::npos) {
                continue;
            }
            filteredApps.push_back(app);
            model->push_back(AppEntry{ ToSlint(app.name), ToSlint(app.path), app.icon });
        }
        ui->set_filtered_apps(model);
    };
    populateFilteredModel("");

    bool savedHtmlMode = settings.htmlRenderedMode;
    PdfBadgeStyle savedBadgeStyle = settings.pdfBadgeStyle;
    int healthMode = 0;
    UpdateHealthBanner(*ui, healthMode);

    std::string latestReleaseUrl = "https://github.com/MaxHartner/PewView/releases";
    std::atomic<bool> updateCheckBusy{ false };

    auto findCategory = [&](const std::string& key) -> CategoryBinding* {
        for (auto& cat : categories) {
            if (cat.uiKey == key) return &cat;
        }
        return nullptr;
    };

    auto applyChosenExe = [&](const std::string& key, const std::wstring& path) {
        if (path.empty()) return;
        if (IsPewViewExecutable(path)) {
            ui->set_status_text("PewView cannot select itself as a viewer (prevents an infinite open loop).");
            return;
        }
        if (key == "__override__") {
            std::wstring ext = ToLowerCopy(FromSlint(ui->get_override_ext()));
            while (!ext.empty() && iswspace(ext.front())) ext.erase(ext.begin());
            while (!ext.empty() && iswspace(ext.back())) ext.pop_back();
            if (ext.empty()) {
                ui->set_status_text("Enter a file extension (such as .psd or .jxl) first.");
                return;
            }
            if (ext[0] != L'.') ext = L"." + ext;
            bool updated = false;
            for (auto& pair : settings.imageExtensionViewers) {
                if (pair.first == ext) { pair.second = path; updated = true; break; }
            }
            if (!updated) settings.imageExtensionViewers.emplace_back(ext, path);
            RebuildOverridesUi(settings, *ui);
            ui->set_status_text(slint::SharedString("Set override " + WideToUtf8(ext) + " -> " + WideToUtf8(FriendlyExeDisplayName(path)) + " (click Save settings)."));
            return;
        }
        if (auto* cat = findCategory(key)) {
            for (const auto& existing : cat->paths) {
                if (_wcsicmp(existing.c_str(), path.c_str()) == 0) {
                    ui->set_status_text(slint::SharedString(WideToUtf8(FriendlyExeDisplayName(path)) + " is already in this category."));
                    return;
                }
            }
            cat->paths.push_back(path);
            RebuildCategoryUi(*cat, *ui);
            ui->set_status_text(slint::SharedString("Added " + WideToUtf8(FriendlyExeDisplayName(path)) + " (click Save settings to apply)."));
        }
    };

    auto launchSetup = [&](const wchar_t* args, bool waitAsync) {
        std::wstring setup = GetModuleDirectory(nullptr) + L"\\PewView.NativeSetup.exe";
        SHELLEXECUTEINFOW sei{ sizeof(sei) };
        sei.fMask = waitAsync ? SEE_MASK_NOCLOSEPROCESS : 0;
        sei.hwnd = GetSettingsHwnd();
        sei.lpVerb = L"runas";
        sei.lpFile = setup.c_str();
        sei.lpParameters = args;
        sei.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&sei) && waitAsync && sei.hProcess) {
            HANDLE hProc = sei.hProcess;
            std::thread([hProc, uiWeak = slint::ComponentWeakHandle<SettingsWindow>(ui), &healthMode]() {
                WaitForSingleObject(hProc, 60000);
                CloseHandle(hProc);
                SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
                slint::invoke_from_event_loop([uiWeak, &healthMode]() {
                    if (auto locked = uiWeak.lock()) {
                        UpdateHealthBanner(**locked, healthMode);
                        (*locked)->set_status_text("Shell registration updated.");
                    }
                });
            }).detach();
        }
    };

    ui->on_open_app_picker([&](slint::SharedString kind) {
        std::string k(kind.data(), kind.size());
        ui->set_picker_target_key(kind);
        ui->set_picker_title(k == "__override__" ? "Choose override application" : "Choose application to add");
        ui->set_picker_filter("");
        populateFilteredModel("");
        ui->set_picker_open(true);
    });

    ui->on_filter_picker([&](slint::SharedString txt) {
        populateFilteredModel(std::string(txt.data(), txt.size()));
    });

    ui->on_select_app_from_picker([&](int idx) {
        ui->set_picker_open(false);
        if (idx < 0 || idx >= static_cast<int>(filteredApps.size())) return;
        std::string key(ui->get_picker_target_key().data(), ui->get_picker_target_key().size());
        applyChosenExe(key, filteredApps[idx].path);
    });

    ui->on_browse_picker_exe([&]() {
        std::wstring chosen = BrowseExeDialog(L"Choose application executable (.exe)");
        if (chosen.empty()) return;
        ui->set_picker_open(false);
        std::string key(ui->get_picker_target_key().data(), ui->get_picker_target_key().size());
        applyChosenExe(key, chosen);
    });

    ui->on_make_default_app([&](slint::SharedString catKey, int idx) {
        auto* cat = findCategory(std::string(catKey.data(), catKey.size()));
        if (!cat || idx <= 0 || idx >= static_cast<int>(cat->paths.size())) return;
        std::wstring chosen = cat->paths[idx];
        cat->paths.erase(cat->paths.begin() + idx);
        cat->paths.insert(cat->paths.begin(), chosen);
        RebuildCategoryUi(*cat, *ui);
        ui->set_status_text(slint::SharedString(WideToUtf8(FriendlyExeDisplayName(chosen)) + " set as double-click default (click Save settings)."));
    });

    ui->on_remove_assigned_app([&](slint::SharedString catKey, int idx) {
        auto* cat = findCategory(std::string(catKey.data(), catKey.size()));
        if (!cat || idx < 0 || idx >= static_cast<int>(cat->paths.size())) return;
        cat->paths.erase(cat->paths.begin() + idx);
        RebuildCategoryUi(*cat, *ui);
        ui->set_status_text("Removed app from category (click Save settings to apply).");
    });

    ui->on_add_override_via_picker([&]() {
        ui->set_picker_target_key("__override__");
        ui->set_picker_title("Choose override application");
        ui->set_picker_filter("");
        populateFilteredModel("");
        ui->set_picker_open(true);
    });

    ui->on_remove_override([&](int idx) {
        if (idx < 0 || idx >= static_cast<int>(settings.imageExtensionViewers.size())) return;
        settings.imageExtensionViewers.erase(settings.imageExtensionViewers.begin() + idx);
        RebuildOverridesUi(settings, *ui);
        ui->set_status_text("Removed override (click Save settings to apply).");
    });

    ui->on_clear_overrides([&]() {
        settings.imageExtensionViewers.clear();
        RebuildOverridesUi(settings, *ui);
        ui->set_status_text("Cleared per-extension overrides (click Save settings to apply).");
    });

    ui->on_test_preview([&]() {
        std::wstring path = BrowseTestFileDialog();
        if (path.empty()) return;

        auto t0 = std::chrono::steady_clock::now();
        static const CLSID clsidThumb = { 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x02 } };
        static const CLSID clsidTip = { 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x04 } };
        static const IID iidInitWithFile = { 0xb7d14566, 0x0509, 0x4cce, { 0xa7, 0x1f, 0x0a, 0x55, 0x42, 0x33, 0xbd, 0x9b } };
        static const IID iidThumbProvider = { 0xe357fccd, 0xa995, 0x4576, { 0xb0, 0x1f, 0x23, 0x46, 0x30, 0x15, 0x4e, 0x96 } };
        static const IID iidPersistFile = { 0x0000010b, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
        static const IID iidQueryInfo = { 0x00021500, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };

        static HMODULE localShellMod = nullptr;
        auto createComObj = [&](REFCLSID clsid, REFIID iid, void** out) -> HRESULT {
            HRESULT res = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, iid, out);
            if (SUCCEEDED(res)) return res;
            if (!localShellMod) {
                std::wstring dll = GetModuleDirectory(nullptr) + L"\\PewView.NativeShell.dll";
                localShellMod = LoadLibraryW(dll.c_str());
            }
            if (!localShellMod) return res;
            using GetObjFn = HRESULT(WINAPI*)(REFCLSID, REFIID, void**);
            auto fn = reinterpret_cast<GetObjFn>(GetProcAddress(localShellMod, "DllGetClassObject"));
            if (!fn) return res;
            IClassFactory* factory = nullptr;
            res = fn(clsid, IID_IClassFactory, reinterpret_cast<void**>(&factory));
            if (SUCCEEDED(res) && factory) {
                res = factory->CreateInstance(nullptr, iid, out);
                factory->Release();
            }
            return res;
        };

        IInitializeWithFile* initFile = nullptr;
        HBITMAP hbmp = nullptr;
        HRESULT hr = createComObj(clsidThumb, iidInitWithFile, reinterpret_cast<void**>(&initFile));
        if (SUCCEEDED(hr) && initFile) {
            hr = initFile->Initialize(path.c_str(), 0);
            if (SUCCEEDED(hr)) {
                IThumbnailProvider* tp = nullptr;
                hr = initFile->QueryInterface(iidThumbProvider, reinterpret_cast<void**>(&tp));
                if (SUCCEEDED(hr) && tp) {
                    WTS_ALPHATYPE alpha{};
                    hr = tp->GetThumbnail(256, &hbmp, &alpha);
                    tp->Release();
                }
            }
            initFile->Release();
        }
        auto t1 = std::chrono::steady_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

        std::wstring tipStr;
        IPersistFile* pf = nullptr;
        if (SUCCEEDED(createComObj(clsidTip, iidPersistFile, reinterpret_cast<void**>(&pf))) && pf) {
            if (SUCCEEDED(pf->Load(path.c_str(), 0))) {
                IQueryInfo* qi = nullptr;
                if (SUCCEEDED(pf->QueryInterface(iidQueryInfo, reinterpret_cast<void**>(&qi))) && qi) {
                    PWSTR tip = nullptr;
                    if (SUCCEEDED(qi->GetInfoTip(0, &tip)) && tip) {
                        tipStr = tip;
                        CoTaskMemFree(tip);
                    }
                    qi->Release();
                }
            }
            pf->Release();
        }
        ui->set_preview_infotip(ToSlint(tipStr));

        if (SUCCEEDED(hr) && hbmp) {
            BITMAP bm{};
            GetObjectW(hbmp, sizeof(bm), &bm);
            ui->set_preview_image(HbitmapToSlintImage(hbmp));
            DeleteObject(hbmp);
            char msg[256]{};
            const wchar_t* fname = PathFindFileNameW(path.c_str());
            std::snprintf(msg, sizeof(msg), "%s • %dx%d • %.1f ms",
                          WideToUtf8(fname ? fname : L"").c_str(), bm.bmWidth, bm.bmHeight, ms);
            ui->set_preview_status(msg);
        } else {
            ui->set_preview_status("Preview failed for this file.");
        }
    });

    ui->on_set_default_apps([&]() {
        HINSTANCE res = ShellExecuteW(GetSettingsHwnd(), L"open", L"ms-settings:defaultapps?registeredAppUser=PewView", nullptr, nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<INT_PTR>(res) <= 32) {
            ShellExecuteW(GetSettingsHwnd(), L"open", L"ms-settings:defaultapps", nullptr, nullptr, SW_SHOWNORMAL);
        }
        ui->set_status_text("Opened Windows Default Apps (select PewView to assign file types).");
    });

    ui->on_health_action([&]() {
        if (healthMode == 1) {
            launchSetup(L"--register", true);
        } else if (healthMode == 2) {
            ShellExecuteW(GetSettingsHwnd(), L"open", L"ms-settings:defaultapps?registeredAppUser=PewView", nullptr, nullptr, SW_SHOWNORMAL);
        }
    });

    ui->on_reset_defaults([&]() {
        if (MessageBoxW(GetSettingsHwnd(), L"Reset all PewView settings to defaults?", L"PewView", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        settings = PewSettings{};
        ApplyDefaultsIfEmpty(settings);
        SyncUiFromSettings(*ui, settings, categories);
        SavePewSettings(settings);
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        ui->set_status_text("Reset to defaults.");
    });

    ui->on_save_settings([&]() {
        SyncSettingsFromState(*ui, settings, categories);
        if (SavePewSettings(settings)) {
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            bool needRefresh = (settings.htmlRenderedMode != savedHtmlMode) || (settings.pdfBadgeStyle != savedBadgeStyle);
            savedHtmlMode = settings.htmlRenderedMode;
            savedBadgeStyle = settings.pdfBadgeStyle;
            ui->set_status_text("Settings saved. Explorer cache notified.");
            if (needRefresh && MessageBoxW(GetSettingsHwnd(), L"Preview style changed. Refresh Windows Explorer's thumbnail cache now?", L"PewView", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                launchSetup(L"--refresh-thumbnails", false);
            }
        } else {
            ui->set_status_text("Could not save settings.json.");
        }
    });

    ui->on_refresh_thumbnails([&]() {
        launchSetup(L"--refresh-thumbnails", false);
        ui->set_status_text("Thumbnail cache refresh started.");
    });

    ui->on_check_updates([&]() {
        if (updateCheckBusy.exchange(true)) return;
        ui->set_update_checking(true);
        ui->set_show_update_link(false);
        ui->set_update_banner("Checking GitHub for updates...");
        ui->set_status_text("Checking GitHub Releases...");

        std::thread([uiWeak = slint::ComponentWeakHandle<SettingsWindow>(ui), &updateCheckBusy, &latestReleaseUrl]() {
            DWORD httpStatus = 0;
            bool networkOk = false;
            std::string body;

            HINTERNET hSession = WinHttpOpen(L"PewView/2.0.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
            if (!hSession) {
                hSession = WinHttpOpen(L"PewView/2.0.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
            }
            if (hSession) {
                WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 6000);
                HINTERNET hConn = WinHttpConnect(hSession, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
                if (hConn) {
                    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", L"/repos/MaxHartner/PewView/releases/latest",
                        nullptr, nullptr, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
                    if (hReq) {
                        WinHttpAddRequestHeaders(hReq, L"Accept: application/vnd.github+json\r\nUser-Agent: PewView/2.0.0\r\n",
                            static_cast<DWORD>(-1), WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
                        if (WinHttpSendRequest(hReq, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(hReq, nullptr)) {
                            networkOk = true;
                            DWORD statusSize = sizeof(httpStatus);
                            WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &httpStatus, &statusSize, WINHTTP_NO_HEADER_INDEX);
                            DWORD avail = 0;
                            while (body.size() < 262144 && WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
                                std::string chunk(avail, '\0');
                                DWORD read = 0;
                                if (!WinHttpReadData(hReq, chunk.data(), avail, &read) || read == 0) break;
                                chunk.resize(read);
                                body += chunk;
                            }
                        }
                        WinHttpCloseHandle(hReq);
                    }
                    WinHttpCloseHandle(hConn);
                }
                WinHttpCloseHandle(hSession);
            }

            std::string tag = ExtractJsonStringValue(body, "tag_name");
            std::string url = ExtractJsonStringValue(body, "html_url");

            slint::invoke_from_event_loop([uiWeak, &updateCheckBusy, &latestReleaseUrl, networkOk, httpStatus, tag, url]() {
                updateCheckBusy = false;
                auto locked = uiWeak.lock();
                if (!locked) return;
                auto& w = **locked;
                w.set_update_checking(false);

                if (!networkOk) {
                    w.set_show_update_link(false);
                    w.set_update_banner("Offline or could not reach GitHub. Check your internet connection and try again.");
                    w.set_status_text("Update check failed: offline or timeout.");
                    return;
                }
                if (httpStatus == 404) {
                    w.set_show_update_link(false);
                    w.set_update_banner("No published GitHub release found yet. Your local build (v2.0.0) is the newest.");
                    w.set_status_text("No published online release found.");
                    return;
                }
                if (httpStatus != 200) {
                    std::string msg = "GitHub returned HTTP " + std::to_string(httpStatus) + ". Please try again later.";
                    w.set_show_update_link(false);
                    w.set_update_banner(slint::SharedString(msg));
                    w.set_status_text(slint::SharedString(msg));
                    return;
                }
                if (tag.empty()) {
                    w.set_show_update_link(false);
                    w.set_update_banner("Unexpected response from GitHub Releases API.");
                    w.set_status_text("Update check returned unexpected data.");
                    return;
                }

                auto remoteVer = ParseSemver(tag);
                auto localVer = ParseSemver(kAppVersion);
                if (remoteVer > localVer) {
                    latestReleaseUrl = url.empty() ? "https://github.com/MaxHartner/PewView/releases" : url;
                    std::string msg = "Update available: " + tag + " (installed: v" + std::string(kAppVersion) + ")";
                    w.set_update_banner(slint::SharedString(msg));
                    w.set_show_update_link(true);
                    w.set_status_text(slint::SharedString(msg));
                } else if (remoteVer < localVer) {
                    std::string msg = "Your local version (v" + std::string(kAppVersion) + ") is newer than the latest online release (" + tag + ").";
                    w.set_update_banner(slint::SharedString(msg));
                    w.set_show_update_link(false);
                    w.set_status_text(slint::SharedString("Up to date (local v2.0.0 > online " + tag + ")."));
                } else {
                    std::string msg = "You are running the latest version (v" + std::string(kAppVersion) + ").";
                    w.set_update_banner(slint::SharedString(msg));
                    w.set_show_update_link(false);
                    w.set_status_text(slint::SharedString(msg));
                }
            });
        }).detach();
    });

    ui->on_open_update_url([&]() {
        ShellExecuteW(GetSettingsHwnd(), L"open", Utf8ToWide(latestReleaseUrl).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    });

    ui->on_about_pewview([&]() {
        MessageBoxW(GetSettingsHwnd(),
            L"PewView v2.0.0 (100% Native C++17)\n"
            L"Zero-.NET Windows Explorer thumbnails, InfoTips, file icons & expandable multi-app menu.\n\n"
            L"Powered by Slint UI, libvips, PDFium, and WebView2.\n"
            L"Licensed under GNU GPL v2.0 or later.",
            L"About PewView", MB_OK | MB_ICONINFORMATION);
    });

    ui->on_uninstall_pewview([&]() {
        if (MessageBoxW(GetSettingsHwnd(), L"Uninstall PewView and restore previous Windows file associations?", L"Uninstall PewView", MB_YESNO | MB_ICONQUESTION) != IDYES) {
            return;
        }
        std::wstring unins = GetModuleDirectory(nullptr) + L"\\unins000.exe";
        if (FileExists(unins)) {
            ShellExecuteW(GetSettingsHwnd(), L"open", unins.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        } else {
            launchSetup(L"--uninstall", false);
        }
        ui->hide();
    });

    ui->run();
    OleUninitialize();
    return 0;
}
