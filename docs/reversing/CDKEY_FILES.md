# CDKEY_FILES — the CD-key files of Diablo II: Lord of Destruction 1.14d

Lane w95-cdkey + w95-keympq, 2026-12-08. Addresses are virtual addresses in the
retail `Game.exe` 1.14d (`631066c1…`). Every statement below says how it was
established:

- **listing** — read from the instruction listing of the named function;
- **x86** — executed: the retail bytes under Unicorn, `tools/bnet/verify_cdkey_x86.py`
  (22 checks, 0 failed; log in `build/bnet/w95-cdkey/evidence/x86_verify.log`);
- **lifted** — executed: the recompiled game itself (`libgame114d.a`) booted
  offline to its main menu, `tools/bnet/verify_cdkey_lifted.py`
  (archive mode: 18 checks, 0 failed, `build/bnet/w95-keympq/evidence/lifted_archive.log`;
  loose/direct mode: 21 checks, 0 failed, `build/bnet/w95-cdkey/lifted/run/`).

No game bytes are in this document and no real key is in the repository; the
keys used by the tools are synthetic and say so.

## 1. What matters

The retail installation does **not** use loose files or `D2.ini`: it stores
the encoded key files inside two of the game's MPQ v1 archives (lifted, §3b):

| slot | global | retail archive | archive path | loose/first name tried | content |
|---|---|---|---|---|---|
| classic key | `0x882744` | `d2sfx.mpq` | `data\global\sfx\cursor\wavindx.wav` | `font\font.gid` | 16- or 26-character key |
| owner string | `0x882750` | `d2sfx.mpq` | `data\global\sfx\cursor\curindx.wav` | `font\font.clh` | plain text, see §7 |
| expansion key | `0x88274c` | `d2char.mpq` | `data\global\chars\am\cof\amblxbow.cof` | `data\global\chars\am\cof\amblxbow.cof` | 16- or 26-character key |

A file is `64·k + 8` bytes: `k` ciphertext blocks of 64 bytes and then an
8-byte trailer. The game's own encoder `0x523060` produces exactly these
bytes, so it is the inverse of the decoder `0x522e10` (x86: byte for byte on
26 payloads; lifted: on 16-, 26- and 65-character payloads).

Two things decide how the client reads the keys:

1. The loader `0x5234d0` runs when the SID_AUTH_CHECK packet is built.
2. In retail mode (Storm open mode `0`, no `D2.ini`), Storm opens the game's
   MPQ archives and resolves the three retail archive paths directly from
   `d2sfx.mpq` and `d2char.mpq` (lifted, §3b). Loose files are only visible
   while archives are open if `D2.ini` next to the game has `[FILEIO] DIRECT=1`
   (lifted: control boot versus direct boot, §3).

## 2. The loader `0x5234d0`

Called from the SID_AUTH_CHECK sender `0x521dc0` (at `0x521e75`) and from
`0x51e270` (at `0x51e281`, which has no caller in this build). No arguments.

```
0x5234d0:
  if [0x882744] != 0 or [0x882750] != 0:  fatal(0x213); exit(-1)     ; 0x523999
  sprintf(path, "%s\\%s.gid", "font", "font")            ; fmt 0x6e0248, "font" 0x6e0254
  [0x882744] = 0x523480(path)                            ; 0x523529
  if [0x882744] == 0:
      path = expand(alphabet "vwaxdnirosucflbgt\\.", index table)   ; = data\global\sfx\cursor\wavindx.wav
      [0x882740] = 0x400
      0x41b650(path, &buf, &[0x882740], 1, 0)
      if buf != 0 and [0x882740] != 0:
          [0x882744] = 0x5232b0(ECX = buf, EDI = [0x882740]) ? buf : (free(buf), 0)
  sprintf(path, "%s\\%s.clh", "font", "font")            ; fmt 0x6e0228
  [0x882748] = 0x400 ; 0x41b650(path, &buf, &[0x882748], 1, 0)
  [0x882750] = (buf and [0x882748] and 0x5232b0(buf, size)) ? buf : (free, 0)
  if [0x882750] == 0:
      path = expand(same alphabet, second index table)  ; = data\global\sfx\cursor\curindx.wav
      ... same read and validation ...
  if 0x408f20() != 0:                                    ; Lord of Destruction present (d2exp.mpq)
      path = expand(alphabet "vwaxdnirosucflbgt\\.mpyeh8" at 0x6e020c, third index table)
      ; = data\global\chars\am\cof\amblxbow.cof
      [0x882754] = 0x400 ; 0x41b650(path, &buf, &[0x882754], 1, 0)
      [0x88274c] = (buf and [0x882754] and 0x5232b0(buf, size)) ? buf : (free, 0)
  [0x730190] = 0 ; wipe the path buffer
```

