#pragma once
#include "NativeCommon.hpp"
#include "NativeGdiplus.hpp"
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace detail {

enum class CodeLineKind {
    Declaration = 0,
    OpenTag = 1,
    CloseTag = 2,
    SelfClosingTag = 3,
    Comment = 4,
    PlainLine = 5
};

struct CodePreviewLine {
    CodeLineKind kind = CodeLineKind::OpenTag;
    std::wstring tagName;
    int indentLevel = 0;
    int colorIndex = 0;
};

struct CodePreviewModel {
    std::vector<CodePreviewLine> lines;
    bool isEmpty = false;
    std::wstring headline;
};

struct CodeCardTheme {
    const wchar_t* badgeText;
    const wchar_t* headerGlyph;
    Gdiplus::Color cardTop;
    Gdiplus::Color cardBottom;
    Gdiplus::Color cardBorder;
    Gdiplus::Color headerFill;
    Gdiplus::Color badgeStart;
    Gdiplus::Color badgeEnd;
    Gdiplus::Color bracket;
    Gdiplus::Color comment;
    Gdiplus::Color declaration;
    Gdiplus::Color closeRoot;
    Gdiplus::Color headline;
    std::array<Gdiplus::Color, 4> tagPalette;
};

inline const CodeCardTheme& GetXmlTheme() {
    static const CodeCardTheme theme{
        L"XML",
        L"</>",
        Gdiplus::Color(255, 24, 32, 48),
        Gdiplus::Color(255, 15, 23, 42),
        Gdiplus::Color(255, 51, 65, 85),
        Gdiplus::Color(255, 30, 41, 59),
        Gdiplus::Color(255, 249, 115, 22),
        Gdiplus::Color(255, 234, 88, 12),
        Gdiplus::Color(255, 124, 142, 166),
        Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 192, 132, 252),
        Gdiplus::Color(255, 217, 155, 38),
        Gdiplus::Color(255, 241, 245, 249),
        {
            Gdiplus::Color(255, 251, 191, 36),
            Gdiplus::Color(255, 56, 189, 248),
            Gdiplus::Color(255, 52, 211, 153),
            Gdiplus::Color(255, 251, 113, 133)
        }
    };
    return theme;
}

inline const CodeCardTheme& GetHtmlTheme() {
    static const CodeCardTheme theme{
        L"HTML",
        L"< >",
        Gdiplus::Color(255, 35, 29, 54),
        Gdiplus::Color(255, 19, 17, 34),
        Gdiplus::Color(255, 88, 76, 122),
        Gdiplus::Color(255, 44, 36, 68),
        Gdiplus::Color(255, 227, 79, 38),
        Gdiplus::Color(255, 220, 38, 38),
        Gdiplus::Color(255, 156, 146, 184),
        Gdiplus::Color(255, 167, 159, 194),
        Gdiplus::Color(255, 244, 114, 182),
        Gdiplus::Color(255, 239, 108, 87),
        Gdiplus::Color(255, 248, 250, 252),
        {
            Gdiplus::Color(255, 248, 113, 113),
            Gdiplus::Color(255, 56, 189, 248),
            Gdiplus::Color(255, 251, 191, 36),
            Gdiplus::Color(255, 74, 222, 128)
        }
    };
    return theme;
}

inline const CodeCardTheme& GetJsonTheme() {
    static const CodeCardTheme theme{
        L"JSON", L"{ }",
        Gdiplus::Color(255, 28, 30, 42), Gdiplus::Color(255, 17, 19, 28),
        Gdiplus::Color(255, 71, 76, 102), Gdiplus::Color(255, 36, 39, 54),
        Gdiplus::Color(255, 245, 158, 11), Gdiplus::Color(255, 217, 119, 6),
        Gdiplus::Color(255, 148, 163, 184), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 251, 191, 36), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 248, 250, 252),
        { Gdiplus::Color(255, 251, 191, 36), Gdiplus::Color(255, 56, 189, 248),
          Gdiplus::Color(255, 52, 211, 153), Gdiplus::Color(255, 192, 132, 252) }
    };
    return theme;
}

inline const CodeCardTheme& GetYamlTheme() {
    static const CodeCardTheme theme{
        L"YAML", L"---",
        Gdiplus::Color(255, 36, 25, 44), Gdiplus::Color(255, 20, 15, 27),
        Gdiplus::Color(255, 92, 62, 108), Gdiplus::Color(255, 46, 32, 56),
        Gdiplus::Color(255, 244, 63, 94), Gdiplus::Color(255, 225, 29, 72),
        Gdiplus::Color(255, 167, 159, 194), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 244, 114, 182), Gdiplus::Color(255, 244, 63, 94),
        Gdiplus::Color(255, 248, 250, 252),
        { Gdiplus::Color(255, 251, 113, 133), Gdiplus::Color(255, 56, 189, 248),
          Gdiplus::Color(255, 251, 191, 36), Gdiplus::Color(255, 74, 222, 128) }
    };
    return theme;
}

