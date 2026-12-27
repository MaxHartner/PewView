#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlwapi.h>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <string>
#include <vector>

#include "DefaultCategories.generated.hpp"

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
    Sql = 12,
    PlainText = 13,   // txt, log, csv, ini, cfg, conf, srt, ...
    GenericCode = 14  // py, c, cpp, h, rs, ts, java, go, bat, ps1, sh, ...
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
        || kind == PewFileKind::Sql || kind == PewFileKind::PlainText
        || kind == PewFileKind::GenericCode;
}

// One user-visible file category. Everything in the app is driven by these:
// which extensions belong to it, which apps open them, its icon, color and preview style.
struct PewCategory {
    std::wstring id;                              // stable key, used for ProgId and routing
    std::wstring name;                            // display name
    std::vector<std::wstring> extensions;         // lowercase, leading dot
    std::vector<std::wstring> apps;               // apps[0] = double-click default
    std::wstring icon = L"txt";                   // built-in icon key or path to .ico image
    std::wstring color = L"#6366f1";              // accent color (#rrggbb)
    std::wstring preview = L"auto";               // none, auto, text, code, pdf, xml, html, image, json, yaml, toml, md, css, js, sql
    std::wstring badge;                           // card badge text (e.g. TXT)
    std::wstring glyph;                           // card header glyph (e.g. Aa)
};

struct PewSettings {
    std::wstring pdfViewer;
    std::wstring xmlViewer;
    std::wstring htmlViewer;
    std::wstring codeViewer;
    std::wstring textViewer;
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
    bool enableTextThumbnails = true;
    bool enableImageThumbnails = true;
    std::vector<PewCategory> categories;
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

inline std::wstring TrimWide(std::wstring s) {
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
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

// ---------- Small JSON parser (settings.json + categories.json) ----------

struct PewJsonValue {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolValue = false;
    double numberValue = 0.0;
    std::string stringValue;
    std::vector<PewJsonValue> items;
    std::vector<std::pair<std::string, PewJsonValue>> members;

    const PewJsonValue* Find(const char* key) const {
        if (type != Type::Object) return nullptr;
        for (const auto& m : members) {
            if (m.first == key) return &m.second;
        }
        return nullptr;
    }
};

class PewJsonParser {
public:
    explicit PewJsonParser(const std::string& text) : text_(text) {}

    bool Parse(PewJsonValue& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return pos_ >= text_.size();
    }

private:
    using Type = PewJsonValue::Type;
    const std::string& text_;
    size_t pos_ = 0;

    void SkipWs() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\xEF' || c == '\xBB' || c == '\xBF') ++pos_;
            else break;
        }
    }

    bool ParseValue(PewJsonValue& out) {
        SkipWs();
        if (pos_ >= text_.size()) return false;
        char c = text_[pos_];
        if (c == '{') return ParseObject(out);
        if (c == '[') return ParseArray(out);
        if (c == '"') {
            out.type = Type::String;
            return ParseString(out.stringValue);
        }
        if (c == 't' && text_.compare(pos_, 4, "true") == 0) { pos_ += 4; out.type = Type::Bool; out.boolValue = true; return true; }
        if (c == 'f' && text_.compare(pos_, 5, "false") == 0) { pos_ += 5; out.type = Type::Bool; out.boolValue = false; return true; }
        if (c == 'n' && text_.compare(pos_, 4, "null") == 0) { pos_ += 4; out.type = Type::Null; return true; }
        return ParseNumber(out);
    }

