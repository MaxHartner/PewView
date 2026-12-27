#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "NativeGdiplus.hpp"

// Recolors the accent color (border, badge pill, fold and glyph) of a built-in
// PewView icon to a category's style color. Dark backgrounds and white text stay.
namespace PewIconTint {

inline void RgbToHsl(uint8_t r8, uint8_t g8, uint8_t b8, float& h, float& s, float& l) {
    float r = r8 / 255.0f, g = g8 / 255.0f, b = b8 / 255.0f;
    float mx = (std::max)(r, (std::max)(g, b));
    float mn = (std::min)(r, (std::min)(g, b));
    l = (mx + mn) * 0.5f;
    if (mx == mn) {
        h = 0.0f;
        s = 0.0f;
        return;
    }
    float d = mx - mn;
    s = (l > 0.5f) ? d / (2.0f - mx - mn) : d / (mx + mn);
    if (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f);
    else if (mx == g) h = (b - r) / d + 2.0f;
    else h = (r - g) / d + 4.0f;
    h /= 6.0f;
}

inline float HueChannel(float p, float q, float t) {
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

inline void HslToRgb(float h, float s, float l, uint8_t& r, uint8_t& g, uint8_t& b) {
    auto toByte = [](float v) -> uint8_t {
        return static_cast<uint8_t>((std::max)(0.0f, (std::min)(1.0f, v)) * 255.0f + 0.5f);
    };
    if (s <= 0.0f) {
        r = g = b = toByte(l);
        return;
    }
    float q = (l < 0.5f) ? l * (1.0f + s) : l + s - l * s;
    float p = 2.0f * l - q;
    r = toByte(HueChannel(p, q, h + 1.0f / 3.0f));
    g = toByte(HueChannel(p, q, h));
    b = toByte(HueChannel(p, q, h - 1.0f / 3.0f));
}

inline bool GetPngEncoderClsid(CLSID& clsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return false;
    std::vector<uint8_t> buffer(size);
    auto* info = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buffer.data());
    if (Gdiplus::GetImageEncoders(num, size, info) != Gdiplus::Ok) return false;
    for (UINT i = 0; i < num; ++i) {
        if (wcscmp(info[i].MimeType, L"image/png") == 0) {
            clsid = info[i].Clsid;
            return true;
        }
    }
    return false;
}

// Recolors an ARGB bitmap in place. Returns false if no saturated accent was found.
inline bool TintBitmap(Gdiplus::Bitmap& bmp, uint32_t targetRgb) {
    if (bmp.GetWidth() <= 0 || bmp.GetHeight() <= 0) return false;
    Gdiplus::Rect rect(0, 0, bmp.GetWidth(), bmp.GetHeight());
    Gdiplus::BitmapData data{};
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead | Gdiplus::ImageLockModeWrite,
            PixelFormat32bppARGB, &data) != Gdiplus::Ok) {
        return false;
    }
    const int w = rect.Width, h = rect.Height;
    std::vector<uint32_t> counts(4096, 0), sumR(4096, 0), sumG(4096, 0), sumB(4096, 0);

    // Find the dominant saturated color of the icon (its accent).
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = static_cast<const uint8_t*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride;
        for (int x = 0; x < w; ++x) {
            uint8_t b = row[x * 4 + 0], g = row[x * 4 + 1], r = row[x * 4 + 2], a = row[x * 4 + 3];
            if (a < 128) continue;
            float hh = 0, ss = 0, ll = 0;
            RgbToHsl(r, g, b, hh, ss, ll);
            if (ss < 0.35f || ll < 0.15f || ll > 0.80f) continue;
            uint32_t idx = (static_cast<uint32_t>(r >> 4) << 8)
                | (static_cast<uint32_t>(g >> 4) << 4)
                | static_cast<uint32_t>(b >> 4);
            counts[idx]++;
            sumR[idx] += r;
            sumG[idx] += g;
            sumB[idx] += b;
        }
    }
    uint32_t bestIdx = 0, bestCount = 0;
    for (uint32_t i = 0; i < 4096; ++i) {
        if (counts[i] > bestCount) {
            bestCount = counts[i];
            bestIdx = i;
        }
    }
    if (bestCount == 0) {
        bmp.UnlockBits(&data);
        return false;
    }

    uint8_t srcR = static_cast<uint8_t>(sumR[bestIdx] / bestCount);
    uint8_t srcG = static_cast<uint8_t>(sumG[bestIdx] / bestCount);
    uint8_t srcB = static_cast<uint8_t>(sumB[bestIdx] / bestCount);
    float h0 = 0, s0 = 0, l0 = 0;
    RgbToHsl(srcR, srcG, srcB, h0, s0, l0);
    if (l0 <= 0.01f) {
        bmp.UnlockBits(&data);
        return false;
    }

    uint8_t tgtR = static_cast<uint8_t>((targetRgb >> 16) & 0xFF);
    uint8_t tgtG = static_cast<uint8_t>((targetRgb >> 8) & 0xFF);
    uint8_t tgtB = static_cast<uint8_t>(targetRgb & 0xFF);
    float h1 = 0, s1 = 0, l1 = 0;
    RgbToHsl(tgtR, tgtG, tgtB, h1, s1, l1);
    float lightnessScale = l1 / l0;
    float saturationScale = s1 / s0;

    bool changed = false;
    for (int y = 0; y < h; ++y) {
        uint8_t* row = static_cast<uint8_t*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride;
        for (int x = 0; x < w; ++x) {
            uint8_t b = row[x * 4 + 0], g = row[x * 4 + 1], r = row[x * 4 + 2], a = row[x * 4 + 3];
            if (a == 0) continue;
            float hh = 0, ss = 0, ll = 0;
            RgbToHsl(r, g, b, hh, ss, ll);
            // Keep dark card background, white badge text and neutral grays.
            if (ss < 0.16f || ll < 0.10f || ll > 0.96f) continue;
            float newL = (std::min)(0.94f, ll * lightnessScale);
            float newS = (std::min)(1.0f, ss * saturationScale);
            uint8_t nr = 0, ng = 0, nb = 0;
            HslToRgb(h1, newS, newL, nr, ng, nb);
            row[x * 4 + 0] = nb;
            row[x * 4 + 1] = ng;
            row[x * 4 + 2] = nr;
            changed = true;
        }
    }
    bmp.UnlockBits(&data);
    return changed;
}