inline const CodeCardTheme& GetTomlTheme() {
    static const CodeCardTheme theme{
        L"TOML", L"[ ]",
        Gdiplus::Color(255, 22, 34, 38), Gdiplus::Color(255, 14, 22, 26),
        Gdiplus::Color(255, 52, 84, 92), Gdiplus::Color(255, 28, 44, 50),
        Gdiplus::Color(255, 20, 184, 166), Gdiplus::Color(255, 13, 148, 136),
        Gdiplus::Color(255, 148, 163, 184), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 45, 212, 191), Gdiplus::Color(255, 45, 212, 191),
        Gdiplus::Color(255, 248, 250, 252),
        { Gdiplus::Color(255, 45, 212, 191), Gdiplus::Color(255, 251, 191, 36),
          Gdiplus::Color(255, 96, 165, 250), Gdiplus::Color(255, 251, 113, 133) }
    };
    return theme;
}

inline const CodeCardTheme& GetMarkdownTheme() {
    static const CodeCardTheme theme{
        L"MD", L"#",
        Gdiplus::Color(255, 23, 33, 52), Gdiplus::Color(255, 15, 22, 36),
        Gdiplus::Color(255, 56, 82, 125), Gdiplus::Color(255, 30, 44, 68),
        Gdiplus::Color(255, 59, 130, 246), Gdiplus::Color(255, 37, 99, 235),
        Gdiplus::Color(255, 148, 163, 184), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 96, 165, 250), Gdiplus::Color(255, 96, 165, 250),
        Gdiplus::Color(255, 248, 250, 252),
        { Gdiplus::Color(255, 96, 165, 250), Gdiplus::Color(255, 52, 211, 153),
          Gdiplus::Color(255, 251, 191, 36), Gdiplus::Color(255, 244, 114, 182) }
    };
    return theme;
}

inline const CodeCardTheme& GetCssTheme() {
    static const CodeCardTheme theme{
        L"CSS", L"{ }",
        Gdiplus::Color(255, 22, 32, 54), Gdiplus::Color(255, 14, 20, 36),
        Gdiplus::Color(255, 56, 86, 138), Gdiplus::Color(255, 28, 42, 72),
        Gdiplus::Color(255, 37, 99, 235), Gdiplus::Color(255, 29, 78, 216),
        Gdiplus::Color(255, 148, 163, 184), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 56, 189, 248), Gdiplus::Color(255, 56, 189, 248),
        Gdiplus::Color(255, 248, 250, 252),
        { Gdiplus::Color(255, 56, 189, 248), Gdiplus::Color(255, 167, 139, 250),
          Gdiplus::Color(255, 52, 211, 153), Gdiplus::Color(255, 251, 191, 36) }
    };
    return theme;
}

inline const CodeCardTheme& GetJsTheme() {
    static const CodeCardTheme theme{
        L"JS", L"( )",
        Gdiplus::Color(255, 36, 32, 20), Gdiplus::Color(255, 22, 20, 14),
        Gdiplus::Color(255, 102, 88, 42), Gdiplus::Color(255, 48, 42, 26),
        Gdiplus::Color(255, 234, 179, 8), Gdiplus::Color(255, 202, 138, 4),
        Gdiplus::Color(255, 180, 170, 140), Gdiplus::Color(255, 160, 155, 135),
        Gdiplus::Color(255, 250, 204, 21), Gdiplus::Color(255, 250, 204, 21),
        Gdiplus::Color(255, 254, 249, 195),
        { Gdiplus::Color(255, 250, 204, 21), Gdiplus::Color(255, 56, 189, 248),
          Gdiplus::Color(255, 74, 222, 128), Gdiplus::Color(255, 251, 146, 60) }
    };
    return theme;
}

inline const CodeCardTheme& GetSqlTheme() {
    static const CodeCardTheme theme{
        L"SQL", L"DB",
        Gdiplus::Color(255, 20, 36, 52), Gdiplus::Color(255, 12, 22, 34),
        Gdiplus::Color(255, 34, 126, 158), Gdiplus::Color(255, 24, 48, 68),
        Gdiplus::Color(255, 8, 145, 178), Gdiplus::Color(255, 6, 182, 212),
        Gdiplus::Color(255, 148, 163, 184), Gdiplus::Color(255, 148, 163, 184),
        Gdiplus::Color(255, 34, 211, 238), Gdiplus::Color(255, 34, 211, 238),
        Gdiplus::Color(255, 240, 249, 255),
        { Gdiplus::Color(255, 34, 211, 238), Gdiplus::Color(255, 96, 165, 250),
          Gdiplus::Color(255, 52, 211, 153), Gdiplus::Color(255, 251, 191, 36) }
    };
    return theme;
}

