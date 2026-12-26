# Changelog

## 0.9.1

Fixes and better performance. The whole campaign was also completed by automatic runs on a Quest 3, level by level up to the credits.

**Fixes**

- Harry no longer gets stuck at the end of a ledge when something beside it stops his step, for example in Sneak Down from the Tower. He slips off and can walk on.
- Lifts no longer pull Harry down with them, or catch him from below when they pass him. This was most noticeable in the Lumos Challenge.
- If a lift has moved into the place where Harry would be put back, he is put beside it and no longer faints.

**Performance on Quest 3**

- Heavy scenes run smoother. The slowest moments in the automatic runs, in frames per second: Charms Training from 54 to 70, Fireseed Caves from 55 to 71, Sneak Up to the Tower from 56 to 59 and Sneak Down from the Tower from 53 to 59.

**Other**

- The welcome page no longer has the button with an outdated link.

## 0.9.0

All levels of the game are restored, on Quest and on PC. A full playthrough in a headset is not confirmed yet.

**New levels**

- All 30 levels of the original game, from Hogwarts Introduction to the final encounter, the ending and the credits. Earlier versions stopped after Return to Hogwarts.
- The grounds: Hogwarts Grounds, Herbology Class, Incendio Challenge, Hogwarts Front, Remembrall Chase, Hogwarts Front II, Forest Edge, Fireseed Caves and Quidditch 1.
- The dungeons: Lumos Lesson, Lumos Challenge, To the Dungeons, Potions Lesson, Potions Challenge, Find Hermione, Troll Battle and Quidditch 2.
- The tower and the Stone: both sneaking levels, The Forbidden Corridor, The Devil's Snare, The Winged Keys, The Chess Game, The Final Encounter and the ending.

**New spells**

- Incendio and Lumos, with the original lessons. Both work with all three casting modes and with voice casting.

**PC VR**

- New Windows version for SteamVR, Meta Quest Link / Air Link and Virtual Desktop, with the same levels, settings and controls as on Quest. Install it with INSTALL-PCVR.bat and start it with one of the PLAY-PCVR launchers.
- On PC, hold both grips and press B to open the VR menu, because SteamVR uses the left Menu button itself. Index, Windows Mixed Reality and Vive controllers have default bindings that have not been tested.

**Game**

- LEVEL SELECT shows five chapters. A level opens after you finish the one before it.
- Saves from earlier versions still work. If your save ended after Return to Hogwarts, load it or use LEVEL SELECT to go on.
- The report card between levels, the story book pages between chapters, the ending and the credits.
- Broomstick practice from the main menu after you finish Broomstick Training.

**Installer**

- One download for both platforms. It prepares all levels, several at a time, and shows how much is left.
- It checks the free space on the PC before it starts and removes its working files after a successful installation.
- A game folder pasted or dropped with quotes is accepted, and a release extracted inside OneDrive is no longer refused.
- On Quest, an installed app with a different signing key is reported before the preparation starts, not at the end.

**Setup on the headset**

- Quest can be set up without a PC: install the app, for example with VR Mods Hub 0.3.0, start it and choose the folder with your game files. The app copies them and prepares all levels in about 10 minutes. An interrupted setup continues where it stopped.

**Known limits**

- This is a big update. The new levels were checked with automatic runs on a PC and have not been played on a Quest 3 yet, so expect bugs and please report them.
- The Quidditch league mode and the original options menu are not included. Saves of the original PC game cannot be imported.

## 0.1.4.1

- Fixed Alohomora gesture casting in Hogwarts Return, including after loading a save directly into the level.
- Restored loading of the learned charm gesture profiles when entering Hogwarts Return.
- Fixed the FFmpeg download returning HTTP 404 by using Gyan's versioned GitHub mirror. The pinned archive and executable hashes are unchanged.

## 0.1.4

- Restored Hogwarts Return: owl deliveries, student conversations, secrets, and the Fred and George card trade.
- Added the Peeves encounter and Malfoy duel with their original health displays and throwable attacks.
- Improved first-person cutscene facing, door timing, character animations, and mirror movement.
- Fixed collectible cards sinking into floors, unreachable bean drops, and climbing through the mirror secret.
- Updated the installer to prepare all five restored maps, including their audio and scene caches, and verify game-data access permissions.
