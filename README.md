# PewView

![PewView icon](PewView.Settings/Assets/pewview.png)

**PewView** adds fast Windows Explorer thumbnails and custom file-type icons for **PDF**, **XML**, **HTML**, and **30+ image formats** (`.webp`, `.jxl`, `.avif`, `.heic`, `.svg`, `.png`, `.jpg`, `.qoi`, `.psd`, `.exr`, `.hdr`, `.tga`, `.tiff`, `.gif`, `.bmp`, and more) while letting you open each type in your preferred app.

- **PDF files**: Renders page 1 inside a crisp crimson-bordered document card with a `PDF` badge and `p.1` label so PDFs never look like plain images.
- **XML files**: Renders a dark slate syntax-highlighted summary card featuring sampled tags (`<recipe>`, `<ingredient>`, `<instructions>`).
- **HTML files (two selectable modes)**:
  - **Code summary card *(default)***: Ultra-fast (`~1.68 ms` warm, in-process C++17) midnight-plum card with an HTML5 crimson `HTML` badge, extracted `<title>` / `<h1>` headline, and semantic tags (`<header>`, `<main>`, `<section>`).
  - **Rendered page**: Live offscreen sandboxed **WebView2** snapshot (scripts disabled, external network requests blocked) inside an `HTML` mini-browser frame.
- **Image files**: Treats modern and classic formats alike — including `.webp`, `.jxl` (JPEG XL), `.avif`, `.heic`/`.heif`, `.svg`, `.qoi`, `.psd`, `.dds`, `.exr`, `.hdr`, `.tga`, `.tiff`, `.gif`, `.bmp`, `.png`, `.jpg`, `.ico` — with EXIF auto-orientation and a shared custom `IMG` icon when previews aren't shown.

---

## Screenshots

| PewView Settings | PDF Preview | XML Preview | HTML Code Card | HTML Rendered Page |
| :---: | :---: | :---: | :---: | :---: |
| ![PewView Settings](docs/screenshots/pewview-settings.png) | ![PDF Preview](docs/screenshots/pewview-pdf-preview.png) | ![XML Preview](docs/screenshots/pewview-xml-preview.png) | ![HTML Code Card](docs/screenshots/pewview-html-code-preview.png) | ![HTML Rendered Page](docs/screenshots/pewview-html-rendered-preview.png) |

![PewView Setup](docs/screenshots/pewview-installer.png)

---

## Features

- **Distinct PDF thumbnails** — Crimson border + `PDF` header bar keeps page 1 100% unobstructed while distinguishing PDFs from images at a glance.
- **Universal image format support** — Fast GDI+ path for standard formats (`.png`, `.jpg`, `.bmp`, `.gif`, `.tiff`) and `Magick.NET-Q8-x64` (`128 MB` memory cap, frame `[0]`-only decoding for animations/multi-layer files) for `.webp`, `.jxl`, `.avif`, `.heic`, `.svg`, `.qoi`, `.psd`, `.exr`, `.hdr`, `.dds`, `.tga`, and more.
- **Stylized XML & HTML code-card thumbnails** — Deterministically samples representative tags, decodes `<title>`/`<h1>` headlines for HTML, and handles empty/tagless/ultra-long-tag edge cases cleanly.
- **Custom file-type icons** — Ships crisp `16×16`–`256×256` `.ico` files (`pewview-pdf.ico`, `pewview-xml.ico`, `pewview-html.ico`, `pewview-image.ico`) for Explorer non-preview views (preserving `.ico`/`.cur` self-icons).
- **Automatic cache-refresh prompt** — Saving a changed HTML preview mode notifies Explorer (`SHChangeNotify`) and offers an immediate thumbnail cache refresh so existing folders update right away.
- **Native C++17 in-process rendering + zero-disk IPC** — `PewView.NativeShell.dll` renders **PDF** (lazy `pdfium.dll` + GDI+), **XML**, **HTML Code cards**, and **WIC fast-path images** (PNG/JPG/BMP/GIF/TIFF) directly in-process with zero `.NET` worker spawn (`0 MB` worker RAM), while `PewView.Launcher.exe` is pure Win32 C++17. Exotic image formats and WebView2 HTML snapshots use an on-demand named-pipe worker (`PewView.Diagnostics.exe --server`, exiting after 15s idle) that streams `32bppPArgb` pixels directly into a Win32 `CreateDIBSection` `HBITMAP` with zero temp files.

