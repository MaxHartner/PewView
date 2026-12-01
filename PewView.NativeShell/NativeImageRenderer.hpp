#pragma once
#include "NativeCommon.hpp"
#include <wincodec.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace detail {

template <typename T>
struct ComPtr {
    T* ptr = nullptr;
    ComPtr() = default;
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void Reset() {
        if (ptr) {
            ptr->Release();
            ptr = nullptr;
        }
    }
    T** Out() {
        Reset();
        return &ptr;
    }
    T* Get() const { return ptr; }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

inline WICBitmapTransformOptions GetExifOrientationTransform(IWICBitmapFrameDecode* frame) {
    ComPtr<IWICMetadataQueryReader> meta;
    if (FAILED(frame->GetMetadataQueryReader(meta.Out())) || !meta) {
        return WICBitmapTransformRotate0;
    }

    PROPVARIANT val;
    PropVariantInit(&val);
    HRESULT hr = meta->GetMetadataByName(L"System.Photo.Orientation", &val);
    if (FAILED(hr)) {
        PropVariantClear(&val);
        hr = meta->GetMetadataByName(L"/app1/ifd/{ushort=274}", &val);
    }

    UINT16 orientation = 1;
    if (SUCCEEDED(hr) && val.vt == VT_UI2) {
        orientation = val.uiVal;
    }
    PropVariantClear(&val);

    switch (orientation) {
    case 2: return WICBitmapTransformFlipHorizontal;
    case 3: return WICBitmapTransformRotate180;
    case 4: return WICBitmapTransformFlipVertical;
    case 5: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
    case 6: return WICBitmapTransformRotate90;
    case 7: return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate270 | WICBitmapTransformFlipHorizontal);
    case 8: return WICBitmapTransformRotate270;
    default: return WICBitmapTransformRotate0;
    }
}

} // namespace detail

inline HBITMAP RenderImageWicNative(const std::wstring& filePath, int requestedSize) {
    int maxSide = (std::max)(32, (std::min)(requestedSize, 1024));

    detail::ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(factory.Out()));
    if (FAILED(hr) || !factory) return nullptr;

    detail::ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromFilename(
        filePath.c_str(),
        nullptr,
        GENERIC_READ,
        WICDecodeMetadataCacheOnDemand,
        decoder.Out());
    if (FAILED(hr) || !decoder) return nullptr;

    detail::ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, frame.Out());
    if (FAILED(hr) || !frame) return nullptr;

    detail::ComPtr<IWICBitmapSource> currentSource;
    frame->QueryInterface(IID_PPV_ARGS(currentSource.Out()));
    if (!currentSource) return nullptr;

    WICBitmapTransformOptions transform = detail::GetExifOrientationTransform(frame.Get());
    if (transform != WICBitmapTransformRotate0) {
        detail::ComPtr<IWICBitmapFlipRotator> rotator;
        if (SUCCEEDED(factory->CreateBitmapFlipRotator(rotator.Out()))
            && SUCCEEDED(rotator->Initialize(currentSource.Get(), transform))) {
            detail::ComPtr<IWICBitmapSource> rotatedSource;
            if (SUCCEEDED(rotator->QueryInterface(IID_PPV_ARGS(rotatedSource.Out()))) && rotatedSource) {
                currentSource.Reset();
                rotatedSource->QueryInterface(IID_PPV_ARGS(currentSource.Out()));
            }
        }
    }

    UINT srcW = 0;
    UINT srcH = 0;
    if (FAILED(currentSource->GetSize(&srcW, &srcH)) || srcW == 0 || srcH == 0) {
        return nullptr;
    }
    // Guard against huge malformed images (> 100 MP) stalling Explorer
    if (static_cast<unsigned long long>(srcW) * srcH > 100000000ULL) {
        return nullptr;
    }

    double scale = (std::min)(static_cast<double>(maxSide) / srcW, static_cast<double>(maxSide) / srcH);
    UINT dstW = (std::max)(1u, static_cast<UINT>(std::round(srcW * scale)));
    UINT dstH = (std::max)(1u, static_cast<UINT>(std::round(srcH * scale)));

    if (dstW != srcW || dstH != srcH) {
        detail::ComPtr<IWICBitmapScaler> scaler;
        if (SUCCEEDED(factory->CreateBitmapScaler(scaler.Out()))
            && SUCCEEDED(scaler->Initialize(currentSource.Get(), dstW, dstH, WICBitmapInterpolationModeFant))) {
            detail::ComPtr<IWICBitmapSource> scaledSource;
            if (SUCCEEDED(scaler->QueryInterface(IID_PPV_ARGS(scaledSource.Out()))) && scaledSource) {
                currentSource.Reset();
                scaledSource->QueryInterface(IID_PPV_ARGS(currentSource.Out()));
            }
        }
    }

    detail::ComPtr<IWICFormatConverter> converter;
    if (FAILED(factory->CreateFormatConverter(converter.Out()))) return nullptr;
    hr = converter->Initialize(
        currentSource.Get(),
        GUID_WICPixelFormat32bppPBGRA,
        WICBitmapDitherTypeNone,
        nullptr,
        0.0,
        WICBitmapPaletteTypeMedianCut);
    if (FAILED(hr)) return nullptr;

    UINT finalW = 0;
    UINT finalH = 0;
    if (FAILED(converter->GetSize(&finalW, &finalH)) || finalW == 0 || finalH == 0) return nullptr;

    void* bits = nullptr;
    HBITMAP dib = CreateTopDownDib(static_cast<int>(finalW), static_cast<int>(finalH), &bits);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        return nullptr;
    }

    UINT stride = finalW * 4;
    UINT bufSize = stride * finalH;
    hr = converter->CopyPixels(nullptr, stride, bufSize, static_cast<BYTE*>(bits));
    if (FAILED(hr)) {
        DeleteObject(dib);
        return nullptr;
    }

    return dib;
}

