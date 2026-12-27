#requires -Version 5.1
# Builds the PCVR executable (Windows x64, OpenXR + Vulkan) from this checkout.
# Requires Visual Studio 2022 (C++ x64), the Vulkan SDK and a Khronos x64
# OpenXR SDK build (headers + openxr_loader.lib/.dll).
[CmdletBinding()]
param(
    [string]$BuildDirectory = 'build/pcvr',
    [string]$OpenXrRoot,
    [string]$OpenXrLoaderLib,
    [string]$OpenXrLoaderDll,
    [string]$Configuration = 'Release',
    # 0 = Ninja default. Shared build machines should pass e.g. -Jobs 4.
    [int]$Jobs = 0,
    # Optional prepared sherpa-onnx Windows runtime (defaults to local/neural-voice-dependencies).
    [string]$VoiceRoot,
    # Developer builds only (never packaged): honour --developer-maps / HPVR_DEVELOPER_MAPS=1.
    [switch]$DeveloperMaps,
    # Bench builds only (needs -DeveloperMaps): draw along the headset path.
    [switch]$BenchQuestDraw
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repo = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$gradle = Get-Content -LiteralPath (Join-Path $repo 'android/app/build.gradle') -Raw
if ($gradle -notmatch "versionName '([0-9.]+)'") { throw 'versionName not found in android/app/build.gradle.' }
$version = $Matches[1]

# Khronos OpenXR SDK 1.1.58 for Windows x64: either the released SDK package (include, x64/lib, x64/bin)
# or a build tree of OpenXR-SDK-Source (src/loader/Release).
if (-not $OpenXrRoot) { $OpenXrRoot = if ($env:HPVR_OPENXR_ROOT) { $env:HPVR_OPENXR_ROOT } else { Join-Path $repo 'local/openxr-1.1.58' } }
if (-not (Test-Path -LiteralPath $OpenXrRoot -PathType Container)) {
    throw "The Khronos OpenXR SDK was not found: $OpenXrRoot. Pass -OpenXrRoot or set HPVR_OPENXR_ROOT (docs/PCVR-BUILD.md)."
}
$loaderFolders = if (Test-Path -LiteralPath (Join-Path $OpenXrRoot 'x64/lib/openxr_loader.lib')) { @('x64/lib', 'x64/bin') } else { @('src/loader/Release', 'src/loader/Release') }
if (-not $OpenXrLoaderLib) { $OpenXrLoaderLib = Join-Path $OpenXrRoot "$($loaderFolders[0])/openxr_loader.lib" }
if (-not $OpenXrLoaderDll) { $OpenXrLoaderDll = Join-Path $OpenXrRoot "$($loaderFolders[1])/openxr_loader.dll" }

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'Visual Studio 2022 with C++ x64 tools was not found.' }
$vcvars = Join-Path $vs 'VC/Auxiliary/Build/vcvars64.bat'
$ninjaDir = Join-Path $vs 'Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja'
if (-not $env:VULKAN_SDK) {
    $sdk = Get-ChildItem 'C:/VulkanSDK' -Directory -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
    if (-not $sdk) { throw 'Vulkan SDK was not found (set VULKAN_SDK).' }
    $env:VULKAN_SDK = $sdk.FullName
}
# An absolute -BuildDirectory (e.g. D:/builds/pcvr) is used as is.
$build = if ([IO.Path]::IsPathRooted($BuildDirectory)) { $BuildDirectory } else { Join-Path $repo $BuildDirectory }
$source = Join-Path $repo 'pcvr'
$configure = "cmake -S `"$source`" -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=$Configuration " +
    "-DHPVR_PCVR_VERSION=$version -DHPVR_OPENXR_ROOT=`"$OpenXrRoot`" " +
    "-DHPVR_OPENXR_LOADER_LIB=`"$OpenXrLoaderLib`" -DHPVR_OPENXR_LOADER_DLL=`"$OpenXrLoaderDll`""
if ($VoiceRoot) { $configure += " -DHPVR_SHERPA_HOST_ROOT=`"$VoiceRoot`"" }
# Always pass the value, so a reused build directory never keeps a stale developer setting.
$configure += " -DHPVR_DEVELOPER_MAPS=$(if ($DeveloperMaps) { 'ON' } else { 'OFF' })"
$configure += " -DHPVR_BENCH_QUEST_DRAW=$(if ($BenchQuestDraw) { 'ON' } else { 'OFF' })"
$installer = Split-Path $vswhere
New-Item -ItemType Directory -Force -Path $build | Out-Null
$script = Join-Path $build 'build-pcvr.cmd'
@(
    '@echo off',
    "set `"PATH=$installer;%PATH%`"",
    "call `"$vcvars`" >nul || exit /b 1",
    "set `"PATH=$ninjaDir;%PATH%`"",
    "$configure || exit /b 1",
    "cmake --build `"$build`"$(if ($Jobs -gt 0) { " --parallel $Jobs" }) || exit /b 1"
) | Set-Content -LiteralPath $script -Encoding ASCII
# vcvars may print harmless stderr noise; keep it out of PowerShell error handling.
cmd /c "`"$script`" 2>&1"
if ($LASTEXITCODE -ne 0) { throw "PCVR build failed ($LASTEXITCODE)." }
Write-Host "PCVR_BUILD=PASS version=$version exe=$(Join-Path $build 'HarryPotterVR.exe')"