    static void AppendUtf8(std::string& out, uint32_t cp) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool ParseHex4(uint32_t& out) {
        if (pos_ + 4 > text_.size()) return false;
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) {
            char c = text_[pos_++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
            else return false;
        }
        out = v;
        return true;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= text_.size() || text_[pos_] != '"') return false;
        ++pos_;
        while (pos_ < text_.size()) {
            char c = text_[pos_++];
            if (c == '"') return true;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= text_.size()) return false;
            char e = text_[pos_++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                uint32_t cp = 0;
                if (!ParseHex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF && pos_ + 6 <= text_.size()
                    && text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
                    pos_ += 2;
                    uint32_t low = 0;
                    if (!ParseHex4(low)) return false;
                    if (low >= 0xDC00 && low <= 0xDFFF) cp = 0x10000u + ((cp - 0xD800u) << 10) + (low - 0xDC00u);
                    else cp = 0xFFFDu;
                }
                AppendUtf8(out, cp);
                break;
            }
            default: out.push_back(e); break;
            }
        }
        return false;
    }

    bool ParseNumber(PewJsonValue& out) {
        size_t start = pos_;
        if (pos_ < text_.size() && (text_[pos_] == '-' || text_[pos_] == '+')) ++pos_;
        bool digits = false;
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '.' || c == 'e' || c == 'E' || c == '-' || c == '+') {
                digits = true;
                ++pos_;
            } else {
                break;
            }
        }
        if (!digits) return false;
        out.type = Type::Number;
        out.numberValue = std::strtod(text_.substr(start, pos_ - start).c_str(), nullptr);
        return true;
    }

    bool ParseArray(PewJsonValue& out) {
        ++pos_;
        out.type = Type::Array;
        SkipWs();
        if (pos_ < text_.size() && text_[pos_] == ']') { ++pos_; return true; }
        while (pos_ < text_.size()) {
            PewJsonValue item;
            if (!ParseValue(item)) return false;
            out.items.push_back(std::move(item));
            SkipWs();
            if (pos_ >= text_.size()) return false;
            if (text_[pos_] == ',') { ++pos_; continue; }
            if (text_[pos_] == ']') { ++pos_; return true; }
            return false;
        }
        return false;
    }

    bool ParseObject(PewJsonValue& out) {
        ++pos_;
        out.type = Type::Object;
        SkipWs();
        if (pos_ < text_.size() && text_[pos_] == '}') { ++pos_; return true; }
        while (pos_ < text_.size()) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            SkipWs();
            if (pos_ >= text_.size() || text_[pos_] != ':') return false;
            ++pos_;
            PewJsonValue val;
            if (!ParseValue(val)) return false;
            out.members.emplace_back(std::move(key), std::move(val));
            SkipWs();
            if (pos_ >= text_.size()) return false;
            if (text_[pos_] == ',') { ++pos_; continue; }
            if (text_[pos_] == '}') { ++pos_; return true; }
            return false;
        }
        return false;
    }
};

// ---------- Category helpers ----------

inline bool ParseHexColor(const std::wstring& hex, uint32_t& outRgb) {
    std::wstring s = TrimWide(hex);
    if (!s.empty() && s.front() == L'#') s.erase(s.begin());
    if (s.size() == 3) {
        s = std::wstring{ s[0], s[0], s[1], s[1], s[2], s[2] };
    }
    if (s.size() != 6) return false;
    uint32_t v = 0;
    for (wchar_t ch : s) {
        v <<= 4;
        if (ch >= L'0' && ch <= L'9') v |= static_cast<uint32_t>(ch - L'0');
        else if (ch >= L'a' && ch <= L'f') v |= static_cast<uint32_t>(ch - L'a' + 10);
        else if (ch >= L'A' && ch <= L'F') v |= static_cast<uint32_t>(ch - L'A' + 10);
        else return false;
    }
    outRgb = v;
    return true;
}

inline std::string Base64Encode(const std::string& data) {
    static const char* kChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    size_t i = 0;
    while (i + 2 < data.size()) {
        uint32_t n = (static_cast<uint32_t>(static_cast<uint8_t>(data[i])) << 16)
            | (static_cast<uint32_t>(static_cast<uint8_t>(data[i + 1])) << 8)
            | static_cast<uint32_t>(static_cast<uint8_t>(data[i + 2]));
        out.push_back(kChars[(n >> 18) & 63]);
        out.push_back(kChars[(n >> 12) & 63]);
        out.push_back(kChars[(n >> 6) & 63]);
        out.push_back(kChars[n & 63]);
        i += 3;
    }
    size_t rest = data.size() - i;
    if (rest == 1) {
        uint32_t n = static_cast<uint32_t>(static_cast<uint8_t>(data[i])) << 16;
        out.push_back(kChars[(n >> 18) & 63]);
        out.push_back(kChars[(n >> 12) & 63]);
        out += "==";
    } else if (rest == 2) {
        uint32_t n = (static_cast<uint32_t>(static_cast<uint8_t>(data[i])) << 16)
            | (static_cast<uint32_t>(static_cast<uint8_t>(data[i + 1])) << 8);
        out.push_back(kChars[(n >> 18) & 63]);
        out.push_back(kChars[(n >> 12) & 63]);
        out.push_back(kChars[(n >> 6) & 63]);
        out.push_back('=');
    }
    return out;
}

inline bool Base64Decode(const std::string& text, std::string& out) {
    out.clear();
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    uint32_t buffer = 0;
    int bits = 0;
    for (char c : text) {
        if (c == '=' || c == '\r' || c == '\n' || c == ' ' || c == '\t') continue;
        int v = value(c);
        if (v < 0) return false;
        buffer = (buffer << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> bits) & 0xFF));
        }
    }
    return !out.empty();
}

inline bool WriteWholeFileAtomic(const std::wstring& path, const std::string& data) {
    std::wstring tmp = path + L".tmp";
    HANDLE file = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = data.empty() ? TRUE : WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    if (ok) FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok || written != data.size()) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