inline bool GetImageDimensionsWicNative(const std::wstring& filePath, UINT& widthOut, UINT& heightOut) {
    widthOut = 0;
    heightOut = 0;
    detail::ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.Out()))) || !factory) {
        return false;
    }
    detail::ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromFilename(filePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, decoder.Out())) || !decoder) {
        return false;
    }
    detail::ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.Out())) || !frame) {
        return false;
    }
    return SUCCEEDED(frame->GetSize(&widthOut, &heightOut)) && widthOut > 0 && heightOut > 0;
}

namespace detail {

inline bool ReadWholeBinaryFile(const std::wstring& path, std::vector<uint8_t>& out, LONGLONG maxBytes = 64LL * 1024LL * 1024LL) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sizeLi{};
    if (!GetFileSizeEx(file, &sizeLi) || sizeLi.QuadPart <= 0 || sizeLi.QuadPart > maxBytes) {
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

inline HBITMAP ScaleBgraBufferToDib(uint32_t srcW, uint32_t srcH, std::vector<uint8_t>& bgra, int requestedSize) {
    if (srcW == 0 || srcH == 0 || static_cast<uint64_t>(srcW) * srcH > 100000000ULL) return nullptr;
    int maxSide = (std::max)(32, (std::min)(requestedSize, 1024));
    double scale = (std::min)(static_cast<double>(maxSide) / srcW, static_cast<double>(maxSide) / srcH);
    UINT dstW = (std::max)(1u, static_cast<UINT>(std::round(srcW * scale)));
    UINT dstH = (std::max)(1u, static_cast<UINT>(std::round(srcH * scale)));

    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.Out()))) || !factory) {
        return nullptr;
    }
    ComPtr<IWICBitmap> bmp;
    if (FAILED(factory->CreateBitmapFromMemory(srcW, srcH, GUID_WICPixelFormat32bppBGRA, srcW * 4, static_cast<UINT>(bgra.size()), bgra.data(), bmp.Out())) || !bmp) {
        return nullptr;
    }
    ComPtr<IWICBitmapSource> src;
    bmp->QueryInterface(IID_PPV_ARGS(src.Out()));
    if (dstW != srcW || dstH != srcH) {
        ComPtr<IWICBitmapScaler> scaler;
        if (SUCCEEDED(factory->CreateBitmapScaler(scaler.Out())) && SUCCEEDED(scaler->Initialize(src.Get(), dstW, dstH, WICBitmapInterpolationModeFant))) {
            ComPtr<IWICBitmapSource> scaled;
            if (SUCCEEDED(scaler->QueryInterface(IID_PPV_ARGS(scaled.Out()))) && scaled) {
                src.Reset();
                scaled->QueryInterface(IID_PPV_ARGS(src.Out()));
            }
        }
    }
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(factory->CreateFormatConverter(conv.Out()))
        || FAILED(conv->Initialize(src.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut))) {
        return nullptr;
    }
    void* bits = nullptr;
    HBITMAP dib = CreateTopDownDib(static_cast<int>(dstW), static_cast<int>(dstH), &bits);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        return nullptr;
    }
    if (FAILED(conv->CopyPixels(nullptr, dstW * 4, dstW * dstH * 4, static_cast<BYTE*>(bits)))) {
        DeleteObject(dib);
        return nullptr;
    }
    return dib;
}

} // namespace detail

