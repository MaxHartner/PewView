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
#include <string>
#include <vector>

enum class PewFileKind {
    Unknown = 0,
    Pdf = 1,
    Xml = 2,
    Html = 3,
    ImageFast = 4,   // PNG, JPG, BMP, GIF, TIFF (WIC in-process)
    ImageMagick = 5  // WEBP, JXL, AVIF, HEIC, SVG, QOI, PSD, EXR, HDR, TGA, DDS, ICO, etc.
};

struct PewSettings {
    std::wstring pdfViewer;
    std::wstring xmlViewer;
    std::wstring htmlViewer;
    std::wstring imageViewer;
    bool htmlRenderedMode = false;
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
    settings.imageViewer = Utf8ToWide(ExtractJsonStringValue(json, "ImageExecutablePath"));
    auto htmlMode = ToLowerAscii(ExtractJsonStringValue(json, "HtmlPreviewMode"));
    settings.htmlRenderedMode = (htmlMode == "renderedpage" || htmlMode == "1");
    return settings;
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
