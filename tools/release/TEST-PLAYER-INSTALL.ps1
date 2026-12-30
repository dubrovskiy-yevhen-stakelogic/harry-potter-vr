#requires -Version 5.1
[CmdletBinding()]
param([string]$FixtureRoot)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot 'INSTALL-HPVR.ps1') -LibraryOnly
$script:checks = 0
function Assert-HpvrTest([bool]$Pass, [string]$Name) {
    if (-not $Pass) { throw "Failed installer test: $Name" }
    ++$script:checks
}
function Assert-HpvrReject([scriptblock]$Action, [string]$Name) {
    $rejected = $false
    try { & $Action | Out-Null } catch { $rejected = $true }
    Assert-HpvrTest $rejected $Name
}
if ([string]::IsNullOrWhiteSpace($FixtureRoot)) {
    $FixtureRoot = Join-Path ([IO.Path]::GetTempPath()) ('hpvr-player-tests-' + [Guid]::NewGuid().ToString('N'))
}
$fixture = Get-HpvrFullPath $FixtureRoot
if (Test-Path -LiteralPath $fixture) { throw 'Synthetic test fixture directory must not already exist.' }
Assert-HpvrNoLinks $fixture
New-Item -ItemType Directory -Path $fixture | Out-Null
$owned = Join-Path $fixture 'Owned'
$kit = Join-Path $fixture 'Kit'
New-Item -ItemType Directory -Path (Join-Path $owned 'system'), (Join-Path $owned 'Maps'), (Join-Path $kit 'tools') | Out-Null

Assert-HpvrTest (Test-HpvrWithin (Join-Path $owned 'Maps\test.unr') $owned) 'Child contained'
Assert-HpvrTest (-not (Test-HpvrWithin ($owned + '-other\Maps\test.unr') $owned)) 'Sibling-prefix rejected'
Assert-HpvrTest (-not (Test-HpvrWithin (Join-Path $owned '..\outside.bin') $owned)) 'Traversal containment rejected'
Assert-HpvrTest ((Get-HpvrFullPath 'C:\') -eq 'C:\') 'Drive root stays absolute'
Assert-HpvrTest (Test-HpvrWithin 'C:\one\two' 'C:\') 'Root containment boundary'
Assert-HpvrTest ((Get-HpvrRelative (Join-Path $owned 'Maps\test.unr') $owned) -eq 'Maps/test.unr') 'Relative path normalized'
Assert-HpvrReject { Get-HpvrRelative $fixture $owned } 'Relative escape rejected'
Assert-HpvrReject { Get-HpvrRelative $owned $owned } 'Root not a file'
# A pasted or dropped folder comes with quotes.
foreach ($typed in @('C:\Program Files\HP', '"C:\Program Files\HP"', ' "C:\Program Files\HP" ')) {
    Assert-HpvrTest ((Get-HpvrFullPath (Get-HpvrTypedPath $typed)) -eq 'C:\Program Files\HP') "Typed game folder accepted: $typed"
}
Assert-HpvrTest ((Get-HpvrTypedPath $null) -eq '' -and (Get-HpvrTypedPath '""') -eq '') 'An empty answer stays empty'
# Cloud folders are reparse points without a link target; everything else that redirects is refused.
$cloudItem = [pscustomobject]@{ Attributes = [IO.FileAttributes]'Directory, ReparsePoint'; LinkType = $null; FullName = 'X:\OneDrive' }
& {
    $script:reparseTag = ''
    function Get-HpvrReparseTag([string]$Path) { $script:reparseTag }
    foreach ($tag in @('9000001a', '9000701a', '9000f01a', '80000021')) {
        $script:reparseTag = $tag
        Assert-HpvrTest (-not (Test-HpvrLink $cloudItem)) "Cloud folder $tag accepted"
    }
    foreach ($tag in @('a000000c', 'a0000003', 'a000001d', '9000001b', '')) {
        $script:reparseTag = $tag
        Assert-HpvrTest (Test-HpvrLink $cloudItem) "Reparse point [$tag] refused"
    }
    $script:reparseTag = '9000701a'
    foreach ($type in @('Junction', 'SymbolicLink')) {
        Assert-HpvrTest (Test-HpvrLink ([pscustomobject]@{ Attributes = $cloudItem.Attributes; LinkType = $type; FullName = 'X:\link' })) "$type refused"
    }
}
New-Item -ItemType Junction -Path (Join-Path $fixture 'junction') -Target $owned | Out-Null
Assert-HpvrReject { Assert-HpvrNoLinks (Join-Path $fixture 'junction\system') } 'A real junction in the path is refused'
Assert-HpvrTest ((Get-HpvrReparseTag (Join-Path $fixture 'junction')) -eq 'a0000003') 'Windows reports the tag of a real junction'
# The signing key is compared before the long preparation. The APK is synthetic: one version 2 signer with a tiny certificate.
function New-HpvrSignedFixture([string]$Path, [byte[]]$Certificate, [uint32]$SchemeId = 0x7109871a) {
    $pack = { param([byte[]]$Data) [byte[]]([BitConverter]::GetBytes([uint32]$Data.Length) + $Data) }
    $signedData = [byte[]]((& $pack ([byte[]](9, 9, 9))) + (& $pack (& $pack $Certificate)))
    $value = & $pack (& $pack (& $pack $signedData))
    $other = [byte[]]([BitConverter]::GetBytes([long]6) + [byte[]](1, 0, 0, 0, 5, 5))
    $pairs = [byte[]]($other + [BitConverter]::GetBytes([long]($value.Length + 4)) + [BitConverter]::GetBytes($SchemeId) + $value)
    $size = [BitConverter]::GetBytes([long]($pairs.Length + 24))
    $block = [byte[]]($size + $pairs + $size + [Text.Encoding]::ASCII.GetBytes('APK Sig Block 42'))
    $end = [byte[]](@(0x50, 0x4b, 5, 6) + @(0) * 12 + [BitConverter]::GetBytes([uint32](10 + $block.Length)) + @(0, 0))
    [IO.File]::WriteAllBytes($Path, [byte[]]((New-Object byte[] 10) + $block + $end))
}
$signedApk = Join-Path $fixture 'signed.apk'
foreach ($scheme in @([uint32]0x7109871a, [Convert]::ToUInt32('f05368c0', 16))) {
    New-HpvrSignedFixture $signedApk ([byte[]](1, 200, 255)) $scheme
    # Java: ((1*31+1)*31-56)*31-1
    Assert-HpvrTest ((Get-HpvrApkSignerCode $signedApk) -eq '{0:x}' -f (((1 * 31 + 1) * 31 - 56) * 31 - 1)) 'Signing certificate read from the APK'
}
$installedDump = "    signatures=PackageSignatures{7990c5f version:3, signatures:[$(Get-HpvrApkSignerCode $signedApk)], past signatures:[]}"
Assert-HpvrSameSigner $signedApk $installedDump
Assert-HpvrSameSigner $signedApk 'Unable to find package: io.github.hpvr.quest'
Assert-HpvrTest $true 'The same key and a first installation are accepted'
Assert-HpvrReject { Assert-HpvrSameSigner $signedApk $installedDump.Replace('version:3, signatures:[', 'version:3, signatures:[1') } 'Another signing key is refused before the preparation'
[IO.File]::WriteAllBytes($signedApk, (New-Object byte[] 400))
Assert-HpvrSameSigner $signedApk $installedDump
Assert-HpvrTest $true 'An unreadable signing block leaves the decision to Android'
foreach ($path in @('../evil', 'one/../evil', '/absolute', 'C:/absolute', 'one//two', 'one/./two', 'one\two', "one/evil'file", 'one/file ', 'one/file.', 'one/evil:stream', 'one/$x')) {
    Assert-HpvrReject { Assert-HpvrSafeRelative $path } ('Invalid name ' + $path)
}
foreach ($path in @('system/HarryPotter.u', 'Cache/Audio/voice.0123abcd.s16', 'tools/hpvr_quest_frontend_probe.exe', 'Read me.md')) {
    Assert-HpvrSafeRelative $path
    Assert-HpvrTest $true ('Accepted name ' + $path)
}
[IO.File]::WriteAllBytes((Join-Path $owned 'system\test.u'), [byte[]](1,2,3))
[IO.File]::WriteAllBytes((Join-Path $owned 'Maps\Lev_Tut1.unr'), [byte[]](1,2,3))
$defaultMaps=@(Get-HpvrMapInputs $owned)
Assert-HpvrTest ($defaultMaps.Count -eq 1 -and $defaultMaps[0].Relative -eq 'Maps/Lev_Tut1.unr') 'Released default imports only map zero'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true } 'Requested missing challenge map rejected'
[IO.File]::WriteAllBytes((Join-Path $owned 'Maps\Lev_Tut1b.unr'), [byte[]](4,5,6))
$challengeMaps=@(Get-HpvrMapInputs $owned $true)
Assert-HpvrTest ($challengeMaps.Count -eq 2 -and $challengeMaps[1].Relative -eq 'Maps/Lev_Tut1b.unr') 'Opt-in includes exact challenge map'
Assert-HpvrTest (@(Get-HpvrMapInputs $owned).Count -eq 1) 'Challenge presence does not change released default'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true } 'Requested missing broom map rejected'
[IO.File]::WriteAllBytes((Join-Path $owned 'Maps\Lev_Tut2.unr'), [byte[]](7,8,9))
$broomMaps = @(Get-HpvrMapInputs $owned $true $true)
Assert-HpvrTest ($broomMaps.Count -eq 3 -and $broomMaps[2].Relative -eq 'Maps/Lev_Tut2.unr') 'Three-map selection includes exact broom map'
Assert-HpvrReject { Get-HpvrMapInputs $owned $false $true } 'Broom map requires preceding challenge selection'
Assert-HpvrTest (@(Get-HpvrMapInputs $owned $true).Count -eq 2) 'Broom file presence does not expand older release selection'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $true } 'Missing Charms map rejected'
[IO.File]::WriteAllBytes((Join-Path $owned 'Maps/Lev_Tut3.unr'), [byte[]](10,11,12))
[IO.File]::WriteAllBytes((Join-Path $owned 'Maps/Lev_Tut3b.unr'), [byte[]](13,14,15))
Assert-HpvrTest (@(Get-HpvrMapInputs $owned $true $true $true).Count -eq 4) 'Four-map selection includes Charms'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $false $true } 'Charms cannot bypass broom map'
[IO.File]::WriteAllBytes((Join-Path $owned 'system\HP.exe'), [byte[]](77,90))
$inputData = Get-HpvrOwnedInput $owned (Join-Path $owned 'system\test.u')
Assert-HpvrTest ($inputData.Relative -eq 'system/test.u') 'Owned package accepted'
Assert-HpvrReject { Get-HpvrOwnedInput $owned (Join-Path $owned 'system\HP.exe') } 'Executable cannot be imported'
Assert-HpvrReject { Get-HpvrOwnedInput $owned (Join-Path $owned 'system\missing.u') } 'Missing dependency rejected'
[IO.File]::WriteAllBytes((Join-Path $fixture 'outside.u'), [byte[]](1))
Assert-HpvrReject { Get-HpvrOwnedInput $owned (Join-Path $fixture 'outside.u') } 'External source rejected'