inline std::wstring ReadTextSampleFromFile(const std::wstring& path, bool* isTooLargeOut = nullptr, size_t maxBytes = 256 * 1024) {
    if (isTooLargeOut) *isTooLargeOut = false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return {};

    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file, &sizeLi) || sizeLi.QuadPart <= 0) {
        CloseHandle(file);
        return {};
    }
    if (sizeLi.QuadPart > 50LL * 1024LL * 1024LL) {
        CloseHandle(file);
        if (isTooLargeOut) *isTooLargeOut = true;
        return {};
    }

    size_t toRead = static_cast<size_t>((std::min<LONGLONG>)(sizeLi.QuadPart, static_cast<LONGLONG>(maxBytes)));
    std::string raw(toRead, '\0');
    DWORD read = 0;
    BOOL ok = ReadFile(file, raw.data(), static_cast<DWORD>(toRead), &read, nullptr);
    CloseHandle(file);
    if (!ok || read == 0) return {};
    raw.resize(read);

    if (raw.size() >= 2 && static_cast<unsigned char>(raw[0]) == 0xFF && static_cast<unsigned char>(raw[1]) == 0xFE) {
        size_t chars = (raw.size() - 2) / 2;
        std::wstring w(chars, L'\0');
        std::memcpy(w.data(), raw.data() + 2, chars * 2);
        return w;
    }
    size_t offset = (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF
        && static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF) ? 3 : 0;
    return Utf8ToWide(raw.substr(offset));
}

inline std::wstring FormatTagName(std::wstring raw, size_t maxLength) {
    if (raw.empty()) return L"tag";
    if (raw.size() > maxLength) {
        auto colon = raw.find(L':');
        if (colon != std::wstring::npos && colon + 1 < raw.size()) {
            raw = raw.substr(colon + 1);
        }
    }
    if (raw.size() <= maxLength) return raw;
    if (maxLength <= 1) return raw.substr(0, maxLength);
    return raw.substr(0, maxLength - 1) + L"\x2026";
}

inline uint32_t ComputeSeed(const std::wstring& s) {
    uint32_t hash = 2166136261u;
    for (wchar_t ch : s) {
        hash ^= static_cast<uint32_t>(ch);
        hash *= 16777619u;
    }
    return hash;
}

inline std::vector<std::wstring> SampleInnerTags(const std::vector<std::wstring>& candidates, uint32_t seed, int maxCount) {
    std::vector<std::wstring> unique;
    for (const auto& c : candidates) {
        std::wstring lower = ToLowerCopy(c);
        bool seen = false;
        for (const auto& u : unique) {
            if (ToLowerCopy(u) == lower) { seen = true; break; }
        }
        if (!seen) unique.push_back(c);
    }
    if (static_cast<int>(unique.size()) <= maxCount) return unique;

    // Deterministic Fisher-Yates using LCG seeded by FNV-1a
    uint32_t state = seed ? seed : 1u;
    for (size_t i = unique.size() - 1; i > 0; --i) {
        state = state * 1664525u + 1013904223u;
        size_t j = state % (i + 1);
        std::swap(unique[i], unique[j]);
    }
    unique.resize(static_cast<size_t>(maxCount));
    return unique;
}

