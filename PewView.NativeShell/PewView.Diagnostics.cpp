#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wincodec.h>
#include <gdiplus.h>
#include <vips/vips.h>
#include "WebView2.h"
#include "NativeCommon.hpp"
#include "NativeGdiplus.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#pragma comment(lib, "shlwapi.lib")

namespace {

struct RawFrame {
    int32_t width = 0;
    int32_t height = 0;
    int32_t stride = 0;
    std::vector<uint8_t> pixels;
};

template <typename T>
struct ComPtr {
    T* ptr = nullptr;
    ComPtr() = default;
    ~ComPtr() { Reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;
    void Reset() { if (ptr) { ptr->Release(); ptr = nullptr; } }
    T** Out() { Reset(); return &ptr; }
    T* Get() const { return ptr; }
    T* operator->() const { return ptr; }
    explicit operator bool() const { return ptr != nullptr; }
};

bool WriteExact(HANDLE h, const void* data, DWORD bytes, bool overlapped = false) {
    const auto* p = static_cast<const uint8_t*>(data);
    DWORD written = 0;
    while (written < bytes) {
        DWORD chunk = 0;
        if (overlapped) {
            OVERLAPPED ov{};
            ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            BOOL ok = WriteFile(h, p + written, bytes - written, &chunk, &ov);
            if (!ok) {
                if (GetLastError() != ERROR_IO_PENDING || !GetOverlappedResult(h, &ov, &chunk, TRUE)) {
                    CloseHandle(ov.hEvent);
                    return false;
                }
            }
            CloseHandle(ov.hEvent);
        } else {
            if (!WriteFile(h, p + written, bytes - written, &chunk, nullptr)) {
                return false;
            }
        }
        if (chunk == 0) return false;
        written += chunk;
    }
    return true;
}

bool ReadExact(HANDLE h, void* data, DWORD bytes, bool overlapped = false) {
    auto* p = static_cast<uint8_t*>(data);
    DWORD read = 0;
    while (read < bytes) {
        DWORD chunk = 0;
        if (overlapped) {
            OVERLAPPED ov{};
            ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            BOOL ok = ReadFile(h, p + read, bytes - read, &chunk, &ov);
            if (!ok) {
                if (GetLastError() != ERROR_IO_PENDING || !GetOverlappedResult(h, &ov, &chunk, TRUE)) {
                    CloseHandle(ov.hEvent);
                    return false;
                }
            }
            CloseHandle(ov.hEvent);
        } else {
            if (!ReadFile(h, p + read, bytes - read, &chunk, nullptr)) {
                return false;
            }
        }
        if (chunk == 0) return false;
        read += chunk;
    }
    return true;
}

bool RenderViaLibVips(const std::wstring& filePath, int requestedSize, RawFrame& out) {
    static INIT_ONCE vipsOnce = INIT_ONCE_STATIC_INIT;
    static bool vipsReady = false;
    InitOnceExecuteOnce(&vipsOnce, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL {
        wchar_t exePath[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exePath, ARRAYSIZE(exePath));
        std::wstring dir = GetModuleDirectory(nullptr);
        if (!dir.empty()) {
            SetDllDirectoryW(dir.c_str());
        }
        std::string argv0 = WideToUtf8(exePath);
        if (VIPS_INIT(argv0.empty() ? "PewView.Diagnostics.exe" : argv0.c_str()) == 0) {
            vips_cache_set_max(0);
            vips_cache_set_max_mem(0);
            vipsReady = true;
        }
        return TRUE;
    }, nullptr, nullptr);
    if (!vipsReady) return false;

    int size = (std::max)(32, (std::min)(requestedSize, 1024));
    std::string utf8Path = WideToUtf8(filePath);
    if (utf8Path.empty()) return false;

    VipsImage* thumb = nullptr;
    if (vips_thumbnail(utf8Path.c_str(), &thumb, size,
                       "height", size,
                       "size", VIPS_SIZE_BOTH,
                       nullptr) != 0 || !thumb) {
        vips_error_clear();
        return false;
    }

    VipsImage* work = thumb;
    if (vips_image_get_interpretation(work) != VIPS_INTERPRETATION_sRGB) {
        VipsImage* srgb = nullptr;
        if (vips_colourspace(work, &srgb, VIPS_INTERPRETATION_sRGB, nullptr) == 0 && srgb) {
            g_object_unref(work);
            work = srgb;
        } else {
            vips_error_clear();
        }
    }

    if (vips_image_get_format(work) != VIPS_FORMAT_UCHAR) {
        VipsImage* uc = nullptr;
        if (vips_cast_uchar(work, &uc, nullptr) == 0 && uc) {
            g_object_unref(work);
            work = uc;
        } else {
            vips_error_clear();
        }
    }

    if (!vips_image_hasalpha(work)) {
        VipsImage* withAlpha = nullptr;
        if (vips_addalpha(work, &withAlpha, nullptr) == 0 && withAlpha) {
            g_object_unref(work);
            work = withAlpha;
        } else {
            vips_error_clear();
        }
    }

    int w = vips_image_get_width(work);
    int h = vips_image_get_height(work);
    int bands = vips_image_get_bands(work);
    size_t memSize = 0;
    void* mem = vips_image_write_to_memory(work, &memSize);
    g_object_unref(work);

    if (!mem || w <= 0 || h <= 0 || (bands != 3 && bands != 4)) {
        if (mem) g_free(mem);
        return false;
    }

    out.width = w;
    out.height = h;
    out.stride = w * 4;
    out.pixels.resize(static_cast<size_t>(out.stride) * h);

    const auto* src = static_cast<const uint8_t*>(mem);
    size_t pxCount = static_cast<size_t>(w) * h;
    if (bands == 4) {
        for (size_t i = 0; i < pxCount; ++i) {
            uint8_t r = src[i * 4 + 0];
            uint8_t g = src[i * 4 + 1];
            uint8_t b = src[i * 4 + 2];
            uint8_t a = src[i * 4 + 3];
            out.pixels[i * 4 + 0] = static_cast<uint8_t>((b * a + 127) / 255);
            out.pixels[i * 4 + 1] = static_cast<uint8_t>((g * a + 127) / 255);
            out.pixels[i * 4 + 2] = static_cast<uint8_t>((r * a + 127) / 255);
            out.pixels[i * 4 + 3] = a;
        }
    } else {
        for (size_t i = 0; i < pxCount; ++i) {
            out.pixels[i * 4 + 0] = src[i * 3 + 2];
            out.pixels[i * 4 + 1] = src[i * 3 + 1];
            out.pixels[i * 4 + 2] = src[i * 3 + 0];
            out.pixels[i * 4 + 3] = 255;
        }
    }

    g_free(mem);
    return true;
}

class WebView2Renderer {
    HWND hwnd_ = nullptr;
    ComPtr<ICoreWebView2Controller> controller_;
    ComPtr<ICoreWebView2> webview_;
    bool ready_ = false;
    bool initAttempted_ = false;