inline std::wstring NormalizeCategoryExtension(std::wstring raw) {
    raw = TrimWide(raw);
    raw = ToLowerCopy(raw);
    if (raw.empty()) return {};
    if (raw.rfind(L"*.", 0) == 0) raw = raw.substr(1);
    if (!raw.empty() && raw.front() == L'*') raw.erase(raw.begin());
    if (raw.empty() || raw == L".") return {};
    if (raw.front() != L'.') raw = L"." + raw;
    if (raw.size() < 2) return {};
    for (wchar_t ch : raw) {
        if (ch == L'\\' || ch == L'/' || ch == L':' || ch == L'*' || ch == L'?' || ch == L'"'
            || ch == L'<' || ch == L'>' || ch == L'|' || iswspace(ch)) {
            return {};
        }
    }
    return raw;
}

inline std::wstring DefaultIconForPreview(const std::wstring& preview) {
    if (preview == L"pdf") return L"pdf";
    if (preview == L"xml") return L"xml";
    if (preview == L"html") return L"html";
    if (preview == L"image") return L"image";
    if (preview == L"json") return L"json";
    if (preview == L"yaml") return L"yaml";
    if (preview == L"toml") return L"toml";
    if (preview == L"md") return L"md";
    if (preview == L"css") return L"css";
    if (preview == L"js") return L"js";
    if (preview == L"sql") return L"sql";
    if (preview == L"code") return L"code";
    if (preview == L"text") return L"txt";
    return L"txt";
}

inline std::wstring DefaultBadgeForPreview(const std::wstring& preview) {
    if (preview == L"pdf") return L"PDF";
    if (preview == L"xml") return L"XML";
    if (preview == L"html") return L"HTML";
    if (preview == L"json") return L"JSON";
    if (preview == L"yaml") return L"YAML";
    if (preview == L"toml") return L"TOML";
    if (preview == L"md") return L"MD";
    if (preview == L"css") return L"CSS";
    if (preview == L"js") return L"JS";
    if (preview == L"sql") return L"SQL";
    if (preview == L"text") return L"TXT";
    if (preview == L"code") return L"CODE";
    return L"TXT";
}

inline std::wstring DefaultGlyphForPreview(const std::wstring& preview) {
    if (preview == L"text") return L"Aa";
    if (preview == L"xml" || preview == L"code") return L"</>";
    if (preview == L"html") return L"< >";
    if (preview == L"json" || preview == L"css") return L"{ }";
    if (preview == L"yaml") return L"---";
    if (preview == L"toml") return L"[ ]";
    if (preview == L"md") return L"#";
    if (preview == L"js") return L"( )";
    if (preview == L"sql") return L"DB";
    return L"";
}

inline std::wstring NormalizePreviewKey(std::wstring raw) {
    raw = ToLowerCopy(TrimWide(raw));
    if (raw == L"markdown") raw = L"md";
    if (raw == L"javascript" || raw == L"js") raw = L"js";
    if (raw == L"none" || raw == L"off") return L"none";
    if (raw == L"auto" || raw == L"text" || raw == L"code" || raw == L"pdf" || raw == L"xml"
        || raw == L"html" || raw == L"image" || raw == L"json" || raw == L"yaml" || raw == L"toml"
        || raw == L"md" || raw == L"css" || raw == L"sql") {
        return raw;
    }
    return L"auto";
}

// ---------- Built-in category icon helpers (shared by Settings and NativeSetup) ----------

inline const wchar_t* const kPewBuiltinIconKeys[] = {
    L"pdf", L"txt", L"code", L"xml", L"html", L"image",
    L"md", L"json", L"yaml", L"toml", L"css", L"js", L"sql"
};

inline bool IsPewIconPathValue(const std::wstring& icon) {
    std::wstring lower = ToLowerCopy(TrimWide(icon));
    return lower.find(L'\\') != std::wstring::npos || lower.find(L'/') != std::wstring::npos
        || lower.find(L':') != std::wstring::npos
        || (lower.size() > 4 && lower.substr(lower.size() - 4) == L".ico");
}

inline std::wstring NormalizePewBuiltinIconKey(const std::wstring& key) {
    std::wstring lower = ToLowerCopy(TrimWide(key));
    if (lower.size() > 4 && lower.substr(lower.size() - 4) == L".ico") lower = lower.substr(0, lower.size() - 4);
    for (const auto* known : kPewBuiltinIconKeys) {
        if (lower == known) return lower;
    }
    return {};
}

inline std::wstring PewBuiltinIconKeyForCategory(const PewCategory& cat) {
    if (!IsPewIconPathValue(cat.icon)) {
        std::wstring key = NormalizePewBuiltinIconKey(cat.icon);
        if (!key.empty()) return key;
    }
    return DefaultIconForPreview(cat.preview);
}

inline std::wstring PewBuiltinIconFilePath(const std::wstring& appDir, const std::wstring& key) {
    std::wstring normalized = NormalizePewBuiltinIconKey(key);
    if (normalized.empty()) normalized = L"txt";
    return appDir + L"\\icons\\pewview-" + normalized + L".ico";
}

