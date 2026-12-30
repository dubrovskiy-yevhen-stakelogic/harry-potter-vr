#requires -Version 5.1
[CmdletBinding()]
param(
    [string]$GamePath,
    [string]$AdbPath,
    [string]$FfmpegPath,
    [switch]$NoToolDownload,
    [string]$DeviceSerial,
    [string]$WorkRoot,
    [string]$ReleaseRoot,
    [switch]$PrepareOnly,
    [switch]$IncludeChallenge,
    [switch]$SkipScenePreparation,
    [switch]$PromptForGamePath,
    [switch]$LibraryOnly,
    # PCVR releases install the prepared data on this PC instead of a headset.
    [ValidateSet('Quest', 'PCVR')][string]$Platform = 'Quest',
    [string]$PcvrDataRoot,
    # How many preparation steps may run at once. 0 picks a value from the free memory and CPU cores;
    # 1 is the slowest and the lightest.
    [ValidateRange(0, 16)][int]$Workers = 0,
    # Keep the private working folder after a successful install (it is several GB).
    [switch]$KeepWorkingData
)

# Packaged under tools; older bundles may keep it beside release-manifest.json.
# Its output is locally derived game data and must not be redistributed.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Get-HpvrFullPath([string]$Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) { throw 'An explicit non-empty path is required.' }
    $full = [IO.Path]::GetFullPath($Path)
    if ($full -eq [IO.Path]::GetPathRoot($full)) { return $full }
    return $full.TrimEnd('\', '/')
}

function Test-HpvrWithin([string]$Child, [string]$Parent) {
    $childFull = Get-HpvrFullPath $Child
    $parentFull = Get-HpvrFullPath $Parent
    return $childFull.Equals($parentFull, [StringComparison]::OrdinalIgnoreCase) -or
        $childFull.StartsWith($parentFull.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)
}

function Get-HpvrTypedPath([string]$Text) {
    # "Copy as path" in Explorer and folders dropped on the window put quotes around the path.
    if ($null -eq $Text) { return '' }
    return $Text.Trim().Trim('"').Trim()
}

function Get-HpvrReparseTag([string]$Path) {
    # The label of this report is translated, the tag itself is not.
    $report = (@(& (Join-Path $env:SystemRoot 'System32\fsutil.exe') reparsepoint query $Path 2>$null) | Select-Object -First 1)
    if ([string]$report -match '0x([0-9a-fA-F]{8})') { return $Matches[1].ToLowerInvariant() }
    return ''
}

