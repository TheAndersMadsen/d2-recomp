#!/usr/bin/env python3
"""mac_twin.py -- use Blizzard's macOS 1.14b client as a naming oracle for Game.exe 1.14b.

The Mac Mach-O (priv/game/1.14b/MAC/Diablo II) is the same game version as
priv/game/1.14b/PC/Game.exe, built from the same source by gcc instead of MSVC.
Both binaries keep __FILE__/__LINE__ arguments at Fog assert/alloc/error call
sites. This tool:

  1. exports a per-instruction operand/reference listing of each binary from
     Ghidra (this file doubles as the Ghidra post-script: `ghidra-export`);
  2. derives per-function features (strings, call-site (file, line) tuples,
     immediates, callees, imports) -- `features`;
  3. attributes functions to source files directly, matches Mac <-> Windows
     functions and propagates to a fixed point -- `match`;
  4. writes build/mac_twin/win114b_attrib.json + coverage report -- `report`.

Everything it writes goes under build/mac_twin/ (gitignored): addresses,
names, source-file paths and counts only; no code bytes or disassembly are
persisted outside build/.

Usage (see docs/reversing/MAC_TWIN.md):

  # Ghidra exports (headless, PyGhidra); this file is the post-script
  tools/ghidra/run_headless.sh -k mac114b "priv/game/1.14b/MAC/Diablo II" \\
      tools/recomp/mac_twin.py ghidra-export build/mac_twin/mac_insns.jsonl
  MAXMEM=16G tools/ghidra/run_headless.sh -k mactwin_win114b \\
      priv/game/1.14b/PC/Game.exe tools/recomp/mac_twin.py ghidra-export \\
      build/mac_twin/win_insns.jsonl build/ghidra/game114b_meta.json
  # analysis (plain python3, stdlib only)
  python3 tools/recomp/mac_twin.py all        # features + match + report
  python3 tools/recomp/mac_twin.py selftest   # anchor checks, exit 1 on failure
"""

import json
import os
import re
import struct
import sys
from collections import Counter, defaultdict

# --------------------------------------------------------------------------
# Ghidra side (runs under PyGhidra; `currentProgram` is injected as a global)
# --------------------------------------------------------------------------


def ghidra_export(out_path, seed_meta=None):  # pragma: no cover - Ghidra only
    prog = currentProgram  # noqa: F821
    fm = prog.getFunctionManager()
    listing = prog.getListing()
    af = prog.getAddressFactory().getDefaultAddressSpace()

    if seed_meta:
        # Reproduce the canonical (relocation-seeded) function set so the
        # Windows features line up with build/ghidra/game114b_* exactly.
        meta = json.load(open(seed_meta))
        made = 0
        for f in meta["functions"]:
            a = af.getAddress(f["entry"])
            if fm.getFunctionAt(a) is not None:
                continue
            if listing.getInstructionAt(a) is None:
                disassemble(a)  # noqa: F821
            if createFunction(a, None) is not None:  # noqa: F821
                made += 1
        analyzeChanges(prog)  # noqa: F821
        print("mac_twin: seeded %d functions from %s" % (made, seed_meta))

    n = 0
    with open(out_path, "w") as fh:
        for f in fm.getFunctions(True):
            rec = {
                "e": f.getEntryPoint().getOffset(),
                "n": f.getName(),
                "thunk": bool(f.isThunk()),
            }
            if f.isThunk():
                t = f.getThunkedFunction(True)
                if t is not None:
                    rec["to"] = t.getName()
                    rec["ext"] = bool(t.isExternal())
                    if t.isExternal():
                        loc = t.getExternalLocation()
                        rec["lib"] = str(loc.getLibraryName()) if loc else None
            ins = []
            for i in listing.getInstructions(f.getBody(), True):
                ops = [i.getDefaultOperandRepresentation(k)
                       for k in range(i.getNumOperands())]
                refs = []
                for r in i.getReferencesFrom():
                    to = r.getToAddress()
                    if to.isMemoryAddress():
                        refs.append(to.getOffset())
                ins.append([i.getAddress().getOffset(), str(i.getMnemonicString()),
                            ops, refs])
            rec["i"] = ins
            fh.write(json.dumps(rec, separators=(",", ":")) + "\n")
            n += 1
    print("mac_twin: ghidra-export wrote %d functions to %s" % (n, out_path))


def _ghidra_main():  # pragma: no cover - Ghidra only
    args = list(getScriptArgs())  # noqa: F821
    if not args or args[0] != "ghidra-export":
        raise SystemExit("mac_twin (ghidra): expected 'ghidra-export OUT [SEED_META]'")
    ghidra_export(args[1], args[2] if len(args) > 2 else None)


# --------------------------------------------------------------------------
# Plain-Python side: binary images, features, matching, report
# --------------------------------------------------------------------------

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "build", "mac_twin")
MAC_BIN = os.path.join(ROOT, "priv", "game", "1.14b", "MAC", "Diablo II")
WIN_BIN = os.path.join(ROOT, "priv", "game", "1.14b", "PC", "Game.exe")
WIN_META = os.path.join(ROOT, "build", "ghidra", "game114b_meta.json")


class Image:
    """Flat VA -> bytes view over a PE or i386 Mach-O file (read-only)."""

    def __init__(self, path):
        self.data = open(path, "rb").read()
        self.segs = []  # (va, size, fileoff, filesize, name, exec)
        if self.data[:2] == b"MZ":
            self._pe()
        elif struct.unpack_from("<I", self.data, 0)[0] == 0xFEEDFACE:
            self._macho()
        else:
            raise ValueError("unknown binary format: %s" % path)

    def _pe(self):
        d = self.data
        pe = struct.unpack_from("<I", d, 0x3C)[0]
        ns = struct.unpack_from("<H", d, pe + 6)[0]
        osz = struct.unpack_from("<H", d, pe + 20)[0]
        base = struct.unpack_from("<I", d, pe + 24 + 28)[0]
        for i in range(ns):
            o = pe + 24 + osz + 40 * i
            name = d[o:o + 8].rstrip(b"\0").decode("latin-1")
            vs, va, rs, ro, = struct.unpack_from("<IIII", d, o + 8)
            ch = struct.unpack_from("<I", d, o + 36)[0]
            self.segs.append((base + va, max(vs, rs), ro, rs, name, bool(ch & 0x20000000)))

    def _macho(self):
        d = self.data
        ncmds = struct.unpack_from("<I", d, 16)[0]
        off = 28
        for _ in range(ncmds):
            cmd, sz = struct.unpack_from("<II", d, off)
            if cmd == 1:  # LC_SEGMENT
                nsect = struct.unpack_from("<I", d, off + 48)[0]
                for j in range(nsect):
                    so = off + 56 + 68 * j
                    sn = d[so:so + 16].rstrip(b"\0").decode("latin-1")
                    a, s, fo = struct.unpack_from("<III", d, so + 32)
                    fl = struct.unpack_from("<I", d, so + 64)[0]
                    ftype = fl & 0xFF
                    fsz = 0 if ftype in (1, 0xC) else s  # zerofill / gb_zerofill
                    self.segs.append((a, s, fo, fsz, sn, bool(fl & 0x80000400)))
            off += sz

    def seg(self, va):
        for s in self.segs:
            if s[0] <= va < s[0] + s[1]:
                return s
        return None

    def read(self, va, n):
        s = self.seg(va)
        if s is None or va - s[0] + n > s[3]:
            return None
        o = s[2] + va - s[0]
        return self.data[o:o + n]

    def strings(self, minlen=4):
        """{va: str} for NUL-terminated printable runs in non-exec sections."""
        out = {}
        pat = re.compile(rb"[\t\n\r\x20-\x7e]{%d,}\x00" % minlen)
        for va, _sz, fo, fsz, name, ex in self.segs:
            if ex or fsz == 0 or name in (".reloc", ".rsrc", "__la_symbol_ptr",
                                          "__nl_symbol_ptr", "__eh_frame",
                                          "__unwind_info", "__gcc_except_tab"):
                continue
            blob = self.data[fo:fo + fsz]
            for m in pat.finditer(blob):
                out[va + m.start()] = m.group()[:-1].decode("latin-1")
        return out


