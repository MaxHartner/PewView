# PewView

![PewView icon](assets/pewview.png)

**PewView** adds fast Windows Explorer thumbnails, InfoTip hover details, an expandable multi-app context submenu, and 13 dedicated file-type icons for **PDF**, **Plain Text** (`.txt`, `.text`, `.log`, `.nfo`, `.csv`, `.tsv`, `.ini`, `.cfg`, `.conf`, `.properties`, `.srt`, `.vtt`, `.lrc`, `.asc`, `.me`, `.diff`, `.patch`, `.jsonl`, `.ndjson`), **XML** (`.xml`, `.xsl`, `.xslt`, `.xsd`, `.plist`, `.csproj`, `.vbproj`, `.vcxproj`, `.xaml`, `.resx`), **HTML** (`.html`, `.htm`, `.xhtml`), **Code & Config** (`.sql`, `.json`, `.jsonc`, `.yaml`, `.yml`, `.toml`, `.md`, `.markdown`, `.css`, `.js`, `.mjs`, `.cjs`, plus source/script formats such as `.py`, `.c`, `.h`, `.cpp`, `.cs`, `.java`, `.go`, `.rs`, `.ts`, `.tsx`, `.jsx`, `.rb`, `.php`, `.swift`, `.kt`, `.lua`, `.scss`, `.bat`, `.cmd`, `.ps1`, `.sh`, and more), and **30+ image formats** (`.webp`, `.jxl`, `.avif`, `.heic`, `.svg`, `.png`, `.jpg`, `.qoi`, `.psd`, `.exr`, `.hdr`, `.tga`, `.tiff`, `.gif`, `.bmp`, and more) while letting you open each type in your preferred app(s).

- **PDF files**: Renders page 1 at **100% full aspect ratio** inside a crisp crimson-bordered card with a configurable **Top-Right Pill**, **Bottom-Right Pill**, or **Border Only** badge, using 2×/3× PDFium supersampling for razor-sharp thin lines.
- **Plain Text preview & Code groups**: Plain text files (for Notepad/Zed quick opens) get their own **TXT** card, app group, and icon. The TXT card samples lines from the file (content-seeded, so each file looks different), wraps long lines by words, splits long unbroken words with an ellipsis, and shows `empty` / `binary file` / `> 50 MB file` for edge cases. Source code and scripts (for a full code editor) join the **Code & config** group with a **CODE** card and icon. XML, HTML, JSON/YAML/TOML/Markdown/CSS/JS/SQL keep their own cards.
- **Custom categories (no updates needed)**: Every category — presets included — is config-driven. In **Settings > Categories** you can create categories, edit or delete any category, move file types between categories, choose the preview style (or turn previews off), pick a style color, and use a built-in icon or your own `.ico`/image file. The style color tints the card badge, the settings icon preview and the built-in Explorer file icon. Presets live in `categories.json` next to the app, and your active categories are stored in `settings.json`.
- **Backup & transfer**: In **Settings > Tools**, **Export settings...** saves all categories, colors, apps, overrides and custom icons into one JSON file. **Import settings...** restores that file on this PC or on another PC. `settings.json` is saved atomically and keeps the previous version as `settings.json.bak`.
- **Image files (grouped by category + per-extension overrides)**: Assign separate apps for **Raster/Pixel**, **Vector** (`.svg`/`.svgz`), **Web/Animated** (`.webp`/`.gif`), and **Modern/HDR** (`.jxl`/`.avif`/`.heic`/`.exr`/`.hdr`/`.dds`), plus per-extension overrides (e.g. `.psd`, `.jxl`). Native C++17 WIC handles standard formats in-process, with automatic multi-threaded `libvips` + ImageMagick fallback for modern/HDR formats.
- **Expandable Context Submenu & InfoTip**: When PewView is the default app for a file type and **2+ apps** are assigned, double-clicking launches your **Default** app and right-clicking *(Windows 11: Show more options / `Shift+Right-click`)* shows an expandable **"Open with PewView >"** submenu listing the alternative apps with their icons. Hovering shows page count (PDF), image dimensions, or line count.
- **Smart Windows Default Adoption & Anti-Loop Protection**: Fresh installs automatically inherit your existing Windows default browser, PDF reader, code editor, or image viewer (`AssocQueryStringW` + `OpenWithProgids`), with universal Windows fallbacks (`msedge.exe`, `notepad.exe`, `mspaint.exe`) and built-in guards so PewView never assigns or launches itself recursively.
- **User-Friendly Tabbed Settings UI (Slint + C++17)**: Organized into 4 tabs (**Categories**, **Previews**, **Overrides**, **Tools**) with a searchable **Visual App Picker** showing real app icons and friendly names, per-category multi-app + **`Make default`** controls, optional **Show paths** toggle, **Health Check** banner, **Backup & transfer** export/import, **Live COM Preview & InfoTip** test, non-blocking SemVer **Check for updates**, Light/Dark theme sync, and automatic restore of prior file associations on uninstall.