- `0x523480(ECX = path, EAX = &size)` is the same read-and-validate for the
  first name: `*EAX = 0x400`, `0x41b650`, `0x5232b0(ECX = buf, EDI = size)`,
  return the buffer or 0 after freeing it (listing).
- The names are built at run time from a 19-letter alphabet (`0x6e0234`) and
  an index table of bytes, so they cannot be found as strings in the image.
  The expansion name uses a 25-letter alphabet at `0x6e020c`. The strings
  `%s\%s.gid`, `%s\%s.clh` and `font` are plain (x86: read from the image).
- The second name of a slot is tried only when the first was missing or
  failed validation (the buffer is freed first).
- `0x5239c0` frees slots 0 and 1 and zeroes them; both callers call it right
  after using the keys, which is why the loader may run once per logon.
- Getters: `0x523ab0(ECX)` returns `[0x88274c]` for ECX ≠ 0 else
  `[0x882744]`; `0x523aa0()` returns `[0x882750]`; `0x523a00()` returns
  `[0x730190]`.
- `0x408f20` (Lord of Destruction present) checks `d2exp.mpq` with
  `GetFileAttributesA` directly, once, and caches the result in `0x74f0d8`.

## 3. How the file is found and read

```
0x41b650(path, &buf, &size, 1, 0)
  0x41af60(0, path, &buf, &size, 1, scope = 0x418b50(0, 0), 0, 0)
      *buf = 0 ; *size = 0                                   ; 0x41af60, listing
      if 0x4192f0(0, path, scope, &h) == 0: return false     ; not found
      n    = 0x416370(h)                                     ; file size
      buf  = 0x413020(n + 1, ".\\SOURCE\\SFILE.CPP", 0xfea, 0)   ; allocate size + 1
      if !0x41aad0(h, buf, n, 0, 0, 0, 0): free(buf); return false   ; read n bytes
      0x41d300(buf + n, 1)                                   ; fill the extra byte
      *buf = buf ; *size = n
      0x4198d0(h)                                            ; close
      return *buf != 0
```

- **Whole file, no cap.** The loader stores `0x400` in its size variable
  before the call, but `0x41af60` zeroes that variable first and stores the
  real file size at the end. `0x400` is never read. A 1096-byte file (17
  blocks) is decoded and accepted by the x86 validator (x86, check `size/`).
- **Lookup order** (`0x4192f0` → `0x417f10`, listing): for each archive of
  the open list (`0x70835c`) the loose file is tried first when the search
  scope has bit 0 or 1 and the archive's `+0x114` field is 0, then the
  archive's hash table (`0x4155d0`); a loose file that is found ends the
  search. In the running game every archive has 0 at `+0x114` (lifted), so
  with the bit set a loose file would take precedence over archive content.
  That the disk is probed first is observed (side effect below); the
  precedence itself is from the listing only.