SRC_RE = re.compile(r"\.(cpp|c|h|hpp|inl)$", re.I)
REGS = {}
for _r, _subs in (("EAX", "AX AL AH"), ("EBX", "BX BL BH"), ("ECX", "CX CL CH"),
                  ("EDX", "DX DL DH"), ("ESI", "SI"), ("EDI", "DI"), ("EBP", "BP")):
    REGS[_r] = _r
    for _s in _subs.split():
        REGS[_s] = _r
NOWRITE = {"CMP", "TEST", "PUSH", "CALL", "JMP", "RET", "NOP", "BT", "UCOMISS",
           "UCOMISD", "COMISS", "COMISD", "FCOMP", "FCOM", "FSTP", "FST", "FISTP"}
IMM_RE = re.compile(r"^-?0x[0-9a-f]+$")
ESP_SLOT_RE = re.compile(r"^dword ptr \[ESP(?: \+ (0x[0-9a-f]+))?\]$")
MEM_SIZE_RE = re.compile(r"^(dword|qword|float|double) ptr \[")


def canon_src(path):
    """Normalise a __FILE__ string to 'module/sub/file.cpp' (lower case)."""
    p = path.replace("\\", "/").lower()
    p = re.sub(r"^.*?/diablo2/source/", "", p)
    p = re.sub(r"^.*?diabloall/\.\./", "", p)
    p = re.sub(r"^.*?3rdparty/", "3rdparty/", p)
    p = re.sub(r"^(\.\./)+", "", p)
    p = re.sub(r"^\./", "", p)
    p = p.replace("storm mac/", "")
    return p


def module_of(canon):
    head = canon.split("/")[0]
    if canon.startswith("3rdparty/storm") or head in ("stormmac", "storm"):
        return "Storm"
    known = {"d2game": "D2Game", "d2common": "D2Common", "d2client": "D2Client",
             "d2win": "D2Win", "d2gfx": "D2Gfx", "d2cmp": "D2CMP", "fog": "Fog",
             "d2net": "D2Net", "d2lang": "D2Lang", "d2sound": "D2Sound",
             "d2launch": "D2Launch", "d2mcpclient": "D2MCPClient",
             "d2multi": "D2Multi", "d2bnclient": "D2BNClient", "d2hell": "D2Hell",
             "d2opengl": "D2OpenGL", "macspecific": "MacSpecific", "srp": "SRP",
             "d2direct3d": "D2Direct3D", "d2glide": "D2Glide", "d2ddraw": "D2DDraw",
             "d2gdi": "D2Gdi", "bnclient": "BnClient", "d2debugger": "D2Debugger"}
    return known.get(head, "?" if "/" not in canon else head)


def float_key(raw):
    if raw is None:
        return None
    if len(raw) == 4:
        v = struct.unpack("<f", raw)[0]
    else:
        v = struct.unpack("<d", raw)[0]
    if v != v or v in (float("inf"), float("-inf")):
        return None
    try:
        v = struct.unpack("<f", struct.pack("<f", v))[0]
    except OverflowError:
        pass
    return "%.6g" % v


def extract_features(insns_path, img, side):
    """Per-function features from a ghidra-export JSONL."""
    strings = img.strings()
    lo = min(s[0] for s in img.segs)
    hi = max(s[0] + s[1] for s in img.segs)
    funcs = {}
    thunks = {}
    with open(insns_path) as fh:
        for line in fh:
            r = json.loads(line)
            if r["thunk"]:
                thunks[r["e"]] = {"to": r.get("to"), "ext": r.get("ext", False),
                                  "lib": r.get("lib")}
            funcs[r["e"]] = r
    feats = {}
    for e, r in funcs.items():
        regs = {}
        ldregs = {}  # reg -> absolute address it was loaded from
        slots = {}
        pushes = []
        calls = []       # (callee, args{key: int})
        strs = set()
        imms = Counter()
        flts = set()
        n = 0
        for addr, mn, ops, refs in r["i"]:
            n += 1
            # data refs -> strings / float constants
            for t in refs:
                if t in strings:
                    strs.add(strings[t])
                elif mn.startswith(("F", "MOVS", "CVT", "ADDS", "SUBS", "MULS",
                                    "DIVS", "COMIS", "UCOMIS", "MAXS", "MINS")) \
                        and ops and any(MEM_SIZE_RE.match(o) for o in ops):
                    s = img.seg(t)
                    if s and not s[5]:
                        wide = any(o.startswith(("qword", "double")) for o in ops)
                        flts.add(float_key(img.read(t, 8 if wide else 4)))
            for o in ops:
                if IMM_RE.match(o):
                    v = int(o, 16) & 0xFFFFFFFF
                    if v >= 0x100 and not (lo <= v < hi) and v < 0xFFFFFF00:
                        imms[v] += 1
            if mn == "CALL":
                tgt = refs[0] if refs else None
                if tgt is None and ops and ops[0] in REGS:
                    tgt = ldregs.get(REGS[ops[0]])
                args = dict(slots)
                for k, v in enumerate(reversed(pushes)):
                    args.setdefault(k, v)
                for rn in ("ECX", "EDX"):
                    if rn in regs:
                        args[rn] = regs[rn]
                calls.append((tgt, args))
                slots = {}
                pushes = []
                for rn in ("EAX", "ECX", "EDX"):
                    regs.pop(rn, None)
                continue
            if mn == "PUSH" and ops:
                o = ops[0]
                if IMM_RE.match(o):
                    pushes.append(refs[0] if refs else int(o, 16) & 0xFFFFFFFF)
                elif o in REGS:
                    pushes.append(regs.get(REGS[o]))
                else:
                    pushes.append(refs[0] if refs else None)
                continue
            if mn == "MOV" and len(ops) == 2:
                m = ESP_SLOT_RE.match(ops[0])
                if m:
                    k = int(m.group(1), 16) // 4 if m.group(1) else 0
                    src = ops[1]
                    if refs:
                        slots[k] = refs[0]
                    elif IMM_RE.match(src):
                        slots[k] = int(src, 16) & 0xFFFFFFFF
                    elif src in REGS:
                        slots[k] = regs.get(REGS[src])
                    continue
            if mn in ("MOV", "LEA") and len(ops) == 2 and ops[0] in REGS:
                dst = REGS[ops[0]]
                ldregs.pop(dst, None)
                if mn == "MOV" and refs and "ptr [" in ops[1]:
                    ldregs[dst] = refs[0]
                if refs and (mn == "LEA" or IMM_RE.match(ops[1])):
                    regs[dst] = refs[0]
                elif IMM_RE.match(ops[1]) and ops[0] == dst:
                    regs[dst] = int(ops[1], 16) & 0xFFFFFFFF
                elif ops[1] in REGS and ops[0] == dst and REGS[ops[1]] in regs:
                    regs[dst] = regs[REGS[ops[1]]]
                else:
                    regs.pop(dst, None)
                continue
            if mn == "XOR" and len(ops) == 2 and ops[0] == ops[1] and ops[0] in REGS:
                regs[REGS[ops[0]]] = 0
                continue
            if ops and ops[0] in REGS and mn not in NOWRITE:
                regs.pop(REGS[ops[0]], None)
        feats[e] = {"name": r["n"], "n": n, "calls": calls, "strs": strs,
                    "imms": imms, "flts": {f for f in flts if f}}
    return feats, thunks, strings