function Test-HpvrLink($Item) {
    if (($Item.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0) { return $false }
    if ($Item.LinkType) { return $true }
    # OneDrive and other cloud folders are reparse points too, but they do not lead to another place.
    return (Get-HpvrReparseTag $Item.FullName) -notmatch '^(9000[0-9a-f]01a|80000021)$'
}

function Assert-HpvrNoLinks([string]$Path) {
    $current = Get-HpvrFullPath $Path
    while (-not [string]::IsNullOrEmpty($current)) {
        if (Test-Path -LiteralPath $current) {
            $item = Get-Item -LiteralPath $current -Force
            if (Test-HpvrLink $item) {
                throw "Symbolic links/junctions are not accepted: $current"
            }
        }
        $next = [IO.Path]::GetDirectoryName($current)
        if ($next -eq $current) { break }
        $current = $next
    }
}

function Get-HpvrRelative([string]$Path, [string]$Root) {
    $full = Get-HpvrFullPath $Path
    $base = Get-HpvrFullPath $Root
    if (-not (Test-HpvrWithin $full $base) -or $full -eq $base) { throw "Path escapes its root: $full" }
    return $full.Substring($base.Length + 1).Replace('\', '/')
}

function Assert-HpvrSafeRelative([string]$Relative) {
    if ($Relative -notmatch '^[A-Za-z0-9_-][A-Za-z0-9_. /-]*$' -or
        $Relative.Contains('//') -or @($Relative.Split('/') | Where-Object { $_ -eq '.' -or $_ -eq '..' -or $_.EndsWith('.') -or $_.EndsWith(' ') }).Count) {
        throw "Unsafe relative path: $Relative"
    }
}

function Get-HpvrTool([string]$Explicit, [string]$Name, [string[]]$Candidates, [switch]$Optional) {
    if (-not [string]::IsNullOrWhiteSpace($Explicit)) {
        $path = Get-HpvrFullPath $Explicit
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "$Name was not found: $path" }
        return $path
    }
    $command = Get-Command $Name -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($command) { return $command.Source }
    foreach ($candidate in $Candidates) {
        if (-not [string]::IsNullOrWhiteSpace($candidate) -and (Test-Path -LiteralPath $candidate -PathType Leaf)) {
            return Get-HpvrFullPath $candidate
        }
    }
    if ($Optional) { return $null }
    $option = if ($Name -eq 'adb.exe') { '-AdbPath' } else { '-FfmpegPath' }
    throw "$Name was not found. Supply its full path with $option."
}

function Get-HpvrFfmpegSpec {
    # Gyan's versioned GitHub mirror retains older releases removed from gyan.dev.
    # Pin both archive and EXE; never fetch a moving 'latest' release.
    return [pscustomobject]@{
        Version = '9.0.1'
        Url = 'https://github.com/GyanD/codexffmpeg/releases/download/9.0.1/ffmpeg-9.0.1-essentials_build.zip'
        ArchiveSha256 = 'FEC81AE03971D9DD4BE3EBE02E263BD2EC1D789483F931BDBA5F5715E65DA2E9'
        ExeSha256 = '72A489ECCD008C2EC2C0A5856C5C75BC3D8BBFA90166C4566865C246445E6AA3'
        Prefix = 'ffmpeg-9.0.1-essentials_build/'
    }
}

function Save-HpvrFfmpegDownload([string]$Url, [string]$Destination) {
    $protocol = [Net.ServicePointManager]::SecurityProtocol
    $progress = $ProgressPreference
    try {
        [Net.ServicePointManager]::SecurityProtocol = $protocol -bor [Net.SecurityProtocolType]::Tls12
        $ProgressPreference = 'SilentlyContinue'
        Invoke-WebRequest -UseBasicParsing -Uri $Url -OutFile $Destination -TimeoutSec 180
    } finally {
        [Net.ServicePointManager]::SecurityProtocol = $protocol
        $ProgressPreference = $progress
    }
}

function Get-HpvrFfmpeg([string]$Explicit, [string[]]$Candidates, [string]$CacheRoot, [switch]$NoDownload) {
    $found = Get-HpvrTool $Explicit 'ffmpeg.exe' $Candidates -Optional
    if ($found) { return $found }
    $spec = Get-HpvrFfmpegSpec
    if ([string]::IsNullOrWhiteSpace($CacheRoot)) {
        if (-not $env:LOCALAPPDATA) { throw 'LOCALAPPDATA is unavailable. Supply -FfmpegPath to an installed ffmpeg.exe.' }
        $CacheRoot = Join-Path $env:LOCALAPPDATA ('HPVR\Tools\ffmpeg-' + $spec.Version)
    }
    $cache = Get-HpvrFullPath $CacheRoot
    Assert-HpvrNoLinks $cache
    $exe = Join-Path $cache 'ffmpeg.exe'
    Assert-HpvrNoLinks $exe
    if ((Test-Path -LiteralPath $exe -PathType Leaf) -and
        (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -eq $spec.ExeSha256) {
        Write-Host "Using verified cached FFmpeg $($spec.Version): $exe"
        return $exe
    }
    if ($NoDownload) { throw 'FFmpeg is missing or its cache is invalid; automatic downloads are disabled. Supply -FfmpegPath.' }
    if (-not [Environment]::Is64BitOperatingSystem) { throw 'Automatic FFmpeg setup requires 64-bit Windows. Supply a compatible -FfmpegPath.' }
    New-Item -ItemType Directory -Path $cache -Force | Out-Null
    $nonce = [Guid]::NewGuid().ToString('N')
    $zipPath = Join-Path $cache ('download-' + $nonce + '.zip')
    $pendingExe = Join-Path $cache ('ffmpeg-' + $nonce + '.pending')
    Write-Host "FFmpeg was not found. Downloading FFmpeg $($spec.Version) from Gyan's GitHub mirror (about 106 MB)."
    Write-Host 'It will be cached for future installs. No administrator rights or PATH changes are needed.'
    try {
        Save-HpvrFfmpegDownload $spec.Url $zipPath
        if ((Get-Item -LiteralPath $zipPath).Length -gt 250MB -or
            (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash -ne $spec.ArchiveSha256) {
            throw 'Downloaded archive failed its pinned SHA-256 check.'
        }
        Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
        $archive = [IO.Compression.ZipFile]::OpenRead($zipPath)
        try {
            # Extract only exact named entries, never arbitrary ZIP paths.
            foreach ($item in @(@('bin/ffmpeg.exe', $pendingExe), @('LICENSE', (Join-Path $cache 'LICENSE')),
                    @('README.txt', (Join-Path $cache 'README.txt')))) {
                $name = $spec.Prefix + $item[0]
                $entries = @($archive.Entries | Where-Object { $_.FullName -ceq $name })
                $limit = if ($item[0] -eq 'bin/ffmpeg.exe') { 200MB } else { 2MB }
                if ($entries.Count -ne 1 -or $entries[0].Length -le 0 -or $entries[0].Length -gt $limit) {
                    throw "Missing, duplicate or oversized archive entry: $name"
                }
                Assert-HpvrNoLinks $item[1]
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entries[0], $item[1], $true)
            }
        } finally { $archive.Dispose() }
        if ((Get-FileHash -LiteralPath $pendingExe -Algorithm SHA256).Hash -ne $spec.ExeSha256) {
            throw 'Extracted FFmpeg failed its pinned SHA-256 check.'
        }
        Assert-HpvrNoLinks $exe
        Move-Item -LiteralPath $pendingExe -Destination $exe -Force
        Write-Host "FFmpeg is ready: $exe"
        return $exe
    } catch {
        throw "Automatic FFmpeg setup failed: $($_.Exception.Message) Re-run to retry, or download FFmpeg manually and supply -FfmpegPath."
    } finally {
        foreach ($temporary in @($zipPath, $pendingExe)) {
            if ((Test-HpvrWithin $temporary $cache) -and $temporary -ne $cache -and (Test-Path -LiteralPath $temporary -PathType Leaf)) {
                Assert-HpvrNoLinks $temporary
                Remove-Item -LiteralPath $temporary -Force
            }
        }
    }
}

function Get-HpvrAdbSpec {
    # Official versioned Google archive; pin ADB and all adjacent dependencies.
    return [pscustomobject]@{
        Version = '36.0.2'
        Url = 'https://dl.google.com/android/repository/platform-tools_r36.0.2-win.zip'
        ArchiveSha256 = 'B024D4F319D6AD3004DE1BA7B96A5C7C5F3512E8B14126308D598B4AB93DCEAD'
        Files = [ordered]@{
            'adb.exe' = '56656270DA132F44E9CB4FB86A12BA965635C80423D43DCDD944D9FEC4AB4622'
            'AdbWinApi.dll' = 'A00CF631DD12C82561FFCCEFDB1A99A27C527253B04F06CA8FC1BB86BA2148C4'
            'AdbWinUsbApi.dll' = 'E4D72D5BA3BF4B027F1B7A3781AAE0B04712C1A52244BEA277FB57DD75A85702'
            'NOTICE.txt' = 'BFEDFB7B22C5D204BAECBCCFBB9A6DE6E848EF19F9318088F15769BFBF4B8F79'
            'source.properties' = '6F16C7815EE0A1B820CA24C8FDAD8E26F07DA492B22C2B370C6DB136425A2136'
        }
    }
}

function Save-HpvrAdbDownload([string]$Url, [string]$Destination) {
    Save-HpvrFfmpegDownload $Url $Destination
}

function Get-HpvrAdb([string]$Explicit, [string[]]$Candidates, [string]$CacheRoot, [switch]$NoDownload) {
    $found = Get-HpvrTool $Explicit 'adb.exe' $Candidates -Optional
    if ($found) { return $found }
    $spec = Get-HpvrAdbSpec
    if ([string]::IsNullOrWhiteSpace($CacheRoot)) {
        if (-not $env:LOCALAPPDATA) { throw 'LOCALAPPDATA is unavailable. Supply -AdbPath to an installed adb.exe.' }
        $CacheRoot = Join-Path $env:LOCALAPPDATA ('HPVR\Tools\platform-tools-' + $spec.Version)
    }
    $cache = Get-HpvrFullPath $CacheRoot
    Assert-HpvrNoLinks $cache
    $valid = $true
    foreach ($name in $spec.Files.Keys) {
        $path = Join-Path $cache $name
        Assert-HpvrNoLinks $path
        if (-not (Test-Path -LiteralPath $path -PathType Leaf) -or
            (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $spec.Files[$name]) { $valid = $false }
    }
    $exe = Join-Path $cache 'adb.exe'
    if ($valid) {
        Write-Host "Using verified cached Android Platform Tools $($spec.Version): $exe"
        return $exe
    }
    if ($NoDownload) { throw 'ADB is missing or its cache is invalid; automatic downloads are disabled. Supply -AdbPath.' }
    Write-Host 'ADB was not found. Android Platform Tools can be downloaded from Google (about 7 MB).'
    Write-Host 'Android SDK terms: https://developer.android.com/studio/terms'
    if ((Read-Host 'Read the terms above. Type YES to accept and download, or cancel and supply -AdbPath') -cne 'YES') {
        throw 'Android Platform Tools download cancelled. Install it yourself and supply -AdbPath.'
    }
    New-Item -ItemType Directory -Path $cache -Force | Out-Null
    $nonce = [Guid]::NewGuid().ToString('N')
    $zipPath = Join-Path $cache ('download-' + $nonce + '.zip')
    $temporary = @($zipPath)
    try {
        Save-HpvrAdbDownload $spec.Url $zipPath
        if ((Get-Item -LiteralPath $zipPath).Length -gt 50MB -or
            (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash -ne $spec.ArchiveSha256) {
            throw 'Downloaded Android Platform Tools archive failed its pinned SHA-256 check.'
        }
        Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
        $archive = [IO.Compression.ZipFile]::OpenRead($zipPath)
        $pending = [ordered]@{}
        try {
            foreach ($name in $spec.Files.Keys) {
                $entries = @($archive.Entries | Where-Object { $_.FullName -ceq ('platform-tools/' + $name) })
                if ($entries.Count -ne 1 -or $entries[0].Length -le 0 -or $entries[0].Length -gt 20MB) {
                    throw "Missing, duplicate or oversized Android Platform Tools entry: $name"
                }
                $path = Join-Path $cache ($nonce + '-' + $name + '.pending')
                $temporary += $path
                Assert-HpvrNoLinks $path
                [IO.Compression.ZipFileExtensions]::ExtractToFile($entries[0], $path, $false)
                if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $spec.Files[$name]) {
                    throw "Extracted Android Platform Tools file failed its pinned SHA-256 check: $name"
                }
                $pending[$name] = $path
            }
        } finally { $archive.Dispose() }
        # Admit files only after every dependency passes verification.
        foreach ($name in $pending.Keys) {
            $destination = Join-Path $cache $name
            Assert-HpvrNoLinks $destination
            Move-Item -LiteralPath $pending[$name] -Destination $destination -Force
        }
        Write-Host "ADB is ready: $exe (no administrator access or PATH changes)."
        return $exe
    } catch {
        throw "Automatic ADB setup failed: $($_.Exception.Message) Re-run to retry, or supply -AdbPath manually."
    } finally {
        foreach ($path in $temporary) {
            if ((Test-HpvrWithin $path $cache) -and $path -ne $cache -and (Test-Path -LiteralPath $path -PathType Leaf)) {
                Assert-HpvrNoLinks $path
                Remove-Item -LiteralPath $path -Force
            }
        }
    }
}

# First versionCode that ships the whole campaign (maps 6-29, HPVR_SHIP_CAMPAIGN in
# src/quest/include/hpvr/quest_maps.h).
$script:HpvrCampaignMinVersionCode = 100

function Get-HpvrReleaseMapTable {
    # The installer contract, one row per release map id in campaign order.
    # MinVersionCode: first versionCode that runs the map. Extras: owned files
    # the runtime opens by name, outside the map's package import table.
    $campaign = $script:HpvrCampaignMinVersionCode
    return @(
        [pscustomobject]@{ Id = 0; Package = 'Maps/Lev_Tut1.unr'; MinVersionCode = 0; Title = 'Hogwarts Introduction'; Extras = @() }
        [pscustomobject]@{ Id = 1; Package = 'Maps/Lev_Tut1b.unr'; MinVersionCode = 38; Title = 'Flipendo Challenge'; Extras = @() }
        [pscustomobject]@{ Id = 2; Package = 'Maps/Lev_Tut2.unr'; MinVersionCode = 57; Title = 'Broomstick Training'; Extras = @() }
        # Padlock sparkles load HP_FX by name; no map import table references it.
        [pscustomobject]@{ Id = 3; Package = 'Maps/Lev_Tut3.unr'; MinVersionCode = 71; Title = 'Charms Training'; Extras = @('Textures/HP_FX.utx') }
        # Owl letters are loaded by filename, outside the map's package graph.
        [pscustomobject]@{ Id = 4; Package = 'Maps/Lev_Tut3b.unr'; MinVersionCode = 85; Title = 'Return to Hogwarts'; Extras = @('system/pickup.int') }
        [pscustomobject]@{ Id = 5; Package = 'Maps/Lev2_HogFront.unr'; MinVersionCode = 88; Title = 'Hogwarts Grounds'; Extras = @() }
        [pscustomobject]@{ Id = 6; Package = 'Maps/Lev2_Inc_A.unr'; MinVersionCode = $campaign; Title = 'Herbology Class'; Extras = @() }
        [pscustomobject]@{ Id = 7; Package = 'Maps/Lev2_Inc_B.unr'; MinVersionCode = $campaign; Title = 'Incendio Challenge'; Extras = @() }
        [pscustomobject]@{ Id = 8; Package = 'Maps/Lev2_HogFront_2.unr'; MinVersionCode = $campaign; Title = 'Hogwarts Front'; Extras = @() }
        [pscustomobject]@{ Id = 9; Package = 'Maps/Lev2_RemChase.unr'; MinVersionCode = $campaign; Title = 'Remembrall Chase'; Extras = @() }
        [pscustomobject]@{ Id = 10; Package = 'Maps/Lev2_HogFront_3.unr'; MinVersionCode = $campaign; Title = 'Hogwarts Front II'; Extras = @() }
        [pscustomobject]@{ Id = 11; Package = 'Maps/Lev2_Fire2.unr'; MinVersionCode = $campaign; Title = 'Forest Edge'; Extras = @() }
        [pscustomobject]@{ Id = 12; Package = 'Maps/Lev2_fire1.unr'; MinVersionCode = $campaign; Title = 'Fireseed Caves'; Extras = @() }
        # Quidditch reads the Hub2 class defaults by name (quest_quid_metadata.cpp).
        [pscustomobject]@{ Id = 13; Package = 'Maps/Lev2_Quid1.unr'; MinVersionCode = $campaign; Title = 'Quidditch 1'; Extras = @('system/Hub2.u') }
        [pscustomobject]@{ Id = 14; Package = 'Maps/Lev3_Intro.unr'; MinVersionCode = $campaign; Title = 'Lumos Lesson'; Extras = @() }
        [pscustomobject]@{ Id = 15; Package = 'Maps/Lev3_Lumos.unr'; MinVersionCode = $campaign; Title = 'Lumos Challenge'; Extras = @() }
        [pscustomobject]@{ Id = 16; Package = 'Maps/Lev3_PreDungeon.unr'; MinVersionCode = $campaign; Title = 'To the Dungeons'; Extras = @() }
        [pscustomobject]@{ Id = 17; Package = 'Maps/Lev3_Dungeon.unr'; MinVersionCode = $campaign; Title = 'Potions Lesson'; Extras = @() }
        [pscustomobject]@{ Id = 18; Package = 'Maps/Lev3_DungeonB.unr'; MinVersionCode = $campaign; Title = 'Potions Challenge'; Extras = @() }
        [pscustomobject]@{ Id = 19; Package = 'Maps/Lev3_PreTroll.unr'; MinVersionCode = $campaign; Title = 'Find Hermione'; Extras = @() }
        [pscustomobject]@{ Id = 20; Package = 'Maps/Lev3_Troll.unr'; MinVersionCode = $campaign; Title = 'Troll Battle'; Extras = @() }
        [pscustomobject]@{ Id = 21; Package = 'Maps/Lev3_Quid2.unr'; MinVersionCode = $campaign; Title = 'Quidditch 2'; Extras = @() }
        [pscustomobject]@{ Id = 22; Package = 'Maps/Lev4_Sneak.unr'; MinVersionCode = $campaign; Title = 'Sneak up to the Tower'; Extras = @() }
        [pscustomobject]@{ Id = 23; Package = 'Maps/Lev4_Sneak2.unr'; MinVersionCode = $campaign; Title = 'Sneak down from the Tower'; Extras = @() }
        [pscustomobject]@{ Id = 24; Package = 'Maps/Lev5_fluffy.unr'; MinVersionCode = $campaign; Title = 'The Forbidden Corridor'; Extras = @() }
        [pscustomobject]@{ Id = 25; Package = 'Maps/Lev5_Snare.unr'; MinVersionCode = $campaign; Title = 'The Devil''s Snare'; Extras = @() }
        [pscustomobject]@{ Id = 26; Package = 'Maps/Lev5_FlyKeys.unr'; MinVersionCode = $campaign; Title = 'The Winged Keys'; Extras = @() }
        [pscustomobject]@{ Id = 27; Package = 'Maps/Lev5_Chess.unr'; MinVersionCode = $campaign; Title = 'The Chess Game'; Extras = @() }
        [pscustomobject]@{ Id = 28; Package = 'Maps/Lev5_Final.unr'; MinVersionCode = $campaign; Title = 'The Final Encounter'; Extras = @() }
        # The credits text is loaded by filename.
        [pscustomobject]@{ Id = 29; Package = 'Maps/Snapes_Office.unr'; MinVersionCode = $campaign; Title = 'The End'; Extras = @('system/hpcredits.int') }
    )
}

function Assert-HpvrLaterMaps([int[]]$LaterMaps, [bool]$WithReturn) {
    # Maps after Hogwarts Return (ids 5+) extend the five-map prefix one by one.
    if ($LaterMaps.Count -eq 0) { return }
    if (-not $WithReturn) { throw 'Maps after Hogwarts Return require the preceding Hogwarts Return map.' }
    $table = @(Get-HpvrReleaseMapTable)
    for ($index = 0; $index -lt $LaterMaps.Count; ++$index) {
        if ($LaterMaps[$index] -ne 5 + $index -or $LaterMaps[$index] -ge $table.Count) {
            throw 'Maps after Hogwarts Return must be a consecutive run starting at map 5.'
        }
    }
}

function Get-HpvrReleaseMapIds($Release, [switch]$IncludeChallenge) {
    # Missing metadata retains the original one-map installer contract, even
    # for an old development APK. Explicit CLI opt-in remains supported.
    $table = @(Get-HpvrReleaseMapTable)
    $maps = @(0)
    if ($Release.PSObject.Properties['mapIds']) {
        $declared = $Release.mapIds
        if ($declared -isnot [Array] -or $declared.Count -lt 1 -or $declared.Count -gt $table.Count) {
            throw "Release mapIds must be a consecutive prefix of [0..$($table.Count - 1)]."
        }
        foreach ($map in $declared) {
            if ($map -isnot [int] -and $map -isnot [long]) { throw 'Release mapIds must contain integer map IDs.' }
        }
        for ($index = 0; $index -lt $declared.Count; ++$index) {
            if ($declared[$index] -ne $index) {
                throw "Unsupported or duplicate release map IDs; expected a consecutive prefix of [0..$($table.Count - 1)]."
            }
        }
        if ($declared.Count -ge 2 -and (-not $Release.PSObject.Properties['versionCode'] -or $Release.versionCode -lt 38)) {
            throw 'This APK version does not support the declared Flipendo Challenge.'
        }
        foreach ($row in $table) {
            if ($declared.Count -gt $row.Id -and $Release.versionCode -lt $row.MinVersionCode) {
                throw "This release APK version does not support the declared map $($row.Id) ($($row.Title)); it needs versionCode $($row.MinVersionCode) or later."
            }
        }
        $maps = @($declared)
    }
    if ($IncludeChallenge -and $maps -notcontains 1) { $maps = @(0, 1) }
    return $maps
}

function Assert-HpvrToolShipsMaps([string]$Tool, [int[]]$MapIds) {
    # Probe pass: the bundled preparation tool must cook every declared map as a
    # shipped map (no --developer). A manifest packaged with tools that ship fewer
    # maps fails here, before any data is staged.
    if ([string]::IsNullOrWhiteSpace($Tool) -or @($MapIds | Where-Object { $_ -ge 5 }).Count -eq 0) { return }
    $lines = @(Invoke-HpvrChecked $Tool @('--shipped-maps') 'Release map contract probe')
    $listed = @($lines | Where-Object { $_ -match '^SHIPPED_MAPS=[0-9,]+$' })
    if ($listed.Count -ne 1) { throw 'The scene preparation tool did not report its shipped maps.' }
    $shipped = @($listed[0].Substring(13).Split(',') | ForEach-Object { [int]$_ })
    foreach ($map in $MapIds) {
        if ($shipped -notcontains $map) { throw "The bundled tools do not ship declared map $map. Extract the complete matching release again." }
    }
}

function Read-HpvrReleaseManifest([string]$Root) {
    $manifestPath = Join-Path $Root 'release-manifest.json'
    Assert-HpvrNoLinks $manifestPath
    if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) { throw 'Missing release-manifest.json. Extract the complete release ZIP first.' }
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    if ($manifest.schema -ne 1) { throw 'Unsupported or invalid release manifest.' }
    # A release holds the Quest APK, the PC VR executable, or both.
    $executable = if ($manifest.PSObject.Properties['executable']) { [string]$manifest.executable } else { $null }
    if ($null -ne $executable -and $executable -notmatch '^(pcvr/)?[A-Za-z0-9_][A-Za-z0-9_.-]*\.exe$') {
        throw 'Unsupported or invalid PCVR release manifest.'
    }
    if ($manifest.packageName -eq 'io.github.hpvr.pcvr') {
        if ($null -eq $executable) { throw 'Unsupported or invalid PCVR release manifest.' }
        $mainComponents = @($executable)
    } elseif ($manifest.packageName -eq 'io.github.hpvr.quest' -and $manifest.apk -match '^[A-Za-z0-9_.-]+\.apk$') {
        $mainComponents = @($manifest.apk) + @($executable | Where-Object { $null -ne $_ })
    } else {
        throw 'Unsupported or invalid release manifest.'
    }
    $null = @(Get-HpvrReleaseMapIds $manifest)
    $seen = @{}
    foreach ($entry in $manifest.files) {
        Assert-HpvrSafeRelative $entry.path
        if ($entry.sha256 -notmatch '^[0-9a-fA-F]{64}$' -or $seen.ContainsKey($entry.path)) { throw "Invalid or duplicate hash entry: $($entry.path)" }
        $path = Join-Path $Root $entry.path
        Assert-HpvrNoLinks $path
        if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Incomplete release: $($entry.path)" }
        if ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry.sha256) { throw "Release hash mismatch: $($entry.path). Download/extract the release again." }
        $seen[$entry.path] = $entry.sha256
    }
    foreach ($required in ($mainComponents + @('tools/hpvr_hp1_package_graph.exe', 'tools/hpvr_hp1_sound_probe.exe',
            'tools/hpvr_quest_frontend_probe.exe', 'tools/hpvr_quest_intro_probe.exe'))) {
        if (-not $seen.ContainsKey($required)) { throw "Unverified release component: $required" }
    }
    if ($manifest.PSObject.Properties['preparedSceneVersion']) {
        if ($manifest.preparedSceneVersion -ne 1 -or -not $manifest.PSObject.Properties['versionCode'] -or $manifest.versionCode -lt 43) {
            throw 'Unsupported prepared-scene format or APK version in release manifest.'
        }
        if (-not $seen.ContainsKey('tools/hpvr_quest_prepare_assets.exe')) {
            throw 'Unverified release component: tools/hpvr_quest_prepare_assets.exe'
        }
    }
    return $manifest
}

function Invoke-HpvrChecked([string]$Executable, [string[]]$Arguments, [string]$Label) {
    # Native stderr remains visible (FFmpeg uses it for errors); never interpret it as script text.
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Label failed (exit $LASTEXITCODE). No game has been launched." }
}

function Join-HpvrArguments([string[]]$Arguments) {
    # Windows command-line quoting: double the backslashes that precede a quote.
    return (@($Arguments | ForEach-Object {
        if ($_ -ne '' -and $_ -notmatch '[\s"]') { $_ }
        else { '"' + (($_ -replace '(\\*)"', '$1$1\"') -replace '(\\+)$', '$1$1') + '"' }
    }) -join ' ')
}

function Get-HpvrWorkerCount([double]$GigabytesPerWorker, [int]$Limit) {
    if ($script:HpvrWorkers -gt 0) { return [Math]::Min($script:HpvrWorkers, 16) }
    $free = 4.0
    try { $free = (Get-CimInstance Win32_OperatingSystem -ErrorAction Stop).FreePhysicalMemory / 1MB } catch { }
    # Leave a third of the free memory and half of the logical cores to the rest of the PC.
    $byMemory = [Math]::Floor($free * 0.66 / $GigabytesPerWorker)
    $byCores = [Math]::Floor([Environment]::ProcessorCount / 2)
    return [int][Math]::Max(1, [Math]::Min($Limit, [Math]::Min($byMemory, $byCores)))
}

function Format-HpvrDuration([double]$Seconds) {
    if ($Seconds -lt 90) { return '{0:0} s' -f $Seconds }
    return '{0:0} min' -f ($Seconds / 60)
}

function Show-HpvrProgress([string]$Activity, [int]$Index, [int]$Count, [string]$Name = '') {
    $status = "$Index of $Count" + $(if ($Name) { ": $Name" })
    Write-Progress -Activity $Activity -Status $status -PercentComplete (100.0 * $Index / $Count)
    if ($Index -ge $Count) { Write-Progress -Activity $Activity -Completed }
}

function Invoke-HpvrBatch([object[]]$Jobs, [int]$Limit, [string]$Activity, [switch]$Announce) {
    # Runs independent helper processes, at most $Limit at a time, and returns each job's output lines
    # in job order. The first failure stops the rest. A job has Executable, Arguments, Label and Name.
    $results = New-Object 'object[]' $Jobs.Count
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $running = [Collections.Generic.List[object]]::new()
    $next = 0; $done = 0
    try {
        while ($done -lt $Jobs.Count) {
            $finished = [Collections.Generic.List[object]]::new()
            if ($Limit -le 1) {
                $job = $Jobs[$next]
                $results[$next] = @(Invoke-HpvrChecked $job.Executable $job.Arguments $job.Label)
                $finished.Add([pscustomobject]@{ Name = $job.Name }); ++$next
            } else {
                while ($running.Count -lt $Limit -and $next -lt $Jobs.Count) {
                    $job = $Jobs[$next]
                    $info = [Diagnostics.ProcessStartInfo]::new($job.Executable, (Join-HpvrArguments $job.Arguments))
                    $info.UseShellExecute = $false; $info.CreateNoWindow = $true
                    $info.RedirectStandardOutput = $true; $info.RedirectStandardError = $true
                    $info.StandardOutputEncoding = [Console]::OutputEncoding
                    $process = [Diagnostics.Process]::Start($info)
                    $running.Add([pscustomobject]@{ Index = $next; Name = $job.Name; Label = $job.Label; Process = $process
                        Output = $process.StandardOutput.ReadToEndAsync(); Errors = $process.StandardError.ReadToEndAsync() })
                    ++$next
                }
                foreach ($item in @($running)) {
                    if (-not $item.Process.HasExited) { continue }
                    $item.Process.WaitForExit()
                    $text = $item.Output.Result; $errors = $item.Errors.Result
                    $code = $item.Process.ExitCode
                    $item.Process.Dispose()
                    $null = $running.Remove($item)
                    if ($code -ne 0) {
                        $tail = (@(($text + "`n" + $errors) -split '\r?\n' | Where-Object { $_.Trim() }) | Select-Object -Last 6) -join "`n"
                        throw "$($item.Label) failed (exit $code). No game has been launched.`n$tail"
                    }
                    $results[$item.Index] = @($text -split '\r?\n' | Where-Object { $_ -ne '' })
                    $finished.Add($item)
                }
                if ($finished.Count -eq 0) { Start-Sleep -Milliseconds 20; continue }
            }
            foreach ($item in $finished) {
                ++$done
                $elapsed = $clock.Elapsed.TotalSeconds
                $status = "$done of $($Jobs.Count): $($item.Name)"
                if ($done -lt $Jobs.Count -and $elapsed -gt 5) {
                    $status += ", about $(Format-HpvrDuration ($elapsed / $done * ($Jobs.Count - $done))) left"
                }
                if ($Announce) { Write-Host "  $status" }
                Write-Progress -Activity $Activity -Status $status -PercentComplete (100.0 * $done / $Jobs.Count)
            }
        }
    } finally {
        foreach ($item in $running) { try { $item.Process.Kill(); $item.Process.WaitForExit() } catch { } }
        Write-Progress -Activity $Activity -Completed
    }
    return ,$results
}

function Get-HpvrDataPermissionCommands([string[]]$RelativeFiles, [bool]$AppReadProbe = $false) {
    if ($RelativeFiles.Count -eq 0) { throw 'Cannot verify permissions for an empty import.' }
    $root = '/storage/emulated/0/Android/data/io.github.hpvr.quest/files/HP'
    $directories = @{ $root = $true }
    $files = @{}
    foreach ($relative in $RelativeFiles) {
        Assert-HpvrSafeRelative $relative
        if ($relative -cnotmatch '^(system|Maps|Textures|Sounds|Music|Cache)/(?!$)') {
            throw "Permission repair is limited to imported HP data: $relative"
        }
        $path = "$root/$relative"
        $files[$path] = $true
        for ($parent = $path.Substring(0, $path.LastIndexOf('/')); $parent.Length -gt $root.Length;
             $parent = $parent.Substring(0, $parent.LastIndexOf('/'))) {
            $directories[$parent] = $true
        }
    }
    # Hashing as shell does not prove the app can traverse shell-created folders.
    # Preserve existing owner/group modes; grant only read/traverse to others.
    # Windows PowerShell drops double quotes inside an argument of a program, so these commands have none.
    # An empty IFS and set -f keep a name with a blank (Textures/Harry Potter.utx) in one piece instead.
    $guard = "set -f; IFS=; test ! -L '/storage/emulated/0/Android/data/io.github.hpvr.quest' && test ! -L '/storage/emulated/0/Android/data/io.github.hpvr.quest/files' || exit 1; "
    foreach ($kind in @('directory', 'file')) {
        $paths = @(if ($kind -eq 'directory') { $directories.Keys | Sort-Object Length, { $_ } }
            else { $files.Keys | Sort-Object })
        for ($start = 0; $start -lt $paths.Count; $start += 24) {
            $end = [Math]::Min($start + 23, $paths.Count - 1)
            $quoted = ($paths[$start..$end] | ForEach-Object { "'$_'" }) -join ' '
            $operation = if ($kind -eq 'directory') { 'test -d $p && chmod o+rx $p' }
                else { 'test -f $p && chmod o+r $p' }
            $bits = if ($kind -eq 'directory') { '*[57]' } else { '*[4567]' }
            $body = 'for p in ' + $quoted + '; do test ! -L $p && ' + $operation +
                ' || exit 1; mode=$(stat -c %a $p) || exit 1; case $mode in ' + $bits +
                ') ;; *) echo DATA_PERMISSION_FAILURE: $p mode=$mode; exit 1 ;; esac; done'
            if ($AppReadProbe) {
                # Files that the app itself created on the headset cannot be changed here and do not need it.
                # The app then proves its access to every file.
                $operation = $operation -replace 'chmod (o\+rx?) \$p', '{ chmod $1 $$p 2>/dev/null || test ! -O $$p; }'
                $body = 'for p in ' + $quoted + '; do test ! -L $p && ' + $operation + ' || exit 1; done'
            }
            $guard + $body
        }
    }
}

function Set-HpvrDataPermissions([string]$Adb, [string[]]$DeviceArguments, [string[]]$RelativeFiles, [int]$VersionCode = 0) {
    $appReadProbe = $VersionCode -ge 72
    $commands = @(Get-HpvrDataPermissionCommands $RelativeFiles $appReadProbe)
    foreach ($command in $commands) {
        Invoke-HpvrChecked $Adb ($DeviceArguments + @('shell', $command)) 'Normalizing and verifying HP data permissions'
    }
    if ($appReadProbe) {
        for ($start = 0; $start -lt $RelativeFiles.Count; $start += 24) {
            $end = [Math]::Min($start + 23, $RelativeFiles.Count - 1)
            $batch = @($RelativeFiles[$start..$end])
            $paths = $batch -join '|'
            $command = "am broadcast --receiver-foreground --include-stopped-packages -n io.github.hpvr.quest/.ImportAccessReceiver -a io.github.hpvr.quest.VERIFY_DATA --es paths '$paths'"
            $output = @(& $Adb @DeviceArguments shell $command 2>&1)
            if ($LASTEXITCODE -ne 0 -or ($output -join "`n") -notmatch ('Broadcast completed: result=-1, data="HPVR_DATA_ACCESS=PASS files=' + $batch.Count + '"')) {
                throw 'The installed application cannot read the imported files. Data access verification failed; installation is not complete.'
            }
        }
        Write-Host "DATA_ACCESS=PASS files=$($RelativeFiles.Count) verifier=APP_UID vr_activity=NOT_STARTED"
    } else {
        Write-Host 'DATA_PERMISSIONS=PASS verifier=MODE_BITS. This older APK has no application-UID read probe.'
    }
}

function Get-HpvrApkSignerCode([string]$Apk) {
    # Android's short number for the signing certificate (Signature.hashCode), read from the APK signing
    # block, version 2 or 3. Returns nothing when the APK has no such block.
    $stream = [IO.File]::OpenRead($Apk)
    try {
        $reader = [IO.BinaryReader]::new($stream)
        $tail = [int][Math]::Min($stream.Length, 65557)
        $null = $stream.Seek(-$tail, [IO.SeekOrigin]::End)
        $bytes = $reader.ReadBytes($tail)
        $end = $tail - 22
        while ($end -ge 0 -and [BitConverter]::ToUInt32($bytes, $end) -ne 0x06054b50) { --$end }
        if ($end -lt 0) { return }
        $directory = [long][BitConverter]::ToUInt32($bytes, $end + 16)
        if ($directory -lt 32 -or $directory -gt $stream.Length) { return }
        $stream.Position = $directory - 24
        $size = $reader.ReadInt64()
        if ([Text.Encoding]::ASCII.GetString($reader.ReadBytes(16)) -cne 'APK Sig Block 42' -or $size -lt 32 -or $size -gt 16MB -or $size -gt $directory - 8) { return }
        $stream.Position = $directory - $size
        $block = $reader.ReadBytes([int]$size - 24)
    } finally { $stream.Dispose() }
    for ($at = 0; $at + 12 -le $block.Length; $at += 8 + [int][BitConverter]::ToInt64($block, $at)) {
        if ([BitConverter]::ToInt64($block, $at) -lt 4 -or [BitConverter]::ToInt64($block, $at) -gt $block.Length - $at - 8) { return }
        if ([BitConverter]::ToString($block, $at + 8, 4) -notin @('1A-87-09-71', 'C0-68-53-F0')) { continue }
        # Lengths of: all signers, first signer, its signed data, the digests; then all certificates, first certificate.
        $digests = $at + 24
        $certificate = $digests + 4 + [BitConverter]::ToInt32($block, $digests) + 4
        $length = [BitConverter]::ToInt32($block, $certificate)
        if ($length -le 0 -or $length -gt $block.Length - $certificate - 4) { return }
        [long]$code = 1
        for ($index = $certificate + 4; $index -lt $certificate + 4 + $length; ++$index) {
            $value = [int]$block[$index]
            if ($value -gt 127) { $value -= 256 }
            $code = ($code * 31 + $value) -band 4294967295L
        }
        return '{0:x}' -f $code
    }
}

function Assert-HpvrSameSigner([string]$Apk, [string]$PackageDump) {
    # Android refuses to update an app signed with another key. Say so now, not after all the preparation.
    if ($PackageDump -notmatch 'signatures=PackageSignatures\{[^}]*?\bsignatures:\[([0-9a-f]+)\]') { return }
    $installed = $Matches[1]
    $code = $null
    try { $code = Get-HpvrApkSignerCode $Apk } catch { }
    if ($code -and $code -cne $installed) {
        throw 'The Harry Potter VR app on this headset is signed with a different key, so Android will not update it. Nothing was changed. Do not uninstall it to get past this: that erases its saves. Contact the author about migration.'
    }
}

function Get-HpvrOwnedInput([string]$Root, [string]$Path) {
    $full = Get-HpvrFullPath $Path
    if (-not (Test-HpvrWithin $full $Root)) { throw "Owned-data dependency escapes the selected installation: $full" }
    Assert-HpvrNoLinks $full
    if (-not (Test-Path -LiteralPath $full -PathType Leaf)) { throw "Required owned game file is missing: $full" }
    $relative = Get-HpvrRelative $full $Root
    Assert-HpvrSafeRelative $relative
    $parts = $relative.Split('/')
    if ($parts.Count -ne 2) { throw "Unexpected owned-data layout: $relative" }
    $directories = @{ system = 'system'; maps = 'Maps'; textures = 'Textures'; sounds = 'Sounds'; music = 'Music' }
    $extensions = @{ system = @('.u', '.int'); maps = @('.unr'); textures = @('.utx'); sounds = @('.uax'); music = @('.umx') }
    $directory = $parts[0].ToLowerInvariant()
    if (-not $directories.ContainsKey($directory) -or $extensions[$directory] -notcontains [IO.Path]::GetExtension($parts[1]).ToLowerInvariant()) {
        throw "Not an allowed game-data package: $relative"
    }
    return [pscustomobject]@{ Source = $full; Relative = $directories[$directory] + '/' + $parts[1] }
}

function Assert-HpvrPcm([string]$Path, [int]$Channels) {
    if ($Channels -ne 1 -and $Channels -ne 2) { throw 'PCM channels must be 1 or 2.' }
    $file = Get-Item -LiteralPath $Path
    if ($file.Length -lt 960 -or $file.Length -gt 57600000 -or ($file.Length % (2 * $Channels)) -ne 0) {
        throw "Invalid decoded PCM size: $Path ($($file.Length) bytes)"
    }
    $data = [IO.File]::ReadAllBytes($file.FullName)
    foreach ($sampleByte in $data) { if ($sampleByte -ne 0) { return } }
    throw "Decoded audio is entirely silent: $Path"
}

function Get-HpvrMapInputs([string]$Root, [bool]$WithChallenge = $false, [bool]$WithBroom = $false, [bool]$WithCharms = $false, [bool]$WithReturn = $false,
                           [int[]]$LaterMaps = @()) {
    $names = @('Maps/Lev_Tut1.unr')
    if ($WithChallenge) { $names += 'Maps/Lev_Tut1b.unr' }
    if ($WithBroom) {
        if (-not $WithChallenge) { throw 'Broomstick Training requires the preceding challenge map.' }
        $names += 'Maps/Lev_Tut2.unr'
    }
    if ($WithCharms) {
        if (-not $WithBroom) { throw 'Charms requires the preceding broom map.' }
        $names += 'Maps/Lev_Tut3.unr'
    }
    if ($WithReturn) {
        if (-not $WithCharms) { throw 'Hogwarts Return requires the preceding Charms map.' }
        $names += 'Maps/Lev_Tut3b.unr'
    }
    # Maps 5 and later: exact table packages, in order.
    Assert-HpvrLaterMaps $LaterMaps $WithReturn
    $table = @(Get-HpvrReleaseMapTable)
    foreach ($map in $LaterMaps) { $names += $table[$map].Package }
    foreach ($name in $names) { Get-HpvrOwnedInput $Root (Join-Path $Root $name) }
}

function Get-HpvrDependencySet([string]$Root, [string]$GraphProbe, [bool]$WithChallenge = $false, [bool]$WithBroom = $false, [bool]$WithCharms = $false, [bool]$WithReturn = $false,
                               [int[]]$LaterMaps = @()) {
    $inputs = @{}
    $report = [Collections.Generic.List[string]]::new()
    $mapInputs = @(Get-HpvrMapInputs $Root $WithChallenge $WithBroom $WithCharms $WithReturn $LaterMaps)
    $jobs = @($mapInputs | ForEach-Object {
        [pscustomobject]@{ Executable = $GraphProbe; Arguments = @($Root, $_.Source); Label = 'Owned package dependency scan'; Name = $_.Relative }
    })
    $scans = Invoke-HpvrBatch $jobs (Get-HpvrWorkerCount 0.3 6) 'Finding the game files each level needs'
    for ($index = 0; $index -lt $mapInputs.Count; ++$index) {
        $mapInput = $mapInputs[$index]
        $lines = $scans[$index]
        $count = 0
        foreach ($line in $lines) {
            $report.Add([string]$line)
            # Package names may contain blanks: Lev2_HogFront and later maps import
            # Textures/"Harry Potter.utx".
            if ($line -match '^package=.+? kind=data path=(.+) version=\d+ direct_dependencies=\d+ native_companion=[01]$') {
                $inputFile = Get-HpvrOwnedInput $Root $Matches[1]
                $inputs[$inputFile.Relative] = $inputFile
                ++$count
            } elseif ($line -match '^package=.* kind=data ') {
                throw "Unrecognised owned dependency line for $($mapInput.Relative): $line"
            }
        }
        if ($count -lt 3 -or -not $inputs.ContainsKey($mapInput.Relative)) {
            throw "The owned dependency scan is incomplete for $($mapInput.Relative)."
        }
    }
    foreach ($relative in @(
        'system/HPBase.u', 'system/HarryPotter.u', 'system/HPMenu.u', 'system/HPParticle.u', 'system/HProps.u', 'system/HPSounds.u',
        'system/hpmenu.int', 'system/hpdialog.int', 'Textures/MenuArt.utx', 'Textures/StoryBookTest.utx',
        'Sounds/AllDialog.uax', 'Sounds/Magic_sfx.uax', 'Sounds/Ambient.uax',
        'Sounds/Menu_sfx.uax', 'Sounds/Hub1_sfx.uax',
        'Music/JS_HP_Title_Screen_v2.umx', 'Music/JS_StoryBook_v2_mx.umx',
        'Music/JS_Opening_Castle_Fly_Through_mx.umx', 'Music/happy_hogwarts_mxlp1.umx')) {
        $inputFile = Get-HpvrOwnedInput $Root (Join-Path $Root $relative)
        $inputs[$inputFile.Relative] = $inputFile
    }
    if ($WithCharms) {
        # Padlock sparkles load this by name; no map import table references it.
        $inputFile = Get-HpvrOwnedInput $Root (Join-Path $Root 'Textures/HP_FX.utx')
        $inputs[$inputFile.Relative] = $inputFile
    }
    # The level name and objective page (Dobby.int), help popups on every map (pickup.int) and the last
    # Folio Magi page (pickup2.int). The game runs without them, so an edition that lacks one still installs.
    foreach ($relative in @('system/Dobby.int', 'system/pickup.int', 'system/pickup2.int')) {
        if (-not (Test-Path -LiteralPath (Join-Path $Root $relative) -PathType Leaf)) { continue }
        $inputFile = Get-HpvrOwnedInput $Root (Join-Path $Root $relative)
        $inputs[$inputFile.Relative] = $inputFile
    }
    if ($WithReturn) {
        # Owl letters are loaded by filename, outside the map's package graph.
        $inputFile = Get-HpvrOwnedInput $Root (Join-Path $Root 'system/pickup.int')
        $inputs[$inputFile.Relative] = $inputFile
    }
    $table = @(Get-HpvrReleaseMapTable)
    foreach ($map in $LaterMaps) {
        foreach ($relative in $table[$map].Extras) {
            $inputFile = Get-HpvrOwnedInput $Root (Join-Path $Root $relative)
            $inputs[$inputFile.Relative] = $inputFile
        }
    }
    return [pscustomobject]@{ Inputs = @($inputs.Values | Sort-Object Relative); Report = @($report) }
}

function Get-HpvrClipHash([string]$Path) {
    # Get-FileHash costs several milliseconds per call, which adds up over thousands of small clips.
    if (-not $script:HpvrSha256) { $script:HpvrSha256 = [Security.Cryptography.SHA256CryptoServiceProvider]::new() }
    return [BitConverter]::ToString($script:HpvrSha256.ComputeHash([IO.File]::ReadAllBytes($Path)))
}

function Get-HpvrFrontendAudioPlan([string]$Root, [string]$FrontendProbe, [string]$EncodedRoot,
                                  [string]$ReportRoot, [bool]$WithChallenge = $false, [bool]$WithBroom = $false, [bool]$WithCharms = $false, [bool]$WithReturn = $false,
                                  [int[]]$LaterMaps = @(), [bool]$WithWorldAudio = $false) {
    if ($WithBroom -and -not $WithChallenge) { throw 'Broomstick audio requires the preceding challenge map.' }
    if ($WithCharms -and -not $WithBroom) { throw 'Charms audio requires the preceding broom map.' }
    $plan = @{}
    # PCVR has no runtime MPEG decoder: also plan the MPEG world-audio clips
    # (doors, movers, positional loops). Quest decodes them on the headset, so its plan is unchanged.
    # Older release probes accept --challenge; the three-map probe supports --map.
    if ($WithReturn -and -not $WithCharms) { throw 'Hogwarts Return audio requires the preceding Charms map.' }
    Assert-HpvrLaterMaps $LaterMaps $WithReturn
    # One probe pass per release map: each pass decodes that map's cue list (dialogue,
    # music, authored sounds) into the shared pre-decoded audio cache.
    $passes = if ($WithReturn) { @(0, 1, 2, 3, 4) + @($LaterMaps) } elseif ($WithCharms) { @(0, 1, 2, 3) } elseif ($WithBroom) { @(0, 1, 2) } else { @(-1) }
    $jobs = @(foreach ($map in $passes) {
        $passRoot = if ($map -lt 0) { $EncodedRoot } else { Join-Path $ReportRoot "encoded-map-$map" }
        Assert-HpvrNoLinks $passRoot
        $arguments = @($Root, $passRoot)
        if ($map -ge 0) { $arguments += @('--map', [string]$map) }
        elseif ($WithChallenge) { $arguments += '--challenge' }
        if ($WithWorldAudio) { $arguments += '--world-audio' }
        [pscustomobject]@{ Executable = $FrontendProbe; Arguments = $arguments; Label = 'Owned frontend/audio extraction'
            Name = $(if ($map -lt 0) { 'speech and music' } else { "level $map" }); PassRoot = $passRoot; Map = $map }
    })
    $reports = Invoke-HpvrBatch $jobs (Get-HpvrWorkerCount 0.8 6) 'Finding speech, music and sounds'
    Assert-HpvrNoLinks $EncodedRoot
    $hashes = @{}
    for ($pass = 0; $pass -lt $jobs.Count; ++$pass) {
        $map = $jobs[$pass].Map
        $passRoot = $jobs[$pass].PassRoot
        Show-HpvrProgress 'Collecting speech, music and sounds' ($pass + 1) $jobs.Count $jobs[$pass].Name
        $report = Join-Path $ReportRoot $(if ($map -lt 0) { 'frontend-report.txt' } else { "frontend-$map-report.txt" })
        Assert-HpvrNoLinks $report
        $reports[$pass] | Set-Content -LiteralPath $report -Encoding UTF8
        # The whole path is checked once per level, and each clip file on its own below.
        $planPath = Join-Path $passRoot 'audio-plan.tsv'
        Assert-HpvrNoLinks $planPath
        $passPlan = @{}
        foreach ($line in (Get-Content -LiteralPath $planPath)) {
            # Music names may contain '-' (Lev2_fire1: JS_GreenCauldron-24, HogwartsDark-28).
            if ($line -notmatch '^([A-Za-z0-9_][A-Za-z0-9_-]*\.[0-9a-f]{8}(\.stereo)?\.s16)\t([12])$') {
                throw 'Invalid frontend audio conversion plan.'
            }
            $key = $Matches[1]
            $channels = [int]$Matches[3]
            if (($key.Contains('.stereo.')) -ne ($channels -eq 2) -or
                ($plan.ContainsKey($key) -and $plan[$key] -ne $channels) -or $passPlan.ContainsKey($key)) {
                throw "Conflicting or duplicate audio plan: $key"
            }
            $source = Join-Path $passRoot ($key + '.mp2')
            $destination = Join-Path $EncodedRoot ($key + '.mp2')
            if (Test-HpvrLink (Get-Item -LiteralPath $source -Force)) { throw "Symbolic links/junctions are not accepted: $source" }
            $sourceHash = Get-HpvrClipHash $source
            if ($source -ne $destination -and -not $hashes.ContainsKey($key)) {
                if (Test-Path -LiteralPath $destination) { throw "Unexpected encoded audio file: $destination" }
                # Both folders are private and on one drive, so the first copy of a clip is only renamed.
                Move-Item -LiteralPath $source -Destination $destination
                $hashes[$key] = Get-HpvrClipHash $destination
                if ($hashes[$key] -ne $sourceHash) { throw "Encoded audio changed or failed to move: $key" }
            } elseif ($source -ne $destination -and $hashes[$key] -ne $sourceHash) {
                throw "Conflicting encoded audio source: $key"
            }
            $plan[$key] = $channels
            $passPlan[$key] = $channels
        }
        if ($passPlan.Count -lt 20) { throw "The frontend audio plan is incomplete for pass $map." }
        # Every clip of this pass is now in the shared folder; free its private copy.
        if ($passRoot -ne $EncodedRoot -and (Test-HpvrWithin $passRoot $ReportRoot)) { Remove-Item -LiteralPath $passRoot -Recurse -Force }
    }
    return $plan
}

function Add-HpvrSupplementalAudioPlan([string]$Root, [string]$SoundProbe, [string]$EncodedRoot, [hashtable]$Plan) {
    $clips = @(
        @('AllDialog.uax', '111DumbledoreInfo1'), @('AllDialog.uax', '111DumbledoreInfo2'),
        @('AllDialog.uax', '111DumbledoreInfo3'), @('AllDialog.uax', '111DumbledoreInfo4'),
        @('AllDialog.uax', 'Dumbledore_01'), @('Magic_sfx.uax', 'spell_tracing_loop'),
        @('Magic_sfx.uax', 'wand_ready_loop'), @('Magic_sfx.uax', 'spell_cast'), @('Magic_sfx.uax', 'flipendo_no')
    )
    foreach ($clip in $clips) {
        $temporaryMpeg = Join-Path $EncodedRoot ($clip[1] + '.extra.mp2')
        Assert-HpvrNoLinks $temporaryMpeg
        $package = Get-HpvrOwnedInput $Root (Join-Path $Root ('Sounds/' + $clip[0]))
        $report = @(Invoke-HpvrChecked $SoundProbe @($package.Source, '--export-mpeg', $clip[1], $temporaryMpeg) 'Owned intro/wand audio extraction')
        $names = @($report | Where-Object { $_ -match '^cache_name=[A-Za-z0-9_]+\.[0-9a-f]{8}\.s16$' })
        if ($names.Count -ne 1) { throw "Missing source fingerprint for $($clip[1])" }
        $key = $names[0].Substring(11)
        $encoded = Join-Path $EncodedRoot ($key + '.mp2')
        Assert-HpvrNoLinks $encoded
        if (Test-Path -LiteralPath $encoded) {
            if ((Get-FileHash -LiteralPath $encoded).Hash -ne (Get-FileHash -LiteralPath $temporaryMpeg).Hash) { throw "Conflicting encoded source: $key" }
        } else { Copy-Item -LiteralPath $temporaryMpeg -Destination $encoded }
        $Plan[$key] = 1
    }
}

function Get-HpvrScenePreparationTool([string]$Root, $Release, [switch]$Skip) {
    if (-not $Release.PSObject.Properties['preparedSceneVersion']) {
        Write-Host 'This older release has no prepared-scene tool. Packages and audio will be imported; geometry will still be prepared on the headset.'
        return $null
    }
    if ($Release.preparedSceneVersion -ne 1 -or -not $Release.PSObject.Properties['versionCode'] -or $Release.versionCode -lt 43) {
        throw 'Prepared scenes require a matching version 43 or newer release.'
    }
    $relative = 'tools/hpvr_quest_prepare_assets.exe'
    $entry = @($Release.files | Where-Object { $_.path -ceq $relative })
    $tool = Join-Path $Root $relative
    Assert-HpvrNoLinks $tool
    if ($entry.Count -ne 1 -or -not (Test-Path -LiteralPath $tool -PathType Leaf) -or
        (Get-FileHash -LiteralPath $tool -Algorithm SHA256).Hash -ne $entry[0].sha256) {
        throw 'The prepared-scene tool is missing, unverified or changed. Extract the complete matching release again.'
    }
    if ($Skip) {
        Write-Host 'Scene preparation explicitly skipped. Loading will be slower because the headset must rebuild geometry.'
        return $null
    }
    return $tool
}

function Invoke-HpvrScenePreparation([string]$Tool, [string]$StagedGame, [string]$OwnedRoot,
                                    [string]$ReleaseRoot, [string]$ReportRoot, [bool]$WithChallenge = $false,
                                    [bool]$WithBroom = $false, [bool]$WithCharms = $false, [bool]$WithReturn = $false,
                                    [int[]]$LaterMaps = @(), $CompanionJob = $null) {
    if ([string]::IsNullOrWhiteSpace($Tool)) { return }
    $stage = Get-HpvrFullPath $StagedGame
    $reports = Get-HpvrFullPath $ReportRoot
    # The tool only reads the isolated HP copy and writes a private sibling.
    # Never pass the original installation or release directory to it.
    if ($stage -ne (Get-HpvrFullPath (Join-Path $reports 'HP')) -or
        (Test-HpvrWithin $stage $OwnedRoot) -or (Test-HpvrWithin $stage $ReleaseRoot) -or
        (Test-HpvrWithin $OwnedRoot $stage) -or (Test-HpvrWithin $ReleaseRoot $stage) -or
        (Test-HpvrWithin $reports $OwnedRoot) -or (Test-HpvrWithin $reports $ReleaseRoot)) {
        throw 'Scene preparation must use the isolated private HP staging directory.'
    }
    foreach ($path in @($Tool, $stage, $reports)) { Assert-HpvrNoLinks $path }
    $null = @(Get-HpvrMapInputs $stage $WithChallenge $WithBroom $WithCharms $WithReturn $LaterMaps)
    $output = Join-Path $reports 'PreparedScenes'
    $stagedCache = Join-Path $stage 'Cache\Scenes'
    if (Test-HpvrWithin $output $stage) { throw 'Native scene preparation output must be outside its game-input tree.' }
    foreach ($folder in @($output, $stagedCache)) { Assert-HpvrNoLinks $folder }
    New-Item -ItemType Directory -Path $output, $stagedCache -Force | Out-Null
    $maps = @(0)
    if ($WithChallenge) { $maps += 1 }
    if ($WithBroom) { $maps += 2 }
    if ($WithCharms) { $maps += 3 }
    if ($WithReturn) { $maps += 4 }
    $maps += @($LaterMaps)
    $expected = @($maps | ForEach-Object { "map-$_.hpvc" })
    foreach ($folder in @($output, $stagedCache)) {
        foreach ($item in @(Get-ChildItem -LiteralPath $folder -Force)) {
            Assert-HpvrNoLinks $item.FullName
            if ($item.PSIsContainer -or $item.Name -notin $expected) { throw "Unexpected private scene-cache entry: $($item.Name)" }
        }
    }
    $entries = [Collections.Generic.List[object]]::new()
    $table = @(Get-HpvrReleaseMapTable)
    $workers = Get-HpvrWorkerCount 1.5 8
    Write-Host "Preparing $($maps.Count) level(s) on this PC, $workers at a time, so the game can load them quickly. No game is being launched."
    $jobs = @(foreach ($map in $maps) {
        [pscustomobject]@{ Executable = $Tool; Arguments = @($stage, '--output', $output, '--map', [string]$map)
            Label = "Level $map scene preparation"; Name = "level $map, $($table[$map].Title)"; Map = $map }
    })
    if ($CompanionJob) {
        # An independent check that takes as long as a level; it starts first and runs beside them.
        $cooked = Invoke-HpvrBatch (@($CompanionJob) + $jobs) $workers 'Preparing levels' -Announce
        $cooked[0] | Set-Content -LiteralPath $CompanionJob.Report -Encoding UTF8
        $cooked = @($cooked | Select-Object -Skip 1)
    } else { $cooked = Invoke-HpvrBatch $jobs $workers 'Preparing levels' -Announce }
    for ($index = 0; $index -lt $jobs.Count; ++$index) {
        $map = $jobs[$index].Map
        $report = Join-Path $reports "prepared-scene-$map.txt"
        Assert-HpvrNoLinks $report
        $cooked[$index] | Set-Content -LiteralPath $report -Encoding UTF8
        $cache = Join-Path $output "map-$map.hpvc"
        Assert-HpvrNoLinks $cache
        if (-not (Test-Path -LiteralPath $cache -PathType Leaf) -or (Get-Item -LiteralPath $cache).Length -lt 32) {
            throw "Scene preparation did not produce a complete map-$map.hpvc."
        }
        $jobs[$index].Arguments += '--verify'
        $jobs[$index].Label = "Level $map prepared-scene verification"
    }
    Write-Host "Checking the prepared levels, $workers at a time."
    $verified = Invoke-HpvrBatch $jobs $workers 'Checking prepared levels'
    for ($index = 0; $index -lt $jobs.Count; ++$index) {
        $map = $jobs[$index].Map
        Show-HpvrProgress 'Storing the prepared levels' ($index + 1) $jobs.Count "level $map"
        $verifyReport = Join-Path $reports "prepared-scene-$map-verify.txt"
        Assert-HpvrNoLinks $verifyReport
        $verified[$index] | Set-Content -LiteralPath $verifyReport -Encoding UTF8
        $cache = Join-Path $output "map-$map.hpvc"
        Assert-HpvrNoLinks $cache
        # Only verified exact outputs may enter the transferable game tree.
        $verifiedHash = (Get-FileHash -LiteralPath $cache -Algorithm SHA256).Hash
        $destination = Join-Path $stagedCache "map-$map.hpvc"
        Assert-HpvrNoLinks $destination
        # Same folder tree, so this is a rename and needs no second copy on the disk.
        Move-Item -LiteralPath $cache -Destination $destination -Force
        if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $verifiedHash) {
            throw "Verified scene cache changed or failed to move: map-$map.hpvc"
        }
        $entries.Add([pscustomobject]@{
            path = "Cache/Scenes/map-$map.hpvc"
            sha256 = $verifiedHash
            bytes = (Get-Item -LiteralPath $destination).Length
        })
    }
    if (@(Get-ChildItem -LiteralPath $output -Force).Count) { throw 'Prepared scene-cache inventory does not match the selected levels.' }
    $actual = @(Get-ChildItem -LiteralPath $stagedCache -Force)
    if ($actual.Count -ne $expected.Count) { throw 'Prepared scene-cache inventory does not match the selected levels.' }
    foreach ($item in $actual) {
        Assert-HpvrNoLinks $item.FullName
        if ($item.PSIsContainer -or $item.Name -notin $expected) { throw "Unexpected prepared scene-cache entry: $($item.Name)" }
    }
    return $entries.ToArray()
}