$mono = Join-Path $fixture 'mono.s16'
$samples = New-Object byte[] 960
$samples[500] = 1
[IO.File]::WriteAllBytes($mono, $samples)
Assert-HpvrPcm $mono 1
Assert-HpvrTest $true 'Valid PCM accepted'
Assert-HpvrReject { Assert-HpvrPcm $mono 3 } 'Invalid channels rejected'
$silent = Join-Path $fixture 'silent.s16'
[IO.File]::WriteAllBytes($silent, (New-Object byte[] 960))
Assert-HpvrReject { Assert-HpvrPcm $silent 1 } 'Silent PCM rejected'
$odd = Join-Path $fixture 'odd.s16'
[IO.File]::WriteAllBytes($odd, (New-Object byte[] 961))
Assert-HpvrReject { Assert-HpvrPcm $odd 1 } 'Misaligned PCM rejected'
$short = Join-Path $fixture 'short.s16'
[IO.File]::WriteAllBytes($short, [byte[]](1,2))
Assert-HpvrReject { Assert-HpvrPcm $short 1 } 'Truncated PCM rejected'

$entries = @()
foreach ($name in @('HPVR-Quest.apk', 'tools/hpvr_hp1_package_graph.exe', 'tools/hpvr_hp1_sound_probe.exe',
        'tools/hpvr_quest_frontend_probe.exe', 'tools/hpvr_quest_intro_probe.exe')) {
    $file = Join-Path $kit $name
    [IO.File]::WriteAllBytes($file, [byte[]](10,20,30,40))
    $entries += [pscustomobject]@{ path = $name; sha256 = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash }
}
$manifestPath = Join-Path $kit 'release-manifest.json'
$manifest = [pscustomobject]@{ schema = 1; packageName = 'io.github.hpvr.quest'; apk = 'HPVR-Quest.apk'; files = $entries }
function Write-FixtureManifest($Object) { $Object | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $manifestPath -Encoding UTF8 }
Write-FixtureManifest $manifest
$verified = Read-HpvrReleaseManifest $kit
Assert-HpvrTest ($verified.packageName -eq 'io.github.hpvr.quest') 'Complete hashed release accepted'
$legacyMaps = @(Get-HpvrReleaseMapIds $verified)
Assert-HpvrTest ($legacyMaps.Count -eq 1 -and $legacyMaps[0] -eq 0) 'Missing map metadata preserves the one-map release contract'
$explicitMaps = @(Get-HpvrReleaseMapIds $verified -IncludeChallenge)
Assert-HpvrTest ($explicitMaps.Count -eq 2 -and $explicitMaps[1] -eq 1) 'Explicit challenge option remains compatible with old manifests'
$alpha = [pscustomobject]@{ schema=1; packageName='io.github.hpvr.quest'; apk='HPVR-Quest.apk'; versionName='0.1.1-alpha'; versionCode=54; mapIds=@(0,1); files=$entries }
Write-FixtureManifest $alpha
$verifiedAlpha = Read-HpvrReleaseManifest $kit
$alphaMaps = @(Get-HpvrReleaseMapIds $verifiedAlpha)
Assert-HpvrTest ($alphaMaps.Count -eq 2 -and $alphaMaps[0] -eq 0 -and $alphaMaps[1] -eq 1) 'Two-map alpha selects both maps without a CLI switch'
Assert-HpvrTest (@(Get-HpvrReleaseMapIds $verifiedAlpha -IncludeChallenge).Count -eq 2) 'Explicit challenge option does not duplicate declared maps'
$broomRelease = [pscustomobject]@{ schema=1; packageName='io.github.hpvr.quest'; apk='HPVR-Quest.apk'; versionName='0.1.2-alpha'; versionCode=57; mapIds=@(0,1,2); files=$entries }
Write-FixtureManifest $broomRelease
$verifiedBroom = Read-HpvrReleaseManifest $kit
$broomMapIds = @(Get-HpvrReleaseMapIds $verifiedBroom)
Assert-HpvrTest (($broomMapIds -join ',') -eq '0,1,2') 'Three-map release selects every map automatically'
Assert-HpvrTest ((@(Get-HpvrReleaseMapIds $verifiedBroom -IncludeChallenge) -join ',') -eq '0,1,2') 'Legacy challenge flag cannot remove the declared broom map'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=56;mapIds=@(0,1,2)}) } 'Development APK cannot claim the new public three-map contract'
Assert-HpvrTest (@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=57})).Count -eq 1) 'New version alone cannot silently expand a legacy manifest'
Assert-HpvrTest ((@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=71;mapIds=@(0,1,2,3)})) -join ',') -eq '0,1,2,3') 'Current release supports four maps'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=70;mapIds=@(0,1,2,3)}) } 'Old APK cannot claim four-map installer contract'
Assert-HpvrTest ((@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=85;mapIds=@(0,1,2,3,4)})) -join ',') -eq '0,1,2,3,4') 'Release 0.1.4 selects all five maps'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=84;mapIds=@(0,1,2,3,4)}) } 'Development APK cannot claim five-map release contract'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=85;mapIds=@(0,1,2,3,4,5)}) } 'Unrestored sixth map is rejected'
foreach ($badMaps in @(@(0,1,1), @(0,2,1), @(0,1,3), @(0,1,2,3))) {
    Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=57;mapIds=$badMaps}) } 'Three-map release rejects duplicate, reordered, or unsupported maps'
}
# Table-driven contract: Hogwarts Grounds (5) from versionCode 88, the rest of the
# campaign (6-29) from HpvrCampaignMinVersionCode, nothing past map 29.
$mapTable = @(Get-HpvrReleaseMapTable)
Assert-HpvrTest ($mapTable.Count -eq 30 -and $mapTable[5].Package -eq 'Maps/Lev2_HogFront.unr' -and $mapTable[13].Package -eq 'Maps/Lev2_Quid1.unr' -and $mapTable[29].Package -eq 'Maps/Snapes_Office.unr') 'Installer map table lists maps 0-29 in campaign order'
for ($id = 0; $id -lt $mapTable.Count; ++$id) { Assert-HpvrTest ($mapTable[$id].Id -eq $id) "Installer map table row $id is in id order" }
$gameMaps = @([regex]::Matches((Get-Content -LiteralPath (Join-Path $PSScriptRoot '../../src/quest/include/hpvr/quest_maps.h') -Raw), '(?m)^\s*\{k?[A-Za-z0-9]+,"(Maps/[^"]+\.unr)","') | ForEach-Object { $_.Groups[1].Value })
Assert-HpvrTest (($gameMaps -join '|') -ceq (@($mapTable | ForEach-Object { $_.Package }) -join '|')) 'Installer and game list the same map files in the same order'
Assert-HpvrTest (@($mapTable | Where-Object { $_.Id -ge 6 -and $_.MinVersionCode -ne $script:HpvrCampaignMinVersionCode }).Count -eq 0 -and $script:HpvrCampaignMinVersionCode -eq 100) 'Maps 6-29 share one minimum versionCode'
Assert-HpvrTest ((@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=88;mapIds=@(0,1,2,3,4,5)})) -join ',') -eq '0,1,2,3,4,5') 'Version 88 declares Hogwarts Grounds'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=87;mapIds=@(0,1,2,3,4,5)}) } 'Older APK cannot claim Hogwarts Grounds'
$campaignCode = $script:HpvrCampaignMinVersionCode
Assert-HpvrTest ((@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=$campaignCode;mapIds=@(0..29)})) -join ',') -eq (@(0..29) -join ',')) 'Full campaign release selects maps 0-29'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=($campaignCode - 1);mapIds=@(0..29)}) } 'An older APK cannot claim maps 6-29'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=88;mapIds=@(0..6)}) } 'Version 88 cannot claim Lev2_Inc_A'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=999;mapIds=@(0..30)}) } 'Map 30 is outside the installer contract'
Assert-HpvrReject { Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=999;mapIds=@(0,1,2,3,4,5,7)}) } 'Campaign maps cannot skip Lev2_Inc_A'
Assert-HpvrTest ((@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=$campaignCode;mapIds=@(0..7)})) -join ',') -eq (@(0..7) -join ',')) 'A shorter consecutive prefix is still accepted'
$alpha.mapIds = @(0)
$alpha.versionCode = 37
Write-FixtureManifest $alpha
$verifiedSingle = Read-HpvrReleaseManifest $kit
Assert-HpvrTest ($verifiedSingle.mapIds -is [Array] -and @(Get-HpvrReleaseMapIds $verifiedSingle).Count -eq 1) 'Explicit single-map JSON array supports the original APK'
$alpha.mapIds = @(0,1)
Write-FixtureManifest $alpha
Assert-HpvrReject {Read-HpvrReleaseManifest $kit} 'Original APK cannot declare challenge support'
$alpha.versionCode = 54
foreach ($invalid in @(
    [pscustomobject]@{Name='null';Value=$null},
    [pscustomobject]@{Name='scalar';Value=0},
    [pscustomobject]@{Name='string';Value='0,1'},
    [pscustomobject]@{Name='empty';Value=@()},
    [pscustomobject]@{Name='strings';Value=@('0','1')},
    [pscustomobject]@{Name='boolean';Value=@($false)},
    [pscustomobject]@{Name='fractional';Value=@(0,0.5)},
    [pscustomobject]@{Name='duplicate';Value=@(0,0)},
    [pscustomobject]@{Name='reversed';Value=@(1,0)},
    [pscustomobject]@{Name='challenge-only';Value=@(1)},
    [pscustomobject]@{Name='unknown';Value=@(0,2)},
    [pscustomobject]@{Name='extra';Value=@(0,1,2)}
)) {
    $alpha.mapIds = $invalid.Value
    Write-FixtureManifest $alpha
    Assert-HpvrReject {Read-HpvrReleaseManifest $kit} ('Malformed release map metadata rejected: ' + $invalid.Name)
    Assert-HpvrReject {Get-HpvrReleaseMapIds $alpha -IncludeChallenge} ('CLI switch cannot bypass malformed metadata: ' + $invalid.Name)
}
Assert-HpvrReject {Get-HpvrReleaseMapIds ([pscustomobject]@{mapIds=@(0,1)})} 'Declared challenge requires APK version metadata'
Assert-HpvrReject {Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=54;mapIds=@([double]0)})} 'In-memory floating-point map IDs are rejected'
$alpha.mapIds = @(0,1)
Write-FixtureManifest $manifest
$manifest.schema = 2
Write-FixtureManifest $manifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Unknown manifest schema rejected'
$manifest.schema = 1
$manifest.packageName = 'other.game'
Write-FixtureManifest $manifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Wrong package rejected'
$manifest.packageName = 'io.github.hpvr.quest'
$manifest.apk = '../evil.apk'
Write-FixtureManifest $manifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Escaping APK name rejected'
$manifest.apk = 'HPVR-Quest.apk'
$manifest.files = @($entries[0..3])
Write-FixtureManifest $manifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Unverified helper rejected'
$manifest.files = @($entries) + @($entries[0])
Write-FixtureManifest $manifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Duplicate manifest entry rejected'
$manifest.files = $entries
Write-FixtureManifest $manifest
[IO.File]::WriteAllBytes((Join-Path $kit 'HPVR-Quest.apk'), [byte[]](99))
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Modified APK rejected'
# PCVR-only release: io.github.hpvr.pcvr declares a hashed executable instead of an APK.
$pcvrExe = Join-Path $kit 'HarryPotterVR.exe'
[IO.File]::WriteAllBytes($pcvrExe, [byte[]](77,90,1,2))
$pcvrEntries = @($entries | Where-Object { $_.path -ne 'HPVR-Quest.apk' }) +
    @([pscustomobject]@{ path = 'HarryPotterVR.exe'; sha256 = (Get-FileHash -LiteralPath $pcvrExe -Algorithm SHA256).Hash })
