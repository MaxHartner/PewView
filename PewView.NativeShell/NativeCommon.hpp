#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlwapi.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

enum class PewFileKind {
    Unknown = 0,
    Pdf = 1,
    Xml = 2,
    Html = 3,
    ImageFast = 4,   // PNG, JPG, BMP, GIF, TIFF (WIC in-process)
    ImageMagick = 5, // WEBP, JXL, AVIF, HEIC, SVG, QOI, PSD, EXR, HDR, TGA, DDS, ICO, etc.
    Json = 6,
    Yaml = 7,
    Toml = 8,
    Markdown = 9,
    Css = 10,
    JavaScript = 11,
    Sql = 12
};

enum class PdfBadgeStyle {
    TopRightPill = 0,
    BottomRightPill = 1,
    BorderOnly = 2
};

inline bool IsCodeFileKind(PewFileKind kind) {
    return kind == PewFileKind::Xml || kind == PewFileKind::Html
        || kind == PewFileKind::Json || kind == PewFileKind::Yaml
        || kind == PewFileKind::Toml || kind == PewFileKind::Markdown
        || kind == PewFileKind::Css || kind == PewFileKind::JavaScript
        || kind == PewFileKind::Sql;
}

struct PewSettings {
    std::wstring pdfViewer;
    std::wstring xmlViewer;
    std::wstring htmlViewer;
    std::wstring codeViewer;
    std::wstring imageViewer;
    std::wstring vectorImageViewer;
    std::wstring webImageViewer;
    std::wstring modernImageViewer;
    std::vector<std::pair<std::wstring, std::wstring>> imageExtensionViewers;
    std::vector<std::pair<std::wstring, std::vector<std::wstring>>> additionalViewers;
    bool htmlRenderedMode = false;
    PdfBadgeStyle pdfBadgeStyle = PdfBadgeStyle::TopRightPill;
    bool enablePdfThumbnails = true;
    bool enableXmlThumbnails = true;
    bool enableHtmlThumbnails = true;
    bool enableCodeThumbnails = true;
    bool enableImageThumbnails = true;
};

inline std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring wide(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), len);
    return wide;
}

inline std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string utf8(len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), len, nullptr, nullptr);
    return utf8;
}

inline std::wstring ToLowerCopy(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return s;
}

inline std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

inline std::wstring GetFileExtensionLower(const std::wstring& path) {
    const wchar_t* ext = PathFindExtensionW(path.c_str());
    return ext ? ToLowerCopy(ext) : std::wstring{};
}

inline bool IsPewViewExecutable(const std::wstring& exePath) {
    if (exePath.empty()) return false;
    std::wstring lower = ToLowerCopy(exePath);
    size_t slash = lower.find_last_of(L"\\/");
    std::wstring fname = (slash == std::wstring::npos) ? lower : lower.substr(slash + 1);
    return fname.find(L"pewview") != std::wstring::npos
        || fname == L"openwith.exe"
        || fname == L"launchwinapp.exe"
        || fname == L"applicationframehost.exe";
}

inline std::wstring ReadDetectedDefaultViewer(const wchar_t* keyName) {
    if (!keyName || !*keyName) return {};
    HKEY key{};
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\PewView\\DetectedDefaults", 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2]{};
    DWORD sz = sizeof(buf), type = 0;
    bool ok = RegQueryValueExW(key, keyName, nullptr, &type, reinterpret_cast<BYTE*>(buf), &sz) == ERROR_SUCCESS
        && (type == REG_SZ || type == REG_EXPAND_SZ);
    RegCloseKey(key);
    if (!ok) return {};
    std::wstring val(buf);
    if (IsPewViewExecutable(val)) return {};
    DWORD attrs = GetFileAttributesW(val.c_str());
    return (attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY)) ? val : std::wstring{};
}

