# Harry Potter VR installation

Harry Potter VR is an unofficial port for Quest 3 and PC VR. One release ZIP holds
both versions and one installer, which prepares all 30 levels from your own copy
of the game. The ZIP contains the Quest APK, the PC VR program, an offline
voice-recognition model and Windows import tools, **not game assets, player recordings or saves**.

| You want to play on | Run | Then start |
| --- | --- | --- |
| Quest 3, standalone | `INSTALL.bat` | Harry Potter VR in **Unknown Sources** on the headset |
| Quest 3, without a PC | see [Setup on the headset](#setup-on-the-headset) | the same |
| SteamVR, Meta Quest Link, Virtual Desktop | `INSTALL-PCVR.bat` | `PLAY-PCVR.bat` or the launcher for your software |

PC VR details, controls and saves are in `PCVR-README.md` beside this file
(`tools/release/pcvr/README.md` in the source repository).

## Requirements

- Your own installed US PC copy of *Harry Potter and the Sorcerer's Stone*
  (2001). Other editions and modified packages are not supported.
- 64-bit Windows 10 or 11 with PowerShell 5.1 or newer. The Microsoft Visual C++ runtime
  that the tools need is in the ZIP.
- For Quest: a Quest 3 in developer mode, with USB debugging authorized for this PC.
  Android Platform Tools (`adb.exe`) are downloaded from Google if missing.
  On the first download, review the Android SDK terms and type `YES` to accept.
- FFmpeg is downloaded automatically if it is not already installed. The first
  download needs internet access (about 106 MB); later installs reuse its cache.
- Free space: 4 GB on the PC while installing. The installed data takes 3 GB
  on the headset, or on the PC for PC VR.

Extract the entire ZIP into a folder outside the PC game installation. Obtain it
from the author's trusted release channel: the hash manifest checks file
integrity, not the identity of an untrusted download.

## Install

Double-click `INSTALL.bat` (Quest) or `INSTALL-PCVR.bat` (PC VR) and enter the game
folder containing `Maps`, `Textures`, `Sounds`, `Music` and `system`. You can paste
the path or drop the folder on the window; quotes around the path are fine.
Missing FFmpeg and ADB are downloaded and cached automatically. The banner
must say `Harry Potter VR installer (revision 10)` and the installer must announce 30 levels.
To use existing tools explicitly:

```powershell
.\tools\INSTALL-HPVR.ps1 -GamePath 'C:\Program Files\HP' -AdbPath 'C:\Android\platform-tools\adb.exe' -FfmpegPath 'C:\ffmpeg\bin\ffmpeg.exe'
```

Import success requires matching file hashes and a successful access check.
Shell ownership of copied data is normal. The installer adds `o+rx` to HP data
directories and `o+r` to imported files. The app returns `DATA_ACCESS=PASS` after
opening imported files from its own background process, without opening
the VR activity. The installer
does not use `777`, change ownership or modify saves/settings. A failed permission
check stops installation rather than reporting false success. Start the app only
after a complete successful import. This installer uses Windows host tools;
native macOS preparation is not provided by this package.

If PowerShell blocks the script, use the CMD wrapper with the same arguments:

```bat
INSTALL.bat -GamePath "C:\Program Files\HP" -AdbPath "C:\Android\platform-tools\adb.exe" -FfmpegPath "C:\ffmpeg\bin\ffmpeg.exe"
```

The wrapper's execution-policy override affects only its child process. For
multiple connected devices, add `-DeviceSerial` with the serial from `adb devices`.

`-FfmpegPath` and `-AdbPath` are optional: an explicit path takes priority, then PATH/common
locations, then the verified cache, then automatic download. Missing or mistyped
explicit paths are reported instead of silently downloading another copy.
Use `-NoToolDownload` to disable downloads; a verified cached copy still works.

The automatic download is the pinned Windows x64 FFmpeg 9.0.1 essentials build
from [Gyan's versioned GitHub mirror](https://github.com/GyanD/codexffmpeg/releases/tag/9.0.1).
The [Gyan builds site](https://www.gyan.dev/ffmpeg/builds/) is a distributor linked by
[ffmpeg.org](https://ffmpeg.org/download.html). Archive and executable SHA-256
hashes are verified before use. It is cached under
`%LOCALAPPDATA%\HPVR\Tools\ffmpeg-9.0.1`, together with its GPLv3 license and
README. No administrator access, global installation or PATH changes are made.
If the download fails, rerun the installer or supply `-FfmpegPath` manually.

ADB uses the versioned Windows Android Platform Tools 36.0.2 archive from
[Google](https://developer.android.com/tools/releases/platform-tools) (about 7 MB).
The archive, ADB executable, both required DLLs, license notices and version file
are SHA-256 verified and cached under `%LOCALAPPDATA%\HPVR\Tools\platform-tools-36.0.2`.
The installer does not install USB drivers or change PATH. Existing ADB and
offline preparation do not require a download or the license prompt.
If no authorized headset is found, enable developer mode, connect a USB data
cable, put on the headset and accept its USB debugging prompt, then rerun.

The installer checks hashes, prepares the game packages, the audio and all 30 levels
in a private working directory, and shows how much is left. On the test PC
(12 cores, busy with other work) this took 11 to 14 minutes; an older PC needs longer. Then it installs the APK and copies
the data to the headset with SHA-256 readback, or moves the data into place for PC VR.
It does not edit or start the original game, import PC executables/DLLs, launch the
VR game, uninstall an app, or write saves/settings.

Levels are prepared several at a time. The number depends on the free memory and
the processor. On a PC that must stay responsive, or if it runs out of memory, add `-Workers 1`.

The original game folder must be complete: all files of the 30 levels are checked at the start,
and a missing file is named in the error. Data from an older version of this port is replaced;
saves are not touched. `-SkipScenePreparation` is available for troubleshooting only; levels then
load much more slowly on Quest. Do not mix tools or prepared data from different releases.

After `INSTALL=PASS DATA_IMPORT=PASS`, open **Harry Potter VR** in the
headset's Unknown Sources list.

## Setup on the headset

The Quest app can prepare the game by itself, without a PC.

1. Copy the whole installed US PC game folder to the headset, for example to `Download/HP`.
2. Install the app with VR Mods Hub 0.3.0 or later, or install `HPVR-Quest.apk` from this ZIP, and start it.
3. The app opens a normal window. Press **Choose the game folder**, open your folder, press
   **Use this folder** and allow access. Android does not let you choose `Download` itself, only a folder in it.
4. Wait about 10 minutes with the headset on. The app copies the game, checks it and prepares all 30 levels
   and the sounds. It needs about 3.5 GB of free space. Then the game starts by itself.

If the setup is interrupted, start the app again: it continues where it stopped. Afterwards you
can delete your copy in `Download`. The app has no network access and does not change that copy. An app updated from
0.1.4.1 asks for the folder once, because the new levels need it; saves are kept. Data that
the PC installer put on the headset is replaced.

## Existing builds

The app ID is `io.github.hpvr.quest`. If Android reports
`INSTALL_FAILED_UPDATE_INCOMPATIBLE`, or the installer says so before it starts the
preparation, the installed app has a different signing key. **Do not uninstall it to bypass the error: that can erase saves, settings
and imported data. Contact the author for migration.** The installer does not
uninstall apps or bypass downgrade protection.

Version 0.9.0 uses Android version code 101. It updates any earlier public release in place and
keeps its saves. When you update from a PC, use the complete installer kit, not just the APK: the new version
needs newly prepared data for every level.

## Offline preparation and storage

To prepare and validate data without installing or using ADB:

```powershell
.\tools\INSTALL-HPVR.ps1 -GamePath 'C:\Program Files\HP' -FfmpegPath 'C:\ffmpeg\bin\ffmpeg.exe' -PrepareOnly
```

Add `-Platform PCVR` to prepare the PC VR data.

`PREPARE=PASS` means local conversion succeeded, not installation. A later normal
install creates a fresh working folder; it does not reuse the previous one.
Use `-WorkRoot 'D:\HPVR-PrivateData'` for a different working location outside both
the release and the original game directories.

The default working location is `%LOCALAPPDATA%\HPVR\PrivateData\import-...`.
The installer prints the exact path and removes the folder after a successful installation
(`-KeepWorkingData` keeps it). It is retained after errors and after `-PrepareOnly`; you
may delete it, and older `import-...` folders, at any time.
Do not distribute it: it contains your game packages, decoded audio and derived
scene data.

PC VR data is stored in `%LOCALAPPDATA%\HPVR\PCVR\HP`; pass `-PcvrDataRoot` for another folder.
On Quest, data is stored under:

```text
/sdcard/Android/data/io.github.hpvr.quest/files/HP/
```

`HP/Cache/Audio/` contains source-fingerprinted 48 kHz signed 16-bit PCM: stereo
music, mono speech/effects. Import uses external storage and works with the
non-debuggable release; private saves are separate.

`HP/Cache/Scenes/map-0.hpvc` to `map-29.hpvc` are the prepared levels, in the
order of the story. Their SHA-256 hashes are checked on the
headset along with the other imported files. They are private game-derived
data and are never included in the public release ZIP. On Quest, a missing or
incompatible file makes the game rebuild that level from the game packages, which is slow;
rerun the installer from the matching release to restore it.

## Voice casting and privacy

Voice casting is optional. When enabled, it uses the headset microphone (on Quest with
Android's microphone permission, on PC the Windows default microphone) and recognizes spells locally; it does not need
an online speech service. The player build does not save voice recordings.
It is an experimental feature; some
pronunciations may be missed. Voice and gesture casting are disabled while
flying. The in-game Controls submenu explains each casting mode.
Private diagnostic recordings, test audio and diagnostic APKs are not part of
this release. The model's license notices are included in `THIRD-PARTY/`.

Share only the unmodified no-assets release ZIP, not prepared data or headset
backups. Feedback and updates:
[Discord](https://discord.com/channels/747967102895390741/1547254536203407390).
