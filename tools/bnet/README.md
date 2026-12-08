# tools/bnet — Battle.net support tools

`run_bnet.py` in this directory is the w95-bncs lane's probe (it presses
BATTLE.NET on the recompiled client and collects the evidence;
`docs/fleet/FLEET_WAVE95.md`) and is not described here. The rest is the
w95-cdkey lane's:

## cdkey.py — the CD-key file codec and installer (Diablo II: LoD 1.14d)

The retail `Game.exe` 1.14d reads the player's keys from small encoded files
in the game folder. `cdkey.py` writes them with the game's own format and
reads them back. The format, the addresses and the evidence are in
[`docs/reversing/CDKEY_FILES.md`](../../docs/reversing/CDKEY_FILES.md).

Python 3, standard library only. A key is never accepted on a command line
and never printed; it comes from standard input.

| command | what it does |
|---|---|
| `cdkey.py install --game-dir DIR [--classic-only] [--owner] [--force]` | reads the classic key from the first line of stdin and the expansion key from the second; writes `DIR/font/font.gid` and `DIR/data/global/chars/am/cof/amblxbow.cof` with mode `0600`, creating directories |
| `cdkey.py show --game-dir DIR` | decodes what is installed and prints each string masked except its last four characters |
| `cdkey.py verify --game-dir DIR` | decodes and compares with stdin; exit `0` equal, `1` different or missing, `2` bad input |
| `cdkey.py enable-direct --game-dir DIR` | writes `DIR/D2.ini` with `[FILEIO]` / `DIRECT=1` when there is no `D2.ini`; an existing one is never rewritten |

- `--owner` also writes the owner name (third line of stdin) to
  `DIR/font/font.clh`. The retail installer asks for this name; the client
  appends it in plain text to the SID_AUTH_CHECK packet. Without the file the
  packet simply ends earlier.
- A terminal is read without echo. Keys may be typed with dashes or spaces
  and in lower case; the installer checks length (16 / 26) and the game's
  24-character alphabet `246789BCDEFGHJKMNPRTVWXZ` and nothing else — the
  server decides whether a key is real.
- The folder must hold `Game.exe` or an MPQ, otherwise nothing is written
  (`--force` overrides).

```sh
# from a file that holds the two lines (do not type a key after a prompt)
python3 tools/bnet/cdkey.py install --game-dir "/path/to/Diablo II" < keys.txt
python3 tools/bnet/cdkey.py show    --game-dir "/path/to/Diablo II"
python3 tools/bnet/cdkey.py verify  --game-dir "/path/to/Diablo II" < keys.txt
```

### Two facts the installer cannot decide for you

1. **The game must be allowed to see loose files.** While its MPQ archives
   are open, the game's file layer reads a loose file only if `D2.ini` next
   to `Game.exe` has `[FILEIO] DIRECT=1` — the game's own setting. Without
   it its key loader reads no key file at all, although the files are in
   place (shown by two boots of the recompiled game, see below). `install`
   and `show` print a note when the setting is absent; `enable-direct`
   writes it. With the setting on, Storm probes the disk before the archives
   for every file it opens, so a loose file would take precedence over
   archive content; a standard game folder has no such file.
2. **The owner name is yours to choose or to omit.** A retail installation
   has one; what the server does with it is not known here.

### Where the files go in the recompiled app

The interactive host presents the game as `C:\Game.exe` with the current
directory `C:\`, both mapped onto the GameData folder. The loader resolves
`.\font\font.gid` against the current directory, so the files belong at
`<GameData>/font/font.gid`, `<GameData>/data/global/chars/am/cof/amblxbow.cof`
and, if used, `<GameData>/font/font.clh`; the setting is
`<GameData>/D2.ini`. Nothing under `platform/` was changed by this lane.

## verify_cdkey_x86.py — the retail x86 beside the Python

Runs the retail `Game.exe` 1.14d (the player's own copy at
`priv/game/1.14d/Game.exe`) under Unicorn: `0x5232b0` and everything it
calls execute as the original bytes, with four entries intercepted and
recorded (`__getptd`, `__time32`, `exit`, the fatal logger) and every import
replaced by a stub. It shows that the 20-byte table, the IDEA schedules and
hash contexts, the encoder's output, the decoder's result and every refusal
in `cdkey.py` equal the game's own.

```sh
python3 -m venv build/<round>/venv && build/<round>/venv/bin/pip install unicorn
build/<round>/venv/bin/python tools/bnet/verify_cdkey_x86.py --count 8
```

22 checks; exit `1` if any fails. `--json FILE` writes the full report.

## verify_cdkey_lifted.py — the recompiled game reads the files

Builds the boot probe with the lifted library (`run_boot.py --no-run`) and
boots the recompiled game offline, twice, to its main menu:

- **control**: the three files in the game folder, no `D2.ini` — the game's
  own loader `0x5234d0` returns nothing;
- **direct**: the same with `D2.ini` `[FILEIO] DIRECT=1` — the loader
  returns the three buffers and each decodes to the planted string; the
  lifted decoder `0x522e10` and encoder `0x523060` agree with `cdkey.py`.

```sh
python3 tools/bnet/verify_cdkey_lifted.py            # needs build/w94-100pct/lift100/game/libgame114d.a
python3 tools/bnet/verify_cdkey_lifted.py --skip-build --no-control
```

21 checks; `--work DIR` selects where it writes (default
`build/bnet/w95-cdkey/lifted`, always under `build/`). No network: the probe
is given `--winsock offline`.

## Tests

```sh
python3 tests/w95/cdkey_test.py                                   # 27 tests
D2R_CDKEY_VENV=build/<round>/venv/bin/python python3 tests/w95/cdkey_test.py   # plus the x86 oracle
```

All keys used by the tools and the tests are synthetic.
