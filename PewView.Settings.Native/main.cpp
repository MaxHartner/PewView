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
#include "NativeGdiplus.hpp"
#include "NativeIconTint.hpp"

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

constexpr const char* kAppVersion = "2.1.0";

HWND GetSettingsHwnd() {
    HWND h = GetActiveWindow();
    if (!h) h = FindWindowW(nullptr, L"PewView Settings");
    return h;
}

std::wstring GetSettingsFilePath() {
    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) return {};
    std::wstring dir = std::wstring(localAppData) + L"\\PewView";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\settings.json";
}

std::wstring GetIconsDir() {
    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) return {};
    std::wstring base = std::wstring(localAppData) + L"\\PewView";
    CreateDirectoryW(base.c_str(), nullptr);
    std::wstring dir = base + L"\\icons";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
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

slint::Image HiconToSlintImage(HICON hIcon) {
    if (!hIcon) return {};
    slint::Image result;
    ICONINFO ii{};
    if (GetIconInfo(hIcon, &ii)) {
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
    return result;
}

slint::Image ExtractExeIcon(const std::wstring& exePath) {
    if (!FileExists(exePath)) return {};
    SHFILEINFOW sfi{};
    if (!SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) || !sfi.hIcon) {
        return {};
    }
    slint::Image result = HiconToSlintImage(sfi.hIcon);
    DestroyIcon(sfi.hIcon);
    return result;
}

slint::Image LoadImageFileToSlint(const std::wstring& path, bool* okOut = nullptr) {
    if (okOut) *okOut = false;
    if (!FileExists(path)) return {};
    std::wstring lower = ToLowerCopy(path);
    bool isIco = lower.size() >= 4 && lower.substr(lower.size() - 4) == L".ico";
    if (isIco) {
        HICON icon = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 32, 32, LR_LOADFROMFILE));
        if (!icon) icon = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE));
        if (!icon) return {};
        slint::Image img = HiconToSlintImage(icon);
        DestroyIcon(icon);
        if (okOut && img.size().width > 0) *okOut = true;
        return img;
    }
    if (!EnsureGdiplusInitialized()) return {};
    Gdiplus::Bitmap src(path.c_str());
    if (src.GetLastStatus() != Gdiplus::Ok) return {};
    int sw = src.GetWidth(), sh = src.GetHeight();
    if (sw <= 0 || sh <= 0) return {};

    const int outSize = 64;
    Gdiplus::Bitmap scaled(outSize, outSize, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics g(&scaled);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        float scale = (std::min)(static_cast<float>(outSize) / sw, static_cast<float>(outSize) / sh);
        float dw = sw * scale, dh = sh * scale;
        g.DrawImage(&src, Gdiplus::RectF((outSize - dw) * 0.5f, (outSize - dh) * 0.5f, dw, dh));
    }
    Gdiplus::Rect rect(0, 0, outSize, outSize);
    Gdiplus::BitmapData bd{};
    if (scaled.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppPARGB, &bd) != Gdiplus::Ok) return {};
    slint::SharedPixelBuffer<slint::Rgba8Pixel> buf(outSize, outSize);
    auto* dst = buf.begin();
    for (int y = 0; y < outSize; ++y) {
        int srcY = bd.Stride < 0 ? (outSize - 1 - y) : y;
        const uint8_t* row = static_cast<const uint8_t*>(bd.Scan0) + srcY * (bd.Stride < 0 ? -bd.Stride : bd.Stride);
        for (int x = 0; x < outSize; ++x) {
            uint8_t b = row[x * 4 + 0], g2 = row[x * 4 + 1], r = row[x * 4 + 2], a = row[x * 4 + 3];
            if (a > 0 && a < 255) {
                r = static_cast<uint8_t>((std::min)(255, r * 255 / a));
                g2 = static_cast<uint8_t>((std::min)(255, g2 * 255 / a));
                b = static_cast<uint8_t>((std::min)(255, b * 255 / a));
            }
            dst[y * outSize + x] = slint::Rgba8Pixel{ r, g2, b, a };
        }
    }
    scaled.UnlockBits(&bd);
    if (okOut) *okOut = true;
    return slint::Image(buf);
}

