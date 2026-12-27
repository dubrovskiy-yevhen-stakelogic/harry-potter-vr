# Changelog

## 0.9.1

Much faster on Quest 3, a new VR menu, and fixes.

**Performance on Quest 3**

- The game now runs at 90 frames per second. Before, the headset never let it go above 72, and heavy scenes fell below that.
- Drawing a frame takes a bit more than a third of the time it took before. The resolution is the same and no effects were removed. Time of the graphics chip per frame, measured on a Quest 3 in the same places. At 90 frames per second there are 11.1 ms for a frame:

| Level | Before | Now |
|---|---|---|
| Hogwarts Introduction | 9.7 ms | 3.7 ms |
| Charms Training | 11.7 ms | 6.0 ms |
| Sneak Up to the Tower | 12.0 ms | 3.3 ms |
| Sneak Down from the Tower | 12.5 ms | 4.0 ms |

- The unmoving parts of each level are now prepared once when the level loads and only the visible parts are drawn. The sky, mirrors, characters and objects are drawn with less work too.
- Reflections on wooden floors are traced at half the resolution.
- Checked in 169 places on 27 levels with a still camera: none was below 90 frames per second. With the refresh rate set to 120 Hz in the VR menu, the heavy places of six levels stayed at 119 or more.

**New VR menu**

- **Hold the left Menu button for one second** to open it, also during cutscenes. Hold it again to close it. A short press still pauses the game. On PC, SteamVR may keep this button for itself: hold both grips and press B there, as before.
- A new look, with pages for the settings, a description of the chosen setting and a speed display that can stay in view while you play.
- Either stick moves through the menu, the triggers change a value, A selects, B goes back, X and Y turn the pages.

**Fixes**

- Harry no longer gets stuck at the end of a ledge when something beside it stops his step, for example in Sneak Down from the Tower. He slips off and can walk on.
- Lifts no longer pull Harry down with them, or catch him from below when they pass him. This was most noticeable in the Lumos Challenge.
- If a lift has moved into the place where Harry would be put back, he is put beside it and no longer faints.
- Leaving the game on Quest closes it at once. Before, its window could hang for about 15 seconds.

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