function Assert-HpvrFreeSpace([string]$Path, [double]$Gigabytes, [string]$Purpose) {
    # Network folders have no drive information; the copy itself reports a full disk there.
    $root = [IO.Path]::GetPathRoot((Get-HpvrFullPath $Path))
    if ($root -notmatch '^[A-Za-z]:\\$') { return }
    $free = [IO.DriveInfo]::new($root).AvailableFreeSpace / 1GB
    if ($free -lt $Gigabytes) {
        throw ('{0} needs about {1:0.#} GB free on drive {2}, but only {3:0.#} GB is free. Free some space, or pass -WorkRoot with a folder on another drive.' -f
            $Purpose, $Gigabytes, $root.Substring(0, 2), $free)
    }
}

$script:HpvrWorkers = $Workers
$script:HpvrSha256 = $null
if ($LibraryOnly) { return }

$installClock = [Diagnostics.Stopwatch]::StartNew()
Write-Host 'Harry Potter VR installer (revision 10).'

if ($PromptForGamePath -and [string]::IsNullOrWhiteSpace($GamePath)) {
    $GamePath = Read-Host 'Folder of your installed US PC game'
}
$GamePath = Get-HpvrTypedPath $GamePath
if ([string]::IsNullOrWhiteSpace($GamePath)) {
    throw 'Pass -GamePath with the folder of your own installed US PC game, for example -GamePath "C:\Program Files\HP".'
}
$bundleRoot = Get-HpvrFullPath $(if (-not [string]::IsNullOrWhiteSpace($ReleaseRoot)) { $ReleaseRoot }
    elseif (Test-Path -LiteralPath (Join-Path $PSScriptRoot '../release-manifest.json')) { Join-Path $PSScriptRoot '..' }
    else { $PSScriptRoot })