bool ConvertImageToIco(const std::wstring& sourcePath, const std::wstring& icoPath) {
    if (!FileExists(sourcePath)) return false;
    std::wstring lower = ToLowerCopy(sourcePath);
    if (lower.size() >= 4 && lower.substr(lower.size() - 4) == L".ico") {
        return CopyFileW(sourcePath.c_str(), icoPath.c_str(), FALSE) != FALSE;
    }
    if (!EnsureGdiplusInitialized()) return false;
    Gdiplus::Bitmap src(sourcePath.c_str());
    if (src.GetLastStatus() != Gdiplus::Ok) return false;
    int sw = src.GetWidth(), sh = src.GetHeight();
    if (sw <= 0 || sh <= 0) return false;

    const int size = 256;
    Gdiplus::Bitmap canvas(size, size, PixelFormat32bppPARGB);
    {
        Gdiplus::Graphics g(&canvas);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        float scale = (std::min)(static_cast<float>(size) / sw, static_cast<float>(size) / sh);
        float dw = sw * scale, dh = sh * scale;
        g.DrawImage(&src, Gdiplus::RectF((size - dw) * 0.5f, (size - dh) * 0.5f, dw, dh));
    }
    CLSID pngClsid{};
    if (!PewIconTint::GetPngEncoderClsid(pngClsid)) return false;
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) return false;
    bool ok = canvas.Save(stream, &pngClsid, nullptr) == Gdiplus::Ok;
    std::string png;
    if (ok) {
        HGLOBAL hGlobal = nullptr;
        if (SUCCEEDED(GetHGlobalFromStream(stream, &hGlobal)) && hGlobal) {
            SIZE_T sz = GlobalSize(hGlobal);
            void* data = GlobalLock(hGlobal);
            if (data && sz > 0) png.assign(static_cast<const char*>(data), sz);
            if (data) GlobalUnlock(hGlobal);
        }
    }
    stream->Release();
    if (!ok || png.empty() || png.size() > 0xFFFFFFF0u) return false;

    // ICO container with one PNG-compressed 256x256 entry
    std::vector<uint8_t> ico;
    auto push16 = [&](uint16_t v) { ico.push_back(static_cast<uint8_t>(v & 0xFF)); ico.push_back(static_cast<uint8_t>((v >> 8) & 0xFF)); };
    auto push32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) ico.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF)); };
    push16(0); push16(1); push16(1);
    ico.push_back(0); ico.push_back(0); ico.push_back(0); ico.push_back(0);
    push16(1); push16(32); push32(static_cast<uint32_t>(png.size())); push32(22);
    ico.insert(ico.end(), png.begin(), png.end());
    HANDLE file = CreateFileW(icoPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    ok = WriteFile(file, ico.data(), static_cast<DWORD>(ico.size()), &written, nullptr) && written == ico.size();
    CloseHandle(file);
    return ok;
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
        L"Programs\\Zed\\zed.exe",
        L"Zed\\zed.exe",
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

std::string BuildSettingsJson(const PewSettings& s, bool includeCustomIcons) {
    std::string json = "{\n";
    auto writeStr = [&](const char* key, const std::wstring& val, bool comma = true) {
        if (val.empty()) json += "  \"" + std::string(key) + "\": null";
        else json += "  \"" + std::string(key) + "\": \"" + JsonEscape(WideToUtf8(val)) + "\"";
        if (comma) json += ",";
        json += "\n";
    };

    // Categories drive the whole app; the flat fields below stay for compatibility.
    json += "  \"Categories\": [";
    for (size_t i = 0; i < s.categories.size(); ++i) {
        const auto& c = s.categories[i];
        json += "\n    {";
        json += "\"id\": \"" + JsonEscape(WideToUtf8(c.id)) + "\", ";
        json += "\"name\": \"" + JsonEscape(WideToUtf8(c.name)) + "\", ";
        json += "\"extensions\": [";
        for (size_t j = 0; j < c.extensions.size(); ++j) {
            if (j) json += ", ";
            json += "\"" + JsonEscape(WideToUtf8(c.extensions[j])) + "\"";
        }
        json += "], \"apps\": [";
        for (size_t j = 0; j < c.apps.size(); ++j) {
            if (j) json += ", ";
            json += "\"" + JsonEscape(WideToUtf8(c.apps[j])) + "\"";
        }
        json += "], \"icon\": \"" + JsonEscape(WideToUtf8(c.icon)) + "\"";
        if (includeCustomIcons && IsPewIconPathValue(c.icon)) {
            std::string bytes;
            if (ReadWholeFileBytes(c.icon, bytes, 4 * 1024 * 1024)) {
                json += ", \"iconData\": \"" + Base64Encode(bytes) + "\"";
            }
        }
        json += ", \"color\": \"" + JsonEscape(WideToUtf8(c.color)) + "\"";
        json += ", \"preview\": \"" + JsonEscape(WideToUtf8(c.preview)) + "\"";
        json += ", \"badge\": \"" + JsonEscape(WideToUtf8(c.badge)) + "\"";
        json += ", \"glyph\": \"" + JsonEscape(WideToUtf8(c.glyph)) + "\"";
        json += "}";
        if (i + 1 < s.categories.size()) json += ",";
    }
    json += "\n  ],\n";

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
    writeStr("TextExecutablePath", s.textViewer);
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
    json += std::string("  \"EnableTextThumbnails\": ") + (s.enableTextThumbnails ? "true" : "false") + ",\n";
    json += std::string("  \"EnableImageThumbnails\": ") + (s.enableImageThumbnails ? "true" : "false") + "\n";
    json += "}\n";
    return json;
}

bool SavePewSettingsToFile(const PewSettings& s, const std::wstring& path, bool includeCustomIcons, bool keepBackup = false) {
    if (path.empty()) return false;
    std::string json = BuildSettingsJson(s, includeCustomIcons);
    if (keepBackup && FileExists(path)) {
        CopyFileW(path.c_str(), (path + L".bak").c_str(), FALSE);
    }
    return WriteWholeFileAtomic(path, json);
}

bool SavePewSettings(const PewSettings& s) {
    return SavePewSettingsToFile(s, GetSettingsFilePath(), false, true);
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

std::wstring BrowseImageDialog() {
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetSettingsHwnd();
    ofn.lpstrFilter = L"Icons & images (*.ico;*.png;*.bmp;*.jpg;*.jpeg;*.gif)\0*.ico;*.png;*.bmp;*.jpg;*.jpeg;*.gif\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = L"Choose a category icon";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring{};
}

std::wstring BrowseSaveSettingsDialog() {
    wchar_t file[MAX_PATH * 2]{};
    wcscpy_s(file, L"PewView-settings.json");
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetSettingsHwnd();
    ofn.lpstrFilter = L"PewView settings (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = L"Export PewView settings";
    ofn.lpstrDefExt = L"json";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetSaveFileNameW(&ofn) ? std::wstring(file) : std::wstring{};
}

std::wstring BrowseLoadSettingsDialog() {
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetSettingsHwnd();
    ofn.lpstrFilter = L"PewView settings (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = L"Import PewView settings";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring{};
}

std::wstring BrowseTestFileDialog(const PewSettings& s) {
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = GetSettingsHwnd();

    // lpstrFilter needs embedded NUL separators: "Label\0pattern;pattern\0...\0\0".
    // Build it with explicit push_back so the NULs are not lost by string concatenation.
    std::wstring patterns;
    for (const auto& cat : s.categories) {
        for (const auto& ext : cat.extensions) {
            if (ext.empty()) continue;
            if (!patterns.empty()) patterns += L";";
            patterns += L"*" + ext;
        }
    }
    std::wstring filter;
    auto addFilterField = [&](const std::wstring& text) {
        filter += text;
        filter.push_back(L'\0');
    };
    addFilterField(L"Supported Files");
    addFilterField(patterns.empty() ? L"*.*" : patterns);
    addFilterField(L"All Files (*.*)");
    addFilterField(L"*.*");
    filter.push_back(L'\0');

    ofn.lpstrFilter = filter.c_str();
    ofn.nFilterIndex = 1;
    ofn.lpstrFile = file;
    ofn.nMaxFile = ARRAYSIZE(file);
    ofn.lpstrTitle = L"Choose a file to test PewView thumbnail & InfoTip";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ofn) ? std::wstring(file) : std::wstring{};
}

// ---------- Category option tables ----------

struct PreviewOption { const wchar_t* label; const wchar_t* key; };
const PreviewOption kPreviewOptions[] = {
    { L"Auto (per file format)", L"auto" },
    { L"Text card", L"text" },
    { L"Code card", L"code" },
    { L"PDF page", L"pdf" },
    { L"XML card", L"xml" },
    { L"HTML card", L"html" },
    { L"Image preview", L"image" },
    { L"Off (icon only)", L"none" },
    { L"JSON card", L"json" },
    { L"YAML card", L"yaml" },
    { L"TOML card", L"toml" },
    { L"Markdown card", L"md" },
    { L"CSS card", L"css" },
    { L"JavaScript card", L"js" },
    { L"SQL card", L"sql" }
};
constexpr size_t kPreviewOptionCount = ARRAYSIZE(kPreviewOptions);

struct ColorOption { const wchar_t* name; const wchar_t* hex; };
const ColorOption kColorOptions[] = {
    { L"Crimson", L"#dc2626" },
    { L"Red-orange", L"#e34f26" },
    { L"Orange", L"#f97316" },
    { L"Amber", L"#f59e0b" },
    { L"Yellow", L"#eab308" },
    { L"Lime", L"#84cc16" },
    { L"Emerald", L"#10b981" },
    { L"Teal", L"#14b8a6" },
    { L"Cyan", L"#06b6d4" },
    { L"Sky", L"#0ea5e9" },
    { L"Blue", L"#3b82f6" },
    { L"Indigo", L"#6366f1" },
    { L"Violet", L"#8b5cf6" },
    { L"Purple", L"#a855f7" },
    { L"Rose", L"#f43f5e" },
    { L"Slate", L"#64748b" }
};
constexpr size_t kColorOptionCount = ARRAYSIZE(kColorOptions);

struct IconOption { const wchar_t* label; const wchar_t* key; };
const IconOption kIconOptions[] = {
    { L"PDF", L"pdf" },
    { L"Text", L"txt" },
    { L"Code", L"code" },
    { L"XML", L"xml" },
    { L"HTML", L"html" },
    { L"Image", L"image" },
    { L"Markdown", L"md" },
    { L"JSON", L"json" },
    { L"YAML", L"yaml" },
    { L"TOML", L"toml" },
    { L"CSS", L"css" },
    { L"JavaScript", L"js" },
    { L"SQL", L"sql" }
};
constexpr size_t kIconOptionCount = ARRAYSIZE(kIconOptions);
constexpr int kCustomIconIndex = static_cast<int>(kIconOptionCount);

slint::Color ToSlintColor(const std::wstring& hex, const wchar_t* fallback = L"#6366f1") {
    uint32_t rgb = 0;
    if (!ParseHexColor(hex, rgb)) ParseHexColor(fallback, rgb);
    return slint::Color::from_argb_uint8(255,
        static_cast<uint8_t>((rgb >> 16) & 0xFF),
        static_cast<uint8_t>((rgb >> 8) & 0xFF),
        static_cast<uint8_t>(rgb & 0xFF));
}

std::wstring PreviewLabelForKey(const std::wstring& key) {
    for (const auto& opt : kPreviewOptions) {
        if (key == opt.key) {
            std::wstring label = opt.label;
            auto paren = label.find(L'(');
            if (paren != std::wstring::npos) label = label.substr(0, paren);
            while (!label.empty() && iswspace(label.back())) label.pop_back();
            if (label == L"Image preview") label = L"Image";
            return label;
        }
    }
    return L"Auto";
}

slint::Image BitmapToSlintImage(Gdiplus::Bitmap& bmp) {
    int w = bmp.GetWidth(), h = bmp.GetHeight();
    if (w <= 0 || h <= 0) return {};
    Gdiplus::Rect rect(0, 0, w, h);
    Gdiplus::BitmapData data{};
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) return {};
    slint::SharedPixelBuffer<slint::Rgba8Pixel> buf(w, h);
    auto* dst = buf.begin();
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = static_cast<const uint8_t*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride;
        for (int x = 0; x < w; ++x) {
            dst[y * w + x] = slint::Rgba8Pixel{ row[x * 4 + 2], row[x * 4 + 1], row[x * 4 + 0], row[x * 4 + 3] };
        }
    }
    bmp.UnlockBits(&data);
    return slint::Image(buf);
}

