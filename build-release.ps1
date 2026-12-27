$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$nativeSource = Join-Path $root "PewView.NativeShell"
$nativeBuild = Join-Path $nativeSource "build"
$settingsSource = Join-Path $root "PewView.Settings.Native"
$settingsBuild = Join-Path $settingsSource "build"
$stage = Join-Path $root "release\payload"
$iconsStage = Join-Path $stage "icons"
$x64Stage = Join-Path $stage "x64"
$installerOutput = Join-Path $root "release\installer"

$cargoBin = "$env:USERPROFILE\scoop\apps\rustup\current\.cargo\bin"
if (Test-Path $cargoBin) {
    $env:PATH = "$cargoBin;$env:PATH"
}

cmake -S $nativeSource -B $nativeBuild -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw "Configuring PewView.NativeShell failed." }
cmake --build $nativeBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "Building PewView.NativeShell failed." }

cmake -S $settingsSource -B $settingsBuild -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) { throw "Configuring PewView.Settings.Native failed." }
cmake --build $settingsBuild -j 8
if ($LASTEXITCODE -ne 0) { throw "Building PewView.Settings.Native failed." }

Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Path $stage, $iconsStage, $x64Stage, $installerOutput -Force | Out-Null

# Native binaries
Copy-Item (Join-Path $nativeBuild "PewView.NativeShell.dll") $stage -Force
Copy-Item (Join-Path $nativeBuild "PewView.NativeSetup.exe") $stage -Force
Copy-Item (Join-Path $nativeBuild "PewView.Launcher.exe") $stage -Force
Copy-Item (Join-Path $nativeBuild "PewView.Diagnostics.exe") $stage -Force
Copy-Item (Join-Path $settingsBuild "PewView.Settings.exe") $stage -Force
Copy-Item (Join-Path $settingsBuild "_deps\slint-build\slint_cpp.dll") $stage -Force

# Strip debug symbols from MinGW binaries to keep payload and installer tiny
$stripTargets = @(
    "PewView.NativeShell.dll",
    "PewView.NativeSetup.exe",
    "PewView.Launcher.exe",
    "PewView.Diagnostics.exe",
    "PewView.Settings.exe",
    "slint_cpp.dll"
)
foreach ($f in $stripTargets) {
    & strip --strip-unneeded (Join-Path $stage $f)
}

# Native third-party runtimes (PDFium, WebView2Loader, libvips)
Copy-Item (Join-Path $root "third_party\pdfium\x64\pdfium.dll") $x64Stage -Force
Copy-Item (Join-Path $root "third_party\webview2\WebView2Loader.dll") $stage -Force
Copy-Item (Join-Path $root "third_party\vips\vips-dev-8.19\bin\*.dll") $stage -Force
Copy-Item (Join-Path $root "third_party\vips\vips-dev-8.19\bin\vips-modules-8.19") (Join-Path $stage "vips-modules-8.19") -Recurse -Force

# Default category presets (edit this file to change built-in presets)
Copy-Item (Join-Path $root "assets\categories.json") $stage -Force

# Icons
Copy-Item (Join-Path $root "assets\pewview-*.ico") $iconsStage -Force

Compress-Archive -Path (Join-Path $stage "*") `
    -DestinationPath (Join-Path $root "release\PewViewPayload.zip") -Force

$iscc = Get-Command iscc -ErrorAction SilentlyContinue
if (-not $iscc) {
    $isccPath = "$env:USERPROFILE\scoop\shims\iscc.exe"
} else {
    $isccPath = $iscc.Source
}
& $isccPath (Join-Path $root "installer.iss")
if ($LASTEXITCODE -ne 0) { throw "Compiling Inno Setup installer failed." }
