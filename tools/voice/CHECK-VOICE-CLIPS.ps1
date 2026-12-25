<#
Counts how many times each spell is recognized in your own recordings, with the same decoder and
vocabulary as the game. Everything runs on this PC; nothing is uploaded, and the recordings are only read.

Any format FFmpeg can read is fine (m4a, ogg, opus, mp3, wav, mp4...). The spell is taken from the
file name or from its folder name: lumos.m4a, incendio-2.ogg, or alohomora\phone.wav.
Put the number of repeats into the name as xNN (lumos-x10.m4a) to also see how many were missed.
Files without a spell name (speech.m4a) are checked as ordinary speech: any hit there is a false trigger.
Write the spell in Latin letters; a file named in another alphabet is skipped with a warning.

  powershell -NoProfile -ExecutionPolicy Bypass -File tools\voice\CHECK-VOICE-CLIPS.ps1 -Path D:\voice-clips

Run BUILD-VOICE-CHECKS.ps1 -Offline before the first use and again after the voice sources or the vocabulary change.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Path,
    [string]$Ffmpeg = '',
    [string]$Probe = '',
    [string]$Model = '',
    [switch]$Details
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$spells = @('flipendo', 'alohomora', 'wingardium', 'incendio', 'lumos')
if (-not $Probe) { $Probe = Join-Path $repo 'local/neural-voice-host-checks/Release/hpvr_voice_keyword_probe.exe' }
if (-not $Model) { $Model = Join-Path $repo 'local/neural-voice-dependencies/assets/hpvr-voice' }
if (-not $Ffmpeg) {
    $candidates = @(Get-ChildItem (Join-Path $env:LOCALAPPDATA 'HPVR\Tools\ffmpeg-*\ffmpeg.exe') -ErrorAction SilentlyContinue | ForEach-Object FullName)
    $candidates += @(Get-Command 'ffmpeg.exe' -ErrorAction SilentlyContinue | ForEach-Object Source)
    if (-not $candidates.Count) { throw 'FFmpeg was not found. Pass -Ffmpeg <path to ffmpeg.exe>.' }
    $Ffmpeg = $candidates[0]
}
foreach ($needed in @($Path, $Ffmpeg)) { if (-not (Test-Path -LiteralPath $needed)) { throw "Not found: $needed" } }
if (-not (Test-Path -LiteralPath $Probe) -or -not (Test-Path -LiteralPath (Join-Path $Model 'flipendo.keywords'))) {
    throw 'The voice checks are not built yet. Run tools\voice\BUILD-VOICE-CHECKS.ps1 first.'
}
$outdated = 'The voice checks were built from older sources. Run tools\voice\BUILD-VOICE-CHECKS.ps1 -Offline, then try again.'
if (-not $PSBoundParameters.ContainsKey('Model') -and
    (Get-FileHash -LiteralPath (Join-Path $Model 'flipendo.keywords')).Hash -ne
    (Get-FileHash -LiteralPath (Join-Path $PSScriptRoot 'flipendo.keywords')).Hash) { throw $outdated }
$media = '.m4a', '.aac', '.mp3', '.ogg', '.oga', '.opus', '.wav', '.flac', '.amr', '.3gp', '.mp4', '.webm', '.wma', '.mov', '.mkv'
$files = @(Get-ChildItem -LiteralPath $Path -Recurse -File | Where-Object { $media -contains $_.Extension.ToLowerInvariant() } | Sort-Object FullName)
if (-not $files.Count) { throw "No audio files in $Path" }

function Get-Spell([IO.FileInfo]$File) {
    foreach ($name in @($File.BaseName, $File.Directory.Name)) {
        $match = @($spells | Where-Object { $name -match $_ })
        if ($match.Count -eq 1) { return $match[0] }
    }
    return ''
}
$work = Join-Path ([IO.Path]::GetTempPath()) ('hpvr-voice-' + [Guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($work) | Out-Null
$totals = @{}
foreach ($spell in $spells) { $totals[$spell] = @{ Files = 0; Said = 0; Hits = 0; Long = 0; Wrong = 0; Counted = $true } }
try {
    # One second of silence shows whether this decoder knows every spell.
    $silence = Join-Path $work 'silence.raw'
    [IO.File]::WriteAllBytes($silence, (New-Object byte[] 32000))
    foreach ($spell in $spells) {
        & $Probe $Model $silence 0.25 $spell | Out-Null
        if ($LASTEXITCODE -eq 2) { throw $outdated }
        if ($LASTEXITCODE -ne 0) { throw "The decoder does not start (code $LASTEXITCODE)" }
    }
    foreach ($file in $files) {
        $own = Get-Spell $file
        if (-not $own -and $file.BaseName -match '[^\x00-\x7F]') {
            Write-Warning "$($file.Name): skipped. Put the spell into the name in Latin letters (lumos-x10), or name it speech if it is ordinary speech."
            continue
        }
        $raw = Join-Path $work 'clip.raw'
        # ten minutes per file; the decoder reads 16 kHz mono
        & $Ffmpeg -nostdin -hide_banner -loglevel error -y -i $file.FullName -t 600 -map 0:a:0 -ac 1 -ar 16000 -f s16le $raw
        if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $raw) -or (Get-Item -LiteralPath $raw).Length -eq 0) {
            Write-Warning "FFmpeg could not read $($file.Name); skipped"
            continue
        }
        $said = if ($file.BaseName -match '(?i)x(\d{1,3})(?!\d)') { [int]$Matches[1] } else { 0 }
        $line = @()
        foreach ($spell in $spells) {
            $output = @(& $Probe $Model $raw 0.25 $spell)
            if ($LASTEXITCODE -ne 0) { throw "The decoder failed on $($file.Name) (code $LASTEXITCODE)" }
            $summary = $output | Where-Object { $_ -match '^hits=(\d+) rejected=(\d+)' } | Select-Object -Last 1
            if (-not $summary -or $summary -notmatch '^hits=(\d+) rejected=(\d+)') { throw 'Unexpected decoder output' }
            $hits = [int]$Matches[1]; $rejected = [int]$Matches[2]
            if ($spell -eq $own) {
                $totals[$spell].Files++; $totals[$spell].Hits += $hits; $totals[$spell].Long += $rejected
                if ($said) { $totals[$spell].Said += $said } else { $totals[$spell].Counted = $false }
            } else { $totals[$spell].Wrong += $hits }
            if ($hits -or $spell -eq $own) { $line += "$spell=$hits" }
            if ($Details) { $output | Where-Object { $_ -match 'input_time_s=' } | ForEach-Object { "    $_" } }
        }
        $label = if ($own) { $own } else { 'ordinary speech' }
        $expected = if ($said) { " of $said" } else { '' }
        '{0}  [{1}{2}]  {3}' -f $file.Name, $label, $expected, $(if ($line.Count) { $line -join ' ' } else { 'nothing recognized' })
        Remove-Item -LiteralPath $raw -Force
    }
} finally { Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue }
''
'{0,-12}{1,7}{2,12}{3,12}{4,16}' -f 'spell', 'files', 'recognized', 'said', 'false triggers'
foreach ($spell in $spells) {
    $t = $totals[$spell]
    $of = if (-not $t.Files) { '-' } elseif ($t.Counted) { $t.Said } else { '?' }
    '{0,-12}{1,7}{2,12}{3,12}{4,16}' -f $spell, $t.Files, $t.Hits, $of, $t.Wrong
    if ($t.Long) { "            $($t.Long) more heard, but too short or too long to be accepted" }
}
'False triggers are hits for a spell in recordings of the other spells or of ordinary speech.'
