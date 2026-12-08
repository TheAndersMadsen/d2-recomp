# Related projects

Two other public projects work from the same file as this one: `Game.exe` of
Diablo II: Lord of Destruction 1.14d, SHA-256
`631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`. All three
name that hash. They do three different things with it, and on 2026-12-08
they were read side by side to see what this project lacked.

- **D2Decomp** (`d2d`), <https://github.com/psi29a/d2decomped>, read at commit
  `bf2909aa` (2026-12-07). GPL-3.0-or-later.
- **d2-recon**, <https://github.com/igorkonovalov/diablo-2-recompilation>,
  read at commit `afb4ce44` (2026-12-06). Documentation CC BY 4.0, tools MIT.

What is said about them below is what their own repositories said at those
commits. Neither was built or run here.

## Three ways to keep the game

| | this project | D2Decomp | d2-recon |
| --- | --- | --- | --- |
| what it makes | the game's own code, translated to C ahead of time and run with a native runtime | a new engine, written by hand in C++23 against the original's behaviour | a written specification; no program |
| needs at run time | your `Game.exe` and MPQ archives | your MPQ archives (and `Game.exe` only to join an original host) | nothing: it is read, not run |
| why the result behaves like the game | it is the game's code; only the runtime under it is new | each system is traced in the original and rewritten; original functions run in the Unicorn emulator for comparison | every statement is tagged with its evidence and a repeatable experiment on the real game |
| what it says is done | 14,638 functions lifted; played from the title screen into the first act on Linux and on one iPhone | all five acts play through, three difficulties; gaps listed in its own notes | level generation, monsters, items, combat, skills, AI and quests specified and reviewed |
| runs on | Linux (lab), iOS, macOS (built, not launched) | Linux, macOS, Windows, Steam Deck; Android and iOS builds named for a touch prototype | — |
| multiplayer | two native processes shared one game over TCP/IP on Linux; not in the Apple app | joins a game hosted by the original; hosts for its own clients | out of scope |
| licence | MIT | GPL-3.0-or-later | CC BY 4.0 (text), MIT (tools) |

The three do not compete so much as cover each other's blind side. A
translation behaves like the original wherever the runtime is right, and it
has nothing to say about why. A reimplementation can add widescreen, a
launcher and remapping, and has to earn every rule of the game again. A
specification is what both would want to check against.

## Controls, side by side

D2Decomp's README describes a remappable gamepad layout and a touch prototype
that it says has not been tried on a phone. This project's touch layer has
been played by hand on one phone; its controller has only ever been a
scripted one. Reading the two descriptions together showed what a player
holding only a controller could not do here:

| | here, before | D2Decomp, by its README | here, now |
| --- | --- | --- | --- |
| what the main button acts on | an enemy, a townsperson, a chest or other object; loot by the pick-up key. Stairs and cave mouths only by a finger on the spot, so not with a controller at all | a monster, an item, a townsperson, an object or waypoint, a town portal, the hero's corpse | the same as before, and the way out of an area that is at hand: the main button is captioned **Enter** then, and a controller's South and East take it. Not the hero's corpse, which has not been looked at |
| character sheet, skill tree, quest log | touch only (**More**) | buttons of their own | Back held, then North, West, East; South is the inventory |
| other weapons, run or walk | touch only | left trigger, left stick click | Back held, then L1, R1 |
| the skill list, and binding in it | touch only | right stick click; a binding editor | Back held, then R2; a cast button pressed in the list binds the skill under the cursor |
| what a button would do | nothing on screen | a caption over the panel | a faint prompt where South sits; the held-Back sheet, laid out as the controller is |
| the touch keys while a controller plays | stayed on the picture | — | step aside until a finger returns |
| remapping, left-handed sticks, swapped confirm and back | none | all three, kept in its settings file | none: still one fixed layout |
| button names | — | as printed on the pad in use | by position only, so the same on every maker's pad |

The last two rows are where this project is still behind.

## What changed here because of the comparison

Ideas only were taken from D2Decomp. It is GPL-3.0-or-later and this
repository is MIT, so none of its code and none of its text is here; what the
comparison gave was a list of things a player expects, and each was then
written against this project's own layer and tests.

- The way out of an area is something the main button acts on. The game
  keeps stairs and cave mouths as units of their own. The state reader
  already listed them; the control layer did nothing with them. Checked in
  the Linux lab against the real game: into the Den of Evil and out of it
  with a scripted controller, and in again with the touch layer's main
  button.
- A doorway is not offered while the hero still stands in it. With the first
  version one lab run passed the cave's doorway five times where it meant to
  go in once and come out once: a press still held on arrival took the hero
  straight back.
- The cursor rests on what the next press is for, so the game itself lights
  it up and writes its name: "To The Den of Evil" under the cave's mouth.
- A controller reaches what the **More** list holds for a thumb, shows what
  its buttons would do, and its cast buttons bind in the skill list. A
  trigger has two thresholds, so a finger resting on one is one press.
  Details, and what of this has and has not been seen working, in
  [platform/apple.md](platform/apple.md#controls).

Where d2-recon documents a structure the state reader
(`platform/host/game_control.c`) uses, its offsets agree with what had been
measured here on the running game: a unit's type, mode, type data, path and
flags, and a room's collision grid. Two things from its documentation are
used here:

- The layout of a room's collision grid and of a level's list of warp points
  (its glossary and `specs/drlg/collision.md`). A throwaway dump of those,
  which is not in this repository, was what found a walkable way across the
  lab hero's Blood Moor for `platform/apple/scripts/lab_cave_tour.script`.
  Only the resulting waypoints are in the script.
- That the server's copy of a monster keeps unit flag `0x02` on a corpse that
  can still be used (its notes on monster AI). The reader's header now says
  that what it measured is the client's copy.

Those two are restated facts from d2-recon, © 2026 Igor Konovalov, used under
[CC BY 4.0](https://creativecommons.org/licenses/by/4.0/); the wording here is
this project's own.

## What the others have and this project does not

- **Remapping** of any kind, a dead-zone setting, left-handed sticks.
- **Widescreen.** The game here draws 640 × 480 or 800 × 600 and the picture
  is scaled; D2Decomp widens the view.
- **A launcher that finds the game files.** Here the build scripts copy them.
- **A written list of deliberate differences from the original.** Here they
  are described where they happen (the controls section of
  [platform/apple.md](platform/apple.md#controls)); the table below gathers
  them.
- **Rules written down.** Nothing here explains a drop or a spawn; d2-recon
  does.

## Where the Apple app answers for the game

The recompiled code is the original's. The host around it is not, and in
these places it does something the original would not have done by itself:

| what | why |
| --- | --- |
| names the unit a press is for, instead of leaving it to what lies under the cursor | a thumb has no cursor; loot behind a figure could not be picked up |
| shows loot labels (Alt) by itself while loot lies near | there is no key to hold |
| holds Shift for a main-button press with nobody to fight | an attack on the spot, not a walk to wherever the cursor was |
| waits up to 1.2 s with a press while the hero is mid-swing | the game drops a click that arrives then |
| parks the cursor in a corner before Esc | the pause menu takes the line a resting cursor lies on |
| holds back a touch at the screen's top or bottom edge for up to 50 ms | a swipe meant to leave the app must not play the game |
| ignores a touch between the round keys | second contacts of a thumb sent the hero walking |
| does not offer a doorway until the hero has stepped off it | one press too many would go straight back through |
| rests the cursor on what the main button would act on | the game then names it, as it does under a mouse |

None of these changes a rule of the game: each is input the game could have
been given by hand.