def find_reporters(feats, strings):
    """Callees that receive a __FILE__ string argument, with the arg slot
    that carries __LINE__ (the slot whose int values vary the most)."""
    per = defaultdict(lambda: defaultdict(set))
    sites = Counter()
    for e, f in feats.items():
        for tgt, args in f["calls"]:
            fk = [k for k, v in args.items() if v in strings and SRC_RE.search(strings[v])]
            if not fk:
                continue
            sites[tgt] += 1
            for k, v in args.items():
                if k in fk or v is None or v in strings:
                    continue
                per[tgt][(fk[0], k)].add(v)
    rep = {}
    for tgt, n in sites.items():
        best = None
        for (fk, k), vals in per[tgt].items():
            small = [v for v in vals if 0 < v < 30000]
            if best is None or len(small) > best[0]:
                best = (len(small), k)
        rep[tgt] = {"sites": n, "line_slot": best[1] if best and best[0] > 1 else None}
    return rep


def direct_srcrefs(feats, strings, reporters):
    """{func: [(canon_file, line|None, raw_path)]} from call-site args, plus
    plain references to __FILE__ strings that are not call arguments."""
    out = defaultdict(list)
    for e, f in feats.items():
        seen_files = set()
        for tgt, args in f["calls"]:
            ls = reporters.get(tgt, {}).get("line_slot")
            for k, v in args.items():
                if v in strings and SRC_RE.search(strings[v]):
                    line = args.get(ls) if ls is not None else None
                    if line is not None and not (0 < line < 30000):
                        line = None
                    out[e].append((canon_src(strings[v]), line, strings[v]))
                    seen_files.add(strings[v])
        for s in f["strs"]:
            if SRC_RE.search(s) and s not in seen_files:
                out[e].append((canon_src(s), None, s))
    return out


LIB_NAME_RE = re.compile(r"^(_|`|@|\?|FID_conflict)")


class Side:
    """One binary: features, direct (file, line) anchors, call graph, order."""

    def __init__(self, name, binpath, insns_path):
        self.name = name
        self.img = Image(binpath)
        self.feats, self.thunks, self.strings = extract_features(insns_path, self.img, name)
        self.reporters = find_reporters(self.feats, self.strings)
        self.src = direct_srcrefs(self.feats, self.strings, self.reporters)
        self.order = sorted(e for e in self.feats if e not in self.thunks)
        self.pos = {e: i for i, e in enumerate(self.order)}
        # Statically linked runtime-library functions (Ghidra Function-ID names
        # such as _memset, __cinit, FID_conflict:...).  They are the analogue of
        # Mac libSystem imports, so they are neither match candidates nor
        # call-graph nodes.
        self.lib = {e for e in self.order if LIB_NAME_RE.match(self.feats[e]["name"])}
        self.callees = {}
        self.callers = defaultdict(set)
        self.ext_calls = defaultdict(Counter)
        for e in self.order:
            seq = []
            for t, _a in self.feats[e]["calls"]:
                if t in self.lib:
                    self.ext_calls[e][self.feats[t]["name"]] += 1
                elif t in self.pos and t != e and t not in seq:
                    seq.append(t)
                    self.callers[t].add(e)
                elif t in self.thunks:
                    self.ext_calls[e][self.thunks[t].get("to")] += 1
            self.callees[e] = seq
        # primary raw __FILE__ per function: most frequent .cpp, else header
        self.raw_file = {}
        for e, refs in self.src.items():
            c = Counter(r[2] for r in refs if not r[0].endswith((".h", ".hpp", ".inl")))
            if not c:
                continue
            self.raw_file[e] = c.most_common(1)[0][0]

    def fl_keys(self):
        ix = defaultdict(set)
        for e, refs in self.src.items():
            for c, line, _raw in refs:
                if line:
                    ix[("fl", c.rsplit("/", 1)[-1], line)].add(e)
        return ix


def resolve_windows_paths(win, mac, key_pairs):
    """Map each Windows __FILE__ string to a Mac full path (module-qualified).

    Candidates are Mac paths whose trailing path components equal the
    Windows relative path; ties are broken by (file, line)-anchored pairs.
    Returns {raw_win_path: (canon_full_path, how)}."""
    mac_paths = sorted({r[0] for refs in mac.src.values() for r in refs})
    votes = defaultdict(Counter)
    for w, m in key_pairs:
        if w in win.raw_file and m in mac.raw_file:
            votes[win.raw_file[w]][canon_src(mac.raw_file[m])] += 1
    out = {}
    raws = {r[2] for refs in win.src.values() for r in refs}
    for raw in sorted(raws):
        wc = canon_src(raw)
        comps = wc.split("/")
        def common(mc):
            n = 0
            for a, b in zip(reversed(mc.split("/")), reversed(comps)):
                if a != b:
                    break
                n += 1
            return n
        best_n = max([common(mc) for mc in mac_paths] + [0])
        cands = [mc for mc in mac_paths if best_n and common(mc) == best_n]
        how = "suffix" if best_n == len(comps) else "suffix%d/%d" % (best_n, len(comps))
        v = votes.get(raw, Counter())
        if best_n and best_n < len(comps) and not any(v[c] for c in cands):
            # only a partial path agrees (e.g. .\UI\chat.cpp vs Chat/Chat.cpp):
            # leave it to the neighbouring-module pass
            out[raw] = (None, "ambiguous-partial:" + "|".join(cands))
        elif len(cands) == 1:
            out[raw] = (cands[0], how)
        elif cands:
            # MSVC pools identical __FILE__ strings across modules (one
            # ".\UNIT\PlayerList.cpp" serves D2Client and D2Game), so a
            # multi-candidate path is resolved per function in run()
            out[raw] = (None, "ambiguous:" + "|".join(cands))
        else:
            out[raw] = win_only_path(raw)
    return out


# Windows-only translation units (no Mac counterpart).  Render-driver files
# carry their backend in the file-name prefix (D2Gfx mode table: 1 GDI,
# 3 DDRAW, 4 GLIDE, 6 DIRECT3D; see docs/research/prior-art/render-wrappers.md).
WIN_ONLY_MODULE = (
    (re.compile(r"^src/d3d"), "D2Direct3D"),
    (re.compile(r"^src/dd"), "D2DDraw"),
    (re.compile(r"^src/gdi"), "D2Gdi"),
    (re.compile(r"^src/gl"), "D2Glide"),
)


def win_only_path(raw):
    c = canon_src(raw)
    for rx, mod in WIN_ONLY_MODULE:
        if rx.search(c):
            return "%s/%s" % (mod.lower(), c), "windows-only:prefix-rule"
    return None, "windows-only"


FEATURE_W = {"fl": 10.0, "s": 6.0, "i": 3.0, "f": 2.0}
MAX_DF = 4


def _feature_index(side, use_fl=True):
    ix = defaultdict(set)
    if use_fl:
        for k, fs in side.fl_keys().items():
            ix[k] |= fs
    for e in side.order:
        if e in side.lib:
            continue
        f = side.feats[e]
        for s in f["strs"]:
            if not SRC_RE.search(s) and len(s) >= 5:
                ix[("s", s)].add(e)
        for v in f["imms"]:
            if v >= 0x400:
                ix[("i", v)].add(e)
        for v in f["flts"]:
            if v not in ("0", "1", "-1", "0.5", "2", "10", "100"):
                ix[("f", v)].add(e)
    return ix


def _size_ok(win, mac, w, m):
    a, b = win.feats[w]["n"], mac.feats[m]["n"]
    r = (a + 4.0) / (b + 4.0)
    if r < 0.2 or r > 5.0:
        return -4.0
    if 0.55 < r < 1.8:
        return 1.0
    return 0.0