slint::Image LoadBuiltinCategoryIcon(const std::wstring& iconKey, uint32_t rgb, bool* hasIconOut = nullptr) {
    if (hasIconOut) *hasIconOut = false;
    std::wstring path = PewBuiltinIconFilePath(GetModuleDirectory(nullptr), iconKey);
    HICON icon = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 64, 64, LR_LOADFROMFILE));
    if (!icon) icon = static_cast<HICON>(LoadImageW(nullptr, path.c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE));
    if (!icon) return {};
    std::unique_ptr<Gdiplus::Bitmap> bmp(PewIconTint::TintedBitmapFromIcon(icon, rgb & 0xFFFFFFu));
    DestroyIcon(icon);
    if (!bmp) return {};
    slint::Image img = BitmapToSlintImage(*bmp);
    if (hasIconOut) *hasIconOut = img.size().width > 0;
    return img;
}

slint::Image LoadCategoryIcon(const PewCategory& cat, bool* hasIconOut = nullptr) {
    if (hasIconOut) *hasIconOut = false;
    if (IsPewIconPathValue(cat.icon)) {
        if (!FileExists(cat.icon)) return {};
        bool ok = false;
        slint::Image img = LoadImageFileToSlint(cat.icon, &ok);
        if (hasIconOut) *hasIconOut = ok;
        return ok ? img : slint::Image{};
    }
    uint32_t rgb = 0;
    if (!ParseHexColor(cat.color, rgb)) ParseHexColor(L"#6366f1", rgb);
    return LoadBuiltinCategoryIcon(cat.icon, rgb, hasIconOut);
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
        L"Programs\\Zed\\zed.exe",
        L"Zed\\zed.exe",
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

    for (auto& cat : s.categories) {
        if (!cat.apps.empty()) continue;
        std::wstring detected = ReadDetectedDefaultViewer(DetectedDefaultsKeyForCategory(cat.id).c_str());
        if (!detected.empty()) {
            cat.apps.push_back(detected);
            continue;
        }
        std::wstring fallback;
        if (cat.preview == L"pdf") fallback = browser;
        else if (cat.preview == L"html") fallback = !browser.empty() ? browser : codeEd;
        else if (cat.preview == L"image") {
            if (cat.id == L"vector") fallback = !vecEd.empty() ? vecEd : (!browser.empty() ? browser : imgEd);
            else if (cat.id == L"web") fallback = !browser.empty() ? browser : imgEd;
            else fallback = imgEd;
        } else {
            fallback = codeEd;
        }
        if (!fallback.empty()) cat.apps.push_back(fallback);
    }
}

