#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlwapi.h>
#include <thumbcache.h>
#include <objbase.h>
#include <shobjidl.h>
#include <cstdint>
#include <string>
#include <vector>

#include "NativeCommon.hpp"
#include "NativePdfRenderer.hpp"
#include "NativeCodeCardRenderer.hpp"
#include "NativeImageRenderer.hpp"

#pragma comment(lib, "shlwapi.lib")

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
static CRITICAL_SECTION g_spawnLock;
static INIT_ONCE g_spawnLockOnce = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK InitSpawnLock(PINIT_ONCE, PVOID, PVOID*) {
    InitializeCriticalSection(&g_spawnLock);
    return TRUE;
}

static std::wstring ModuleDirectory() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    PathRemoveFileSpecW(path);
    return path;
}

static bool IsVerboseLoggingEnabled() {
    wchar_t value[8]{};
    return GetEnvironmentVariableW(L"PEWVIEW_LOG", value, ARRAYSIZE(value)) > 0 && value[0] == L'1';
}

static void LogMessage(const wchar_t* message, bool isError) {
    if (!isError && !IsVerboseLoggingEnabled()) {
        return;
    }

    auto path = ModuleDirectory() + L"\\pewview-native.log";
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return;

    LARGE_INTEGER fileSize{};
    if (GetFileSizeEx(file, &fileSize) && fileSize.QuadPart > 64 * 1024) {
        CloseHandle(file);
        file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return;
    }

    SYSTEMTIME now;
    GetLocalTime(&now);
    wchar_t line[512];
    wsprintfW(line, L"%04d-%02d-%02dT%02d:%02d:%02d %s\r\n",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, message);
    DWORD written = 0;
    WriteFile(file, line, (DWORD)(wcslen(line) * sizeof(wchar_t)), &written, nullptr);
    CloseHandle(file);
}

static bool ReadExact(HANDLE handle, void* buffer, DWORD totalBytes) {
    auto* dest = static_cast<uint8_t*>(buffer);
    DWORD offset = 0;
    while (offset < totalBytes) {
        DWORD read = 0;
        if (!ReadFile(handle, dest + offset, totalBytes - offset, &read, nullptr) || read == 0) {
            return false;
        }
        offset += read;
    }
    return true;
}

static bool WriteExact(HANDLE handle, const void* buffer, DWORD totalBytes) {
    const auto* src = static_cast<const uint8_t*>(buffer);
    DWORD offset = 0;
    while (offset < totalBytes) {
        DWORD written = 0;
        if (!WriteFile(handle, src + offset, totalBytes - offset, &written, nullptr) || written == 0) {
            return false;
        }
        offset += written;
    }
    return true;
}

static bool ReadRawBitmapFrame(HANDLE pipe, HBITMAP* bitmapOut) {
    *bitmapOut = nullptr;
    int32_t header[3]{};
    if (!ReadExact(pipe, header, sizeof(header))) {
        return false;
    }

    int32_t status = header[0];
    int32_t width = header[1];
    int32_t height = header[2];
    if (status != 0 || width <= 0 || width > 1024 || height <= 0 || height > 1024) {
        return false;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height; // Top-down DIB matching GDI+ 32bppPArgb
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        return false;
    }

    DWORD pixelBytes = static_cast<DWORD>(width) * static_cast<DWORD>(height) * 4u;
    if (!ReadExact(pipe, bits, pixelBytes)) {
        DeleteObject(dib);
        return false;
    }

    *bitmapOut = dib;
    return true;
}

static std::wstring BuildPipeName() {
    DWORD sessionId = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    return L"\\\\.\\pipe\\PewViewRendererV1_" + std::to_wstring(sessionId);
}

static HANDLE TryConnectOrStartServer(const std::wstring& pipeName) {
    HANDLE pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe != INVALID_HANDLE_VALUE) {
        return pipe;
    }

    DWORD err = GetLastError();
    if (err == ERROR_PIPE_BUSY) {
        if (WaitNamedPipeW(pipeName.c_str(), 2000)) {
            return CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        }
        return INVALID_HANDLE_VALUE;
    }

    if (err != ERROR_FILE_NOT_FOUND) {
        return INVALID_HANDLE_VALUE;
    }

    InitOnceExecuteOnce(&g_spawnLockOnce, InitSpawnLock, nullptr, nullptr);
    EnterCriticalSection(&g_spawnLock);

    // Another thread may have started the server while we waited on the lock.
    pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe != INVALID_HANDLE_VALUE) {
        LeaveCriticalSection(&g_spawnLock);
        return pipe;
    }

    auto dir = ModuleDirectory();
    auto helper = dir + L"\\PewView.Diagnostics.exe";
    std::wstring command = L"\"" + helper + L"\" --server";
    std::vector<wchar_t> cmdBuf(command.begin(), command.end());
    cmdBuf.push_back(L'\0');

    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    BOOL launched = CreateProcessW(
        nullptr,
        cmdBuf.data(),
        nullptr,
        nullptr,
        FALSE,
        CREATE_NO_WINDOW,
        nullptr,
        dir.c_str(),
        &si,
        &pi);

    if (launched) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        LogMessage(L"CreateProcessW --server failed", true);
    }

    LeaveCriticalSection(&g_spawnLock);
    if (!launched) {
        return INVALID_HANDLE_VALUE;
    }

    for (int attempt = 0; attempt < 150; ++attempt) {
        pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            return pipe;
        }

        DWORD cerr = GetLastError();
        if (cerr == ERROR_PIPE_BUSY) {
            if (WaitNamedPipeW(pipeName.c_str(), 500)) {
                pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
                if (pipe != INVALID_HANDLE_VALUE) return pipe;
            }
        } else if (cerr != ERROR_FILE_NOT_FOUND) {
            return INVALID_HANDLE_VALUE;
        }
        Sleep(10);
    }

    LogMessage(L"Timed out connecting to pipe server", true);
    return INVALID_HANDLE_VALUE;
}