inline bool GetQoiDimensionsNative(const std::wstring& filePath, UINT& wOut, UINT& hOut) {
    wOut = 0; hOut = 0;
    std::vector<uint8_t> b;
    if (!ReadFilePrefixBytes(filePath, b, 14) || b.size() < 14) return false;
    if (b[0] != 'q' || b[1] != 'o' || b[2] != 'i' || b[3] != 'f') return false;
    wOut = (static_cast<UINT>(b[4]) << 24) | (static_cast<UINT>(b[5]) << 16) | (static_cast<UINT>(b[6]) << 8) | b[7];
    hOut = (static_cast<UINT>(b[8]) << 24) | (static_cast<UINT>(b[9]) << 16) | (static_cast<UINT>(b[10]) << 8) | b[11];
    return wOut > 0 && hOut > 0;
}

inline HBITMAP RenderQoiNative(const std::wstring& filePath, int requestedSize) {
    std::vector<uint8_t> data;
    if (!detail::ReadWholeBinaryFile(filePath, data) || data.size() < 22) return nullptr;
    if (data[0] != 'q' || data[1] != 'o' || data[2] != 'i' || data[3] != 'f') return nullptr;
    uint32_t w = (static_cast<uint32_t>(data[4]) << 24) | (static_cast<uint32_t>(data[5]) << 16) | (static_cast<uint32_t>(data[6]) << 8) | data[7];
    uint32_t h = (static_cast<uint32_t>(data[8]) << 24) | (static_cast<uint32_t>(data[9]) << 16) | (static_cast<uint32_t>(data[10]) << 8) | data[11];
    uint8_t channels = data[12];
    if (w == 0 || h == 0 || (channels != 3 && channels != 4) || static_cast<uint64_t>(w) * h > 100000000ULL) return nullptr;

    std::vector<uint8_t> bgra(static_cast<size_t>(w) * h * 4);
    uint8_t index[64][4]{};
    uint8_t r = 0, g = 0, b = 0, a = 255;
    size_t p = 14;
    size_t end = data.size() - 8;
    int run = 0;

    for (size_t px = 0; px < static_cast<size_t>(w) * h; ++px) {
        if (run > 0) {
            --run;
        } else if (p < end) {
            uint8_t b1 = data[p++];
            if (b1 == 0xFE && p + 3 <= end) {
                r = data[p++]; g = data[p++]; b = data[p++];
            } else if (b1 == 0xFF && p + 4 <= end) {
                r = data[p++]; g = data[p++]; b = data[p++]; a = data[p++];
            } else if ((b1 & 0xC0) == 0x00) {
                uint8_t idx = b1 & 0x3F;
                r = index[idx][0]; g = index[idx][1]; b = index[idx][2]; a = index[idx][3];
            } else if ((b1 & 0xC0) == 0x40) {
                r += static_cast<uint8_t>(((b1 >> 4) & 0x03) - 2);
                g += static_cast<uint8_t>(((b1 >> 2) & 0x03) - 2);
                b += static_cast<uint8_t>((b1 & 0x03) - 2);
            } else if ((b1 & 0xC0) == 0x80 && p < end) {
                uint8_t b2 = data[p++];
                int vg = static_cast<int>(b1 & 0x3F) - 32;
                r += static_cast<uint8_t>(vg - 8 + ((b2 >> 4) & 0x0F));
                g += static_cast<uint8_t>(vg);
                b += static_cast<uint8_t>(vg - 8 + (b2 & 0x0F));
            } else if ((b1 & 0xC0) == 0xC0) {
                run = b1 & 0x3F;
            }
            uint8_t hIdx = (r * 3 + g * 5 + b * 7 + a * 11) & 63;
            index[hIdx][0] = r; index[hIdx][1] = g; index[hIdx][2] = b; index[hIdx][3] = a;
        }
        size_t o = px * 4;
        bgra[o + 0] = b; bgra[o + 1] = g; bgra[o + 2] = r; bgra[o + 3] = a;
    }
    return detail::ScaleBgraBufferToDib(w, h, bgra, requestedSize);
}