Assert-HpvrNoLinks $bundleRoot
$ownedRoot = Get-HpvrFullPath $GamePath
Assert-HpvrNoLinks $ownedRoot
if (-not (Test-Path -LiteralPath $ownedRoot -PathType Container)) { throw "GamePath is not a folder: $ownedRoot" }
if (Test-HpvrWithin $bundleRoot $ownedRoot) { throw 'Keep the release folder outside the original game installation.' }
$release = Read-HpvrReleaseManifest $bundleRoot
$releaseIsPcvr = $release.packageName -eq 'io.github.hpvr.pcvr'
if ($releaseIsPcvr -and $Platform -ne 'PCVR') { throw 'This is the PCVR release. Run INSTALL-PCVR.bat (or pass -Platform PCVR).' }
if ($Platform -eq 'PCVR' -and -not $release.PSObject.Properties['executable']) { throw 'This is the Quest release. It has no PC VR build: download a release with INSTALL-PCVR.bat.' }
$selectedMapIds = @(Get-HpvrReleaseMapIds $release -IncludeChallenge:$IncludeChallenge)
$withChallenge = $selectedMapIds -contains 1
$withBroom = $selectedMapIds -contains 2
$withCharms = $selectedMapIds -contains 3
$withReturn = $selectedMapIds -contains 4
# Every map after Hogwarts Return, starting with Hogwarts Grounds (5).
[int[]]$laterMapIds = @($selectedMapIds | Where-Object { $_ -ge 5 })
$null = @(Get-HpvrMapInputs $ownedRoot $withChallenge $withBroom $withCharms $withReturn $laterMapIds)
Write-Host "Installing $($selectedMapIds.Count) level(s) for $(if ($Platform -eq 'PCVR') { 'PC VR' } else { 'Quest' })."
$toolsRoot = Join-Path $bundleRoot 'tools'
$frontendProbe = Join-Path $toolsRoot 'hpvr_quest_frontend_probe.exe'
$soundProbe = Join-Path $toolsRoot 'hpvr_hp1_sound_probe.exe'
$graphProbe = Join-Path $toolsRoot 'hpvr_hp1_package_graph.exe'
$sceneProbe = Join-Path $toolsRoot 'hpvr_quest_intro_probe.exe'
$scenePreparationTool = Get-HpvrScenePreparationTool $bundleRoot $release -Skip:$SkipScenePreparation
Assert-HpvrToolShipsMaps (Get-HpvrScenePreparationTool $bundleRoot $release) $selectedMapIds