inline CodePreviewModel BuildXmlPreview(const std::wstring& content, int maxInnerTags) {
    CodePreviewModel model;
    bool onlyWs = true;
    for (wchar_t ch : content) {
        if (!iswspace(ch)) { onlyWs = false; break; }
    }
    if (onlyWs) {
        model.isEmpty = true;
        model.lines = {
            { CodeLineKind::Declaration, L"xml", 0, 0 },
            { CodeLineKind::Comment, L"empty", 0, 0 }
        };
        return model;
    }

    constexpr size_t kMaxTagLen = 13;
    std::wstring rootTag;
    bool hasDeclaration = false;
    std::vector<std::wstring> innerCandidates;

    for (size_t i = 0; i < content.size(); ++i) {
        if (content[i] != L'<') continue;
        if (i + 1 >= content.size()) break;
        wchar_t next = content[i + 1];

        if (next == L'?') {
            hasDeclaration = true;
            auto end = content.find(L"?>", i + 2);
            if (end == std::wstring::npos) break;
            i = end + 1;
            continue;
        }
        if (next == L'!') {
            if (content.compare(i, 4, L"<!--") == 0) {
                auto end = content.find(L"-->", i + 4);
                if (end == std::wstring::npos) break;
                i = end + 2;
                continue;
            }
            if (content.compare(i, 9, L"<![CDATA[") == 0) {
                auto end = content.find(L"]]>", i + 9);
                if (end == std::wstring::npos) break;
                i = end + 2;
                continue;
            }
            auto end = content.find(L'>', i + 2);
            if (end == std::wstring::npos) break;
            i = end;
            continue;
        }
        if (next == L'/') {
            auto end = content.find(L'>', i + 2);
            if (end == std::wstring::npos) break;
            i = end;
            continue;
        }

        size_t start = i + 1;
        size_t p = start;
        while (p < content.size()) {
            wchar_t c = content[p];
            if (iswspace(c) || c == L'>' || c == L'/') break;
            ++p;
        }
        if (p > start) {
            std::wstring raw = content.substr(start, p - start);
            if (rootTag.empty()) {
                rootTag = raw;
            } else if (ToLowerCopy(raw) != ToLowerCopy(rootTag)) {
                innerCandidates.push_back(raw);
            }
        }
        auto closeAngle = content.find(L'>', p);
        if (closeAngle == std::wstring::npos) break;
        i = closeAngle;
    }

    if (rootTag.empty()) {
        model.lines = {
            { CodeLineKind::Declaration, L"xml", 0, 0 },
            { CodeLineKind::Comment, L"no tags", 0, 0 }
        };
        return model;
    }

    if (hasDeclaration) {
        model.lines.push_back({ CodeLineKind::Declaration, L"xml", 0, 0 });
    }
    std::wstring formattedRoot = FormatTagName(rootTag, kMaxTagLen);
    model.lines.push_back({ CodeLineKind::OpenTag, formattedRoot, 0, 0 });

    auto sampled = SampleInnerTags(innerCandidates, ComputeSeed(content), maxInnerTags);
    for (size_t i = 0; i < sampled.size(); ++i) {
        int paletteIdx = 1 + static_cast<int>(i % 3);
        model.lines.push_back({ CodeLineKind::SelfClosingTag, FormatTagName(sampled[i], kMaxTagLen), 1, paletteIdx });
    }
    model.lines.push_back({ CodeLineKind::CloseTag, formattedRoot, 0, 0 });
    return model;
}

inline std::wstring DecodeBasicHtmlEntities(std::wstring text) {
    struct Entity { const wchar_t* name; const wchar_t* value; };
    static constexpr Entity kEntities[] = {
        { L"&amp;", L"&" }, { L"&lt;", L"<" }, { L"&gt;", L">" },
        { L"&quot;", L"\"" }, { L"&#39;", L"'" }, { L"&apos;", L"'" },
        { L"&nbsp;", L" " }, { L"&mdash;", L"\x2014" }, { L"&ndash;", L"\x2013" }
    };
    for (const auto& e : kEntities) {
        size_t pos = 0;
        std::wstring from(e.name);
        std::wstring to(e.value);
        while ((pos = text.find(from, pos)) != std::wstring::npos) {
            text.replace(pos, from.size(), to);
            pos += to.size();
        }
    }
    // Collapse whitespace and trim
    std::wstring out;
    bool prevWs = true;
    for (wchar_t ch : text) {
        if (iswspace(ch)) {
            if (!prevWs) { out.push_back(L' '); prevWs = true; }
        } else {
            out.push_back(ch);
            prevWs = false;
        }
    }
    if (!out.empty() && out.back() == L' ') out.pop_back();
    return out;
}

