# Harry Potter VR on PC VR

An unofficial native VR port of *Harry Potter and the Sorcerer's Stone*
(PC, 2001) for **PC VR headsets** through OpenXR: SteamVR, Meta Quest Link /
Air Link and Virtual Desktop. It is the same port as the standalone Quest
release, built for Windows: same levels, settings, saves format and controls.

Version **0.9.2** contains all 30 levels of the story and requires a user-owned **US PC copy** of the game.
Original maps, textures, models, music and dialogue are not included.

## Requirements

- Windows 10 (1903) or newer, x64.
- A graphics card with a current **Vulkan** driver.
- A PC VR runtime with OpenXR Vulkan support: SteamVR, Meta Horizon Link
  (Quest Link / Air Link) or Virtual Desktop (VDXR).
- Your own installed US PC game.
- 4 GB of free space on the drive with `%LOCALAPPDATA%`.

## Installation

1. Extract the complete release ZIP to a folder outside the original game.
2. Run **INSTALL-PCVR.bat** and select your original US PC game folder.
   The installer downloads and caches FFmpeg when missing, prepares all levels
   and audio (this can take 15 minutes or more), and puts the prepared data into
   `%LOCALAPPDATA%\HPVR\PCVR\HP`. The original game is not modified.
3. Start your PC VR software and connect the headset.
4. Launch the game:
   - **PLAY-PCVR-STEAMVR.bat** — SteamVR / Steam Link.
   - **PLAY-PCVR-META.bat** — Meta Quest Link / Air Link.
   - **PLAY-PCVR-VD.bat** — Virtual Desktop (VDXR).
   - **PLAY-PCVR.bat** — automatic: running SteamVR first, otherwise the
     Windows default OpenXR runtime.

The launchers select a runtime only for the game process; the Windows OpenXR
default is not changed. If the headset is asleep or not connected yet, the
game waits for it — put the headset on, or close the window to cancel.

Keep the extracted folder: the game runs from its `pcvr` subfolder. After
updating to a new release, run INSTALL-PCVR.bat again. To use another data folder, pass
`-PcvrDataRoot <folder>` to the installer and `--data <folder>` to a launcher.

To remove the game, delete the extracted folder and `%LOCALAPPDATA%\HPVR\PCVR`.
The second one also holds your saves.

## Controls (Touch / Touch Plus)

| Action | Control |
| --- | --- |
| Move | Left stick |
| Toggle sprint | Click left stick (L3) |
| Recenter height at the current body position | Click both sticks together (L3 + R3), then release |
| Turn (snap or smooth, selected in VR settings) | Right stick left / right |
| Jump | A |
| Aim, cast, draw a gesture or confirm | Right trigger |
| Game pause / back | B, or a short press of left Menu |
| **VR menu** (also during cutscenes) | **Hold left Menu** for one second — or hold **both grips** and press **B** |
| Move in the VR menu | Either stick up / down |
| Change a value | Right trigger next, left trigger previous; A next, and round to the first |
| Open a page, start an action | A or right trigger |
| Previous / next page of settings | X / Y |
| Back / close the VR menu | B / hold Menu again, or tap it |

SteamVR may keep the left Menu button for its dashboard. If holding it does
nothing, use **both grips + B**.

Valve Index, Windows Mixed Reality and HTC Vive controllers get suggested
bindings with the same layout (Index: left B is the menu button; Vive:
trackpads replace the sticks). Index, WMR and Vive have no X and Y: open the
pages of the VR menu from its list. These bindings have not been tested;
any controller can be rebound in SteamVR.

## Settings, saves and logs

The VR menu offers the same settings as on Quest: render scale, wood
floor reflections (SSR), casting mode (CLASSIC / VISIBLE GESTURE / GESTURE), offline
voice casting, turning, cutscene camera and refresh rate (where the runtime
supports changing it; otherwise set it in your PC VR software). GPU boost
applies only to standalone headsets.

Voice casting uses your **Windows default microphone** — usually the
headset microphone selected by your PC VR software. Windows microphone
privacy settings must allow desktop apps. Recognition runs locally; audio is
never saved or uploaded.

Saves, settings and the log live in `%LOCALAPPDATA%\HPVR\PCVR\files`
(`SaveGames`, `vr-settings.*`, `hpvr-pcvr.log`). Quest saves are separate and
are not transferred automatically.

Audio follows the Windows default output device and moves to the headset when
your VR software switches it.

## Limitations

All levels are restored, but a full playthrough is not confirmed yet: expect
bugs. The Quidditch league mode and the original options menu are not
included. Original PC saves cannot be imported. The PC version is new: performance and compatibility with every
runtime and headset have not been verified yet. Please report problems with
your `hpvr-pcvr.log`.

This project is not affiliated with Warner Bros. or the Harry Potter rights holders.