inline std::wstring FindFirstExistingPath(std::initializer_list<const wchar_t*> relCandidates) {
    auto fileOk = [](const std::wstring& p) {
        if (p.empty() || IsPewViewExecutable(p)) return false;
        DWORD attrs = GetFileAttributesW(p.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
    };
    std::wstring roots[4];
    wchar_t buf[MAX_PATH]{};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", buf, ARRAYSIZE(buf))) roots[0] = buf;
    if (GetEnvironmentVariableW(L"ProgramFiles", buf, ARRAYSIZE(buf))) roots[1] = buf;
    if (GetEnvironmentVariableW(L"ProgramFiles(x86)", buf, ARRAYSIZE(buf))) roots[2] = buf;
    GetSystemDirectoryW(buf, ARRAYSIZE(buf));
    roots[3] = buf;

    for (const wchar_t* rel : relCandidates) {
        if (fileOk(rel)) return rel;
        for (const auto& root : roots) {
            if (root.empty()) continue;
            std::wstring full = root + L"\\" + rel;
            if (fileOk(full)) return full;
        }
    }
    return {};
}

inline void SanitizePewSettings(PewSettings& s) {
    auto clean = [](std::wstring& p) {
        if (IsPewViewExecutable(p)) p.clear();
    };
    clean(s.pdfViewer);
    clean(s.xmlViewer);
    clean(s.htmlViewer);
    clean(s.codeViewer);
    clean(s.imageViewer);
    clean(s.vectorImageViewer);
    clean(s.webImageViewer);
    clean(s.modernImageViewer);

    for (auto it = s.imageExtensionViewers.begin(); it != s.imageExtensionViewers.end();) {
        if (IsPewViewExecutable(it->second) || it->second.empty()) {
            it = s.imageExtensionViewers.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = s.additionalViewers.begin(); it != s.additionalViewers.end();) {
        auto& vec = it->second;
        vec.erase(std::remove_if(vec.begin(), vec.end(), [](const std::wstring& p) {
            return p.empty() || IsPewViewExecutable(p);
        }), vec.end());
        if (vec.empty()) it = s.additionalViewers.erase(it);
        else ++it;
    }
}

inline std::string ExtractJsonStringValue(const std::string& json, const std::string& key) {
    std::string needle = "\"" + key + "\"";
    auto keyPos = json.find(needle);
    if (keyPos == std::string::npos) return {};
    auto colon = json.find(':', keyPos + needle.size());
    if (colon == std::string::npos) return {};

    size_t pos = colon + 1;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (pos >= json.size() || json[pos] != '"') {
        return {};
    }

    std::string out;
    for (size_t i = pos + 1; i < json.size(); ++i) {
        char c = json[i];
        if (c == '"') break;
        if (c == '\\' && i + 1 < json.size()) {
            char next = json[i + 1];
            if (next == '\\' || next == '"' || next == '/') {
                out.push_back(next);
                ++i;
                continue;
            }
            if (next == 'n') { out.push_back('\n'); ++i; continue; }
            if (next == 'r') { out.push_back('\r'); ++i; continue; }
            if (next == 't') { out.push_back('\t'); ++i; continue; }
        }
        out.push_back(c);
    }
    return out;
}

inline std::vector<std::pair<std::wstring, std::wstring>> ExtractJsonStringMap(const std::string& json, const std::string& key) {
    std::vector<std::pair<std::wstring, std::wstring>> result;
    std::string needle = "\"" + key + "\"";
    auto keyPos = json.find(needle);
    if (keyPos == std::string::npos) return result;
    auto braceOpen = json.find('{', keyPos + needle.size());
    if (braceOpen == std::string::npos) return result;

    size_t pos = braceOpen + 1;
    while (pos < json.size()) {
        while (pos < json.size() && (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ',')) ++pos;
        if (pos >= json.size() || json[pos] == '}') break;
        if (json[pos] != '"') break;

        size_t kStart = pos + 1;
        size_t kEnd = json.find('"', kStart);
        if (kEnd == std::string::npos) break;
        std::string mapKey = json.substr(kStart, kEnd - kStart);
        auto colon = json.find(':', kEnd + 1);
        if (colon == std::string::npos) break;

        pos = colon + 1;
        while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
        if (pos >= json.size() || json[pos] != '"') break;

        std::string val;
        size_t i = pos + 1;
        for (; i < json.size(); ++i) {
            char c = json[i];
            if (c == '"') break;
            if (c == '\\' && i + 1 < json.size()) {
                char next = json[i + 1];
                if (next == '\\' || next == '"' || next == '/') { val.push_back(next); ++i; continue; }
                if (next == 'n') { val.push_back('\n'); ++i; continue; }
                if (next == 'r') { val.push_back('\r'); ++i; continue; }
                if (next == 't') { val.push_back('\t'); ++i; continue; }
            }
            val.push_back(c);
        }
        pos = i + 1;
        if (!mapKey.empty() && !val.empty()) {
            std::wstring wKey = ToLowerCopy(Utf8ToWide(mapKey));
            if (wKey.front() != L'.') wKey = L"." + wKey;
            result.emplace_back(std::move(wKey), Utf8ToWide(val));
        }
    }
    return result;
}

inline std::wstring ResolveImageViewer(const PewSettings& settings, const std::wstring& filePath) {
    std::wstring ext = GetFileExtensionLower(filePath);
    if (!ext.empty()) {
        for (const auto& pair : settings.imageExtensionViewers) {
            if (pair.first == ext && !pair.second.empty()) {
                return pair.second;
            }
        }
    }

    if (ext == L".svg" || ext == L".svgz") {
        if (!settings.vectorImageViewer.empty()) return settings.vectorImageViewer;
    } else if (ext == L".webp" || ext == L".gif") {
        if (!settings.webImageViewer.empty()) return settings.webImageViewer;
    } else if (ext == L".jxl" || ext == L".avif" || ext == L".heic" || ext == L".heif"
               || ext == L".exr" || ext == L".hdr" || ext == L".dds") {
        if (!settings.modernImageViewer.empty()) return settings.modernImageViewer;
    }

    if (!settings.imageViewer.empty()) return settings.imageViewer;
    return settings.pdfViewer;
}

inline std::vector<std::pair<std::wstring, std::vector<std::wstring>>> ExtractJsonStringListMap(const std::string& json, const std::string& key) {
    std::vector<std::pair<std::wstring, std::vector<std::wstring>>> result;
    std::string needle = "\"" + key + "\"";
    auto keyPos = json.find(needle);
    if (keyPos == std::string::npos) return result;
    auto braceOpen = json.find('{', keyPos + needle.size());
    if (braceOpen == std::string::npos) return result;

    size_t pos = braceOpen + 1;
    while (pos < json.size()) {
        while (pos < json.size() && (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ',')) ++pos;
        if (pos >= json.size() || json[pos] == '}') break;
        if (json[pos] != '"') break;

        size_t kStart = pos + 1;
        size_t kEnd = json.find('"', kStart);
        if (kEnd == std::string::npos) break;
        std::string mapKey = json.substr(kStart, kEnd - kStart);
        auto bracketOpen = json.find('[', kEnd + 1);
        if (bracketOpen == std::string::npos) break;

        std::vector<std::wstring> items;
        pos = bracketOpen + 1;
        while (pos < json.size()) {
            while (pos < json.size() && (std::isspace(static_cast<unsigned char>(json[pos])) || json[pos] == ',')) ++pos;
            if (pos >= json.size() || json[pos] == ']') { ++pos; break; }
            if (json[pos] != '"') break;

            std::string val;
            size_t i = pos + 1;
            for (; i < json.size(); ++i) {
                char c = json[i];
                if (c == '"') break;
                if (c == '\\' && i + 1 < json.size()) {
                    char next = json[i + 1];
                    if (next == '\\' || next == '"' || next == '/') { val.push_back(next); ++i; continue; }
                    if (next == 'n') { val.push_back('\n'); ++i; continue; }
                    if (next == 'r') { val.push_back('\r'); ++i; continue; }
                    if (next == 't') { val.push_back('\t'); ++i; continue; }
                }
                val.push_back(c);
            }
            pos = i + 1;
            if (!val.empty()) items.push_back(Utf8ToWide(val));
        }

        if (!mapKey.empty() && !items.empty()) {
            result.emplace_back(ToLowerCopy(Utf8ToWide(mapKey)), std::move(items));
        }
    }
    return result;
}

inline bool ExtractJsonBoolValue(const std::string& json, const std::string& key, bool defaultValue) {
    std::string needle = "\"" + key + "\"";
    auto keyPos = json.find(needle);
    if (keyPos == std::string::npos) return defaultValue;
    auto colon = json.find(':', keyPos + needle.size());
    if (colon == std::string::npos) return defaultValue;
    size_t pos = colon + 1;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) ++pos;
    if (json.compare(pos, 4, "true") == 0) return true;
    if (json.compare(pos, 5, "false") == 0) return false;
    return defaultValue;
}

inline PewSettings LoadPewSettings() {
    PewSettings settings;
    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) {
        return settings;
    }

    std::wstring path = std::wstring(localAppData) + L"\\PewView\\settings.json";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return settings;
    }

    LARGE_INTEGER size{};
    std::string json;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < 1024 * 1024) {
        json.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        if (!ReadFile(file, json.data(), static_cast<DWORD>(json.size()), &read, nullptr)) {
            json.clear();
        } else {
            json.resize(read);
        }
    }
    CloseHandle(file);

    if (json.empty()) return settings;
    settings.pdfViewer = Utf8ToWide(ExtractJsonStringValue(json, "ExecutablePath"));
    settings.xmlViewer = Utf8ToWide(ExtractJsonStringValue(json, "XmlExecutablePath"));
    settings.htmlViewer = Utf8ToWide(ExtractJsonStringValue(json, "HtmlExecutablePath"));
    settings.codeViewer = Utf8ToWide(ExtractJsonStringValue(json, "CodeExecutablePath"));
    settings.imageViewer = Utf8ToWide(ExtractJsonStringValue(json, "ImageExecutablePath"));
    settings.vectorImageViewer = Utf8ToWide(ExtractJsonStringValue(json, "VectorImageExecutablePath"));
    settings.webImageViewer = Utf8ToWide(ExtractJsonStringValue(json, "WebImageExecutablePath"));
    settings.modernImageViewer = Utf8ToWide(ExtractJsonStringValue(json, "ModernImageExecutablePath"));
    settings.imageExtensionViewers = ExtractJsonStringMap(json, "ImageExtensionViewers");
    settings.additionalViewers = ExtractJsonStringListMap(json, "AdditionalViewers");
    auto htmlMode = ToLowerAscii(ExtractJsonStringValue(json, "HtmlPreviewMode"));
    settings.htmlRenderedMode = (htmlMode == "renderedpage" || htmlMode == "1");
    auto badgeMode = ToLowerAscii(ExtractJsonStringValue(json, "PdfBadgeStyle"));
    if (badgeMode == "bottomrightpill" || badgeMode == "1") settings.pdfBadgeStyle = PdfBadgeStyle::BottomRightPill;
    else if (badgeMode == "borderonly" || badgeMode == "2") settings.pdfBadgeStyle = PdfBadgeStyle::BorderOnly;
    else settings.pdfBadgeStyle = PdfBadgeStyle::TopRightPill;
    settings.enablePdfThumbnails = ExtractJsonBoolValue(json, "EnablePdfThumbnails", true);
    settings.enableXmlThumbnails = ExtractJsonBoolValue(json, "EnableXmlThumbnails", true);
    settings.enableHtmlThumbnails = ExtractJsonBoolValue(json, "EnableHtmlThumbnails", true);
    settings.enableCodeThumbnails = ExtractJsonBoolValue(json, "EnableCodeThumbnails", true);
    settings.enableImageThumbnails = ExtractJsonBoolValue(json, "EnableImageThumbnails", true);
    SanitizePewSettings(settings);
    return settings;
}

