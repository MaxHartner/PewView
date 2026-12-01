#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlwapi.h>
#include <thumbcache.h>
#include <gdiplus.h>
#include <objbase.h>
#include <shobjidl.h>
#include <string>
#include <vector>
#include <cstdio>
#include <fstream>
#include <algorithm>

#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

static const CLSID CLSID_PewViewThumbnail =
{ 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x02 } };
static const IID IID_PewViewUnknown =
{ 0x00000000, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const IID IID_PewViewClassFactory =
{ 0x00000001, 0x0000, 0x0000, { 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46 } };
static const IID IID_PewViewInitializeWithFile =
{ 0xb7d14566, 0x0509, 0x4cce, { 0xa7, 0x1f, 0x0a, 0x55, 0x42, 0x33, 0xbd, 0x9b } };
static const IID IID_PewViewThumbnailProvider =
{ 0xe357fccd, 0xa995, 0x4576, { 0xb0, 0x1f, 0x23, 0x46, 0x30, 0x15, 0x4e, 0x96 } };
static const IID IID_PewViewInitializeWithStream =
{ 0xB824B49D, 0x22AC, 0x4161, { 0xAC, 0x8A, 0x99, 0x16, 0xE8, 0xFA, 0x3F, 0x7F } };
static const IID IID_PewViewInitializeWithItem =
{ 0x7f73be3f, 0xfb79, 0x493c, { 0xa6, 0xc7, 0x7e, 0xe1, 0x4e, 0x24, 0x58, 0x41 } };
static const wchar_t* const kClsidText = L"{C7C68C10-7D4D-4DF2-9E6B-6AB2A0DC7A02}";
static HMODULE g_module;
static long g_objects;
static ULONG_PTR g_gdiplusToken;
static INIT_ONCE g_gdiplusOnce = INIT_ONCE_STATIC_INIT;
static const bool kGreenProofMode = false;

static BOOL CALLBACK StartGdiplus(PINIT_ONCE, PVOID, PVOID*) {
    GdiplusStartupInput input;
    return GdiplusStartup(&g_gdiplusToken, &input, nullptr) == Ok;
}

static std::wstring ModuleDirectory() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_module, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    return path;
}

static void Log(const wchar_t* message) {
    auto path = ModuleDirectory() + L"\\pewview-native.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t line[512];
    wsprintfW(line, L"%04d-%02d-%02dT%02d:%02d:%02d %s\r\n",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, message);
    DWORD written;
    WriteFile(file, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &written, nullptr);
    CloseHandle(file);
}

class ThumbnailProvider final : public IThumbnailProvider, public IInitializeWithFile, public IInitializeWithStream, public IInitializeWithItem {
    long refs_ = 1;
    std::wstring file_;
    std::wstring temporaryFile_;
public:
    ThumbnailProvider() { InterlockedIncrement(&g_objects); Log(L"Provider constructed"); }
    ~ThumbnailProvider() {
        if (!temporaryFile_.empty()) DeleteFileW(temporaryFile_.c_str());
        InterlockedDecrement(&g_objects);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid == IID_PewViewUnknown || iid == IID_PewViewThumbnailProvider)
            *object = static_cast<IThumbnailProvider*>(this);
        else if (iid == IID_PewViewInitializeWithFile)
            *object = static_cast<IInitializeWithFile*>(this);
        else if (iid == IID_PewViewInitializeWithStream)
            *object = static_cast<IInitializeWithStream*>(this);
        else if (iid == IID_PewViewInitializeWithItem)
            *object = static_cast<IInitializeWithItem*>(this);
        else {
            wchar_t iidText[64]{};
            StringFromGUID2(iid, iidText, ARRAYSIZE(iidText));
            Log(iidText);
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        long refs = InterlockedDecrement(&refs_);
        if (!refs) delete this;
        return (ULONG)refs;
    }

