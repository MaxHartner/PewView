$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$nativeSource = Join-Path $root "PewView.NativeShell"
$nativeBuild = Join-Path $nativeSource "build"
$stage = Join-Path $root "release\payload"
$iconsStage = Join-Path $stage "icons"
$installerOutput = Join-Path $root "release\installer"

cmake -S $nativeSource -B $nativeBuild -G "MinGW Makefiles"
if ($LASTEXITCODE -ne 0) { throw "Configuring PewView.NativeShell failed." }

cmake --build $nativeBuild
if ($LASTEXITCODE -ne 0) { throw "Building PewView.NativeShell failed." }

Remove-Item $stage -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Path $stage -Force | Out-Null
New-Item -ItemType Directory -Path $iconsStage -Force | Out-Null

foreach ($project in @("PewView.Settings", "PewView.Diagnostics")) {
    dotnet publish (Join-Path $root "$project\$project.csproj") `
        -c Release -r win-x64 --self-contained false `
        -p:DebugType=none -p:DebugSymbols=false -o $stage
    if ($LASTEXITCODE -ne 0) { throw "Publishing $project failed." }
}

Copy-Item (Join-Path $nativeBuild "PewView.NativeShell.dll") $stage -Force
Copy-Item (Join-Path $nativeBuild "PewView.NativeSetup.exe") $stage -Force
Copy-Item (Join-Path $nativeBuild "PewView.Launcher.exe") $stage -Force
Copy-Item (Join-Path $root "PewView.Settings\Assets\pewview-pdf.ico") $iconsStage -Force
Copy-Item (Join-Path $root "PewView.Settings\Assets\pewview-xml.ico") $iconsStage -Force
Copy-Item (Join-Path $root "PewView.Settings\Assets\pewview-html.ico") $iconsStage -Force
Copy-Item (Join-Path $root "PewView.Settings\Assets\pewview-image.ico") $iconsStage -Force

Compress-Archive -Path (Join-Path $stage "*") `
    -DestinationPath (Join-Path $root "release\PewViewPayload.zip") -Force

dotnet publish (Join-Path $root "PewView.Installer\PewView.Installer.csproj") `
    -c Release -r win-x64 --self-contained true `
    -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true `
    -p:EnableCompressionInSingleFile=true `
    -p:DebugType=none -p:DebugSymbols=false `
    -o $installerOutput
if ($LASTEXITCODE -ne 0) { throw "Publishing the installer failed." }

Write-Host "Created $installerOutput\PewView-Setup.exe"