inline std::wstring RoutingKeyForCategory(const PewCategory& cat) {
    if (cat.id == L"pdf") return L"pdf";
    if (cat.id == L"text") return L"text";
    if (cat.id == L"code") return L"code";
    if (cat.id == L"xml") return L"xml";
    if (cat.id == L"html") return L"html";
    if (cat.id == L"raster") return L"image.raster";
    if (cat.id == L"vector") return L"image.vector";
    if (cat.id == L"web") return L"image.web";
    if (cat.id == L"modern") return L"image.modern";
    return cat.id;
}

inline std::wstring DetectedDefaultsKeyForCategory(const std::wstring& id) {
    if (id == L"pdf") return L"Pdf";
    if (id == L"xml") return L"Xml";
    if (id == L"html") return L"Html";
    if (id == L"code") return L"Code";
    if (id == L"text") return L"Text";
    if (id == L"raster") return L"Image";
    if (id == L"vector") return L"Vector";
    if (id == L"web") return L"Web";
    if (id == L"modern") return L"Modern";
    return id;
}

inline std::wstring DetectedDefaultsKeyForPreview(const std::wstring& preview) {
    if (preview == L"pdf") return L"Pdf";
    if (preview == L"xml") return L"Xml";
    if (preview == L"html") return L"Html";
    if (preview == L"image") return L"Image";
    if (preview == L"text") return L"Text";
    return L"Code";
}

inline std::wstring GetLegacyPrimaryViewer(const PewSettings& s, const std::wstring& catId) {
    if (catId == L"pdf") return s.pdfViewer;
    if (catId == L"text") return s.textViewer;
    if (catId == L"code") return s.codeViewer;
    if (catId == L"xml") return s.xmlViewer;
    if (catId == L"html") return s.htmlViewer;
    if (catId == L"raster") return s.imageViewer;
    if (catId == L"vector") return s.vectorImageViewer;
    if (catId == L"web") return s.webImageViewer;
    if (catId == L"modern") return s.modernImageViewer;
    return {};
}

inline void SanitizePewSettings(PewSettings& s);

inline bool ParsePewCategoryObject(const PewJsonValue& item, PewCategory& cat) {
    if (item.type != PewJsonValue::Type::Object) return false;
    auto getStr = [&](const char* key) -> std::wstring {
        const auto* v = item.Find(key);
        return (v && v->type == PewJsonValue::Type::String) ? Utf8ToWide(v->stringValue) : std::wstring{};
    };
    cat.id = getStr("id");
    cat.name = getStr("name");
    cat.icon = getStr("icon");
    cat.color = getStr("color");
    cat.preview = getStr("preview");
    cat.badge = getStr("badge");
    cat.glyph = getStr("glyph");
    auto readList = [&](const char* key, std::vector<std::wstring>& dst, bool isExt) {
        const auto* v = item.Find(key);
        if (!v || v->type != PewJsonValue::Type::Array) return;
        for (const auto& el : v->items) {
            if (el.type != PewJsonValue::Type::String) continue;
            std::wstring value = Utf8ToWide(el.stringValue);
            if (isExt) {
                value = NormalizeCategoryExtension(value);
                if (!value.empty()) dst.push_back(value);
            } else if (!value.empty()) {
                dst.push_back(value);
            }
        }
    };
    readList("extensions", cat.extensions, true);
    readList("apps", cat.apps, false);
    return true;
}

inline std::vector<PewCategory> ParseCategoriesFromArray(const PewJsonValue* arr) {
    std::vector<PewCategory> out;
    if (!arr || arr->type != PewJsonValue::Type::Array) return out;
    for (const auto& item : arr->items) {
        PewCategory cat;
        if (ParsePewCategoryObject(item, cat)) out.push_back(std::move(cat));
    }
    return out;
}

inline std::vector<PewCategory> ParseCategoriesJson(const std::string& json) {
    PewJsonValue root;
    if (!PewJsonParser(json).Parse(root)) return {};
    const PewJsonValue* arr = nullptr;
    if (root.type == PewJsonValue::Type::Object) arr = root.Find("categories");
    else if (root.type == PewJsonValue::Type::Array) arr = &root;
    return ParseCategoriesFromArray(arr);
}

inline std::wstring GetThisModuleDirectory() {
    HMODULE mod = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&GetThisModuleDirectory), &mod) || !mod) {
        return {};
    }
    wchar_t path[MAX_PATH]{};
    if (!GetModuleFileNameW(mod, path, ARRAYSIZE(path))) return {};
    PathRemoveFileSpecW(path);
    return path;
}

inline bool ReadWholeFileBytes(const std::wstring& path, std::string& out, size_t maxBytes = 512 * 1024) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= static_cast<LONGLONG>(maxBytes);
    if (ok) {
        out.resize(static_cast<size_t>(size.QuadPart));
        DWORD read = 0;
        ok = ReadFile(file, out.data(), static_cast<DWORD>(out.size()), &read, nullptr) != FALSE;
        if (ok) out.resize(read);
    }
    CloseHandle(file);
    return ok && !out.empty();
}