    HRESULT STDMETHODCALLTYPE Initialize(LPCWSTR filePath, DWORD) override {
        if (!filePath || !*filePath) return E_INVALIDARG;
        file_ = filePath;
        Log(L"Initialize called");
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Initialize(IStream* stream, DWORD) override {
        if (!stream) return E_INVALIDARG;
        wchar_t temporaryPath[MAX_PATH];
        if (!GetTempPathW(ARRAYSIZE(temporaryPath), temporaryPath) ||
            !GetTempFileNameW(temporaryPath, L"pvw", 0, temporaryPath)) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        HANDLE file = CreateFileW(temporaryPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
            FILE_ATTRIBUTE_TEMPORARY, nullptr);
        if (file == INVALID_HANDLE_VALUE) return HRESULT_FROM_WIN32(GetLastError());
        char buffer[64 * 1024];
        HRESULT result = S_OK;
        while (true) {
            ULONG read = 0;
            result = stream->Read(buffer, sizeof(buffer), &read);
            if (FAILED(result) || read == 0) break;
            DWORD written = 0;
            if (!WriteFile(file, buffer, read, &written, nullptr) || written != read) {
                result = HRESULT_FROM_WIN32(GetLastError());
                break;
            }
        }
        CloseHandle(file);
        if (FAILED(result)) {
            DeleteFileW(temporaryPath);
            return result;
        }
        temporaryFile_ = temporaryPath;
        file_ = temporaryPath;
        Log(L"InitializeWithStream called");
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Initialize(IShellItem* item, DWORD) override {
        if (!item) return E_INVALIDARG;
        PWSTR path = nullptr;
        auto result = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
        if (FAILED(result)) return result;
        file_ = path;
        CoTaskMemFree(path);
        Log(L"InitializeWithItem called");
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetThumbnail(UINT cx, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) override {
        if (!bitmap || !alpha || file_.empty()) return E_INVALIDARG;
        *bitmap = nullptr;
        *alpha = WTSAT_ARGB;

        if (!InitOnceExecuteOnce(&g_gdiplusOnce, StartGdiplus, nullptr, nullptr)) {
            Log(L"Could not initialize GDI+");
            return E_FAIL;
        }

        if (kGreenProofMode) {
            Bitmap proof(cx, cx, PixelFormat32bppARGB);
            Graphics graphics(&proof);
            graphics.Clear(Color(255, 0, 220, 80));
            if (proof.GetHBITMAP(Color(255, 0, 220, 80), bitmap) != Ok || !*bitmap) {
                return E_FAIL;
            }
            Log(L"GetThumbnail returned green proof bitmap");
            return S_OK;
        }

        auto output = ModuleDirectory() + L"\\pewview-thumb-" +
            std::to_wstring(GetCurrentProcessId()) + L"-" +
            std::to_wstring(GetTickCount64()) + L".png";
        auto helper = ModuleDirectory() + L"\\PewView.Diagnostics.exe";
        std::wstring command = L"\"" + helper + L"\" \"" + file_ + L"\" \"" + output +
            L"\" --size " + std::to_wstring(cx);
        std::vector<wchar_t> commandBuffer(command.begin(), command.end());
        commandBuffer.push_back(L'\0');
        STARTUPINFOW startup{ sizeof(startup) };
        PROCESS_INFORMATION process{};
        BOOL launched = CreateProcessW(nullptr, commandBuffer.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, ModuleDirectory().c_str(), &startup, &process);
        if (!launched) {
            Log(L"Could not start renderer helper");
            return HRESULT_FROM_WIN32(GetLastError());
        }
        WaitForSingleObject(process.hProcess, 30000);
        DWORD exitCode = 1;
        GetExitCodeProcess(process.hProcess, &exitCode);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        if (exitCode != 0) {
            DeleteFileW(output.c_str());
            Log(L"Renderer helper failed");
            return E_FAIL;
        }

        auto* image = Image::FromFile(output.c_str(), FALSE);
        if (!image || image->GetLastStatus() != Ok) {
            DeleteFileW(output.c_str());
            delete image;
            Log(L"Could not load rendered PNG");
            return E_FAIL;
        }
        Color background(0, 0, 0, 0);
        Bitmap* bitmapImage = new Bitmap(cx, cx, PixelFormat32bppARGB);
        Graphics graphics(bitmapImage);
        graphics.Clear(background);
        graphics.DrawImage(image, 0, 0, cx, cx);
        delete image;
        DeleteFileW(output.c_str());
        HBITMAP result = nullptr;
        bitmapImage->GetHBITMAP(background, &result);
        delete bitmapImage;
        if (!result) return E_FAIL;
        *bitmap = result;
        Log(L"GetThumbnail succeeded");
        return S_OK;
    }
};

class ClassFactory final : public IClassFactory {
    long refs_ = 1;
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid == IID_PewViewUnknown || iid == IID_PewViewClassFactory) *object = this;
        else return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)InterlockedIncrement(&refs_); }
    ULONG STDMETHODCALLTYPE Release() override {
        long refs = InterlockedDecrement(&refs_);
        if (!refs) delete this;
        return (ULONG)refs;
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer, REFIID iid, void** object) override {
        if (outer) return CLASS_E_NOAGGREGATION;
        auto provider = new ThumbnailProvider();
        HRESULT result = provider->QueryInterface(iid, object);
        provider->Release();
        return result;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL lock) override {
        if (lock) InterlockedIncrement(&g_objects);
        else InterlockedDecrement(&g_objects);
        return S_OK;
    }
};

extern "C" HRESULT __declspec(dllexport) WINAPI DllGetClassObject(REFCLSID clsid, REFIID iid, void** object) {
    if (clsid != CLSID_PewViewThumbnail) return CLASS_E_CLASSNOTAVAILABLE;
    auto factory = new ClassFactory();
    HRESULT result = factory->QueryInterface(iid, object);
    factory->Release();
    return result;
}

extern "C" HRESULT __declspec(dllexport) WINAPI DllCanUnloadNow() {
    return g_objects == 0 ? S_OK : S_FALSE;
}

static HRESULT SetString(HKEY root, const std::wstring& path, const wchar_t* name, const std::wstring& value) {
    HKEY key;
    auto result = RegCreateKeyExW(root, path.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr);
    if (result != ERROR_SUCCESS) return HRESULT_FROM_WIN32(result);
    result = RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value.c_str(),
        (DWORD)((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(result);
}

extern "C" HRESULT __declspec(dllexport) WINAPI DllRegisterServer() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(g_module, path, MAX_PATH);
    auto base = std::wstring(L"Software\\Classes\\CLSID\\") + kClsidText;
    auto result = SetString(HKEY_LOCAL_MACHINE, base, nullptr, L"PewView PDF Thumbnail Provider");
    if (FAILED(result)) return result;
    result = SetString(HKEY_LOCAL_MACHINE, base + L"\\InprocServer32", nullptr, path);
    if (FAILED(result)) return result;
    return SetString(HKEY_LOCAL_MACHINE, base + L"\\InprocServer32", L"ThreadingModel", L"Both");
}

extern "C" HRESULT __declspec(dllexport) WINAPI DllUnregisterServer() {
    auto base = std::wstring(L"Software\\Classes\\CLSID\\") + kClsidText;
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, base.c_str());
    return S_OK;
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
    }
    return TRUE;
}