$pcvrManifest = [pscustomobject]@{ schema = 1; packageName = 'io.github.hpvr.pcvr'; executable = 'HarryPotterVR.exe'; files = $pcvrEntries }
Write-FixtureManifest $pcvrManifest
Assert-HpvrTest ((Read-HpvrReleaseManifest $kit).packageName -eq 'io.github.hpvr.pcvr') 'PCVR release with hashed executable accepted'
$pcvrManifest.executable = '../evil.exe'
Write-FixtureManifest $pcvrManifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Escaping PCVR executable name rejected'
$pcvrManifest.executable = 'HarryPotterVR.exe'
$pcvrManifest.files = @($pcvrEntries | Where-Object { $_.path -ne 'HarryPotterVR.exe' })
Write-FixtureManifest $pcvrManifest
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Unverified PCVR executable rejected'
Write-FixtureManifest ([pscustomobject]@{ schema = 1; packageName = 'io.github.hpvr.pcvr'; apk = 'HPVR-Quest.apk'; files = $entries })
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'PCVR release without executable rejected'
# One release with both platforms: the Quest APK plus a hashed executable under pcvr/.
foreach ($entry in $entries) { [IO.File]::WriteAllBytes((Join-Path $kit $entry.path), [byte[]](10,20,30,40)) }
New-Item -ItemType Directory -Path (Join-Path $kit 'pcvr') -Force | Out-Null
$bothExe = Join-Path $kit 'pcvr/HarryPotterVR.exe'
[IO.File]::WriteAllBytes($bothExe, [byte[]](77,90,3,4))
$bothEntry = [pscustomobject]@{ path = 'pcvr/HarryPotterVR.exe'; sha256 = (Get-FileHash -LiteralPath $bothExe -Algorithm SHA256).Hash }
$both = [pscustomobject]@{ schema = 1; packageName = 'io.github.hpvr.quest'; apk = 'HPVR-Quest.apk'; executable = 'pcvr/HarryPotterVR.exe'; files = @($entries) + @($bothEntry) }
Write-FixtureManifest $both
Assert-HpvrTest ((Read-HpvrReleaseManifest $kit).executable -eq 'pcvr/HarryPotterVR.exe') 'One release may hold the Quest APK and the PC VR build'
$both.files = $entries
Write-FixtureManifest $both
Assert-HpvrReject { Read-HpvrReleaseManifest $kit } 'Combined release with an unverified PC VR executable rejected'
foreach ($bad in @('../pcvr/HarryPotterVR.exe', 'pcvr/../evil.exe', 'other/HarryPotterVR.exe', 'pcvr/run.bat')) {
    $both.executable = $bad
    Write-FixtureManifest $both
    Assert-HpvrReject { Read-HpvrReleaseManifest $kit } "Combined release executable rejected: $bad"
}
Remove-Item -LiteralPath $bothExe -Force
Remove-Item -LiteralPath $pcvrExe -Force
Write-FixtureManifest $manifest
Assert-HpvrReject { Get-HpvrTool (Join-Path $fixture 'no-adb.exe') 'adb.exe' @() } 'Missing explicit tool rejected'