inline PewSettings LoadPewSettingsCached() {
    static SRWLOCK lock = SRWLOCK_INIT;
    static PewSettings cached;
    static bool hasCached = false;
    static FILETIME cachedMtime{};
    static DWORD cachedSize = 0;

    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) {
        return {};
    }
    std::wstring path = std::wstring(localAppData) + L"\\PewView\\settings.json";
    WIN32_FILE_ATTRIBUTE_DATA attr{};
    bool exists = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attr) != FALSE;

    AcquireSRWLockShared(&lock);
    if (hasCached) {
        if (!exists && cachedSize == 0 && cachedMtime.dwLowDateTime == 0 && cachedMtime.dwHighDateTime == 0) {
            PewSettings copy = cached;
            ReleaseSRWLockShared(&lock);
            return copy;
        }
        if (exists && attr.nFileSizeLow == cachedSize
            && attr.ftLastWriteTime.dwLowDateTime == cachedMtime.dwLowDateTime
            && attr.ftLastWriteTime.dwHighDateTime == cachedMtime.dwHighDateTime) {
            PewSettings copy = cached;
            ReleaseSRWLockShared(&lock);
            return copy;
        }
    }
    ReleaseSRWLockShared(&lock);

    PewSettings fresh = LoadPewSettings();
    AcquireSRWLockExclusive(&lock);
    cached = fresh;
    hasCached = true;
    if (exists) {
        cachedMtime = attr.ftLastWriteTime;
        cachedSize = attr.nFileSizeLow;
    } else {
        cachedMtime = FILETIME{};
        cachedSize = 0;
    }
    ReleaseSRWLockExclusive(&lock);
    return fresh;
}

