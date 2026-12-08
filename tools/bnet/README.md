# tools/bnet — Battle.net support tools

`run_bnet.py` in this directory is the w95-bncs lane's probe (it presses
BATTLE.NET on the recompiled client and collects the evidence;
`docs/fleet/FLEET_WAVE95.md`) and is not described here. The rest is the
w95-cdkey lane's:

## cdkey.py — the CD-key file codec and installer (Diablo II: LoD 1.14d)

The retail `Game.exe` 1.14d stores the player's keys inside two of its MPQ
archives — no loose files and no `D2.ini`:

- **classic key (16 or 26 chars):** `d2sfx.mpq` → `data\global\sfx\cursor\wavindx.wav`
- **owner name (optional):** `d2sfx.mpq` → `data\global\sfx\cursor\curindx.wav`
- **expansion key (16 or 26 chars):** `d2char.mpq` → `data\global\chars\am\cof\amblxbow.cof`

`cdkey.py` encodes and installs them into copies of `d2sfx.mpq` and
`d2char.mpq` (via `tools/mpq_write.py`), never writes through symlinks, and
can cleanly strip them back to the exact original SHA-256. The format, the
archive layout, the addresses, and the evidence are in
[`docs/reversing/CDKEY_FILES.md`](../../docs/reversing/CDKEY_FILES.md).

Python 3, standard library only. A key is never accepted on a command line
and never printed; it comes from standard input.

| command | what it does |
|---|---|
| `cdkey.py install --game-dir DIR [--classic-only] [--owner] [--replace] [--loose-direct] [--force]` | reads the classic key (line 1), expansion key (line 2, unless `--classic-only`), and optional owner name (line 3; required with `--owner`); writes them into real copies of `d2sfx.mpq` and `d2char.mpq` (replacing any symlinks) and records `DIR/cdkey.receipt.json` (no key material). With `--replace`, uninstalls any previously installed keys first (verifying pristine archive SHA-256); without it, refuses double-install. |
| `cdkey.py uninstall --game-dir DIR` | strips the added key files from `d2sfx.mpq` / `d2char.mpq` using `DIR/cdkey.receipt.json`, verifies the restored SHA-256 equals the recorded original before replacing, and removes the receipt |
| `cdkey.py show --game-dir DIR` | decodes what is installed (from archives or loose files) and prints each string masked except its last four characters |
| `cdkey.py verify --game-dir DIR [--classic-only]` | decodes and compares with stdin; exit `0` equal, `1` different or missing, `2` bad input |
| `cdkey.py enable-direct --game-dir DIR` | writes `DIR/D2.ini` with `[FILEIO]` / `DIRECT=1` when there is no `D2.ini`; an existing one is never rewritten |

- **Retail archive mode (default):** writes into copies of `d2sfx.mpq` and
  `d2char.mpq` (copy-on-write via `FICLONE` when supported, else copy;
  symlinks are replaced with real files so pristine CD archives are never
  modified). No `D2.ini` is needed — Storm open mode stays `0` and the
  recompiled 1.14d game's `0x5234d0` reads all three buffers directly from
  the archives.
- **Non-retail fallback (`--loose-direct`):** writes loose files
  (`DIR/font/font.gid`, `DIR/data/global/chars/am/cof/amblxbow.cof`,
  `DIR/font/font.clh`) with mode `0600` and enables `[FILEIO] DIRECT=1` in
  `DIR/D2.ini`.
- A terminal is read without echo. Keys may be 16 or 26 characters for both
  classic and expansion (`0x51dfc0`), typed with dashes or spaces and in lower
  case. 16-character keys use the 24-character alphabet
  `246789BCDEFGHJKMNPRTVWXZ` (`0x6df238`, no `'Y'`) and must pass the 16-char
  check digit (`0x51ddd0`); 26-character keys use the 25-character alphabet
  `246789BCDEFGHJKMNPRTVWXYZ` (`0x6e0100`, includes `'Y'`). The server decides
  whether a key is real.
- The folder must hold `Game.exe` or an MPQ (and `d2sfx.mpq` / `d2char.mpq`
  for retail install), otherwise nothing is written (`--loose-direct --force`
  overrides for loose mode only).

```sh
# from a file that holds classic, expansion, and (optional) owner name
python3 tools/bnet/cdkey.py install   --game-dir "/path/to/Diablo II" < keys.txt
python3 tools/bnet/cdkey.py show      --game-dir "/path/to/Diablo II"
python3 tools/bnet/cdkey.py verify    --game-dir "/path/to/Diablo II" < keys.txt
python3 tools/bnet/cdkey.py uninstall --game-dir "/path/to/Diablo II"
```

### Where the keys go in the recompiled app

In retail mode, the keys live inside `<GameData>/d2sfx.mpq` and
`<GameData>/d2char.mpq`, with the receipt at `<GameData>/cdkey.receipt.json`
(which stores only original archive sizes, table positions, SHA-256 hashes,
and added archive paths — never key material). Nothing under `platform/` was
changed by this lane.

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

## verify_cdkey_lifted.py — the recompiled game reads the keys

Builds the boot probe with the lifted library (`run_boot.py --no-run`, or
uses `--exe PROBE`) and boots the recompiled game offline to its main menu:

- **archive** (default, retail): `cdkey.install()` writes the three key files
  into copies of `d2sfx.mpq` and `d2char.mpq` in the sandbox, with **no loose
  key files and no `D2.ini`**. Storm open mode stays `0`; lifted `0x5234d0`
  returns all three buffers and each decodes to the planted synthetic string;
  the lifted codec (`0x522bc0`, `0x522e10`, `0x523060`) agrees with `cdkey.py`;
  and `cdkey.uninstall_archives()` restores both archives to their exact
  original SHA-256.
- **direct** (`--mode direct`): legacy loose-file fallback (`control` without
  `D2.ini` finds nothing; `direct` with `D2.ini` `[FILEIO] DIRECT=1` loads
  the loose files).

```sh
python3 tools/bnet/verify_cdkey_lifted.py            # retail archive mode (18 checks)
python3 tools/bnet/verify_cdkey_lifted.py --mode direct
```

`--work DIR` selects where it writes (default `build/bnet/w95-keympq/lifted`,
always under `build/`). The ~1.9 GB staged sandbox is deleted automatically
at the end of the run (pass `--keep-sandbox` to inspect it). No network: the
probe is given `--winsock offline`.

## Tests

```sh
python3 -m unittest -v tests/w95/mpq_write_test.py tests/w95/cdkey_test.py
D2R_CDKEY_VENV=build/<round>/venv/bin/python python3 tests/w95/cdkey_test.py   # plus the x86 oracle
```

All keys used by the tools and the tests are synthetic.