# Exercise the map-selection/closure plumbing without executing any native tool.
foreach($relative in @(
    'system/HPBase.u','system/HarryPotter.u','system/HPMenu.u','system/HPParticle.u','system/HProps.u','system/HPSounds.u',
    'system/hpmenu.int','system/hpdialog.int','Textures/MenuArt.utx','Textures/StoryBookTest.utx',
    'Sounds/AllDialog.uax','Sounds/Magic_sfx.uax','Sounds/Ambient.uax','Sounds/Menu_sfx.uax','Sounds/Hub1_sfx.uax',
    'Music/JS_HP_Title_Screen_v2.umx',
    'Music/JS_StoryBook_v2_mx.umx','Music/JS_Opening_Castle_Fly_Through_mx.umx','Music/happy_hogwarts_mxlp1.umx')){
    $file=Join-Path $owned $relative
    New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($file)) -Force | Out-Null
    [IO.File]::WriteAllBytes($file,[byte[]](1,2,3))
}
# One worker runs every job in order through Invoke-HpvrChecked, which the mocks below replace.
$script:HpvrWorkers = 1
$script:graphCalls=[Collections.Generic.List[string]]::new()
$script:graphMode='valid'
function Invoke-HpvrChecked([string]$Executable,[string[]]$Arguments,[string]$Label){
    $script:graphCalls.Add($Arguments[1])
    $mapPath=if($script:graphMode -eq 'escape'){Join-Path $fixture 'outside.u'}else{$Arguments[1]}
    "package=Map kind=data path=$mapPath version=69 direct_dependencies=2 native_companion=0"
    if($script:graphMode -eq 'truncated'){return}
    "package=HPBase kind=data path=$(Join-Path $owned 'system/HPBase.u') version=69 direct_dependencies=0 native_companion=0"
    "package=HarryPotter kind=data path=$(Join-Path $owned 'system/HarryPotter.u') version=69 direct_dependencies=1 native_companion=0"
    if($script:graphMode -eq 'blank'){"package=Harry Potter kind=data path=$(Join-Path $owned 'system/Harry Potter.u') version=76 direct_dependencies=2 native_companion=0"}
    if($script:graphMode -eq 'garbled'){"package=Broken kind=data path=$(Join-Path $owned 'system/HPBase.u') version=x"}
}
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe'
Assert-HpvrTest ($script:graphCalls.Count -eq 1 -and $closure.Inputs.Relative -notcontains 'Maps/Lev_Tut1b.unr') 'Default dependency scan excludes challenge'
foreach($relative in @('Sounds/Menu_sfx.uax','Sounds/Hub1_sfx.uax')) {
    Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -ceq $relative -and $_.Source -eq (Join-Path $owned $relative)}).Count -eq 1) ("Single-map closure includes exactly one owned $relative even when absent from the map graph")
}
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true
Assert-HpvrTest ($script:graphCalls.Count -eq 2 -and $closure.Inputs.Relative -contains 'Maps/Lev_Tut1b.unr') 'Opt-in scans both dependency closures'
Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -eq 'system/HPBase.u'}).Count -eq 1) 'Shared packages deduplicated'
foreach($relative in @('Sounds/Menu_sfx.uax','Sounds/Hub1_sfx.uax')) {
    Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -ceq $relative -and $_.Source -eq (Join-Path $owned $relative)}).Count -eq 1) ("Two-map closure includes exactly one owned $relative even when absent from the map graph")
}
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' ($alphaMaps -contains 1)
Assert-HpvrTest ($script:graphCalls.Count -eq 2 -and $closure.Inputs.Relative -contains 'Maps/Lev_Tut1.unr' -and $closure.Inputs.Relative -contains 'Maps/Lev_Tut1b.unr') 'Release-selected maps drive both dependency closures without CLI opt-in'
foreach($relative in @('Sounds/Menu_sfx.uax','Sounds/Hub1_sfx.uax')) {
    Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -ceq $relative -and $_.Source -eq (Join-Path $owned $relative)}).Count -eq 1) ("Alpha manifest closure includes exactly one owned $relative")
}
# A package name with a blank (Textures/Harry Potter.utx, imported by Lev2_HogFront) is staged.
$script:graphMode='blank'
[IO.File]::WriteAllBytes((Join-Path $owned 'system/Harry Potter.u'),[byte[]](1,2,3))
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe'
Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -ceq 'system/Harry Potter.u'}).Count -eq 1) 'A dependency whose package name has a blank is staged'
$script:graphMode='garbled'
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe'} 'An unparsable data-package line fails closed'
$script:graphMode='escape'
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true} 'Graph cannot smuggle an external package'
$script:graphMode='truncated'
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true} 'Incomplete graph fails closed'
$script:graphMode='valid'
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' ($broomMapIds -contains 1) ($broomMapIds -contains 2)
Assert-HpvrTest ($script:graphCalls.Count -eq 3 -and $closure.Inputs.Relative -contains 'Maps/Lev_Tut2.unr') 'Three-map release scans broom dependency closure'
Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -eq 'system/HPBase.u'}).Count -eq 1) 'Three-map closure deduplicates shared packages'
Assert-HpvrTest ($closure.Inputs.Relative -notcontains 'Textures/HP_FX.utx') 'Three-map closure does not require Charms textures'
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true} 'Charms closure requires padlock sparkle textures'
[IO.File]::WriteAllBytes((Join-Path $owned 'Textures/HP_FX.utx'),[byte[]](1,2,3))
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true
Assert-HpvrTest ($script:graphCalls.Count -eq 4 -and @($closure.Inputs | Where-Object {$_.Relative -ceq 'Textures/HP_FX.utx'}).Count -eq 1) 'Four-map closure includes by-name Charms textures'
Assert-HpvrTest ($closure.Inputs.Relative -notcontains 'system/pickup.int') 'Earlier maps do not require the return-map letter file'
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true $true} 'Return closure rejects a missing owl letter file'
[IO.File]::WriteAllBytes((Join-Path $owned 'system/pickup.int'),[byte[]](1,2,3))
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true $true
Assert-HpvrTest ($script:graphCalls.Count -eq 5 -and $closure.Inputs.Relative -contains 'Maps/Lev_Tut3b.unr') 'Five-map release includes return-map dependency closure'
Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -ceq 'system/pickup.int'}).Count -eq 1) 'Five-map closure includes exactly one owned owl letter file'
# Help popups (pickup.int) and the last folio page (pickup2.int): staged when owned, never required.
Assert-HpvrTest ($closure.Inputs.Relative -notcontains 'system/pickup2.int') 'An edition without pickup2.int still installs'
[IO.File]::WriteAllBytes((Join-Path $owned 'system/pickup2.int'),[byte[]](1,2,3))
[IO.File]::WriteAllBytes((Join-Path $owned 'system/Dobby.int'),[byte[]](1,2,3))
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true
Assert-HpvrTest ($closure.Inputs.Relative -contains 'system/pickup.int' -and $closure.Inputs.Relative -contains 'system/pickup2.int' -and $closure.Inputs.Relative -contains 'system/Dobby.int') 'Level page, popup and folio texts are staged for every map set'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $false $true } 'Return map cannot bypass Charms dependencies'
# Maps 5-29 extend the five-map closure from the installer table.
$laterTable = @(Get-HpvrReleaseMapTable)
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $true $true @(5) } 'Missing Hogwarts Grounds package rejected'
foreach ($row in $laterTable[5..29]) { [IO.File]::WriteAllBytes((Join-Path $owned $row.Package), [byte[]](20, [byte]$row.Id)) }
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $true $false @(5) } 'Hogwarts Grounds cannot bypass Hogwarts Return'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $true $true @(6) } 'Later maps cannot bypass Hogwarts Grounds'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $true $true @(5,7) } 'Later maps cannot skip Lev2_Inc_A'
Assert-HpvrReject { Get-HpvrMapInputs $owned $true $true $true $true @(5..30) } 'Map 30 is outside the installer table'
$campaignInputs = @(Get-HpvrMapInputs $owned $true $true $true $true @(5..29))
Assert-HpvrTest ($campaignInputs.Count -eq 30 -and $campaignInputs[5].Relative -eq 'Maps/Lev2_HogFront.unr' -and $campaignInputs[29].Relative -eq 'Maps/Snapes_Office.unr') 'Full campaign stages the exact Maps/*.unr of maps 0-29'
Assert-HpvrTest (@(Get-HpvrMapInputs $owned $true $true $true $true @(5)).Count -eq 6) 'Later packages present do not expand a map-5 release'
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true $true @(5..29)} 'Campaign closure rejects a missing Hub2 class package (Quidditch)'
[IO.File]::WriteAllBytes((Join-Path $owned 'system/Hub2.u'),[byte[]](1,2,3))
Assert-HpvrReject {Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true $true @(5..29)} 'Campaign closure rejects a missing credits text'
[IO.File]::WriteAllBytes((Join-Path $owned 'system/hpcredits.int'),[byte[]](1,2,3))
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true $true @(5..29)
Assert-HpvrTest ($script:graphCalls.Count -eq 30 -and $closure.Inputs.Relative -contains 'Maps/Lev2_Inc_A.unr' -and $closure.Inputs.Relative -contains 'Maps/Lev5_Final.unr') 'The campaign scans every map dependency closure'
foreach($relative in @('system/Hub2.u','system/hpcredits.int','system/HPBase.u')) {
    Assert-HpvrTest (@($closure.Inputs | Where-Object {$_.Relative -eq $relative}).Count -eq 1) "Campaign closure has exactly one $relative"
}
$script:graphCalls.Clear()
$closure=Get-HpvrDependencySet $owned 'synthetic-graph.exe' $true $true $true $true @(5)
Assert-HpvrTest ($script:graphCalls.Count -eq 6 -and $closure.Inputs.Relative -notcontains 'system/hpcredits.int' -and $closure.Inputs.Relative -notcontains 'Maps/Lev2_Inc_A.unr') 'A map-5 release stages no later data'

