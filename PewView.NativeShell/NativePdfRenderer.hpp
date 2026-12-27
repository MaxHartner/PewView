#pragma once
#include "NativeCommon.hpp"
#include "NativeGdiplus.hpp"
#include <cstdint>
#include <vector>

namespace detail {

using FPDF_DOCUMENT = void*;
using FPDF_PAGE = void*;
using FPDF_BITMAP = void*;

struct FPDF_FILEACCESS {
    unsigned long m_FileLen;
    int(__cdecl* m_GetBlock)(void* param, unsigned long position, unsigned char* pBuf, unsigned long size);
    void* m_Param;
};

struct PdfiumApi {
    HMODULE dll = nullptr;
    bool attempted = false;
    bool ready = false;
    CRITICAL_SECTION lock{};
    bool lockInit = false;

    void(__cdecl* InitLibrary)() = nullptr;
    FPDF_DOCUMENT(__cdecl* LoadMemDocument)(const void* data_buf, int size, const char* password) = nullptr;
    FPDF_DOCUMENT(__cdecl* LoadCustomDocument)(FPDF_FILEACCESS* pFileAccess, const char* password) = nullptr;
    void(__cdecl* CloseDocument)(FPDF_DOCUMENT document) = nullptr;
    int(__cdecl* GetPageCount)(FPDF_DOCUMENT document) = nullptr;
    FPDF_PAGE(__cdecl* LoadPage)(FPDF_DOCUMENT document, int page_index) = nullptr;
    void(__cdecl* ClosePage)(FPDF_PAGE page) = nullptr;
    double(__cdecl* GetPageWidth)(FPDF_PAGE page) = nullptr;
    double(__cdecl* GetPageHeight)(FPDF_PAGE page) = nullptr;
    FPDF_BITMAP(__cdecl* BitmapCreateEx)(int width, int height, int format, void* first_scan, int stride) = nullptr;
    void(__cdecl* BitmapFillRect)(FPDF_BITMAP bitmap, int left, int top, int width, int height, unsigned long color) = nullptr;
    void(__cdecl* RenderPageBitmap)(FPDF_BITMAP bitmap, FPDF_PAGE page, int start_x, int start_y, int size_x, int size_y, int rotate, int flags) = nullptr;
    void(__cdecl* BitmapDestroy)(FPDF_BITMAP bitmap) = nullptr;

    static PdfiumApi& Instance() {
        static PdfiumApi api;
        return api;
    }

    bool EnsureLoaded(HMODULE selfModule) {
        static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
        InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID param, PVOID*) -> BOOL {
            auto* api = static_cast<PdfiumApi*>(param);
            InitializeCriticalSection(&api->lock);
            api->lockInit = true;
            return TRUE;
        }, this, nullptr);

        EnterCriticalSection(&lock);
        if (!attempted) {
            attempted = true;
            std::wstring dir = GetModuleDirectory(selfModule);
            std::wstring candidates[2] = {
                dir + L"\\x64\\pdfium.dll",
                dir + L"\\pdfium.dll"
            };
            for (const auto& candidate : candidates) {
                dll = LoadLibraryW(candidate.c_str());
                if (dll) break;
            }
            if (dll) {
                InitLibrary = reinterpret_cast<decltype(InitLibrary)>(GetProcAddress(dll, "FPDF_InitLibrary"));
                LoadMemDocument = reinterpret_cast<decltype(LoadMemDocument)>(GetProcAddress(dll, "FPDF_LoadMemDocument"));
                LoadCustomDocument = reinterpret_cast<decltype(LoadCustomDocument)>(GetProcAddress(dll, "FPDF_LoadCustomDocument"));
                CloseDocument = reinterpret_cast<decltype(CloseDocument)>(GetProcAddress(dll, "FPDF_CloseDocument"));
                GetPageCount = reinterpret_cast<decltype(GetPageCount)>(GetProcAddress(dll, "FPDF_GetPageCount"));
                LoadPage = reinterpret_cast<decltype(LoadPage)>(GetProcAddress(dll, "FPDF_LoadPage"));
                ClosePage = reinterpret_cast<decltype(ClosePage)>(GetProcAddress(dll, "FPDF_ClosePage"));
                GetPageWidth = reinterpret_cast<decltype(GetPageWidth)>(GetProcAddress(dll, "FPDF_GetPageWidth"));
                GetPageHeight = reinterpret_cast<decltype(GetPageHeight)>(GetProcAddress(dll, "FPDF_GetPageHeight"));
                BitmapCreateEx = reinterpret_cast<decltype(BitmapCreateEx)>(GetProcAddress(dll, "FPDFBitmap_CreateEx"));
                BitmapFillRect = reinterpret_cast<decltype(BitmapFillRect)>(GetProcAddress(dll, "FPDFBitmap_FillRect"));
                RenderPageBitmap = reinterpret_cast<decltype(RenderPageBitmap)>(GetProcAddress(dll, "FPDF_RenderPageBitmap"));
                BitmapDestroy = reinterpret_cast<decltype(BitmapDestroy)>(GetProcAddress(dll, "FPDFBitmap_Destroy"));

                if (InitLibrary && LoadMemDocument && CloseDocument && LoadPage && ClosePage
                    && GetPageWidth && GetPageHeight && BitmapCreateEx && BitmapFillRect
                    && RenderPageBitmap && BitmapDestroy) {
                    InitLibrary();
                    ready = true;
                }
            }
        }
        LeaveCriticalSection(&lock);
        return ready;
    }
};