inline CodePreviewModel BuildHtmlPreview(const std::wstring& content, int maxInnerTags) {
    CodePreviewModel model;
    bool onlyWs = true;
    for (wchar_t ch : content) {
        if (!iswspace(ch)) { onlyWs = false; break; }
    }
    if (onlyWs) {
        model.isEmpty = true;
        model.lines = {
            { CodeLineKind::Declaration, L"DOCTYPE", 0, 0 },
            { CodeLineKind::Comment, L"empty", 0, 0 }
        };
        return model;
    }

    constexpr size_t kMaxTagLen = 12;
    std::wstring rootTag;
    bool hasDoctype = false;
    std::wstring pageTitle;
    std::wstring firstH1;
    std::vector<std::wstring> innerCandidates;

    for (size_t i = 0; i < content.size(); ++i) {
        if (content[i] != L'<') continue;
        if (i + 1 >= content.size()) break;
        wchar_t next = content[i + 1];

        if (next == L'!') {
            if (content.compare(i, 4, L"<!--") == 0) {
                auto end = content.find(L"-->", i + 4);
                if (end == std::wstring::npos) break;
                i = end + 2;
                continue;
            }
            if (content.size() >= i + 9 && ToLowerCopy(content.substr(i, 9)) == L"<!doctype") {
                hasDoctype = true;
            }
            auto end = content.find(L'>', i + 2);
            if (end == std::wstring::npos) break;
            i = end;
            continue;
        }
        if (next == L'?' || next == L'/') {
            auto end = content.find(L'>', i + 2);
            if (end == std::wstring::npos) break;
            i = end;
            continue;
        }

        size_t start = i + 1;
        size_t p = start;
        while (p < content.size()) {
            wchar_t c = content[p];
            if (iswspace(c) || c == L'>' || c == L'/') break;
            ++p;
        }
        std::wstring raw = content.substr(start, p - start);
        std::wstring lower = ToLowerCopy(raw);
        auto closeAngle = content.find(L'>', p);
        if (closeAngle == std::wstring::npos) break;

        if (!raw.empty()) {
            if (lower == L"title" && pageTitle.empty()) {
                auto endTitle = ToLowerCopy(content.substr(closeAngle + 1, (std::min<size_t>)(512, content.size() - closeAngle - 1))).find(L"</title>");
                if (endTitle != std::wstring::npos) {
                    pageTitle = DecodeBasicHtmlEntities(content.substr(closeAngle + 1, endTitle));
                    if (pageTitle.size() > 26) pageTitle = pageTitle.substr(0, 25) + L"\x2026";
                }
            } else if (lower == L"h1" && firstH1.empty()) {
                auto endH1 = ToLowerCopy(content.substr(closeAngle + 1, (std::min<size_t>)(512, content.size() - closeAngle - 1))).find(L"</h1>");
                if (endH1 != std::wstring::npos) {
                    firstH1 = DecodeBasicHtmlEntities(content.substr(closeAngle + 1, endH1));
                    if (firstH1.size() > 26) firstH1 = firstH1.substr(0, 25) + L"\x2026";
                }
            }

            if (rootTag.empty()) {
                rootTag = lower;
            } else if (lower != L"html" && lower != L"head" && lower != L"meta" && lower != L"link" && lower != L"script" && lower != L"style" && lower != rootTag) {
                innerCandidates.push_back(lower);
            }
        }
        i = closeAngle;
    }

    model.headline = !pageTitle.empty() ? pageTitle : firstH1;

    if (rootTag.empty()) {
        model.lines = {
            { CodeLineKind::Declaration, L"DOCTYPE", 0, 0 },
            { CodeLineKind::Comment, L"no tags", 0, 0 }
        };
        return model;
    }

    if (hasDoctype) {
        model.lines.push_back({ CodeLineKind::Declaration, L"DOCTYPE", 0, 0 });
    }
    std::wstring formattedRoot = FormatTagName(rootTag, kMaxTagLen);
    model.lines.push_back({ CodeLineKind::OpenTag, formattedRoot, 0, 0 });

    auto sampled = SampleInnerTags(innerCandidates, ComputeSeed(content), maxInnerTags);
    for (size_t i = 0; i < sampled.size(); ++i) {
        int paletteIdx = 1 + static_cast<int>(i % 3);
        model.lines.push_back({ CodeLineKind::SelfClosingTag, FormatTagName(sampled[i], kMaxTagLen), 1, paletteIdx });
    }
    model.lines.push_back({ CodeLineKind::CloseTag, formattedRoot, 0, 0 });
    return model;
}

inline Gdiplus::Color GetLineTagColor(const CodeCardTheme& theme, const CodePreviewLine& line) {
    switch (line.kind) {
    case CodeLineKind::Declaration: return theme.declaration;
    case CodeLineKind::Comment: return theme.comment;
    case CodeLineKind::CloseTag: return line.indentLevel == 0 ? theme.closeRoot : theme.tagPalette[line.colorIndex % 4];
    default: return theme.tagPalette[line.colorIndex % 4];
    }
}