# Scene preparation stays opt-in by release capability, never by the presence
# of an arbitrary EXE beside an older installer. All native work below is mocked.
foreach ($entry in $entries) { [IO.File]::WriteAllBytes((Join-Path $kit $entry.path), [byte[]](10,20,30,40)) }
$legacy = [pscustomobject]@{ schema=1; packageName='io.github.hpvr.quest'; apk='HPVR-Quest.apk'; versionCode=37; files=$entries }
Write-FixtureManifest $legacy
$verified = Read-HpvrReleaseManifest $kit
Assert-HpvrTest ($null -eq (Get-HpvrScenePreparationTool $kit $verified)) 'Legacy release explicitly uses runtime preparation fallback'
$sceneToolPath = Join-Path $kit 'tools/hpvr_quest_prepare_assets.exe'
[IO.File]::WriteAllBytes($sceneToolPath, [byte[]](77,90,10,20))
Assert-HpvrTest ($null -eq (Get-HpvrScenePreparationTool $kit $verified)) 'Unlisted preparation EXE cannot enable old release capability'
$sceneToolEntry = [pscustomobject]@{ path='tools/hpvr_quest_prepare_assets.exe'; sha256=(Get-FileHash -LiteralPath $sceneToolPath -Algorithm SHA256).Hash }
$modern = [pscustomobject]@{ schema=1; packageName='io.github.hpvr.quest'; apk='HPVR-Quest.apk'; versionCode=43; preparedSceneVersion=1; files=@($entries)+@($sceneToolEntry) }
Write-FixtureManifest $modern
$verified = Read-HpvrReleaseManifest $kit
Assert-HpvrTest ((Get-HpvrScenePreparationTool $kit $verified) -eq $sceneToolPath) 'Matching hashed scene preparation tool selected'
Assert-HpvrTest (@(Get-HpvrReleaseMapIds $verified).Count -eq 1) 'An older prepared-scene manifest without map metadata stays one-map'
Assert-HpvrTest (@(Get-HpvrReleaseMapIds $verified -IncludeChallenge).Count -eq 2) 'Legacy prepared-scene manifest still permits explicit challenge opt-in'
Assert-HpvrTest ($null -eq (Get-HpvrScenePreparationTool $kit $verified -Skip)) 'Explicit diagnostic opt-out avoids scene preparation'
$modern.versionCode=42
Write-FixtureManifest $modern
Assert-HpvrReject {Read-HpvrReleaseManifest $kit} 'Old APK cannot claim prepared scenes'
$modern.versionCode=43
$modern.preparedSceneVersion=2
Write-FixtureManifest $modern
Assert-HpvrReject {Read-HpvrReleaseManifest $kit} 'Unknown scene format rejected'
$modern.preparedSceneVersion=1
$modern.files=$entries
Write-FixtureManifest $modern
Assert-HpvrReject {Read-HpvrReleaseManifest $kit} 'Claimed scene capability requires hashed preparation tool'
$modern.files=@($entries)+@($sceneToolEntry)
Write-FixtureManifest $modern
[IO.File]::WriteAllBytes($sceneToolPath,[byte[]](99))
Assert-HpvrReject {Get-HpvrScenePreparationTool $kit $modern} 'Preparation tool changed after manifest verification is rejected'
[IO.File]::WriteAllBytes($sceneToolPath,[byte[]](77,90,10,20))
$script:sceneCalls=[Collections.Generic.List[object]]::new()
$script:sceneMode='valid'
function Invoke-HpvrChecked([string]$Executable,[string[]]$Arguments,[string]$Label){
    $script:sceneCalls.Add([pscustomobject]@{Executable=$Executable;Arguments=$Arguments;Label=$Label})
    if ($script:sceneMode -eq 'failure') { throw 'Synthetic preparation failure' }
    $isVerify=$Arguments -contains '--verify'
    if ($isVerify) {
        if ($script:sceneMode -eq 'verify-failure') { throw 'Synthetic cache verification failure' }
        'SCENE_VERIFY=PASS';return
    }
    $map=[int]$Arguments[4]
    $length=if($script:sceneMode -eq 'short'){8}else{64}
    [IO.File]::WriteAllBytes((Join-Path $Arguments[2] "map-$map.hpvc"),(New-Object byte[] $length))
    if($script:sceneMode -eq 'extra'){[IO.File]::WriteAllBytes((Join-Path $Arguments[2] 'unexpected.hpvc'),[byte[]](1))}
    'SCENE_PREPARE=PASS'
}
function New-HpvrSceneFixture([bool]$Challenge=$true, [bool]$Broom=$false, [bool]$Charms=$false, [bool]$Return=$false){
    $run=Join-Path $fixture ('private-'+[Guid]::NewGuid().ToString('N'))
    $stage=Join-Path $run 'HP'
    New-Item -ItemType Directory -Path (Join-Path $stage 'Maps') | Out-Null
    [IO.File]::WriteAllBytes((Join-Path $stage 'Maps/Lev_Tut1.unr'),[byte[]](1,2,3))
    if($Challenge){[IO.File]::WriteAllBytes((Join-Path $stage 'Maps/Lev_Tut1b.unr'),[byte[]](4,5,6))}
    if($Broom){[IO.File]::WriteAllBytes((Join-Path $stage 'Maps/Lev_Tut2.unr'),[byte[]](7,8,9))}
    if($Charms){[IO.File]::WriteAllBytes((Join-Path $stage 'Maps/Lev_Tut3.unr'),[byte[]](10,11,12))}
    if($Return){[IO.File]::WriteAllBytes((Join-Path $stage 'Maps/Lev_Tut3b.unr'),[byte[]](13,14,15))}
    return [pscustomobject]@{Run=$run;Stage=$stage}
}
$testScene=New-HpvrSceneFixture $true $true $true
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $true $true)
Assert-HpvrTest ($prepared.Count -eq 4 -and $prepared[3].path -eq 'Cache/Scenes/map-3.hpvc' -and $script:sceneCalls.Count -eq 8) 'All four maps are prepared and verified'
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture $true $true $true $true
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $true $true $true)
Assert-HpvrTest ($prepared.Count -eq 5 -and $prepared[4].path -eq 'Cache/Scenes/map-4.hpvc' -and $script:sceneCalls.Count -eq 10) 'All five release maps are prepared and verified'
foreach ($map in 0..4) {
    Assert-HpvrTest ($script:sceneCalls[$map].Arguments[4] -eq [string]$map -and $script:sceneCalls[5+$map].Arguments[4] -eq [string]$map -and $script:sceneCalls[5+$map].Arguments[-1] -eq '--verify') ("Five-map release independently verifies map $map")
    Assert-HpvrTest ($prepared[$map].sha256 -eq (Get-FileHash -LiteralPath (Join-Path $testScene.Stage $prepared[$map].path) -Algorithm SHA256).Hash) ("Five-map cache $map matches transfer entry")
}
$script:sceneCalls.Clear()
# Maps 5-29 are prepared and verified after the first five.
$testScene=New-HpvrSceneFixture $true $true $true $true
foreach ($row in @(Get-HpvrReleaseMapTable)[5..29]) { [IO.File]::WriteAllBytes((Join-Path $testScene.Stage $row.Package),[byte[]](20,[byte]$row.Id)) }
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $true $true $true @(5..29))
Assert-HpvrTest ($prepared.Count -eq 30 -and $prepared[29].path -eq 'Cache/Scenes/map-29.hpvc' -and $script:sceneCalls.Count -eq 60) 'Full campaign release prepares and verifies maps 0-29'
foreach ($map in 0..29) {
    Assert-HpvrTest ($script:sceneCalls[$map].Arguments[4] -eq [string]$map -and $script:sceneCalls[30+$map].Arguments[4] -eq [string]$map -and $script:sceneCalls[30+$map].Arguments[-1] -eq '--verify' -and $script:sceneCalls[$map].Arguments -notcontains '--developer') ("Map $map is cooked as a shipped map and verified")
}
# The first-level check runs in the same batch, before the levels, and does not count as a level.
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture $true
$companion=[pscustomobject]@{Executable=$sceneToolPath;Arguments=@($testScene.Stage,'--output',(Join-Path $testScene.Run 'PreparedScenes'),'--map','0');Label='first-level check';Name='first-level check';Report=(Join-Path $testScene.Run 'scene-report.txt')}
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $false $false $false @() $companion)
Assert-HpvrTest ($prepared.Count -eq 2 -and $script:sceneCalls.Count -eq 5 -and (Get-Content -LiteralPath $companion.Report) -eq 'SCENE_PREPARE=PASS') 'First-level check runs beside the levels and keeps its report'
Assert-HpvrTest ((Get-Content -LiteralPath (Join-Path $testScene.Run 'prepared-scene-1.txt')) -eq 'SCENE_PREPARE=PASS' -and $script:sceneCalls[2].Arguments[4] -eq '1') 'Level reports stay matched to their levels'
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture $true $true $true $true
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $true $true $true @(5)} 'Missing staged Hogwarts Grounds fails before native preparation'
Assert-HpvrTest ($script:sceneCalls.Count -eq 0) 'Missing staged map-5 package cannot invoke the preparation helper'
$testScene=New-HpvrSceneFixture
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run)
Assert-HpvrTest ($prepared.Count -eq 1 -and $prepared[0].path -eq 'Cache/Scenes/map-0.hpvc') 'Default installer prepares only map zero despite map one being present'
Assert-HpvrTest ($script:sceneCalls.Count -eq 2 -and $script:sceneCalls[0].Arguments.Count -eq 5 -and $script:sceneCalls[1].Arguments[-1] -eq '--verify') 'Every prepared map receives independent verification'
Assert-HpvrTest ($script:sceneCalls[0].Arguments[0] -eq $testScene.Stage -and $script:sceneCalls[0].Arguments[1] -eq '--output' -and $script:sceneCalls[0].Arguments[3] -eq '--map') 'Preparation CLI uses staged owned copy and explicit output/map'
Assert-HpvrTest ($script:sceneCalls[0].Arguments[2] -eq (Join-Path $testScene.Run 'PreparedScenes') -and -not (Test-HpvrWithin $script:sceneCalls[0].Arguments[2] $testScene.Stage)) 'Native preparation writes only to private sibling outside game-input tree'
Assert-HpvrTest ($prepared[0].bytes -eq 64 -and $prepared[0].sha256 -eq (Get-FileHash -LiteralPath (Join-Path $testScene.Stage $prepared[0].path) -Algorithm SHA256).Hash) 'Private import manifest hashes exact prepared bytes'
Assert-HpvrTest (-not (Test-Path -LiteralPath (Join-Path $testScene.Run 'PreparedScenes/map-0.hpvc'))) 'A verified cache is moved, not kept twice on the disk'
Assert-HpvrTest (-not (Test-Path -LiteralPath (Join-Path $owned 'Cache')) -and -not (Test-Path -LiteralPath (Join-Path $kit 'Cache'))) 'Preparation never writes original installation or release'
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true)
Assert-HpvrTest ($prepared.Count -eq 2 -and $prepared[1].path -eq 'Cache/Scenes/map-1.hpvc' -and $script:sceneCalls.Count -eq 4) 'IncludeChallenge prepares and verifies both exact map files'
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run ($alphaMaps -contains 1))
Assert-HpvrTest ($prepared.Count -eq 2 -and $script:sceneCalls.Count -eq 4 -and $prepared[0].path -eq 'Cache/Scenes/map-0.hpvc' -and $prepared[1].path -eq 'Cache/Scenes/map-1.hpvc') 'Alpha manifest produces exactly two prepared scenes without CLI opt-in'
foreach ($map in @(0,1)) {
    $prepareCall=$script:sceneCalls[$map]
    $verifyCall=$script:sceneCalls[2+$map]
    Assert-HpvrTest ($prepareCall.Arguments[4] -eq [string]$map -and $verifyCall.Arguments[4] -eq [string]$map -and $verifyCall.Arguments[-1] -eq '--verify') ("Alpha map $map is independently prepared and verified")
    Assert-HpvrTest ($prepared[$map].sha256 -eq (Get-FileHash -LiteralPath (Join-Path $testScene.Stage $prepared[$map].path) -Algorithm SHA256).Hash) ("Alpha map $map transfer entry matches prepared bytes")
}
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture $true $true
$prepared=@(Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $true)
Assert-HpvrTest ($prepared.Count -eq 3 -and $script:sceneCalls.Count -eq 6 -and $prepared[2].path -eq 'Cache/Scenes/map-2.hpvc') 'Three-map release prepares and verifies exactly three caches'
foreach ($map in @(0,1,2)) {
    Assert-HpvrTest ($script:sceneCalls[$map].Arguments[4] -eq [string]$map -and $script:sceneCalls[3+$map].Arguments[-1] -eq '--verify') ("Three-map release independently verifies map $map")
    Assert-HpvrTest ($prepared[$map].sha256 -eq (Get-FileHash -LiteralPath (Join-Path $testScene.Stage $prepared[$map].path) -Algorithm SHA256).Hash) ("Three-map cache $map matches transfer entry")
}
$script:sceneCalls.Clear()
$testScene=New-HpvrSceneFixture
$prepared=@(Invoke-HpvrScenePreparation '' $testScene.Stage $owned $kit $testScene.Run)
Assert-HpvrTest ($prepared.Count -eq 0 -and $script:sceneCalls.Count -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $testScene.Stage 'Cache'))) 'Legacy or explicit skipped preparation performs no cache work'
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $owned $owned $kit $fixture} 'Original installation cannot be preparation target'
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath (Join-Path $kit 'HP') $owned $kit $kit} 'Release directory cannot be preparation target'
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath (Join-Path $fixture 'other') $owned $kit $testScene.Run} 'Arbitrary non-staging output rejected'
$testScene=New-HpvrSceneFixture $false
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true} 'Missing requested challenge fails before native preparation'
Assert-HpvrTest ($script:sceneCalls.Count -eq 0) 'Unsafe targets and missing map cannot invoke helper'
$testScene=New-HpvrSceneFixture $true
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run $true $true} 'Missing requested broom map fails before native preparation'
Assert-HpvrTest ($script:sceneCalls.Count -eq 0) 'Missing broom map cannot invoke preparation helper'
foreach($mode in @('short','failure','verify-failure','extra')){
    $script:sceneMode=$mode
    $testScene=New-HpvrSceneFixture
    Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run} ("Reject prepared scene failure: $mode")
    if ($mode -eq 'verify-failure') {
        Assert-HpvrTest (-not (Test-Path -LiteralPath (Join-Path $testScene.Stage 'Cache/Scenes/map-0.hpvc'))) 'Failed native verification cannot copy cache into transferable game tree'
    }
}
$script:sceneMode='valid'
$testScene=New-HpvrSceneFixture
$cacheFolder=Join-Path $testScene.Stage 'Cache/Scenes'
New-Item -ItemType Directory -Path $cacheFolder | Out-Null
[IO.File]::WriteAllBytes((Join-Path $cacheFolder 'map-1.hpvc'),(New-Object byte[] 64))
$script:sceneCalls.Clear()
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run} 'First-map preparation cannot accidentally import a pre-existing second-map cache'
Assert-HpvrTest ($script:sceneCalls.Count -eq 0) 'Unexpected cache inventory rejected before helper execution'
$testScene=New-HpvrSceneFixture
$cacheParent=Join-Path $testScene.Stage 'Cache'
New-Item -ItemType Directory -Path $cacheParent | Out-Null
New-Item -ItemType Junction -Path (Join-Path $cacheParent 'Scenes') -Target $owned | Out-Null
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run} 'Cache junction cannot redirect preparation into original data'
Assert-HpvrTest ($script:sceneCalls.Count -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $owned 'map-0.hpvc'))) 'Rejected junction performs no native call or write to owned data'
$testScene=New-HpvrSceneFixture
New-Item -ItemType Junction -Path (Join-Path $testScene.Run 'PreparedScenes') -Target $owned | Out-Null
Assert-HpvrReject {Invoke-HpvrScenePreparation $sceneToolPath $testScene.Stage $owned $kit $testScene.Run} 'Native output junction cannot redirect preparation into original installation'
Assert-HpvrTest ($script:sceneCalls.Count -eq 0) 'Native output junction rejected before helper execution'
# The main installer must use one resolved selection for package closure,
# dialogue/audio enumeration, and scene preparation. No native tool is run.
$installerSource=Get-Content -LiteralPath (Join-Path $PSScriptRoot 'INSTALL-HPVR.ps1') -Raw
Assert-HpvrTest ($installerSource.Contains('$selectedMapIds = @(Get-HpvrReleaseMapIds $release -IncludeChallenge:$IncludeChallenge)') -and $installerSource.Contains('$withChallenge = $selectedMapIds -contains 1')) 'Main installer resolves manifest and legacy switch once'
Assert-HpvrTest ($installerSource.Contains('$withBroom = $selectedMapIds -contains 2')) 'Main installer resolves broom map from release metadata'
Assert-HpvrTest ($installerSource.Contains('Get-HpvrDependencySet $ownedRoot $graphProbe $withChallenge $withBroom')) 'Package import uses resolved map selection'
Assert-HpvrTest ($installerSource.Contains('Get-HpvrFrontendAudioPlan $stagedGame $frontendProbe $encodedRoot $privateRun $withChallenge $withBroom')) 'Speech and music enumeration uses the same resolved map selection'
Assert-HpvrTest ($installerSource.Contains('Invoke-HpvrScenePreparation $scenePreparationTool $stagedGame $ownedRoot $bundleRoot $privateRun $withChallenge $withBroom')) 'Prepared scenes use the same resolved map selection'
# The packager makes one release for both platforms and declares exactly the maps of its preparation tool.
$packagePath=Join-Path $PSScriptRoot '../workspace/PACKAGE-PLAYER.ps1'
$packageTokens=$null
$packageErrors=$null
$packageAst=[Management.Automation.Language.Parser]::ParseFile($packagePath,[ref]$packageTokens,[ref]$packageErrors)
Assert-HpvrTest ($packageErrors.Count -eq 0) 'Player packager parses without executing it'
$mapTables=@($packageAst.FindAll({param($node)
    $node -is [Management.Automation.Language.HashtableAst] -and
    @($node.KeyValuePairs | Where-Object {$_.Item1.Extent.Text -eq 'mapIds'}).Count -eq 1
},$true))
Assert-HpvrTest ($mapTables.Count -eq 1) 'Packager has one explicit release map declaration'
$mapValue=@($mapTables[0].KeyValuePairs | Where-Object {$_.Item1.Extent.Text -eq 'mapIds'})[0].Item2.Extent.Text
$hpvrShippedMapIds=@(0..29)
$roundtrip=(& ([scriptblock]::Create('[pscustomobject]@{ mapIds = ' + $mapValue + ' }')) | ConvertTo-Json -Depth 4) | ConvertFrom-Json
Assert-HpvrTest ($roundtrip.mapIds -is [Array] -and ($roundtrip.mapIds -join ',') -eq (@(0..29) -join ',')) 'Packager declares maps 0-29 as a JSON array'
Assert-HpvrTest (@(Get-HpvrReleaseMapIds ([pscustomobject]@{versionCode=100;mapIds=@($roundtrip.mapIds)})).Count -eq 30) 'Installer accepts the packager declaration'
$packageSource=Get-Content -LiteralPath $packagePath -Raw
Assert-HpvrTest ($packageSource.Contains('--shipped-maps') -and $packageSource.Contains("executable = 'pcvr/HarryPotterVR.exe'") -and $packageSource.Contains("HPVR_DEVELOPER_MAPS=ON; package a build made without")) 'Packager reads the preparation tool, holds the PC VR build and refuses developer builds'
foreach ($launcher in @('PLAY-PCVR.bat', 'PLAY-PCVR-STEAMVR.bat', 'PLAY-PCVR-META.bat', 'PLAY-PCVR-VD.bat')) {
    Assert-HpvrTest ((Get-Content -LiteralPath (Join-Path $PSScriptRoot "pcvr/$launcher") -Raw).Contains('"%~dp0pcvr\HarryPotterVR.exe" %*') -and $packageSource.Contains("'$launcher'")) "$launcher starts the packaged PC VR build"
}
# One version everywhere a player or a tool can read it.
$repository=Join-Path $PSScriptRoot '../..'
$gradleSource=Get-Content -LiteralPath (Join-Path $repository 'android/app/build.gradle') -Raw
Assert-HpvrTest ($gradleSource -match "versionName '([0-9]+\.[0-9]+\.[0-9]+)'") 'build.gradle has a version name'
$releaseVersion=$Matches[1]
Assert-HpvrTest ($gradleSource -match 'versionCode (\d+)' -and [int]$Matches[1] -ge $campaignCode) 'build.gradle has a full-campaign versionCode'
Assert-HpvrTest ((Get-Content -LiteralPath (Join-Path $repository 'src/quest/include/hpvr/quest_welcome.h') -Raw).Contains('kPlayerVersion="' + $releaseVersion + '"')) 'The welcome page shows the build version'
Assert-HpvrTest ((Get-Content -LiteralPath (Join-Path $PSScriptRoot 'CHANGELOG.md') -Raw) -match ('(?m)^## ' + [regex]::Escape($releaseVersion) + '\b')) 'The changelog has an entry for this version'
foreach ($document in @('README.md', 'tools/release/PLAYER-INSTALL.md', 'docs/RELEASE-BUILD.md')) {
    Assert-HpvrTest ((Get-Content -LiteralPath (Join-Path $repository $document) -Raw).Contains($releaseVersion)) "$document names version $releaseVersion"
}
# Audio uses synthetic probe output; no original clips or native programs are used.
$script:audioCalls = [Collections.Generic.List[object]]::new()
$script:audioMode = 'valid'
function Invoke-HpvrChecked([string]$Executable, [string[]]$Arguments, [string]$Label) {
    $script:audioCalls.Add([pscustomobject]@{Arguments=$Arguments; Label=$Label})
    $passRoot = $Arguments[1]
    New-Item -ItemType Directory -Path $passRoot -Force | Out-Null
    $map = if ($Arguments -contains '--map') { [int]$Arguments[[array]::IndexOf($Arguments, '--map') + 1] } else { -1 }
    $rows = [Collections.Generic.List[string]]::new()
    $count = if ($script:audioMode -eq 'truncated') { 2 } else { 20 }
    for ($index = 0; $index -lt $count; ++$index) {
        $key = 'Shared' + $index + '.0123abcd.s16'
        $rows.Add($key + "`t1")
        if ($script:audioMode -ne 'missing-source' -or $index -ne 0) {
            $bytes = if ($script:audioMode -eq 'conflicting-source' -and $map -eq 1 -and $index -eq 0) { [byte[]](9,8,7) } else { [byte[]](1,2,3) }
            [IO.File]::WriteAllBytes((Join-Path $passRoot ($key + '.mp2')), $bytes)
        }
    }
    if ($script:audioMode -eq 'duplicate') { $rows.Add($rows[0]) }
    if ($script:audioMode -eq 'unsafe-name') { $rows.Add("../escape.0123abcd.s16`t1") }
    if ($script:audioMode -eq 'channel-mismatch') { $rows.Add("Invalid.0123abcd.stereo.s16`t1") }
    if ($map -eq 12) {  # Lev2_fire1 music names contain '-'
        $rows.Add("JS_GreenCauldron-24.0123abcd.stereo.s16`t2")
        [IO.File]::WriteAllBytes((Join-Path $passRoot 'JS_GreenCauldron-24.0123abcd.stereo.s16.mp2'), [byte[]](7,7,7))
    }
    $unique = 'Map' + ($map + 1) + '.0123abcd.s16'
    $rows.Add($unique + "`t1")
    [IO.File]::WriteAllBytes((Join-Path $passRoot ($unique + '.mp2')), [byte[]](4,5,6))
    [IO.File]::WriteAllLines((Join-Path $passRoot 'audio-plan.tsv'), $rows)
    'FRONTEND=PASS'
}
function New-HpvrAudioFixture {
    $run = Join-Path $fixture ('audio-' + [Guid]::NewGuid().ToString('N'))
    $encoded = Join-Path $run 'encoded-private'
    New-Item -ItemType Directory -Path $encoded | Out-Null
    return [pscustomobject]@{Run=$run; Encoded=$encoded}
}
foreach ($challenge in @($false, $true)) {
    $script:audioCalls.Clear()
    $audioFixture = New-HpvrAudioFixture
    $plan = Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $challenge
    Assert-HpvrTest ($plan.Count -eq 21 -and $script:audioCalls.Count -eq 1) 'Legacy audio extraction remains a single pass'
    Assert-HpvrTest (($script:audioCalls[0].Arguments -contains '--challenge') -eq $challenge -and $script:audioCalls[0].Arguments -notcontains '--map') 'Legacy probe keeps compatible challenge argument'
}
$script:audioCalls.Clear()
$audioFixture = New-HpvrAudioFixture
$plan = Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true
Assert-HpvrTest ($plan.Count -eq 23 -and $script:audioCalls.Count -eq 3) 'Three-map audio merges distinct clips and deduplicates shared originals'
foreach ($map in @(0,1,2)) {
    Assert-HpvrTest ($script:audioCalls[$map].Arguments[-2] -eq '--map' -and $script:audioCalls[$map].Arguments[-1] -eq [string]$map) ("Map $map audio is enumerated explicitly")
    $key = 'Map' + ($map + 1) + '.0123abcd.s16'
    Assert-HpvrTest ($plan.ContainsKey($key) -and (Test-Path -LiteralPath (Join-Path $audioFixture.Encoded ($key + '.mp2')))) ("Map $map unique speech reaches the shared decoding input")
}
foreach ($mode in @('truncated', 'duplicate', 'unsafe-name', 'channel-mismatch', 'missing-source', 'conflicting-source')) {
    $script:audioMode = $mode
    $audioFixture = New-HpvrAudioFixture
    Assert-HpvrReject { Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true } ("Invalid audio union fails closed: $mode")
}
Assert-HpvrReject { Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $false $true } 'Broom audio cannot bypass the preceding map'
$script:audioMode = 'valid'
$script:audioCalls.Clear()
$audioFixture = New-HpvrAudioFixture
$plan = Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $true
Assert-HpvrTest ($plan.Count -eq 24 -and $script:audioCalls.Count -eq 4 -and $script:audioCalls[3].Arguments[-1] -eq '3') 'Charms audio is included and deduplicated'
$script:audioCalls.Clear()
$audioFixture = New-HpvrAudioFixture
$plan = Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $true $true
Assert-HpvrTest ($plan.Count -eq 25 -and $script:audioCalls.Count -eq 5 -and $script:audioCalls[4].Arguments[-1] -eq '4') 'Return-map audio is enumerated and merged with preceding levels'
Assert-HpvrReject { Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $false $true } 'Return audio cannot omit Charms'
Assert-HpvrTest (@($script:audioCalls | Where-Object { $_.Arguments -contains '--world-audio' }).Count -eq 0) 'Quest audio plan never asks for world-audio clips'
# PCVR has no runtime MPEG decoder: every probe pass also plans the map's world-audio clips.
$script:audioCalls.Clear()
$audioFixture = New-HpvrAudioFixture
$plan = Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $true $true @() $true
Assert-HpvrTest ($plan.Count -eq 25 -and $script:audioCalls.Count -eq 5 -and
    @($script:audioCalls | Where-Object { $_.Arguments[-1] -eq '--world-audio' -and $_.Arguments -contains '--map' }).Count -eq 5) 'PCVR audio passes request world-audio clips on every map'
