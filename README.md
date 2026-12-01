# PewView

![PewView icon](PewView.Settings/Assets/pewview.png)

**PewView** adds fast Windows Explorer thumbnails and custom file-type icons for **PDF**, **XML**, and **HTML** files while letting you open each type in your preferred viewer or editor (Brave, Edge, Chrome, Firefox, VS Code, Notepad++, Notepad, or any custom executable).

- **PDF files**: Renders page 1 of the PDF as its thumbnail.
- **XML files**: Renders a stylized, syntax-highlighted summary card featuring sampled tags from the document (`<recipe>`, `<ingredient>`, `<instructions>`) so you can tell both that it's XML and what it contains at a glance.
- **HTML files (two selectable modes)**:
  - **Code summary card *(default)***: Ultra-fast (~4 ms warm) midnight-plum card with an HTML5 crimson `HTML` badge, extracted `<title>` / `<h1>` headline, and key semantic tags (`<header>`, `<main>`, `<section>`).
  - **Rendered page**: Live offscreen **WebView2** snapshot (scripts disabled, external network requests blocked) inside a distinct `HTML` mini-browser frame.
- **When previews aren't shown** (Details, List, Small Icons, or "Always show icons, never thumbnails"): Explorer displays custom multi-resolution icons (`pewview-pdf.ico`, `pewview-xml.ico`, `pewview-html.ico`) instead of generic system icons.

---

## Screenshots

| PewView Settings | XML Preview | HTML Code Card | HTML Rendered Page |
| :---: | :---: | :---: | :---: |
| ![PewView Settings](docs/screenshots/pewview-settings.png) | ![XML Thumbnail Preview](docs/screenshots/pewview-xml-preview.png) | ![HTML Code Card](docs/screenshots/pewview-html-code-preview.png) | ![HTML Rendered Page](docs/screenshots/pewview-html-rendered-preview.png) |

![PewView Setup](docs/screenshots/pewview-installer.png)

---

## Features

- **Page-one PDF thumbnails** — Renders page 1 of `.pdf` files via 64-bit PDFium at the requested Explorer thumbnail size with transparent margins.
- **Stylized XML & HTML code-card thumbnails** — Deterministically samples representative tags (preferring semantic HTML landmarks and readable tag lengths), decodes `<title>`/`<h1>` headlines for HTML, handles empty/tagless files with `<!-- empty -->` / `<!-- no tags -->`, and clamps ultra-long tags cleanly with `…`.
- **Optional live HTML page rendering** — Uses the built-in Windows Evergreen WebView2 runtime in a sandboxed offline mode (scripts off, external HTTP/HTTPS blocked), falling back to the HTML code card automatically if a file is empty or WebView2 is unavailable.
- **Custom file-type icons** — Ships crisp `16×16` through `256×256` `.ico` files for `.pdf`, `.xml`, and `.html`/`.htm`.
- **High-speed zero-disk IPC** — `PewView.NativeShell.dll` connects to an on-demand named-pipe renderer (`PewView.Diagnostics.exe --server`, auto-exiting after 20s idle) and streams raw premultiplied BGRA pixels directly into a Win32 `CreateDIBSection` `HBITMAP` without writing temporary PNG files or debug logs on happy paths.

---

## Performance & Storage Benchmarks

Measured on Windows x64 (`256×256` thumbnails, 8 iterations per test via direct COM `IThumbnailProvider::GetThumbnail`):

| Metric | Before (v1.1.0: one-shot + temp PNG) | After (v1.2.0: named-pipe + raw BGRA DIB) | Improvement |
| --- | --- | --- | --- |
| PDF warm median | `265.5 ms` | `67.1 ms` | **4.0× faster** |
| PDF cold | `439.7 ms` | `274.4 ms` | **1.6× faster** |
| XML warm median | `224.8 ms` | `3.37 ms` | **66.7× faster** |
| XML cold | `294.5 ms` | `47.6 ms` | **6.2× faster** |
| HTML Code card warm median | `226.3 ms` *(one-shot raw)* | `3.91 ms` | **57.9× faster** |
| HTML Rendered page (WebView2) | `2,156 ms` *(headless Edge)* | `1,268 ms` | **1.7× faster** |
| Temp disk writes / log spam | Temp PNG + ~250 B/call log | **0 bytes** *(errors/debug only)* | **100% eliminated** |
| Installed payload (`release\payload`) | `33.1 MB` *(duplicate `pdfium.dll` + PDBs)* | `19.7 MB` *(includes WebView2 + 3 ICOs)* | **-40.3% smaller** |
| Installer (`PewView-Setup.exe`) | `82.8 MB` | `76.4 MB` | **-6.4 MB smaller** |