- **The loose path** (`0x415b00` → `0x415a80`): `sprintf(buf, "%s%s",
  Storm's base directory, name)` with the base `.\` (`0x6cca68`, set by
  `0x406870` → `0x4164b0`), then `GetFullPathNameA` and
  `GetFileAttributesA`. So the file is resolved against the **current
  directory**: `.\font\font.gid` became `C:\Diablo II\font\font.gid` with the
  current directory `C:\Diablo II` (lifted, `entry114d.paths.txt`). With the
  scope's bit 1 the base would be the executable's directory and only the
  file name would be appended; nothing in this build sets that bit.
- **The scope** (`0x418b50`, listing):

  ```
  mode = [0x779058]
  scope = (mode & 1) | (mode & 2)
  if [0x70835c] <= 0 and mode == 0: scope |= 1      ; no archive open at all
  ```

  `[0x779058]` is written once, by `0x415f70`, called once, by `0x406870`
  (Storm's initialisation), with the byte at `+0x204` of the game's
  initialisation structure. `0x405450` fills that structure from `D2.ini`
  through a table at `0x705091` (stride 0x5c); entry 47 maps `+0x204` to
  `[FILEIO] DIRECT` (boolean, default 0). `D2.ini` is read from the
  executable's directory (`0x406b60` → `GetModuleFileNameA`).
- **Evidence in the recompiled game** (lifted, offline boots):

  | boot | `0x779058` | archives | lifted `0x5234d0` result |
  |---|---|---|---|
  | **retail archive** (no `D2.ini`, no loose files; keys added to `d2sfx.mpq` & `d2char.mpq`) | 0 | list `0x7ed807c0` | **all three buffers**, each decoding to the planted synthetic string (`0x7e3902a0`, `0x7e390350`, `0x7e3902f8`) |
  | control (loose files, no `D2.ini`) | 0 | list `0x7ed807c0`, 10+ entries | 0, 0, 0; no request for any key file in the path log |
  | direct (loose files + `D2.ini` `[FILEIO] DIRECT=1`) | 1 | same | the three buffers, each decoding to the planted string |

  Pressing **BATTLE.NET** on the menu (offline: "Unable to connect to
  Battle.net") left the mode at 0 and the list unchanged (lifted, third
  boot). Three functions of the logon module call Storm's archive-close
  `0x419a80` — `0x51e6d0`, `0x51ed00` and `0x51fab0` — and in each the
  handle closed is a local that the same function opened with `0x41ba60`
  for a downloaded archive (decompiles); none closes an archive of the
  game's own list.

### 3b. The archives (`d2sfx.mpq` and `d2char.mpq`)

Both archives are MPQ v1 with the header at offset `0` and the encrypted hash
and block tables at the very end of the file:

- `d2sfx.mpq`: 48,928,963 bytes, hash table at `0x2E80733` (8,192 entries),
  block table at `0x2EA0733` (2,329 entries).
- `d2char.mpq`: 263,369,609 bytes, hash table at `0xFAC41B9` (16,384 entries),
  block table at `0xFB041B9` (10,013 entries).

`tools/mpq_write.py` appends the new key block(s) at the start of the old
tables, rewrites the encrypted hash and block tables immediately after them
in their original order, and updates the 32-byte header (table positions,
archive size, block count). Every pre-existing block stays byte-identical at
its original offset. `strip` is the exact byte-identical inverse, verified by
SHA-256 against the pristine archive before writing.

New files are stored with `EXISTS | ENCRYPTED | KEY_ADJUSTED | COMPRESS`
(default `sectored`: an encrypted `(n + 1)`-dword sector offset table followed
by encrypted sectors stored without compression since 72 bytes of cipher output
do not compress — matching the shape of retail `d2sfx.mpq` blocks; `raw`
without `COMPRESS` is also supported). Both `tools/mpq.py` (Python),
`runtime/src/mpq.c` (native C, via `tests/w95/mpq_write_reader.c`), and the
recompiled 1.14d game's Storm lifts (`0x4192f0` / `0x416ad0`) read the added
files identically (`build/bnet/w95-keympq/evidence/real_archives.log` and
`lifted_archive.log`).

Why `(listfile)`, `(attributes)`, and `(signature)` are left untouched:
- `(listfile)`: the game opens files strictly by name through the hash table
  (`0x4155d0`) and never enumerates `(listfile)`.
- `(attributes)`: blocks beyond the recorded attribute count have no CRC
  entry and are not checked by Storm or the game.
- `(signature)`: the game does not verify archive signatures on open.

- **Side effect of `DIRECT=1` (non-retail fallback only):** the boot's path
  log grows from 396 to 1763 lines (50 to 732 `GetFileAttributesA`): Storm
  then probes the disk for every file it opens before it opens an archive. In
  retail archive mode (`DIRECT=0`), no `D2.ini` is present and no extra disk
  probes occur.

## 4. The codec

### 4.1 The table — `0x522bc0(ECX = table, EDX = 20)`

```
srand(0x150b)
n = 0
while n < 19: b = rand() & 0xff ; if b != 0: table[n++] = b
srand(time(0))                  ; reseeds only; no effect on anything below
table[19] = 0
```

`rand` is `0x687461`, `srand` is `0x687454`: the statically linked MSVC
generator, `seed = seed·214013 + 2531011 ; return (seed >> 16) & 0x7fff`,
with the seed kept in the per-thread block (`0x688e0d`) at `+0x14`. It is
game code, not a runtime import, so the recompiled game runs the lifted
generator; the lifted table equals the Python table (lifted). x86:
`0x687461` after seed 1 gives 41, 18467, 6334, 26500.

### 4.2 The state — `0x522c30(ECX = &table, [esp+4] = mode)`

```
srand(0x4fa7) ; R[0..0x70) = (byte)rand() ; srand(time(0))     ; no effect either
S[i] = table[cursor] for 64 bytes, the cursor restarting at 0 on a NUL
    ; with a NUL in slot 19 this repeats the 19 bytes