def match(win, mac, wfile=None, mfile=None, use_fl=True, log=None):
    """Iterative Mac<->Windows matching.  Returns {w: (m, conf, score, evidence)}.

    Round 0 scores candidate pairs by shared rare features (IDF-like:
    weight / max document frequency); later rounds add call-graph evidence
    from already-matched neighbours.  A pair is accepted only when it is the
    mutual best for both functions, clears a threshold and a margin over the
    runner-up; file attributions (when given) veto cross-file pairs."""
    wfile = wfile or {}
    mfile = mfile or {}
    iw, im = _feature_index(win, use_fl), _feature_index(mac, use_fl)
    feat_score = defaultdict(float)
    feat_ev = defaultdict(list)
    for k, ws in iw.items():
        ms = im.get(k)
        if not ms or len(ws) > MAX_DF or len(ms) > MAX_DF:
            continue
        wt = FEATURE_W[k[0]] / max(len(ws), len(ms))
        if k[0] == "i" and k[1] < 0x10000:
            wt *= 0.5
        for w in ws:
            for m in ms:
                feat_score[(w, m)] += wt
                if len(feat_ev[(w, m)]) < 6:
                    feat_ev[(w, m)].append(_ev(k))
    matched = {}
    rmatched = {}

    def compatible(w, m):
        a, b = wfile.get(w), mfile.get(m)
        if a and b:
            return 2.0 if a == b else None
        return 0.0

    rnd = 0
    while True:
        cand = defaultdict(float)
        ev = defaultdict(list)
        for (w, m), sc in feat_score.items():
            if w in matched or m in rmatched:
                continue
            cand[(w, m)] += sc
            ev[(w, m)] = list(feat_ev[(w, m)])
        if rnd > 0:
            for w0, (m0, _c, _s, _e) in list(matched.items()):
                for rel, gw, gm in (("callee", win.callees[w0], mac.callees[m0]),
                                    ("caller", win.callers[w0], mac.callers[m0])):
                    uw = [x for x in gw if x not in matched]
                    um = [x for x in gm if x not in rmatched]
                    if not uw or not um or len(uw) > 12 or len(um) > 12:
                        continue
                    sole = len(uw) == 1 and len(um) == 1
                    for x in uw:
                        for y in um:
                            cand[(x, y)] += 3.0 if sole else 1.5
                            if len(ev[(x, y)]) < 8:
                                ev[(x, y)].append("%s-of:%#x/%#x" % (rel, w0, m0))
        best_w = {}
        best_m = {}
        for (w, m), sc in cand.items():
            c = compatible(w, m)
            if c is None:
                continue
            sc = sc + c + _size_ok(win, mac, w, m)
            cand[(w, m)] = sc
            for d, key, other in ((best_w, w, m), (best_m, m, w)):
                b = d.get(key)
                if b is None:
                    d[key] = [sc, other, -1e9]
                elif sc > b[0]:
                    d[key] = [sc, other, b[0]]
                elif sc > b[2]:
                    b[2] = sc
        new = 0
        thr = 6.0 if rnd == 0 else 4.5
        for w, (sc, m, second) in best_w.items():
            bm = best_m.get(m)
            if bm is None or bm[1] != w or sc < thr:
                continue
            if sc - max(second, bm[2]) < 2.0:
                continue
            fs = feat_score.get((w, m), 0.0)
            has_fl = any(e.startswith("fl:") for e in feat_ev.get((w, m), []))
            conf = "high" if (has_fl or fs >= 12) else ("medium" if fs >= 6 else "low")
            matched[w] = (m, conf, round(sc, 2), ev[(w, m)])
            rmatched[m] = w
            new += 1
        if log:
            log("match round %d: +%d (total %d)" % (rnd, new, len(matched)))
        rnd += 1
        if new == 0 and rnd > 1:
            break
    return matched


def _ev(k):
    if k[0] == "fl":
        return "fl:%s:%d" % (k[1], k[2])
    if k[0] == "s":
        return "str:%r" % (k[1][:40],)
    if k[0] == "i":
        return "imm:%#x" % k[1]
    return "flt:%s" % k[1]


def fill_runs(order, known):
    """Gap-fill: functions between two same-file anchors (no other file in
    between) inherit that file.  Returns {func: file} for filled entries."""
    out = {}
    last_i, last_f = None, None
    for i, e in enumerate(order):
        f = known.get(e)
        if f is None:
            continue
        if last_f == f and last_i is not None and i - last_i > 1:
            for j in range(last_i + 1, i):
                out[order[j]] = f
        last_i, last_f = i, f
    return out


def _neighbour_module(order, i, files):
    """Module shared by the nearest attributed functions before and after."""
    def scan(step):
        j = i + step
        while 0 <= j < len(order):
            f = files.get(order[j])
            if f:
                return module_of(f)
            j += step
        return None
    a, b = scan(-1), scan(1)
    return a if a == b else None


def module_fill(order, files):
    """Module-only attribution: an unattributed run whose nearest attributed
    neighbours on both sides are in the same module gets that module."""
    out = {}
    last_i, last_m = None, None
    for i, e in enumerate(order):
        f = files.get(e)
        if f is None:
            continue
        m = module_of(f)
        if last_m == m and last_i is not None and i - last_i > 1:
            for j in range(last_i + 1, i):
                out[order[j]] = m
        last_i, last_m = i, m
    return out


GFX_MODE_MODULE = {1: "D2Gdi", 3: "D2DDraw", 4: "D2Glide", 5: "D2OpenGL", 6: "D2Direct3D"}


def gfx_seeds(win):
    """Module seeds from the D2Gfx driver interface (no __FILE__ on either
    side for D2Gfx itself): functions that call through the current driver
    table pointer are the D2Gfx front end; entries of each per-mode table
    belong to that backend module."""
    seeds = {}
    for e, ins in _load_insns(os.path.join(OUT, "win_insns.jsonl")).items():
        if slot_calls(ins, {WIN_GFX_TABLE_PTR}):
            seeds[e] = "D2Gfx"
    funcs = set(win.feats)
    for mode in range(8):
        t = struct.unpack("<I", win.img.read(WIN_GFX_SELECTOR + 4 * mode, 4))[0]
        if not t:
            continue
        for k in range(_fn_table(win.img, t, funcs)):
            p = struct.unpack("<I", win.img.read(t + 4 * k, 4))[0]
            seeds.setdefault(p, GFX_MODE_MODULE.get(mode, "D2Gfx?"))
    return seeds