inline bool ReadPdfFileBytes(const std::wstring& path, std::vector<char>& out) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file, &sizeLi) || sizeLi.QuadPart <= 0 || sizeLi.QuadPart > 256LL * 1024LL * 1024LL) {
        CloseHandle(file);
        return false;
    }
    out.resize(static_cast<size_t>(sizeLi.QuadPart));
    size_t total = 0;
    while (total < out.size()) {
        DWORD chunk = static_cast<DWORD>((std::min<size_t>)(out.size() - total, 1024 * 1024));
        DWORD read = 0;
        if (!ReadFile(file, out.data() + total, chunk, &read, nullptr) || read == 0) {
            CloseHandle(file);
            return false;
        }
        total += read;
    }
    CloseHandle(file);
    return true;
}

struct PdfFileStream {
    HANDLE file = INVALID_HANDLE_VALUE;
    unsigned long length = 0;

    static int __cdecl GetBlock(void* param, unsigned long position, unsigned char* pBuf, unsigned long size) {
        auto* self = static_cast<PdfFileStream*>(param);
        if (!self || self->file == INVALID_HANDLE_VALUE || position + size > self->length) return 0;
        LARGE_INTEGER offset{};
        offset.QuadPart = static_cast<LONGLONG>(position);
        if (!SetFilePointerEx(self->file, offset, nullptr, FILE_BEGIN)) return 0;
        DWORD totalRead = 0;
        while (totalRead < size) {
            DWORD chunk = 0;
            if (!ReadFile(self->file, pBuf + totalRead, size - totalRead, &chunk, nullptr) || chunk == 0) {
                return 0;
            }
            totalRead += chunk;
        }
        return 1;
    }
};

inline bool OpenPdfStream(const std::wstring& path, PdfFileStream& stream, FPDF_FILEACCESS& access) {
    stream.file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (stream.file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(stream.file, &sizeLi) || sizeLi.QuadPart <= 0 || sizeLi.QuadPart > 0x7FFFFFFFLL) {
        CloseHandle(stream.file);
        stream.file = INVALID_HANDLE_VALUE;
        return false;
    }
    stream.length = static_cast<unsigned long>(sizeLi.QuadPart);
    access.m_FileLen = stream.length;
    access.m_GetBlock = &PdfFileStream::GetBlock;
    access.m_Param = &stream;
    return true;
}

} // namespace detail

