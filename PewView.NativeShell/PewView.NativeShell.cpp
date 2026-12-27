#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlwapi.h>
#include <thumbcache.h>
#include <objbase.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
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
static const CLSID CLSID_PewViewContextMenu =
{ 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x03 } };
static const CLSID CLSID_PewViewInfoTip =
{ 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x04 } };
static const CLSID CLSID_PewViewExplorerCommand =
{ 0xc7c68c10, 0x7d4d, 0x4df2, { 0x9e, 0x6b, 0x6a, 0xb2, 0xa0, 0xdc, 0x7a, 0x05 } };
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

static bool ReadRawBitmapFrame(HANDLE pipe, HBITMAP* bitmapOut, bool* serverReturnedErrorOut = nullptr) {
    if (serverReturnedErrorOut) *serverReturnedErrorOut = false;
    *bitmapOut = nullptr;
    int32_t header[3]{};
    if (!ReadExact(pipe, header, sizeof(header))) {
        return false;
    }

    int32_t status = header[0];
    int32_t width = header[1];
    int32_t height = header[2];
    if (status < 0) {
        if (serverReturnedErrorOut) *serverReturnedErrorOut = true;
        return false;
    }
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
        if (WaitNamedPipeW(pipeName.c_str(), 800)) {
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

    for (int attempt = 0; attempt < 80; ++attempt) {
        pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            return pipe;
        }

        DWORD cerr = GetLastError();
        if (cerr == ERROR_PIPE_BUSY) {
            if (WaitNamedPipeW(pipeName.c_str(), 400)) {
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

static bool TryRenderViaPipe(const std::wstring& filePath, UINT cx, HBITMAP* bitmapOut, bool* serverReturnedErrorOut = nullptr) {
    if (serverReturnedErrorOut) *serverReturnedErrorOut = false;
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
        && ReadRawBitmapFrame(pipe, bitmapOut, serverReturnedErrorOut);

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

    WaitForSingleObject(process.hProcess, 5000);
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
        // Explorer supplies thumbnails through IStream. The stream name carries the
        // real file name (for example "notes.txt"), so keep its extension on the
        // temporary file. Category lookup and preview detection need that extension.
        std::wstring ext = L".tmp";
        {
            STATSTG st{};
            if (SUCCEEDED(stream->Stat(&st, STATFLAG_DEFAULT))) {
                if (st.pwcsName && *st.pwcsName) {
                    const wchar_t* pe = PathFindExtensionW(st.pwcsName);
                    if (pe && pe[0] == L'.' && pe[1] != L'\0') {
                        bool valid = true;
                        size_t len = 0;
                        for (const wchar_t* p = pe + 1; *p; ++p, ++len) {
                            if (len >= 16 || !((*p >= L'a' && *p <= L'z') || (*p >= L'A' && *p <= L'Z')
                                || (*p >= L'0' && *p <= L'9') || *p == L'_' || *p == L'-')) {
                                valid = false;
                                break;
                            }
                        }
                        if (valid && len > 0) ext = pe;
                    }
                }
                if (st.pwcsName) CoTaskMemFree(st.pwcsName);
            }
        }
        wchar_t tempDir[MAX_PATH]{};
        if (!GetTempPathW(ARRAYSIZE(tempDir), tempDir)) {
            return HRESULT_FROM_WIN32(GetLastError());
        }
        static LONG tempCounter = 0;
        std::wstring temporaryPath;
        HANDLE file = INVALID_HANDLE_VALUE;
        for (int attempt = 0; attempt < 64; ++attempt) {
            wchar_t name[64]{};
            swprintf(name, ARRAYSIZE(name), L"pvw_%lu_%ld%ls",
                static_cast<unsigned long>(GetCurrentProcessId()),
                static_cast<long>(InterlockedIncrement(&tempCounter)), ext.c_str());
            temporaryPath = std::wstring(tempDir) + name;
            file = CreateFileW(temporaryPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (file != INVALID_HANDLE_VALUE) break;
            if (GetLastError() != ERROR_FILE_EXISTS) return HRESULT_FROM_WIN32(GetLastError());
        }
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
            DeleteFileW(temporaryPath.c_str());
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

        PewSettings settings = LoadPewSettingsCached();
        const PewCategory* category = nullptr;
        std::wstring preview = ResolveFilePreview(settings, file_, &category);
        if (preview == L"none") return E_FAIL;
        PewFileKind kind = KindFromPreview(preview, file_);

        detail::CardStyleOverride styleOverride;
        uint32_t categoryAccent = 0;
        if (category && ParseHexColor(category->color, categoryAccent)) {
            categoryAccent &= 0xFFFFFFu;
            // Explicit styles use the category color and badge. "auto" keeps the
            // per-format theme, except for generic code/text cards whose built-in
            // theme matches the category itself (so the color choice still applies).
            bool explicitStyle = category->preview != L"auto";
            bool autoGenericCard = category->preview == L"auto"
                && (kind == PewFileKind::GenericCode || kind == PewFileKind::PlainText);
            if ((explicitStyle || autoGenericCard) && preview != L"image" && preview != L"pdf") {
                styleOverride.active = true;
                styleOverride.accentRgb = categoryAccent;
                if (explicitStyle) {
                    styleOverride.badge = category->badge;
                    styleOverride.glyph = category->glyph;
                }
            }
        } else {
            categoryAccent = 0xDC2626u;
        }
        auto accentGdiColor = [&]() {
            return Gdiplus::Color(255, static_cast<BYTE>((categoryAccent >> 16) & 0xFF),
                static_cast<BYTE>((categoryAccent >> 8) & 0xFF), static_cast<BYTE>(categoryAccent & 0xFF));
        };

        if (kind == PewFileKind::Pdf) {
            std::wstring badge = (category && !category->badge.empty()) ? category->badge : L"PDF";
            *bitmap = RenderPdfThumbnailNative(g_module, file_, static_cast<int>(cx), settings.pdfBadgeStyle,
                category ? accentGdiColor() : Gdiplus::Color(255, 220, 38, 38), badge);
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 PDFium", false);
                return S_OK;
            }
        } else if (kind == PewFileKind::Xml) {
            *bitmap = RenderXmlThumbnailNative(file_, static_cast<int>(cx), &styleOverride);
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 XML", false);
                return S_OK;
            }
        } else if (kind == PewFileKind::Html) {
            if (!settings.htmlRenderedMode) {
                *bitmap = RenderHtmlCodeThumbnailNative(file_, static_cast<int>(cx), &styleOverride);
                if (*bitmap) {
                    LogMessage(L"GetThumbnail succeeded via native C++17 HTML CodeCard", false);
                    return S_OK;
                }
            }
        } else if (kind == PewFileKind::Json || kind == PewFileKind::Yaml || kind == PewFileKind::Toml
                   || kind == PewFileKind::Markdown || kind == PewFileKind::Css || kind == PewFileKind::JavaScript
                   || kind == PewFileKind::Sql || kind == PewFileKind::GenericCode || kind == PewFileKind::PlainText) {
            *bitmap = RenderGenericCodeThumbnailNative(file_, kind, static_cast<int>(cx), &styleOverride);
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 CodeCard", false);
                return S_OK;
            }
        } else if (kind == PewFileKind::ImageFast) {
            *bitmap = RenderImageWicNative(file_, static_cast<int>(cx));
            if (*bitmap) {
                LogMessage(L"GetThumbnail succeeded via native C++17 WIC", false);
                return S_OK;
            }
        } else if (kind == PewFileKind::ImageMagick) {
            auto ext = GetFileExtensionLower(file_);
            if (ext == L".qoi") {
                *bitmap = RenderQoiNative(file_, static_cast<int>(cx));
                if (*bitmap) {
                    LogMessage(L"GetThumbnail succeeded via native C++17 QOI", false);
                    return S_OK;
                }
            } else if (ext == L".tga") {
                *bitmap = RenderTgaNative(file_, static_cast<int>(cx));
                if (*bitmap) {
                    LogMessage(L"GetThumbnail succeeded via native C++17 TGA", false);
                    return S_OK;
                }
            } else if (ext == L".webp" || ext == L".avif" || ext == L".heic" || ext == L".heif") {
                *bitmap = RenderImageWicNative(file_, static_cast<int>(cx));
                if (*bitmap) {
                    LogMessage(L"GetThumbnail succeeded via native C++17 WIC codec", false);
                    return S_OK;
                }
            }
        }

        bool serverErr = false;
        if (TryRenderViaPipe(file_, cx, bitmap, &serverErr)) {
            LogMessage(L"GetThumbnail succeeded via pipe", false);
            return S_OK;
        }
        if (serverErr) {
            return E_FAIL;
        }

        HRESULT hr = RenderViaRawProcess(file_, cx, bitmap);
        if (SUCCEEDED(hr)) {
            LogMessage(L"GetThumbnail succeeded via raw fallback", false);
        }
        return hr;
    }
};

class ContextMenuProvider final : public IShellExtInit, public IContextMenu {
    long refs_ = 1;
    std::vector<std::wstring> files_;
    std::vector<std::wstring> altViewers_;
    std::vector<HBITMAP> menuBitmaps_;

    static std::wstring ExeDisplayName(const std::wstring& exePath) {
        return FriendlyExeDisplayName(exePath);
    }

    HBITMAP CreateSmallIconBitmap(const std::wstring& exePath) {
        if (exePath.empty()) return nullptr;
        SHFILEINFOW sfi{};
        if (!SHGetFileInfoW(exePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON) || !sfi.hIcon) {
            return nullptr;
        }
        int cx = (std::max)(16, GetSystemMetrics(SM_CXSMICON));
        int cy = (std::max)(16, GetSystemMetrics(SM_CYSMICON));
        EnsureGdiplusInitialized();
        void* bits = nullptr;
        HBITMAP dib = CreateTopDownDib(cx, cy, &bits);
        if (dib && bits) {
            Gdiplus::Bitmap canvas(cx, cy, cx * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&canvas);
            g.Clear(Gdiplus::Color(0, 0, 0, 0));
            g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
            Gdiplus::Bitmap iconBmp(sfi.hIcon);
            g.DrawImage(&iconBmp, 0, 0, cx, cy);
            menuBitmaps_.push_back(dib);
        }
        DestroyIcon(sfi.hIcon);
        return dib;
    }

public:
    ContextMenuProvider() { InterlockedIncrement(&g_objects); }
    ~ContextMenuProvider() {
        for (HBITMAP b : menuBitmaps_) {
            if (b) DeleteObject(b);
        }
        InterlockedDecrement(&g_objects);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid == IID_PewViewUnknown || iid == IID_IShellExtInit)
            *object = static_cast<IShellExtInit*>(this);
        else if (iid == IID_IContextMenu)
            *object = static_cast<IContextMenu*>(this);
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

    HRESULT STDMETHODCALLTYPE Initialize(PCIDLIST_ABSOLUTE, IDataObject* dataObject, HKEY) override {
        files_.clear();
        altViewers_.clear();
        if (!dataObject) return E_INVALIDARG;

        FORMATETC fmt{ CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM stg{};
        if (FAILED(dataObject->GetData(&fmt, &stg))) return E_INVALIDARG;

        HDROP hdrop = static_cast<HDROP>(GlobalLock(stg.hGlobal));
        if (hdrop) {
            UINT count = DragQueryFileW(hdrop, 0xFFFFFFFF, nullptr, 0);
            for (UINT i = 0; i < count && i < 64; ++i) {
                wchar_t path[MAX_PATH * 2]{};
                if (DragQueryFileW(hdrop, i, path, ARRAYSIZE(path)) > 0) {
                    files_.emplace_back(path);
                }
            }
            GlobalUnlock(stg.hGlobal);
        }
        ReleaseStgMedium(&stg);
        return files_.empty() ? E_FAIL : S_OK;
    }

    HRESULT STDMETHODCALLTYPE QueryContextMenu(HMENU hmenu, UINT indexMenu, UINT idCmdFirst, UINT idCmdLast, UINT uFlags) override {
        if ((uFlags & CMF_DEFAULTONLY) || files_.empty()) {
            return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);
        }

        PewSettings settings = LoadPewSettingsCached();
        auto allViewers = ResolveAllViewers(settings, files_[0]);
        // Only show when 2+ apps are assigned (index 0 handles double-click; rest appear on hover)
        if (allViewers.size() < 2) {
            return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);
        }

        altViewers_.assign(allViewers.begin() + 1, allViewers.end());
        HMENU sub = CreatePopupMenu();
        if (!sub) return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);

        UINT added = 0;
        for (size_t i = 0; i < altViewers_.size() && (idCmdFirst + added) <= idCmdLast; ++i) {
            std::wstring label = ExeDisplayName(altViewers_[i]);
            MENUITEMINFOW subMii{ sizeof(subMii) };
            subMii.fMask = MIIM_STRING | MIIM_ID;
            subMii.wID = idCmdFirst + added;
            subMii.dwTypeData = const_cast<wchar_t*>(label.c_str());
            if (HBITMAP icon = CreateSmallIconBitmap(altViewers_[i])) {
                subMii.fMask |= MIIM_BITMAP;
                subMii.hbmpItem = icon;
            }
            InsertMenuItemW(sub, added, TRUE, &subMii);
            ++added;
        }

        if (added == 0 || (idCmdFirst + added) > idCmdLast) {
            DestroyMenu(sub);
            altViewers_.clear();
            return MAKE_HRESULT(SEVERITY_SUCCESS, 0, 0);
        }

        std::wstring menuTitle = files_.size() > 1
            ? (L"Open " + std::to_wstring(files_.size()) + L" files with PewView")
            : L"Open with PewView";

        MENUITEMINFOW mii{ sizeof(mii) };
        mii.fMask = MIIM_SUBMENU | MIIM_STRING | MIIM_ID;
        mii.wID = idCmdFirst + added;
        mii.hSubMenu = sub;
        mii.dwTypeData = const_cast<wchar_t*>(menuTitle.c_str());
        if (HBITMAP rootIcon = CreateSmallIconBitmap(ModuleDirectory() + L"\\PewView.Launcher.exe")) {
            mii.fMask |= MIIM_BITMAP;
            mii.hbmpItem = rootIcon;
        }
        InsertMenuItemW(hmenu, indexMenu, TRUE, &mii);

        return MAKE_HRESULT(SEVERITY_SUCCESS, 0, added + 1);
    }

    HRESULT STDMETHODCALLTYPE InvokeCommand(CMINVOKECOMMANDINFO* info) override {
        if (!info || !IS_INTRESOURCE(info->lpVerb)) return E_INVALIDARG;
        UINT idx = LOWORD(info->lpVerb);
        if (idx >= altViewers_.size() || files_.empty()) return E_INVALIDARG;

        std::wstring cmd = L"\"" + altViewers_[idx] + L"\"";
        for (const auto& f : files_) {
            cmd += L" \"" + f + L"\"";
        }
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return S_OK;
        }
        return E_FAIL;
    }

    HRESULT STDMETHODCALLTYPE GetCommandString(UINT_PTR idCmd, UINT uType, UINT*, CHAR* pszName, UINT cchMax) override {
        if (uType == GCS_HELPTEXTW && pszName && cchMax > 0 && idCmd < altViewers_.size()) {
            std::wstring help = L"Open with " + ExeDisplayName(altViewers_[idCmd]);
            wcsncpy_s(reinterpret_cast<wchar_t*>(pszName), cchMax, help.c_str(), _TRUNCATE);
            return S_OK;
        }
        return E_NOTIMPL;
    }
};

