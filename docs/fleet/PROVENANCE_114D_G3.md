# PROVENANCE_114D_G3 — independent retail reference pin for the 1.14d Game.exe

Status: **CLOSED**, 2026-10-15 (web-research lane). Closes gap G3 of
[PROVENANCE_114D.md](PROVENANCE_114D.md) §5: the candidate Game.exe is a
corrected reconstruction with no independent retail reference hash. This
lane used network evidence only — no run boots, no writes outside
`docs/fleet/`, `build/w82-run3` untouched, no Blizzard bytes brought into
the tree (downloads hashed in `/tmp/opencode/g3/`, then discarded).

## 1. Local pins matched against (recomputed this run)

| Artifact | SHA-256 | Size | Note |
|---|---|---|---|
| candidate `priv/game/1.14d/Game.exe` | `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf` | 3,618,792 | recomputed via `sha256sum`, == `MANIFEST.txt` row; FileVersion 1.14.3.71; also recomputed MD5 `2b3600c10ee0d6387675a2f6cf0ebed2`, SHA-1 `af0ea93d2a652ceb11ac01ee2e4ae1ef613444c2` |
| stale bookkeeping entry | `f860b412…` (full value lost — `priv/manifest.json` not in git; only the 8-hex prefix survives in outbox notes) | 3,618,792 | corrected-away value, same size; the bookkeeping-risk incident. **No external source cites it** (searched by prefix) — confirms it was local bookkeeping error, not an external value |
| `LODPatch_114d.exe` (pack, external) | `5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d` | 6,343,200 | Blizzard LoD 1.14d BNUpdate patcher; MD5 recomputed `8f8e78966fbfdc67438262464baa1516` |
| `D2Patch_114d.exe` (pack, external) | `eea16f314fc7b806eb797c39774fa7b36a080bda11f85a1bafae68c03e9e07d1` | 10,671,384 | Blizzard classic 1.14d patcher; MD5 recomputed `0819cfe74238b5bd91a800d15fc1e118` (no external hit found for it; not needed for G3) |

Derivation chain already proven (G1): on-disk Game.exe == the
`LODPatch_114d.exe` embedded MPQ full payload minus the 24-byte BNUpdate
prefix, byte-exact — so externally pinning the installer pins the chain
into our Game.exe.

## 2. Evidence table (external references)

Method: web search + direct fetch of archive metadata (archive.org items
carry md5/crc32/sha1 per file), Lutris install scripts (hash-enforced),
Wayback Machine captures of Blizzard's own FTP, and a download + local
re-hash of externally served bytes. Every row records the source URL, the
exact file name + size it claims to describe, the algorithm, and the
comparison against our local value.