// Builds a straight-alpha 32bpp ARGB copy of an HICON and recolors its accent.
// Caller owns the returned bitmap.
inline Gdiplus::Bitmap* TintedBitmapFromIcon(HICON icon, uint32_t targetRgb) {
    if (!icon || !EnsureGdiplusInitialized()) return nullptr;
    std::unique_ptr<Gdiplus::Bitmap> raw(Gdiplus::Bitmap::FromHICON(icon));
    if (!raw || raw->GetLastStatus() != Gdiplus::Ok) return nullptr;
    int w = raw->GetWidth(), h = raw->GetHeight();
    if (w <= 0 || h <= 0) return nullptr;
    auto* work = new Gdiplus::Bitmap(w, h, PixelFormat32bppARGB);
    if (!work || work->GetLastStatus() != Gdiplus::Ok) {
        delete work;
        return nullptr;
    }
    {
        Gdiplus::Graphics g(work);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.DrawImage(raw.get(), 0, 0, w, h);
    }
    TintBitmap(*work, targetRgb);
    return work;
}

inline bool EncodePng(Gdiplus::Bitmap& bmp, std::vector<uint8_t>& out) {
    out.clear();
    CLSID pngClsid{};
    if (!GetPngEncoderClsid(pngClsid)) return false;
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) return false;
    bool ok = bmp.Save(stream, &pngClsid, nullptr) == Gdiplus::Ok;
    if (ok) {
        LARGE_INTEGER length{};
        ULARGE_INTEGER pos{};
        stream->Seek(LARGE_INTEGER{}, STREAM_SEEK_END, &pos);
        length.QuadPart = static_cast<LONGLONG>(pos.QuadPart);
        HGLOBAL hGlobal = nullptr;
        if (length.QuadPart > 0 && SUCCEEDED(GetHGlobalFromStream(stream, &hGlobal)) && hGlobal) {
            SIZE_T cap = GlobalSize(hGlobal);
            size_t take = static_cast<size_t>((std::min)(static_cast<unsigned long long>(cap), pos.QuadPart));
            void* ptr = GlobalLock(hGlobal);
            if (ptr && take > 0) out.assign(static_cast<const uint8_t*>(ptr), static_cast<const uint8_t*>(ptr) + take);
            if (ptr) GlobalUnlock(hGlobal);
        }
    }
    stream->Release();
    return ok && !out.empty();
}