Assert-HpvrTest ($installerSource.Contains('$withReturn $laterMapIds ($Platform -eq ''PCVR'')')) 'Only the PCVR install plans world-audio clips'
# One probe pass per map; every pass feeds the shared pre-decoded cue cache.
$script:audioCalls.Clear()
$audioFixture = New-HpvrAudioFixture
$plan = Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $true $true @(5..29)
Assert-HpvrTest ($plan.Count -eq 51 -and $script:audioCalls.Count -eq 30 -and $plan['JS_GreenCauldron-24.0123abcd.stereo.s16'] -eq 2) 'Campaign audio adds one probe pass per map, accepts hyphenated music cues and deduplicates shared cues'
foreach ($map in 5..29) {
    Assert-HpvrTest ($script:audioCalls[$map].Arguments[-2] -eq '--map' -and $script:audioCalls[$map].Arguments[-1] -eq [string]$map) ("Map $map cues are enumerated explicitly")
    Assert-HpvrTest ($plan.ContainsKey('Map' + ($map + 1) + '.0123abcd.s16')) ("Map $map cue reaches the shared decoding input")
}
Assert-HpvrTest (@(Get-ChildItem -LiteralPath $audioFixture.Run -Directory -Filter 'encoded-map-*').Count -eq 0) 'Per-map copies of encoded clips are removed after the merge'
Assert-HpvrReject { Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $true $false @(5) } 'Later audio cannot omit Hogwarts Return'
Assert-HpvrReject { Get-HpvrFrontendAudioPlan $owned 'synthetic-audio.exe' $audioFixture.Encoded $audioFixture.Run $true $true $true $true @(6) } 'Later audio cannot skip Hogwarts Grounds'
# Contract probe: the bundled cook tool must ship every declared map.
$script:probeOutput = 'SHIPPED_MAPS=0,1,2,3,4,5'
$script:probeCalls = 0
function Invoke-HpvrChecked([string]$Executable,[string[]]$Arguments,[string]$Label) { ++$script:probeCalls; $script:probeOutput; 'CAMPAIGN_SHIPPED=0' }
Assert-HpvrToolShipsMaps 'synthetic-prepare.exe' @(0,1,2,3,4)
Assert-HpvrTest ($script:probeCalls -eq 0) 'Five-map releases never call the newer --shipped-maps probe'
Assert-HpvrToolShipsMaps 'synthetic-prepare.exe' @(0,1,2,3,4,5)
Assert-HpvrTest ($script:probeCalls -eq 1) 'Map-5 release probes the cook tool once'
Assert-HpvrReject { Assert-HpvrToolShipsMaps 'synthetic-prepare.exe' @(0..29) } 'Full campaign manifest with older tools is rejected'
$script:probeOutput = 'SHIPPED_MAPS=' + (@(0..29) -join ',')
Assert-HpvrToolShipsMaps 'synthetic-prepare.exe' @(0..29)
Assert-HpvrTest $true 'Full campaign tools accept a full campaign manifest'
$script:probeOutput = 'garbage'
Assert-HpvrReject { Assert-HpvrToolShipsMaps 'synthetic-prepare.exe' @(0..5) } 'Unreadable probe output fails closed'
Assert-HpvrToolShipsMaps '' @(0..29)
Assert-HpvrTest $true 'Releases without a preparation tool skip the probe'
Assert-HpvrTest ($installerSource.Contains('Assert-HpvrToolShipsMaps (Get-HpvrScenePreparationTool $bundleRoot $release) $selectedMapIds') -and
    $installerSource.IndexOf('Assert-HpvrToolShipsMaps (Get-HpvrScenePreparationTool') -lt $installerSource.IndexOf('$dependencies = Get-HpvrDependencySet')) 'Main installer probes the tools before staging any data'