def run(log=print):
    win = Side("win", WIN_BIN, os.path.join(OUT, "win_insns.jsonl"))
    mac = Side("mac", MAC_BIN, os.path.join(OUT, "mac_insns.jsonl"))
    log("loaded: win %d funcs (%d with __FILE__ refs), mac %d funcs (%d with __FILE__ refs)"
        % (len(win.order), len(win.src), len(mac.order), len(mac.src)))

    # hold-out precision: match with no (file,line) keys and no file vetoes,
    # then compare against both sides' own __FILE__ evidence
    hold = match(win, mac, use_fl=False)
    ho = Counter()
    for w, (m, conf, _s, _e) in hold.items():
        a, b = win.raw_file.get(w), mac.raw_file.get(m)
        if a and b:
            same = canon_src(a).rsplit("/", 1)[-1] == canon_src(b).rsplit("/", 1)[-1]
            ho[(conf, same)] += 1
    log("hold-out (no fl keys, no file veto): %d matches; with both-side __FILE__: %s"
        % (len(hold), dict(sorted(("%s/%s" % (c, "agree" if ok else "DISAGREE"), n)
                                  for (c, ok), n in ho.items()))))

    kw, km = win.fl_keys(), mac.fl_keys()
    shared = [k for k in kw if k in km]
    key_pairs = [(next(iter(kw[k])), next(iter(km[k]))) for k in shared
                 if len(kw[k]) == 1 and len(km[k]) == 1]
    log("(file,line) keys: win %d, mac %d, shared %d, unique-both %d -> %d distinct pairs"
        % (len(kw), len(km), len(shared), len(key_pairs), len(set(key_pairs))))
    paths = resolve_windows_paths(win, mac, key_pairs)
    wdir = {w: paths[r][0] for w, r in win.raw_file.items() if paths[r][0]}
    mdir = {m: canon_src(r) for m, r in mac.raw_file.items()}
    amb = {raw: how.split(":", 1)[1].split("|") for raw, (full, how) in paths.items()
           if full is None and how.startswith("ambiguous")}
    per_fn = Counter()

    def resolve_per_function(w, cand_file, why):
        raw = win.raw_file.get(w)
        if raw in amb and w not in wdir and cand_file in amb[raw]:
            wdir[w] = cand_file
            per_fn[(raw, cand_file, why)] += 1

    for w, m in key_pairs:
        resolve_per_function(w, mdir.get(m), "fl-key")
    wfile, mfile = dict(wdir), dict(mdir)
    for it in range(8):
        matches = match(win, mac, wfile, mfile)
        for w, (m, _c, _s, _e) in matches.items():
            resolve_per_function(w, mfile.get(m), "mac-twin")
        wfile.update({w: f for w, f in wdir.items()})
        mknown = dict(mdir)
        for w, (m, _c, _s, _e) in matches.items():
            if w in wdir and m not in mknown:
                mknown[m] = wdir[w]
        mall = {**fill_runs(mac.order, mknown), **mknown}
        wknown = dict(wdir)
        for w, (m, _c, _s, _e) in matches.items():
            if w not in wknown and m in mall:
                wknown[w] = mall[m]
        wall = {**fill_runs(win.order, wknown), **wknown}
        log("outer iter %d: matches %d, win files %d, mac files %d"
            % (it, len(matches), len(wall), len(mall)))
        if wall == wfile and mall == mfile:
            break
        wfile, mfile = wall, mall

    # remaining multi-candidate uses: the candidate in the neighbouring module
    for w, raw in win.raw_file.items():
        if raw in amb and w not in wdir:
            mod = _neighbour_module(win.order, win.pos[w], wfile)
            c = [x for x in amb[raw] if module_of(x) == mod]
            if not c and mod and paths[raw][1].startswith("ambiguous-partial"):
                c = ["%s/%s" % (mod.lower(), canon_src(raw))]
                amb[raw].append(c[0])
            if len(c) == 1:
                resolve_per_function(w, c[0], "neighbour-module")
                wfile[w] = c[0]
    for raw in amb:
        got = Counter(f for (r, f, _why), n in per_fn.items() if r == raw for _ in range(n))
        if got:
            paths[raw] = (None, paths[raw][1] + " -> per-function " + ", ".join(
                "%s x%d" % kv for kv in sorted(got.items())))
    # Windows-only paths: module from the neighbouring attributed functions
    for raw, (full, how) in list(paths.items()):
        if full or raw in amb:
            continue
        mods = Counter(_neighbour_module(win.order, win.pos[w], wfile)
                       for w, r in win.raw_file.items() if r == raw)
        mods.pop(None, None)
        if mods and mods.most_common(1)[0][1] * 3 >= 2 * sum(mods.values()):
            mod = mods.most_common(1)[0][0]
            comps = canon_src(raw).split("/")
            full = None
            if how.startswith("ambiguous"):
                full = next((c for c in how.split(":", 1)[1].split("|")
                             if module_of(c) == mod), None)
            full = full or "%s/%s" % (mod.lower(), "/".join(comps))
            if full:
                paths[raw] = (full, how + "+neighbour-module")
                for w, r in win.raw_file.items():
                    if r == raw:
                        wdir[w] = full
                        wfile[w] = full
    wfill = fill_runs(win.order, {w: f for w, f in wfile.items()})
    for w, f in wfill.items():
        wfile.setdefault(w, f)
    seeds = gfx_seeds(win)
    seed_conflicts = sorted("%#x" % w for w, mod in seeds.items()
                            if w in wfile and module_of(wfile[w]) != mod)
    log("D2Gfx interface module seeds: %d (%s); conflicts with file attribution: %d %s"
        % (len(seeds), dict(Counter(seeds.values()).most_common()), len(seed_conflicts),
           seed_conflicts[:8]))
    seeded = dict(wfile)
    for w, mod in seeds.items():
        seeded.setdefault(w, mod.lower() + "/?")
    wmod = module_fill(win.order, seeded)
    for w, mod in seeds.items():
        if w not in wfile:
            wmod[w] = mod

    # per-function records
    how_w = {}
    for w in win.order:
        if w in wdir:
            how_w[w] = "direct"
        elif w in matches and matches[w][0] in mdir:
            how_w[w] = "mac-direct"
        elif w in matches and matches[w][0] in mfile:
            how_w[w] = "mac-fill"
        elif w in wfile:
            how_w[w] = "win-fill"
    recs = {}
    for w in win.order:
        f = wfile.get(w) if w not in win.lib else None
        m = matches.get(w)
        if f is None and m is None and w not in wmod:
            continue
        r = {"name": win.feats[w]["name"]}
        if f:
            r["source_file"] = f
            r["module"] = module_of(f)
            r["file_how"] = how_w.get(w, "win-fill")
        elif w in wmod:
            r["module"] = wmod[w]
            r["file_how"] = "module-seed" if seeds.get(w) == wmod[w] else "module-fill"
        lines = sorted({ln for _c, ln, _r in win.src.get(w, []) if ln})
        if lines:
            r["lines"] = lines
        if m:
            r["mac_addr"] = "%#x" % m[0]
            r["confidence"] = m[1]
            r["score"] = m[2]
            r["evidence"] = m[3]
            mlines = sorted({ln for _c, ln, _r in mac.src.get(m[0], []) if ln})
            if mlines:
                r["mac_lines"] = mlines
        recs["%#x" % w] = r
    mac_recs = {}
    for m in mac.order:
        f = mfile.get(m)
        if f is None:
            continue
        mac_recs["%#x" % m] = {"source_file": f, "module": module_of(f),
                               "how": "direct" if m in mdir else "fill"}
    return win, mac, matches, paths, recs, mac_recs, hold, ho


def write_outputs(win, mac, matches, paths, recs, mac_recs, ho, log=print):
    os.makedirs(OUT, exist_ok=True)
    meta = {
        "tool": "tools/recomp/mac_twin.py",
        "win_binary": "priv/game/1.14b/PC/Game.exe",
        "mac_binary": "priv/game/1.14b/MAC/Diablo II",
        "win_functions": len(win.order),
        "mac_functions": len(mac.order),
        "file_how": {
            "direct": "function passes this __FILE__ to a Fog alloc/assert/error call in Game.exe",
            "mac-direct": "matched Mac function passes this __FILE__",
            "mac-fill": "matched Mac function lies inside a same-file run in Mac link order",
            "win-fill": "inside a same-file run in Game.exe address order",
            "module-fill": "module only: both nearest attributed neighbours share the module",
            "module-seed": "module only: D2Gfx front end (calls through the driver table pointer "
                           "0x7C0D48) or an entry of a per-mode driver table (selector 0x72C0D0)",
        },
        "confidence": {
            "high": "shared (file,line) key or strong rare-feature score (>=12)",
            "medium": "rare strings/immediates (score 6..12)",
            "low": "call-graph propagation (+size); hold-out precision measured in MAC_TWIN.md",
        },
    }
    json.dump({"meta": meta, "functions": recs}, open(os.path.join(OUT, "win114b_attrib.json"), "w"),
              indent=1, sort_keys=True)
    json.dump({"functions": mac_recs}, open(os.path.join(OUT, "mac114b_attrib.json"), "w"),
              indent=1, sort_keys=True)
    json.dump({raw: {"full": full, "how": how} for raw, (full, how) in paths.items()},
              open(os.path.join(OUT, "win_paths.json"), "w"), indent=1, sort_keys=True)
    log("wrote build/mac_twin/{win114b_attrib,mac114b_attrib,win_paths}.json")


