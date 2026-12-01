#pragma once
#include "NativeCommon.hpp"
#include "NativeGdiplus.hpp"
#include <cstdint>
#include <vector>

namespace detail {

using FPDF_DOCUMENT = void*;
using FPDF_PAGE = void*;
using FPDF_BITMAP = void*;

struct PdfiumApi {
    HMODULE dll = nullptr;
    bool attempted = false;
    bool ready = false;
    CRITICAL_SECTION lock{};
    bool lockInit = false;

    void(__cdecl* InitLibrary)() = nullptr;
    FPDF_DOCUMENT(__cdecl* LoadMemDocument)(const void* data_buf, int size, const char* password) = nullptr;
    void(__cdecl* CloseDocument)(FPDF_DOCUMENT document) = nullptr;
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
                CloseDocument = reinterpret_cast<decltype(CloseDocument)>(GetProcAddress(dll, "FPDF_CloseDocument"));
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

} // namespace detail

inline HBITMAP RenderPdfThumbnailNative(HMODULE selfModule, const std::wstring& filePath, int requestedSize) {
    if (!EnsureGdiplusInitialized()) return nullptr;
    auto& api = detail::PdfiumApi::Instance();
    if (!api.EnsureLoaded(selfModule)) return nullptr;

    std::vector<char> pdfBytes;
    if (!detail::ReadPdfFileBytes(filePath, pdfBytes)) return nullptr;

    int size = (std::max)(32, (std::min)(requestedSize, 1024));

    int outW = 0;
    int outH = 0;
    float headerH = 0.0f;
    float borderW = (std::max)(1.2f, size * 0.012f);
    int ssW = 0;
    int ssH = 0;
    std::vector<uint8_t> pagePixels;

    EnterCriticalSection(&api.lock);
    detail::FPDF_DOCUMENT doc = api.LoadMemDocument(pdfBytes.data(), static_cast<int>(pdfBytes.size()), nullptr);
    if (doc) {
        detail::FPDF_PAGE page = api.LoadPage(doc, 0);
        if (page) {
            double pw = api.GetPageWidth(page);
            double ph = api.GetPageHeight(page);
            if (pw <= 0.0) pw = 595.0;
            if (ph <= 0.0) ph = 842.0;

            float aspect = static_cast<float>(pw / ph);
            float headerRatio = 0.115f;
            float cardW = static_cast<float>(size);
            float cardH = static_cast<float>(size);
            headerH = (std::max)(6.0f, static_cast<float>(size) * headerRatio);

            if (aspect <= 1.0f) {
                float bodyH = cardH - headerH;
                cardW = (std::max)(size * 0.42f, bodyH * aspect);
                if (cardW > static_cast<float>(size)) cardW = static_cast<float>(size);
            } else {
                float bodyH = cardW / aspect;
                if (headerH + bodyH > static_cast<float>(size)) {
                    bodyH = static_cast<float>(size) - headerH;
                    cardW = (std::max)(size * 0.42f, bodyH * aspect);
                    if (cardW > static_cast<float>(size)) cardW = static_cast<float>(size);
                }
                cardH = headerH + bodyH;
            }

            outW = (std::max)(1, static_cast<int>(std::round(cardW)));
            outH = (std::max)(1, static_cast<int>(std::round(cardH)));

            float innerW = (std::max)(1.0f, static_cast<float>(outW) - borderW * 2.0f);
            float innerH = (std::max)(1.0f, static_cast<float>(outH) - headerH - borderW);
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

        auto state = g.Save();
        g.SetClip(&cardPath);

        {
            Gdiplus::SolidBrush headerBrush(Gdiplus::Color(255, 254, 242, 242));
            g.FillRectangle(&headerBrush, 0.0f, 0.0f, cardW, headerH);
        }

        {
            Gdiplus::Bitmap pageBmp(ssW, ssH, ssW * 4, PixelFormat32bppPARGB, pagePixels.data());
            g.DrawImage(&pageBmp, Gdiplus::RectF(borderW, headerH, cardW - borderW * 2.0f, cardH - headerH - borderW));
        }

        {
            Gdiplus::Pen dividerPen(Gdiplus::Color(255, 254, 202, 202), (std::max)(1.0f, size * 0.007f));
            g.DrawLine(&dividerPen, 0.0f, headerH, cardW, headerH);
        }

        g.Restore(state);

        // Crimson PDF badge pill inside header
        float pillH = headerH * 0.70f;
        float pillW = (std::max)(pillH * 2.45f, cardW * 0.32f);
        float pillX = (std::max)(3.0f, cardW * 0.05f);
        float pillY = (headerH - pillH) * 0.5f;
        {
            Gdiplus::SolidBrush pillBrush(Gdiplus::Color(255, 220, 38, 38));
            FillRoundedRect(g, pillBrush, pillX, pillY, pillW, pillH, pillH * 0.34f);
        }

        if (size >= 48) {
            Gdiplus::FontFamily fontFamily(L"Segoe UI");
            float badgeSize = (std::max)(5.0f, pillH * 0.56f);
            Gdiplus::Font badgeFont(&fontFamily, badgeSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::StringFormat centerFmt(Gdiplus::StringFormat::GenericTypographic());
            centerFmt.SetAlignment(Gdiplus::StringAlignmentCenter);
            centerFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            centerFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
            g.DrawString(L"PDF", 3, &badgeFont, Gdiplus::RectF(pillX, pillY + 0.5f, pillW, pillH), &centerFmt, &whiteBrush);

            if (size >= 84) {
                float pgSize = (std::max)(5.5f, headerH * 0.45f);
                Gdiplus::Font pgFont(&fontFamily, pgSize, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
                Gdiplus::SolidBrush mutedBrush(Gdiplus::Color(255, 153, 27, 27));
                Gdiplus::StringFormat rightFmt;
                rightFmt.SetAlignment(Gdiplus::StringAlignmentFar);
                rightFmt.SetLineAlignment(Gdiplus::StringAlignmentCenter);
                rightFmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
                float rightPad = (std::max)(4.0f, cardW * 0.05f);
                g.DrawString(L"p.1", 3, &pgFont,
                             Gdiplus::RectF(pillX + pillW + 2.0f, 0.0f, (cardW - rightPad) - (pillX + pillW + 2.0f), headerH),
                             &rightFmt, &mutedBrush);
            }
        }

        // Distinct crimson border around the PDF card
        Gdiplus::Pen borderPen(Gdiplus::Color(255, 185, 28, 28), borderW);
        borderPen.SetAlignment(Gdiplus::PenAlignmentInset);
        g.DrawPath(&borderPen, &cardPath);
    }

    return dib;
}