| # | Source (URL) | Claimed file / size | Algorithm + hash | vs ours |
|---|---|---|---|---|
| E1 | [ModDB download 110829](https://www.moddb.com/games/diablo-2-lod/downloads/diablo-ii-lord-of-destruction-v114d-patch) — "Diablo II: Lord of Destruction v1.14d Patch", uploader Plokite_Wolf, added 2016-09-15 ("distributed from [Blizzard's] own page"); MD5 shown in the page file-info box (fetched 2026-10-15) | `LODPatch_114d.exe`, 6,343,200 bytes ("6.05mb") | MD5 `8f8e78966fbfdc67438262464baa1516` | **MATCH** — equals our local installer MD5; size exact |
| E2 | [archive.org item `lodpatch-114d`](https://archive.org/details/lodpatch-114d) (mediatype software, uploaded 2025-01-06, curator "checked for malware"), per-file metadata via `archive.org/metadata/lodpatch-114d` | `LODPatch_114d.exe`, 6,343,200 bytes | MD5 `8f8e78966fbfdc67438262464baa1516`, SHA-1 `c2a6f177a08ad1d7890424b1fa03e0a6151c0674`, CRC32 `c6d09ecd` | **MATCH** — MD5 equal to E1 and ours |
| E3 | [Lutris installer script](https://lutris.net/games/install/35860/view) `diablo-ii-lord-of-destruction-battle-chest-4-cd` — `patch114d_sha256` variable, checksum-verified at install time (`require-binaries: sha256sum`); downloads from `http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114d.exe` | `LODPatch_114d.exe` (size unclaimed) | SHA-256 `5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d` | **MATCH** — equals our full local installer SHA-256; also documents the canonical Blizzard FTP origin URL |
| E4 | Blizzard's own FTP bytes: `http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114d.exe` as captured by the [Wayback Machine](http://web.archive.org/web/20170809082810/http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114d.exe), capture 2017-08-09 (first of many; CDX shows the identical warc digest `YKTPC55ARLI5PCIEESY7UA7AUYKRYBTU` across re-captures 2017→2025, i.e. no content drift). Downloaded via `id_` raw URL and re-hashed locally | `LODPatch_114d.exe`, 6,343,200 bytes served | SHA-256 `5ee5b6f09c338324db14ea3ec03a4b8a9b36e4eea249bb12f1fb592558d6434d`, MD5 `8f8e78966fbfdc67438262464baa1516`, SHA-1 `c2a6f177a08ad1d7890424b1fa03e0a6151c0674` | **MATCH, all three algorithms** — Blizzard-origin bytes == our local installer |
| E5 | **Decisive:** [github.com/ChaosMarc/D2VersionChanger](https://github.com/ChaosMarc/D2VersionChanger) — community version-switcher bundling per-version game files extracted from the official patches (v3.2 changelog: "Added support for Patch v1.14d"). Downloaded `VersionChanger/LoD/1.14d/Game.exe` (raw.githubusercontent.com) and re-hashed locally | `LoD/1.14d/Game.exe`, 3,618,792 bytes (git blob size) | SHA-256 `631066c1649c4ea9ffe48bf97e24c00bca1f7a6759c21150f1a79982589adaaf`, MD5 `2b3600c10ee0d6387675a2f6cf0ebed2`, SHA-1 `af0ea93d2a652ceb11ac01ee2e4ae1ef613444c2` | **MATCH, all three algorithms + size** — an independent public copy of the LoD 1.14d Game.exe is byte-identical to our corrected candidate `631066c1…` |
| E6 | Same repo, `VersionChanger/LoD/1.14d/Patch_D2.mpq` (downloaded, re-hashed) | `LoD/1.14d/Patch_D2.mpq`, 2,111,804 bytes | SHA-256 `d632564e13c08dbf493d8d72a22ac41ef29737010c6b98ed2831603bb2445821` | see §5 side observation — equals the locally archived `build/research/diablored/extracted/rom/Patch_D2.mpq` hash recorded in PROVENANCE_114D.md §2 |

Deliberately recorded as **non-evidence**: direct web searches for our
Game.exe hashes by value (`2b3600c1…`, `af0ea93d…`, `631066c1649c4ea9…`)
return nothing — no forum/wiki publishes the hash of the 1.14d Game.exe
as such. The pin in E5 is a byte-copy comparison, which is stronger than
a claimed hash list; the "modding-forum checksum list" avenue simply
does not exist for this file.

## 3. Verdict: **CLOSED**

`631066c1…` is pinned by an independent external source (E5: a public
third-party copy of the retail LoD 1.14d Game.exe, byte-identical at
SHA-256/MD5/SHA-1 and size), and the full retail chain is triple-backed:

1. **Installer authenticity** — our local `LODPatch_114d.exe`
   (`5ee5b6f0…`) equals (a) Blizzard's own FTP-served bytes captured by
   the Wayback Machine in 2017 (E4, content-invariant through 2025), (b)
   Lutris's install-time-enforced SHA-256 (E3), and (c) two further
   independent copies at MD5 level (E1 ModDB 2016, E2 archive.org 2025).
2. **Extraction fidelity** (pre-existing, G1) — on-disk Game.exe ==
   patcher-embedded full payload − 24-byte BNUpdate prefix, byte-exact.
3. **Independent cross-copy** (new, E5) — the same 3,618,792 bytes
   appear in an unrelated community distribution of the 1.14d patch
   output.

Steps 1+2 alone already make our Game.exe retail-derived bytes; step 3
rules out any residual local-extraction error and is precisely the
"independent source pins 631066c1…" condition of the G-table. The stale
`f860b412…` value has no external citation anywhere (searched by
prefix), confirming the bookkeeping-correction story rather than
undermining it. Game.exe 1.14d provenance: **retail, externally
authenticated.**

Convergence note: while this lane ran, a parallel G3 lane closed the
same gap with **disjoint sources** that reach the identical verdict
(git `ff7b85c7`: pvpgn.pro CDN byte-identical `Game.exe` via `cmp`;
Authenticode Blizzard/DigiCert signature verified OK; Hybrid Analysis
indexing the exact SHA-256/MD5/SHA-1 triple; Blizzard's still-live FTP
ETag == ModDB == archive.org MD5). Every hash the two lanes share
(installer MD5 `8f8e7896…`, Game.exe triple) agrees; neither lane knew
of the other's sources during the run. Two independent external chains
pinning the same bytes is stronger than either alone.

## 4. Re-runnable evidence (network, read-only)

```sh
# E4: Blizzard FTP bytes via Wayback (must print 5ee5b6f0…6343200)
curl -sL -o /tmp/lod114d.exe \
  "https://web.archive.org/web/20170809082810id_/http://ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114d.exe"
sha256sum /tmp/lod114d.exe; wc -c < /tmp/lod114d.exe

# E5: independent Game.exe copy (must print 631066c1…3618792)
curl -sL -o /tmp/game114d.exe \
  "https://raw.githubusercontent.com/ChaosMarc/D2VersionChanger/master/VersionChanger/LoD/1.14d/Game.exe"
sha256sum /tmp/game114d.exe; wc -c < /tmp/game114d.exe
cmp /tmp/game114d.exe priv/game/1.14d/Game.exe && echo BYTE-IDENTICAL
```

(E1/E2/E3 are page/metadata fetches: ModDB download 110829 info box;
`archive.org/metadata/lodpatch-114d`; the Lutris YAML above. Wayback CDX
content-digest constancy: `web.archive.org/cdx/search/cdx?url=ftp.blizzard.com/pub/diablo2exp/patches/PC/LODPatch_114d.exe`.)

## 5. Side observation (follow-up proposal, NOT part of this verdict)

E6: D2VersionChanger ships the **same** `Patch_D2.mpq`
(`d632564e…`, 2,111,804 B) in its LoD 1.14a, 1.14b, 1.14c AND 1.14d
trees (all four downloaded and hashed identical) — version-invariant
across the 1.14 line. Its hash equals the file recorded in
PROVENANCE_114D.md §2 as the "1.00-era reference ROM" `Patch_D2.mpq`
(`build/research/diablored/extracted/rom/`, classified there as
"DLL-era (pre-1.14) … NOT 1.14d"). The external evidence says that
classification is wrong in era: the file is the **1.14-line installed
LoD patch layer** (the bundle cannot disambiguate 1.14a vs 1.14d). This
touches only a reference-artifact label, not any boot image (the boot
sandboxes' patch layer stays the 1.14b `81470b76…`); reclassification is
proposed as a separate follow-up and NOT made here.

## 6. What this unblocks

Per the G-table: G3 was the last provenance gap on the patch-data chain
(G1, G2 closed 2026-10-15). With G3 closed, the remaining G-table rows
(G4 Ghidra re-export, G5 1.14d boot profile, G6 1.14d import contracts,
G7 manifest regeneration) are tooling/bookkeeping work, none of them
blocked on authenticity questions.