def coverage(win, mac, recs, mac_recs, matches, log=print):
    lines = []
    total = len(win.order)
    hows = Counter(r.get("file_how") for r in recs.values() if "source_file" in r)
    nfile = sum(hows.values())
    nmod = sum(1 for r in recs.values() if "module" in r)
    lines.append("Windows 1.14b functions (non-thunk): %d" % total)
    lines.append("  source file attributed: %d (%.1f%%)  by: %s"
                 % (nfile, 100.0 * nfile / total, dict(hows.most_common())))
    lines.append("  module attributed (file or module-fill): %d (%.1f%%)" % (nmod, 100.0 * nmod / total))
    lines.append("  Mac twin matched: %d (%s)" % (len(matches),
                 dict(Counter(m[1] for m in matches.values()).most_common())))
    files = {r["source_file"] for r in recs.values() if "source_file" in r}
    lines.append("  distinct source files: %d" % len(files))
    lines.append("Mac functions: %d, file attributed %d (%.1f%%)"
                 % (len(mac.order), len(mac_recs), 100.0 * len(mac_recs) / len(mac.order)))
    lines.append("")
    lines.append("%-12s %6s %6s %6s %6s %6s %6s" % ("module", "funcs", "direct", "via-mac",
                                                    "fill", "files", "mod-only"))
    per = defaultdict(Counter)
    pfiles = defaultdict(set)
    for r in recs.values():
        mod = r.get("module")
        if not mod:
            continue
        h = r.get("file_how")
        k = {"direct": "direct", "mac-direct": "via-mac", "mac-fill": "via-mac",
             "win-fill": "fill", "module-fill": "mod-only", "module-seed": "mod-only"}[h]
        per[mod][k] += 1
        per[mod]["funcs"] += 1
        if "source_file" in r:
            pfiles[mod].add(r["source_file"])
    for mod in sorted(per, key=lambda x: -per[x]["funcs"]):
        c = per[mod]
        lines.append("%-12s %6d %6d %6d %6d %6d %6d" % (mod, c["funcs"], c["direct"], c["via-mac"],
                                                        c["fill"], len(pfiles[mod]), c["mod-only"]))
    mper = Counter(r["module"] for r in mac_recs.values())
    mfiles = defaultdict(set)
    for r in mac_recs.values():
        mfiles[r["module"]].add(r["source_file"])
    lines.append("")
    lines.append("Mac modules (functions/files): " + ", ".join(
        "%s %d/%d" % (k, v, len(mfiles[k])) for k, v in mper.most_common()))
    lines.append("")
    lines.append("Windows module layout (address order; runs of >= 25 functions, module or module-fill):")
    runs = []
    for w in win.order:
        mod = recs.get("%#x" % w, {}).get("module")
        if mod is None:
            continue
        if runs and runs[-1][2] == mod:
            runs[-1][1] = w
            runs[-1][3] += 1
        else:
            runs.append([w, w, mod, 1])
    for lo, hi, mod, n in runs:
        if n >= 25:
            lines.append("  %#08x-%#08x %-12s %5d" % (lo, hi, mod, n))
    txt = "\n".join(lines)
    open(os.path.join(OUT, "coverage.txt"), "w").write(txt + "\n")
    log(txt)
    return txt


ANCHORS = (
    # (Windows VA, expectation)
    (0x402040, "WinMain: not a Mac-twin game function (Mac has its own shell)"),
    (0x4F2870, "D2Gfx init: expect module D2Gfx or no file (no D2Gfx __FILE__ on either side)"),
)


