# PewView

![PewView icon](PewView.Settings/Assets/pewview.png)

**PewView** adds crisp Explorer thumbnails and custom file-type icons for **PDF** and **XML** files on Windows, while letting you keep your favorite apps (such as Brave, Edge, VS Code, Notepad++, or any custom executable) for opening them.

- **PDF files**: Explorer renders page 1 of the PDF as its thumbnail.
- **XML files**: Explorer renders a stylized, syntax-highlighted summary card featuring sampled tags from the document (so you can immediately spot both that it's XML and what it contains, e.g. `<recipe>`, `<ingredient>`, `<instructions>`).
- **When previews aren't shown** (Details, List, Small Icons, or "Always show icons, never thumbnails"): Explorer displays clean, multi-resolution custom icons (`pewview-pdf.ico` and `pewview-xml.ico`) instead of generic system icons.

---

## Screenshots

| PewView Settings | XML Thumbnail Preview | PewView Setup |
| :---: | :---: | :---: |
| ![PewView Settings](docs/screenshots/pewview-settings.png) | ![XML Thumbnail Preview](docs/screenshots/pewview-xml-preview.png) | ![PewView Setup](docs/screenshots/pewview-installer.png) |

---

## Features

- **Page-one PDF thumbnails** — Renders page 1 of `.pdf` files via 64-bit PDFium at the requested Explorer thumbnail size with transparent margins around the fitted page.
- **Stylized XML thumbnails** — Renders a dark-theme code card with syntax-highlighted tag colors, deterministically sampling representative tags from the file (keeping font sizes large enough to read even at Medium icon sizes, clamping overly long tags cleanly with `…`, and showing a clean `<!-- empty -->` / `<!-- no tags -->` placeholder for empty or tagless files).
- **Custom file-type icons** — Ships crisp multi-size `.ico` files (`16×16` through `256×256`) for `.pdf` and `.xml` so files remain immediately recognizable in Details, List, and Small Icon views.
- **Keep your favorite viewers/editors** — Automatically detects installed browsers (Brave, Edge, Chrome, Firefox) for PDFs and editors/browsers (VS Code, Notepad++, Notepad, and browsers) for XML, or lets you browse for any `.exe`.
- **Native Win32 COM shell extension** — No background service or tray daemon running; Explorer invokes the native C++ COM DLL only when generating thumbnails.
- **Single-file Windows installer & clean uninstaller** — Installs to `%LOCALAPPDATA%\PewView`, adds a Start Menu shortcut, registers with Windows **Installed Apps**, and includes a built-in thumbnail cache refresher.

---

## Requirements

- **Windows 10 or Windows 11 (64-bit)**
- **[.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0)** — Required by the installed Settings, Launcher, and renderer apps (the installer itself is self-contained).

---

## Installation & How to Use

1. Download **`PewView-Setup.exe`** from the latest [GitHub Release](../../releases/latest).
2. Run **`PewView-Setup.exe`** and click **Install PewView**.
3. Approve the Administrator prompt so `PewView.NativeSetup.exe` can register the Explorer COM thumbnail handler in `HKLM`.
4. **PewView Settings** opens automatically after installation:
   - Choose your preferred **PDF viewer** (e.g. Brave) and **XML viewer / editor** (e.g. Visual Studio Code or Notepad), or click **Browse** to pick any `.exe`.
   - Click **Save settings**.
5. *(Recommended for double-click forwarding & custom icons)* Open Windows **Settings > Apps > Default apps**, and set **PewView PDF** for `.pdf` and **PewView XML** for `.xml`. Windows protects existing file associations, so this lets PewView display its custom icons in non-preview views and forward double-clicks to your configured apps.
6. Open a folder containing PDFs or XML files in File Explorer and switch between **Medium / Large / Extra large icons** (thumbnails) and **Details / List / Small icons** (custom file-type icons).

### Refreshing Explorer's Thumbnail Cache

If Explorer still shows old icons or cached thumbnails:
- Open **PewView Settings** from the Start Menu and select **PewView > Refresh thumbnails**, **or**
- Run as Administrator:
  ```powershell
  Start-Process "$env:LOCALAPPDATA\PewView\PewView.NativeSetup.exe" -ArgumentList '--refresh-thumbnails' -Verb RunAs -Wait
  ```

This restarts `explorer.exe` and clears Windows' `thumbcache_*.db` files without touching any user files.

### Uninstalling

You can uninstall PewView at any time via:
- Windows **Settings > Apps > Installed apps > PewView**, or
- **PewView Settings > PewView > Uninstall PewView**, or
- Running:
  ```powershell
  Start-Process "$env:LOCALAPPDATA\PewView\PewView-Setup.exe" -ArgumentList '--uninstall' -Verb RunAs -Wait
  ```

---

## How It Was Built

PewView combines a **native Win32 C++ COM shell extension** with **.NET 8** components for rendering, configuration, and UI:

| Component | Language / Stack | Role |
| --- | --- | --- |
| `PewView.NativeShell` | C++17, Win32 COM, GDI+ | In-process COM thumbnail provider (`PewView.NativeShell.dll`) implementing `IThumbnailProvider`, `IInitializeWithFile`, `IInitializeWithStream`, and `IInitializeWithItem`. |
| `PewView.NativeSetup` | C++17, Win32 Registry & Shell APIs | Registers/unregisters the COM CLSID, `.pdf` / `.xml` shell extension keys, `PewView.Pdf` / `PewView.Xml` ProgIDs, custom `DefaultIcon` paths, and refreshes Explorer's thumbnail cache. |
| `PewView.NativeProbe` | C++17, COM | Command-line harness to test `CoCreateInstance` and `IThumbnailProvider::GetThumbnail` directly without Explorer. |
| `PewView.Diagnostics` | C# / .NET 8, `PdfiumViewer` (`pdfium.dll` x64), GDI+ | Dispatches by extension and magic bytes to render page-1 PDF thumbnails (`PdfThumbnailRenderer`) or stylized XML previews (`XmlThumbnailRenderer`). Invoked by `PewView.NativeShell.dll` and usable directly from the CLI. |
| `PewView.Core` | C# / .NET 8 | Shared viewer discovery, `%LOCALAPPDATA%\PewView\settings.json` persistence, file-type sniffing (`ThumbnailKindDetector`), deterministic XML tag sampling (`XmlPreviewBuilder`), and file launch forwarding (`FileOpenService`). |
| `PewView.Settings` | C# / WPF (.NET 8) | Desktop UI displaying custom icons and configuring target PDF and XML apps, refreshing Explorer thumbnails, and uninstalling. |
| `PewView.Launcher` | C# / WPF (.NET 8) | Registered open-command handler that forwards double-clicked `.pdf` and `.xml` files to the configured apps. |
| `PewView.Installer` | C# / WPF (.NET 8, single-file) | Self-contained `PewView-Setup.exe` bundling `PewViewPayload.zip`, `icons/*.ico`, Start Menu shortcut creation, and uninstaller integration. |

### Why the Shell Extension Was Rewritten in C++

The original prototype implemented the Explorer COM thumbnail provider in C# using .NET COM hosting (`comhost.dll`). Hosting a managed .NET runtime directly inside Windows Explorer / `dllhost.exe` proved fragile across shell host processes, so the COM shell extension and setup tool were rewritten in **native C++17** (`PewView.NativeShell`) with static linking. The native DLL delegates isolated thumbnail rasterization to `PewView.Diagnostics.exe`, keeping Explorer's shell host lightweight and resilient.

---

## Building from Source

### Prerequisites

- Windows 10 / 11 (x64)
- [.NET 8 SDK](https://dotnet.microsoft.com/download/dotnet/8.0) (or newer .NET SDK targeting `net8.0`)
- [CMake](https://cmake.org/) 3.20+
- MinGW-w64 `g++` (C++17)

### Build, Test, and Package

```powershell
# Run unit tests
dotnet test PewView.slnx -c Release

# Build native C++ binaries, publish .NET apps, and generate release\installer\PewView-Setup.exe
powershell -ExecutionPolicy Bypass -File .\build-release.ps1
```

### Diagnostics CLI

You can test thumbnail rendering and native COM activation directly from an installed or staged directory:

```powershell
# Render a PDF or XML thumbnail directly to PNG
.\PewView.Diagnostics.exe "C:\path\to\sample.pdf" ".\pdf-thumb.png"
.\PewView.Diagnostics.exe "C:\path\to\sample.xml" ".\xml-thumb.png" --size 256

# Test the native COM provider directly (requires PewView.NativeSetup.exe registration)
.\PewView.NativeProbe.exe "C:\path\to\sample.pdf"
```

Logs are written to `pewview-native.log` beside `PewView.NativeShell.dll`.

---

## AI Disclosure

**AI assistance was used extensively in building this project.** AI coding tools assisted with architecture design, the C# implementation, the native C++17 COM shell rewrite (`PewView.NativeShell`), the XML preview renderer and custom file-type icons, the WPF installer and settings UI, debugging Windows Explorer shell integration, and authoring documentation.

---

## Current Limitations

- Supports `.pdf` and `.xml` files.
- Ships the 64-bit `pdfium.dll` build (x64 Windows only).
- Password-protected or malformed PDFs fall back to the standard Explorer file icon.
- Windows may continue displaying cached thumbnails until Explorer is refreshed (`PewView > Refresh thumbnails`).

---

## License

PewView is licensed under the **GNU General Public License v2.0** (`GPL-2.0-only`) — the same copyleft license used by the Linux kernel. See [LICENSE](LICENSE) for the full text.

Under GPLv2, anyone may use, modify, and redistribute this software, provided they preserve copyright notices and make the full source code of any distributed modifications or derivative works available under the same GPLv2 license.