$ffmpegCandidates = @()
if ($env:ProgramFiles) { $ffmpegCandidates += Join-Path $env:ProgramFiles 'ffmpeg\bin\ffmpeg.exe' }
$ffmpeg = Get-HpvrFfmpeg $FfmpegPath $ffmpegCandidates -NoDownload:$NoToolDownload

# Validate the device before doing potentially lengthy conversion, except for explicit offline preparation.
$adb = $null
$deviceArgs = @()
if (-not $PrepareOnly -and $Platform -eq 'Quest') {
    $adbCandidates = @()
    if ($env:ANDROID_SDK_ROOT) { $adbCandidates += Join-Path $env:ANDROID_SDK_ROOT 'platform-tools\adb.exe' }
    if ($env:ANDROID_HOME) { $adbCandidates += Join-Path $env:ANDROID_HOME 'platform-tools\adb.exe' }
    if ($env:LOCALAPPDATA) { $adbCandidates += Join-Path $env:LOCALAPPDATA 'Android\Sdk\platform-tools\adb.exe' }
    $adb = Get-HpvrAdb $AdbPath $adbCandidates -NoDownload:$NoToolDownload
    $deviceOutput = @(& $adb devices)
    if ($LASTEXITCODE -ne 0) { throw 'ADB device enumeration failed.' }
    $devices = @($deviceOutput | Where-Object { $_ -match '^([^\s]+)\s+device\s*$' } | ForEach-Object { ($_ -split '\s+')[0] })
    if ([string]::IsNullOrWhiteSpace($DeviceSerial)) {
        if ($devices.Count -ne 1) { throw "Expected one authorized headset, found $($devices.Count). Enable developer mode and accept USB debugging, or pass -DeviceSerial." }
        $DeviceSerial = $devices[0]
    }
    if ($devices -notcontains $DeviceSerial -or $DeviceSerial -notmatch '^[A-Za-z0-9._:-]+$') { throw 'The selected headset is not connected and authorized.' }
    $deviceArgs = @('-s', $DeviceSerial)
    Assert-HpvrSameSigner (Join-Path $bundleRoot $release.apk) (@(& $adb @deviceArgs shell dumpsys package $release.packageName) -join "`n")
}