---

## Performance & Storage Benchmarks

Measured on Windows x64 (`256×256` thumbnails via direct COM `IThumbnailProvider::GetThumbnail`):

| Benchmark | v1.1.0 Baseline | v1.3.0 (C++17 In-Process + Pipe Worker) |
| --- | --- | --- |
| PDF warm median | `265.5 ms` | **`3.80 ms`** *(69.8× faster; cold `47.5 ms`, in-process C++17)* |
| XML warm median | `224.8 ms` | **`1.62 ms`** *(139× faster; in-process C++17)* |
| HTML Code card warm median | `226.3 ms` *(one-shot raw)* | **`1.68 ms`** *(135× faster; in-process C++17)* |
| HTML Rendered page (WebView2) | `2,156 ms` *(headless Edge)* | **`1,457 ms`** *(512×418 CapturePreviewAsync)* |
| Images (`1600×1200` → `256×256`) | — | **WIC C++17**: JPG `3.65 ms`, PNG `5.10 ms`; **Magick pipe**: SVG `31.4 ms`, QOI `60.7 ms`, WebP `74.0 ms`, AVIF `130.4 ms`, JXL `192.6 ms` |
| Worker RAM (warm) | `50.8 MB` WS / `20.4 MB` Private | **`0 MB`** for PDF/XML/HTML-Code/PNG/JPG *(no `.NET` spawned)*; pipe worker `0 MB` after 15s idle |
| Temp disk / log writes per run | Temp PNG + ~250 B/call log | **`0 bytes`** *(errors / `PEWVIEW_LOG=1` only)* |

---

## Requirements

- **Windows 10 or Windows 11 (64-bit)**
- **[.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0)** — Required by the installed Settings, Launcher, and renderer apps (the installer itself is self-contained).
- **Microsoft Edge WebView2 Runtime** — Pre-installed on Windows 11 (only needed if you switch HTML preview mode to *Rendered page*).

---

## Installation & How to Use

1. Download **`PewView-Setup.exe`** from the latest [GitHub Release](../../releases/latest).
2. Run **`PewView-Setup.exe`** and click **Install PewView**.
3. Approve the Administrator prompt so `PewView.NativeSetup.exe` can register the Explorer COM thumbnail handler in `HKLM`.
4. **PewView Settings** opens automatically:
   - Choose your preferred viewers/editors for **PDF**, **XML**, **HTML**, and **Images** (or click **Browse**).
   - Pick your **HTML preview** style (**Code summary card** or **Rendered page**).
   - Click **Save settings**.
5. *(Recommended for double-click forwarding & custom icons)* Set PewView as default for `.pdf`, `.xml`, `.html`/`.htm`, or image extensions in Windows **Settings > Apps > Default apps**.

### Refreshing Explorer's Thumbnail Cache

- **PewView Settings > PewView > Refresh thumbnails**, or
- `Start-Process "$env:LOCALAPPDATA\PewView\PewView.NativeSetup.exe" -ArgumentList '--refresh-thumbnails' -Verb RunAs -Wait`

### Uninstalling

- Windows **Settings > Apps > Installed apps > PewView**, or
- **PewView Settings > PewView > Uninstall PewView**, or
- `Start-Process "$env:LOCALAPPDATA\PewView\PewView-Setup.exe" -ArgumentList '--uninstall' -Verb RunAs -Wait`

---

## Building from Source

```powershell
# Run unit tests
dotnet test PewView.slnx -c Release

# Build native C++ binaries, publish .NET apps, and generate release\installer\PewView-Setup.exe
powershell -ExecutionPolicy Bypass -File .\build-release.ps1
```

---

## AI Disclosure

**AI assistance was used extensively in building this project.** AI coding tools assisted with architecture design, the C# implementation, the native C++17 COM shell rewrite (`PewView.NativeShell`), the PDF/XML/HTML/image renderers, custom file-type icons, performance optimization & benchmarking, the WPF installer and settings UI, and documentation.

---

## License

PewView is licensed under the **GNU General Public License v2.0** (`GPL-2.0-only`) — the same copyleft license used by the Linux kernel. See [LICENSE](LICENSE) for the full text.