inline std::vector<PewCategory> LoadDefaultCategories() {
    std::vector<PewCategory> cats;
    std::wstring dir = GetThisModuleDirectory();
    std::string json;
    if (!dir.empty() && ReadWholeFileBytes(dir + L"\\categories.json", json)) {
        cats = ParseCategoriesJson(json);
    }
    if (cats.empty()) {
        cats = ParseCategoriesJson(kDefaultCategoriesJson);
    }
    for (auto& cat : cats) {
        cat.extensions.erase(std::remove_if(cat.extensions.begin(), cat.extensions.end(),
            [](const std::wstring& e) { return e.empty(); }), cat.extensions.end());
    }
    return cats;
}

inline void ApplyLegacyViewersToCategories(PewSettings& s) {
    for (auto& cat : s.categories) {
        auto add = [&](const std::wstring& p) {
            if (p.empty() || IsPewViewExecutable(p)) return;
            for (const auto& ex : cat.apps) {
                if (_wcsicmp(ex.c_str(), p.c_str()) == 0) return;
            }
            cat.apps.push_back(p);
        };
        add(GetLegacyPrimaryViewer(s, cat.id));
        auto rk = RoutingKeyForCategory(cat);
        for (const auto& pair : s.additionalViewers) {
            if (pair.first == rk) {
                for (const auto& p : pair.second) add(p);
            }
        }
    }
    auto disablePreview = [&](const wchar_t* preview) {
        for (auto& c : s.categories) {
            if (c.preview == preview) c.preview = L"none";
        }
    };
    if (!s.enablePdfThumbnails) disablePreview(L"pdf");
    if (!s.enableXmlThumbnails) disablePreview(L"xml");
    if (!s.enableHtmlThumbnails) disablePreview(L"html");
    if (!s.enableTextThumbnails) disablePreview(L"text");
    if (!s.enableCodeThumbnails) {
        for (auto& c : s.categories) {
            if (c.preview == L"auto" || c.preview == L"code") c.preview = L"none";
        }
    }
    if (!s.enableImageThumbnails) disablePreview(L"image");
}

inline void SanitizeCategories(std::vector<PewCategory>& cats) {
    std::vector<std::wstring> seenIds;
    std::vector<std::wstring> seenExts;
    std::vector<PewCategory> cleaned;
    int customCounter = 1;

    for (auto cat : cats) {
        // id: lowercase letters, digits, dash, underscore
        std::wstring id;
        for (wchar_t ch : ToLowerCopy(TrimWide(cat.id))) {
            if ((ch >= L'a' && ch <= L'z') || (ch >= L'0' && ch <= L'9') || ch == L'-' || ch == L'_') id.push_back(ch);
        }
        if (id.empty()) {
            do {
                id = L"custom-" + std::to_wstring(customCounter++);
            } while (std::find(seenIds.begin(), seenIds.end(), id) != seenIds.end());
        }
        std::wstring baseId = id;
        int suffix = 2;
        while (std::find(seenIds.begin(), seenIds.end(), id) != seenIds.end()) {
            id = baseId + L"-" + std::to_wstring(suffix++);
        }
        seenIds.push_back(id);
        cat.id = id;

        cat.name = TrimWide(cat.name);
        if (cat.name.empty()) cat.name = L"Category";
        cat.preview = NormalizePreviewKey(cat.preview);
        uint32_t rgb = 0;
        if (!ParseHexColor(cat.color, rgb)) cat.color = L"#6366f1";
        else {
            wchar_t buf[16];
            swprintf(buf, 16, L"#%06x", static_cast<unsigned>(rgb & 0xFFFFFFu));
            cat.color = buf;
        }
        cat.icon = TrimWide(cat.icon);
        if (cat.icon.empty()) cat.icon = DefaultIconForPreview(cat.preview);
        cat.badge = TrimWide(cat.badge);
        if (cat.badge.empty()) cat.badge = DefaultBadgeForPreview(cat.preview);
        if (cat.badge.size() > 5) cat.badge = cat.badge.substr(0, 5);
        cat.glyph = TrimWide(cat.glyph);
        if (cat.glyph.empty()) cat.glyph = DefaultGlyphForPreview(cat.preview);

        std::vector<std::wstring> exts;
        for (auto e : cat.extensions) {
            e = NormalizeCategoryExtension(e);
            if (e.empty()) continue;
            if (std::find(seenExts.begin(), seenExts.end(), e) != seenExts.end()) continue;
            if (std::find(exts.begin(), exts.end(), e) != exts.end()) continue;
            seenExts.push_back(e);
            exts.push_back(e);
        }
        cat.extensions = std::move(exts);

        std::vector<std::wstring> apps;
        for (auto p : cat.apps) {
            p = TrimWide(p);
            if (p.empty() || IsPewViewExecutable(p)) continue;
            bool dup = false;
            for (const auto& ex : apps) {
                if (_wcsicmp(ex.c_str(), p.c_str()) == 0) { dup = true; break; }
            }
            if (!dup) apps.push_back(p);
        }
        cat.apps = std::move(apps);

        cleaned.push_back(std::move(cat));
    }
    cats = std::move(cleaned);
}

