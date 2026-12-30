# Changelog

## 0.9.2

The Snitch can be caught now, the broom and the flute are easier to handle, and there is a way past a level you are stuck on.

**Quidditch**

- Catching the Snitch works. Before, it was shown up to three metres away from you while you flew, out of reach of your hand, and you also had to close the hand in the one short moment when the marker was in its zone. A player got stuck in the first match because of this.
- Now the Snitch flies along in front of you, where you look. Reach out with your **right hand** and close it on the Snitch with the grip button. Closing the hand while the marker is at the hand picture on the bar works too: either one is enough.
- The hint on the screen and the CONTROLS page of the VR menu say which hand and button to use.
- In a match the broom flies where your **right hand** points, but nothing in the game said so. A hint tells you now when the match starts.
- The **right stick** up and down climbs and dives in a match too, as in the broomstick lessons. You no longer have to tilt your hand for it.
- **QUIDDITCH STEERING** under COMFORT & MOVEMENT in the VR menu has a second way to steer: with LOOK & STICK the broom flies where you look but stays level, and only the right stick changes the height.

**Fluffy**

- The flute is held the right way round. Before, it only played with its far end at your face, so you had to turn the controller towards yourself. Now lift it to your mouth, pointing forward, and hold the right trigger.
- A hint says so when Harry takes out the flute.

**When you are stuck**

- **SKIP THIS LEVEL:** hold the left Menu button for one second, open STORY & LEVELS and choose it twice. You go on to the next level, and the one you skip counts as finished perfectly: all its beans, stars and wizard cards, the secret ones too, the best lesson marks and the house points.
- **UNLOCK ALL LEVELS** on the same page takes the locks off all levels in LEVEL SELECT of the main menu.

**Installation**

- `INSTALL.bat` finishes on Quest again. Before, it stopped at its last step with "Normalizing and verifying HP data permissions failed", because of the blank in the name of one file of the game.

**Other**

- On a broom the VR menu now stops the flight. Before, the broom flew on and left the menu behind, out of sight.
- The wand is no longer drawn while Harry flies on a broom.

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