    using CreateEnvFn = HRESULT(STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*, ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
    HMODULE loaderDll_ = nullptr;
    CreateEnvFn createEnv_ = nullptr;

    template <typename TInterface, typename... Args>
    class Callback final : public TInterface {
        long refs_ = 1;
        IID iid_;
        std::function<HRESULT(Args...)> fn_;
    public:
        Callback(REFIID iid, std::function<HRESULT(Args...)> fn) : iid_(iid), fn_(std::move(fn)) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
            if (!ppv) return E_POINTER;
            if (riid == IID_IUnknown || riid == iid_) {
                *ppv = static_cast<TInterface*>(this);
                AddRef();
                return S_OK;
            }
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }
        ULONG STDMETHODCALLTYPE Release() override {
            long r = InterlockedDecrement(&refs_);
            if (!r) delete this;
            return static_cast<ULONG>(r);
        }
        HRESULT STDMETHODCALLTYPE Invoke(Args... args) override {
            return fn_(args...);
        }
    };

    static void PumpUntil(std::atomic<bool>& flag, DWORD timeoutMs) {
        DWORD start = GetTickCount();
        MSG msg{};
        while (!flag.load() && (GetTickCount() - start) < timeoutMs) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (!flag.load()) MsgWaitForMultipleObjects(0, nullptr, FALSE, 15, QS_ALLINPUT);
        }
    }