def selftest(win, mac, recs, mac_recs, matches, hold, ho, log=print):
    ok = True

    def check(cond, msg):
        nonlocal ok
        log("[%s] %s" % ("PASS" if cond else "FAIL", msg))
        ok = ok and cond

    bad = sum(n for (c, same), n in ho.items() if not same)
    good = sum(n for (c, same), n in ho.items() if same)
    check(good > 200 and bad <= max(2, good // 100),
          "hold-out precision %d agree / %d disagree" % (good, bad))
    # CRT: Ghidra Function-ID named library functions must not be matched
    crt = sorted(win.lib)
    crt_m = [w for w in crt if w in matches]
    crt_f = [w for w in crt if "source_file" in recs.get("%#x" % w, {})]
    check(len(crt) > 100 and not crt_m and not crt_f,
          "CRT/library (FID-named) functions: %d, matched to Mac %d, given a game file %d"
          % (len(crt), len(crt_m), len(crt_f)))
    # the statically linked runtime block (first FID CRT name .. next game anchor)
    lo = min(w for w in crt if win.feats[w]["name"] == "__security_check_cookie")
    last_crt = max(w for w in crt if lo <= w < lo + 0x40000)
    hi = min(int(a, 16) for a, r in recs.items() if "module" in r and int(a, 16) > last_crt)
    blk = [w for w in win.order if lo <= w < hi]
    blk_f = [w for w in blk if "module" in recs.get("%#x" % w, {})]
    blk_m = [w for w in blk if w in matches]
    log("  runtime-library block %#x..%#x (next attributed fn): %d functions, %d given a "
        "module/file, %d Mac-matched" % (lo, hi, len(blk), len(blk_f), len(blk_m)))
    check(not blk_f and not blk_m, "nothing attributed or matched inside the runtime-library block")
    # matched pairs must agree on file whenever both sides have their own __FILE__
    conflicts = 0
    for w, (m, _c, _s, _e) in matches.items():
        a, b = win.raw_file.get(w), mac.raw_file.get(m)
        if a and b and canon_src(a).rsplit("/", 1)[-1] != canon_src(b).rsplit("/", 1)[-1]:
            conflicts += 1
    check(conflicts == 0, "file conflicts among final matches: %d" % conflicts)
    # stronger: module-qualified paths of matched pairs where BOTH sides are direct
    agree = disagree = 0
    for w, (m, _c, _s, _e) in matches.items():
        r = recs.get("%#x" % w, {})
        mr = mac_recs.get("%#x" % m, {})
        if r.get("file_how") == "direct" and mr.get("how") == "direct":
            if r["source_file"] == mr["source_file"]:
                agree += 1
            else:
                disagree += 1
    check(disagree == 0, "module-qualified file of direct/direct matched pairs: %d agree, %d disagree"
          % (agree, disagree))
    for va, why in ANCHORS:
        r = recs.get("%#x" % va, {})
        log("  anchor %#x: %s -> %s" % (va, why, {k: r[k] for k in ("source_file", "module",
            "file_how", "mac_addr", "confidence") if k in r} or "unattributed"))
    check("source_file" not in recs.get("0x402040", {}),
          "WinMain 0x402040 carries no game source file")
    check(recs.get("0x4f2870", {}).get("module") == "D2Gfx",
          "D2Gfx init 0x4f2870 attributed to module D2Gfx")
    return ok


# --------------------------------------------------------------------------
# Platform seam: where Blizzard's Mac port cut the engine away from Windows
# --------------------------------------------------------------------------

MAC_NOISE = {"___stack_chk_fail", "dyld_stub_binder"}  # compiler-inserted, not stand-ins
WIN_GFX_TABLE_PTR = 0x7C0D48   # D2Gfx current driver table pointer (BOOT.md, render-wrappers.md)
WIN_GFX_SELECTOR = 0x72C0D0    # D2Gfx per-mode driver table array, 8 modes
GFX_MODES = ("NONE", "GDI", "SOFTWARE", "DDRAW", "GLIDE", "OPENGL", "DIRECT3D", "RAVE")
SLOT_MEM_RE = re.compile(r"^dword ptr \[(E[A-Z]{2})(?: \+ (0x[0-9a-f]+))?\]$")


def slot_calls(insns, globs=None):
    """[(global, slot)] for indirect calls through [[global] + 4*slot]."""
    base, sl, out = {}, {}, []
    for _a, mn, ops, refs in insns:
        if mn == "MOV" and len(ops) == 2 and ops[0] in REGS and ops[0] == REGS[ops[0]]:
            dst = ops[0]
            m = SLOT_MEM_RE.match(ops[1])
            if refs and "[" in ops[1] and (globs is None or refs[0] in globs):
                base[dst] = refs[0]
                sl.pop(dst, None)
                continue
            if m and m.group(1) in base:
                sl[dst] = (base[m.group(1)], int(m.group(2) or "0", 16) // 4)
                base.pop(dst, None)
                continue
            base.pop(dst, None)
            sl.pop(dst, None)
        if mn in ("CALL", "JMP") and ops:
            o = ops[0]
            if o in sl:
                out.append(sl[o])
            m = SLOT_MEM_RE.match(o)
            if m and m.group(1) in base:
                out.append((base[m.group(1)], int(m.group(2) or "0", 16) // 4))
    return out


def _load_insns(path):
    out = {}
    with open(path) as fh:
        for line in fh:
            r = json.loads(line)
            out[r["e"]] = r["i"]
    return out


def _fn_table(img, va, funcs, maxn=80):
    """Length of the run of function-entry pointers starting at va."""
    n = 0
    while n < maxn:
        raw = img.read(va + 4 * n, 4)
        if raw is None or struct.unpack("<I", raw)[0] not in funcs:
            break
        n += 1
    return n


def seam(win, mac, matches, recs, mac_recs, log=print):
    rm = {m: w for w, (m, _c, _s, _e) in matches.items()}
    wins = _load_insns(os.path.join(OUT, "win_insns.jsonl"))
    macs = _load_insns(os.path.join(OUT, "mac_insns.jsonl"))
    wmeta = json.load(open(WIN_META))
    iat = {i["iat"]: (i["library"].upper().replace(".DLL", ""), i["name"])
           for i in wmeta["imports"] if i.get("iat")}
    out = {}

    # module of every Mac function: file map, then module-fill, then D2Gfx
    mfile = {int(a, 16): r["source_file"] for a, r in mac_recs.items()}
    mmod = {e: module_of(f) for e, f in mfile.items()}

    # ---- D2Gfx driver table ------------------------------------------------
    wwrap = {}
    for e, ins in wins.items():
        sc = [sl for g, sl in slot_calls(ins, {WIN_GFX_TABLE_PTR})]
        if sc:
            wwrap[e] = sc
    gvotes = Counter()
    slotmap = defaultdict(Counter)
    for w, sc in wwrap.items():
        if w not in matches:
            continue
        mc = slot_calls(macs[matches[w][0]])
        for g, _sl in mc:
            gvotes[g] += 1
        if len(set(sc)) == 1 and len({x for _g, x in mc}) == 1:
            slotmap[sc[0]][mc[0][1]] += 1
    mac_ptr = gvotes.most_common(1)[0][0] if gvotes else None
    mwrap = {}
    for e, ins in macs.items():
        sc = [sl for g, sl in slot_calls(ins, {mac_ptr})] if mac_ptr else []
        if sc:
            mwrap[e] = sc
    for e in mwrap:
        mmod.setdefault(e, "D2Gfx")
    seeded = {e: mfile.get(e, m.lower() + "/?") for e, m in mmod.items()}
    for e, m in module_fill(mac.order, seeded).items():
        mmod.setdefault(e, m)
    wsel = [struct.unpack("<I", win.img.read(WIN_GFX_SELECTOR + 4 * i, 4))[0] for i in range(8)]
    wfuncs = set(win.feats)
    mfuncs = set(mac.feats)
    # Mac selector: a data ref of the Mac D2Gfx functions holding 8 dwords that
    # are 0 or point at >= 50 consecutive function pointers
    msel = None
    for e in sorted(mwrap) + sorted(rm):
        if mmod.get(e) != "D2Gfx":
            continue
        for _a, _mn, _ops, refs in macs[e]:
            for t in refs:
                raw = mac.img.read(t, 32)
                if raw is None or mac.img.seg(t)[5]:
                    continue
                v = struct.unpack("<8I", raw)
                if any(v) and all(x == 0 or _fn_table(mac.img, x, mfuncs) >= 50 for x in v):
                    msel = t
                    break
            if msel:
                break
        if msel:
            break
    msel_v = [struct.unpack("<I", mac.img.read(msel + 4 * i, 4))[0] for i in range(8)] if msel else []

    def table_info(side, img, funcs, va, modfn):
        n = _fn_table(img, va, funcs)
        ptrs = [struct.unpack("<I", img.read(va + 4 * i, 4))[0] for i in range(n)]
        return {"table": "%#x" % va, "slots": n,
                "slot_targets_by_module": dict(Counter(modfn(p) or "?" for p in ptrs).most_common()),
                "targets_lo_hi": ["%#x" % min(ptrs), "%#x" % max(ptrs)]}

    def wmodfn(p):
        return recs.get("%#x" % p, {}).get("module")
    out["d2gfx"] = {
        "win_table_ptr": "%#x" % WIN_GFX_TABLE_PTR,
        "mac_table_ptr": "%#x" % mac_ptr if mac_ptr else None,
        "win_selector": "%#x" % WIN_GFX_SELECTOR,
        "mac_selector": "%#x" % msel if msel else None,
        "win_modes": {GFX_MODES[i]: table_info(win, win.img, wfuncs, v, wmodfn)
                      for i, v in enumerate(wsel) if v},
        "mac_modes": {GFX_MODES[i]: table_info(mac, mac.img, mfuncs, v, mmod.get)
                      for i, v in enumerate(msel_v) if v},
        "win_front_end_funcs": len(wwrap),
        "mac_front_end_funcs": len(mwrap),
        "mac_front_end_range": ["%#x" % min(mwrap), "%#x" % max(mwrap)] if mwrap else None,
        "slot_map_votes_win_to_mac": {str(k): dict(v) for k, v in sorted(slotmap.items())},
    }

    # ---- Win32 import -> Mac replacement (call-sequence alignment) -----------
    votes = defaultdict(Counter)    # gap co-occurrence + positional agreement
    present = defaultdict(Counter)  # aligned call-site gaps containing the candidate
    support = Counter()             # aligned call-site gaps containing the import
    for w, (m, _c, _sc, _e) in matches.items():
        wt = []
        for t, _a in win.feats[w]["calls"]:
            if t in iat:
                wt.append(("imp", iat[t]))
            elif t in matches:
                wt.append(("m", matches[t][0]))
            else:
                wt.append(("x", t))
        mt_ = []
        for t, _a in mac.feats[m]["calls"]:
            if t in mac.thunks:
                mt_.append(("mimp", mac.thunks[t].get("to")))
            elif t in rm:
                mt_.append(("m", t))
            elif t in mac.pos:
                mt_.append(("u", t))
        if not any(k == "imp" for k, _v in wt):
            continue
        # LCS over matched-callee anchors
        A = [i for i, x in enumerate(wt) if x[0] == "m"]
        B = [j for j, x in enumerate(mt_) if x[0] == "m"]
        L = [[0] * (len(B) + 1) for _ in range(len(A) + 1)]
        for i in range(len(A) - 1, -1, -1):
            for j in range(len(B) - 1, -1, -1):
                L[i][j] = (L[i + 1][j + 1] + 1 if wt[A[i]] == mt_[B[j]]
                           else max(L[i + 1][j], L[i][j + 1]))
        anchors = [(-1, -1)]
        i = j = 0
        while i < len(A) and j < len(B):
            if wt[A[i]] == mt_[B[j]]:
                anchors.append((A[i], B[j]))
                i += 1
                j += 1
            elif L[i + 1][j] >= L[i][j + 1]:
                i += 1
            else:
                j += 1
        anchors.append((len(wt), len(mt_)))
        for (a0, b0), (a1, b1) in zip(anchors, anchors[1:]):
            lw = [x[1] for x in wt[a0 + 1:a1] if x[0] == "imp"]
            lm = [x for x in mt_[b0 + 1:b1] if x[0] in ("u", "mimp") and x[1] not in MAC_NOISE]
            for x in set(lw):
                support[x] += 1
                for y in set(lm):
                    votes[x][y] += 1
                    present[x][y] += 1
            if len(lw) == len(lm):  # same shape: positional pairing is a 2nd vote
                for x, y in set(zip(lw, lm)):
                    votes[x][y] += 1
    repl, weak = {}, {}
    for imp, c in votes.items():
        top = c.most_common(2)
        best, n = top[0]
        tot = support[imp]
        # the stand-in must sit in the aligned gap at >= 60% of the import's
        # call sites and beat the runner-up (which may be a generic helper)
        seen = present[imp][best]
        accepted = not (seen < 2 or n < 3 or seen < 0.6 * tot or (len(top) > 1 and top[1][1] == n))
        if best[0] == "mimp":
            tgt = {"mac_import": best[1]}
        else:
            tgt = {"mac_func": "%#x" % best[1], "mac_module": mmod.get(best[1]),
                   "mac_file": mfile.get(best[1])}
        (repl if accepted else weak)["%s!%s" % imp] = dict(
            tgt, votes=n, gaps_with_candidate=seen, gaps=tot,
            runner_up_votes=top[1][1] if len(top) > 1 else 0)
    out["win32_to_mac"] = dict(sorted(repl.items(), key=lambda kv: -kv[1]["votes"]))

    # ---- Mac layout: module runs in link order ------------------------------
    layout = []
    for e in mac.order:
        m = mmod.get(e, "?")
        if layout and layout[-1]["module"] == m:
            r = layout[-1]
            r["hi"] = e
            r["funcs"] += 1
        else:
            r = {"module": m, "lo": e, "hi": e, "funcs": 1, "imports": Counter()}
            layout.append(r)
        for t, _a in mac.feats[e]["calls"]:
            if t in mac.thunks and mac.thunks[t].get("lib"):
                r["imports"][mac.thunks[t]["lib"].split("/")[-1].split(".")[0]] += 1
    region = {}
    for r in layout:
        tag = r["module"] if r["module"] != "?" else "unattributed@%#x" % r["lo"]
        for e in mac.order[mac.pos[r["lo"]]:mac.pos[r["hi"]] + 1]:
            region[e] = tag
    out["mac_layout"] = [{"module": r["module"], "lo": "%#x" % r["lo"], "hi": "%#x" % r["hi"],
                          "funcs": r["funcs"], "imports": dict(r["imports"].most_common())}
                         for r in layout if r["funcs"] >= 3 or r["imports"]]
    users = defaultdict(Counter)
    for e in mac.order:
        for t, _a in mac.feats[e]["calls"]:
            if t in mac.thunks and mac.thunks[t].get("lib"):
                users["%s!%s" % (mac.thunks[t]["lib"].split("/")[-1].split(".")[0],
                                 mac.thunks[t].get("to"))][region[e]] += 1
    out["mac_import_users"] = {k: dict(v.most_common()) for k, v in sorted(users.items())}
    for k, v in list(repl.items()) + list(weak.items()):
        if "mac_func" in v:
            v["mac_region"] = region.get(int(v["mac_func"], 16))
    out["win32_to_mac_weak"] = dict(sorted(weak.items(), key=lambda kv: -kv[1]["votes"]))

    # ---- import surfaces per module ---------------------------------------
    mimp = defaultdict(Counter)
    for e in mac.order:
        for t, _a in mac.feats[e]["calls"]:
            if t in mac.thunks and mac.thunks[t].get("lib"):
                lib = mac.thunks[t]["lib"].split("/")[-1].split(".")[0]
                mimp[mmod.get(e, "?")][lib] += 1
    wimp = defaultdict(Counter)
    for e in win.order:
        for t, _a in win.feats[e]["calls"]:
            if t in iat:
                wimp[recs.get("%#x" % e, {}).get("module", "?")][iat[t][0]] += 1
    out["mac_import_calls_by_module"] = {k: dict(v.most_common()) for k, v in sorted(mimp.items())}
    out["win_import_calls_by_module"] = {k: dict(v.most_common()) for k, v in sorted(wimp.items())}
    libs = defaultdict(list)
    for t in mac.thunks.values():
        if t.get("lib"):
            libs[t["lib"].split("/")[-1].split(".")[0]].append(t.get("to"))
    out["mac_imports_by_library"] = {k: len(v) for k, v in sorted(libs.items())}
    json.dump(out, open(os.path.join(OUT, "seam.json"), "w"), indent=1, sort_keys=False)

    g = out["d2gfx"]
    log("D2Gfx: win table ptr %s, mac table ptr %s; win selector %s modes %s; mac selector %s modes %s"
        % (g["win_table_ptr"], g["mac_table_ptr"], g["win_selector"],
           {k: (v["table"], v["slots"]) for k, v in g["win_modes"].items()}, g["mac_selector"],
           {k: (v["table"], v["slots"], v["slot_targets_by_module"]) for k, v in g["mac_modes"].items()}))
    log("D2Gfx front end: win %d slot-calling funcs, mac %d (%s); slot votes win->mac %s"
        % (g["win_front_end_funcs"], g["mac_front_end_funcs"], g["mac_front_end_range"],
           {k: v for k, v in g["slot_map_votes_win_to_mac"].items()}))
    log("Win32 imports with a Mac stand-in (candidate in >=60%% and >=2 of the aligned call-site "
        "gaps, unique best vote): %d" % len(repl))
    for k, v in list(out["win32_to_mac"].items()):
        log("  %-40s -> %s" % (k, v))
    log("Mac layout (link order; runs of >=3 functions or with imports):")
    for r in out["mac_layout"]:
        if r["funcs"] >= 3:
            log("  %-9s %-9s %-12s %5d  %s" % (r["lo"], r["hi"], r["module"], r["funcs"],
                                               dict(list(r["imports"].items())[:4])))
    return out


def main(argv):
    cmd = argv[1] if len(argv) > 1 else "all"
    if cmd in ("all", "selftest"):
        win, mac, matches, paths, recs, mac_recs, hold, ho = run()
        if cmd == "all":
            write_outputs(win, mac, matches, paths, recs, mac_recs, ho)
            coverage(win, mac, recs, mac_recs, matches)
            seam(win, mac, matches, recs, mac_recs)
        ok = selftest(win, mac, recs, mac_recs, matches, hold, ho)
        return 0 if ok else 1
    print(__doc__)
    return 2


def _in_ghidra():
    try:
        currentProgram  # noqa: B018,F821 - injected by the Ghidra script runner
    except NameError:
        return False
    return True


if _in_ghidra():  # pragma: no cover - executed by PyGhidra
    _ghidra_main()
elif __name__ == "__main__":
    sys.exit(main(sys.argv))