inline HBITMAP RenderPdfThumbnailNative(HMODULE selfModule, const std::wstring& filePath, int requestedSize, PdfBadgeStyle badgeStyle = PdfBadgeStyle::TopRightPill,
    Gdiplus::Color accentColor = Gdiplus::Color(255, 220, 38, 38), const std::wstring& badgeText = L"PDF") {
    if (!EnsureGdiplusInitialized()) return nullptr;
    auto& api = detail::PdfiumApi::Instance();
    if (!api.EnsureLoaded(selfModule)) return nullptr;

    detail::PdfFileStream stream;
    detail::FPDF_FILEACCESS access{};
    std::vector<char> pdfBytes;
    bool useStream = api.LoadCustomDocument && detail::OpenPdfStream(filePath, stream, access);
    if (!useStream && !detail::ReadPdfFileBytes(filePath, pdfBytes)) {
        return nullptr;
    }

    int size = (std::max)(32, (std::min)(requestedSize, 1024));

    int outW = 0;
    int outH = 0;
    float borderW = (std::max)(1.2f, size * 0.014f);
    int ssW = 0;
    int ssH = 0;
    std::vector<uint8_t> pagePixels;

    EnterCriticalSection(&api.lock);
    detail::FPDF_DOCUMENT doc = useStream
        ? api.LoadCustomDocument(&access, nullptr)
        : api.LoadMemDocument(pdfBytes.data(), static_cast<int>(pdfBytes.size()), nullptr);
    if (doc) {
        detail::FPDF_PAGE page = api.LoadPage(doc, 0);
        if (page) {
            double pw = api.GetPageWidth(page);
            double ph = api.GetPageHeight(page);
            if (pw <= 0.0) pw = 595.0;
            if (ph <= 0.0) ph = 842.0;

            float aspect = static_cast<float>(pw / ph);
            float cardW = static_cast<float>(size);
            float cardH = static_cast<float>(size);
            if (aspect <= 1.0f) {
                cardW = (std::max)(size * 0.35f, cardH * aspect);
                if (cardW > static_cast<float>(size)) cardW = static_cast<float>(size);
            } else {
                cardH = (std::max)(size * 0.35f, cardW / aspect);
                if (cardH > static_cast<float>(size)) cardH = static_cast<float>(size);
            }

            outW = (std::max)(1, static_cast<int>(std::round(cardW)));
            outH = (std::max)(1, static_cast<int>(std::round(cardH)));

            float innerW = (std::max)(1.0f, static_cast<float>(outW) - borderW * 2.0f);
            float innerH = (std::max)(1.0f, static_cast<float>(outH) - borderW * 2.0f);
            int ss = (size <= 128) ? 3 : ((size <= 512) ? 2 : 1);
            ssW = (std::max)(1, static_cast<int>(std::round(innerW * ss)));
            ssH = (std::max)(1, static_cast<int>(std::round(innerH * ss)));
            pagePixels.resize(static_cast<size_t>(ssW) * ssH * 4, 0xFF);

            constexpr int FPDFBitmap_BGRA = 4;
            constexpr int FPDF_ANNOT = 0x01;
            detail::FPDF_BITMAP fbmp = api.BitmapCreateEx(ssW, ssH, FPDFBitmap_BGRA, pagePixels.data(), ssW * 4);
            if (fbmp) {
                api.BitmapFillRect(fbmp, 0, 0, ssW, ssH, 0xFFFFFFFFUL);
                api.RenderPageBitmap(fbmp, page, 0, 0, ssW, ssH, 0, FPDF_ANNOT);
                api.BitmapDestroy(fbmp);
            } else {
                ssW = 0;
                ssH = 0;
            }
            api.ClosePage(page);
        }
        api.CloseDocument(doc);
    }
    LeaveCriticalSection(&api.lock);
    if (stream.file != INVALID_HANDLE_VALUE) CloseHandle(stream.file);

    if (outW <= 0 || outH <= 0 || ssW <= 0 || ssH <= 0 || pagePixels.empty()) return nullptr;

    void* bits = nullptr;
    HBITMAP dib = CreateTopDownDib(outW, outH, &bits);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        return nullptr;
    }
    std::memset(bits, 0, static_cast<size_t>(outW) * outH * 4);

    {
        Gdiplus::Bitmap canvas(outW, outH, outW * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
        Gdiplus::Graphics g(&canvas);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        float cardW = static_cast<float>(outW);
        float cardH = static_cast<float>(outH);
        float radius = (std::max)(3.0f, size * 0.045f);

        Gdiplus::GraphicsPath cardPath;
        AddRoundedRectPath(cardPath, 0.0f, 0.0f, cardW, cardH, radius);
        {
            Gdiplus::SolidBrush paperBrush(Gdiplus::Color(255, 255, 255, 255));
            g.FillPath(&paperBrush, &cardPath);
        }

        {
            auto state = g.Save();
            g.SetClip(&cardPath);
            Gdiplus::Bitmap pageBmp(ssW, ssH, ssW * 4, PixelFormat32bppPARGB, pagePixels.data());
            g.DrawImage(&pageBmp, Gdiplus::RectF(borderW, borderW, cardW - borderW * 2.0f, cardH - borderW * 2.0f));
            g.Restore(state);
        }

        // Distinct accent border around the PDF card
        {
            Gdiplus::Color borderColor(255,
                static_cast<BYTE>((accentColor.GetR() * 84) / 100),
                static_cast<BYTE>((accentColor.GetG() * 84) / 100),
                static_cast<BYTE>((accentColor.GetB() * 84) / 100));
            Gdiplus::Pen borderPen(borderColor, borderW);
            borderPen.SetAlignment(Gdiplus::PenAlignmentInset);
            g.DrawPath(&borderPen, &cardPath);
        }

        // Readable PDF pill anchored cleanly in the chosen corner (unless BorderOnly)
        if (badgeStyle != PdfBadgeStyle::BorderOnly) {
            size_t badgeLen = badgeText.empty() ? 3 : badgeText.size();
            float pillH = (std::max)(9.0f, (std::min)(cardW, cardH) * 0.145f);
            float pillW = (std::max)(pillH * (1.2f + 0.34f * static_cast<float>(badgeLen)), (std::min)(cardW, cardH) * 0.30f);
            float inset = borderW + (std::max)(2.5f, size * 0.025f);
            float pillX = cardW - pillW - inset;
            float pillY = (badgeStyle == PdfBadgeStyle::BottomRightPill) ? (cardH - pillH - inset) : inset;
            float pillRadius = (std::max)(2.5f, pillH * 0.30f);

            // Subtle crisp white halo so the badge pops over dark or busy PDFs
            {
                Gdiplus::SolidBrush haloBrush(Gdiplus::Color(235, 255, 255, 255));
                float haloPad = (std::max)(1.0f, size * 0.008f);
                FillRoundedRect(g, haloBrush, pillX - haloPad, pillY - haloPad, pillW + haloPad * 2.0f, pillH + haloPad * 2.0f, pillRadius + haloPad);
            }
            {
                Gdiplus::SolidBrush pillBrush(accentColor);
                FillRoundedRect(g, pillBrush, pillX, pillY, pillW, pillH, pillRadius);
            }

            if (size >= 48) {
                Gdiplus::FontFamily fontFamily(L"Segoe UI");
                float badgeSize = (std::max)(5.5f, pillH * 0.58f);
                Gdiplus::Font badgeFont(&fontFamily, badgeSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
                Gdiplus::StringFormat centerFmt(Gdiplus::StringFormat::GenericTypographic());
                centerFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
                centerFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                centerFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                std::wstring pillText = badgeText.empty() ? L"PDF" : badgeText;
                g.DrawString(pillText.c_str(), static_cast<INT>(pillText.size()), &badgeFont, Gdiplus::RectF(pillX, pillY + 0.5f, pillW, pillH), &centerFmt, &whiteBrush);
            }
        }
    }

    return dib;
}

inline int GetPdfPageCountNative(HMODULE selfModule, const std::wstring& filePath) {
    auto& api = detail::PdfiumApi::Instance();
    if (!api.EnsureLoaded(selfModule) || !api.GetPageCount) return 0;

    detail::PdfFileStream stream;
    detail::FPDF_FILEACCESS access{};
    std::vector<char> pdfBytes;
    bool useStream = api.LoadCustomDocument && detail::OpenPdfStream(filePath, stream, access);
    if (!useStream && !detail::ReadPdfFileBytes(filePath, pdfBytes)) return 0;

    int count = 0;
    EnterCriticalSection(&api.lock);
    detail::FPDF_DOCUMENT doc = useStream
        ? api.LoadCustomDocument(&access, nullptr)
        : api.LoadMemDocument(pdfBytes.data(), static_cast<int>(pdfBytes.size()), nullptr);
    if (doc) {
        count = api.GetPageCount(doc);
        api.CloseDocument(doc);
    }
    LeaveCriticalSection(&api.lock);
    if (stream.file != INVALID_HANDLE_VALUE) CloseHandle(stream.file);
    return count;
}