inline HBITMAP RenderCodeCardNative(const CodeCardTheme& theme, const CodePreviewModel& model, int requestedSize) {
    if (!EnsureGdiplusInitialized()) return nullptr;
    int size = (std::max)(32, (std::min)(requestedSize, 1024));

    void* bits = nullptr;
    HBITMAP dib = CreateTopDownDib(size, size, &bits);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        return nullptr;
    }
    std::memset(bits, 0, static_cast<size_t>(size) * size * 4);

    {
        Gdiplus::Bitmap canvas(size, size, size * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Gdiplus::Graphics g(&canvas);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        float cardW = size * 0.90f;
        float cardH = size * 0.92f;
        float cardX = (size - cardW) * 0.5f;
        float cardY = (size - cardH) * 0.5f;
        float radius = (std::max)(3.0f, size * 0.08f);

        Gdiplus::GraphicsPath cardPath;
        AddRoundedRectPath(cardPath, cardX, cardY, cardW, cardH, radius);
        {
            Gdiplus::LinearGradientBrush bgBrush(
                Gdiplus::PointF(cardX, cardY),
                Gdiplus::PointF(cardX, cardY + cardH),
                theme.cardTop,
                theme.cardBottom);
            g.FillPath(&bgBrush, &cardPath);
        }

        float headerH = cardH * 0.22f;
        {
            auto state = g.Save();
            g.SetClip(&cardPath);
            {
                Gdiplus::SolidBrush headerBrush(theme.headerFill);
                g.FillRectangle(&headerBrush, cardX, cardY, cardW, headerH);
            }
            {
                Gdiplus::Pen dividerPen(theme.cardBorder, (std::max)(1.0f, size * 0.01f));
                g.DrawLine(&dividerPen, cardX, cardY + headerH, cardX + cardW, cardY + headerH);
            }
            g.Restore(state);
        }

        size_t badgeLen = std::wcslen(theme.badgeText);
        float pillH = headerH * 0.62f;
        float pillW = (std::max)(pillH * (badgeLen > 3 ? 2.25f : 1.9f), cardW * (badgeLen > 3 ? 0.34f : 0.28f));
        float pillX = cardX + cardW * 0.08f;
        float pillY = cardY + (headerH - pillH) * 0.5f;
        {
            Gdiplus::GraphicsPath pillPath;
            AddRoundedRectPath(pillPath, pillX, pillY, pillW, pillH, (std::max)(2.0f, pillH * 0.28f));
            Gdiplus::LinearGradientBrush pillBrush(
                Gdiplus::PointF(pillX, pillY),
                Gdiplus::PointF(pillX + pillW, pillY + pillH),
                theme.badgeStart,
                theme.badgeEnd);
            g.FillPath(&pillBrush, &pillPath);
        }

        Gdiplus::FontFamily uiFamily(L"Segoe UI");
        Gdiplus::FontFamily monoFamily(L"Consolas");

        if (size >= 64) {
            Gdiplus::Font badgeFont(&uiFamily, pillH * 0.58f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::StringFormat sf(Gdiplus::StringFormat::GenericTypographic());
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(theme.badgeText, static_cast<INT>(badgeLen), &badgeFont,
                         Gdiplus::RectF(pillX, pillY, pillW, pillH), &sf, &whiteBrush);
        }

        if (size >= 80 && theme.headerGlyph && theme.headerGlyph[0] != L'\0') {
            Gdiplus::Font glyphFont(&monoFamily, pillH * 0.58f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush glyphBrush(theme.bracket);
            Gdiplus::StringFormat sf;
            sf.SetAlignment(Gdiplus::StringAlignmentFar);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(theme.headerGlyph, -1, &glyphFont,
                         Gdiplus::RectF(cardX, cardY, cardW - cardW * 0.08f, headerH), &sf, &glyphBrush);
        }

        {
            Gdiplus::Pen borderPen(theme.cardBorder, (std::max)(1.0f, size * 0.014f));
            g.DrawPath(&borderPen, &cardPath);
        }

        Gdiplus::RectF bodyRect(
            cardX + cardW * 0.08f,
            cardY + headerH + cardH * 0.05f,
            cardW * 0.84f,
            cardH - headerH - cardH * 0.10f);

        if (size < 64) {
            int count = (std::max)(2, (std::min)(4, static_cast<int>(model.lines.size())));
            float rowH = bodyRect.Height / count;
            float barH = (std::max)(2.0f, rowH * 0.45f);
            for (int i = 0; i < count; ++i) {
                const auto& line = i < static_cast<int>(model.lines.size()) ? model.lines[i] : model.lines.back();
                float indent = line.indentLevel * (bodyRect.Width * 0.14f);
                float barW = (std::max)(bodyRect.Width * 0.28f, bodyRect.Width * (0.78f - line.indentLevel * 0.14f));
                float y = bodyRect.Y + i * rowH + (rowH - barH) * 0.5f;
                Gdiplus::SolidBrush barBrush(GetLineTagColor(theme, line));
                FillRoundedRect(g, barBrush, bodyRect.X + indent, y, (std::min)(barW, bodyRect.Width - indent), barH, barH * 0.5f);
            }
        } else {
            Gdiplus::RectF codeRect = bodyRect;
            if (!model.headline.empty()) {
                float headlineH = (std::min)(bodyRect.Height * 0.24f, bodyRect.Width * 0.18f);
                Gdiplus::RectF pillRect(bodyRect.X, bodyRect.Y, bodyRect.Width, headlineH);
                Gdiplus::SolidBrush hlBg(Gdiplus::Color(32, 255, 255, 255));
                FillRoundedRect(g, hlBg, pillRect.X, pillRect.Y, pillRect.Width, pillRect.Height, (std::max)(3.0f, headlineH * 0.24f));

                float hlFontPx = (std::max)(7.0f, headlineH * 0.54f);
                Gdiplus::Font hlFont(&uiFamily, hlFontPx, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush hlBrush(theme.headline);
                Gdiplus::StringFormat sf;
                sf.SetAlignment(Gdiplus::StringAlignmentNear);
                sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
                sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                float pad = headlineH * 0.25f;
                g.DrawString(model.headline.c_str(), -1, &hlFont,
                             Gdiplus::RectF(pillRect.X + pad, pillRect.Y, pillRect.Width - pad * 2.0f, pillRect.Height),
                             &sf, &hlBrush);

                float gap = (std::max)(3.0f, bodyRect.Height * 0.05f);
                codeRect = Gdiplus::RectF(bodyRect.X, bodyRect.Y + headlineH + gap, bodyRect.Width, (std::max)(10.0f, bodyRect.Height - headlineH - gap));
            }

            int lineCount = (std::max)(1, static_cast<int>(model.lines.size()));
            float rowH = codeRect.Height / lineCount;
            float fontPx = (std::max)(7.0f, (std::min)(rowH * 0.64f, codeRect.Width * 0.115f));
            Gdiplus::Font codeFont(&monoFamily, fontPx, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush bracketBrush(theme.bracket);
            Gdiplus::StringFormat sf(Gdiplus::StringFormat::GenericTypographic());
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);

            for (int i = 0; i < lineCount; ++i) {
                const auto& line = model.lines[i];
                float x = codeRect.X + line.indentLevel * (codeRect.Width * 0.10f);
                float y = codeRect.Y + i * rowH;
                Gdiplus::SolidBrush tagBrush(GetLineTagColor(theme, line));

                std::wstring prefix;
                std::wstring suffix;
                switch (line.kind) {
                case CodeLineKind::Declaration: prefix = L"<?"; suffix = L"?>"; break;
                case CodeLineKind::OpenTag: prefix = L"<"; suffix = L">"; break;
                case CodeLineKind::CloseTag: prefix = L"</"; suffix = L">"; break;
                case CodeLineKind::SelfClosingTag: prefix = L"<"; suffix = L"/>"; break;
                case CodeLineKind::Comment: prefix = L"<!-- "; suffix = L" -->"; break;
                }

                auto drawSeg = [&](const std::wstring& seg, Gdiplus::Brush& brush) {
                    if (seg.empty() || x >= codeRect.X + codeRect.Width) return;
                    Gdiplus::RectF box;
                    g.MeasureString(seg.c_str(), static_cast<INT>(seg.size()), &codeFont, Gdiplus::PointF(x, y), &sf, &box);
                    g.DrawString(seg.c_str(), static_cast<INT>(seg.size()), &codeFont,
                                 Gdiplus::RectF(x, y, (std::max)(1.0f, codeRect.X + codeRect.Width - x), rowH),
                                 &sf, &brush);
                    x += box.Width;
                };

                if (line.kind == CodeLineKind::Comment) {
                    drawSeg(prefix + line.tagName + suffix, tagBrush);
                } else if (line.kind == CodeLineKind::PlainLine) {
                    drawSeg(line.tagName, tagBrush);
                } else {
                    drawSeg(prefix, bracketBrush);
                    drawSeg(line.tagName, tagBrush);
                    drawSeg(suffix, bracketBrush);
                }
            }
        }
    }

    return dib;
}

inline CodePreviewModel BuildGenericCodePreview(const std::wstring& content, PewFileKind kind, bool isTooLarge, int maxLines) {
    CodePreviewModel model;
    if (isTooLarge) {
        model.lines = { { CodeLineKind::Comment, L"> 50 MB file", 0, 0 } };
        return model;
    }

    std::vector<std::wstring> rawLines;
    size_t start = 0;
    while (start < content.size() && rawLines.size() < 200) {
        size_t end = content.find(L'\n', start);
        if (end == std::string::npos) end = content.size();
        std::wstring line = content.substr(start, end - start);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        size_t first = 0;
        while (first < line.size() && iswspace(line[first])) ++first;
        if (first < line.size()) {
            std::wstring trimmed = line.substr(first);
            if (kind == PewFileKind::Markdown && trimmed[0] == L'#' && model.headline.empty()) {
                size_t hStart = 0;
                while (hStart < trimmed.size() && (trimmed[hStart] == L'#' || iswspace(trimmed[hStart]))) ++hStart;
                model.headline = trimmed.substr(hStart, (std::min<size_t>)(26, trimmed.size() - hStart));
            }
            if (trimmed.size() > 18) trimmed = trimmed.substr(0, 17) + L"\x2026";
            rawLines.push_back(trimmed);
        }
        start = end + 1;
    }

    if (rawLines.empty()) {
        model.isEmpty = true;
        model.lines = { { CodeLineKind::Comment, L"empty", 0, 0 } };
        return model;
    }

    int count = (std::min)(maxLines, static_cast<int>(rawLines.size()));
    for (int i = 0; i < count; ++i) {
        model.lines.push_back({ CodeLineKind::PlainLine, rawLines[i], i == 0 ? 0 : 1, i % 4 });
    }
    return model;
}

} // namespace detail

inline HBITMAP RenderXmlThumbnailNative(const std::wstring& filePath, int requestedSize) {
    bool tooLarge = false;
    std::wstring content = detail::ReadTextSampleFromFile(filePath, &tooLarge);
    if (tooLarge) {
        detail::CodePreviewModel m;
        m.lines = { { detail::CodeLineKind::Comment, L"> 50 MB", 0, 0 } };
        return detail::RenderCodeCardNative(detail::GetXmlTheme(), m, requestedSize);
    }
    if (content.empty()) {
        DWORD attrs = GetFileAttributesW(filePath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) return nullptr;
    }
    int maxInner = requestedSize < 110 ? 2 : 3;
    auto model = detail::BuildXmlPreview(content, maxInner);
    return detail::RenderCodeCardNative(detail::GetXmlTheme(), model, requestedSize);
}

inline HBITMAP RenderHtmlCodeThumbnailNative(const std::wstring& filePath, int requestedSize) {
    bool tooLarge = false;
    std::wstring content = detail::ReadTextSampleFromFile(filePath, &tooLarge);
    if (tooLarge) {
        detail::CodePreviewModel m;
        m.lines = { { detail::CodeLineKind::Comment, L"> 50 MB", 0, 0 } };
        return detail::RenderCodeCardNative(detail::GetHtmlTheme(), m, requestedSize);
    }
    if (content.empty()) {
        DWORD attrs = GetFileAttributesW(filePath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) return nullptr;
    }
    int maxInner = requestedSize < 110 ? 2 : 3;
    auto model = detail::BuildHtmlPreview(content, maxInner);
    return detail::RenderCodeCardNative(detail::GetHtmlTheme(), model, requestedSize);
}

inline HBITMAP RenderGenericCodeThumbnailNative(const std::wstring& filePath, PewFileKind kind, int requestedSize) {
    bool tooLarge = false;
    std::wstring content = detail::ReadTextSampleFromFile(filePath, &tooLarge);
    if (!tooLarge && content.empty()) {
        DWORD attrs = GetFileAttributesW(filePath.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) return nullptr;
    }
    int maxLines = requestedSize < 110 ? 3 : 4;
    auto model = detail::BuildGenericCodePreview(content, kind, tooLarge, maxLines);
    const detail::CodeCardTheme* theme = &detail::GetJsonTheme();
    switch (kind) {
    case PewFileKind::Yaml: theme = &detail::GetYamlTheme(); break;
    case PewFileKind::Toml: theme = &detail::GetTomlTheme(); break;
    case PewFileKind::Markdown: theme = &detail::GetMarkdownTheme(); break;
    case PewFileKind::Css: theme = &detail::GetCssTheme(); break;
    case PewFileKind::JavaScript: theme = &detail::GetJsTheme(); break;
    case PewFileKind::Sql: theme = &detail::GetSqlTheme(); break;
    default: break;
    }
    return detail::RenderCodeCardNative(*theme, model, requestedSize);
}

inline int CountFileLinesFast(const std::wstring& path, bool* truncatedOut = nullptr) {
    if (truncatedOut) *truncatedOut = false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file, &sizeLi) || sizeLi.QuadPart <= 0) {
        CloseHandle(file);
        return 0;
    }
    if (sizeLi.QuadPart > 1LL * 1024LL * 1024LL) {
        CloseHandle(file);
        if (truncatedOut) *truncatedOut = true;
        return 0;
    }
    std::string buf(65536, '\0');
    int lines = 1;
    DWORD read = 0;
    while (ReadFile(file, buf.data(), static_cast<DWORD>(buf.size()), &read, nullptr) && read > 0) {
        for (DWORD i = 0; i < read; ++i) {
            if (buf[i] == '\n') ++lines;
        }
    }
    CloseHandle(file);
    return lines;
}