class InfoTipProvider final : public IPersistFile, public IQueryInfo {
    long refs_ = 1;
    std::wstring file_;

public:
    InfoTipProvider() { InterlockedIncrement(&g_objects); }
    ~InfoTipProvider() { InterlockedDecrement(&g_objects); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** object) override {
        if (!object) return E_POINTER;
        *object = nullptr;
        if (iid == IID_PewViewUnknown || iid == IID_IPersistFile || iid == IID_IPersist)
            *object = static_cast<IPersistFile*>(this);
        else if (iid == IID_IQueryInfo)
            *object = static_cast<IQueryInfo*>(this);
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

    HRESULT STDMETHODCALLTYPE GetClassID(CLSID* pClassID) override {
        if (!pClassID) return E_POINTER;
        *pClassID = CLSID_PewViewInfoTip;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsDirty() override { return S_FALSE; }
    HRESULT STDMETHODCALLTYPE Load(LPCOLESTR pszFileName, DWORD) override {
        if (!pszFileName) return E_INVALIDARG;
        file_ = pszFileName;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Save(LPCOLESTR, BOOL) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SaveCompleted(LPCOLESTR) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetCurFile(LPOLESTR*) override { return E_NOTIMPL; }

    HRESULT STDMETHODCALLTYPE GetInfoFlags(DWORD* pdwFlags) override {
        if (pdwFlags) *pdwFlags = 0;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE GetInfoTip(DWORD, PWSTR* ppwszTip) override {
        if (!ppwszTip || file_.empty()) return E_INVALIDARG;
        *ppwszTip = nullptr;

        std::wstring tip;
        PewSettings settings = LoadPewSettingsCached();
        std::wstring preview = ResolveFilePreview(settings, file_, nullptr);
        if (preview == L"none") return E_FAIL;
        PewFileKind kind = KindFromPreview(preview, file_);
        if (kind == PewFileKind::Pdf) {
            WIN32_FILE_ATTRIBUTE_DATA attr{};
            bool parseOk = GetFileAttributesExW(file_.c_str(), GetFileExInfoStandard, &attr)
                && attr.nFileSizeHigh == 0 && attr.nFileSizeLow <= 50u * 1024u * 1024u;
            int pages = parseOk ? GetPdfPageCountNative(g_module, file_) : 0;
            tip = pages > 0
                ? (L"PDF Document \u2022 " + std::to_wstring(pages) + (pages == 1 ? L" page" : L" pages"))
                : L"PDF Document";
        } else if (kind == PewFileKind::ImageFast || kind == PewFileKind::ImageMagick) {
            UINT w = 0, h = 0;
            std::wstring ext = GetFileExtensionLower(file_);
            bool gotDims = (ext == L".qoi") ? GetQoiDimensionsNative(file_, w, h)
                : ((ext == L".tga") ? GetTgaDimensionsNative(file_, w, h)
                : GetImageDimensionsWicNative(file_, w, h));
            if (!ext.empty() && ext[0] == L'.') ext = ext.substr(1);
            for (auto& c : ext) c = static_cast<wchar_t>(towupper(c));
            if (gotDims) {
                tip = ext + L" Image \u2022 " + std::to_wstring(w) + L"\u00D7" + std::to_wstring(h);
            } else {
                tip = ext + L" Image";
            }
        } else if (IsCodeFileKind(kind)) {
            bool truncated = false;
            int lines = CountFileLinesFast(file_, &truncated);
            std::wstring ext = GetFileExtensionLower(file_);
            if (!ext.empty() && ext[0] == L'.') ext = ext.substr(1);
            for (auto& c : ext) c = static_cast<wchar_t>(towupper(c));
            if (lines > 0) {
                tip = ext + L" \u2022 " + std::to_wstring(lines) + L" lines";
            } else if (truncated) {
                tip = ext + L" (>1 MB)";
            } else {
                tip = ext;
            }
        }

        if (tip.empty()) return E_FAIL;
        size_t bytes = (tip.size() + 1) * sizeof(wchar_t);
        PWSTR mem = static_cast<PWSTR>(CoTaskMemAlloc(bytes));
        if (!mem) return E_OUTOFMEMORY;
        std::memcpy(mem, tip.c_str(), bytes);
        *ppwszTip = mem;
        return S_OK;
    }
};

static PWSTR AllocCoTaskStr(const std::wstring& s) {
    size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    PWSTR p = static_cast<PWSTR>(CoTaskMemAlloc(bytes));
    if (p) std::memcpy(p, s.c_str(), bytes);
    return p;
}

static std::vector<std::wstring> ExtractPathsFromShellItemArray(IShellItemArray* psiItemArray) {
    std::vector<std::wstring> files;
    if (!psiItemArray) return files;
    DWORD count = 0;
    if (FAILED(psiItemArray->GetCount(&count)) || count == 0) return files;
    for (DWORD i = 0; i < count && i < 64; ++i) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(psiItemArray->GetItemAt(i, &item)) && item) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                files.emplace_back(path);
                CoTaskMemFree(path);
            }
            item->Release();
        }
    }
    return files;
}