static bool TryRenderViaPipe(const std::wstring& filePath, UINT cx, HBITMAP* bitmapOut) {
    wchar_t disabled[8]{};
    if (GetEnvironmentVariableW(L"PEWVIEW_DISABLE_PIPE", disabled, ARRAYSIZE(disabled)) > 0 && disabled[0] == L'1') {
        return false;
    }

    auto pipeName = BuildPipeName();
    HANDLE pipe = TryConnectOrStartServer(pipeName);
    if (pipe == INVALID_HANDLE_VALUE) {
        return false;
    }

    auto utf8Path = WideToUtf8(filePath);
    if (utf8Path.empty() || utf8Path.size() > 32768) {
        CloseHandle(pipe);
        return false;
    }

    int32_t reqHeader[2] = { static_cast<int32_t>(cx), static_cast<int32_t>(utf8Path.size()) };
    bool ok = WriteExact(pipe, reqHeader, sizeof(reqHeader))
        && WriteExact(pipe, utf8Path.data(), static_cast<DWORD>(utf8Path.size()))
        && ReadRawBitmapFrame(pipe, bitmapOut);

    CloseHandle(pipe);
    return ok;
}

static HRESULT RenderViaRawProcess(const std::wstring& filePath, UINT cx, HBITMAP* bitmapOut) {
    SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        return HRESULT_FROM_WIN32(GetLastError());
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    auto dir = ModuleDirectory();
    auto helper = dir + L"\\PewView.Diagnostics.exe";
    std::wstring command = L"\"" + helper + L"\" \"" + filePath + L"\" --raw --size " + std::to_wstring(cx);
    std::vector<wchar_t> commandBuffer(command.begin(), command.end());
    commandBuffer.push_back(L'\0');

    STARTUPINFOW startup{ sizeof(startup) };
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = writePipe;
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    startup.hStdInput = INVALID_HANDLE_VALUE;

    PROCESS_INFORMATION process{};
    BOOL launched = CreateProcessW(nullptr, commandBuffer.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, dir.c_str(), &startup, &process);
    CloseHandle(writePipe);

    if (!launched) {
        DWORD err = GetLastError();
        CloseHandle(readPipe);
        LogMessage(L"Could not start renderer helper", true);
        return HRESULT_FROM_WIN32(err);
    }

    bool frameOk = ReadRawBitmapFrame(readPipe, bitmapOut);
    CloseHandle(readPipe);

    WaitForSingleObject(process.hProcess, 15000);
    DWORD exitCode = 1;
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);

    if (!frameOk || exitCode != 0 || !*bitmapOut) {
        if (*bitmapOut) {
            DeleteObject(*bitmapOut);
            *bitmapOut = nullptr;
        }
        LogMessage(L"Renderer helper failed", true);
        return E_FAIL;
    }

    return S_OK;
}

class ThumbnailProvider final : public IThumbnailProvider, public IInitializeWithFile, public IInitializeWithStream, public IInitializeWithItem {
    long refs_ = 1;
    std::wstring file_;
    std::wstring temporaryFile_;
public:
    ThumbnailProvider() { InterlockedIncrement(&g_objects); LogMessage(L"Provider constructed", false); }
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
        else
            return E_NOINTERFACE;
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
        LogMessage(L"Initialize called", false);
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
        LogMessage(L"InitializeWithStream called", false);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE Initialize(IShellItem* item, DWORD) override {
        if (!item) return E_INVALIDARG;
        PWSTR path = nullptr;
        auto result = item->GetDisplayName(SIGDN_FILESYSPATH, &path);
        if (FAILED(result)) return result;
        file_ = path;
        CoTaskMemFree(path);
        LogMessage(L"InitializeWithItem called", false);
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetThumbnail(UINT cx, HBITMAP* bitmap, WTS_ALPHATYPE* alpha) override {
        if (!bitmap || !alpha || file_.empty()) return E_INVALIDARG;
        *bitmap = nullptr;
        *alpha = WTSAT_ARGB;

        PewFileKind kind = DetectFileKind(file_);
        if (kind == PewFileKind::Pdf) {
            *bitmap = RenderPdfThumbnailNative(g_module, file_, static_cast<int>(cx));
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 PDFium", false);
                return S_OK;
            }
        } else if (kind == PewFileKind::Xml) {
            *bitmap = RenderXmlThumbnailNative(file_, static_cast<int>(cx));
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 XML", false);
                return S_OK;
            }
        } else if (kind == PewFileKind::Html) {
            PewSettings settings = LoadPewSettings();
            if (!settings.htmlRenderedMode) {
                *bitmap = RenderHtmlCodeThumbnailNative(file_, static_cast<int>(cx));
                if (*bitmap) {
                    LogMessage(L"GetThumbnail succeeded via native C++17 HTML CodeCard", false);
                    return S_OK;
                }
            }
        } else if (kind == PewFileKind::ImageFast) {
            *bitmap = RenderImageWicNative(file_, static_cast<int>(cx));
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 WIC", false);
                return S_OK;
            }
        }

        if (TryRenderViaPipe(file_, cx, bitmap)) {
            LogMessage(L"GetThumbnail succeeded via pipe", false);
            return S_OK;
        }

        HRESULT hr = RenderViaRawProcess(file_, cx, bitmap);
        if (SUCCEEDED(hr)) {
            LogMessage(L"GetThumbnail succeeded via raw fallback", false);
        }
        return hr;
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
    auto result = SetString(HKEY_LOCAL_MACHINE, base, nullptr, L"PewView Thumbnail Provider");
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
