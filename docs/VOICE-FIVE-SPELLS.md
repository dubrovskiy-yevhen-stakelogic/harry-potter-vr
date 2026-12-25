# Voice vocabulary for five spells

Voice casting knows the five spells the campaign teaches: Flipendo, Alohomora,
Wingardium Leviosa, Incendio and Lumos. Recognition is offline and uses the same
decoder, vocabulary and thresholds on Quest and on PC. This page records what the
0.9.0 vocabulary was tested on.

## What changed

- **Wingardium Leviosa and Incendio:** 13 more pronunciation paths (8 and 5).
  They are token sequences the pinned English model produces for these invented
  words. Four of the Incendio paths have a lower score, which keeps
  similar English phrases from triggering them.
- **Incendio:** the path for “in send me oh” is removed. It recognized none of the
  test clips and was triggered by that phrase.
- **Flipendo, Alohomora, Lumos:** unchanged. Every extra Lumos path that was tried,
  and a shorter minimum length, added false triggers or did not help.
- **Aim prompt:** the optional voice hint names the spell of the target. It used
  to read SAY FLIPENDO for Wingardium and Lumos targets.
- **Harry's Lumos** now plays on the same channel as his other incantations. The
  microphone stays closed until he has finished, so the game cannot hear itself
  and cast again.

## Test material

| Group | Clips | Kind | Used to choose the paths |
|---|---:|---|---|
| Harry's own incantations from the retail data, normal and whispered | 31 | human, one young actor | yes |
| Retail dialogue lines that contain a spell name | 69 | human, several actors | yes |
| All other retail dialogue lines | 1326 | human, unrelated speech | yes |
| Synthetic spells, sets 1 and 2 | 1740 | synthetic | yes |
| Synthetic ordinary and similar phrases, sets 1 and 2 | 2040 | synthetic | yes |
| Synthetic phrases picked to resemble the new paths | 1104 | synthetic | yes |
| Synthetic spells and phrases, set 3 | 1212 | synthetic | no |

All synthetic clips come from one Windows voice with different pronunciations,
speeds, pitches and noise. They are not independent speakers. Set 3 was made with
other pronunciations and phrases and was scored once, after the paths were fixed.
No recording is part of the source or of the game packages.

## Results

Recognized clips, previous vocabulary and 0.9.0:

| Spell | Human before | Human now | Synthetic 1 and 2 before | Synthetic 1 and 2 now | Set 3 before | Set 3 now |
|---|---:|---:|---:|---:|---:|---:|
| Flipendo | 23/31 | 23/31 | 240/300 | 240/300 | - | - |
| Alohomora | 4/14 | 4/14 | 151/300 | 151/300 | - | - |
| Wingardium Leviosa | 0/17 | 16/17 | 92/300 | 184/300 | 16/24 | 24/24 |
| Incendio | 2/23 | 9/23 | 88/420 | 234/420 | 19/36 | 30/36 |
| Lumos | 10/15 | 10/15 | 171/420 | 171/420 | 29/36 | 29/36 |

The human results are optimistic: the paths were chosen on the same clips. Four of
the Wingardium paths are what the model heard in single clips of Harry; without
such paths Wingardium reaches 10/17. Set 3 is the fairer comparison, but it is
one synthetic voice.

Retail lines say the word in the middle of a sentence, often with an acted
stutter or whisper, which is harder than a clear single word.

False triggers, in clips that do not contain the spell:

| Clips | Before | Now |
|---|---:|---:|
| Names of the other four spells, all spells | 0 | 0 |
| Retail dialogue, all spells | 0 | 0 |
| Synthetic phrases, sets 1 and 2 | 6 | 6 |
| Phrases picked to resemble the new paths: Incendio | 22/1104 | 22/1104 |
| Phrases picked to resemble the new paths: Lumos | 33/1104 | 33/1104 |
| Set 3 phrases: Incendio | 0/1116 | 0/1116 |
| Set 3 phrases: Lumos | 17/1116 | 17/1116 |

Flipendo, Alohomora and Wingardium have none in the last four rows. The Incendio
total is the same, but the phrases differ: “in send me oh” no longer triggers it,
while “in Cindy oh”, “in candy oh”, “in send D O” and “in send you” do so more often
than before. Lumos is triggered by “blue moss”, “Loomis”, “loom us” and similar
words. A cast also needs the trigger held on a target of that same spell.

## Limits

- Alohomora and Wingardium paths were first tuned on one player's recordings in
  an earlier version. Those recordings are not kept with the project, so they
  were not replayed for this change. All of their paths are still present.
- Incendio and Lumos have no recordings from a player yet. Nothing here was
  tested with a headset microphone.
- A soft L, as in “lyumos”, is recognized poorly in the synthetic test. Say
  “LOO-moss”.
- Whispered Incendio, Lumos and Alohomora are usually missed.
- Voice is off during the lessons, where the pattern is drawn. It works at targets
  after the lesson.

`tools/voice/CHECK-VOICE-CLIPS.ps1` repeats the check on your own recordings.