*Why Code Summary is the HTML default*: At Explorer's Medium icon size (`96×96`), `Code summary` stays sharp, readable, and ~324× faster than live browser capture (`3.91 ms` vs `1,268 ms`), while `Rendered page` remains one click away in PewView Settings.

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
4. **PewView Settings** opens automatically after installation:
   - Choose your preferred **PDF viewer**, **XML viewer / editor**, and **HTML viewer / editor** (or click **Browse** to pick any `.exe`).
   - Pick your preferred **HTML preview** style (**Code summary card** or **Rendered page**).
   - Click **Save settings**.
5. *(Recommended for double-click forwarding & custom icons)* Open Windows **Settings > Apps > Default apps**, and set **PewView PDF** for `.pdf`, **PewView XML** for `.xml`, and **PewView HTML** for `.html` / `.htm`.
6. Open a folder containing PDF, XML, or HTML files in File Explorer and switch between **Medium / Large / Extra large icons** (thumbnails) and **Details / List / Small icons** (custom file-type icons).

### Refreshing Explorer's Thumbnail Cache

If Explorer still shows old icons or cached thumbnails:
- Open **PewView Settings** from the Start Menu and select **PewView > Refresh thumbnails**, **or**
- Run as Administrator:
  ```powershell
  Start-Process "$env:LOCALAPPDATA\PewView\PewView.NativeSetup.exe" -ArgumentList '--refresh-thumbnails' -Verb RunAs -Wait
  ```

### Uninstalling

- Windows **Settings > Apps > Installed apps > PewView**, or
- **PewView Settings > PewView > Uninstall PewView**, or
- `Start-Process "$env:LOCALAPPDATA\PewView\PewView-Setup.exe" -ArgumentList '--uninstall' -Verb RunAs -Wait`

---

## How It Was Built

| Component | Language / Stack | Role |
| --- | --- | --- |
| `PewView.NativeShell` | C++17, Win32 COM, Named Pipes, GDI `CreateDIBSection` | In-process COM thumbnail provider (`PewView.NativeShell.dll`) implementing `IThumbnailProvider`, `IInitializeWithFile`, `IInitializeWithStream`, and `IInitializeWithItem`. |
| `PewView.NativeSetup` | C++17, Win32 Registry & Shell APIs | Registers/unregisters the COM CLSID, `.pdf` / `.xml` / `.html` / `.htm` shell extension keys, ProgIDs, custom `DefaultIcon` paths, and refreshes Explorer's thumbnail cache. |
| `PewView.NativeProbe` | C++17, COM | Command-line harness to test `CoCreateInstance` and `IThumbnailProvider::GetThumbnail` directly without Explorer. |
| `PewView.Diagnostics` | C# / .NET 8, `PdfiumViewer`, `Microsoft.Web.WebView2`, GDI+ | Runs as an on-demand named-pipe server (`--server`, 20s idle exit) or CLI tool (`--raw` / PNG output) to render PDF, XML, and HTML thumbnails. |
| `PewView.Core` | C# / .NET 8 | Shared viewer discovery, `settings.json` persistence, magic-byte file sniffing (`ThumbnailKindDetector`), XML/HTML tag sampling (`XmlPreviewBuilder`, `HtmlPreviewBuilder`), and file open forwarding (`FileOpenService`). |
| `PewView.Settings` | C# / WPF (.NET 8) | Desktop UI displaying custom icons and configuring target PDF/XML/HTML apps and HTML preview mode. |
| `PewView.Launcher` | C# / WPF (.NET 8) | Registered open-command handler forwarding double-clicked files to the configured apps. |
| `PewView.Installer` | C# / WPF (.NET 8, single-file) | Self-contained `PewView-Setup.exe` bundling `PewViewPayload.zip`, `icons/*.ico`, Start Menu shortcut creation, and uninstaller integration. |

### Why the Shell Extension Was Rewritten in C++

The original prototype implemented the Explorer COM thumbnail provider in C# using .NET COM hosting (`comhost.dll`). Hosting a managed .NET runtime directly inside Windows Explorer / `dllhost.exe` proved fragile across shell host processes, so the COM shell extension and setup tool were rewritten in **native C++17** (`PewView.NativeShell`) with static linking. The native DLL delegates thumbnail rendering over a local named pipe to an on-demand `PewView.Diagnostics.exe` worker and receives raw premultiplied BGRA frames straight into a Win32 DIB.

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

**AI assistance was used extensively in building this project.** AI coding tools assisted with architecture design, the C# implementation, the native C++17 COM shell rewrite (`PewView.NativeShell`), the XML & HTML preview renderers, custom file-type icons, performance optimization & benchmarking, the WPF installer and settings UI, and documentation.

---

## License

PewView is licensed under the **GNU General Public License v2.0** (`GPL-2.0-only`) — the same copyleft license used by the Linux kernel. See [LICENSE](LICENSE) for the full text.