D = the 20 bytes 0x5241c0 copies out of hash context 0 after hashing S
    ; (the five state words as stored, little-endian)
R[i] ^= D[i % 20] for all 0x70 bytes
for i in 0..2: IDEA schedule i from R[16i .. 16i+16)   ; 0x524780
               hash context i = hash(R[48..112))       ; 0x524280, 0x524200
```

Mode 0 (decode) installs the decryption schedule, mode 1 (encode) the
encryption schedule. Only schedule 0 and context 0 are ever used; x86: all
three schedules and all three contexts equal `cdkey.py` for both modes.

### 4.3 The hash — `0x523af0` is not SHA-1

`0x524280` stores SHA-1's five initial words; `0x524200(idx, block, out)`
copies one 64-byte block into the context at `0x882760 + idx·0x5c`, adds
`0x200` to its bit count, calls `0x523af0` and optionally copies the five
state words out; `0x5241c0(idx, out)` copies the state out; `0x5241a0`
clears the three contexts. The transform uses SHA-1's four round constants
and its three boolean functions over 80 rounds — and differs in three
places (listing; each confirmed by executing the transform on chosen
blocks):

1. the block is loaded as native little-endian dwords (`MOV EAX,[EDI+0x1c]`), no byte swap;
2. the message schedule is `W[i] = W[i-3] ^ W[i-8] ^ W[i-14] ^ W[i-16]` with no rotate;
3. both "rotations" are `(x << n) | (x SAR 32-n)`: an arithmetic shift, so a
   word with its sign bit set gets sign bits shifted in instead of a rotate
   (`SHL EBX,5 / SAR EDI,0x1b / OR`).

`hashlib.sha1` does not give the game's values (x86: the bytes the game
XORs into its key material are not a SHA-1 digest of the same input, and the
transform run on an all-zero block does not give SHA-1's state either), so
`cdkey.hash_compress` transcribes it.

### 4.4 IDEA — `0x524540`, `0x524360`, `0x5243e0`, `0x5242f0`

- `0x524540(in, out, schedule)` is IDEA's round function: eight rounds and
  the output transform on four 16-bit words, multiplication modulo 2¹⁶+1
  with 0 standing for 2¹⁶, in that branch order. x86: equal to
  `cdkey.idea_crypt` on 40 random keys and blocks.
- `0x524360` builds the 52-word encryption schedule from 16 bytes. Its
  recurrence, with `j = i mod 8`, is `t[i] = (t[i-7] << 9) | t[i-14] >> 7`
  for `j = 6`, `t[i] = (t[i-15] << 9) | t[i-14] >> 7` for `j = 7`, else
  `t[i] = (t[i-7] << 9) | t[i-6] >> 7`. Only its first derived word agrees
  with a textbook 25-bit rotation, so `cdkey.idea_encrypt_keys` transcribes
  the recurrence; x86: equal on 40 random keys.
- `0x5243e0` walks that schedule backwards: inverse groups
  (`mulinv`, negate, negate, `mulinv`) at `d[6m..6m+3]` for `m = 0..8`, the
  two untouched words between them at `d[6m+4..6m+5]`, the two negated words
  swapped in the seven inner groups. `0x5242f0` is the multiplicative
  inverse. x86: equal on the keys above, and decoding the x86 encoding of a
  block with the x86 decryption schedule gives the block back.
- `0x524780(idx, mode, key16)` installs schedule `idx`; `0x524760(idx, in, out)`
  runs one 8-byte group with it; `0x524740` clears the three schedules at
  `0x882878`.

### 4.5 The decoder — `0x522e10(ECX = buf, EDX = size, [esp+4] = &table)`, `RET 4`

```
if buf == 0: fatal(0x91) ; if table == 0: fatal(0x92)
0x522c30(table, 0)
if size <= 8 or (size - 8) & 0x3f != 0: return 0
h_state = context 0
for n in 0 .. (size - 8)/64 - 1:
    block = buf[64n .. 64n + 64)
    h = the 20 bytes of h_state before this block is hashed    ; 0x5241c0
    plain = block
    if n & 7 == 0: plain[8i .. 8i+8) = IDEA-dec(block[8i .. 8i+8)) for i in 0..7   ; 0x524760
    block[j] = plain[j] - h[(0x3f - j) % 20] for j in 0..63       ; note 0x3f
    if n & 0xf == 0: h_state = hash(h_state, block)               ; 0x524200
