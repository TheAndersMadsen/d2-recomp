# Playing it by hand: what to try

Scripts and the Linux lab have shown what the control layer does. They cannot
show what a thumb or a real controller does with it. This is the list of
things no person has tried yet, in the order that would settle the most.
What has and has not been seen so far is in
[apple.md, "Not verified"](apple.md#not-verified).

With the trace on (a file `Logs/launch-options.txt` holding `--trace` in the
app's documents, see [apple.md](apple.md#looking-at-it-without-a-phone)),
the app's log records every finger and every controller button, so a session
can be read afterwards with
[`touch_report.py`](../../platform/apple/scripts/touch_report.py). Say what
felt wrong as well: the log shows where a finger came down, not what it was
meant for.

## With thumbs, phone open, landscape

| try | it is right when | why it is on the list |
| --- | --- | --- |
| swipe up from the bottom edge to leave the app, from over the main button, the belt and the bar | the app leaves and nothing happens in the game: no potion drunk, no step taken, nobody spoken to | six such swipes reached the game on 2026-12-08; the rule against it has met only scripted fingers |
| tap and hold the lowest part of the main button and a belt slot | they act as before, without a delay you can feel | the same rule holds such a touch back for up to 50 ms |
| open the pause menu several times in one game, once with a chest or a townsperson next to the hero | it opens on Return to Game every time | it opened on Save and Exit Game in the lab before the cursor was parked |
| walk to stairs or a cave's mouth | the main button reads **Enter** and the game writes where it leads; a press goes through; on the far side the button does not offer the way straight back until you have stepped off | seen only in the lab, at one cave |
| fight next to a doorway | the main button fights while a monster stands near, and takes the doorway only when you mean it | a monster at a cave's mouth is the one case the lab route cannot arrange |
| fight for a few minutes with the main button and the skill keys | no walk you did not ask for | there are still no measurements of where a thumb lands on a key |
| in the inventory: tap an item, tap it again, drag it, press long on a potion | read, lift, move, drink | never done on a phone |
| **More**, then **Bind**; rest a finger on a skill in the list and tap an F key with the other thumb | the skill is on that key afterwards | never done on a phone |
| a level up, a new quest | New Stats, New Skill and Quest Log can be tapped with the keys moved off them; a monster standing under one is still hit | no finger has tried them |

## Folded

The phone folded has been looked at only at the start screen. Anything seen
in a game there is new: where the keys are, whether they cover what matters,
whether the picture is large enough to read.

## With a controller

No physical controller has been connected to anything, so the first press is
news. Pair it with the phone (or plug it into the Mac for the macOS app,
which itself has never been launched).

| try | it is right when | why it is on the list |
| --- | --- | --- |
| push the left stick | the hero walks and the touch keys leave the picture; one touch brings them back | the path from a real controller through iOS to the layer is untested |
| South next to a townsperson, a chest, loot, stairs | a small **Talk**, **Use**, **Pick up** or **Enter** at the right says so first, and South does it | the prompt has been seen only as the lab draws it |
| hold Back (Select, View, Share: the left of the two middle buttons) | eight keys appear, laid out like the controller's own buttons; each can be read | the phone draws these as round keys with a picture and a caption, which nobody has looked at |
| with Back held: North, West, East, South; L1, R1; R2 | character sheet, skill tree, quest log, inventory; the other weapons, run or walk; the skill list | the last three were sent in the lab but their effect was not read |
| in the skill list, the right stick onto a skill and a cast button | that button casts the skill afterwards | not run anywhere |
| rest a finger on a trigger, half pressed | one cast or one Shift, not several | tried only with made-up events |
| Back alone | the map | on some controllers the button may arrive under another name |
| a PlayStation and a Nintendo controller | the same places do the same things | SDL names buttons by place; the sheet relies on that |

Things known to be missing, which need no test: no button can be remapped,
the sticks cannot be swapped, and there is no dead-zone setting.
