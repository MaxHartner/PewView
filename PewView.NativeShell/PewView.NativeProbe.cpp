#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <thumbcache.h>
#include <objbase.h>
#include <iostream>

static const CLSID clsid =
{ 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x02 } };
static const IID initializeWithFile =
{ 0xb7d14566, 0x0509, 0x4cce, { 0xa7, 0x1f, 0x0a, 0x55, 0x42, 0x33, 0xbd, 0x9b } };
static const IID thumbnailProvider =
{ 0xe357fccd, 0xa995, 0x4576, { 0xb0, 0x1f, 0x23, 0x46, 0x30, 0x15, 0x4e, 0x96 } };

struct IFileInit : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Initialize(LPCWSTR, DWORD) = 0;
};

int main() {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc != 2) {
        std::wcerr << L"Usage: PewView.NativeProbe.exe <pdf>\n";
        return 2;
    }
    std::wcerr << L"CoInitialize\n";
    HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(result)) return 1;
    IFileInit* initializer = nullptr;
    std::wcerr << L"CoCreateInstance\n";
    result = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER, initializeWithFile,
        reinterpret_cast<void**>(&initializer));
    std::wcerr << L"CoCreate result 0x" << std::hex << result << L"\n";
    if (SUCCEEDED(result)) {
        result = initializer->Initialize(argv[1], 0);
        IThumbnailProvider* provider = nullptr;
        if (SUCCEEDED(result)) {
            result = initializer->QueryInterface(thumbnailProvider,
                reinterpret_cast<void**>(&provider));
        }
        if (SUCCEEDED(result)) {
            HBITMAP bitmap = nullptr;
            WTS_ALPHATYPE alpha{};
            result = provider->GetThumbnail(256, &bitmap, &alpha);
            if (SUCCEEDED(result) && bitmap) {
                BITMAP info{};
                GetObjectW(bitmap, sizeof(info), &info);
                std::wcout << L"Thumbnail OK: " << info.bmWidth << L"x" << info.bmHeight
                    << L", alpha=" << static_cast<int>(alpha) << L"\n";
                DeleteObject(bitmap);
            }
            provider->Release();
        }
        initializer->Release();
    }
    CoUninitialize();
    if (FAILED(result)) {
        std::wcerr << L"COM probe failed: 0x" << std::hex << result << L"\n";
        return 1;
    }
    LocalFree(argv);
    return 0;
}