if ([string]::IsNullOrWhiteSpace($WorkRoot)) {
    if (-not $env:LOCALAPPDATA) { throw 'LOCALAPPDATA is unavailable. Supply -WorkRoot outside the release and game directories.' }
    $WorkRoot = Join-Path $env:LOCALAPPDATA 'HPVR\PrivateData'
}
$privateRoot = Get-HpvrFullPath $WorkRoot
Assert-HpvrNoLinks $privateRoot
if ((Test-HpvrWithin $privateRoot $bundleRoot) -or (Test-HpvrWithin $privateRoot $ownedRoot)) {
    throw 'Private working data must be outside both the release folder and the original game installation.'
}
# Measured with all 30 levels: the working folder ends at 2.8 GB, which is also its largest size.
Assert-HpvrFreeSpace $privateRoot ([Math]::Max(1.0, 0.12 * $selectedMapIds.Count)) 'Preparing your game data'
$privateRun = Join-Path $privateRoot ('import-' + [DateTime]::UtcNow.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $privateRun | Out-Null
$stagedGame = Join-Path $privateRun 'HP'
$audioCache = Join-Path $stagedGame 'Cache\Audio'
$encodedRoot = Join-Path $privateRun 'encoded-private'
New-Item -ItemType Directory -Path $audioCache, $encodedRoot | Out-Null
Write-Host "Private working data: $privateRun"
Write-Host 'Original installation is read-only. No proprietary data will be added to the release directory.'

# One selection drives package closure, audio, and prepared scenes together.
$dependencies = Get-HpvrDependencySet $ownedRoot $graphProbe $withChallenge $withBroom $withCharms $withReturn $laterMapIds
$dependencies.Report | Set-Content -LiteralPath (Join-Path $privateRun 'dependency-report.txt') -Encoding UTF8
$ownedInputs = $dependencies.Inputs

$privateManifest = [Collections.Generic.List[object]]::new()
foreach ($entry in $ownedInputs) {
    Show-HpvrProgress 'Copying the game files' ($privateManifest.Count + 1) $ownedInputs.Count $entry.Relative
    $target = Join-Path $stagedGame $entry.Relative
    New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($target)) -Force | Out-Null
    $before = (Get-FileHash -LiteralPath $entry.Source -Algorithm SHA256).Hash
    Copy-Item -LiteralPath $entry.Source -Destination $target
    if ((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne $before -or
        (Get-FileHash -LiteralPath $entry.Source -Algorithm SHA256).Hash -ne $before) {
        throw "The owned file changed or did not copy correctly: $($entry.Relative)"
    }
    $privateManifest.Add([pscustomobject]@{ path = $entry.Relative; sha256 = $before; bytes = (Get-Item -LiteralPath $target).Length })
}
Write-Host "Staged $($ownedInputs.Count) required game-data files; no EXE, DLL, user config, or save was copied."
Write-Host 'Finding the speech, music and sounds of every level. This takes several minutes.'

# The probe enumerates the same original audio sources as each runtime level.
$plan = Get-HpvrFrontendAudioPlan $stagedGame $frontendProbe $encodedRoot $privateRun $withChallenge $withBroom $withCharms $withReturn $laterMapIds ($Platform -eq 'PCVR')

Add-HpvrSupplementalAudioPlan $stagedGame $soundProbe $encodedRoot $plan

$audioKeys = @($plan.Keys | Sort-Object)
Write-Host "Converting $($audioKeys.Count) music, speech and sound clips."
$audioJobs = @(foreach ($key in $audioKeys) {
    [pscustomobject]@{ Executable = $ffmpeg; Label = "Audio decoding of $key"; Name = $key
        Arguments = @('-nostdin', '-hide_banner', '-loglevel', 'error', '-y', '-i', (Join-Path $encodedRoot ($key + '.mp2')),
            '-f', 's16le', '-acodec', 'pcm_s16le', '-ac', [string]$plan[$key], '-ar', '48000', (Join-Path $audioCache $key)) }
})
$null = Invoke-HpvrBatch $audioJobs (Get-HpvrWorkerCount 0.2 12) 'Converting original music and speech'
$index = 0
foreach ($key in $audioKeys) {
    if (++$index % 25 -eq 0 -or $index -eq $audioKeys.Count) { Show-HpvrProgress 'Checking the converted clips' $index $audioKeys.Count }
    $pcm = Join-Path $audioCache $key
    Assert-HpvrPcm $pcm $plan[$key]
    $privateManifest.Add([pscustomobject]@{ path = 'Cache/Audio/' + $key; sha256 = (Get-FileHash -LiteralPath $pcm -Algorithm SHA256).Hash; bytes = (Get-Item -LiteralPath $pcm).Length })
}

# Conversion can take several minutes. Recheck the helper immediately before
# execution, rather than relying only on the manifest check at installer start.
if ($scenePreparationTool) { $scenePreparationTool = Get-HpvrScenePreparationTool $bundleRoot $release }
# A detailed check of the first level and its audio, without launching the game.
$firstLevelCheck = [pscustomobject]@{ Executable = $sceneProbe; Arguments = @($stagedGame, $audioCache); Label = 'Staged scene/audio validation'
    Name = 'check of the first level'; Report = Join-Path $privateRun 'scene-report.txt' }
$preparedScenes = @(Invoke-HpvrScenePreparation $scenePreparationTool $stagedGame $ownedRoot $bundleRoot $privateRun $withChallenge $withBroom $withCharms $withReturn $laterMapIds $firstLevelCheck)
foreach ($entry in $preparedScenes) { $privateManifest.Add($entry) }
if (-not $scenePreparationTool) {
    Write-Host 'Checking the first level. This takes a few minutes.'
    Invoke-HpvrChecked $sceneProbe $firstLevelCheck.Arguments $firstLevelCheck.Label | Set-Content -LiteralPath $firstLevelCheck.Report -Encoding UTF8
}
$privateManifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $privateRun 'PRIVATE-owned-data-manifest.json') -Encoding UTF8
$dataGigabytes = ($privateManifest | Measure-Object -Property bytes -Sum).Sum / 1GB
Write-Host ('Your game data is ready: {0:0.0} GB in {1} files, prepared in {2}.' -f $dataGigabytes, $privateManifest.Count, (Format-HpvrDuration $installClock.Elapsed.TotalSeconds))
if ($PrepareOnly) {
    Write-Host "PREPARE=PASS files=$($privateManifest.Count) audio_clips=$($plan.Count) prepared_scenes=$($preparedScenes.Count) private_path=$privateRun"
    Write-Host 'APK_INSTALL=NOT_PERFORMED DATA_PUSH=NOT_PERFORMED APP_LAUNCH=NOT_PERFORMED'
    return
}