class ExplorerCommandSubItem final : public IExplorerCommand {
    long refs_ = 1;
    std::wstring exePath_;
    std::wstring label_;
    bool isDefault_ = false;
public:
    ExplorerCommandSubItem(std::wstring exePath, std::wstring label, bool isDefault)
        : exePath_(std::move(exePath)), label_(std::move(label)), isDefault_(isDefault) {
        InterlockedIncrement(&g_objects);
    }
    ~ExplorerCommandSubItem() { InterlockedDecrement(&g_objects); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** obj) override {
        static const IID kIidExplorerCmd = { 0xa08ce4d0, 0xfa25, 0x44ab, { 0xb5, 0x7c, 0xc7, 0xb1, 0xc3, 0x23, 0xe0, 0xb9 } };
        if (!obj) return E_POINTER;
        *obj = nullptr;
        if (iid == IID_PewViewUnknown || iid == kIidExplorerCmd) {
            *obj = static_cast<IExplorerCommand*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        long r = InterlockedDecrement(&refs_);
        if (!r) delete this;
        return static_cast<ULONG>(r);
    }

    HRESULT STDMETHODCALLTYPE GetTitle(IShellItemArray*, LPWSTR* ppszName) override {
        if (!ppszName) return E_POINTER;
        *ppszName = AllocCoTaskStr(isDefault_ ? (label_ + L" (Default)") : label_);
        return *ppszName ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetIcon(IShellItemArray*, LPWSTR* ppszIcon) override {
        if (!ppszIcon) return E_POINTER;
        *ppszIcon = AllocCoTaskStr(exePath_ + L",0");
        return *ppszIcon ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetToolTip(IShellItemArray*, LPWSTR* ppszInfotip) override {
        if (ppszInfotip) *ppszInfotip = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetCanonicalName(GUID* pguidCommandName) override {
        if (pguidCommandName) *pguidCommandName = CLSID_PewViewExplorerCommand;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetState(IShellItemArray*, BOOL, EXPCMDSTATE* pCmdState) override {
        if (!pCmdState) return E_POINTER;
        *pCmdState = ECS_ENABLED;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke(IShellItemArray* psiItemArray, IBindCtx*) override {
        auto files = ExtractPathsFromShellItemArray(psiItemArray);
        if (files.empty()) return E_FAIL;
        std::wstring cmd = L"\"" + exePath_ + L"\"";
        for (const auto& f : files) cmd += L" \"" + f + L"\"";
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');
        STARTUPINFOW si{ sizeof(si) };
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return S_OK;
        }
        return E_FAIL;
    }
    HRESULT STDMETHODCALLTYPE GetFlags(EXPCMDFLAGS* pFlags) override {
        if (!pFlags) return E_POINTER;
        *pFlags = ECF_DEFAULT;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumSubCommands(IEnumExplorerCommand** ppEnum) override {
        if (ppEnum) *ppEnum = nullptr;
        return E_NOTIMPL;
    }
};

class ExplorerCommandEnumerator final : public IEnumExplorerCommand {
    long refs_ = 1;
    std::vector<IExplorerCommand*> items_;
    size_t idx_ = 0;
public:
    explicit ExplorerCommandEnumerator(std::vector<IExplorerCommand*> items) : items_(std::move(items)) {
        InterlockedIncrement(&g_objects);
    }
    ~ExplorerCommandEnumerator() {
        for (auto* it : items_) it->Release();
        InterlockedDecrement(&g_objects);
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** obj) override {
        static const IID kIidEnumCmd = { 0xa88826f8, 0x186f, 0x4987, { 0xa1, 0x2a, 0x33, 0xa7, 0x9e, 0xf2, 0xbb, 0x3b } };
        if (!obj) return E_POINTER;
        *obj = nullptr;
        if (iid == IID_PewViewUnknown || iid == kIidEnumCmd) {
            *obj = static_cast<IEnumExplorerCommand*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        long r = InterlockedDecrement(&refs_);
        if (!r) delete this;
        return static_cast<ULONG>(r);
    }

    HRESULT STDMETHODCALLTYPE Next(ULONG celt, IExplorerCommand** pUICommand, ULONG* pceltFetched) override {
        ULONG fetched = 0;
        while (fetched < celt && idx_ < items_.size()) {
            pUICommand[fetched] = items_[idx_];
            pUICommand[fetched]->AddRef();
            ++fetched;
            ++idx_;
        }
        if (pceltFetched) *pceltFetched = fetched;
        return (fetched == celt) ? S_OK : S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE Skip(ULONG celt) override {
        idx_ = (std::min)(items_.size(), idx_ + static_cast<size_t>(celt));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Reset() override { idx_ = 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE Clone(IEnumExplorerCommand** ppenum) override {
        if (!ppenum) return E_POINTER;
        for (auto* it : items_) it->AddRef();
        auto* c = new ExplorerCommandEnumerator(items_);
        c->idx_ = idx_;
        *ppenum = c;
        return S_OK;
    }
};

class ExplorerCommandRoot final : public IExplorerCommand {
    long refs_ = 1;
    std::vector<std::wstring> lastViewers_;

    static std::wstring FriendlyName(const std::wstring& exePath) {
        const wchar_t* n = PathFindFileNameW(exePath.c_str());
        std::wstring s = n ? n : exePath;
        auto dot = s.rfind(L'.');
        if (dot != std::wstring::npos) s = s.substr(0, dot);
        return s;
    }

public:
    ExplorerCommandRoot() { InterlockedIncrement(&g_objects); }
    ~ExplorerCommandRoot() { InterlockedDecrement(&g_objects); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** obj) override {
        static const IID kIidExplorerCmd = { 0xa08ce4d0, 0xfa25, 0x44ab, { 0xb5, 0x7c, 0xc7, 0xb1, 0xc3, 0x23, 0xe0, 0xb9 } };
        if (!obj) return E_POINTER;
        *obj = nullptr;
        if (iid == IID_PewViewUnknown || iid == kIidExplorerCmd) {
            *obj = static_cast<IExplorerCommand*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
    ULONG STDMETHODCALLTYPE Release() override {
        long r = InterlockedDecrement(&refs_);
        if (!r) delete this;
        return static_cast<ULONG>(r);
    }

    HRESULT STDMETHODCALLTYPE GetTitle(IShellItemArray* psiItemArray, LPWSTR* ppszName) override {
        if (!ppszName) return E_POINTER;
        DWORD count = 0;
        if (psiItemArray) psiItemArray->GetCount(&count);
        std::wstring title = (count > 1)
            ? (L"Open " + std::to_wstring(count) + L" files with PewView")
            : L"Open with PewView";
        *ppszName = AllocCoTaskStr(title);
        return *ppszName ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetIcon(IShellItemArray*, LPWSTR* ppszIcon) override {
        if (!ppszIcon) return E_POINTER;
        std::wstring icon = ModuleDirectory() + L"\\PewView.Launcher.exe,0";
        *ppszIcon = AllocCoTaskStr(icon);
        return *ppszIcon ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE GetToolTip(IShellItemArray*, LPWSTR* ppszInfotip) override {
        if (ppszInfotip) *ppszInfotip = nullptr;
        return E_NOTIMPL;
    }
    HRESULT STDMETHODCALLTYPE GetCanonicalName(GUID* pguidCommandName) override {
        if (pguidCommandName) *pguidCommandName = CLSID_PewViewExplorerCommand;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetState(IShellItemArray* psiItemArray, BOOL, EXPCMDSTATE* pCmdState) override {
        if (!pCmdState) return E_POINTER;
        auto files = ExtractPathsFromShellItemArray(psiItemArray);
        if (files.empty()) {
            *pCmdState = ECS_HIDDEN;
            return S_OK;
        }
        PewSettings settings = LoadPewSettingsCached();
        lastViewers_ = ResolveAllViewers(settings, files[0]);
        *pCmdState = (lastViewers_.size() >= 2) ? ECS_ENABLED : ECS_HIDDEN;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke(IShellItemArray*, IBindCtx*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFlags(EXPCMDFLAGS* pFlags) override {
        if (!pFlags) return E_POINTER;
        *pFlags = ECF_HASSUBCOMMANDS;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE EnumSubCommands(IEnumExplorerCommand** ppEnum) override {
        if (!ppEnum) return E_POINTER;
        if (lastViewers_.size() < 2) {
            *ppEnum = nullptr;
            return E_FAIL;
        }
        std::vector<IExplorerCommand*> items;
        for (size_t i = 1; i < lastViewers_.size(); ++i) {
            items.push_back(new ExplorerCommandSubItem(lastViewers_[i], FriendlyExeDisplayName(lastViewers_[i]), false));
        }
        *ppEnum = new ExplorerCommandEnumerator(std::move(items));
        return S_OK;
    }
};

enum class PewClassKind { Thumbnail, ContextMenu, InfoTip, ExplorerCommand };

class ClassFactory final : public IClassFactory {
    long refs_ = 1;
    PewClassKind kind_;
public:
    explicit ClassFactory(PewClassKind kind) : kind_(kind) {}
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
        if (kind_ == PewClassKind::ContextMenu) {
            auto* obj = new ContextMenuProvider();
            HRESULT hr = obj->QueryInterface(iid, object);
            obj->Release();
            return hr;
        }
        if (kind_ == PewClassKind::InfoTip) {
            auto* obj = new InfoTipProvider();
            HRESULT hr = obj->QueryInterface(iid, object);
            obj->Release();
            return hr;
        }
        if (kind_ == PewClassKind::ExplorerCommand) {
            auto* obj = new ExplorerCommandRoot();
            HRESULT hr = obj->QueryInterface(iid, object);
            obj->Release();
            return hr;
        }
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
    PewClassKind kind;
    if (clsid == CLSID_PewViewThumbnail) kind = PewClassKind::Thumbnail;
    else if (clsid == CLSID_PewViewContextMenu) kind = PewClassKind::ContextMenu;
    else if (clsid == CLSID_PewViewInfoTip) kind = PewClassKind::InfoTip;
    else if (clsid == CLSID_PewViewExplorerCommand) kind = PewClassKind::ExplorerCommand;
    else return CLASS_E_CLASSNOTAVAILABLE;

    auto factory = new ClassFactory(kind);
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