    bool EnsureInitialized() {
        if (ready_) return true;
        if (initAttempted_) return false;
        initAttempted_ = true;

        std::wstring dir = GetModuleDirectory(nullptr);
        std::wstring loaderPath = dir + L"\\WebView2Loader.dll";
        loaderDll_ = LoadLibraryW(loaderPath.c_str());
        if (!loaderDll_) loaderDll_ = LoadLibraryW(L"WebView2Loader.dll");
        if (!loaderDll_) return false;

        createEnv_ = reinterpret_cast<CreateEnvFn>(GetProcAddress(loaderDll_, "CreateCoreWebView2EnvironmentWithOptions"));
        if (!createEnv_) return false;

        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"PewViewWebViewHost";
        RegisterClassExW(&wc);
        hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW,
                                0, 0, 512, 418, nullptr, nullptr, wc.hInstance, nullptr);
        if (!hwnd_) return false;

        wchar_t localAppData[MAX_PATH]{};
        GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, ARRAYSIZE(localAppData));
        std::wstring pewDir = std::wstring(localAppData) + L"\\PewView";
        CreateDirectoryW(pewDir.c_str(), nullptr);
        std::wstring userData = pewDir + L"\\WebView2Native";
        CreateDirectoryW(userData.c_str(), nullptr);

        std::atomic<bool> done{ false };
        auto envCb = new Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler, HRESULT, ICoreWebView2Environment*>(
            IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
            [this, &done](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(hr) || !env) {
                    fprintf(stderr, "WV2 env failed hr=0x%08lx\n", static_cast<unsigned long>(hr));
                    done = true; return S_OK;
                }
                auto ctrlCb = new Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler, HRESULT, ICoreWebView2Controller*>(
                    IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
                    [this, &done](HRESULT chr, ICoreWebView2Controller* ctrl) -> HRESULT {
                        if (FAILED(chr) || !ctrl) {
                            fprintf(stderr, "WV2 ctrl failed hr=0x%08lx\n", static_cast<unsigned long>(chr));
                        }
                        if (SUCCEEDED(chr) && ctrl) {
                            ctrl->AddRef();
                            *controller_.Out() = ctrl;
                            ctrl->get_CoreWebView2(webview_.Out());
                            if (webview_) {
                                RECT bounds{ 0, 0, 512, 418 };
                                controller_->put_Bounds(bounds);
                                controller_->put_IsVisible(TRUE);
                                ComPtr<ICoreWebView2Settings> settings;
                                if (SUCCEEDED(webview_->get_Settings(settings.Out())) && settings) {
                                    settings->put_IsScriptEnabled(FALSE);
                                    settings->put_AreDefaultContextMenusEnabled(FALSE);
                                    settings->put_AreDevToolsEnabled(FALSE);
                                }
                                webview_->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
                                EventRegistrationToken tok{};
                                webview_->add_WebResourceRequested(
                                    new Callback<ICoreWebView2WebResourceRequestedEventHandler, ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs*>(
                                        IID_ICoreWebView2WebResourceRequestedEventHandler,
                                        [](ICoreWebView2* sender, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
                                            ComPtr<ICoreWebView2WebResourceRequest> req;
                                            if (SUCCEEDED(args->get_Request(req.Out())) && req) {
                                                LPWSTR uri = nullptr;
                                                if (SUCCEEDED(req->get_Uri(&uri)) && uri) {
                                                    bool allowed = (_wcsnicmp(uri, L"file://", 7) == 0) || (_wcsnicmp(uri, L"data:", 5) == 0);
                                                    CoTaskMemFree(uri);
                                                    if (!allowed) {
                                                        ComPtr<ICoreWebView2Environment> env2;
                                                        ComPtr<ICoreWebView2_2> wv2;
                                                        if (SUCCEEDED(sender->QueryInterface(IID_ICoreWebView2_2, reinterpret_cast<void**>(wv2.Out()))) && wv2
                                                            && SUCCEEDED(wv2->get_Environment(env2.Out())) && env2) {
                                                            ComPtr<ICoreWebView2WebResourceResponse> resp;
                                                            if (SUCCEEDED(env2->CreateWebResourceResponse(nullptr, 403, L"Blocked", L"", resp.Out())) && resp) {
                                                                args->put_Response(resp.Get());
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                            return S_OK;
                                        }),
                                    &tok);
                                ready_ = true;
                            }
                        }
                        done = true;
                        return S_OK;
                    });
                env->CreateCoreWebView2Controller(hwnd_, ctrlCb);
                ctrlCb->Release();
                return S_OK;
            });

        createEnv_(nullptr, userData.c_str(), nullptr, envCb);
        envCb->Release();
        PumpUntil(done, 8000);
        return ready_;
    }

    static bool DecodePngStreamToPbgra(IStream* stream, std::vector<uint8_t>& outPixels, UINT& outW, UINT& outH) {
        LARGE_INTEGER zero{};
        stream->Seek(zero, STREAM_SEEK_SET, nullptr);
        ComPtr<IWICImagingFactory> factory;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.Out()))) || !factory) return false;
        ComPtr<IWICBitmapDecoder> decoder;
        if (FAILED(factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnDemand, decoder.Out())) || !decoder) return false;
        ComPtr<IWICBitmapFrameDecode> frame;
        if (FAILED(decoder->GetFrame(0, frame.Out())) || !frame) return false;
        ComPtr<IWICFormatConverter> conv;
        if (FAILED(factory->CreateFormatConverter(conv.Out()))
            || FAILED(conv->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut))) {
            return false;
        }
        if (FAILED(conv->GetSize(&outW, &outH)) || outW == 0 || outH == 0) return false;
        outPixels.resize(static_cast<size_t>(outW) * outH * 4);
        return SUCCEEDED(conv->CopyPixels(nullptr, outW * 4, static_cast<UINT>(outPixels.size()), outPixels.data()));
    }