void UpdateHealthBanner(SettingsWindow& ui, int& healthMode) {
    HKEY clsidKey{};
    bool registered = (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"Software\\Classes\\CLSID\\{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}", 0, KEY_READ, &clsidKey) == ERROR_SUCCESS);
    if (registered) RegCloseKey(clsidKey);

    bool hasDefault = false;
    const wchar_t* checkExts[] = { L".pdf", L".xml", L".html", L".txt", L".png", L".jpg", L".webp", L".jxl", L".json", L".md", L".sql" };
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

struct UiAppRow {
    std::wstring catId;
    size_t appIndex;
};

void RebuildCategoryModels(SettingsWindow& ui, const PewSettings& s, std::vector<UiAppRow>& rows) {
    auto catModel = std::make_shared<slint::VectorModel<CategoryCardData>>();
    rows.clear();

    for (const auto& cat : s.categories) {
        std::wstring exts;
        for (size_t i = 0; i < cat.extensions.size(); ++i) {
            if (i >= 10) {
                exts += L", ...";
                break;
            }
            if (i) exts += L", ";
            exts += cat.extensions[i];
        }
        std::wstring summary;
        if (cat.apps.empty()) {
            summary = L"No app set";
        } else {
            summary = L"Double-click: " + FriendlyExeDisplayName(cat.apps[0]);
            if (cat.apps.size() > 1) {
                summary += L"  ·  Menu: ";
                for (size_t i = 1; i < cat.apps.size(); ++i) {
                    if (i > 1) summary += L", ";
                    summary += FriendlyExeDisplayName(cat.apps[i]);
                }
            }
        }
        bool hasIcon = false;
        slint::Image icon = LoadCategoryIcon(cat, &hasIcon);
        auto appsModel = std::make_shared<slint::VectorModel<AssignedApp>>();
        for (size_t i = 0; i < cat.apps.size(); ++i) {
            appsModel->push_back(AssignedApp{
                ToSlint(cat.id),
                ToSlint(FriendlyExeDisplayName(cat.apps[i])),
                ToSlint(cat.apps[i]),
                ExtractExeIcon(cat.apps[i]),
                i == 0
            });
        }
        // Convert the shared_ptr<VectorModel> to a Model<AssignedApp> shared_ptr for the struct field.
        std::shared_ptr<slint::Model<AssignedApp>> appsModelBase = appsModel;
        catModel->push_back(CategoryCardData{
            ToSlint(cat.id),
            ToSlint(cat.name),
            ToSlint(exts),
            ToSlint(summary),
            ToSlint(PreviewLabelForKey(cat.preview)),
            ToSlintColor(cat.color),
            ToSlint(cat.badge),
            icon,
            hasIcon,
            static_cast<int>(cat.apps.size()),
            appsModelBase
        });
    }
    ui.set_categories(catModel);
}