inline bool ReadFilePrefixBytes(const std::wstring& path, std::vector<uint8_t>& out, size_t maxBytes) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    out.resize(maxBytes);
    DWORD read = 0;
    bool ok = ReadFile(file, out.data(), static_cast<DWORD>(maxBytes), &read, nullptr) != FALSE;
    CloseHandle(file);
    if (!ok) {
        out.clear();
        return false;
    }
    out.resize(read);
    return !out.empty();
}

inline PewFileKind DetectFileKind(const std::wstring& path) {
    auto ext = GetFileExtensionLower(path);
    if (ext == L".pdf") return PewFileKind::Pdf;
    if (ext == L".xml") return PewFileKind::Xml;
    if (ext == L".html" || ext == L".htm") return PewFileKind::Html;
    if (ext == L".json" || ext == L".jsonc") return PewFileKind::Json;
    if (ext == L".yaml" || ext == L".yml") return PewFileKind::Yaml;
    if (ext == L".toml") return PewFileKind::Toml;
    if (ext == L".md" || ext == L".markdown") return PewFileKind::Markdown;
    if (ext == L".css") return PewFileKind::Css;
    if (ext == L".js" || ext == L".mjs" || ext == L".cjs") return PewFileKind::JavaScript;
    if (ext == L".sql") return PewFileKind::Sql;

    if (ext == L".png" || ext == L".jpg" || ext == L".jpeg" || ext == L".jpe" || ext == L".jfif"
        || ext == L".bmp" || ext == L".dib" || ext == L".gif" || ext == L".tif" || ext == L".tiff") {
        return PewFileKind::ImageFast;
    }

    if (ext == L".webp" || ext == L".jxl" || ext == L".avif" || ext == L".heic" || ext == L".heif"
        || ext == L".svg" || ext == L".svgz" || ext == L".ico" || ext == L".cur" || ext == L".tga"
        || ext == L".psd" || ext == L".dds" || ext == L".exr" || ext == L".hdr" || ext == L".qoi"
        || ext == L".ppm" || ext == L".pgm" || ext == L".pbm" || ext == L".pnm" || ext == L".pcx"
        || ext == L".xbm" || ext == L".xpm" || ext == L".wbmp") {
        return PewFileKind::ImageMagick;
    }

    // Content sniffing fallback for IInitializeWithStream (.tmp) files
    std::vector<uint8_t> b;
    if (!ReadFilePrefixBytes(path, b, 512)) return PewFileKind::Unknown;

    if (b.size() >= 8 && b[0] == 0x89 && b[1] == 0x50 && b[2] == 0x4E && b[3] == 0x47) return PewFileKind::ImageFast; // PNG
    if (b.size() >= 3 && b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return PewFileKind::ImageFast; // JPEG
    if (b.size() >= 4 && b[0] == 'G' && b[1] == 'I' && b[2] == 'F' && b[3] == '8') return PewFileKind::ImageFast; // GIF
    if (b.size() >= 2 && b[0] == 'B' && b[1] == 'M') return PewFileKind::ImageFast; // BMP
    if (b.size() >= 4 && ((b[0] == 'I' && b[1] == 'I' && b[2] == 42 && b[3] == 0)
        || (b[0] == 'M' && b[1] == 'M' && b[2] == 0 && b[3] == 42))) return PewFileKind::ImageFast; // TIFF

    if (b.size() >= 12 && b[0] == 'R' && b[1] == 'I' && b[2] == 'F' && b[3] == 'F'
        && b[8] == 'W' && b[9] == 'E' && b[10] == 'B' && b[11] == 'P') return PewFileKind::ImageMagick; // WEBP
    if (b.size() >= 2 && b[0] == 0xFF && b[1] == 0x0A) return PewFileKind::ImageMagick; // JXL
    if (b.size() >= 12 && b[0] == 0 && b[1] == 0 && b[2] == 0 && b[3] == 0x0C
        && b[4] == 'J' && b[5] == 'X' && b[6] == 'L' && b[7] == ' ') return PewFileKind::ImageMagick;
    if (b.size() >= 12 && b[4] == 'f' && b[5] == 't' && b[6] == 'y' && b[7] == 'p') {
        std::string brand(reinterpret_cast<const char*>(b.data() + 8), 4);
        if (brand == "avif" || brand == "avis" || brand == "heic" || brand == "heix"
            || brand == "hevc" || brand == "hevx" || brand == "mif1" || brand == "msf1") {
            return PewFileKind::ImageMagick;
        }
    }
    if (b.size() >= 4 && ((b[0] == 'q' && b[1] == 'o' && b[2] == 'i' && b[3] == 'f')
        || (b[0] == '8' && b[1] == 'B' && b[2] == 'P' && b[3] == 'S')
        || (b[0] == 'D' && b[1] == 'D' && b[2] == 'S' && b[3] == ' ')
        || (b[0] == 0x76 && b[1] == 0x2F && b[2] == 0x31 && b[3] == 0x01))) {
        return PewFileKind::ImageMagick;
    }

    // Text-based prefix sniffing (PDF / SVG / HTML / XML)
    std::string text;
    if (b.size() >= 2 && b[0] == 0xFF && b[1] == 0xFE) {
        std::wstring w(reinterpret_cast<const wchar_t*>(b.data() + 2), (b.size() - 2) / 2);
        text = WideToUtf8(w);
    } else {
        size_t offset = (b.size() >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) ? 3 : 0;
        text.assign(reinterpret_cast<const char*>(b.data() + offset), b.size() - offset);
    }

    size_t firstNonWs = 0;
    while (firstNonWs < text.size() && std::isspace(static_cast<unsigned char>(text[firstNonWs]))) {
        ++firstNonWs;
    }
    auto trimmed = ToLowerAscii(text.substr(firstNonWs));
    if (trimmed.rfind("%pdf-", 0) == 0) return PewFileKind::Pdf;
    if (trimmed.rfind("<svg", 0) == 0 || (trimmed.rfind("<?xml", 0) == 0 && trimmed.find("<svg") != std::string::npos)) {
        return PewFileKind::ImageMagick;
    }
    if (trimmed.rfind("<!doctype html", 0) == 0 || trimmed.rfind("<html", 0) == 0) return PewFileKind::Html;
    if (trimmed.rfind("<?xml", 0) == 0 || (!trimmed.empty() && trimmed[0] == '<')) return PewFileKind::Xml;

    return PewFileKind::Unknown;
}

inline std::wstring GetRoutingKey(const std::wstring& filePath) {
    auto kind = DetectFileKind(filePath);
    switch (kind) {
    case PewFileKind::Pdf: return L"pdf";
    case PewFileKind::Xml: return L"xml";
    case PewFileKind::Html: return L"html";
    case PewFileKind::Json:
    case PewFileKind::Yaml:
    case PewFileKind::Toml:
    case PewFileKind::Markdown:
    case PewFileKind::Css:
    case PewFileKind::JavaScript:
    case PewFileKind::Sql:
        return L"code";
    case PewFileKind::ImageFast:
    case PewFileKind::ImageMagick: {
        auto ext = GetFileExtensionLower(filePath);
        if (ext == L".svg" || ext == L".svgz") return L"image.vector";
        if (ext == L".webp" || ext == L".gif") return L"image.web";
        if (ext == L".jxl" || ext == L".avif" || ext == L".heic" || ext == L".heif"
            || ext == L".exr" || ext == L".hdr" || ext == L".dds") return L"image.modern";
        return L"image.raster";
    }
    default: return L"pdf";
    }
}

inline std::vector<std::wstring> ResolveAllViewers(const PewSettings& settings, const std::wstring& filePath) {
    std::vector<std::wstring> list;
    auto addUnique = [&](const std::wstring& p) {
        if (p.empty()) return;
        for (const auto& existing : list) {
            if (_wcsicmp(existing.c_str(), p.c_str()) == 0) return;
        }
        list.push_back(p);
    };

    auto kind = DetectFileKind(filePath);
    switch (kind) {
    case PewFileKind::Xml:
        addUnique(settings.xmlViewer);
        break;
    case PewFileKind::Html:
        addUnique(!settings.htmlViewer.empty() ? settings.htmlViewer : settings.pdfViewer);
        break;
    case PewFileKind::Json:
    case PewFileKind::Yaml:
    case PewFileKind::Toml:
    case PewFileKind::Markdown:
    case PewFileKind::Css:
    case PewFileKind::JavaScript:
    case PewFileKind::Sql:
        addUnique(!settings.codeViewer.empty() ? settings.codeViewer : settings.xmlViewer);
        break;
    case PewFileKind::ImageFast:
    case PewFileKind::ImageMagick:
        addUnique(ResolveImageViewer(settings, filePath));
        break;
    default:
        addUnique(settings.pdfViewer);
        break;
    }

    auto ext = GetFileExtensionLower(filePath);
    auto routingKey = GetRoutingKey(filePath);
    for (const auto& pair : settings.additionalViewers) {
        if ((!ext.empty() && pair.first == ext) || pair.first == routingKey) {
            for (const auto& p : pair.second) addUnique(p);
        }
    }
    return list;
}

inline HBITMAP CreateTopDownDib(int width, int height, void** bitsOut) {
    *bitsOut = nullptr;
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    return CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, bitsOut, nullptr, 0);
}