public:
    bool RenderHtml(const std::wstring& filePath, int requestedSize, RawFrame& out) {
        if (!EnsureInitialized() || !EnsureGdiplusInitialized()) return false;

        std::wstring uri = L"file:///";
        for (wchar_t ch : filePath) {
            uri.push_back(ch == L'\\' ? L'/' : ch);
        }

        std::atomic<bool> navDone{ false };
        EventRegistrationToken navTok{};
        webview_->add_NavigationCompleted(
            new Callback<ICoreWebView2NavigationCompletedEventHandler, ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*>(
                IID_ICoreWebView2NavigationCompletedEventHandler,
                [&navDone](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                    navDone = true;
                    return S_OK;
                }),
            &navTok);
        webview_->Navigate(uri.c_str());
        PumpUntil(navDone, 5000);
        webview_->remove_NavigationCompleted(navTok);

        ComPtr<IStream> pngStream;
        if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, pngStream.Out())) || !pngStream) return false;

        std::atomic<bool> capDone{ false };
        bool capOk = false;
        auto capCb = new Callback<ICoreWebView2CapturePreviewCompletedHandler, HRESULT>(
            IID_ICoreWebView2CapturePreviewCompletedHandler,
            [&capDone, &capOk](HRESULT hr) -> HRESULT {
                capOk = SUCCEEDED(hr);
                capDone = true;
                return S_OK;
            });
        webview_->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, pngStream.Get(), capCb);
        capCb->Release();
        PumpUntil(capDone, 4000);
        if (!capOk) return false;

        std::vector<uint8_t> shot;
        UINT shotW = 0, shotH = 0;
        if (!DecodePngStreamToPbgra(pngStream.Get(), shot, shotW, shotH)) return false;

        int size = (std::max)(32, (std::min)(requestedSize, 1024));
        out.width = size;
        out.height = size;
        out.stride = size * 4;
        out.pixels.assign(static_cast<size_t>(out.stride) * size, 0);

        Gdiplus::Bitmap canvas(size, size, out.stride, PixelFormat32bppPARGB, out.pixels.data());
        Gdiplus::Graphics g(&canvas);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        float cardW = size * 0.92f;
        float cardH = size * 0.92f;
        float cardX = (size - cardW) * 0.5f;
        float cardY = (size - cardH) * 0.5f;
        float radius = (std::max)(3.0f, size * 0.06f);
        float headerH = (std::max)(8.0f, cardH * 0.16f);

        Gdiplus::GraphicsPath cardPath;
        AddRoundedRectPath(cardPath, cardX, cardY, cardW, cardH, radius);
        {
            Gdiplus::SolidBrush whiteBrush(Gdiplus::Color(255, 255, 255, 255));
            g.FillPath(&whiteBrush, &cardPath);
        }

        {
            auto state = g.Save();
            g.SetClip(&cardPath);
            Gdiplus::SolidBrush hdrBrush(Gdiplus::Color(255, 44, 36, 68));
            g.FillRectangle(&hdrBrush, cardX, cardY, cardW, headerH);
            Gdiplus::Bitmap shotBmp(static_cast<INT>(shotW), static_cast<INT>(shotH), static_cast<INT>(shotW * 4), PixelFormat32bppPARGB, shot.data());
            g.DrawImage(&shotBmp, Gdiplus::RectF(cardX, cardY + headerH, cardW, cardH - headerH));
            g.Restore(state);
        }

        float pillH = headerH * 0.65f;
        float pillW = (std::max)(pillH * 2.2f, cardW * 0.30f);
        float pillX = cardX + cardW * 0.06f;
        float pillY = cardY + (headerH - pillH) * 0.5f;
        {
            Gdiplus::SolidBrush pillBrush(Gdiplus::Color(255, 227, 79, 38));
            FillRoundedRect(g, pillBrush, pillX, pillY, pillW, pillH, pillH * 0.30f);
        }
        if (size >= 64) {
            Gdiplus::FontFamily ff(L"Segoe UI");
            Gdiplus::Font font(&ff, (std::max)(6.0f, pillH * 0.58f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
            Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
            Gdiplus::StringFormat sf(Gdiplus::StringFormat::GenericTypographic());
            sf.SetAlignment(Gdiplus::StringAlignmentCenter);
            sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
            g.DrawString(L"HTML", 4, &font, Gdiplus::RectF(pillX, pillY, pillW, pillH), &sf, &white);
        }
        {
            Gdiplus::Pen border(Gdiplus::Color(255, 88, 76, 122), (std::max)(1.0f, size * 0.012f));
            g.DrawPath(&border, &cardPath);
        }
        return true;
    }
};