// Encodes a small icon frame as a 32bpp DIB entry (widest compatibility in .ico files).
inline bool EncodeDib(Gdiplus::Bitmap& bmp, int size, std::vector<uint8_t>& out) {
    if (bmp.GetWidth() != size || bmp.GetHeight() != size) return false;
    Gdiplus::Rect rect(0, 0, size, size);
    Gdiplus::BitmapData data{};
    if (bmp.LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &data) != Gdiplus::Ok) return false;
    const size_t maskStride = ((static_cast<size_t>(size) + 31) / 32) * 4;
    const size_t pixelBytes = static_cast<size_t>(size) * size * 4;
    out.clear();
    out.reserve(40 + pixelBytes + maskStride * size);
    BITMAPINFOHEADER bi{};
    bi.biSize = sizeof(BITMAPINFOHEADER);
    bi.biWidth = size;
    bi.biHeight = size * 2;
    bi.biPlanes = 1;
    bi.biBitCount = 32;
    bi.biCompression = BI_RGB;
    bi.biSizeImage = static_cast<DWORD>(pixelBytes);
    const uint8_t* header = reinterpret_cast<const uint8_t*>(&bi);
    out.insert(out.end(), header, header + sizeof(bi));
    for (int y = size - 1; y >= 0; --y) {
        const uint8_t* row = static_cast<const uint8_t*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride;
        for (int x = 0; x < size; ++x) {
            out.push_back(row[x * 4 + 0]);
            out.push_back(row[x * 4 + 1]);
            out.push_back(row[x * 4 + 2]);
            out.push_back(row[x * 4 + 3]);
        }
    }
    std::vector<uint8_t> maskRow(maskStride, 0);
    for (int y = size - 1; y >= 0; --y) {
        const uint8_t* row = static_cast<const uint8_t*>(data.Scan0) + static_cast<ptrdiff_t>(y) * data.Stride;
        std::fill(maskRow.begin(), maskRow.end(), 0);
        for (int x = 0; x < size; ++x) {
            if (row[x * 4 + 3] < 128) maskRow[x / 8] |= static_cast<uint8_t>(0x80 >> (x % 8));
        }
        out.insert(out.end(), maskRow.begin(), maskRow.end());
    }
    bmp.UnlockBits(&data);
    return true;
}

// Writes a multi-size .ico whose accent matches targetRgb. Replaces dstIco atomically.
inline bool WriteTintedIco(const std::wstring& srcIcoPath, const std::wstring& dstIcoPath, uint32_t targetRgb) {
    if (!EnsureGdiplusInitialized()) return false;
    static const int kSizes[] = { 16, 24, 32, 48, 64, 128, 256 };
    struct Entry {
        int size;
        std::vector<uint8_t> data;
    };
    std::vector<Entry> entries;
    for (int size : kSizes) {
        HICON icon = static_cast<HICON>(LoadImageW(nullptr, srcIcoPath.c_str(), IMAGE_ICON, size, size, LR_LOADFROMFILE));
        if (!icon) continue;
        std::unique_ptr<Gdiplus::Bitmap> bmp(TintedBitmapFromIcon(icon, targetRgb));
        DestroyIcon(icon);
        if (!bmp) continue;
        Entry entry;
        entry.size = size;
        bool encoded = size >= 256 ? EncodePng(*bmp, entry.data) : EncodeDib(*bmp, size, entry.data);
        if (encoded) entries.push_back(std::move(entry));
    }
    if (entries.empty()) return false;

    std::vector<uint8_t> ico;
    auto push16 = [&](uint16_t v) {
        ico.push_back(static_cast<uint8_t>(v & 0xFF));
        ico.push_back(static_cast<uint8_t>((v >> 8) & 0xFF));
    };
    auto push32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) ico.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFF));
    };
    push16(0);
    push16(1);
    push16(static_cast<uint16_t>(entries.size()));
    size_t offset = 6 + entries.size() * 16;
    for (const auto& entry : entries) {
        ico.push_back(entry.size >= 256 ? 0 : static_cast<uint8_t>(entry.size));
        ico.push_back(entry.size >= 256 ? 0 : static_cast<uint8_t>(entry.size));
        ico.push_back(0);
        ico.push_back(0);
        push16(1);
        push16(32);
        push32(static_cast<uint32_t>(entry.data.size()));
        push32(static_cast<uint32_t>(offset));
        offset += entry.data.size();
    }
    for (const auto& entry : entries) {
        ico.insert(ico.end(), entry.data.begin(), entry.data.end());
    }

    std::wstring tmpPath = dstIcoPath + L".tmp";
    HANDLE file = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(file, ico.data(), static_cast<DWORD>(ico.size()), &written, nullptr);
    if (ok) FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok || written != ico.size()) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    if (!MoveFileExW(tmpPath.c_str(), dstIcoPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

} // namespace PewIconTint