inline std::wstring FriendlyExeDisplayName(const std::wstring& exePath) {
    if (exePath.empty()) return L"Not set";
    size_t slash = exePath.find_last_of(L"\\/");
    std::wstring stem = (slash == std::wstring::npos) ? exePath : exePath.substr(slash + 1);
    auto dot = stem.rfind(L'.');
    if (dot != std::wstring::npos) stem = stem.substr(0, dot);
    std::wstring lower = ToLowerCopy(stem);

    struct KnownName { const wchar_t* exe; const wchar_t* name; };
    static constexpr KnownName kNames[] = {
        { L"brave", L"Brave Browser" },
        { L"msedge", L"Microsoft Edge" },
        { L"chrome", L"Google Chrome" },
        { L"firefox", L"Mozilla Firefox" },
        { L"thorium", L"Thorium Browser" },
        { L"code", L"Visual Studio Code" },
        { L"cursor", L"Cursor" },
        { L"notepad++", L"Notepad++" },
        { L"notepad", L"Notepad" },
        { L"mspaint", L"Paint" },
        { L"paintdotnet", L"Paint.NET" },
        { L"inkscape", L"Inkscape" },
        { L"i_view64", L"IrfanView" },
        { L"i_view32", L"IrfanView" },
        { L"xnviewmp", L"XnViewMP" },
        { L"honeyview", L"Honeyview" },
        { L"imageglass", L"ImageGlass" },
        { L"gimp-2.10", L"GIMP" },
        { L"sumatrapdf", L"SumatraPDF" },
        { L"acrobat", L"Adobe Acrobat" },
        { L"acrord32", L"Adobe Acrobat Reader" },
        { L"sublime_text", L"Sublime Text" }
    };
    for (const auto& k : kNames) {
        if (lower == k.exe) return k.name;
    }
    if (!stem.empty()) stem[0] = static_cast<wchar_t>(towupper(stem[0]));
    return stem;
}