if ($Platform -eq 'PCVR') {
    # The PCVR game reads %LOCALAPPDATA%\HPVR\PCVR\HP; saves live beside it in files\SaveGames.
    if ([string]::IsNullOrWhiteSpace($PcvrDataRoot)) {
        if (-not $env:LOCALAPPDATA) { throw 'LOCALAPPDATA is unavailable. Pass -PcvrDataRoot.' }
        $PcvrDataRoot = Join-Path $env:LOCALAPPDATA 'HPVR\PCVR\HP'
    }
    $pcvrRoot = Get-HpvrFullPath $PcvrDataRoot
    Assert-HpvrNoLinks $pcvrRoot
    if ((Test-HpvrWithin $pcvrRoot $bundleRoot) -or (Test-HpvrWithin $pcvrRoot $ownedRoot) -or (Test-HpvrWithin $ownedRoot $pcvrRoot)) {
        throw 'The PCVR data folder must be outside both the release folder and the original game installation.'
    }
    # Files are moved from the working folder, so only another drive needs the space a second time.
    $sameDrive = [IO.Path]::GetPathRoot($pcvrRoot) -eq [IO.Path]::GetPathRoot($privateRun)
    if (-not $sameDrive) { Assert-HpvrFreeSpace $pcvrRoot $dataGigabytes 'Installing the PC VR game data' }
    New-Item -ItemType Directory -Path $pcvrRoot -Force | Out-Null
    # Replace earlier prepared caches so an older cook is never adopted.
    foreach ($cacheFolder in @('Cache\Scenes', 'Cache\Audio')) {
        $old = Join-Path $pcvrRoot $cacheFolder
        if (Test-Path -LiteralPath $old) {
            Assert-HpvrNoLinks $old
            Get-ChildItem -LiteralPath $old -File -Force | Where-Object { $_.Extension -in @('.hpvc', '.s16') } | Remove-Item -Force
        }
    }
    $index = 0
    foreach ($entry in $privateManifest) {
        ++$index
        Assert-HpvrSafeRelative $entry.path
        $local = Join-Path $stagedGame $entry.path
        if ((Get-FileHash -LiteralPath $local -Algorithm SHA256).Hash -ne $entry.sha256) { throw "Prepared data changed: $($entry.path)" }
        $destination = Join-Path $pcvrRoot $entry.path
        Write-Progress -Activity 'Installing your game data for PCVR' -Status "$index / $($privateManifest.Count): $($entry.path)" -PercentComplete (100.0 * $index / $privateManifest.Count)
        New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($destination)) -Force | Out-Null
        if ($KeepWorkingData) { Copy-Item -LiteralPath $local -Destination $destination -Force }
        else { Move-Item -LiteralPath $local -Destination $destination -Force }
        if ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $entry.sha256) {
            throw "PCVR data verification failed: $($entry.path). Re-run the installer to retry. Saves have not been touched."
        }
    }
    Write-Progress -Activity 'Installing your game data for PCVR' -Completed
    if ($KeepWorkingData) { Write-Host "Working folder kept: $privateRun" } else { Remove-Item -LiteralPath $privateRun -Recurse -Force }
    Write-Host "INSTALL=PASS PLATFORM=PCVR files=$($privateManifest.Count) audio_clips=$($plan.Count) prepared_scenes=$($preparedScenes.Count) data=$pcvrRoot"
    Write-Host 'APP_LAUNCH=NOT_PERFORMED. Start SteamVR, Meta Horizon Link or Virtual Desktop, then run PLAY-PCVR.bat.'
    Write-Host 'Do not upload or redistribute the HP data folder or its caches.'
    return
}

