# Apple application shell

The Apple source package supplies an SDL3 callback app with native file import,
an iOS touch overlay and audio-session notifications. Built without the
translated game it shows an import/status screen and **does not launch a
game**; built with `D2R_APPLE_GAME=ON` and `D2R_APPLE_GAME_LAUNCH=ON` it runs
1.14d, described under [The playable app](#the-playable-app-wave-94).
`display_check.c` is a separate synthetic palette oracle; its pixels and
finite-frame options do not describe the native app.

The wave13 portable session/input closure passes GCC and Clang C11 `-Wall -Wextra -Werror`
on Linux aarch64, where the Objective-C and Apple-specific CMake branches stay
uncompiled. Since Wave 94 the iOS app has also been built with Xcode 27.1 and
run in the iOS 27.1 simulator ([lane report](../fleet/status/w94-lift100.md)).
The macOS app builds with the same toolchain, with and without the game, but
has never been launched. Since 2026-12-07 the iOS app also runs on one
physical iPhone under a development signature ([Not verified](#not-verified));
there is no distribution signing. The installed-data menu report from boot-lead is
separate host evidence, not Apple execution or gameplay evidence.

## Implemented boundaries

- `app_main.c` owns SDL init/event/iterate/quit. Renderer and native platform
  calls run on main. Other-thread events enter a bounded owned queue; text
  payloads are copied. Quit and lifecycle requests survive queue overflow.
  Native background transitions use the latest lifecycle snapshot, so duplicate
  WILL/DID notifications do not repeatedly deactivate the audio session.
- `apple_platform.m` implements UIKit document selection and an AppKit folder
  picker with security-scoped access and coordinated reads. Imports are copied
  off main; completion returns to main and checks object liveness after teardown.
  iOS stores `Documents/GameData` and `Documents/Saves`; macOS uses container
  Application Support beneath the bundle identifier. No assets come from the
  app bundle. iOS File Sharing, opening documents in place and the Files-app
  document browser (`UISupportsDocumentBrowser`) are enabled.
- `apple_assets.c` accepts the explicit MPQ/Game.exe allowlist, canonicalizes
  names, validates MPQ structure or PE32 shape, stages/fsyncs and atomically
  renames copies. Failed validation preserves an existing destination. Symlinks,
  FIFOs and unrecognized files are rejected. Movies are optional. Game.exe is
  loader data, never executed as x86; a translated-library build records its
  SHA256 for the eventual native import check. Import is disabled while playing.
- `apple_controls.c` tracks independent touch/overlay/controller ownership of
  held actions, letterboxing, pointer coordinates and retry after sink rejection.
  `apple_input_sdl.c` handles SDL gamepad hotplug, sticks, buttons and touch.
  `apple_user32_input.c` connects the sink to the published USER32 virtual
  pointer/key API; an unattached sink rejects delivery until startup supplies a
  borrowed host. The platform-check app does not create/install a guest backend.
  UIKit exposes potion/skill/cast/stand-still controls when playing and a keyboard
  toggle. With boot wiring compiled in, `app_main.c` forwards SDL key events
  (hardware keys and the on-screen keyboard alike) to the session's USER32
  host, whose `TEXT_SYNTH` mode lets the guest's `TranslateMessage` derive
  `WM_CHAR`; characters without a US-layout key are dropped. Touch-to-pointer,
  the on-screen keyboard and most overlay keys were exercised in the iOS 27.1
  simulator on 2026-12-07 (see [The playable app](#the-playable-app-wave-94)
  for the full key set and what was left out); controllers are still source
  implementation, and nothing here is device-verified input.
- `apple_lifecycle.c` supplies nonblocking pause requests and a game-thread
  checkpoint that saves before parking. Overlapping background/audio/import
  reasons compose; stop wakes a parked thread. The app has no running guest
  thread and its save callback reports unavailable. This is not implemented
  character persistence or a guarantee against iOS suspension deadlines.
- `apple_session.c` composes the CPU frame session, borrowed USER32 adapter and
  lifecycle gate. Main pumps presentation and services input while backgrounded;
  stop cancels input, stops publication and wakes the gate. Main polls join before
  detaching input and destroying the session/renderer. `app_main.c` creates this
  coordinator but leaves it unstarted until boot supplies runtime startup.
- `apple_arena.c` probes reservation of 4 GiB, commits one guest page and checks
  release, reporting host page size/errno. A failed reserve runs a capacity
  ladder (2 GiB down to 64 MiB anonymous PROT_NONE probes) and reports the
  largest reservation the host grants — the verdict stays a refusal, since
  boot still needs the full linear space; the reported capacity is the datum
  the first signed-device session (MAC_FIRST_RUN gap A4) needs to choose
  between `D2R_IOS_EXTENDED_VA` and a boot-side reserve-smaller design. iOS
  extended virtual addressing is an explicit `D2R_IOS_EXTENDED_VA` signing
  option, default OFF. Linux success does not establish signed-device
  address-space availability.

## The playable app (Wave 94)

Built with `D2R_APPLE_GAME=ON` and `D2R_APPLE_GAME_LAUNCH=ON`, `d2r-ios` is the
game with a touch layer on it. What was run where is in
[the lane report](../fleet/status/w94-lift100.md) and under
[Not verified](#not-verified).

### Screen layout

`apple_layout.c` (integer geometry only, ctest `apple-pad-layout`) decides
where the 4:3 game image goes and what room that leaves. `apple_ui.c` feeds it
the window size and safe area and gives the image rectangle to the video
backend (`d2r_sdl_video_set_content_rect`, ctest `apple-image-rect`); the
control layer places its controls in what is left.

| mode | arrangement | seen on |
| --- | --- | --- |
| `OVER` | the image as large as the window takes it, edge to edge; the controls lie on it, see-through, and stand beside it where a wide window leaves room | a phone in landscape, an unfolded display |
| `DECK` | image on top, the controls in a deck below it | a phone in portrait |
| `PLAIN` | image alone, filling the safe area | hosts without touch |

In `OVER` only what a finger must reach keeps inside the safe area. The image
does not: it runs under the home indicator, and past a side inset where that
is the price of full height, on the side that loses less. A folded phone of
678 × 466 pt whose camera corner costs 84 pt on the right and 34 pt at the
bottom shows the image at 621 × 466 pt, 92 % of the screen; inside the safe
area it would be 576 × 432 pt.

### Controls

`apple_play.c` (ctest `apple-play-layer`) is the control layer. It reads what
the game shows (`platform/host/game_control.c` snapshots: the open screens,
the hero, enemies, loot, townspeople, the belt) and turns thumbs into the
cursor, the two mouse buttons, a few keys and the game's choice of target,
through `apple_controls.c` (ctest `apple-touch-controls`). It also places
every control, so one piece of code knows where a key is drawn and where it
is touched: `apple_platform.m` (UIKit) and `apple_ui.c` (SDL, for the Linux
lab) only draw what it describes.

The landscape arrangement follows two touch action games: Path of Exile
Mobile as shown at ExileCon 2019 and 2023, and the
[d2r-mobile](https://github.com/jhaizhou-ops/d2r-mobile) overlay (MIT), whose
published layout numbers the right-hand cluster is built from. No artwork
comes from either.

What is on screen follows what the game shows:

| the game shows | controls |
| --- | --- |
| no hero yet (title, character screens) | none: a touch is the cursor with the left button down |
| the world | a stick under the left thumb; the main button with four skill keys on a quarter circle around it; a pick-up key while loot lies near; the belt up the right edge; **Menu**, **Items**, **Map**, **More** in the top corner |
| a panel (inventory, stash, shop, skill tree) | **Close** and **Shift**, and **Items**, **Hero**, **Skills**, **Quests** down the side the world is still seen on. The image stays whole; on an upright phone **Zoom** fills it with the open half |
| a list (pause menu, talking to someone) | **Up**, **Down**, **Select**, **Back**; a line of the list also takes a tap. The pause menu opens on Return to Game |
| the skill fly-out | **Close**; an F key binds the skill under the cursor to it |
| the chat line | the keyboard. It goes with the screen it came up on, and so does one brought up with **Keys** |

Where the game's own globes can be reached, the stick's ring rests around the
life globe and the main button is the mana globe (with a panel open, **Shift**
and **Close**; with a list, **Back** and **Select**, and **Up** and **Down**
beside the image). Those are drawn hollow, so the globes still show how full
they are.

The game puts small buttons of its own over the globes: **New Stats** and
**New Skill** after a level, **Help** for a new hero (until its help
screen has been opened once), and **Quest Log** when the log has a new entry
(until the log has been opened). While one shows, the skill keys, the pick-up key
and the belt move off it: the four skill keys stay on their arc, as near their
usual places as that allows, shrinking to 44 pt before the arc grows. A tap on
such a button is a click on it. Attack on a monster standing under one clicks
beside the button, since the game gives a click there to the button.

A touch that comes down between the round keys, or within 16 pt of the rim
of one, is nobody's: it presses no key and it is not a click on the world
either. Played by hand on a phone, five such touches in half a minute each
sent the hero walking out of a fight; they were second contacts of the
thumb, 17 to 70 ms ahead of the key press that followed. The game's own bar
and its buttons keep their taps there, and so does a panel.

A finger that comes down within 24 pt of the top or bottom edge of the
screen is held back for a moment, 50 ms at most. The app asks iOS to leave
the first swipe from an edge to the game (that is what keeps the home
indicator out of the picture), so a swipe that is meant to leave the app
arrives as an ordinary touch. One that runs 16 pt away from the edge within
that moment is taken for such a swipe and does nothing; so is one that had
already begun and then runs 60 pt within a quarter of a second, whose key is
let go and whose click is not sent. A finger that stays, or lifts where it
came down, is the touch it would have been at that place: the lowest part of
the main button, the game's belt and bar and the top of **Menu** still take
taps and holds. The stick is exempt, so a thumb may come down low on its
ring and push at once. Played by hand on a phone, six swipes up from the
bottom edge that were meant to leave the app all reached the game: two sent
the hero running, one drank a potion, one talked to a townsperson, one was a
click that closed the list that came up, and the sixth came down on the belt
as the app went.

With nothing in hand the game's cursor rests on whoever or whatever the main
button would act on, so the game lights it up and names it. The pause menu
is the exception, because it takes the line the cursor lies on or crosses.
A cursor that followed a townsperson while the menu opened left it on Save
and Exit Game; one at rest on the chest did the same the second time the
menu was opened in a game, and **Up** and **Select** then led into Options.
So **Menu** (and a controller's Start) first lets go of the mouse buttons
and puts the cursor in a corner of the picture, where the menu and the pages
under Options have no line, and sends Esc a tenth of a second later. The
cursor stays there while the menu is up, and for half a second after an Esc
it does not go back to rest on anybody.

The way out of an area is at hand like a chest is. The game keeps stairs
and cave mouths as units of their own; within 14 tiles of one, with nobody
to fight and nobody nearer to talk to, the main button says **Enter**, the
cursor rests on it and the game writes where it leads ("To The Den of
Evil"). Coming through a doorway the hero stands in it, so that doorway is
not offered until he has gone four tiles from where he came in. The first
version offered it at once, and a press still held as he arrived took him
straight back: one lab run passed a cave's doorway five times where it
meant to go in once and come out once. A finger on the doorway itself is
still a click on it.

The keys do not depend on what lies under the cursor. Each press of the main
button, a skill key, the pick-up key or a controller's buttons names its
target to the game (`d2r_game_target_install` answers the game's "what is
selected" by unit), so the pick-up key takes a piece of loot that lies behind
a figure, and the stick's walking clicks are never taken by a chest or a
townsperson on the way. Measured in the Linux lab with a scroll dropped
behind Warriv: named, the press picked it up 65 ms later; with the unit left
to the cursor (`D2R_TARGET_HOOK=walk-only`) the same press never did. With
loot labels up the game's cursor finds nothing at an item's spot at all, so
this is how the pick-up key works even for loot in the open.

The game drops a click that arrives while the hero is in the middle of a
swing, a spell or a blow taken. A press that asks the hero for something
(the main button, a skill key, the pick-up key, a tap on the world) therefore
waits until the hero is free, for 1.2 s at most; the target is named and the
cursor placed at once. The stick does not wait, since the game takes a held
button up by itself. Taps on the game's own bar and buttons do not wait
either.

| control | what the game gets |
| --- | --- |
| stick | the left button held on the ground that way from the hero. The push is measured from where the thumb comes down, anywhere in the left part of the screen; the ring stays where it rests and a knob in it shows the direction. A tap in its part of the screen is a click there |
| main button | the left button held on the nearest enemy on screen, the stick choosing among several. With nobody to fight it talks to or opens what stands next to the hero, or takes the way out of the area that is at hand (stairs, a cave's mouth), and is captioned so: **Talk**, **Use**, **Enter**; with nothing there either, an attack on the spot (Shift) |
| **F1**–**F4** (**5–8** turns them into F5–F8) | that skill's hotkey, then the right button held on that enemy; drag off the key to aim by hand |
| pick-up | the left button on the nearest piece of loot, and on the next for as long as it is held. Loot labels (Alt) show by themselves while loot lies near. The key stays a second after the last piece is gone, dim and without effect, so the tap that follows does not land on the ground |
| belt **1**–**4** | the belt keys, tinted by what each would drink. A tap on a slot of the game's own belt does the same, and one on the life or mana globe drinks the first potion of that kind |
| **Menu**, **Items**, **Map** | Esc, I, Tab |
| **More** | folds out **Hero**, **Skills**, **Quests** (C, T, Q), **Swap**, **Run** (W, R), **Stand** and **Loot** (Shift and Alt, latched), **Keys** (the on-screen keyboard) and **Bind** (the skill fly-out) |
| a finger on the image, in the world | a click there; one that lands beside something small (a chest, a townsperson, loot) is given to it |
| a finger on the image, in a panel | moves the cursor, so the game shows what is under it. A tap clicks, except on an item, where it only reads: tap it again to lift it, drag to move it, press long to use it (right click). An item that was just put down is under the cursor already, and the next tap lifts it |

A controller's buttons are named by where they are (SDL's names: South is
the lower face button, A on an Xbox pad and the cross on a PlayStation one).
In the world the left stick walks and the right stick moves the cursor.
South is the main button; with nobody within ten tiles to fight it acts on
what is at hand instead (picks up, talks, opens, enters), and East does that
whoever is near. West, North, R1, R2 and L1 are F1 to F5, L2 holds Shift,
the D-pad is the belt, Start is Esc, R3 the inventory and L3 latches the
loot labels. On other screens the sticks move the cursor, South and West are
the two mouse buttons, East is Esc, North latches Shift, and lists take Up,
Down and South. In the skill list the five cast buttons are their F keys, as
they are under a thumb: each binds the skill the cursor is on.

Back is two things. Pressed and let go in the world, it is the map. Held, it
is a second set of buttons, which reach what **More** holds for a thumb:

| with Back held | |
| --- | --- |
| North, West, East, South | the character sheet, the skill tree, the quest log, the inventory |
| L1, R1 | the other weapons; run or walk |
| L2 | the on-screen keyboard |
| R2 | the skill list (in the world) |

While Back is held the screen shows those keys laid out as the controller
is: the face buttons as a diamond at the right, the shoulder keys in the
upper corners with the triggers above the bumpers. The sheet goes by place
and not by letter, so it reads the same whatever a maker prints on the
buttons. It shows only what would do something: with a panel open the same
buttons change panels and R2 is left out; on a list, or in the skill list,
only L2 is there.

The thumbs' keys step aside for a controller: a stick pushed half way, or
any button, takes them off the picture. The first touch after that brings
them back and presses nothing. While they are away a faint round prompt at
South's place in that diamond says what South would do with what is at hand
(**Pick up**, **Talk**, **Use**, **Enter**); when South would fight there is
none. The sheet and the prompt stay above the game's New Stats, New Skill and
Help buttons and what the game writes over them.

A trigger counts as pressed past a good third of its travel and as let go
under a fifth, so a finger resting on one is one press.

There is one layout. Nothing can be remapped, the sticks cannot be swapped,
and no physical controller has been connected yet (see Not verified).

The controls give a light haptic tap, carry VoiceOver labels and release
everything when the app goes to the background.

### Looking at it without a phone

The Linux playhost (`d2r-playhost`, the same `app_main.c`) runs the layer
against the real game. `--script FILE` drives it; `D2R_WINDOW=678x466` gives
the window a phone's shape, `D2R_SAFE=x,y,w,h` its safe area, and
`D2R_TOUCH_UI=1` turns the controls on (`2`: on but not drawn, for clean
frames).

A script (`apple_script.c`) is one command a line:

| command | does |
| --- | --- |
| `touch F down\|move\|up X Y`, `game F down\|move\|up X Y`, `tap X Y [MS]` | a finger in window points; one at a game pixel; a tap at a game pixel |
| `press NAME down\|up\|tap [MS]` | a finger on the middle of a control, by its name as `hud` prints them (`attack`, `cast1`, `pickup`, `items`, ...). It fails if the control is not there or the finger lands on something else |
| `miss NAME DX DY [MS]` | a finger that many points off the middle of a control. It fails unless the finger lands between the keys, where a touch does nothing |
| `control NAME down\|up\|tap` | a control by its name without a finger or a place, as an accessibility press would |
| `stick X Y`, `sticks LX LY [RX RY]` | the touch stick; a controller's two sticks (-1..1) |
| `walk X Y [MS]`, `walk KIND DX DY [MS]` | walks the hero with the touch stick to within two or three tiles of a tile of the world, or of that many tiles from the nearest unit of a kind |
| `pad NAME down\|up\|tap` | a controller button by its SDL name (`south`, `east`, `l1`, `start`, ...) |
| `point KIND [MS]` | steers the cursor with the right stick onto the nearest `npc`, `enemy`, `item` or `object` |
| `go X Y [MS]`, `go KIND DX DY [MS]` | the same with a controller's left stick |
| `until WHAT ... [MS]` | waits for the game: `mode`, `ctx`, `looks`, `carry`, `reads 0\|1`, `enemies`, `near`, `level`, `ui N 0\|1`, `items N`, `hover TYPE\|none`, `herox`/`heroy`, `outx`/`outy`, `stands KIND X Y`; and `window W H`, for a script written for one way of holding a device |
| `try WHAT ... [MS]`, `maybe COMMAND ...` | the same waits, and any command, whose failing is no failure of the run: "walk this way until somebody is near, six seconds at most", "press pick-up if there is loot". A walk or a steering begun with `maybe` is forgiven when it ends without arriving as well |
| `units`, `hud`, `log [TEXT]` | print the units around the hero, every control as placed, one line of state |
| `key VK down\|up\|tap`, `shot PATH`, `wait MS`, `stop-if-failed`, `quit` | a keyboard key, a picture (PPM), a pause, the end |

`D2R_VIRTUAL_PAD=1` gives the script a controller of its own through SDL's
virtual joystick, so `pad` and `sticks` travel the path a real one would
(`apple_input_sdl.c`, then the routes in `app_main.c`). `--trace` (or
`D2R_PLAY_TRACE=1`) logs a line whenever what the layer holds down changes:
the mode, the game's state, the buttons and target sent, and which controls
and controller buttons are held. It logs every finger as well: a line
`d2r-touch: [ms] down f=ID src=finger|script at=X,Y on=NAME game=GX,GY
mode=...` when one comes down, where `on` is the control it landed on, or
`picture`, `stick`, `belt`, `gap` (between the keys) or `edge` (held back at
the top or bottom of the screen), and an `up` line with how long it stayed
and how far it strayed. A finger that was held back and was no swipe has
what it turned out to be in its `up` line. And it lists the controls
with their rectangles whenever their arrangement changes (`d2r-play: hud
N@MS ... item=NAME at=x,y,wxh ...`).
[`scripts/touch_report.py`](../../platform/apple/scripts/touch_report.py)
reads such a log and prints, control by control, how often it was pressed,
for how long, how far from its middle the fingers came down and how many
were past its drawn rim, then the touches that came down just beside a
control and those at the screen's edge (`--by finger` leaves a script's own
fingers out).
`--snap-layouts` takes one picture of each
distinct arrangement of the controls as it comes up. `D2R_TARGET_HOOK=off`
leaves targets to the cursor and `walk-only` names only "nothing" for walking;
both exist to measure what naming the target buys.

`--saves NAME` gives a run saved games and settings of its own: the
settings file is `<save root>/NAME/d2r-registry.txt` and the heroes are in
`Diablo II/Save-NAME/` beside the player's `Diablo II/Save/`, which the run
then neither lists nor touches. The game reads its save folder from its
settings (`NewSavePath`) and goes back to its usual one when the folder it
is given does not exist, so the launcher makes the folder first, refuses to
start without it, and ends the run if the game ever writes another folder
back (`apple_game_launch.c`; both seen in the Linux lab). The option is
taken from the command line only.

On a phone the app keeps what it writes to standard error in
`Documents/Logs/last-run.log` (the run before it in `previous-run.log`) when
no console is attached; the line `d2r-apple: layout ...` there gives the
window, safe area and image rectangle the device really has.

An app opened by hand gets no arguments, so options that change nothing
about play can also stand in the app's documents: a file
`Logs/launch-options.txt` holding `--trace`, `--snap-layouts`, `--battlenet`
or any of them applies to every run until it is removed (`devicectl device
copy to` puts it there, also while the phone is locked). `--battlenet` is
the player's own switch for letting the game's Battle.net code reach the
Internet; the game still connects only when the player presses Battle.net
([BATTLENET.md](BATTLENET.md)). Options that play, limit or end a run are
not taken from a file.

A script runs on a phone as well. Copy it into the app's documents as
`Logs/NAME.script` and start the app with `--script Logs/NAME.script`; a path
without a leading slash is looked for there. On somebody's device every wait
should be followed by `stop-if-failed`, which ends the script where the game
is not what it expects and leaves the app up.
[`scripts/phone_camp_tour.script`](../../platform/apple/scripts/phone_camp_tour.script)
is such a route: a hero's game in the camp, the main button on a townsperson,
the stick, the lists, two panels, Save and Exit.

`press`, `miss`, `tap`, `stick` and `walk` put fingers on the screen as SDL
touch events, the way a person's finger travels once the system has
delivered it (on iOS the controls drawn over the game take no touches
themselves: UIKit hands every touch to SDL). So a script shows that a touch
at each control's place does what the control is for on that device. What
it leaves out is the touch screen itself and a thumb's aim.

Two more routes play the checks' own hero, a level 1 barbarian whose game
always begins on the same spot of the same map, and are meant to be run
with `--saves`, so that nobody's own hero is listed. Each checks the window
size and that spot before it touches anything.
[`scripts/phone_field_tour.script`](../../platform/apple/scripts/phone_field_tour.script)
is for a phone opened out, on its side: the inventory (a tap that reads, a
tap that lifts, a tap that puts down, a drag back), a scroll dropped and
taken again with the pick-up key, two touches between the keys, then out
into the Blood Moor for a skill key and the main button held on whoever is
there, the pick-up key on what they drop, a drink from the belt, a long
press on the Town Portal scroll, the map, Save and Exit.
[`scripts/phone_folded_tour.script`](../../platform/apple/scripts/phone_folded_tour.script)
is for the phone folded and upright: the stick, the More list, the
inventory small and with **Zoom**, where it reads, lifts, puts down and
drags, Save and Exit. Both have run in the Linux lab at those window sizes
and on no phone ([Not verified](#not-verified)).

### Look

Everything the app draws around the game is its own artwork in a dark gothic
style (carved stone, forged frames, gilt lettering, ember red), so the shell
sits beside the game without borrowing from it. Nothing is copied, traced or
extracted from the game's files, logos or lettering, and the app ships no game
data: `validate.py` rejects MPQ or PE content anywhere under `platform/apple`.

- `tools/apple_assets/make_icon.py` (Python standard library only) is the one
  source. It writes the SVG sources in `platform/apple/artwork/` and computes
  the stone tile itself; `--render` rasterises everything into
  `platform/apple/Assets.xcassets` with `rsvg-convert` and ImageMagick, and
  `--check` fails when the committed sources are not what it writes today. The
  PNGs are committed, so an Apple build needs neither tool.
- The catalog holds `AppIcon` (a horned ember shard over fire in a gilt ring),
  `Emblem` (the same seal, for the launch screen and the start panel),
  `PadPlaques` and `RoundPlaques` (a square and a round key in three states:
  idle, pressed, latched), `PadGlyphs` (a 4×6 sheet of single-colour glyphs),
  `Slab` (the wide button in two states), `Stone` (a seamless tile) and the
  two colours.
- `apple_platform.m` draws from those. Each control is a passive view that
  composes plate, glyph and caption and tints the glyph when it is drawn:
  gold for panels and system keys, ruby for the belt, sapphire for skills.
  A round control that lies on the image is a disc of dark glass with a gilt
  rim, so the game shows through it; one on a globe is the rim alone. In a
  deck `D2RBackdropView` covers everything around the image with stone and
  frames it with a gilt line; where the image has the screen, what little
  lies beside it is left black. The start panel, **Import Game Files**,
  **Done** and **Resume Sound** are built from the same pieces. Labels are set
  in Copperplate and running text in Palatino, both installed with iOS and
  used by name with system fallbacks; no font is bundled.
- The app forces the dark interface style, so the keyboard and the file
  picker match.
- `validate.py` keeps code and art together: every image the overlay names is
  in the catalog at consistent sizes, each sheet divides into the cells the
  code cuts, the glyph enum has the generator's sheet order, CMake's inventory
  is the catalog file for file, and the generator's `--check` passes.

### Start, sound and exit

- Until game files are present the app shows the start panel: emblem, status
  text and **Import Game Files**. The launch screen is the same emblem on the
  same colour.
- Sound is on for a normal launch. `--no-audio` or `D2R_AUDIO=0` turns it off,
  and a bounded automation run (`--max-frames`, `--timeout`) is silent unless
  it passes `--audio`.
- The game's own exit ("Exit Diablo II") ends the app with status 0. Two
  defects stood in the way:
  - `user32shim.c` held its lock while guest WndProcs ran. The game's window
    thread takes a game lock inside its WndProc while another game thread
    holds that lock across `IsIconic`, so the two waited on each other. Guest
    code no longer runs under the shim lock (`guest_wndproc`);
    `user32shim_test.c` has a regression test that fails on the old shim.
  - On Darwin a `pthread_cleanup_push` record lives in the pushing stack frame
    and is run when the thread ends. The launcher's `longjmp` back to its
    owner frame skipped the dispatcher's records, and the launch thread
    crashed in `_pthread_exit` after an otherwise clean exit. `launch_unwind`
    in `apple_game_launch.c` runs and unlinks those records before it jumps.
    glibc never visits such records on a plain return, so Linux did not show
    it.

### Not verified

On 2026-12-07 the app was built for, signed for and installed on a physical
iPhone (`scripts/ios_device_build.sh`), and the game was played there by hand
with the landscape overlay of that day.

On the morning of 2026-12-08 the build of that day was installed and
`scripts/phone_camp_tour.script` ran on that phone, opened out and in
landscape. It loaded a hero, pressed the main button on the townsperson next
to him (his list came up, **Back** left it), walked with the stick, opened
the More list, F5-F8, the inventory and the character sheet, and left through
the game menu with **Up** and **Select** on Save and Exit Game. The game was
back at its main menu 48 s after the app started, and no wait gave up. The
log and the app's pictures (`shot` and `--snap-layouts`, in
`Documents/Logs/shots/`) were read back from the phone:

- The window is 951 × 669 pt with a safe area of 951 × 635 and the image at
  892 × 669, which leaves 59 pt at the right for the belt and the small keys.
  The game showed about 25 frames a second.
- The game's own New Stats, New Skill and Help buttons were up, and the cast
  keys had moved off them: F3 ends 6 pt left of New Skill, F4 begins 5 pt
  right of it and the main button 22 pt below it. A key takes a touch up to
  5 pt outside its rim, so by these numbers the whole of each button is
  still the game's. No finger is known to have tried them: in the sessions
  played by hand (below) no touch opened the character sheet or the skill
  tree.
- The stick's ring and the main button lie on the two globes, 124 pt across,
  and the list keys, **Close** and **Shift** take the same places. Their
  lowest 32 pt are under the home indicator, where the globes are. Every
  other control is inside the safe area.

That build was then played by hand on the phone, in two sittings of two
and a half and six minutes, with the trace on; the log was read afterwards.
In the Blood Moor the main button was tapped 175 times (83 ms a tap at the
median, none held longer than 184 ms), skill keys 109 times, the pick-up
key 9 times with items taken; monsters, loot, a chest and a townsperson
were also tapped directly, the game's own belt and run button likewise;
the inventory was opened and closed (nothing in it read or lifted), the map
switched on, the game menu and its video options used (the player chose
800 × 600, which the app keeps), a new hero was named on the keyboard, and
the game was left by Save and Exit and Exit Diablo II. Once, in the middle
of a fight, a tap on the game's own right-hand skill icon brought up the
skill list, which was closed with **Close** two seconds later with nothing
chosen; whether that tap was meant is not known. Three things went wrong,
and the layer was changed for each:

- The keyboard brought up with **Keys** to name the hero stayed up into the
  game that followed, for four minutes, over the lower part of the picture.
  A keyboard now goes with the screen it came up on.
- Five touches in half a minute fell between two skill keys and the main
  button, or just off a key's rim, and each sent the hero walking off. Such
  a touch now does nothing (see Controls).
- The pick-up key went away with the last item while the thumb was still
  tapping it, and the next tap was a click on the ground. The key now stays
  for a second.

The build with those changes was installed on the phone the same day and
opened there by hand once, for 40 seconds in the camp, with the trace on.
Its log has 22 fingers: the stick held twice, a tap that opened a
townsperson's list and five more while it was up, **Map** pressed once, and
then the swipes that were meant to leave the app and reached the game
instead (see Controls). That is all this build has shown on the phone. The
main button was touched once in it, by one of those swipes, and no skill key
at all, so there are still no measurements of where a thumb lands on a key.

Two rules were written after that session: the one for a finger at the
screen's edge, and the cursor's corner for the pause menu. The build that
holds them, and the changes for stairs, caves and a controller described
above, was installed on the phone in the evening of 2026-12-08 and has not
been opened there. They have been seen only in the checks and against the
real game in
the Linux lab, where scripted swipes from both edges did nothing, taps and a
held press at the same places did what they should, and the menu opened on
Return to Game three times in one game. A scripted finger is not a thumb,
and the lab is not iOS: whether a real swipe to leave the app is caught, and
whether the 50 ms can be felt on a key at the edge, is not known.

Not seen on the phone with any build: an item read, lifted or dragged in a
panel, a long press there, **Zoom**, the stash or a shop, a skill chosen or
bound in the skill fly-out, and the two routes `phone_field_tour.script` and
`phone_folded_tour.script`, which have run only in the Linux lab.

The phone folded has been read once, in portrait at the start screen: a
window of 466 × 678 pt with a safe area of 382 × 644 (84 pt off the right,
34 pt off the bottom), where the app chose `DECK` with the image at
382 × 286. No game has been looked at folded, and the folded phone in
landscape (678 × 466 pt, the size the Linux checks use) is still derived,
not read from the device.

The game can show life and mana as numbers over the globes and keeps the
choice in its settings (`Show HP Text`, `Show MP Text`); its 1.13 patch notes
name a click on the lower part of a globe as the switch. In `OVER` the globes
are under the stick's ring and the main button, and a tap on a globe drinks a
potion, so neither switch can be reached by touch: a read-out that is on
stays on, partly behind the cast keys. The phone's game had the mana read-out
on (`Show MP Text` was 1 in its settings there), which is how this was seen;
at the player's request it was set to 0 in that file while the app was
closed. In the Linux lab the same value puts the text above the globe at 1
and leaves it out at 0. There is still no switch for it on the touch screen.

A controller has been run only as a scripted one (`D2R_VIRTUAL_PAD=1`) through
SDL against the real game on Linux: the front end with the right stick and
South, Start into the world, Back for the map, R3 and the right stick in the
inventory, the pause menu with the D-pad, the left stick out of the camp, and
in the Blood Moor eight rounds of South on the nearest monster with South and
East picking up what dropped, L2, L3, the cast buttons and the D-pad belt.

The second set of buttons and the way into a cave were run the same way on
2026-12-08 (`scripts/lab_cave_tour.script`, window 951 × 669). With Back
held, North, West, East and South opened the character sheet, the skill
tree, the quest log and the inventory, each read back from the game's own
record of what is open; R1 and L1 were pressed with it; R2 opened the skill
list and East closed it; Back alone switched the map on and off. The left
stick then walked the lab's hero out of the camp and across the Blood Moor,
South fighting on the way. At the cave's mouth the layer reported the way in
as at hand, the game's cursor was on it and the game wrote "To The Den of
Evil"; East went in. Inside, the stairs were not offered where he arrived
and were offered ten tiles on; South went out. A tap brought the thumbs'
keys back, the main button read **Enter** a few steps from the mouth, and a
press of it went in again. That is one hero, one cave and one seed. The
route is by that hero's map, a fight can pull him off it and a monster at
the mouth makes a press fight instead, so a run can fail honestly: of three
runs of earlier versions of the route two reached the cave and went in, and
the one run of this version did all of it.

The first visit to the cave put the game's own **Quest Log** button on the
picture, over the life globe where Help is over the mana globe. The layer
had not known that button: nothing kept an attack on a monster standing
under it from landing on the button and opening the log, as had happened
with Help. It knows it now, from the lab's picture of it and the game's
record of when it shows. In the lab no key lay on it and a tap on it opened
the log; a monster under it was arranged only in the checks.

Not seen in any of this: a cast button binding a skill in the skill list
(the list was opened and closed, nothing bound); the other weapons and the
run switch having their effect (the keys were sent; nothing was read back);
the on-screen keyboard from L2 in a game; a town portal or a waypoint taken
with South; stairs inside a building; the hero's corpse, which the layer
does not offer at all. The sheet and the prompt have been seen only as the
lab draws them, which is lettering in a frame: the phone draws round keys
with a picture and a caption, and that drawing of them has not been looked
at on a device. Two thresholds for a trigger have been tried only with made
events. No physical controller has been connected to anything.

[PLAYTEST.md](PLAYTEST.md) lists what a person with the phone, and one with
a controller, would try first to settle these.

Not verified at all: the macOS app beyond building it (never launched, so
its window, its import flow and the game in it are unseen); the Import picker
(both recipes seed the game folder directly); a skill chosen or bound in the
skill fly-out, and **Bind**, in play; sound as heard by a person;
backgrounding, interruptions and
suspension deadlines; a guest trap's return to the start panel.

## Build and packaging

Configure `platform/apple` directly; no root CMake project is required. Targets
have explicit source inventories and C11 warnings-as-errors. Portable targets
include core, MPQ/import, lifecycle, arena and controls. Linux shell checks use
installed SDL3; Apple requires `SDL3::SDL3-static`. Provider choices are `fetch`
(the `release-3.4.20` pin; 3.4 is required for the UIScene life cycle that the
iOS 27 SDK enforces), `find_package`, and `provided` by a parent.
SDK-matched zlib/bzip2 are required for native app import. `D2R_APPLE_BUILD_MPQ=OFF`
is supported only for portable checks, not Apple apps.

`D2R_APPLE_GAME=ON` can build/check a private translated library in core-only
mode. Supply `D2R_GAME_IMAGE` plus exactly one of `D2R_GAME_SOURCE_DIR` or
`D2R_GAME_ARCHIVE`, all beneath ignored `build/` or `priv/`. Generated sources
use O2 without LTO; optional unity batches are bounded to 2–4. Use one compiler
job. An archive must match the actual target SDK/architecture; configuration
does not prove that. With `D2R_APPLE_BUILD_PRIMARY_HOST=ON` as well, the
`d2r-combined-link-check` executable (ctest `apple-combined-linkage`,
MAC_FIRST_RUN gap A2) links `d2rapple_primary_host` and `game114b` together —
the first executable on any platform holding both archives, native linkage
only; the boot-owned consumer that runs the game stays gap A1's remaining
work. An Apple game app deliberately fails configuration until
boot-owned runtime startup and guest-wide safe boundaries are verified. No generated game code or PE is a source
package resource.

`D2R_APPLE_FFMPEG=ON` builds/checks the existing native cinematic decoder as a
separate target. It is not connected to this app. An iOS build needs an explicit
SDK-specific `D2R_FFMPEG_ROOT`; embedding/rpaths/signing and dependency notices
remain unresolved. The normal app does not link or bundle FFmpeg.

Apple targets configure platform plists, Local Network usage text, macOS sandbox
client/server/user-selected-read permissions, and a compiled Metal resource.
There are no Bonjour, multicast or executable-memory entitlements. The custom
palette Metal library is packaged but not loaded by the current SDL renderer.
macOS CPack DragNDrop configuration is independently authored; no inherited
Finder/DMG script or branding is used. MIT bundle/build adaptations and the full
AbyssEngine notice are recorded in [THIRD_PARTY.md](../THIRD_PARTY.md).
CPack DMG creation and bundle-resource placement require Apple verification.

## Portable verification

Use a private frozen source snapshot while peers edit shared dependencies.
The existing tooling is `build/apple-shell/tools-venv/bin/{cmake,ctest}`; no
system installation is necessary. In the commands below `$work` is the snapshot
root and `$out` a unique ignored output directory, not canonical `build/game`.
Run the compilers sequentially:

```sh
nice -n 10 build/apple-shell/tools-venv/bin/cmake \
  -S "$work/platform/apple" -B "$out/gcc" \
  -DD2R_APPLE_BUILD_SHELL_CHECK=ON -DD2R_SDL3_PROVIDER=find_package \
  -DD2R_APPLE_FFMPEG=ON -DCMAKE_C_COMPILER=gcc -DCMAKE_BUILD_TYPE=Debug
nice -n 10 build/apple-shell/tools-venv/bin/cmake --build "$out/gcc" --parallel 1
nice -n 10 build/apple-shell/tools-venv/bin/ctest --test-dir "$out/gcc" --output-on-failure
# Repeat with a distinct clang output and -DCMAKE_C_COMPILER=clang.
python3 "$work/platform/apple/checks/validate.py"
```

Wave11 snapshot `build/apple-shell-wave11/closure-24mhj6kf/work` passed 11/11
checks under each compiler, using SDL 3.4.16 and the installed FFmpeg package.
Tests cover core, arena, cooperative lifecycle, MPQ linkage/import, cinematic
core, controls/hotplug, actual app callbacks with a fake native platform, and
synthetic display callbacks. The app test exercises worker-delivered events,
background coalescing, overflow/quit, import completion and partial-init cleanup.
It does not compile or substitute proof for Objective-C. The source validator
also checks untracked Apple sources, plist expansions, entitlements and license.

For a synthetic frame only, run `d2r-shell-check --frames 3 --novsync
--screenshot FILE.ppm` with `SDL_VIDEO_DRIVER=offscreen`, then use
`checks/validate.py --screenshot FILE.ppm`. The native app ignores those CLI
options; use native window/app controls to exit it.

## Remaining integration work

`platform/host/game_session.{c,h}` now supplies copied CPU capture, synchronized
latest-frame handoff, main-thread presentation and cooperative worker join.
`apple_session.{c,h}` connects it to input and the Apple pause gate. Link CMake
`d2rapple_session`; its sources are apple_session.c + game_session.c with the
existing controls/input/lifecycle libraries, `d2rapple_audio` and pthread. The published
`user32_host_input.h` virtual pointer/key API is connected through
`apple_user32_input.{c,h}` and tested with its actual queue/backend. The host must
use PUSHED event mode. The adapter never installs, polls, drains or destroys it.
Session pump is the sole main-thread owner of host service and control retries;
do not also service it from another loop. Cancellation on focus/background/audio
pause/overflow still needs main service AND guest queue draining before parking.

Exact boot integration sequence:

1. Main initializes controls/input and lifecycle with the real save callback,
   then creates `d2r_apple_session_create(destination, max_pixels, gate, input)`.
   The renderer and borrowed objects must outlive the coordinator.
2. Boot prepares a PUSHED USER32 host before guest delivery. Main calls
   `d2r_apple_session_start(session, host, run, user)`; attachment occurs before
   the worker starts and rolls back on failure. Start is one-shot. `run` owns
   PE/MPQ/adapter setup, backend installation and guest execution. For optional
   audio, initialize DirectSound before start as below; keep its adapter/arena
   alive after the callback returns. The callback must also keep the borrowed
   host alive after return until main confirms join.
3. On the worker install `d2r_apple_session_capture_backend(session)` in the GDI
   bridge or native D2Gfx driver. Capture on the serialized rendering thread while
   guest pixels/palette cannot mutate, including upstream GDI conversion. Main
   calls `d2r_apple_session_pump(session, !background)` every iteration. Zero
   means no submission; -2 retains the frame for destination-allocation retry.
4. At boot-owned safe boundaries, drain release input and coordinate all guest
   children BEFORE `d2r_apple_session_checkpoint(session)`. It runs pending save
   and parks; returns zero on stop. `d2r_apple_session_stopping` is also available
   outside runtime locks. Background notifications may request pause before main
   cancels input: the boot barrier must account for this ordering. The gate alone
   is not a release-drained or all-worker barrier.
5. Main calls `d2r_apple_session_stop`, continues pump with presentation disabled,
   and polls `d2r_apple_session_try_join`. Worker joins children and detaches
   upstream frame/backend pointers before returning. Join returns 0 while busy,
   1 when joined, -1 on error; successful join closes/joins attached audio and
   detaches the borrowed input host.
   Then boot can destroy the host; main destroys coordinator before lifecycle,
   controls, arena and renderer. Normal app quit follows this nonblocking path.
   An unexpected forced AppQuit with a live worker retains resources and reports
   it; no unsafe free or indefinite blocking join is attempted. Boot must supply
   the real platform termination policy.

The synthetic `apple-session-coordination` check verifies main-thread-only hooks,
frame ownership and allocation retry, borrowed-host release retries with display
disabled, save-on-worker, parked-stop wake, join/detach, natural exit and rejected
wrong-thread operations. GCC and Clang each pass all 13 portable checks; the
coordinator also passes Clang ASan/UBSan with leak detection. These checks use no
Apple SDK or game. The standalone frame regression passes 2000 coherent threaded
frames on both compilers. Full commands and frozen hashes are recorded in
`docs/fleet/status/w13-app-session.md`.

The current app leaves the host unattached and does not forward physical SDL
input. Future startup must supply the boot-owned host, install its USER32
backend before guest start and stop/join guests before host destruction. Supply
the same letterbox view to controls and host. Route unconsumed SDL events once,
with owned text payloads; do not independently drive the same virtual and
physical keys/buttons. A physical/virtual ownership policy remains necessary
before enabling both at once. The session owner's frame capture/pump is separate
from PE/MPQ/runtime startup and coordinated all-worker pause/save support.

**Wired call site (2026-10-15, MAC_FIRST_RUN gap A1).** `app_main.c` now
contains the step-2 call site behind the `D2R_APPLE_GAME_LAUNCH` CMake option
(compile definition `D2R_APPLE_BOOT_WIRING`): once import completes it creates
the PUSHED `d2r_u32_host`, calls `d2r_apple_session_start(session, host,
boot_run, app)`, and reaps the host after join. `boot_run` still refuses with
`D2R_APPLE_BOOT_REFUSED` — replacing its body with the PE/MPQ/adapter setup and
guest execution of step 2 (plus the step-4 safe-point barrier) is exactly the
remaining A1 work. The gate stays fatal without the opt-in; the seam runs on
Linux as the `apple-app-bootwiring` ctest.

Since Wave 94 the refusal only describes the wiring-only build. With
`D2R_APPLE_GAME=ON` as well, the app links `apple_game_launch.c`
(`D2R_APPLE_GAME_LAUNCH_REAL`) and `boot_run` calls
`d2r_apple_game_launch_run`, which does the PE/adapter setup and runs the
guest; this configuration reached the game world in the iOS 27.1 simulator on
2026-12-07 ([status](../fleet/status/w94-lift100.md)). Two rules for that path
are enforced by the `apple-app-launchpaths` ctest and by `SDL_AppQuit`:

- The launch configuration owns its path bytes. The platform accessors return
  NSURL `fileSystemRepresentation` storage on Apple hosts, which dies with the
  caller's autorelease pool, while the launcher reads the paths later on the
  session worker.
- After a host-initiated stop the guest arena outlives `SDL_AppQuit`, because
  the launcher leaves sleeping guest worker threads in place until process
  exit.

Not done: the step-4 safe-point barrier, and a guest exit or trap still joins
guest threads that may never finish. `platform/apple/scripts/ios_sim_build.sh`
is the build-and-install recipe for the simulator.

Optional DirectSound output is now connected through `apple_audio.{c,h}` and
`d2r_apple_session_open_audio(session, d2r_apple_audio_sdl_hooks(), NULL)`.
The SDL wrappers use the published renderer/open/start/close APIs without
function-pointer casts. The CMake `d2rapple_audio` target links the existing
DirectSound adapter, mixer and SDL output implementation. No output or guest
is started automatically by the platform-check app.

Boot must perform this sequence with guest threads quiescent:

1. Prepare the arena and initialize `d2r_dsound_init(mem, D2R_DSOUND_MIX)`.
   Register the actual adapters and merge their COM targets into every required
   game/gfx dispatch table; these remain boot responsibilities.
2. Main initializes host SDL audio, then calls session_open_audio before
   session_start. Return 1 means attached; 0 means failure. The caller retains
   ownership of the SDL subsystem. The session exclusively owns output lifecycle
   and adapter pause control; do not attach another session or independently
   call output open/close/init/shutdown. The borrowed hook context stays alive
   through successful session join (the runtime copies the hook table).
3. Pump on main even while backgrounded. Before output start and on each pump,
   the session applies the OR of background/audio/import and stop state to
   DirectSound. Pause produces silence without cursor advancement. Notification
   changes reach audio on the next main pump; this is not a guest-wide checkpoint
   or an immediate audio-thread notification. Open failure retains the requested
   adapter pause state but owns no stream; a failed backend start closes/joins it.
4. Failed session start (including input attachment or worker creation) closes
   output and rolls back input attachment. Reopen explicitly before retrying.
   A repeated start of an already-started session is rejected without closing its
   live output. Destroying an unstarted coordinator also closes attached output.
5. Stop requests silence and wakes the guest gate without joining callbacks.
   Worker joins all guest children and returns, leaving DirectSound and arena
   alive. Successful main try_join then closes/joins audio before returning and
   detaches input; natural worker completion takes this same close path. Boot
   can now shutdown DirectSound, destroy arena/host and quit owned SDL audio.
   try_join polls guest completion, but its final output close synchronously
   waits for in-flight audio callbacks. Hooks must fulfill the close/join contract.

The wave15 `apple-session-audio` synthetic regression checks failed open/start,
callback cleanup after a failed backend start, injected pthread_create failure
on Linux, input rollback, overlapping pause reasons against real authored PCM,
unstarted destruction, natural/stop completion, wrong-thread attachment and
join-before-adapter-free. It also opens/starts/closes the published SDL wrappers
with the dummy driver. GCC/Clang each pass 14/14 portable checks; the session
and audio checks pass Clang ASan/UBSan with leak detection. This is no claim of
physical audio, Apple execution or sound-on game startup. Exact commands and
hashes: `docs/fleet/status/w15-app-audio.md`. Route replacement after worker start
is not exposed by this coordinator; it requires a separate serialized host policy.
Audio notifications alone do not render game audio.
For TCP/IP, configure `d2r_winsock_set_mode` before registration and call
`d2r_winsock_reset` while guest threads are stopped, before destroying the arena.
The shell supplies privacy/entitlement declarations only; it opens no sockets.

On an Apple Silicon Mac with full Xcode, first configure the platform-check app
with `-G Xcode`, `-DCMAKE_OSX_SYSROOT=macosx` and arm64. For iOS add
`-DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphonesimulator` (or `iphoneos`
with local development-team/bundle-prefix settings). Floors remain macOS 13/iOS
16. Supply SDK-compatible compression/static SDL dependencies. Compile native
code and Metal, inspect bundle resources/entitlements and exercise import,
background/resume, interruptions, controllers and the arena probe on a signed
device before integrating translated startup. Device signing, game execution,
multiplayer and any distribution/upload approval remain unverified.


## Wave12 input verification

Frozen `build/w12-apple/input-1/work` passes 12/12 CTest checks under both GCC
and Clang, C11 `-Wall -Wextra -Werror`. Reproduce sequentially with
`sh build/w12-apple/input-1/verify.sh`. New `apple-user32-controls` uses the real
host queue/backend for attachment refusal, retry from an unattached sink, touch
coordinates, Shift mouse flags, merged touch/controller ownership, queue-full
press retry and queue-full cancellation/release. Existing app-entry checks still
use a fake native platform. T3 reported device support off; no Apple execution
or actual-game claim. No broad fleet gate was duplicated.

## Wave44 shell-lane verification (`tests/glm_wave2/apple_shell_test.py`)

A stdlib unittest re-verifies, on this Linux host without any Apple SDK:
plist validity and required keys (after simulating the CMake `@ONLY`
substitution: macOS `LSMinimumSystemVersion` floor 13.0, iOS
`MinimumOSVersion` 16.0 with `UIFileSharingEnabled`,
`LSSupportsOpeningDocumentsInPlace`, `UISupportsDocumentBrowser`,
`UIDeviceFamily [1,2]`, `com.d2recomp.*` bundle ids); CMake structural lint
(balanced if/endif, foreach/endforeach, function/endfunction, macro/
endmacro; every concretely referenced file exists; no absolute system paths
in `target_sources`; the Metal shader is referenced); Metal shader static
checks (vertex-out struct equals every fragment `[[stage_in]]` type,
`[[position]]` float4, per-function unique texture/sampler/buffer indices,
sane MSL types); and a syntax-only compile of `app_main.c` and
`display_check.c` with GCC and Clang at `-std=c11 -Wall -Wextra -Werror
-fsyntax-only` against a minimal generated SDL3 stub header tree written
under a unique ignored `build/glm2-apple-shell/` run directory, so SDL3
installation is not required. The stub is deliberately not the SDL3 ABI
(placeholder enum values/layouts; only the used surface declared) and the
same sources were cross-checked against real installed SDL3 headers with
identical results. Run: `python3 tests/glm_wave2/apple_shell_test.py`.
Still unproven here, unchanged: MSL/GPU compilation, bundle resources,
signing, entitlements on device, and any Apple execution.

## Wave44 phase-2 verification (`tests/glm_wave2/apple_phase2_test.py`)

The phase-2 lane (successor to the shell lane) requires the host SDL3 dev
headers instead of the stub: `pkg-config sdl3` (3.4.16 here, floor 3.2 to
match the CMake `find_package(SDL3 3.2 REQUIRED)`). Five Linux-compilable
sources are compiled with GCC and Clang at C11 `-Wall -Wextra -Werror
-fno-strict-aliasing` in two phases each (`-fsyntax-only` and full `-c`
codegen into a unique ignored `build/glm2-apple-phase2/` run dir):
`app_main.c` and `display_check.c` re-checked against REAL headers
(`SDL_MAIN_NOIMPL=1 -UNDEBUG`, mirroring `d2r-app-entry-check`), plus the
input trio `apple_controls.c`, `apple_input_sdl.c` and
`apple_user32_input.c`. `display_check.c` is additionally codegen'd
without `SDL_MAIN_NOIMPL`, mirroring `d2r-shell-check`. All twenty-two
compile jobs pass on both compilers.

**Finding (RESOLVED 2026-10-08, root):** `platform/shell/sdl_shell.c` did
not compile against real SDL3 headers — for a non-SDL reason. Line 93
passed `&sh->backend_ctx_placeholder`, but the `d2r_shell` struct has no
such member; the defined object is the file-scope
`sh_backend_ctx_placeholder` (line 45). GCC 16.1.1 and Clang 22.1.8 both
rejected it as a hard error (GCC additionally `-Werror`s the then-unused
static). The sketch had never had a build target, so nothing ran it
through a compiler before. Root applied the one-token fix (the phase-2
lane's proposal), flipped the phase-2 pin to require success
(`test_sdl_shell_compiles_clean_against_real_headers`), and both suites
are green: the file now compiles against real SDL3 headers on both
compilers.

CMake structural lint round 2 validates target inventories against the
real tree in both directions: every top-level `platform/apple/*.c|.m` is
listed somewhere in the CMake files (explicit lists, never glob), every
listed apple-dir source exists on disk, `d2rapple_controls` carries
exactly the input trio, the app executable is the single `MACOSX_BUNDLE`
target with existing sources and links only defined d2r libraries
(including `d2rshell` and `d2rapple_session`). Install/bundle sanity:
`install()` appears only in `d2r_apple_package` and only ever bundles the
app with a `COMPONENT` (never check binaries, component libraries or
`game114b`); the function stays Darwin-guarded with CPack DragNDrop and
its package directory bound to the build tree; the bundle plist and
identifier are wired to the configured values; the license text and the
generated Metal library are packaged into Resources. Negative validation
(throwaway sandbox mutations, not committed): dropping a source from
`d2rapple_controls`, pointing a listed source at a missing file, adding
`install(TARGETS d2rcore ...)`, removing `BUNDLE` from install, moving the
license out of Resources, and fixing the `sdl_shell.c` member bug — all
six are caught. Run: `python3 tests/glm_wave2/apple_phase2_test.py`.

Still unproven here, unchanged: MSL/metalib compilation, Objective-C, the
remaining Apple-only sources under real SDK headers, bundle resource
placement, signing, entitlements on device, and any Apple execution. The
device launch gate stays closed.
