#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <string>

inline std::wstring GetModuleDirectory(HMODULE module) {
    wchar_t path[MAX_PATH]{};
    DWORD len = GetModuleFileNameW(module, path, ARRAYSIZE(path));
    if (len == 0 || len >= ARRAYSIZE(path)) {
        return {};
    }
    std::wstring s(path, len);
    auto slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : s.substr(0, slash);
}

inline bool EnsureGdiplusInitialized() {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    static bool initialized = false;
    InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL {
        ULONG_PTR token = 0;
        Gdiplus::GdiplusStartupInput input;
        initialized = (Gdiplus::GdiplusStartup(&token, &input, nullptr) == Gdiplus::Ok);
        return TRUE;
    }, nullptr, nullptr);
    return initialized;
}

inline void AddRoundedRectPath(Gdiplus::GraphicsPath& path, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL radius) {
    Gdiplus::REAL d = (std::min)(radius * 2.0f, (std::min)(w, h));
    if (d <= 0.5f) {
        path.AddRectangle(Gdiplus::RectF(x, y, w, h));
        return;
    }
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

inline void FillRoundedRect(Gdiplus::Graphics& g, const Gdiplus::Brush& brush, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL radius) {
    Gdiplus::GraphicsPath path;
    AddRoundedRectPath(path, x, y, w, h, radius);
    g.FillPath(&brush, &path);
}

inline void DrawRoundedRect(Gdiplus::Graphics& g, const Gdiplus::Pen& pen, Gdiplus::REAL x, Gdiplus::REAL y, Gdiplus::REAL w, Gdiplus::REAL h, Gdiplus::REAL radius) {
    Gdiplus::GraphicsPath path;
    AddRoundedRectPath(path, x, y, w, h, radius);
    g.DrawPath(&pen, &path);
}
