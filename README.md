# PewView

![PewView icon](PewView.Settings/Assets/pewview.png)

**PewView** adds crisp page-one PDF thumbnails to Windows File Explorer while letting you keep your preferred PDF viewer (such as Brave, Microsoft Edge, Google Chrome, Firefox, or any custom viewer executable).

When PewView is installed, Windows Explorer renders the first page of each PDF as its thumbnail, and double-clicking a PDF forwards the file to the viewer you configured in PewView Settings.

---

## Screenshots

| PewView Settings | PewView Setup |
| :---: | :---: |
| ![PewView Settings](docs/screenshots/pewview-settings.png) | ![PewView Setup](docs/screenshots/pewview-installer.png) |

---

## Features

- **Page-one PDF thumbnails in Explorer** — Renders page 1 of `.pdf` files at the requested thumbnail size with transparent margins around the fitted page.
- **Keep your favorite viewer** — Automatically detects installed browsers (Brave, Edge, Chrome, Firefox) or lets you browse for any `.exe` to open PDFs.
- **Native Win32 COM shell extension** — No background service or tray daemon running; Explorer invokes the native C++ COM DLL only when generating thumbnails.
- **Single-file Windows installer & clean uninstaller** — Installs to `%LOCALAPPDATA%\PewView`, adds a Start Menu shortcut, registers with Windows **Installed Apps**, and includes a built-in thumbnail cache refresher.

---

## Requirements

- **Windows 10 or Windows 11 (64-bit)**
- **[.NET 8 Desktop Runtime (x64)](https://dotnet.microsoft.com/download/dotnet/8.0)** — Required by the installed Settings, Launcher, and PDF renderer apps (the installer itself is self-contained).

---

## Installation & How to Use

1. Download **`PewView-Setup.exe`** from the latest [GitHub Release](../../releases/latest).
2. Run **`PewView-Setup.exe`** and click **Install PewView**.
3. Approve the Administrator prompt so `PewView.NativeSetup.exe` can register the Explorer COM thumbnail handler in `HKLM`.
4. **PewView Settings** opens automatically after installation:
   - Pick a detected viewer (e.g. **Brave**) from the dropdown, or click **Browse** to select any PDF viewer `.exe`.
   - Click **Save settings**.
5. *(Recommended for double-click forwarding)* Open Windows **Settings > Apps > Default apps**, search for **`.pdf`**, and set **PewView PDF** as your default `.pdf` handler. Windows protects existing file associations, so this step lets PewView forward double-clicks to your chosen viewer and display that viewer's `DefaultIcon`.
6. Open a folder containing PDFs in File Explorer and switch the view to **Medium**, **Large**, or **Extra large icons**.

### Refreshing Explorer's Thumbnail Cache

If Explorer still shows old icons for previously viewed PDFs:
- Open **PewView Settings** from the Start Menu and select **PewView > Refresh thumbnails**, **or**
- Run as Administrator:
  ```powershell
  Start-Process "$env:LOCALAPPDATA\PewView\PewView.NativeSetup.exe" -ArgumentList '--refresh-thumbnails' -Verb RunAs -Wait
  ```

This restarts `explorer.exe` and clears Windows' `thumbcache_*.db` files without touching any PDFs or user files.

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

PewView combines a **native Win32 C++ COM shell extension** with **.NET 8** components for PDF rendering, configuration, and UI:

| Component | Language / Stack | Role |
| --- | --- | --- |
| `PewView.NativeShell` | C++17, Win32 COM, GDI+ | In-process COM thumbnail provider (`PewView.NativeShell.dll`) implementing `IThumbnailProvider`, `IInitializeWithFile`, `IInitializeWithStream`, and `IInitializeWithItem`. |
| `PewView.NativeSetup` | C++17, Win32 Registry & Shell APIs | Registers/unregisters the COM CLSID, `.pdf` shell extension keys, `PewView.Pdf` ProgID, and refreshes Explorer's thumbnail cache. |
| `PewView.NativeProbe` | C++17, COM | Command-line harness to test `CoCreateInstance` and `IThumbnailProvider::GetThumbnail` directly without Explorer. |
| `PewView.Diagnostics` | C# / .NET 8, `PdfiumViewer` (`pdfium.dll` x64) | Renders page 1 of a PDF to a fitted transparent PNG. Invoked by `PewView.NativeShell.dll` and usable directly from the CLI. |
| `PewView.Core` | C# / .NET 8 | Shared viewer discovery, `%LOCALAPPDATA%\PewView\settings.json` persistence, and PDF launch forwarding. |
| `PewView.Settings` | C# / WPF (.NET 8) | Desktop UI for choosing the target PDF viewer, refreshing Explorer thumbnails, and uninstalling. |
| `PewView.Launcher` | C# / WPF (.NET 8) | Registered open-command handler that forwards double-clicked PDFs to the configured viewer. |
| `PewView.Installer` | C# / WPF (.NET 8, single-file) | Self-contained `PewView-Setup.exe` bundling `PewViewPayload.zip`, Start Menu shortcut creation, and uninstaller integration. |

### Why the Shell Extension Was Rewritten in C++

The original prototype implemented the Explorer COM thumbnail provider in C# using .NET COM hosting (`comhost.dll`). Hosting a managed .NET runtime directly inside Windows Explorer / `dllhost.exe` proved fragile across shell host processes, so the COM shell extension and setup tool were rewritten in **native C++17** (`PewView.NativeShell`) with static linking. The native DLL delegates only the isolated page-one PDFium rasterization step to `PewView.Diagnostics.exe`, keeping Explorer's shell host lightweight and resilient.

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

You can test PDF rendering and native COM activation directly from an installed or staged directory:

```powershell
# Render page 1 directly via PDFium
.\PewView.Diagnostics.exe "C:\path\to\sample.pdf" ".\thumbnail-test.png"

# Test the native COM provider directly (requires PewView.NativeSetup.exe registration)
.\PewView.NativeProbe.exe "C:\path\to\sample.pdf"
```

Logs are written to `pewview-native.log` beside `PewView.NativeShell.dll`.

---

## AI Disclosure

**AI assistance was used extensively in building this project.** AI coding tools assisted with architecture design, the C# implementation, the native C++17 COM shell rewrite (`PewView.NativeShell`), the WPF installer and settings UI, debugging Windows Explorer shell integration, and authoring documentation.

---

## Current Limitations

- Supports `.pdf` files only (renders page 1).
- Ships the 64-bit `pdfium.dll` build (x64 Windows only).
- Password-protected or malformed PDFs fall back to the standard Explorer file icon.
- Windows may continue displaying cached thumbnails until Explorer is refreshed (`PewView > Refresh thumbnails`).

---

## License

PewView is licensed under the **GNU General Public License v2.0** (`GPL-2.0-only`) — the same copyleft license used by the Linux kernel. See [LICENSE](LICENSE) for the full text.

Under GPLv2, anyone may use, modify, and redistribute this software, provided they preserve copyright notices and make the full source code of any distributed modifications or derivative works available under the same GPLv2 license.