Assert-HpvrTest ($installerSource.Contains('Get-HpvrDependencySet $ownedRoot $graphProbe $withChallenge $withBroom $withCharms $withReturn $laterMapIds') -and
    $installerSource.Contains('$privateRun $withChallenge $withBroom $withCharms $withReturn $laterMapIds') -and
    $installerSource.Contains('Invoke-HpvrScenePreparation $scenePreparationTool $stagedGame $ownedRoot $bundleRoot $privateRun $withChallenge $withBroom $withCharms $withReturn $laterMapIds')) 'Packages, cues and scenes use the same later-map selection'

$permissionCommands = @(Get-HpvrDataPermissionCommands @('system/HPBase.u','Cache/Audio/test.s16','Cache/Scenes/map-3.hpvc'))
$permissionText = $permissionCommands -join "`n"
Assert-HpvrTest ($permissionCommands.Count -eq 2) 'Permission repair batches directories before files'
foreach ($suffix in @('/HP', '/HP/system', '/HP/Cache', '/HP/Cache/Audio', '/HP/Cache/Scenes')) {
    Assert-HpvrTest ($permissionCommands[0].Contains("$suffix'")) "Permission repair includes parent $suffix"
}
Assert-HpvrTest ($permissionCommands[0].Contains('chmod o+rx') -and $permissionCommands[1].Contains('chmod o+r')) 'Minimal read and directory traverse rights'
Assert-HpvrTest ($permissionText.Contains('stat -c %a') -and $permissionText.Contains('DATA_PERMISSION_FAILURE')) 'Modes are read back, not inferred from successful chmod'
Assert-HpvrTest ((@(Get-HpvrDataPermissionCommands @('Maps/test.unr') $true) -join '') -notmatch 'stat -c') 'Current APK uses actual application reads on masked storage'
Assert-HpvrTest ($installerSource.Contains('HPVR_DATA_ACCESS=PASS files=') -and $installerSource.Contains('Broadcast completed: result=-1')) 'Application probe must explicitly succeed'
Assert-HpvrTest ($permissionText.Contains('test ! -L') -and -not $permissionText.Contains('chmod -R') -and -not $permissionText.Contains('777')) 'No recursive or world-write permission changes'
# Windows PowerShell drops double quotes inside a program's argument: a command with them reaches the headset changed,
# and a name with a blank (Textures/Harry Potter.utx) falls apart.
foreach ($probe in @($true, $false)) {
    $blankCommands = @(Get-HpvrDataPermissionCommands @('Textures/Harry Potter.utx', 'system/HPBase.u') $probe)
    Assert-HpvrTest (($blankCommands -join '').Contains("/HP/Textures/Harry Potter.utx'")) 'A name with a blank is quoted'
    foreach ($command in $blankCommands) {
        Assert-HpvrTest (-not $command.Contains('"')) 'Headset commands have no double quotes'
        Assert-HpvrTest ($command.StartsWith('set -f; IFS=; ')) 'Names are not split or expanded on the headset'
    }
}
Assert-HpvrTest ((@(Get-HpvrDataPermissionCommands @('Maps/test.unr') $true) -join '').Contains('{ chmod o+r $p 2>/dev/null || test ! -O $p; }')) 'The file name stays in the command'
# The same commands through a real program call, when a POSIX shell is installed (Git for Windows).
$posixShell = @("$env:ProgramFiles\Git\usr\bin\dash.exe", "$env:ProgramFiles\Git\usr\bin\sh.exe") | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if ($posixShell) {
    $shellRoot = Join-Path $FixtureRoot 'shell root'
    foreach ($relative in @('Textures/Harry Potter.utx', 'system/HPBase.u')) {
        $null = New-Item -ItemType Directory -Force (Split-Path -Parent (Join-Path $shellRoot $relative))
        [IO.File]::WriteAllText((Join-Path $shellRoot $relative), 'data')
    }
    foreach ($command in @(Get-HpvrDataPermissionCommands @('Textures/Harry Potter.utx', 'system/HPBase.u') $true)) {
        $local = $command.Replace('/storage/emulated/0/Android/data/io.github.hpvr.quest/files/HP', $shellRoot.Replace('\', '/'))
        & $posixShell -c $local
        Assert-HpvrTest ($LASTEXITCODE -eq 0) 'The shell accepts a name with a blank'
        & $posixShell -c $local.Replace('Harry Potter.utx', 'Harry Missing.utx').Replace('/Textures''', '/Missing''') 2>$null
        Assert-HpvrTest ($LASTEXITCODE -ne 0) 'A missing name still stops the installation'
    }
}
foreach ($unsafe in @('saves/slot.sav','../Maps/map.unr',"Maps/bad'file",'/sdcard/other','Cache/../outside')) {
    Assert-HpvrReject { Get-HpvrDataPermissionCommands @($unsafe) } 'Unsafe permission target rejected'
}
Assert-HpvrReject { Get-HpvrDataPermissionCommands @() } 'Empty permission import rejected'
Assert-HpvrTest ($installerSource.IndexOf('Assert-HpvrSameSigner (Join-Path') -gt 0 -and $installerSource.IndexOf('Assert-HpvrSameSigner (Join-Path') -lt $installerSource.IndexOf('$dependencies = Get-HpvrDependencySet')) 'The signing key is checked before any data is staged'
Assert-HpvrTest ($installerSource.Contains('$laterMapIds $firstLevelCheck)') -and $installerSource.Contains('$GamePath = Get-HpvrTypedPath $GamePath')) 'Main installer passes the first-level check and cleans the typed folder'
$script:permissionCalls = 0
function Invoke-HpvrChecked([string]$Executable,[string[]]$Arguments,[string]$Label) {
    ++$script:permissionCalls
    throw 'Synthetic chmod/readback failure'
}
Assert-HpvrReject { Set-HpvrDataPermissions 'synthetic-adb' @('-s','test') @('Maps/test.unr') } 'Permission failure prevents success'
Assert-HpvrTest ($script:permissionCalls -eq 1) 'Stop at first failed permission batch'
Assert-HpvrTest ($installerSource.IndexOf('Set-HpvrDataPermissions $adb') -lt $installerSource.IndexOf('INSTALL=PASS DATA_IMPORT')) 'Access verification precedes installation success'
Assert-HpvrTest ($installerSource.Contains("if (-not `$PrepareOnly -and `$Platform -eq 'Quest')")) 'PCVR install never looks for adb or a headset'
Assert-HpvrTest ($installerSource.IndexOf("if (`$Platform -eq 'PCVR')") -lt $installerSource.IndexOf('$apk = Join-Path $bundleRoot $release.apk')) 'PCVR install returns before any APK step'
Assert-HpvrTest ($installerSource.IndexOf("throw 'This is the PCVR release.") -gt 0 -and $installerSource.IndexOf("throw 'This is the Quest release.") -gt 0) 'Release / platform mismatch is rejected both ways'
# The real parallel runner, with harmless Windows commands: results stay in job order, a failure stops the
# batch and names the job, and arguments with blanks, quotes and trailing backslashes survive.
. (Join-Path $PSScriptRoot 'INSTALL-HPVR.ps1') -LibraryOnly
$shell = Join-Path $PSHOME 'powershell.exe'
$jobs = @(foreach ($value in 1..4) {
    [pscustomobject]@{ Executable = $env:ComSpec; Label = "job $value"; Name = "job $value"
        Arguments = @('/d', '/c', "ping -n $(5 - $value) 127.0.0.1 >nul & echo result-$value") }
})
$parallel = Invoke-HpvrBatch $jobs 4 'Test'
Assert-HpvrTest ($parallel.Count -eq 4 -and (@($parallel | ForEach-Object { ([string]$_[0]).Trim(' "') }) -join ',') -eq 'result-1,result-2,result-3,result-4') 'Parallel results keep the job order'
$failed = $null
try { $null = Invoke-HpvrBatch @($jobs[0], [pscustomobject]@{ Executable = $env:ComSpec; Label = 'broken job'; Name = 'broken'; Arguments = @('/d', '/c', 'exit 7') }) 2 'Test' } catch { $failed = $_.Exception.Message }
Assert-HpvrTest ($failed -match 'broken job failed \(exit 7\)') 'A failed parallel job stops the installer with its name'
$tricky = @('C:\My Games\', 'plain', 'a"b', '')
$echoScript = Join-Path $fixture 'echo arguments.ps1'
Set-Content -LiteralPath $echoScript -Value '$args | ForEach-Object { "[$_]" }' -Encoding ASCII
$echoed = Invoke-HpvrBatch @([pscustomobject]@{ Executable = $shell; Label = 'echo'; Name = 'echo'; Arguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $echoScript) + $tricky }) 2 'Test'
Assert-HpvrTest ((@($echoed[0]) -join '') -ceq '[C:\My Games\][plain][a"b][]') 'Arguments reach the helper unchanged'
Assert-HpvrReject { Assert-HpvrFreeSpace $fixture 1e9 'This test' } 'A drive without enough space is refused before any work'
Assert-HpvrFreeSpace '\\server\share\folder' 1e9 'This test'
Assert-HpvrTest $true 'Network folders skip the free-space check'
Write-Output "PLAYER_INSTALL_TESTS=PASS checks=$script:checks device_actions=0 native_tools_executed=0 fixtures=$fixture"