trailer = buf[size - 8 .. size)                                   ; the LAST 8 bytes
0x524740 ; 0x5241a0                                               ; wipe the schedules and contexts
if trailer[4] != 0: return 0                                       ; 0x522fb7: JA to the fail path
if trailer[0..4) != h_state word 0: return 0
return (size - 8) - 64 + trailer[5]
```

The blocks are the first `size - 8` bytes and the header is the last 8
bytes. `0x5232b0` then treats `buf[0]` as the start of the string, which
only works for this order; and `0x523060` writes the same 8 bytes after its
blocks. The brief's description ("a header … then 64-byte blocks") had the
order reversed.

### 4.6 The encoder — `0x523060(ECX = out, EDX = len, [esp+4] = size, [esp+8] = &table)`, `RET 8`

```
if out == 0: fatal(0x105) ; if table == 0: fatal(0x106)
if size != 0x523020(len): fatal(0x108)
0x522c30(table, 1)
for n in 0 .. ceil(len/64) - 1:
    block = out[64n .. 64n + 64), zero-padded beyond len       ; the plaintext is read from `out`
    h = the 20 bytes of h_state before this block is hashed
    if n & 0xf == 0: h_state = hash(h_state, block)
    block[j] = block[j] + h[(0x3f - j) % 20]
    if n & 7 == 0: block[8i .. 8i+8) = IDEA-enc(block[8i .. 8i+8))
    out[64n .. 64n + 64) = block
