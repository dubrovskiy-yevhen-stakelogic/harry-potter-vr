#requires -Version 5.1
# Creates the player release: one folder and one ZIP with the Quest APK, the PC VR
# build and the shared installer. Inputs are the outputs of BUILD-QUEST-RELEASE.ps1,
# BUILD-PCVR.ps1 and the Release host tools, all built from this checkout.
# Explicit allowlist only: no game data, no keys.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$ApkPath,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$HostBuildDirectory = 'build',
    [string]$PcvrBuildDirectory = 'build/pcvr',
    # Khronos OpenXR SDK license text (default: next to the SDK the PC VR build used).
    [string]$OpenXrLicense,
    # Folder with the x64 Visual C++ runtime DLLs (default: the installed Visual Studio).
    [string]$VcRedistDirectory,
    # Folder with the licensed voice model (default: local/neural-voice-dependencies/assets/hpvr-voice).
    [string]$VoiceAssetRoot,
    # The APK and the output must be inside this folder (default: artifacts in this checkout).
    [string]$ArtifactsRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$hpvrRepository = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..')).TrimEnd('\', '/')
$hpvrArtifacts = if ($ArtifactsRoot) { [IO.Path]::GetFullPath($ArtifactsRoot).TrimEnd('\', '/') } else { Join-Path $hpvrRepository 'artifacts' }

function Resolve-PlayerPath([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) { throw 'Empty paths are not accepted.' }
    if (-not [IO.Path]::IsPathRooted($Path)) { $Path = Join-Path $hpvrRepository $Path }
    return [IO.Path]::GetFullPath($Path).TrimEnd('\', '/')
}
function Test-PlayerWithin([string]$Child, [string]$Root) {
    return $Child.StartsWith($Root.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)
}
function Assert-PlayerNoLinks([string]$Path) {
    $current = $Path
    while (-not [string]::IsNullOrWhiteSpace($current)) {
        if (Test-Path -LiteralPath $current) {
            if (((Get-Item -LiteralPath $current -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Refusing symbolic link/junction: $current"
            }
        }
        $current = [IO.Path]::GetDirectoryName($current)
    }
}
function Assert-PlayerText([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -eq 0 -or $bytes.Length -gt 8388608 -or $bytes -contains 0) { throw "Invalid release text file: $Path" }
    $utf8 = New-Object Text.UTF8Encoding($false, $true)
    $null = $utf8.GetString($bytes)
}
function Assert-PlayerNoVoiceDiagnostics($Archive, [string]$Version) {
    # Release metadata and an APK filename are not proof that recording code is
    # absent. Inspect the exact payload even for an explicitly supplied APK.
    if ([string]::IsNullOrWhiteSpace($Version) -or $Version -match '(?i)voice[-_]?diag') {
        throw 'Voice recording diagnostic APKs must never be packaged for players.'
    }
    foreach ($name in @('AndroidManifest.xml', 'lib/arm64-v8a/libhpvr_quest.so')) {
        $entry = $Archive.GetEntry($name)
        $limit = $(if ($name -eq 'AndroidManifest.xml') { 8388608L } else { 536870912L })
        if ($null -eq $entry -or $entry.Length -le 0 -or $entry.Length -gt $limit) {
            throw "Cannot verify recording-code absence in APK component: $name"
        }
        $needles = @('HPVR_LOCAL_VOICE_RECORDING_DIAGNOSTIC', 'HPVR_LOCAL_VOICE_RECORDING_30S')
        if ($name -eq 'AndroidManifest.xml') {
            # Android binary XML string pools may use UTF-8 or UTF-16LE.
            $needles += @('-voice-diag', 'voiceDiagnostic',
                [Text.Encoding]::ASCII.GetString([Text.Encoding]::Unicode.GetBytes('-voice-diag')),
                [Text.Encoding]::ASCII.GetString([Text.Encoding]::Unicode.GetBytes('voiceDiagnostic')))
        }
        $overlap = ($needles | ForEach-Object { $_.Length } | Measure-Object -Maximum).Maximum - 1
        $buffer = New-Object byte[] 65536
        $tail = ''
        $total = 0L
        $stream = $entry.Open()
        try {
            while (($count = $stream.Read($buffer, 0, $buffer.Length)) -gt 0) {
                $total += $count
                if ($total -gt $entry.Length -or $total -gt $limit) { throw "Unbounded APK component: $name" }
                $window = $tail + [Text.Encoding]::ASCII.GetString($buffer, 0, $count)
                foreach ($needle in $needles) {
                    if ($window.IndexOf($needle, [StringComparison]::OrdinalIgnoreCase) -ge 0) {
                        throw "Voice recording diagnostic payload is forbidden in player packages: $name"
                    }
                }
                $tail = $window.Substring([Math]::Max(0, $window.Length - $overlap))
            }
            if ($total -ne $entry.Length) { throw "Incomplete APK component verification: $name" }
        } finally { $stream.Dispose() }
    }
}

$hpvrApk = Resolve-PlayerPath $ApkPath
$hpvrOutput = Resolve-PlayerPath $OutputDirectory
$hpvrHostBuild = Resolve-PlayerPath $HostBuildDirectory
$hpvrZip = $hpvrOutput + '.zip'
$hpvrPcvrBuild = Resolve-PlayerPath $PcvrBuildDirectory
foreach ($path in @($hpvrApk, $hpvrOutput, $hpvrHostBuild, $hpvrPcvrBuild, $hpvrZip)) { Assert-PlayerNoLinks $path }
if (-not (Test-PlayerWithin $hpvrApk $hpvrArtifacts) -or -not (Test-PlayerWithin $hpvrOutput $hpvrArtifacts)) {
    throw 'The release APK and the output must be inside the artifacts folder.'
}
if ((Test-Path -LiteralPath $hpvrOutput) -or (Test-Path -LiteralPath $hpvrZip)) {
    throw 'Player directory or ZIP already exists. Use a new -OutputDirectory; nothing is overwritten or deleted.'
}
if (-not (Test-Path -LiteralPath $hpvrApk -PathType Leaf)) { throw "Build and verify the release APK first: $hpvrApk" }
$hpvrReleaseRoot = [IO.Path]::GetDirectoryName($hpvrApk)
$hpvrMetadataPath = Join-Path $hpvrReleaseRoot 'RELEASE-METADATA.json'
Assert-PlayerNoLinks $hpvrMetadataPath
$hpvrMetadata = Get-Content -LiteralPath $hpvrMetadataPath -Raw | ConvertFrom-Json
$hpvrApkHash = (Get-FileHash -LiteralPath $hpvrApk -Algorithm SHA256).Hash
if ($hpvrMetadata.package -ne 'io.github.hpvr.quest' -or $hpvrMetadata.buildType -ne 'Release' -or
    $hpvrMetadata.debuggable -ne $false -or $hpvrMetadata.abi -ne 'arm64-v8a' -or
    $hpvrMetadata.gameAssetsIncluded -ne $false -or $hpvrMetadata.apkSha256 -ne $hpvrApkHash -or
    $hpvrMetadata.certificateSha256 -notmatch '^[0-9a-fA-F]{64}$') {
    throw 'APK does not match the verified asset-free ARM64 release metadata. Rebuild/verify the release first.'
}
if ($hpvrMetadata.versionCode -lt 100) { throw 'This packager makes full-campaign releases (versionCode 100 or later).' }
$hpvrPcvrCache = Get-Content -LiteralPath (Join-Path $hpvrPcvrBuild 'CMakeCache.txt') -Raw
if ($hpvrPcvrCache -notmatch "HPVR_PCVR_VERSION:STRING=$([regex]::Escape($hpvrMetadata.version))\r?\n" -or $hpvrPcvrCache -notmatch 'CMAKE_BUILD_TYPE:STRING=Release') {
    throw "The PC VR build is not a Release build of $($hpvrMetadata.version). Run BUILD-PCVR.ps1 first."
}
# Developer builds open unfinished tools and are never packaged.
if ($hpvrPcvrCache -match 'HPVR_DEVELOPER_MAPS:BOOL=(ON|TRUE|1)\r?\n') { throw 'The PC VR build has HPVR_DEVELOPER_MAPS=ON; package a build made without -DeveloperMaps.' }
if ($hpvrPcvrCache -notmatch 'HPVR_SHIP_CAMPAIGN:BOOL=ON') { throw 'The PC VR build does not ship the full campaign (HPVR_SHIP_CAMPAIGN).' }
if (-not $OpenXrLicense -and $hpvrPcvrCache -match 'HPVR_OPENXR_ROOT:PATH=([^\r\n]+)') {
    # An installed SDK keeps the text in share/doc; a source tree keeps LICENSE beside its build folder.
    foreach ($candidate in @('LICENSE', 'share/doc/openxr/LICENSE', 'share/licenses/openxr/LICENSE', '../LICENSE')) {
        $file = Join-Path $Matches[1] $candidate
        if (-not $OpenXrLicense -and (Test-Path -LiteralPath $file -PathType Leaf)) { $OpenXrLicense = [IO.Path]::GetFullPath($file) }
    }
}
if (-not $OpenXrLicense) { throw 'Pass -OpenXrLicense with the LICENSE file of the Khronos OpenXR SDK.' }
if (-not $VcRedistDirectory) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
    $vs = & $vswhere -latest -products * -property installationPath
    $VcRedistDirectory = (Get-ChildItem (Join-Path $vs 'VC/Redist/MSVC') -Directory | Where-Object { $_.Name -match '^\d+\.' } |
        Sort-Object { [version]$_.Name } | Select-Object -Last 1).FullName + '/x64/Microsoft.VC143.CRT'
}
$hpvrVcDlls = @('msvcp140.dll', 'msvcp140_1.dll', 'msvcp140_2.dll', 'msvcp140_atomic_wait.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')
$hpvrVoiceRoot = if ($VoiceAssetRoot) { Resolve-PlayerPath $VoiceAssetRoot } else { Join-Path $hpvrRepository 'local/neural-voice-dependencies/assets/hpvr-voice' }

Add-Type -AssemblyName System.IO.Compression.FileSystem
. (Join-Path $hpvrRepository 'tools/voice/VOICE-APK-PAYLOAD.ps1')
$hpvrApkArchive = [IO.Compression.ZipFile]::OpenRead($hpvrApk)
try {
    Assert-PlayerNoVoiceDiagnostics $hpvrApkArchive $hpvrMetadata.version
    Assert-HpvrApkPayload $hpvrApkArchive ($hpvrMetadata.versionCode -ge 44) (Join-Path $hpvrRepository 'tools/voice/VOICE-ASSETS.psd1')
    $seenApkNames = @{}
    foreach ($entry in $hpvrApkArchive.Entries) {
        $name = $entry.FullName
        if ($seenApkNames.ContainsKey($name)) { throw "Duplicate APK entry: $name" }
        $seenApkNames[$name] = $true
        if ($name -match '(?i)\.(unr|utx|uax|umx|u|s16|hpvc|mp2|wav|mp3|ogg|jks|keystore|pem|p12)$' -or
            $name -match '(^|/)\.\.(/|$)' -or $name.Contains('\')) {
            throw "Game data, secret, or unsafe path found in APK: $name"
        }
        if ($name.StartsWith('lib/') -and $name -notin @('lib/arm64-v8a/libhpvr_quest.so', 'lib/arm64-v8a/libhpvr_prepare_scene.so', 'lib/arm64-v8a/libhpvr_prepare_audio.so', 'lib/arm64-v8a/libopenxr_loader.so')) {
            throw "Unexpected APK native binary: $name"
        }
    }
    foreach ($required in @('AndroidManifest.xml', 'lib/arm64-v8a/libhpvr_quest.so', 'lib/arm64-v8a/libopenxr_loader.so')) {
        if (-not $seenApkNames.ContainsKey($required)) { throw "Missing APK component: $required" }
    }
} finally { $hpvrApkArchive.Dispose() }

# Deliberately explicit: never collect a directory of arbitrary source or build files.
$hpvrCopies = [Collections.Generic.List[object]]::new()
function Add-PlayerInput([string]$Source, [string]$Destination, [string]$Kind) {
    if ($Destination -notmatch '^[A-Za-z0-9_./-]+$' -or $Destination.Contains('..')) { throw 'Invalid allowlist destination.' }
    $sourcePath = Resolve-PlayerPath $Source
    Assert-PlayerNoLinks $sourcePath
    if (-not (Test-Path -LiteralPath $sourcePath -PathType Leaf)) { throw "Missing allowlisted input: $sourcePath" }
    if ($sourcePath -match '(?i)\.(unr|utx|uax|umx|u|s16|hpvc|mp2|jks|keystore|pem|p12)$') { throw "Forbidden payload: $sourcePath" }
    if ($Kind -eq 'text') { Assert-PlayerText $sourcePath }
    elseif ($Kind -eq 'tool') {
        $stream = [IO.File]::OpenRead($sourcePath)
        try { if ($stream.ReadByte() -ne 77 -or $stream.ReadByte() -ne 90) { throw "Expected a Windows executable or library: $sourcePath" } }
        finally { $stream.Dispose() }
        # Every Visual C++ runtime library that the program names must be in the package.
        $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($sourcePath))
        foreach ($match in [regex]::Matches($text, '(?i)\b(msvcp|vcruntime|concrt|vcomp|vccorlib)\d+[a-z0-9_]*\.dll\b')) {
            if ($hpvrVcDlls -notcontains $match.Value -and $Destination -notmatch '(?i)/(msvcp|vcruntime)') {
                throw "$Destination needs $($match.Value), which the package does not contain."
            }
        }
    }
    $inputHash = (Get-FileHash -LiteralPath $sourcePath -Algorithm SHA256).Hash
    if ($Kind -eq 'apk' -and $inputHash -ne $hpvrApkHash) {
        throw 'APK changed after metadata/payload verification. Refusing to package an unverified replacement.'
    }
    $hpvrCopies.Add([pscustomobject]@{ source = $sourcePath; path = $Destination; kind = $Kind; sha256 = $inputHash })
}
# Quest application.
Add-PlayerInput $hpvrApk 'HPVR-Quest.apk' 'apk'

# PC VR game with its runtime libraries and the licensed offline voice model (the same files as in the APK).
Add-PlayerInput (Join-Path $hpvrPcvrBuild 'HarryPotterVR.exe') 'pcvr/HarryPotterVR.exe' 'tool'
foreach ($name in @('openxr_loader.dll', 'sherpa-onnx-c-api.dll', 'onnxruntime.dll', 'onnxruntime_providers_shared.dll')) {
    Add-PlayerInput (Join-Path $hpvrPcvrBuild $name) ('pcvr/' + $name) 'tool'
}
foreach ($name in $hpvrVcDlls) {
    Add-PlayerInput (Join-Path $VcRedistDirectory $name) ('pcvr/' + $name) 'tool'
    Add-PlayerInput (Join-Path $VcRedistDirectory $name) ('tools/' + $name) 'tool'
}
$hpvrVoiceManifest = Import-PowerShellDataFile -LiteralPath (Join-Path $hpvrRepository 'tools/voice/VOICE-ASSETS.psd1')
if ($hpvrVoiceManifest.Count -ne 24) { throw 'Unexpected neural voice asset inventory.' }
foreach ($name in @('encoder.int8.onnx', 'decoder.onnx', 'joiner.int8.onnx', 'tokens.txt', 'flipendo.keywords')) {
    $file = Join-Path $hpvrVoiceRoot $name
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $hpvrVoiceManifest[$name]) { throw "Voice asset hash mismatch: $name" }
    Add-PlayerInput $file ('pcvr/voice/' + $name) 'data'
}

# Installer, launchers, documents and the owned-data preparation tools both platforms use.
Add-PlayerInput 'tools/release/INSTALL-HPVR.ps1' 'tools/INSTALL-HPVR.ps1' 'text'
foreach ($name in @('INSTALL.bat', 'PLAYER-INSTALL.md', 'CHANGELOG.md')) {
    Add-PlayerInput ('tools/release/' + $name) $name 'text'
}
foreach ($name in @('INSTALL-PCVR.bat', 'PLAY-PCVR.bat', 'PLAY-PCVR-STEAMVR.bat', 'PLAY-PCVR-META.bat', 'PLAY-PCVR-VD.bat')) {
    Add-PlayerInput ('tools/release/pcvr/' + $name) $name 'text'
}
Add-PlayerInput 'tools/release/pcvr/README.md' 'PCVR-README.md' 'text'
Add-PlayerInput 'README.md' 'README.md' 'player-readme'
Add-PlayerInput 'docs/THIRD-PARTY-NOTICES.md' 'THIRD-PARTY-NOTICES.md' 'text'
foreach ($name in @('hpvr_hp1_package_graph.exe', 'hpvr_hp1_sound_probe.exe')) {
    Add-PlayerInput (Join-Path $hpvrHostBuild ('src/wand/Release/' + $name)) ('tools/' + $name) 'tool'
}
foreach ($name in @('hpvr_quest_frontend_probe.exe', 'hpvr_quest_intro_probe.exe', 'hpvr_quest_prepare_assets.exe')) {
    Add-PlayerInput (Join-Path $hpvrHostBuild ('src/quest/Release/' + $name)) ('tools/' + $name) 'tool'
}

# These are the exact notices emitted by BUILD-QUEST-RELEASE.ps1. A new dependency needs an
# explicit allowlist entry, not a broad recursive copy.
$hpvrNoticeNames = @('NDK-27.2.12479018-NOTICE.toolchain.txt', 'NDK-27.2.12479018-NOTICE.txt',
    'OpenXR-1.1.43-LICENSE.txt', 'THIRD-PARTY-NOTICES.md')
$hpvrNoticeNames += @($hpvrVoiceManifest.Keys | Where-Object { $_ -match '^(LICENSE-|NOTICE-|EIGEN-|MODEL-README)' } |
    ForEach-Object { "Voice-$_" })
$hpvrNoticeRoot = Join-Path $hpvrReleaseRoot 'THIRD-PARTY'
Assert-PlayerNoLinks $hpvrNoticeRoot
$hpvrNoticeFiles = @(Get-ChildItem -LiteralPath $hpvrNoticeRoot -Force)
if ($hpvrNoticeFiles.Count -ne $hpvrNoticeNames.Count) { throw 'Unexpected third-party notice inventory; audit it before packaging.' }
foreach ($notice in $hpvrNoticeFiles) {
    if ($notice.PSIsContainer -or $notice.Name -notin $hpvrNoticeNames -or $notice.Extension -notin @('.txt', '.md')) {
        throw "Unaudited third-party file: $($notice.Name)"
    }
    Add-PlayerInput $notice.FullName ('THIRD-PARTY/' + $notice.Name) 'text'
}
Add-PlayerInput $OpenXrLicense 'THIRD-PARTY/OpenXR-PCVR-loader-LICENSE.txt' 'text'

New-Item -ItemType Directory -Path $hpvrOutput | Out-Null
$hpvrFiles = [Collections.Generic.List[object]]::new()
foreach ($copy in $hpvrCopies) {
    $destination = Join-Path $hpvrOutput $copy.path
    New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($destination)) -Force | Out-Null
    $expectedCopyHash = $copy.sha256
    if ($copy.kind -eq 'player-readme') {
        Assert-PlayerText $copy.source
        $playerReadme = [IO.File]::ReadAllText($copy.source)
        $developmentHeading = $playerReadme.IndexOf('<!-- player-readme-end -->', [StringComparison]::Ordinal)
        if ($developmentHeading -lt 0) { throw 'README player/developer section boundary is missing.' }
        $playerReadme = $playerReadme.Substring(0, $developmentHeading).TrimEnd()
        $playerReadme = [regex]::Replace($playerReadme, '(?s)## Want to play\?.*?(?=## Included levels)',
            "## Getting started`n`nQuest: run ``INSTALL.bat``. PC VR: run ``INSTALL-PCVR.bat``, then ``PLAY-PCVR.bat``. Both ask for the folder of your original PC game. See [PLAYER-INSTALL.md](PLAYER-INSTALL.md).`n`n")
        $playerReadme = $playerReadme.Replace('(tools/release/PLAYER-INSTALL.md)', '(PLAYER-INSTALL.md)').Replace('(tools/release/CHANGELOG.md)', '(CHANGELOG.md)').Replace('(tools/release/pcvr/README.md)', '(PCVR-README.md)').Replace('(docs/THIRD-PARTY-NOTICES.md)', '(THIRD-PARTY-NOTICES.md)')
        $playerReadme += "`n"
        [IO.File]::WriteAllText($destination, $playerReadme, [Text.UTF8Encoding]::new($false))
        $expectedCopyHash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
    } else {
        Copy-Item -LiteralPath $copy.source -Destination $destination
    }
    if ((Get-FileHash -LiteralPath $copy.source -Algorithm SHA256).Hash -ne $copy.sha256 -or
        (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $expectedCopyHash) {
        throw "Input changed or copy failed: $($copy.path). Partial player folder is retained for inspection."
    }
    $hpvrFiles.Add([pscustomobject]@{ path = $copy.path; sha256 = $expectedCopyHash; bytes = (Get-Item -LiteralPath $destination).Length })
}
# Ask the packaged preparation tool which maps it ships. The tool, the APK and the
# PC VR build come from one tree, so its list is the scope of the release.
$hpvrShippedTool = Join-Path $hpvrHostBuild 'src/quest/Release/hpvr_quest_prepare_assets.exe'
$hpvrShippedLines = @(& $hpvrShippedTool --shipped-maps)
if ($LASTEXITCODE -ne 0) { throw 'The host preparation tool cannot report its shipped maps; rebuild the host tools from this tree.' }
$hpvrShippedLine = @($hpvrShippedLines | Where-Object { $_ -match '^SHIPPED_MAPS=[0-9,]+$' })
if ($hpvrShippedLine.Count -ne 1) { throw 'The host preparation tool did not report a shipped map list.' }
$hpvrShippedMapIds = @($hpvrShippedLine[0].Substring(13).Split(',') | ForEach-Object { [int]$_ })
if (($hpvrShippedMapIds -join ',') -ne (@(0..29) -join ',')) { throw 'A player release ships the full campaign, maps 0-29. Build the host tools with HPVR_SHIP_CAMPAIGN=ON.' }
$hpvrManifest = [ordered]@{
    schema = 1
    packageName = 'io.github.hpvr.quest'
    apk = 'HPVR-Quest.apk'
    # Present when the release also holds the PC VR build (INSTALL-PCVR.bat).
    executable = 'pcvr/HarryPotterVR.exe'
    version = $hpvrMetadata.version
    versionCode = $hpvrMetadata.versionCode
    certificateSha256 = $hpvrMetadata.certificateSha256
    gameAssetsIncluded = $false
    # Explicit release scope: the installer does not guess from files beside it.
    mapIds = @($hpvrShippedMapIds)
    preparedSceneVersion = 1
    files = @($hpvrFiles.ToArray())
}
$hpvrManifestPath = Join-Path $hpvrOutput 'release-manifest.json'
$hpvrManifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $hpvrManifestPath -Encoding UTF8

# Reuse the shipping installer's independent manifest checks before archiving.
. (Join-Path $hpvrOutput 'tools/INSTALL-HPVR.ps1') -LibraryOnly
$null = Read-HpvrReleaseManifest $hpvrOutput
$hpvrAllowed = @{}
foreach ($entry in $hpvrFiles) { $hpvrAllowed[$entry.path] = $entry.sha256 }
$hpvrAllowed['release-manifest.json'] = (Get-FileHash -LiteralPath $hpvrManifestPath -Algorithm SHA256).Hash
$hpvrActualFiles = @(Get-ChildItem -LiteralPath $hpvrOutput -Recurse -Force -File)
if ($hpvrActualFiles.Count -ne $hpvrAllowed.Count) { throw 'Player folder contains unexpected files.' }
foreach ($entry in $hpvrActualFiles) {
    Assert-PlayerNoLinks $entry.FullName
    $relative = $entry.FullName.Substring($hpvrOutput.Length + 1).Replace('\', '/')
    if (-not $hpvrAllowed.ContainsKey($relative) -or (Get-FileHash -LiteralPath $entry.FullName -Algorithm SHA256).Hash -ne $hpvrAllowed[$relative]) {
        throw "Non-allowlisted or changed player file: $relative"
    }
}

$hpvrTemporaryZip = $hpvrZip + '.partial-' + [Guid]::NewGuid().ToString('N')
if (-not (Test-PlayerWithin $hpvrTemporaryZip $hpvrArtifacts)) { throw 'ZIP must remain inside artifacts/.' }
# .NET Framework's CreateFromDirectory emits Windows backslashes on some hosts.
# Write each allowlisted entry explicitly with portable forward-slash ZIP names.
$hpvrZipFile = [IO.File]::Open($hpvrTemporaryZip, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write)
try {
    $hpvrWritingArchive = New-Object IO.Compression.ZipArchive($hpvrZipFile, [IO.Compression.ZipArchiveMode]::Create, $true)
    try {
        foreach ($relative in ($hpvrAllowed.Keys | Sort-Object)) {
            $entry = $hpvrWritingArchive.CreateEntry($relative, [IO.Compression.CompressionLevel]::Optimal)
            $destinationStream = $entry.Open()
            $sourceStream = [IO.File]::OpenRead((Join-Path $hpvrOutput $relative))
            try { $sourceStream.CopyTo($destinationStream) }
            finally { $sourceStream.Dispose(); $destinationStream.Dispose() }
        }
    } finally { $hpvrWritingArchive.Dispose() }
} finally { $hpvrZipFile.Dispose() }
$hpvrArchive = [IO.Compression.ZipFile]::OpenRead($hpvrTemporaryZip)
try {
    if ($hpvrArchive.Entries.Count -ne $hpvrAllowed.Count) { throw 'ZIP inventory does not match the allowlist.' }
    $hpvrZipSeen = @{}
    foreach ($entry in $hpvrArchive.Entries) {
        if (-not $hpvrAllowed.ContainsKey($entry.FullName) -or $hpvrZipSeen.ContainsKey($entry.FullName)) { throw "Unexpected ZIP entry: $($entry.FullName)" }
        $hpvrZipSeen[$entry.FullName] = $true
        $hash = [Security.Cryptography.SHA256]::Create()
        $stream = $entry.Open()
        try { $entryHash = [BitConverter]::ToString($hash.ComputeHash($stream)).Replace('-', '') }
        finally { $stream.Dispose(); $hash.Dispose() }
        if ($entryHash -ne $hpvrAllowed[$entry.FullName]) { throw "ZIP hash mismatch: $($entry.FullName)" }
    }
} finally { $hpvrArchive.Dispose() }
# File.Move never overwrites an existing final archive, even after a concurrent creation.
[IO.File]::Move($hpvrTemporaryZip, $hpvrZip)
$hpvrZipHash = (Get-FileHash -LiteralPath $hpvrZip -Algorithm SHA256).Hash
"$hpvrZipHash  $([IO.Path]::GetFileName($hpvrZip))" | Set-Content -LiteralPath ($hpvrZip + '.sha256') -Encoding ASCII
Write-Output "PLAYER_PACKAGE=PASS version=$($hpvrMetadata.version) platforms=QUEST,PCVR maps=$($hpvrShippedMapIds.Count) files=$($hpvrAllowed.Count) game_assets=0 keys=0"
Write-Output "DIRECTORY=$hpvrOutput"
Write-Output "ZIP=$hpvrZip"
Write-Output "ZIP_SHA256=$hpvrZipHash"
Write-Output "APK_SHA256=$hpvrApkHash"
Write-Output 'OWNED_DATA_PREPARATION=NOT_PERFORMED APK_INSTALL=NOT_PERFORMED APP_LAUNCH=NOT_PERFORMED'
Write-Output 'Before shipping: run the bundled tools/INSTALL-HPVR.ps1 -PrepareOnly (Quest, then -Platform PCVR) against an owned US PC installation, with -WorkRoot outside this player folder.'