inline void SanitizePewSettings(PewSettings& s) {
    auto clean = [](std::wstring& p) {
        p = TrimWide(p);
        if (IsPewViewExecutable(p)) p.clear();
    };
    clean(s.pdfViewer);
    clean(s.xmlViewer);
    clean(s.htmlViewer);
    clean(s.codeViewer);
    clean(s.textViewer);
    clean(s.imageViewer);
    clean(s.vectorImageViewer);
    clean(s.webImageViewer);
    clean(s.modernImageViewer);

    for (auto it = s.imageExtensionViewers.begin(); it != s.imageExtensionViewers.end();) {
        auto ext = NormalizeCategoryExtension(it->first);
        it->second = TrimWide(it->second);
        if (ext.empty() || it->second.empty() || IsPewViewExecutable(it->second)) {
            it = s.imageExtensionViewers.erase(it);
        } else {
            it->first = ext;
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
    SanitizeCategories(s.categories);
}

inline const PewCategory* FindCategoryByExtension(const PewSettings& s, const std::wstring& ext) {
    if (ext.empty()) return nullptr;
    std::wstring lower = ToLowerCopy(ext);
    for (const auto& cat : s.categories) {
        for (const auto& e : cat.extensions) {
            if (e == lower) return &cat;
        }
    }
    return nullptr;
}

inline const PewCategory* FindCategoryById(const PewSettings& s, const std::wstring& id) {
    for (const auto& cat : s.categories) {
        if (cat.id == id) return &cat;
    }
    return nullptr;
}

inline const PewCategory* FindCategoryByPreview(const PewSettings& s, const std::wstring& preview) {
    if (preview.empty() || preview == L"none") return nullptr;
    const PewCategory* fallback = nullptr;
    for (const auto& cat : s.categories) {
        if (cat.preview != preview) continue;
        if (!cat.apps.empty()) return &cat;
        if (!fallback) fallback = &cat;
    }
    return fallback;
}

// ---------- Legacy flat settings helpers ----------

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

inline PewSettings ParsePewSettingsJson(const std::string& json) {
    PewSettings settings;
    if (json.empty()) return settings;
    settings.pdfViewer = Utf8ToWide(ExtractJsonStringValue(json, "ExecutablePath"));
    settings.xmlViewer = Utf8ToWide(ExtractJsonStringValue(json, "XmlExecutablePath"));
    settings.htmlViewer = Utf8ToWide(ExtractJsonStringValue(json, "HtmlExecutablePath"));
    settings.codeViewer = Utf8ToWide(ExtractJsonStringValue(json, "CodeExecutablePath"));
    settings.textViewer = Utf8ToWide(ExtractJsonStringValue(json, "TextExecutablePath"));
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
    settings.enableTextThumbnails = ExtractJsonBoolValue(json, "EnableTextThumbnails", true);
    settings.enableImageThumbnails = ExtractJsonBoolValue(json, "EnableImageThumbnails", true);

    // Categories saved by Settings UI
    {
        PewJsonValue root;
        if (PewJsonParser(json).Parse(root) && root.type == PewJsonValue::Type::Object) {
            settings.categories = ParseCategoriesFromArray(root.Find("Categories"));
        }
    }

    SanitizePewSettings(settings);
    return settings;
}

inline PewSettings LoadPewSettingsFromFile(const std::wstring& path) {
    std::string json;
    if (!ReadWholeFileBytes(path, json, 4 * 1024 * 1024)) return {};
    return ParsePewSettingsJson(json);
}

inline PewSettings LoadPewSettings() {
    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) {
        return {};
    }
    std::wstring path = std::wstring(localAppData) + L"\\PewView\\settings.json";
    PewSettings settings = LoadPewSettingsFromFile(path);
    if (settings.categories.empty()) {
        // Fall back to the automatic backup written before the last save.
        PewSettings backup = LoadPewSettingsFromFile(path + L".bak");
        if (!backup.categories.empty()) return backup;
    }
    if (settings.categories.empty()) {
        settings.categories = LoadDefaultCategories();
        ApplyLegacyViewersToCategories(settings);
        SanitizePewSettings(settings);
    }
    return settings;
}

inline bool ImportPewSettingsFromFile(const std::wstring& importPath, PewSettings& out, std::wstring& error) {
    std::string json;
    if (!ReadWholeFileBytes(importPath, json, 16 * 1024 * 1024)) {
        error = L"Could not read the selected settings file.";
        return false;
    }
    PewJsonValue root;
    if (!PewJsonParser(json).Parse(root) || root.type != PewJsonValue::Type::Object) {
        error = L"The selected file is not a valid PewView settings file.";
        return false;
    }
    const auto* catsVal = root.Find("Categories");
    if (!catsVal || catsVal->type != PewJsonValue::Type::Array) {
        error = L"The selected file does not contain PewView categories.";
        return false;
    }

    // Embedded custom icons (base64) align with the category objects in order.
    std::vector<std::string> iconBlobs;
    for (const auto& item : catsVal->items) {
        if (item.type != PewJsonValue::Type::Object) continue;
        const auto* data = item.Find("iconData");
        iconBlobs.push_back((data && data->type == PewJsonValue::Type::String) ? data->stringValue : std::string{});
    }

    out = ParsePewSettingsJson(json);
    if (out.categories.empty()) {
        error = L"No categories were found in the selected file.";
        return false;
    }

    wchar_t localAppData[MAX_PATH]{};
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData))) {
        error = L"The LOCALAPPDATA folder is not available.";
        return false;
    }
    std::wstring baseDir = std::wstring(localAppData) + L"\\PewView";
    CreateDirectoryW(baseDir.c_str(), nullptr);
    std::wstring iconsDir = baseDir + L"\\icons";
    CreateDirectoryW(iconsDir.c_str(), nullptr);

    for (size_t i = 0; i < out.categories.size() && i < iconBlobs.size(); ++i) {
        auto& cat = out.categories[i];
        if (iconBlobs[i].empty()) continue;
        std::string bytes;
        if (Base64Decode(iconBlobs[i], bytes) && bytes.size() > 6) {
            std::wstring icoPath = iconsDir + L"\\cat-" + cat.id + L".ico";
            if (WriteWholeFileAtomic(icoPath, bytes)) cat.icon = icoPath;
        }
    }

    for (auto& cat : out.categories) {
        // Drop viewers that do not exist on this PC (for example after moving to a new PC).
        cat.apps.erase(std::remove_if(cat.apps.begin(), cat.apps.end(), [](const std::wstring& p) {
            DWORD attrs = GetFileAttributesW(p.c_str());
            return p.empty() || attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY);
        }), cat.apps.end());
        if (IsPewIconPathValue(cat.icon)) {
            DWORD attrs = GetFileAttributesW(cat.icon.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
                cat.icon = DefaultIconForPreview(cat.preview);
            }
        }
    }
    SanitizePewSettings(out);
    return true;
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
    if (ext == L".xml" || ext == L".xsl" || ext == L".xslt" || ext == L".xsd" || ext == L".plist"
        || ext == L".csproj" || ext == L".vbproj" || ext == L".vcxproj" || ext == L".xaml" || ext == L".resx") return PewFileKind::Xml;
    if (ext == L".html" || ext == L".htm" || ext == L".xhtml") return PewFileKind::Html;
    if (ext == L".json" || ext == L".jsonc") return PewFileKind::Json;
    if (ext == L".yaml" || ext == L".yml") return PewFileKind::Yaml;
    if (ext == L".toml") return PewFileKind::Toml;
    if (ext == L".md" || ext == L".markdown") return PewFileKind::Markdown;
    if (ext == L".css") return PewFileKind::Css;
    if (ext == L".js" || ext == L".mjs" || ext == L".cjs") return PewFileKind::JavaScript;
    if (ext == L".sql") return PewFileKind::Sql;

    // Plain text files that people open quickly in Notepad, Zed, etc.
    if (ext == L".txt" || ext == L".text" || ext == L".log" || ext == L".nfo"
        || ext == L".csv" || ext == L".tsv" || ext == L".ini" || ext == L".cfg"
        || ext == L".conf" || ext == L".properties" || ext == L".srt" || ext == L".vtt"
        || ext == L".lrc" || ext == L".asc" || ext == L".me" || ext == L".diff"
        || ext == L".patch" || ext == L".jsonl" || ext == L".ndjson") {
        return PewFileKind::PlainText;
    }

    // Source code and scripts that benefit from a full code editor.
    if (ext == L".py" || ext == L".pyw" || ext == L".pyi" || ext == L".java"
        || ext == L".c" || ext == L".h" || ext == L".cpp" || ext == L".cc" || ext == L".cxx"
        || ext == L".hpp" || ext == L".hh" || ext == L".hxx" || ext == L".cs"
        || ext == L".go" || ext == L".rs" || ext == L".rb" || ext == L".php"
        || ext == L".swift" || ext == L".kt" || ext == L".kts" || ext == L".scala"
        || ext == L".lua" || ext == L".pl" || ext == L".pm" || ext == L".r"
        || ext == L".dart" || ext == L".ts" || ext == L".tsx" || ext == L".jsx"
        || ext == L".vue" || ext == L".svelte" || ext == L".scss" || ext == L".sass"
        || ext == L".less" || ext == L".graphql" || ext == L".gql" || ext == L".proto"
        || ext == L".bat" || ext == L".cmd" || ext == L".ps1" || ext == L".psm1"
        || ext == L".sh" || ext == L".bash" || ext == L".zsh" || ext == L".fish"
        || ext == L".cmake" || ext == L".gradle" || ext == L".groovy" || ext == L".vb"
        || ext == L".asm" || ext == L".s" || ext == L".tex" || ext == L".elm"
        || ext == L".ex" || ext == L".exs" || ext == L".erl" || ext == L".hs"
        || ext == L".ml" || ext == L".nim" || ext == L".zig" || ext == L".jl"
        || ext == L".fs" || ext == L".fsx" || ext == L".clj" || ext == L".cljs"
        || ext == L".pas" || ext == L".sol" || ext == L".tf" || ext == L".hcl") {
        return PewFileKind::GenericCode;
    }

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
        || (b[0] == 0x76 && b[1] == 0x2F && b[2] == '1' && b[3] == 0x01))) {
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

inline const wchar_t* PreviewForFileKind(PewFileKind kind) {
    switch (kind) {
    case PewFileKind::Pdf: return L"pdf";
    case PewFileKind::Xml: return L"xml";
    case PewFileKind::Html: return L"html";
    case PewFileKind::Json: return L"json";
    case PewFileKind::Yaml: return L"yaml";
    case PewFileKind::Toml: return L"toml";
    case PewFileKind::Markdown: return L"md";
    case PewFileKind::Css: return L"css";
    case PewFileKind::JavaScript: return L"js";
    case PewFileKind::Sql: return L"sql";
    case PewFileKind::PlainText: return L"text";
    case PewFileKind::GenericCode: return L"code";
    case PewFileKind::ImageFast:
    case PewFileKind::ImageMagick: return L"image";
    default: return L"none";
    }
}

inline PewFileKind KindFromPreview(const std::wstring& preview, const std::wstring& filePath) {
    if (preview == L"pdf") return PewFileKind::Pdf;
    if (preview == L"xml") return PewFileKind::Xml;
    if (preview == L"html") return PewFileKind::Html;
    if (preview == L"json") return PewFileKind::Json;
    if (preview == L"yaml") return PewFileKind::Yaml;
    if (preview == L"toml") return PewFileKind::Toml;
    if (preview == L"md") return PewFileKind::Markdown;
    if (preview == L"css") return PewFileKind::Css;
    if (preview == L"js") return PewFileKind::JavaScript;
    if (preview == L"sql") return PewFileKind::Sql;
    if (preview == L"text") return PewFileKind::PlainText;
    if (preview == L"code") return PewFileKind::GenericCode;
    if (preview == L"none") return PewFileKind::Unknown;
    if (preview == L"image") {
        auto k = DetectFileKind(filePath);
        if (k == PewFileKind::ImageFast || k == PewFileKind::ImageMagick) return k;
        return PewFileKind::ImageFast;
    }
    return DetectFileKind(filePath);
}

inline std::wstring ResolveFilePreview(const PewSettings& settings, const std::wstring& filePath, const PewCategory** catOut = nullptr) {
    auto ext = GetFileExtensionLower(filePath);
    const PewCategory* cat = FindCategoryByExtension(settings, ext);
    if (catOut) *catOut = cat;
    if (cat) {
        if (cat->preview == L"auto") {
            auto kind = DetectFileKind(filePath);
            if (kind == PewFileKind::Unknown) return L"code";
            return PreviewForFileKind(kind);
        }
        return cat->preview;
    }
    auto kind = DetectFileKind(filePath);
    return PreviewForFileKind(kind);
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
    case PewFileKind::GenericCode:
        return L"code";
    case PewFileKind::PlainText:
        return L"text";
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
        if (p.empty() || IsPewViewExecutable(p)) return;
        for (const auto& existing : list) {
            if (_wcsicmp(existing.c_str(), p.c_str()) == 0) return;
        }
        list.push_back(p);
    };

    auto ext = GetFileExtensionLower(filePath);

    // Explicit per-extension override goes first
    if (!ext.empty()) {
        for (const auto& pair : settings.imageExtensionViewers) {
            if (pair.first == ext && !pair.second.empty()) addUnique(pair.second);
        }
    }

    const PewCategory* cat = FindCategoryByExtension(settings, ext);
    if (cat) {
        for (const auto& p : cat->apps) addUnique(p);
    } else {
        auto preview = ResolveFilePreview(settings, filePath, nullptr);
        if (const PewCategory* pc = FindCategoryByPreview(settings, preview)) {
            for (const auto& p : pc->apps) addUnique(p);
        }
    }

    auto routingKey = cat ? RoutingKeyForCategory(*cat) : GetRoutingKey(filePath);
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
        { L"zed", L"Zed" },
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