struct HtmlRenderTask {
    WebView2Renderer* wv2;
    const std::wstring* filePath;
    int size;
    RawFrame* out;
    bool ok;
    HANDLE done;
};

DWORD WINAPI StaWebViewThreadProc(LPVOID param) {
    OleInitialize(nullptr);
    auto* readyEv = static_cast<HANDLE*>(param);
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    SetEvent(*readyEv);
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_APP + 1 && msg.lParam) {
            auto* task = reinterpret_cast<HtmlRenderTask*>(msg.lParam);
            task->ok = task->wv2->RenderHtml(*task->filePath, task->size, *task->out);
            SetEvent(task->done);
        }
    }
    OleUninitialize();
    return 0;
}

bool RenderHtmlOnStaThread(WebView2Renderer& wv2, const std::wstring& filePath, int size, RawFrame& out) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    static DWORD staTid = 0;
    InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL {
        HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE th = CreateThread(nullptr, 0, StaWebViewThreadProc, &ev, 0, &staTid);
        if (th) {
            WaitForSingleObject(ev, 5000);
            CloseHandle(th);
        }
        CloseHandle(ev);
        return TRUE;
    }, nullptr, nullptr);
    if (staTid == 0) return false;
    HtmlRenderTask task{ &wv2, &filePath, size, &out, false, CreateEventW(nullptr, TRUE, FALSE, nullptr) };
    if (!task.done) return false;
    PostThreadMessageW(staTid, WM_APP + 1, 0, reinterpret_cast<LPARAM>(&task));
    WaitForSingleObject(task.done, 10000);
    CloseHandle(task.done);
    return task.ok;
}

bool RenderDispatch(const std::wstring& filePath, int size, WebView2Renderer& wv2, CRITICAL_SECTION& wv2Lock, RawFrame& out) {
    auto settings = LoadPewSettings();
    auto kind = KindFromPreview(ResolveFilePreview(settings, filePath), filePath);
    if (kind == PewFileKind::Html) {
        EnterCriticalSection(&wv2Lock);
        bool ok = RenderHtmlOnStaThread(wv2, filePath, size, out);
        LeaveCriticalSection(&wv2Lock);
        return ok;
    }
    return RenderViaLibVips(filePath, size, out);
}

struct PipeClientJob {
    HANDLE pipe;
    WebView2Renderer* wv2;
    CRITICAL_SECTION* wv2Lock;
    std::atomic<LONG>* activeJobs;
};