void SyncUiFromSettings(SettingsWindow& ui, const PewSettings& s, std::vector<UiAppRow>& rows) {
    RebuildCategoryModels(ui, s, rows);
    ui.set_pdf_badge_index(static_cast<int>(s.pdfBadgeStyle));
    ui.set_html_mode_index(s.htmlRenderedMode ? 1 : 0);
    RebuildOverridesUi(s, ui);
}

std::string RegistrationSignature(const std::vector<PewCategory>& cats) {
    std::wstring sig;
    for (const auto& cat : cats) {
        sig += cat.id + L"|" + cat.name + L"|" + cat.icon + L"|" + cat.color + L"|";
        for (const auto& ext : cat.extensions) sig += ext + L",";
        sig += L"\n";
    }
    return WideToUtf8(sig);
}

std::tuple<int, int, int> ParseSemver(const std::string& raw) {
    std::string s = raw;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
    int maj = 0, min = 0, pat = 0;
    std::sscanf(s.c_str(), "%d.%d.%d", &maj, &min, &pat);
    return { maj, min, pat };
}

struct EditState {
    std::wstring id;
    bool isNew = false;
    std::wstring colorHex = L"#6366f1";
    std::wstring iconValue = L"txt";     // builtin key or L"custom"
    std::wstring iconSourcePath;         // chosen image/ico path when custom
    int iconIndex = 1;
};

std::wstring JoinExtensions(const std::vector<std::wstring>& exts, const wchar_t* sep) {
    std::wstring out;
    for (size_t i = 0; i < exts.size(); ++i) {
        if (i) out += sep;
        out += exts[i];
    }
    return out;
}

std::vector<std::wstring> ParseExtensionsInput(const std::wstring& input) {
    std::vector<std::wstring> out;
    size_t pos = 0;
    while (pos <= input.size()) {
        size_t end = input.find_first_of(L",; \t\r\n", pos);
        if (end == std::wstring::npos) end = input.size();
        std::wstring part = NormalizeCategoryExtension(input.substr(pos, end - pos));
        if (!part.empty() && std::find(out.begin(), out.end(), part) == out.end()) {
            out.push_back(part);
        }
        if (end >= input.size()) break;
        pos = end + 1;
    }
    return out;
}

int FindPreviewIndex(const std::wstring& key) {
    for (size_t i = 0; i < kPreviewOptionCount; ++i) {
        if (key == kPreviewOptions[i].key) return static_cast<int>(i);
    }
    return 0;
}