out[end .. end + 8) = LE32(h_state word 0) | 0x00 | (bytes of the last block) | 0x00 0x00
0x524740 ; 0x5241a0
```

- `0x523020(len)` is a function, not a constant: it ends the process with
  fatal `0xf2` for `len == 0`, rounds `len` up to a multiple of 64 and
  returns that plus 8. So a 16- or 26-character key with its NUL makes a
  72-byte file (x86: `0x523020(17) = 0x523020(64) = 72`).
- **It is the inverse.** x86: `0x523060`'s output equals `cdkey.encode` on
  26 payloads (16- and 26-character keys; strings of 63, 64, 65, 127, 128,
  191, 511, 512, 1087 and 1088 characters, which exercise blocks 0, 8 and
  16); its output decodes under the x86 `0x5232b0` and under
  `cdkey.decode` to the original string. The lifted encoder agrees (lifted).
- It has no caller in `Game.exe`. The retail installer carries encoders of
  its own (`cdkey1encode`, `cdkey2encode` and `EncodeCDKeyConverter` are
  names in `Installer.exe`); that they are this codec is an inference, not
  something shown here.

### 4.7 The validator — `0x5232b0(ECX = buf, EDI = size)`

The size travels in **EDI**, not EDX. Returns 1 and leaves the decoded
string in `buf` on success; returns 0 otherwise.

```
0x522bc0(table, 20)
len = 0x522e10(buf, size, &table)
if len == 0 or len >= size (unsigned): return 0
buf[len] = 0
look for a NUL in the first min(len + 1, 128) bytes of buf
return 1 if one is found, else 0
```

## 5. What is refused and what is not

Executed against the x86 `0x5232b0` unless marked "listing".

| input | result |
|---|---|
| size 0, 1, 7, 8, 9, 63, 65, 71, 73, 100, 128, 136 | 0 |
| a good file cut by 1, 7, 8 or 64 bytes | 0 |
| trailer byte 0 changed | 0 |
| trailer byte 4 = 1 | 0 |
| trailer byte 5 = 0 on a one-block file | 0 |
| one ciphertext byte changed | 0 |
| 128 characters then a NUL (129-byte payload) | 0 |
| 127 characters then a NUL | 1 |
| a payload of one NUL byte (an empty string) | **1** |
| trailer byte 5 = 64 on a one-block file whose payload is 17 bytes | **1**; `buf[64]` is then zeroed |
| a 1096-byte file, 17 blocks, NUL inside the first 128 bytes | 1, whole payload equal |
| the same file decoded after a different `time()` | same result |

So the validator does not require a non-empty string and does not check
that byte 5 of the trailer is at most 64; it requires the decoder's length
to be non-zero and below the file size and a NUL within 128 bytes.

The codec's own argument checks end the process through
`0x408090` / `0x408a60` / `0x681e09` (`exit(-1)`): `0x522e10` 0x91 (buffer
0) and 0x92 (table 0), `0x522c30` 0x4e, `0x523060` 0x105, 0x106 and 0x108,
`0x523020` 0xf2, the loader 0x213 (x86: each code observed; `0x408090`
returns its return address, which the logger prints as the location).

## 6. The keys themselves

- The two key decoders use **distinct** 256-entry character tables (verified
  directly under Unicorn against `Game.exe`):
  - The 16-character decoder (`0x51ddd0` → `0x51dd50`) uses `0x6df238`:
    **24 characters** `246789BCDEFGHJKMNPRTVWXZ` (digits 0–23, **no `'Y'`**).
  - The 26-character decoder (`0x522ae0` → `0x522650`) uses `0x6e0100`:
    **25 characters** `246789BCDEFGHJKMNPRTVWXYZ` (digits 0–24, **includes
    `'Y'`**; tested in `verify_cdkey_x86.py` via `0x522ae0` on synthetic 26-char
    `'Y'` keys).
- The 16-character decoder `0x51ddd0(ECX, EDX, [esp+4] = key, [esp+8] = out)`
  converts each pair of base-24 digits into a byte, a carry out of the byte
  setting a bit of an 8-bit mask (`0x51dd50`), shuffles and re-encodes the
  digits, and accepts only when the low byte of a rolling value over the 16
  resulting hex digits equals the mask. The synthetic 16-character keys of
  the tools satisfy it (x86: 8 keys pass, each fails once a character is
  changed).
- The 26-character decoder `0x51df90` → `0x522ae0` maps each character through
  `0x6e0100` (base-25), splits each digit into two base-5 digits at permuted
  positions among 52 (`0x522650`), accumulates them into four 32-bit words with
  64-bit products (`0x5225e0`), folds nibbles through `0x6dff20` (`0x522980`),
  and permutes bits (`0x5226d0`). Synthetic 26-character keys containing `'Y'`
  execute `0x522ae0` cleanly under Unicorn and decode to non-zero `(product,
  public, secret)`.

## 7. How the slots are used

- `0x51e340(record, token, product)` builds a key record from
  `0x523ab0(product)` through `0x51dfc0`, which picks `0x51ddd0` for a
  16-character string and `0x51df90` for a 26-character one.
- `0x521dc0` (listing) builds SID_AUTH_CHECK: client token, exe version,
  exe hash, one key record (classic) or two (classic and expansion), then
  the exe-information string, then **the slot-1 string copied in plain
  text** with `0x4135d0(dst, [0x882750], room)`; then `0x5239c0`; then the
  packet is sent (`0x51c5c0`, message 0x51).
- With no slot-1 file `0x4135d0` copies nothing: it records Storm error
  `0x57` (`0x41c340` → `SetLastError`) and returns 0, and the packet ends
  after the exe-information string (x86). With no key file at all,
  `0x51dfc0`'s `strlen(NULL)` (`0x413750`) does the same and returns 0 and
  no record is built (x86: `0x413750(0)` returns 0 without a fault); by
  the listing the packet then carries the record area as `0x521dc0` zeroed
  it. Not executed.
- The retail installer has the token `{EnterGameOwnerName}` beside
  `{EnterGameCDKey%dFromCase}`, and the 1.14d patchers contain "The CD keys
  do not match." This identifies slot 1 as the owner name entered at
  installation. What the server does with it is not known here.
- `0x51e0b0` also reads the three slots to size a buffer (decompile only).

## 8. Corrections to earlier notes

| earlier statement | what the code does |
|---|---|
| "a header (checksum, last-block length, pad) then 64-byte blocks" | blocks first, the 8 bytes last (§4.5) |
| "`[4]` the last block's payload length, must be non-zero" | byte 4 must be **0**; byte 5 is the length |
| `block[i] - table[(0x3e - i) % 0x14]` | the index is `(0x3f - j) % 20` |
| `0x5232b0(buf, size)` in ECX, EDX | ECX and **EDI** |
| "read whole … with a size cap of 0x400" | no cap; the 0x400 is overwritten before use |
| "`0x523020()` (a constant)" | a function: round up to 64, add 8 |
| `srand(0x150b)`, MSVC `rand` through "CRT thunks" | the game's own statically linked CRT functions, lifted with the game |
| both decoders use `0x6df238` (24 chars, no `'Y'`) | 16-char decoder (`0x51dd50`) uses `0x6df238` (24 chars, no `'Y'`); 26-char decoder (`0x522650`) uses `0x6e0100` (25 chars, includes `'Y'`) |
| "accepts only a non-empty … string shorter than 0x80" | an empty string is accepted; the rule is a NUL within 128 bytes |

Two identifications that a reader might assume and that execution
contradicts: the hash is not SHA-1 (§4.3), and the IDEA key schedule of
`0x524360` is not the textbook rotation (§4.4).

## 9. Not established

1. Whether the archive list is still non-empty when a **successful** logon
   reaches `0x5234d0`. Offline the list survives pressing BATTLE.NET and
   the loader call, and no code read here closes the game's archives; the
   live moment itself was not observed.
2. The 26-character key decoder (§6).
3. What the server does with the owner string and with a zeroed key record.
4. The live SID_AUTH_CHECK build and send: never executed here.

(Earlier item 1 — how a retail installation makes the loader see the keys —
is now **established**: the retail installer writes them into `d2sfx.mpq` and
`d2char.mpq`, proven end-to-end in the recompiled game with Storm open mode
`0`, no loose files, and no `D2.ini`, §3b.)

## 10. Reproduce

```sh
# the retail x86 under Unicorn (needs a venv with unicorn, see the tool's header)
build/<round>/venv/bin/python tools/bnet/verify_cdkey_x86.py --count 8

# the recompiled game: retail archive mode (no loose files, no D2.ini)
python3 tools/bnet/verify_cdkey_lifted.py

# unit tests (MPQ writer + native C reader + CD-key codec & installer)
python3 -m unittest -v tests/w95/mpq_write_test.py tests/w95/cdkey_test.py
```

The tools are described in `tools/bnet/README.md`.
