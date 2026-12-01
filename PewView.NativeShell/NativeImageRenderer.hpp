#pragma once
#include "NativeCommon.hpp"
#include <wincodec.h>
#include <algorithm>
#include <cmath>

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