# A full headset makes the transfer fail half-way, so say it early. Replaced files give space back,
# which is why this is only a warning.
$freeText = (@(& $adb @deviceArgs shell 'df -k /storage/emulated/0') -join "`n")
if ($LASTEXITCODE -eq 0 -and $freeText -match '(?m)\s\d+\s+\d+\s+(\d+)\s+\d+%' -and [double]$Matches[1] / 1MB -lt $dataGigabytes) {
    Write-Warning ('The headset has {0:0.0} GB free and the game data takes {1:0.0} GB. A first install needs more free space; an update reuses the space of the old files.' -f ([double]$Matches[1] / 1MB), $dataGigabytes)
}

# Hashes are corruption checks, not a substitute for obtaining the kit from a trusted author.
# Android verifies the signed APK and rejects a different installed signing certificate.
$apk = Join-Path $bundleRoot $release.apk
$apkEntry = @($release.files | Where-Object { $_.path -eq $release.apk })[0]
if ((Get-FileHash -LiteralPath $apk -Algorithm SHA256).Hash -ne $apkEntry.sha256) { throw 'APK changed during preparation.' }
Write-Host 'Installing the signed APK in place. Existing saves/settings are not intentionally modified.'
& $adb @deviceArgs install --no-incremental -r $apk
if ($LASTEXITCODE -ne 0) {
    throw 'APK installation failed. If Android reports UPDATE_INCOMPATIBLE, an older build uses a different signing key. Nothing is uninstalled or erased automatically. Contact the author about migration before removing the old app.'
}
$installedPaths = @(& $adb @deviceArgs shell pm path $release.packageName)
if ($LASTEXITCODE -ne 0 -or $installedPaths.Count -ne 1 -or $installedPaths[0] -notmatch '^package:(/data/app/[A-Za-z0-9_./~+=-]+/base\.apk)\s*$') { throw 'Could not resolve the installed standalone base APK.' }
$installedApk = $Matches[1]
$installedHash = (@(& $adb @deviceArgs shell "sha256sum '$installedApk'") -join "`n")
if ($LASTEXITCODE -ne 0 -or $installedHash -notmatch '^([0-9a-fA-F]{64})\s' -or $Matches[1] -ne $apkEntry.sha256) { throw 'Installed APK hash verification failed.' }
Invoke-HpvrChecked $adb ($deviceArgs + @('shell', 'am', 'force-stop', $release.packageName)) 'Stopping this app before data import'
$remoteRoot = '/sdcard/Android/data/io.github.hpvr.quest/files/HP'
Invoke-HpvrChecked $adb ($deviceArgs + @('shell', "mkdir -p '$remoteRoot'")) 'Creating app-owned external data folder'
$importFolders = @('system', 'Maps', 'Textures', 'Sounds', 'Music', 'Cache/Audio')
if ($preparedScenes.Count -gt 0) { $importFolders += 'Cache/Scenes' }
foreach ($folder in $importFolders) {
    Invoke-HpvrChecked $adb ($deviceArgs + @('shell', "mkdir -p '$remoteRoot/$folder'")) 'Creating game-data subfolder'
}
$index = 0
foreach ($entry in $privateManifest) {
    ++$index
    Assert-HpvrSafeRelative $entry.path
    $local = Join-Path $stagedGame $entry.path
    if ((Get-FileHash -LiteralPath $local -Algorithm SHA256).Hash -ne $entry.sha256) { throw "Prepared data changed: $($entry.path)" }
    $remote = $remoteRoot + '/' + $entry.path
    Write-Progress -Activity 'Importing your game data to Quest' -Status "$index / $($privateManifest.Count): $($entry.path)" -PercentComplete (100.0 * $index / $privateManifest.Count)
    Invoke-HpvrChecked $adb ($deviceArgs + @('push', '--sync', $local, $remote)) 'Owned-data transfer'
    $hashOutput = (@(& $adb @deviceArgs shell "sha256sum '$remote'") -join "`n")
    if ($LASTEXITCODE -ne 0 -or $hashOutput -notmatch '^([0-9a-fA-F]{64})\s' -or $Matches[1] -ne $entry.sha256) {
        throw "Headset data verification failed: $($entry.path). Re-run the installer to retry. Saves have not been touched."
    }
}
Write-Progress -Activity 'Importing your game data to Quest' -Completed
# An unfinished setup on the headset is replaced by this complete import.
Invoke-HpvrChecked $adb ($deviceArgs + @('shell', "rm -f '/sdcard/Android/data/io.github.hpvr.quest/files/Setup/state.txt'")) 'Closing an unfinished headset setup'
Set-HpvrDataPermissions $adb $deviceArgs @($privateManifest | ForEach-Object { $_.path }) ([int]$release.versionCode)
Write-Host "INSTALL=PASS DATA_IMPORT=PASS files=$($privateManifest.Count) audio_clips=$($plan.Count) prepared_scenes=$($preparedScenes.Count) device=$DeviceSerial"
Write-Host 'APP_LAUNCH=NOT_PERFORMED. Start Harry Potter VR yourself from Unknown Sources on the headset.'
if ($KeepWorkingData) { Write-Host "Working folder kept: $privateRun" } else { Remove-Item -LiteralPath $privateRun -Recurse -Force }
Write-Host 'Do not upload or redistribute the HP folder, encoded-private folder, audio/scene caches, or private manifest.'