DWORD WINAPI HandlePipeClientThread(LPVOID param) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    auto* job = static_cast<PipeClientJob*>(param);
    int32_t reqHeader[2]{};
    if (ReadExact(job->pipe, reqHeader, sizeof(reqHeader), true) && reqHeader[1] > 0 && reqHeader[1] <= 32768) {
        std::string utf8(static_cast<size_t>(reqHeader[1]), '\0');
        if (ReadExact(job->pipe, utf8.data(), static_cast<DWORD>(utf8.size()), true)) {
            RawFrame frame;
            if (RenderDispatch(Utf8ToWide(utf8), reqHeader[0], *job->wv2, *job->wv2Lock, frame)) {
                int32_t respHeader[3] = { 0, frame.width, frame.height };
                WriteExact(job->pipe, respHeader, sizeof(respHeader), true);
                WriteExact(job->pipe, frame.pixels.data(), static_cast<DWORD>(frame.pixels.size()), true);
            } else {
                int32_t errHeader[3] = { -1, 0, 0 };
                WriteExact(job->pipe, errHeader, sizeof(errHeader), true);
            }
        }
    }
    FlushFileBuffers(job->pipe);
    DisconnectNamedPipe(job->pipe);
    CloseHandle(job->pipe);
    job->activeJobs->fetch_sub(1);
    delete job;
    CoUninitialize();
    return 0;
}

int RunPipeServer(WebView2Renderer& wv2) {
    DWORD sessionId = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &sessionId);
    std::wstring pipeName = L"\\\\.\\pipe\\PewViewRendererV1_" + std::to_wstring(sessionId);
    CRITICAL_SECTION wv2Lock{};
    InitializeCriticalSection(&wv2Lock);
    std::atomic<LONG> activeJobs{ 0 };

    for (;;) {
        HANDLE pipe = CreateNamedPipeW(
            pipeName.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES, 65536, 65536, 0, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            DeleteCriticalSection(&wv2Lock);
            return 1;
        }

        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        BOOL connected = ConnectNamedPipe(pipe, &ov);
        if (!connected) {
            DWORD err = GetLastError();
            if (err == ERROR_IO_PENDING) {
                DWORD start = GetTickCount();
                bool gotClient = false;
                while ((GetTickCount() - start) < 15000 || activeJobs.load() > 0) {
                    DWORD wait = MsgWaitForMultipleObjects(1, &ov.hEvent, FALSE, 100, QS_ALLINPUT);
                    if (wait == WAIT_OBJECT_0) { gotClient = true; break; }
                    MSG msg{};
                    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                    if (activeJobs.load() > 0) start = GetTickCount();
                }
                if (!gotClient) {
                    CancelIo(pipe);
                    CloseHandle(ov.hEvent);
                    CloseHandle(pipe);
                    DeleteCriticalSection(&wv2Lock);
                    return 0;
                }
                DWORD dummy = 0;
                connected = GetOverlappedResult(pipe, &ov, &dummy, FALSE);
            } else if (err == ERROR_PIPE_CONNECTED) {
                connected = TRUE;
            }
        }
        CloseHandle(ov.hEvent);

        if (connected) {
            activeJobs.fetch_add(1);
            auto* job = new PipeClientJob{ pipe, &wv2, &wv2Lock, &activeJobs };
            HANDLE th = CreateThread(nullptr, 0, HandlePipeClientThread, job, 0, nullptr);
            if (th) {
                CloseHandle(th);
            } else {
                HandlePipeClientThread(job);
            }
        } else {
            CloseHandle(pipe);
        }
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    OleInitialize(nullptr);
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return 1;

    bool serverMode = false;
    bool rawMode = false;
    int size = 256;
    std::wstring filePath;

    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"--server") == 0) serverMode = true;
        else if (_wcsicmp(argv[i], L"--raw") == 0) rawMode = true;
        else if (_wcsicmp(argv[i], L"--size") == 0 && i + 1 < argc) size = _wtoi(argv[++i]);
        else if (filePath.empty()) filePath = argv[i];
    }
    LocalFree(argv);

    WebView2Renderer wv2;
    int exitCode = 0;
    if (serverMode) {
        exitCode = RunPipeServer(wv2);
    } else if (rawMode && !filePath.empty()) {
        RawFrame frame;
        CRITICAL_SECTION wv2Lock{};
        InitializeCriticalSection(&wv2Lock);
        if (RenderDispatch(filePath, size, wv2, wv2Lock, frame)) {
            HANDLE stdoutHandle = GetStdHandle(STD_OUTPUT_HANDLE);
            int32_t respHeader[3] = { 0, frame.width, frame.height };
            WriteExact(stdoutHandle, respHeader, sizeof(respHeader));
            WriteExact(stdoutHandle, frame.pixels.data(), static_cast<DWORD>(frame.pixels.size()));
        } else {
            exitCode = 1;
        }
        DeleteCriticalSection(&wv2Lock);
    } else {
        exitCode = 1;
    }

    OleUninitialize();
    return exitCode;
}