inline bool GetTgaDimensionsNative(const std::wstring& filePath, UINT& wOut, UINT& hOut) {
    wOut = 0; hOut = 0;
    std::vector<uint8_t> b;
    if (!ReadFilePrefixBytes(filePath, b, 18) || b.size() < 18) return false;
    uint8_t imgType = b[2];
    if (imgType != 2 && imgType != 10) return false;
    wOut = b[12] | (static_cast<UINT>(b[13]) << 8);
    hOut = b[14] | (static_cast<UINT>(b[15]) << 8);
    return wOut > 0 && hOut > 0;
}

inline HBITMAP RenderTgaNative(const std::wstring& filePath, int requestedSize) {
    std::vector<uint8_t> data;
    if (!detail::ReadWholeBinaryFile(filePath, data) || data.size() < 18) return nullptr;
    uint8_t idLen = data[0];
    uint8_t colorMapType = data[1];
    uint8_t imgType = data[2];
    uint16_t w = data[12] | (static_cast<uint16_t>(data[13]) << 8);
    uint16_t h = data[14] | (static_cast<uint16_t>(data[15]) << 8);
    uint8_t bpp = data[16];
    uint8_t desc = data[17];
    if (colorMapType != 0 || (imgType != 2 && imgType != 10) || (bpp != 24 && bpp != 32) || w == 0 || h == 0) return nullptr;

    size_t p = 18 + idLen;
    if (p >= data.size()) return nullptr;
    size_t bytesPerPx = bpp / 8;
    size_t totalPx = static_cast<size_t>(w) * h;
    std::vector<uint8_t> bgra(totalPx * 4);
    bool topOrigin = (desc & 0x20) != 0;

    auto writePx = [&](size_t idx, const uint8_t* src) {
        size_t y = idx / w;
        size_t x = idx % w;
        size_t dstY = topOrigin ? y : (h - 1 - y);
        size_t o = (dstY * w + x) * 4;
        bgra[o + 0] = src[0];
        bgra[o + 1] = src[1];
        bgra[o + 2] = src[2];
        bgra[o + 3] = (bytesPerPx == 4) ? src[3] : 255;
    };

    if (imgType == 2) {
        if (p + totalPx * bytesPerPx > data.size()) return nullptr;
        for (size_t i = 0; i < totalPx; ++i) writePx(i, data.data() + p + i * bytesPerPx);
    } else {
        size_t i = 0;
        while (i < totalPx && p < data.size()) {
            uint8_t header = data[p++];
            size_t count = (header & 0x7F) + 1;
            if (header & 0x80) {
                if (p + bytesPerPx > data.size()) break;
                const uint8_t* px = data.data() + p;
                p += bytesPerPx;
                for (size_t k = 0; k < count && i < totalPx; ++k) writePx(i++, px);
            } else {
                for (size_t k = 0; k < count && i < totalPx && p + bytesPerPx <= data.size(); ++k) {
                    writePx(i++, data.data() + p);
                    p += bytesPerPx;
                }
            }
        }
    }
    return detail::ScaleBgraBufferToDib(w, h, bgra, requestedSize);
}