---

## Screenshots

![PewView Settings](docs/screenshots/pewview-settings.png)

| PDF Preview | SQL Card | XML Card | HTML Code Card | HTML Rendered Page |
| :---: | :---: | :---: | :---: | :---: |
| ![PDF Preview](docs/screenshots/pewview-pdf-preview.png) | ![SQL Card](docs/screenshots/pewview-sql-preview.png) | ![XML Card](docs/screenshots/pewview-xml-preview.png) | ![HTML Code Card](docs/screenshots/pewview-html-code-preview.png) | ![HTML Rendered Page](docs/screenshots/pewview-html-rendered-preview.png) |

---

## Features

- **Distinct PDF thumbnails** — Crimson border + `PDF` header bar keeps page 1 100% unobstructed while distinguishing PDFs from images at a glance.
- **Universal image format support** — Fast in-process WIC/QOI/TGA path for standard formats (`.png`, `.jpg`, `.bmp`, `.gif`, `.tiff`, `.qoi`, `.tga`) and `libvips` + `vips-magick` (`32 MB` cache limit, first-frame decoding) for `.webp`, `.jxl`, `.avif`, `.heic`, `.svg`, `.psd`, `.exr`, `.hdr`, `.dds`, and more.
- **Stylized text & code cards** — Accent-colored dark summary cards for **TXT** (sampled line previews with word wrapping and edge-case handling), **CODE** (source/scripts), and **SQL**, **XML**, **HTML** (with selectable **Code summary** or live **WebView2** snapshot), **JSON**, **YAML**, **TOML**, **Markdown**, **CSS**, and **JavaScript**. Custom categories can set their own color, badge text, and preview style.
- **13 dedicated file-type icons** — Ships crisp `16×16`–`256×256` per-type `.ico` files (`pewview-pdf.ico`, `pewview-txt.ico`, `pewview-code.ico`, `pewview-xml.ico`, `pewview-html.ico`, `pewview-image.ico`, `pewview-md.ico`, `pewview-json.ico`, `pewview-yaml.ico`, `pewview-toml.ico`, `pewview-css.ico`, `pewview-js.ico`, `pewview-sql.ico`) for Explorer non-preview views (preserving `.ico`/`.cur` self-icons). Built-in icons are recolored on registration to the category's **Style color**.
- **Automatic cache-refresh prompt** — Saving a changed HTML preview mode notifies Explorer (`SHChangeNotify`) and offers an immediate thumbnail cache refresh so existing folders update right away.
- **Native C++17 in-process rendering + concurrent zero-disk IPC** — `PewView.NativeShell.dll` renders **PDF** (lazy `pdfium.dll` + GDI+), **Plain Text**, **Code cards**, **XML**, **HTML Code cards**, and **WIC/QOI/TGA fast-path images** directly in-process with `0 MB` worker RAM, while `PewView.Launcher.exe` is pure Win32 C++17. Exotic image formats and WebView2 HTML snapshots use an on-demand **multi-client concurrent named-pipe worker** (`PewView.Diagnostics.exe --server`, dedicated WebView2 STA thread, exiting after 15s idle) that streams `32bppPArgb` pixels directly into a Win32 `CreateDIBSection` `HBITMAP` with zero temp files and fast-fail error propagation to avoid multi-second stalls.

---

## Performance & Storage Benchmarks

Measured on Windows x64 (`256×256` thumbnails via direct COM `IThumbnailProvider::GetThumbnail`):

| Benchmark | v1.4.0 (.NET Worker + WPF) | v2.0.0 (100% Native C++17 + Slint + libvips + Inno Setup) |
| --- | --- | --- |
| **PDF warm median (`256×256`)** | `7.95 ms` | **`6.99 ms`** *(zero-copy `FPDF_LoadCustomDocument`, 2×/3× SS)* |
| **Code & SQL cards (`JSON`, `MD`, `SQL`)** | `1.51–2.49 ms` | **`1.34–1.50 ms`** *(JSON `1.34 ms`, MD `1.47 ms`, SQL `1.50 ms`)* |
| **Fast-path Images (`PNG`, `QOI`)** | PNG `5.10 ms`, QOI `33.78 ms` | **PNG `5.86 ms`**, **QOI `9.29 ms`** *(`3.6×` faster QOI, in-process C++17)* |
| **JXL (`1600×1200` → `256×256`)** | `252.43 ms` warm (`640.29 ms` cold) | **`63.06 ms` warm (`241.38 ms` cold)** *(**4.0× faster** via `libvips`)* |
| **SVG (`200×200` → `256×256`)** | `46.42 ms` warm (`61.73 ms` cold) | **`22.65 ms` warm (`27.15 ms` cold)** *(**2.05× faster** via `libvips` + `librsvg`)* |
| **AVIF (`1600×1200` → `256×256`)** | `22.04 ms` warm (`922.79 ms` cold) | **`18.37 ms` warm (`262.28 ms` cold)** *(`3.5×` faster cold start)* |
| **WebP (`256×256`)** | `27.93 ms` warm | **`23.86 ms` warm** |
| **8-process concurrent burst (24 renders)** | Serialized pipe (`nMaxInstances = 1`) | **`785.5 ms` total** *(`0` timeouts, `PIPE_UNLIMITED_INSTANCES`)* |
| **Worker RAM** | `45.1 MB` WS / `16.7 MB` Private | **`23.0 MB` WS / `13.3 MB` Private** *(~49% less WS; `0 MB` after 15s idle)* |
| **Settings UI RAM** | WPF / .NET 8 | **`25.4–50.7 MB` WS / `6.6–17.7 MB` Private** *(native C++17 + Slint)* |
| **Installer (`PewView-Setup.exe`)** | `88.1 MiB` (`92,410,016` B) | **`27.4 MiB` (`28,734,885` B)** *(**3.2× smaller**, zero `.NET` required)* |