int FindIconOptionIndex(const std::wstring& key) {
    std::wstring lower = ToLowerCopy(TrimWide(key));
    if (lower.size() > 4 && lower.substr(lower.size() - 4) == L".ico") lower = lower.substr(0, lower.size() - 4);
    for (size_t i = 0; i < kIconOptionCount; ++i) {
        if (lower == kIconOptions[i].key) return static_cast<int>(i);
    }
    return 1; // Text
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    OleInitialize(nullptr);

    auto ui = SettingsWindow::create();
    ui->set_dark_mode(IsSystemDarkMode());

    // Static option lists for the category editor
    {
        auto previewModel = std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const auto& opt : kPreviewOptions) previewModel->push_back(ToSlint(opt.label));
        ui->set_preview_options(previewModel);
        auto colorModel = std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const auto& opt : kColorOptions) colorModel->push_back(ToSlint(opt.name));
        ui->set_color_options(colorModel);
        auto iconModel = std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const auto& opt : kIconOptions) iconModel->push_back(ToSlint(opt.label));
        iconModel->push_back(slint::SharedString("Custom image..."));
        ui->set_icon_options(iconModel);
    }

    PewSettings settings = LoadPewSettings();
    ApplyDefaultsIfEmpty(settings);
    std::vector<UiAppRow> appRows;
    SyncUiFromSettings(*ui, settings, appRows);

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
    std::string savedRegSignature = RegistrationSignature(settings.categories);
    int healthMode = 0;
    UpdateHealthBanner(*ui, healthMode);

    std::string latestReleaseUrl = "https://github.com/MaxHartner/PewView/releases";
    std::atomic<bool> updateCheckBusy{ false };
    EditState editState;

    auto findCategory = [&](const std::string& key) -> PewCategory* {
        std::wstring id = Utf8ToWide(key);
        for (auto& cat : settings.categories) {
            if (cat.id == id) return &cat;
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
            std::wstring ext = NormalizeCategoryExtension(FromSlint(ui->get_override_ext()));
            if (ext.empty()) {
                ui->set_status_text("Enter a file extension (such as .psd or .jxl) first.");
                return;
            }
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
            for (const auto& existing : cat->apps) {
                if (_wcsicmp(existing.c_str(), path.c_str()) == 0) {
                    ui->set_status_text(slint::SharedString(WideToUtf8(FriendlyExeDisplayName(path)) + " is already in this category."));
                    return;
                }
            }
            cat->apps.push_back(path);
            RebuildCategoryModels(*ui, settings, appRows);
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

    auto refreshEditIconPreview = [&]() {
        bool ok = false;
        slint::Image img;
        if (editState.iconValue == L"custom") {
            img = LoadImageFileToSlint(editState.iconSourcePath, &ok);
        } else {
            PewCategory temp;
            temp.icon = editState.iconValue;
            temp.color = editState.colorHex;
            img = LoadCategoryIcon(temp, &ok);
        }
        ui->set_edit_icon_image(ok ? img : slint::Image{});
        ui->set_edit_has_icon(ok);
    };

    auto fillEditUi = [&](const PewCategory& cat, bool isNew) {
        editState.id = cat.id;
        editState.isNew = isNew;
        editState.colorHex = cat.color;
        editState.iconSourcePath.clear();

        ui->set_edit_title(isNew ? "New category" : "Edit category");
        ui->set_edit_name(isNew ? slint::SharedString("") : ToSlint(cat.name));
        ui->set_edit_extensions(isNew ? slint::SharedString("") : ToSlint(JoinExtensions(cat.extensions, L", ")));
        ui->set_edit_preview_index(FindPreviewIndex(cat.preview));

        auto colorModel = std::make_shared<slint::VectorModel<slint::SharedString>>();
        int colorIndex = -1;
        for (size_t i = 0; i < kColorOptionCount; ++i) {
            colorModel->push_back(ToSlint(kColorOptions[i].name));
            if (_wcsicmp(kColorOptions[i].hex, cat.color.c_str()) == 0) colorIndex = static_cast<int>(i);
        }
        if (colorIndex < 0) {
            colorIndex = static_cast<int>(kColorOptionCount);
            colorModel->push_back(ToSlint(L"Custom " + cat.color));
        }
        ui->set_color_options(colorModel);
        ui->set_edit_color_index(colorIndex);
        ui->set_edit_color(ToSlintColor(cat.color));

        auto iconModel = std::make_shared<slint::VectorModel<slint::SharedString>>();
        for (const auto& opt : kIconOptions) iconModel->push_back(ToSlint(opt.label));
        iconModel->push_back(slint::SharedString("Custom image..."));
        ui->set_icon_options(iconModel);

        editState.iconSourcePath.clear();
        if (IsPewIconPathValue(cat.icon)) {
            editState.iconValue = L"custom";
            editState.iconSourcePath = cat.icon;
            editState.iconIndex = kCustomIconIndex;
        } else {
            editState.iconIndex = FindIconOptionIndex(cat.icon);
            editState.iconValue = kIconOptions[editState.iconIndex].key;
        }
        ui->set_edit_icon_index(editState.iconIndex);
        refreshEditIconPreview();
        ui->set_edit_open(true);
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

    ui->on_make_default_app([&](slint::SharedString catKey, int rowIdx) {
        auto* cat = findCategory(std::string(catKey.data(), catKey.size()));
        if (!cat) return;
        if (rowIdx <= 0 || rowIdx >= static_cast<int>(cat->apps.size())) return;
        size_t appIdx = static_cast<size_t>(rowIdx);
        std::wstring chosen = cat->apps[appIdx];
        cat->apps.erase(cat->apps.begin() + static_cast<std::ptrdiff_t>(appIdx));
        cat->apps.insert(cat->apps.begin(), chosen);
        RebuildCategoryModels(*ui, settings, appRows);
        ui->set_status_text(slint::SharedString(WideToUtf8(FriendlyExeDisplayName(chosen)) + " set as double-click default (click Save settings)."));
    });

    ui->on_remove_assigned_app([&](slint::SharedString catKey, int rowIdx) {
        auto* cat = findCategory(std::string(catKey.data(), catKey.size()));
        if (!cat) return;
        if (rowIdx < 0 || rowIdx >= static_cast<int>(cat->apps.size())) return;
        size_t appIdx = static_cast<size_t>(rowIdx);
        cat->apps.erase(cat->apps.begin() + static_cast<std::ptrdiff_t>(appIdx));
        RebuildCategoryModels(*ui, settings, appRows);
        ui->set_status_text("Removed app from category (click Save settings to apply).");
    });

    ui->on_new_category([&]() {
        PewCategory cat;
        int n = 1;
        bool used = true;
        while (used) {
            cat.id = L"custom-" + std::to_wstring(n++);
            used = false;
            for (const auto& existing : settings.categories) {
                if (existing.id == cat.id) { used = true; break; }
            }
        }
        cat.name = L"";
        cat.preview = L"auto";
        cat.color = L"#6366f1";
        cat.icon = L"txt";
        cat.badge = L"TXT";
        cat.glyph = L"Aa";
        fillEditUi(cat, true);
    });

    ui->on_edit_category([&](slint::SharedString catKey) {
        auto* cat = findCategory(std::string(catKey.data(), catKey.size()));
        if (!cat) return;
        fillEditUi(*cat, false);
    });

    ui->on_delete_category([&](slint::SharedString catKey) {
        std::string key(catKey.data(), catKey.size());
        auto* cat = findCategory(key);
        if (!cat) return;
        std::wstring catId = cat->id;
        std::wstring prompt = L"Delete category \"" + cat->name + L"\"?\nIts file types keep their current Windows apps until you save.";
        if (MessageBoxW(GetSettingsHwnd(), prompt.c_str(), L"PewView", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        settings.categories.erase(std::remove_if(settings.categories.begin(), settings.categories.end(),
            [&](const PewCategory& c) { return c.id == catId; }), settings.categories.end());
        RebuildCategoryModels(*ui, settings, appRows);
        ui->set_status_text("Category deleted (click Save settings to apply).");
    });

    ui->on_edit_color_changed([&](slint::SharedString label) {
        std::wstring text = FromSlint(label);
        for (size_t i = 0; i < kColorOptionCount; ++i) {
            if (text == kColorOptions[i].name) {
                editState.colorHex = kColorOptions[i].hex;
                ui->set_edit_color(ToSlintColor(editState.colorHex));
                refreshEditIconPreview();
                return;
            }
        }
        // "Custom #rrggbb" entry keeps its hex color
        auto hash = text.find(L'#');
        if (hash != std::wstring::npos) {
            uint32_t rgb = 0;
            if (ParseHexColor(text.substr(hash), rgb)) {
                editState.colorHex = text.substr(hash);
                ui->set_edit_color(ToSlintColor(editState.colorHex));
                refreshEditIconPreview();
            }
        }
    });

    ui->on_edit_icon_changed([&](slint::SharedString label) {
        std::wstring text = FromSlint(label);
        if (text == L"Custom image...") {
            std::wstring chosen = BrowseImageDialog();
            if (chosen.empty()) {
                ui->set_edit_icon_index(editState.iconIndex);
                return;
            }
            editState.iconValue = L"custom";
            editState.iconSourcePath = chosen;
            editState.iconIndex = kCustomIconIndex;
            bool ok = false;
            slint::Image img = LoadImageFileToSlint(chosen, &ok);
            ui->set_edit_icon_image(ok ? img : slint::Image{});
            ui->set_edit_has_icon(ok);
            if (!ok) ui->set_status_text("Could not load that image.");
        } else {
            for (size_t i = 0; i < kIconOptionCount; ++i) {
                if (text == kIconOptions[i].label) {
                    editState.iconIndex = static_cast<int>(i);
                    editState.iconValue = kIconOptions[i].key;
                    editState.iconSourcePath.clear();
                    refreshEditIconPreview();
                    break;
                }
            }
        }
        ui->set_edit_icon_index(editState.iconIndex);
    });

    ui->on_cancel_category([&]() {
        ui->set_edit_open(false);
    });

    ui->on_save_category([&]() {
        std::wstring name = TrimWide(FromSlint(ui->get_edit_name()));
        if (name.empty()) {
            ui->set_status_text("Enter a category name.");
            return;
        }
        auto exts = ParseExtensionsInput(FromSlint(ui->get_edit_extensions()));
        if (exts.empty()) {
            ui->set_status_text("Enter at least one file type (for example .txt).");
            return;
        }
        int pIdx = ui->get_edit_preview_index();
        if (pIdx < 0 || pIdx >= static_cast<int>(kPreviewOptionCount)) pIdx = 0;
        std::wstring preview = kPreviewOptions[pIdx].key;

        uint32_t rgb = 0;
        std::wstring color = ParseHexColor(editState.colorHex, rgb) ? editState.colorHex : L"#6366f1";
        {
            wchar_t buf[16];
            swprintf(buf, 16, L"#%06x", static_cast<unsigned>(rgb & 0xFFFFFFu));
            color = buf;
        }

        std::wstring iconValue;
        if (editState.iconValue == L"custom") {
            if (editState.iconSourcePath.empty() || !FileExists(editState.iconSourcePath)) {
                ui->set_status_text("Choose an icon image first.");
                return;
            }
            std::wstring icoPath = GetIconsDir() + L"\\cat-" + editState.id + L".ico";
            if (!ConvertImageToIco(editState.iconSourcePath, icoPath)) {
                ui->set_status_text("Could not use that image as an icon.");
                return;
            }
            iconValue = icoPath;
        } else {
            iconValue = editState.iconValue;
        }

        PewCategory* existing = findCategory(WideToUtf8(editState.id));
        std::wstring oldPreview = existing ? existing->preview : L"";
        std::wstring oldBadge = existing ? existing->badge : L"";
        std::wstring oldGlyph = existing ? existing->glyph : L"";

        PewCategory cat;
        if (existing) cat = *existing;
        cat.id = editState.id;
        cat.name = name;
        cat.extensions = exts;
        cat.preview = preview;
        cat.color = color;
        cat.icon = iconValue;
        if (preview != oldPreview || oldBadge.empty()) cat.badge = DefaultBadgeForPreview(preview);
        else cat.badge = oldBadge;
        if (preview != oldPreview || oldGlyph.empty()) cat.glyph = DefaultGlyphForPreview(preview);
        else cat.glyph = oldGlyph;

        // Each file type belongs to one category: move it out of any other category.
        for (auto& other : settings.categories) {
            if (other.id == cat.id) continue;
            other.extensions.erase(std::remove_if(other.extensions.begin(), other.extensions.end(),
                [&](const std::wstring& e) { return std::find(exts.begin(), exts.end(), e) != exts.end(); }),
                other.extensions.end());
        }

        if (existing) {
            *existing = cat;
        } else {
            settings.categories.push_back(cat);
        }
        SanitizeCategories(settings.categories);
        RebuildCategoryModels(*ui, settings, appRows);
        ui->set_edit_open(false);
        ui->set_status_text("Category saved (click Save settings to apply).");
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
        std::wstring path = BrowseTestFileDialog(settings);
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
        if (MessageBoxW(GetSettingsHwnd(), L"Reset all PewView settings to defaults? Custom categories will be removed.", L"PewView", MB_YESNO | MB_ICONQUESTION) != IDYES) return;
        settings = PewSettings{};
        settings.categories = LoadDefaultCategories();
        ApplyDefaultsIfEmpty(settings);
        SyncUiFromSettings(*ui, settings, appRows);
        SavePewSettings(settings);
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        std::string newSig = RegistrationSignature(settings.categories);
        if (newSig != savedRegSignature) {
            savedRegSignature = newSig;
            launchSetup(L"--register", true);
        }
        ui->set_status_text("Reset to defaults.");
    });

    ui->on_save_settings([&]() {
        settings.pdfBadgeStyle = (ui->get_pdf_badge_index() == 1) ? PdfBadgeStyle::BottomRightPill
            : ((ui->get_pdf_badge_index() == 2) ? PdfBadgeStyle::BorderOnly : PdfBadgeStyle::TopRightPill);
        settings.htmlRenderedMode = (ui->get_html_mode_index() == 1);
        SanitizePewSettings(settings);
        RebuildCategoryModels(*ui, settings, appRows);
        if (SavePewSettings(settings)) {
            SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
            bool needRefresh = (settings.htmlRenderedMode != savedHtmlMode) || (settings.pdfBadgeStyle != savedBadgeStyle);
            savedHtmlMode = settings.htmlRenderedMode;
            savedBadgeStyle = settings.pdfBadgeStyle;
            std::string newSig = RegistrationSignature(settings.categories);
            bool needRegister = newSig != savedRegSignature;
            savedRegSignature = newSig;
            if (needRegister) {
                ui->set_status_text("Settings saved. Registering categories in Explorer...");
                launchSetup(L"--register", true);
            } else {
                ui->set_status_text("Settings saved. Explorer cache notified.");
            }
            if (needRefresh && MessageBoxW(GetSettingsHwnd(), L"Preview style changed. Refresh Windows Explorer's thumbnail cache now?", L"PewView", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                launchSetup(L"--refresh-thumbnails", false);
            }
        } else {
            ui->set_status_text("Could not save settings.json.");
        }
    });

    ui->on_export_settings([&]() {
        std::wstring path = BrowseSaveSettingsDialog();
        if (path.empty()) return;
        if (SavePewSettingsToFile(settings, path, true)) {
            ui->set_status_text(slint::SharedString("Settings exported to " + WideToUtf8(path)));
        } else {
            ui->set_status_text("Could not export settings to that file.");
        }
    });

    ui->on_import_settings([&]() {
        std::wstring path = BrowseLoadSettingsDialog();
        if (path.empty()) return;
        PewSettings imported;
        std::wstring error;
        if (!ImportPewSettingsFromFile(path, imported, error)) {
            MessageBoxW(GetSettingsHwnd(), error.c_str(), L"Import settings", MB_OK | MB_ICONERROR);
            return;
        }
        ApplyDefaultsIfEmpty(imported);
        settings = std::move(imported);
        SyncUiFromSettings(*ui, settings, appRows);
        if (!SavePewSettings(settings)) {
            ui->set_status_text("Imported settings could not be saved.");
            return;
        }
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
        savedHtmlMode = settings.htmlRenderedMode;
        savedBadgeStyle = settings.pdfBadgeStyle;
        std::string newSig = RegistrationSignature(settings.categories);
        bool needRegister = newSig != savedRegSignature;
        savedRegSignature = newSig;
        if (needRegister) {
            ui->set_status_text("Settings imported. Registering categories in Explorer...");
            launchSetup(L"--register", true);
        } else {
            ui->set_status_text("Settings imported and saved.");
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

            HINTERNET hSession = WinHttpOpen(L"PewView/2.1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
            if (!hSession) {
                hSession = WinHttpOpen(L"PewView/2.1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
            }
            if (hSession) {
                WinHttpSetTimeouts(hSession, 4000, 4000, 4000, 6000);
                HINTERNET hConn = WinHttpConnect(hSession, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
                if (hConn) {
                    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", L"/repos/MaxHartner/PewView/releases/latest",
                        nullptr, nullptr, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
                    if (hReq) {
                        WinHttpAddRequestHeaders(hReq, L"Accept: application/vnd.github+json\r\nUser-Agent: PewView/2.1.0\r\n",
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
                    w.set_update_banner("No published GitHub release found yet. Your local build (v2.1.0) is the newest.");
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
                    w.set_status_text(slint::SharedString("Up to date (local v2.1.0 > online " + tag + ")."));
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
            L"PewView v2.1.0 (100% Native C++17)\n"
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
