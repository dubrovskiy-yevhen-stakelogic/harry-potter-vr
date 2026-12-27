# PC VR build (Windows x64)

The PC VR version is the Quest runtime (`android/app/src/main/cpp`) compiled for
Windows with OpenXR `XR_KHR_vulkan_enable2`. Android-only pieces are swapped for small Windows layers in `pcvr/`:

| Android | PCVR |
| --- | --- |
| `android_main.cpp` (native activity, JNI) | `pcvr/src/pcvr_main.cpp`: desktop OpenXR host, runtime selection, headset wait |
| `android/log.h` | `pcvr/compat/android/log.h` → `pcvr_log.cpp` (console + `hpvr-pcvr.log`) |
| AAudio output and microphone | `pcvr/compat/aaudio/AAudio.h` → `aaudio_wasapi.cpp` (WASAPI shared mode, follows the default device) |
| `AMediaCodec` MPEG decoder | none: the installer always prepares PCM caches |
| Voice model from APK assets | `voice/` beside the exe; sherpa-onnx Windows DLLs |
| Fixed `/data/.../SaveGames` check | `%LOCALAPPDATA%\HPVR\PCVR\files\SaveGames` (never inside game data) |

Shared-source changes are guarded by `__ANDROID__` / `_WIN32` / `HPVR_PCVR`, so
the Quest APK keeps its behaviour. PCVR additions: suggested bindings for
Index, WMR and Vive controllers, and **both grips + B** for the VR menu
beside holding the left Menu button (SteamVR may reserve it).

## Build

Requires Visual Studio 2022 (C++ x64), the Vulkan SDK, the Khronos
[OpenXR SDK 1.1.58](https://github.com/KhronosGroup/OpenXR-SDK-Source/releases/tag/release-1.1.58) for
Windows (the released loader package, or a Release build tree of the source), and the voice
dependencies from `tools/voice/FETCH-VOICE-DEPENDENCIES.ps1`.

```powershell
.\tools\workspace\BUILD-PCVR.ps1 -OpenXrRoot 'D:\sdk\openxr-1.1.58'   # -> build\pcvr\HarryPotterVR.exe
```

`-OpenXrRoot` can also be set as the environment variable `HPVR_OPENXR_ROOT`; without both the script
looks in `local/openxr-1.1.58`. The player ZIP with both platforms is made by
`PACKAGE-PLAYER.ps1`, see [RELEASE-BUILD.md](RELEASE-BUILD.md).

The version comes from `android/app/build.gradle`. The package ships the exe,
`openxr_loader.dll`, the voice runtime, the app-local MSVC runtime, the voice
model, installer helpers and launchers; never game data.

Packager options: `-ArtifactsRoot <dir>` puts the player folder and ZIP under
another real (non-link) directory, e.g. a build drive, instead of `artifacts/`;
`-VoiceAssetRoot <dir>` takes the `hpvr-voice` files from another folder (still
checked against `tools/voice/VOICE-ASSETS.psd1`); `-OpenXrLicense <file>` names the
license text when it is not inside the SDK folder.
A build made with `-DeveloperMaps` is refused.

## Install and run

`INSTALL-PCVR.bat` runs `tools/INSTALL-HPVR.ps1 -Platform PCVR`: the same
preparation as for Quest, then a verified move to `%LOCALAPPDATA%\HPVR\PCVR\HP`
instead of `adb push`. PCVR has no runtime MPEG decoder, so the PCVR install
also asks `hpvr_quest_frontend_probe --world-audio` for each map's MPEG
world-audio clips (mover / SpecialEvent one-shots, positional loops) and
pre-decodes them into `Cache/Audio`; without them those sounds log
`MISSING_PCM` and stay silent. The Quest plan is unchanged (AMediaCodec).
`PLAY-PCVR-*.bat` set `HPVR_XR_RUNTIME`
(`auto|system|steamvr|meta|vdxr`) for the process; `XR_RUNTIME_JSON` always
wins. `--data <dir>` or `HPVR_DATA` override the data folder.

## Testing without a headset

Any OpenXR runtime that simulates a headset can run the game: point `XR_RUNTIME_JSON` at its
manifest. `HPVR_MUTE=1` silences the speakers, `--data <dir>` selects a prepared HP folder and
`--start-map <id>` starts a level directly.

A prepared HP folder is the installer output (`INSTALL-HPVR.ps1 -Platform PCVR
-PcvrDataRoot <dir>`). The scene caches must match this checkout's cook
version; re-cook with `hpvr_quest_prepare_assets "C:\Program Files\HP" --output
<dir> --map N` and place `map-N.hpvc` under `Cache\Scenes`.

## Build options

- `BUILD-PCVR.ps1 -BuildDirectory <absolute or repo-relative>`, `-Jobs N`
  (Ninja parallelism; use 4 on shared build machines), `-VoiceRoot <dir>`
  (prepared sherpa-onnx Windows runtime, default `local/neural-voice-dependencies`).
- `-DeveloperMaps` (sets `-DHPVR_DEVELOPER_MAPS=ON`; developer builds only,
  never packaged; the script always passes ON or OFF, so a reused build folder
  never keeps a stale value): the exe then honours `--developer-maps` or
  `HPVR_DEVELOPER_MAPS=1`, which unlocks every level in LEVEL SELECT, and accepts the
  scripted-input options used for automatic runs.

## Host tests

- `hpvr_quest_pcvr_paths_tests`: private save-root rule and OpenXR runtime
  policy (`src/quest/include/hpvr/quest_pcvr_paths.h`, shared by `pcvr_main.cpp`
  and the `_WIN32` branch of `QuestScene::LoadFromOwnedData`).
- `hpvr_pcvr_source_parity_tests`: every runtime `.cpp` and shader of the Quest
  `hpvr_quest` target is also compiled into `hpvr_pcvr`
  (`pcvr/cmake/check_pcvr_sources.cmake`). Add new runtime sources to both lists.
- `TEST-PLAYER-INSTALL.ps1` covers the release manifest with both platforms and the
  `-Platform PCVR` guards.
