# Harry Potter VR

An unofficial native VR port of *Harry Potter and the Sorcerer's Stone*
(PC, 2001). It runs standalone on **Meta Quest 3** and on **PC VR** headsets through
SteamVR, Meta Quest Link / Air Link or Virtual Desktop.

Version **0.9.2** restores all 30 levels of the game, from the first Hogwarts
tutorial to the final encounter and the credits.

> **Not confirmed yet.** All levels are restored and were checked with automatic runs
> on a PC and on a Quest 3, but no player has confirmed a full playthrough in a headset so far.

## Want to play?

Download the **player release archive**, not GitHub's **Source code ZIP**.
Start with the [release page](https://github.com/dubrovskiy-yevhen-stakelogic/harry-potter-vr/releases)
or the author's release announcement. One archive holds both the Quest and the PC VR version.
You need your own US PC copy of the game and a Quest 3 or a PC VR headset. A Quest 3 can be set up
without a PC through [VR Mods Hub](https://github.com/dubrovskiy-yevhen-stakelogic/vr-mods-hub).

This repository is for source code. Its `INSTALL.bat` asks for your extracted
player release folder and runs the installer from there.
It does not ask players to build the game or download development tools.

For compiling or contributing, see the [build guide](docs/BUILDING.md).
Build, packaging and data-preparation scripts live in `tools/workspace/`.

## Included levels

- **First lessons:** Hogwarts Introduction, Flipendo Challenge, Broomstick
  Training, Charms Training (Alohomora and Wingardium Leviosa), Return to Hogwarts.
- **The grounds:** Hogwarts Grounds, Herbology Class, Incendio Challenge,
  Hogwarts Front, Remembrall Chase, Hogwarts Front II, Forest Edge,
  Fireseed Caves, Quidditch 1.
- **The dungeons:** Lumos Lesson, Lumos Challenge, To the Dungeons, Potions
  Lesson, Potions Challenge, Find Hermione, Troll Battle, Quidditch 2.
- **The tower:** Sneak up to the Tower, Sneak down from the Tower.
- **The Stone:** The Forbidden Corridor, The Devil's Snare, The Winged Keys,
  The Chess Game, The Final Encounter, and the ending with the credits.

Original maps, textures, models, music and dialogue are not included in the
download. The installer, or the app itself on Quest, prepares them from your own copy of the game.

## Features

- **Full 6DOF VR:** stereoscopic rendering, tracked head position and rotation,
  room-scale leaning and an independently aimed, tracked wand.
- **First-person cutscenes:** watch through Harry's eyes or choose the theatrical
  camera. Both support 6DOF; switch instantly, including during a cutscene.
- **Screen-space reflections (SSR)** with adjustable strength.
- **All five spells:** Flipendo, Alohomora, Wingardium Leviosa, Incendio and Lumos.
- **Three casting modes:** CLASSIC, VISIBLE GESTURE and GESTURE. Gameplay gestures
  accept rotated and reversed strokes without requiring precise tracing.
- **Optional offline voice casting:** aim at a compatible target and say the
  spell while holding the trigger. Works for all five spells.
  Voice hints are optional; recognition varies by speaker.
- **Flying:** broomstick lessons, the Remembrall chase, both Quidditch matches and the winged
  keys, plus broomstick practice from the main menu.
- **VR movement:** smooth locomotion, toggle sprint, snap or smooth turning, jumping,
  automatic ledge climbing and L3 + R3 height recentering.
- **Live VR menu**, accessible during gameplay and cutscenes, with saved settings.
- **Graphics controls:** render scale, reflection strength, supported headset
  refresh rates, GPU boost (enabled by default), and an optional performance overlay.
- Original character animations, dialogue and music; animated fireplaces,
  candle flames and glows, dark abyss fog and pickup effects.
- Animated tipping pots, persistent broken vases, collectible beans, wizard
  cards and levitating save books.
- Three save slots, a level list with five chapters, report cards, the Folio
  Magi with your wizard cards, and checkpoints at the original save books.

## Requirements

- Your own installed **US PC version** of *Harry Potter and the Sorcerer's Stone* (2001).
- A 64-bit Windows 10 or 11 PC to run the installer. Not needed when you set up the game on the Quest itself.
- **Quest:** a Meta Quest 3 with developer mode, and 3.5 GB of free space on the headset.
- **PC VR:** a graphics card with a current Vulkan driver, and SteamVR, Meta Horizon Link
  or Virtual Desktop.
- 4 GB of free space on the PC. For Quest it is needed only during the installation.

## Installation

**Quest, without a PC**

1. Copy your whole US PC game folder to the headset, for example to `Download/HP`.
2. Install Harry Potter VR with [VR Mods Hub](https://github.com/dubrovskiy-yevhen-stakelogic/vr-mods-hub)
   0.3.0 or later, or install `HPVR-Quest.apk` from the release ZIP yourself, and start it.
3. Press **Choose the game folder**, open your folder and press **Use this folder**.
   The app copies the game and prepares all levels: about 10 minutes, once. Then the game starts.

For the two ways below, extract the complete release ZIP on a Windows PC first.

**Quest, from a PC**

1. Connect your Quest 3 with developer mode enabled and USB debugging authorised.
2. Run `INSTALL.bat` and select your original US PC game folder.
3. After installation completes, open Harry Potter VR from **Unknown Sources**
   on the headset.

**PC VR**

1. Run `INSTALL-PCVR.bat` and select your original US PC game folder.
2. Start your PC VR software and connect the headset.
3. Run `PLAY-PCVR.bat`, or the launcher named after your software: `PLAY-PCVR-STEAMVR.bat`,
   `PLAY-PCVR-META.bat` or `PLAY-PCVR-VD.bat`. More in the [PC VR guide](tools/release/pcvr/README.md).

The installer downloads and caches FFmpeg when missing; for Quest also Android Platform Tools,
where the first download asks you to accept the Android SDK terms.
It prepares all levels and audio on the PC, which can take 15 minutes or more,
and shows its progress. It does not modify or launch the original game.

See the [installation guide](tools/release/PLAYER-INSTALL.md) for offline options
and troubleshooting. Do not uninstall an existing build to
bypass a signing-key mismatch: that can erase saves and imported data.

## Touch / Touch Plus controls

| Action | Control |
| --- | --- |
| Move | Left stick |
| Toggle sprint | Click left stick (L3) |
| Recenter height at the current body position | Click both sticks together (L3 + R3), then release |
| Turn (snap or smooth, selected in VR settings) | Right stick left / right |
| Jump | A |
| Aim, cast, draw a gesture or confirm | Right trigger |
| Game pause / back | B, or a short press of left Menu |
| VR menu, including during cutscenes | Hold left Menu for one second (or hold both grips and press Menu; on PC VR also both grips + B) |
| Move in the VR menu | Either stick up / down |
| Change a value | Right trigger next, left trigger previous; A next, and round to the first |
| Open a page, start an action | A or right trigger |
| Previous / next page of settings | X / Y |
| Back / close the VR menu | B / hold Menu again, or tap it |

**CLASSIC:** hold the trigger to aim, then release. An eligible target displays
the appropriate spell symbol. You can change targets before releasing.

**VISIBLE GESTURE / GESTURE:** hold to aim, acquire a target, draw its spell symbol, then
release. VISIBLE GESTURE shows your stroke; GESTURE hides it. The classroom
lesson keeps its guided exercise.

**VOICE CASTING:** enable it in the VR menu, grant microphone permission, then
hold the trigger on a compatible target and say the spell. Keep holding to cast
again after the projectile and Harry's incantation finish. Release to change
targets. It works with voice hints hidden.

**BROOM FLIGHT:** use the left stick to fly, right stick left/right to turn and
right stick up/down to change height. In a Quidditch match the broom flies where
your right hand points; **QUIDDITCH STEERING** in the VR menu changes that to where you look. The mounted view shows the broom and
Harry's body without his head. Wand casting is disabled while flying.
Hoops allow a small VR aiming margin, but you must still fly through them.

## Settings and limitations

Defaults: render scale **100%**, WOOD FLOOR REFLECTIONS (SSR) **30%**, refresh rate **90 Hz**, difficulty
**RELAXED**, cutscenes **HARRY 1ST PERSON**, casting **CLASSIC**. Voice casting
and voice hints are off. Turning defaults to **SNAP**; select **SMOOTH** and
adjust **TURN SPEED** from 30 to 180 degrees/second in the VR menu. Settings
persist between sessions. Refresh-rate choices
depend on headset support; ORIGINAL restores the original lesson difficulty.

All levels are restored, but a full playthrough in a headset is not confirmed
yet: expect bugs. All levels after Return to Hogwarts are new in this version and
have not been played on a Quest 3 yet. The Quidditch league mode and the original options menu
are not included. Original PC saves cannot be imported; saves from
earlier versions of this port are kept.

Mirrors and fountain water use planar reflections. Water has animated surface
ripples; its rendering is an approximation of the original effect.

**Voice casting is experimental.**
Some pronunciations may be missed; similar-sounding phrases can trigger a spell
while aiming. Recognition runs locally, without uploading or saving your voice.
No internet connection or personal voice training is needed.

SSR can miss reflections or show gaps around objects. Higher render scales,
refresh rates and reflection settings increase rendering load. Unavailable
performance metrics display `N/A`; per-eye timings are not total CPU/GPU usage.

<!-- player-readme-end -->

## Development

- [Source layout and build instructions](docs/BUILDING.md)
- [Release APK builds](docs/RELEASE-BUILD.md)
- [PC VR build (Windows, SteamVR / Link / Virtual Desktop)](docs/PCVR-BUILD.md)
- [Runtime architecture](docs/architecture.md)
- [Casting and challenge interactions](docs/CLASSIC-CASTING-AND-CHALLENGE.md)
- [Flipendo Challenge](docs/FLIPENDO-CHALLENGE.md)
- [Scene preparation and loading](docs/LOADING-AND-PICKUPS.md)
- [Gesture processing](docs/wand-gesture-contract.md)
- [Offline voice build guide](tools/voice/README.md)
- [Third-party components and licences](docs/THIRD-PARTY-NOTICES.md)

The source kit contains no game data, speech-model binaries, bundled build
dependencies or signing keys. Build dependencies are prepared separately.

This project is not affiliated with Warner Bros. or the Harry Potter rights holders.