---

## Requirements

- **Windows 10 or Windows 11 (64-bit)** — **No `.NET` runtime required.**
- **Microsoft Edge WebView2 Runtime** — Pre-installed on Windows 11 (only needed if you switch HTML preview mode to *Rendered page*).

---

## Installation & How to Use

1. Download **`PewView-Setup.exe`** from the latest [GitHub Release](../../releases/latest).
2. Run **`PewView-Setup.exe`** and follow the Inno Setup wizard (elevated to register Explorer COM handlers in `HKLM`).
3. **PewView Settings** opens automatically with your existing Windows defaults pre-filled:
   - In **Categories**, click **`+ Add app`** on any file category to add programs with their icons and friendly names (or toggle **Show paths** / click `Browse .exe...`). Use **`Make default`** to choose which app opens on double-click; extra apps appear in Explorer's expandable **`Open with PewView >`** hover submenu. Use **`Edit`** or **`+ New category`** to change file types, preview style, style color, or icon for any category.
   - In **Previews**, customize your **PDF badge** and **HTML preview** mode.
   - In **Overrides**, send one extension (e.g. `.psd`, `.jxl`) straight to a specific app.
   - In **Tools**, use **Export settings...** / **Import settings...** to back up or move your configuration, refresh Explorer thumbnails, check for updates, or uninstall.
   - Click **Save settings**. Saving category changes registers the updated file types and icons automatically.
4. *(Recommended for double-click forwarding, custom icons & cascading menu)* Click **Set PewView as Default App...** to assign `.pdf`, `.sql`, `.json`, `.md`, `.xml`, `.html`, or image extensions to PewView.

### Backing Up & Moving Your Settings

- **PewView Settings > Tools > Export settings...** writes one JSON file with all categories, colors, apps, overrides and custom icons. Keep it as a backup or copy it to another PC.
- **PewView Settings > Tools > Import settings...** loads that file, saves it locally and registers the categories in Explorer. Viewer paths that do not exist on the new PC are skipped and filled with that PC's detected defaults.
- Active settings live in `%LOCALAPPDATA%\PewView\settings.json`. Every save writes atomically and keeps the previous file as `settings.json.bak`.

### Refreshing Explorer's Thumbnail Cache

- **PewView Settings > Tools > Refresh Explorer thumbnails**, or
- `Start-Process "$env:LOCALAPPDATA\PewView\PewView.NativeSetup.exe" -ArgumentList '--refresh-thumbnails' -Verb RunAs -Wait`

### Uninstalling

- Windows **Settings > Apps > Installed apps > PewView**, or
- **PewView Settings > Tools > Uninstall PewView**

---

## Building from Source

Requires CMake 3.21+, MinGW-w64 (`g++` C++17), Rust (`stable-x86_64-pc-windows-gnu` for Slint), Inno Setup 7 (`iscc`), and `third_party/{pdfium,vips,webview2}`.

```powershell
# Build all C++17 binaries, Slint Settings UI, and generate release\installer\PewView-Setup.exe
powershell -ExecutionPolicy Bypass -File .\build-release.ps1
```

---

## AI Disclosure

**AI assistance was used extensively in building this project.** AI coding tools assisted with architecture design, the native C++17 COM shell (`PewView.NativeShell`), the `libvips` + `WebView2` COM worker (`PewView.Diagnostics`), the Slint C++17 Settings UI (`PewView.Settings`), custom file-type icons, performance optimization & benchmarking, the Inno Setup installer, and documentation.

---

## License

PewView is licensed under the **GNU General Public License v2.0 or later** (`GPL-2.0-or-later`), keeping Linux-kernel GPLv2 copyleft compatibility alongside Slint UI (`v1.19.1`, used under Slint's GPL / Royalty-Free terms), `libvips`, `PDFium`, and `WebView2`. See [LICENSE](LICENSE) for the full text.
