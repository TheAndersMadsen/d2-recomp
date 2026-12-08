#!/usr/bin/env python3
"""version_match.py — build a function address map between two Game.exe builds.

Primary use: map 1.14b addresses (our recompilation target) onto 1.14d
addresses (where most community-published function names live), so names
transfer across versions (tools/recomp/port_names.py consumes the map).

Inputs are the Ghidra pipeline exports (see docs/reversing/PIPELINE.md):
per-build `export_meta.py` JSON and `export_pcode_jsonl.py` JSON Lines.
The matcher reads only addresses/names/counts and raw p-code structure —
it never embeds game bytes, so outputs are facts, not copyrighted content.

Layered evidence (strict 1:1, added in this order; first claim wins):

  0. seeds        external b<->d pairs (--seed-pairs, research-verified
                  only; --file-line-pairs legacy TSV)            conf 0.995/0.97
  1. export_name  same PE export name on both sides              conf 0.99
  2. pcode_hash   identical normalized p-code token stream,
                  unique on both sides                           conf 0.98
  3. file_line    shared unique (__FILE__ path, call-site small
                  immediates) keys read from the p-code itself,
                  1:1 voted, then filtered to the longest
                  monotone chain (link order is kept)            conf 0.97
  4. ghidra_name  identical non-generic Ghidra name (FID / CRT)  conf 0.90
  5. strings      referenced-string-literal sets match           conf 0.85
  6. callgraph    children of matched pairs aligned in CALL-SITE
                  order (not address order); already-matched
                  children split the sequence, equal-length gaps
                  pair positionally; fixed point                 conf 0.75
  7. window       between consecutive monotone >=0.95 anchors,
                  unmatched runs are aligned by a monotone DP over
                  shape + call-context similarity                conf 0.55-0.75
  then callgraph and window again (new context), and a final monotone
  audit: a sub-0.95 match that falls outside its anchor window loses 0.15.

Normalization for (2): absolute addresses inside the PE image (const
varnodes) -> "A", data references (ram varnodes) -> "M", unique temps
renumbered in first-use order. The image range covers PE sections only;
Ghidra's synthetic `tdb` block at 0xffdff000 is excluded (v1 included it,
which turned every constant >= 0x400000 — including -1 — into "A").

The file_line layer (3) replaces the v1 external TSV: that TSV located 1.14d
functions by scanning for `55 8B EC` prologues, so a key in a function with
another prologue was credited to an earlier function (88 of 89 blind
pcode_hash/file_line disagreements were that bug; pcode_hash was right).

Validation: `--holdout K` seeds only file_line pairs whose index % K != 0
and reports per-method agreement on the held-out pairs (honest precision of
the remaining layers); `--blind` seeds none of them.

Usage:
  python3 tools/recomp/version_match.py \\
      --b-meta build/ghidra/game114b_meta.json \\
      --b-pcode build/ghidra/game114b_pcode.jsonl \\
      --d-meta build/ghidra/game114d_meta.json \\
      --d-pcode build/ghidra/game114d_pcode.jsonl \\
      -o build/naming/version_map/game_114b_114d.json \\
      [--cache-dir build/naming/cache] [--holdout 5] [--anchor NAME=0xADDR]

Output JSON: {"meta", "stats", "anchors", "matches": [{b_addr, d_addr,
method, confidence, tier, monotone}]}. Addresses are hex strings.
"""

import argparse
import bisect
import hashlib
import json
import math
import os
import pickle
import re
import sys
import time
import tomllib
from collections import Counter, defaultdict

# Bump whenever feature extraction changes (invalidates --cache-dir).
NORM_VERSION = 2

# Confidence levels per method (documented in docs/reversing/VERSION_MAP.md).
CONF_FILE_LINE = 0.97
CONF_PRIOR_ART = 0.995
CONF_EXPORT = 0.99
CONF_PCODE_HASH = 0.98
CONF_GHIDRA_NAME = 0.90
CONF_STRINGS = 0.85
CONF_CALLGRAPH = 0.75
CONF_SHAPE_CAP = 0.60
CONF_WINDOW_HI = 0.75
CONF_WINDOW_MID = 0.65
CONF_WINDOW_LO = 0.55
NONMONOTONE_PENALTY = 0.15

# callgraph sanity gate: a positional child pair must not differ wildly.
CG_RATIO_LO, CG_RATIO_HI = 1.0 / 3.0, 3.0
CG_MAX_KIDS = 64
# string layer gates.
STR_MIN_JACCARD = 0.5
STR_RATIO_LO, STR_RATIO_HI = 0.6, 1.0 / 0.6
# shape layer gates (legacy global layer, off by default).
SHAPE_MIN_SCORE = 0.55
SHAPE_MIN_OPS = 8
SHAPE_MIN_SIZE = 24
SHAPE_RATIO_LO, SHAPE_RATIO_HI = 0.4, 2.5
# window layer: monotone DP between anchors.
ANCHOR_MIN_CONF = 0.95
LINKORDER_MIN_CONF = ANCHOR_MIN_CONF
LINKORDER_MAX_WINDOW = 400
LINKORDER_MIN_SHAPE = 0.50
WINDOW_MAX_CELLS = 400_000
WINDOW_MIN_SCORE = 0.62
RUN_MIN = 3  # shortest anchor run treated as a monotone block
# file_line keys: plausible __LINE__ / small-argument range.
FL_CONST_MAX = 20000
GENERAL_REGS = {"EAX", "ECX", "EDX", "EBX", "ESI", "EDI"}
SOURCE_PATH_RE = re.compile(r"[\\/][^\\/]+\.(?:cpp|c|h|hpp|cc|inl)$", re.I)

GENERIC_PREFIXES = ("FUN_", "thunk_", "UNK_", "caseD_", "switchD_", "LAB_",
                    "SUB_", "Catch@", "Unwind@")

TIERS = ((0.95, "high"), (0.80, "medium"), (0.65, "low"))


def tier_of(conf):
    for lo, name in TIERS:
        if conf >= lo:
            return name
    return "guess"


# --------------------------------------------------------------------------
# Context: per-build layout facts from export_meta.json
# --------------------------------------------------------------------------

def _pe_section(s):
    """True for real PE sections; Ghidra adds a synthetic `tdb` block."""
    return s.get("name") != "tdb" and s["start"] < 0x80000000


class BuildContext:
    """Layout facts needed to normalize one build's p-code."""

    def __init__(self, meta):
        self.meta = meta
        secs = [s for s in meta["sections"] if _pe_section(s)] \
            or meta["sections"]
        self.lo = min(s["start"] for s in secs)
        self.hi = max(s["end"] for s in secs)
        # IAT slot VA -> (library, name); import thunks entry -> import name.
        self.iat = {}
        self.imp_thunk = {}
        for imp in meta.get("imports", []):
            if imp.get("iat") is not None:
                self.iat[imp["iat"]] = (imp["library"], imp["name"])
        for fn in meta.get("functions", []):
            name = fn.get("name") or ""
            if fn.get("is_thunk") and name.startswith("__imp_"):
                # library unknown from the thunk name; key matches on symbol
                self.imp_thunk[fn["entry"]] = ("", name[len("__imp_"):])
        # string VA -> stable key of the literal value (never the value itself).
        self.string_at = {}
        self.string_keys = set()
        # source-path string VA -> normalized path key (__FILE__ anchors).
        self.paths = {}
        for s in meta.get("strings", []):
            val = s["value"]
            key = hashlib.blake2s(
                val.encode("utf-8", "surrogatepass"), digest_size=8
            ).hexdigest()
            self.string_at[s["address"]] = key
            self.string_keys.add(key)
            if SOURCE_PATH_RE.search(val):
                self.paths[s["address"]] = val.lstrip("?").lower()
        self.exports = {e["name"]: e["address"] for e in meta.get("exports", [])}
        self.functions = {f["entry"]: f for f in meta.get("functions", [])}


def in_image(ctx, value):
    return ctx.lo <= value < ctx.hi


# --------------------------------------------------------------------------
# P-code normalization and per-function features
# --------------------------------------------------------------------------

def varnode_token(vn, umap, ctx):
    """One stable token per varnode, abstracting build-specific values."""
    space = vn["space"]
    off = vn["offset"]
    if space == "const":
        if in_image(ctx, off):
            return "A"  # an address inside the image (target, data ref, ...)
        if 0 <= off < 0x10000:
            return "K%d" % off  # small algorithmic constant: keep it
        return "Kx"  # large non-address constant
    if space == "ram":
        return "M"  # absolute memory address (data/code): abstracted
    if space == "register":
        reg = vn.get("reg")
        return "R:" + reg if reg else "R:%x/%d" % (off, vn.get("size", 0))
    if space == "stack":
        return "S%d" % vn.get("size", 0)
    if space == "unique":
        i = umap.get(off)
        if i is None:
            i = len(umap)
            umap[off] = i
        return "U%d" % i  # renumbered in first-use order
    return "X:%s" % space


def normalize_func_ops(func, ctx):
    """Streaming feature extraction over one export_pcode_jsonl.py record.

    Returns a feature dict; the op list itself is discarded, so memory stays
    bounded for 800 MB JSONL inputs.

    Besides the hash/histogram features it records
      calls_seq  direct CALL targets in call-site (pc) order, first use;
      fl         __FILE__ keys: (normalized path, sorted small immediates
                 pushed / loaded into registers in the same call setup).
    """
    umap = {}
    tokens = []
    hist = Counter()
    imps = set()
    strs = set()
    call_targets = set(func.get("calls") or ())
    calls_seq = []
    seen_calls = set()
    ndata = 0
    jumptables = func.get("jumptables") or ()
    njt = len(jumptables)
    nres = sum(1 for jt in jumptables if jt.get("resolved"))
    paths = ctx.paths
    fl = set()
    win_paths = set()
    win_consts = []
    cur_pc = None
    uconst = {}  # unique offset -> const value within one instruction

    def flush():
        if win_paths:
            key = tuple(sorted(set(win_consts)))
            for p in win_paths:
                fl.add((p, key))
        win_paths.clear()
        del win_consts[:]

    for op in func["ops"]:
        mnem = op["op"]
        hist[mnem] += 1
        if mnem == "PCODEFAIL":
            tokens.append("PCODEFAIL")
            continue
        pc = op.get("pc")
        if pc != cur_pc:
            cur_pc = pc
            uconst.clear()
        ins = op.get("inputs") or ()
        parts = [mnem]
        for side in ("inputs", "out"):
            for vn in op.get(side) or ():
                if vn is None:
                    parts.append("_")
                    continue
                tok = varnode_token(vn, umap, ctx)
                parts.append(tok)
                if tok == "A":
                    off = vn["offset"]
                    if mnem != "CALL" or off not in call_targets:
                        ndata += 1
                        key = ctx.string_at.get(off)
                        if key is not None:
                            strs.add(key)
                        p = paths.get(off)
                        if p is not None:
                            win_paths.add(p)
        # __FILE__ call-setup window: small immediates pushed or loaded.
        out = (op.get("out") or (None,))[0]
        if mnem == "COPY" and ins and ins[0] and ins[0]["space"] == "const" \
                and out is not None:
            v = ins[0]["offset"]
            if out["space"] == "unique":
                uconst[out["offset"]] = v
            elif out["space"] == "register" and out.get("reg") in GENERAL_REGS:
                if 0 < v < FL_CONST_MAX:
                    win_consts.append(v)
        elif mnem == "STORE" and len(ins) >= 3 and ins[1] \
                and ins[1].get("reg") == "ESP" and ins[2]:
            val = ins[2]
            v = None
            if val["space"] == "const":
                v = val["offset"]
            elif val["space"] == "unique":
                v = uconst.get(val["offset"])
            if v is not None and 0 < v < FL_CONST_MAX:
                win_consts.append(v)
        elif mnem in ("CALL", "CALLIND", "RETURN"):
            flush()
            if mnem == "CALL" and ins and ins[0] and ins[0]["space"] == "ram":
                t = ins[0]["offset"]
                if t not in seen_calls:
                    seen_calls.add(t)
                    calls_seq.append(t)
        if mnem == "CALLIND":
            for vn in ins:
                if vn and vn["space"] == "ram" and vn["offset"] in ctx.iat:
                    imps.add(ctx.iat[vn["offset"]])
        tokens.append(" ".join(parts))
    flush()
    for tgt in call_targets:
        imp = ctx.imp_thunk.get(tgt)
        if imp is not None:
            imps.add(imp)
    # calls the op stream did not show (e.g. tail jumps) keep address order
    for t in sorted(call_targets - seen_calls):
        calls_seq.append(t)
    digest = hashlib.blake2s(
        "\x1f".join(tokens).encode("ascii", "replace"), digest_size=16
    ).hexdigest()
    return {
        "entry": func["entry"],
        "name": func.get("name") or "",
        "size": func.get("size", 0),
        "op_count": func.get("op_count", len(func["ops"])),
        "calls": sorted(call_targets),
        "calls_seq": calls_seq,
        "full": digest,
        "ntok": len(tokens),
        "hist": hist,
        "imps": frozenset(imps),
        "strs": frozenset(strs),
        "fl": frozenset(fl),
        "ndata": ndata,
        "njt": njt,
        "nres": nres,
    }


def features_from_jsonl(path, ctx, cache_dir=None):
    """Stream one build's p-code JSONL into entry -> features (cached)."""
    cache = None
    if cache_dir:
        st = os.stat(path)
        tag = hashlib.blake2s(("%s|%d|%d|%d|%x|%x" % (
            os.path.abspath(path), st.st_size, int(st.st_mtime),
            NORM_VERSION, ctx.lo, ctx.hi)).encode(), digest_size=8).hexdigest()
        cache = os.path.join(cache_dir, "vm_feats_%s.pickle" % tag)
        if os.path.exists(cache):
            with open(cache, "rb") as fh:
                return pickle.load(fh)
    feats = {}
    with open(path, "r", encoding="utf-8") as fh:
        for line in fh:
            line = line.strip()
            if not line:
                continue
            rec = json.loads(line)
            f = normalize_func_ops(rec, ctx)
            feats[f["entry"]] = f
    if cache:
        os.makedirs(cache_dir, exist_ok=True)
        tmp = cache + ".tmp%d" % os.getpid()
        with open(tmp, "wb") as fh:
            pickle.dump(feats, fh, protocol=pickle.HIGHEST_PROTOCOL)
        os.replace(tmp, cache)
    return feats


# --------------------------------------------------------------------------
# Monotone-chain helpers
# --------------------------------------------------------------------------

def longest_monotone(pairs):
    """Longest strictly increasing chain of (b, d) pairs (sorted by b, d
    increasing). Returns the set of pairs on the chain. O(n log n)."""
    ps = sorted(pairs)
    tails = []      # d value at the end of the best chain of each length
    tails_i = []    # index into ps for that chain end
    prev = [-1] * len(ps)
    for i, (_b, d) in enumerate(ps):
        k = bisect.bisect_left(tails, d)
        if k == len(tails):
            tails.append(d)
            tails_i.append(i)
        else:
            tails[k] = d
            tails_i[k] = i
        prev[i] = tails_i[k - 1] if k else -1
    out = set()
    i = tails_i[-1] if tails_i else -1
    while i >= 0:
        out.add(ps[i])
        i = prev[i]
    return out


def file_line_pairs(bf, df):
    """1:1 b<->d pairs from __FILE__ keys unique to one function per side.

    Each b function votes for the d function owning each of its unique keys;
    a pair needs a strict plurality on both sides. Returns
    ({b: (d, nkeys)}, stats)."""
    def owners(feats):
        own = defaultdict(set)
        for e, f in feats.items():
            for k in f.get("fl", ()):
                own[k].add(e)
        return {k: next(iter(v)) for k, v in own.items() if len(v) == 1}

    bk, dk = owners(bf), owners(df)
    shared = bk.keys() & dk.keys()
    votes = defaultdict(Counter)
    for k in shared:
        votes[bk[k]][dk[k]] += 1
    best = {}
    ties = 0
    for b, c in votes.items():
        (d, n), *rest = c.most_common()
        if rest and rest[0][1] == n:
            ties += 1
            continue
        best[b] = (d, n)
    inv = Counter(d for d, _n in best.values())
    one = {b: v for b, v in best.items() if inv[v[0]] == 1}
    chain = longest_monotone((b, v[0]) for b, v in one.items())
    mono = {b: v for b, v in one.items() if (b, v[0]) in chain}
    stats = {
        "keys_b": len(bk), "keys_d": len(dk), "keys_shared": len(shared),
        "pairs_voted": len(best), "ties_dropped": ties,
        "pairs_1to1": len(one), "pairs_monotone": len(mono),
        "nonmonotone_dropped": len(one) - len(mono),
        "pairs_ge2_keys": sum(1 for _d, n in mono.values() if n >= 2),
    }
    return mono, stats


# --------------------------------------------------------------------------
# Matching core
# --------------------------------------------------------------------------

class Matcher:
    """Strict 1:1 matcher; matches are added in confidence order."""

    def __init__(self, bf, df, bctx, dctx):
        self.bf = bf
        self.df = df
        self.bctx = bctx
        self.dctx = dctx
        self.used_b = set()
        self.used_d = set()
        self.matches = {}  # b_entry -> (d_entry, method, confidence)
        self.seeded_pairs = set()  # (b, d) installed by seed layers
        self.rejected = Counter()  # method -> claims lost to earlier layers
        self.monotone = {}

    def free(self, b, d):
        return b not in self.used_b and d not in self.used_d

    def add(self, b, d, method, conf):
        if b not in self.bf or d not in self.df or not self.free(b, d):
            return False
        self.matches[b] = (d, method, conf)
        self.used_b.add(b)
        self.used_d.add(d)
        return True

    # ---- layer 0: external evidence (seeded before all others) ----
    def _seed(self, pairs, method, conf):
        seeded = conflicts = dropped = 0
        for b, d in sorted(set(pairs)):
            if b not in self.bf or d not in self.df:
                dropped += 1
                continue
            if self.add(b, d, method, conf):
                seeded += 1
                self.seeded_pairs.add((b, d))
            else:
                conflicts += 1
        return {"seed_pairs": len(set(pairs)), "seeded": seeded,
                "intra_seed_conflicts": conflicts,
                "not_in_ghidra_universe": dropped}

    def match_file_line(self, pairs):
        """Legacy: externally supplied (b, d) __FILE__ pairs."""
        self.file_line_stats = self._seed(pairs, "file_line",
                                          CONF_FILE_LINE)

    def match_prior_art(self, pairs):
        """Research-verified external anchors."""
        self.prior_art_stats = self._seed(pairs, "prior_art", CONF_PRIOR_ART)

    # ---- layer 1: PE export names ----
    def match_exports(self):
        bexp = self.bctx.exports
        dexp = self.dctx.exports
        for name, baddr in bexp.items():
            daddr = dexp.get(name)
            if daddr is not None:
                self.add(baddr, daddr, "export_name", CONF_EXPORT)

    # ---- layer 2: normalized p-code hash ----
    def match_pcode_hash(self, holdout=0):
        # one-to-many rejection: only hashes with exactly one function on
        # EACH side are unambiguous enough to accept. With holdout K every
        # K-th unique pair (by b) is withheld as validation truth.
        self.hash_heldout = {}
        by_hash_b = defaultdict(list)
        for b in self.bf.values():
            by_hash_b[b["full"]].append(b)
        by_hash_d = defaultdict(list)
        for d in self.df.values():
            by_hash_d[d["full"]].append(d)
        uniq = sorted((bs[0]["entry"], by_hash_d[h][0]["entry"])
                      for h, bs in by_hash_b.items()
                      if len(bs) == 1 and len(by_hash_d.get(h, ())) == 1)
        for i, (b, d) in enumerate(uniq):
            if holdout and i % holdout == 1:
                self.hash_heldout[b] = d
                continue
            if not self.add(b, d, "pcode_hash", CONF_PCODE_HASH):
                self.rejected["pcode_hash"] += 1

    # ---- layer 3: __FILE__ keys from the p-code ----
    def match_file_line_keys(self, holdout=0, blind=False):
        """Seed the monotone __FILE__ pairs. With holdout K, every K-th pair
        (by b address) is withheld for validation; blind withholds all."""
        pairs, stats = file_line_pairs(self.bf, self.df)
        self.fl_pairs = pairs
        self.fl_heldout = {}
        added = clash = 0
        for i, (b, (d, _n)) in enumerate(sorted(pairs.items())):
            if blind or (holdout and i % holdout == 0):
                self.fl_heldout[b] = d
                continue
            if self.add(b, d, "file_line", CONF_FILE_LINE):
                added += 1
            elif self.matches.get(b, (None,))[0] != d:
                clash += 1
        stats.update({"seeded": added, "heldout": len(self.fl_heldout),
                      "conflicts_with_earlier_layers": clash})
        self.file_line_key_stats = stats

    # ---- layer 4: Ghidra-assigned names (Function ID / CRT / analyzer) ----
    @staticmethod
    def _generic(name):
        # "@<hex>" suffixes are Ghidra-encoded addresses (exception landing
        # pads); they can never transfer across builds.
        return (not name) or name.startswith(GENERIC_PREFIXES) \
            or name in ("entry", "default") or "@" in name

    def match_ghidra_names(self):
        by_name_d = defaultdict(list)
        for d in self.df.values():
            if not self._generic(d["name"]):
                by_name_d[d["name"]].append(d)
        for b in self.bf.values():
            if self._generic(b["name"]):
                continue
            cands = by_name_d.get(b["name"])
            if cands and len(cands) == 1:
                self.add(b["entry"], cands[0]["entry"], "ghidra_name",
                         CONF_GHIDRA_NAME)

    # ---- layer 5: referenced string literals ----
    def match_strings(self):
        by_str_d = defaultdict(list)
        for d in self.df.values():
            for key in d["strs"]:
                by_str_d[key].append(d)
        count_b = Counter()
        for b in self.bf.values():
            for key in b["strs"]:
                count_b[key] += 1
        for b in self.bf.values():
            if not b["strs"]:
                continue
            seen = set()
            for key in b["strs"]:
                for d in by_str_d.get(key, ()):
                    if d["entry"] in seen:
                        continue
                    seen.add(d["entry"])
                    shared = b["strs"] & d["strs"]
                    if not shared:
                        continue
                    union = b["strs"] | d["strs"]
                    jac = len(shared) / len(union)
                    if jac < STR_MIN_JACCARD:
                        continue
                    if len(shared) < 2:
                        # single shared string must be a unique anchor
                        k1 = next(iter(shared))
                        if len(by_str_d[k1]) != 1 or count_b[k1] != 1:
                            continue
                    ratio = (b["op_count"] + 1) / (d["op_count"] + 1)
                    if not (STR_RATIO_LO <= ratio <= STR_RATIO_HI):
                        continue
                    self.add(b["entry"], d["entry"], "strings", CONF_STRINGS)

    # ---- layer 6: call-graph propagation to a fixed point ----
    def _kids(self, feats, e):
        f = feats[e]
        seq = f.get("calls_seq")
        if seq is None:
            seq = f["calls"]
        return [c for c in seq if c in feats]

    def _size_ok(self, x, y):
        fb, fd = self.bf[x], self.df[y]
        if not fb["op_count"] or not fd["op_count"]:
            return False
        r1 = fb["op_count"] / fd["op_count"]
        r2 = (fb["size"] + 1) / (fd["size"] + 1)
        return (CG_RATIO_LO <= r1 <= CG_RATIO_HI
                and CG_RATIO_LO <= r2 <= CG_RATIO_HI)

    def _align_kids(self, kb, kd):
        """Split both child sequences at children already matched to each
        other (in order), then pair equal-length free gaps positionally."""
        pos_d = {y: j for j, y in enumerate(kd)}
        cuts = [(-1, -1)]
        last_j = -1
        for i, x in enumerate(kb):
            m = self.matches.get(x)
            if m is None:
                continue
            j = pos_d.get(m[0])
            if j is not None and j > last_j:
                cuts.append((i, j))
                last_j = j
        cuts.append((len(kb), len(kd)))
        out = []
        for (i0, j0), (i1, j1) in zip(cuts, cuts[1:]):
            gb = kb[i0 + 1:i1]
            gd = kd[j0 + 1:j1]
            if gb and len(gb) == len(gd):
                out.extend(zip(gb, gd))
        return out

    def propagate_callgraph(self, conf=CONF_CALLGRAPH):
        order = sorted(self.matches.items(), key=lambda kv: -kv[1][2])
        queue = [b for b, _ in order]
        added = 0
        i = 0
        while i < len(queue):
            b = queue[i]
            i += 1
            d, _method, c = self.matches[b]
            if c < CONF_SHAPE_CAP:
                continue
            kb = self._kids(self.bf, b)
            kd = self._kids(self.df, d)
            if not kb or not kd or max(len(kb), len(kd)) > CG_MAX_KIDS:
                continue
            for x, y in self._align_kids(kb, kd):
                if not self.free(x, y) or not self._size_ok(x, y):
                    continue
                if self.add(x, y, "callgraph", conf):
                    queue.append(x)
                    added += 1
        return added

    # ---- monotone anchors ----
    def anchor_runs(self, min_conf=ANCHOR_MIN_CONF):
        """Monotone anchor runs that tolerate moved blocks (e.g. the CRT,
        which sits at a different place in the 1.14d link order).

        Layered longest chains: chain 1 is the longest monotone chain of all
        >= min_conf pairs, chain 2 the longest of the rest, and so on. Each
        maximal b-ordered run of one chain's pairs (>= RUN_MIN long) is a
        block; isolated pairs that fit no run are not anchors."""
        rest = {(b, v[0]) for b, v in self.matches.items()
                if v[2] >= min_conf}
        label = {}
        layer = 0
        while len(rest) >= RUN_MIN and layer < 8:
            chain = longest_monotone(rest)
            if len(chain) < RUN_MIN:
                break
            for p in chain:
                label[p] = layer
            rest -= chain
            layer += 1
        runs, cur, cur_l = [], [], None
        for p in sorted(label):
            if label[p] != cur_l or (cur and p[1] <= cur[-1][1]):
                if len(cur) >= RUN_MIN:
                    runs.append(cur)
                cur, cur_l = [], label[p]
            cur.append(p)
        if len(cur) >= RUN_MIN:
            runs.append(cur)
        return runs

    def anchors(self, min_conf=ANCHOR_MIN_CONF):
        return sorted(p for run in self.anchor_runs(min_conf) for p in run)

    def _windows(self):
        """Consecutive anchor pairs (b1, d1), (b2, d2) with d1 < d2; within a
        run always true, across a run boundary only when order holds."""
        bounds = self.anchors()
        return [(p, q) for p, q in zip(bounds, bounds[1:]) if p[1] < q[1]]

    # ---- layer 7: monotone DP alignment inside anchor windows ----
    def _callers(self, feats):
        cal = defaultdict(set)
        for e in feats:
            for c in feats[e]["calls"]:
                if c in feats:
                    cal[c].add(e)
        return cal

    def _context(self, b, d, cb, cd):
        """Fraction of b's matched callees/callers whose counterparts are
        callees/callers of d. None when b has no matched neighbours."""
        num = den = 0
        dk = set(self.df[d]["calls"])
        for x in self.bf[b]["calls"]:
            m = self.matches.get(x)
            if m is not None:
                den += 1
                num += m[0] in dk
        dc = cd.get(d, ())
        for x in cb.get(b, ()):
            m = self.matches.get(x)
            if m is not None:
                den += 1
                num += m[0] in dc
        return num / den if den else None

    def _pair_score(self, b, d, cb, cd):
        s = shape_score(self.bf[b], self.df[d])
        ctx = self._context(b, d, cb, cd)
        if ctx is None:
            return 0.9 * s, None
        return 0.6 * s + 0.4 * ctx, ctx

    def match_windows(self):
        cb, cd = self._callers(self.bf), self._callers(self.df)
        bkeys = sorted(self.bf)
        dkeys = sorted(self.df)
        added = 0
        skipped = 0
        for (b1, d1), (b2, d2) in self._windows():
            wb = [e for e in bkeys[bisect.bisect_right(bkeys, b1):
                                   bisect.bisect_left(bkeys, b2)]
                  if e not in self.used_b]
            wd = [e for e in dkeys[bisect.bisect_right(dkeys, d1):
                                   bisect.bisect_left(dkeys, d2)]
                  if e not in self.used_d]
            if not wb or not wd:
                continue
            if len(wb) * len(wd) > WINDOW_MAX_CELLS:
                skipped += 1
                continue
            for x, y, sc, ctx in self._dp_align(wb, wd, cb, cd):
                if sc < WINDOW_MIN_SCORE or not self._size_ok(x, y):
                    continue
                if sc >= 0.85 and (ctx or 0) >= 0.5:
                    conf = CONF_WINDOW_HI
                elif sc >= 0.75 or (len(wb) == 1 and len(wd) == 1
                                    and sc >= 0.70):
                    conf = CONF_WINDOW_MID
                else:
                    conf = CONF_WINDOW_LO
                if self.add(x, y, "window", conf):
                    added += 1
        self.window_stats = {"added": added, "windows_too_big": skipped}
        return added

    def _dp_align(self, wb, wd, cb, cd):
        """Maximum-weight monotone matching (free gaps): weight of a pair is
        its score minus the acceptance threshold, so weak pairs never help."""
        n, m = len(wb), len(wd)
        score = {}
        best = [[0.0] * (m + 1) for _ in range(n + 1)]
        move = [[0] * (m + 1) for _ in range(n + 1)]
        for i in range(1, n + 1):
            row, prow = best[i], best[i - 1]
            mv = move[i]
            x = wb[i - 1]
            for j in range(1, m + 1):
                a = prow[j]
                k = 1
                if row[j - 1] > a:
                    a = row[j - 1]
                    k = 2
                sc, ctx = self._pair_score(x, wd[j - 1], cb, cd)
                w = sc - WINDOW_MIN_SCORE
                if w > 0 and prow[j - 1] + w > a:
                    a = prow[j - 1] + w
                    k = 3
                    score[(i, j)] = (sc, ctx)
                row[j] = a
                mv[j] = k
        out = []
        i, j = n, m
        while i > 0 and j > 0:
            k = move[i][j]
            if k == 3:
                sc, ctx = score[(i, j)]
                out.append((wb[i - 1], wd[j - 1], sc, ctx))
                i -= 1
                j -= 1
            elif k == 2:
                j -= 1
            else:
                i -= 1
        return out[::-1]

    # ---- legacy layers (kept for comparison runs) ----
    def match_shape(self):
        left_b = [f for e, f in self.bf.items() if e not in self.used_b]
        left_d = [f for e, f in self.df.items() if e not in self.used_d]
        left_b = [f for f in left_b
                  if f["op_count"] >= SHAPE_MIN_OPS
                  and f["size"] >= SHAPE_MIN_SIZE]
        left_d = [f for f in left_d
                  if f["op_count"] >= SHAPE_MIN_OPS
                  and f["size"] >= SHAPE_MIN_SIZE]

        def bucket(f):
            return (len(f["calls"]) // 4, len(f["strs"]) // 4,
                    len(f["imps"]) // 4)
        by_bkt_d = defaultdict(list)
        for f in left_d:
            by_bkt_d[bucket(f)].append(f)
        cands = []
        for b in left_b:
            for d in by_bkt_d.get(bucket(b), ()):
                sb, sd = b["size"] + 1, d["size"] + 1
                if not (SHAPE_RATIO_LO <= sb / sd <= SHAPE_RATIO_HI):
                    continue
                score = shape_score(b, d)
                if score >= SHAPE_MIN_SCORE:
                    cands.append((score, b["entry"], d["entry"]))
        cands.sort(reverse=True)
        for score, b, d in cands:
            self.add(b, d, "shape", min(score, CONF_SHAPE_CAP))

    def match_linkorder(self):
        """Between consecutive >=0.95 anchors, equal-count unmatched runs map
        positionally (subsumed by match_windows; kept for tests/compare)."""
        bounds = sorted(((b, v[0]) for b, v in self.matches.items()
                         if v[2] >= LINKORDER_MIN_CONF))
        added = 0
        for (b1, d1), (b2, d2) in zip(bounds, bounds[1:]):
            wb = [e for e in self.bf
                  if b1 < e < b2 and e not in self.used_b]
            wd = [e for e in self.df
                  if d1 < e < d2 and e not in self.used_d]
            if not wb or len(wb) != len(wd) or len(wb) > LINKORDER_MAX_WINDOW:
                continue
            wb.sort()
            wd.sort()
            for x, y in zip(wb, wd):
                if not self._size_ok(x, y):
                    continue
                if shape_score(self.bf[x], self.df[y]) < LINKORDER_MIN_SHAPE:
                    continue
                if self.add(x, y, "linkorder", 0.70):
                    added += 1
        self.linkorder_added = added

    # ---- final audit ----
    def audit_monotone(self):
        """Every match must sit between its neighbouring anchors (b order).
        At a block boundary (run change) it must fit next to one of the two
        anchors. Failing matches below anchor confidence lose
        NONMONOTONE_PENALTY; all failures are counted per method."""
        bounds = self.anchors()
        bs = [b for b, _d in bounds]
        on_chain = set(bounds)
        same_run = set()
        for run in self.anchor_runs():
            same_run.update(zip(run, run[1:]))
        bad = Counter()
        for b, (d, method, conf) in list(self.matches.items()):
            if (b, d) in on_chain:
                self.monotone[b] = True
                continue
            i = bisect.bisect_left(bs, b)
            p = bounds[i - 1] if i > 0 else None
            q = bounds[i] if i < len(bounds) else None
            if p and q and (p, q) in same_run:
                ok = p[1] < d < q[1]
            else:
                ok = False
                if p:
                    ok = p[1] < d <= p[1] + 2 * (b - p[0]) + 0x1000
                if q and not ok:
                    ok = q[1] - 2 * (q[0] - b) - 0x1000 <= d < q[1]
            self.monotone[b] = ok
            if not ok:
                bad[method] += 1
                if conf < ANCHOR_MIN_CONF:
                    self.matches[b] = (d, method,
                                       round(max(0.3, conf
                                                 - NONMONOTONE_PENALTY), 3))
        self.nonmonotone = dict(sorted(bad.items()))
        return bad

    def run(self, file_line_pairs=(), prior_art_pairs=(), holdout=0,
            blind=False, fl_keys=True, legacy=False, hash_holdout=0):
        if prior_art_pairs:
            self.match_prior_art(prior_art_pairs)
        if file_line_pairs:
            self.match_file_line(file_line_pairs)
        self.match_exports()
        self.match_pcode_hash(hash_holdout)
        if fl_keys:
            self.match_file_line_keys(holdout=holdout, blind=blind)
        self.match_ghidra_names()
        self.match_strings()
        self.cg_added = [self.propagate_callgraph()]
        if legacy:
            self.match_linkorder()
            self.match_shape()
        else:
            self.window_added = [self.match_windows()]
            self.cg_added.append(self.propagate_callgraph(CONF_WINDOW_MID))
            self.window_added.append(self.match_windows())
        self.audit_monotone()


def cosine(a, b):
    if not a or not b:
        return 0.0
    if len(b) < len(a):
        a, b = b, a
    dot = sum(v * b.get(k, 0) for k, v in a.items())
    na = math.sqrt(sum(v * v for v in a.values()))
    nb = math.sqrt(sum(v * v for v in b.values()))
    return dot / (na * nb) if na and nb else 0.0


def jaccard(a, b):
    if not a and not b:
        return 0.5  # neutral: absence on both sides is weak evidence
    if not a or not b:
        return 0.0
    return len(a & b) / len(a | b)


def shape_score(b, d):
    cos = cosine(b["hist"], d["hist"])
    sr = math.exp(-abs(math.log((b["size"] + 1) / (d["size"] + 1))))
    cr = math.exp(-abs(math.log((b["op_count"] + 1) / (d["op_count"] + 1))))
    ij = jaccard(b["imps"], d["imps"])
    sj = jaccard(b["strs"], d["strs"])
    return 0.45 * cos + 0.20 * sr + 0.15 * cr + 0.10 * ij + 0.10 * sj


# --------------------------------------------------------------------------
# Driver
# --------------------------------------------------------------------------

def hexa(v):
    return "-0x%x" % -v if v < 0 else "0x%x" % v


def count_inversions(pairs):
    """Count d-order inversions when pairs are scanned by ascending b_addr
    (Fenwick tree, O(n log n))."""
    ds = sorted({d for _, d in pairs})
    rank = {d: i + 1 for i, d in enumerate(ds)}
    n = len(ds)
    tree = [0] * (n + 1)

    def update(i):
        while i <= n:
            tree[i] += 1
            i += i & -i

    def query(i):
        s = 0
        while i > 0:
            s += tree[i]
            i -= i & -i
        return s

    inv = seen = 0
    for _b, d in sorted(pairs):
        r = rank[d]
        inv += seen - query(r)
        update(r)
        seen += 1
    return inv


def validate_heldout(matcher, attr="fl_heldout"):
    """Per-method agreement of the final map with withheld truth pairs
    (__FILE__ pairs, or unique pcode_hash pairs)."""
    res = defaultdict(lambda: {"agree": 0, "disagree": 0})
    unmatched = 0
    examples = []
    truth = getattr(matcher, attr, {})
    for b, d in sorted(truth.items()):
        hit = matcher.matches.get(b)
        if hit is None:
            unmatched += 1
            continue
        key = "agree" if hit[0] == d else "disagree"
        res[hit[1]][key] += 1
        if key == "disagree" and len(examples) < 8:
            examples.append({"b": hexa(b), "expected_d": hexa(d),
                             "got_d": hexa(hit[0]), "method": hit[1]})
    tot_a = sum(v["agree"] for v in res.values())
    tot_d = sum(v["disagree"] for v in res.values())
    return {"heldout": len(truth),
            "unmatched": unmatched, "agree": tot_a, "disagree": tot_d,
            "precision": round(tot_a / (tot_a + tot_d), 4)
            if tot_a + tot_d else None,
            "by_method": dict(sorted(res.items())),
            "disagreements": examples}


def validate_named(matcher, named):
    """Coverage of community-named 1.14d addresses by the inverted map."""
    d_to_b = {v[0]: b for b, v in matcher.matches.items()}
    func = [x for x in named if x[2] == "func"]
    data = [x for x in named if x[2] != "func"]
    cov = Counter()
    covered = 0
    for d, _name, _kind in func:
        b = d_to_b.get(d)
        if b is None:
            continue
        covered += 1
        cov[matcher.matches[b][1]] += 1
    return {
        "named_func_entries": len(func),
        "named_func_addrs": len({d for d, _n, _k in func}),
        "covered_by_map": covered,
        "covered_by_method": dict(sorted(cov.items())),
        "named_data_entries": len(data),
        "named_data_addrs": len({d for d, _n, _k in data}),
        "data_addr_hits": sum(1 for d, _n, _k in data if d in d_to_b),
    }


def validate_ported(matcher, ported):
    """Check against d2-114-sources.toml [[ported]] b<->d pairs."""
    res = {}
    ported_by_conf = {}
    for p in ported:
        ported_by_conf.setdefault(p[4], []).append(p)
    for conf_tag in ("verified", "probable", "candidate"):
        subset = ported_by_conf.get(conf_tag, ())
        if not subset:
            continue
        agree = disagree = uncovered = notfn = 0
        dis_examples = []
        for b, d, name, _kind, _c in subset:
            hit = matcher.matches.get(b)
            if hit is None:
                if b not in matcher.bf and d not in matcher.df:
                    notfn += 1
                else:
                    uncovered += 1
                continue
            if hit[0] == d:
                agree += 1
            else:
                disagree += 1
                if len(dis_examples) < 5:
                    dis_examples.append({"name": name, "b": hexa(b),
                                         "expected_d": hexa(d),
                                         "got_d": hexa(hit[0]),
                                         "method": hit[1]})
        res[conf_tag] = {
            "entries": len(subset), "agree": agree, "disagree": disagree,
            "b_side_unmatched": uncovered,
            "neither_side_in_universe": notfn,
            "disagreements": dis_examples,
        }
    return res


def validate_pairs(matcher, pairs, label):
    """Agreement with an arbitrary (b, d) pair list (e.g. signature
    candidates); reported, never seeded."""
    agree = disagree = unmatched = outside = 0
    by = defaultdict(lambda: [0, 0])
    for b, d in sorted(set(pairs)):
        if b not in matcher.bf or d not in matcher.df:
            outside += 1
            continue
        hit = matcher.matches.get(b)
        if hit is None:
            unmatched += 1
        elif hit[0] == d:
            agree += 1
            by[hit[1]][0] += 1
        else:
            disagree += 1
            by[hit[1]][1] += 1
    return {"label": label, "agree": agree, "disagree": disagree,
            "unmatched": unmatched, "outside_universe": outside,
            "by_method_agree_disagree": {k: v for k, v in sorted(by.items())}}


def delta_clusters(matcher, top=10):
    code = Counter()
    d2gfx = Counter()
    for b, (d, _m, _c) in matcher.matches.items():
        if 0x401000 <= b < 0x690000:
            code[d - b] += 1
            if 0x4F0000 <= b < 0x540000:
                d2gfx[d - b] += 1
    fmt = lambda cc: {hexa(k): v for k, v in cc.most_common(top)}
    return {"code_delta_top": fmt(code),
            "d2gfx_region_delta_top": fmt(d2gfx)}


def build_stats(bf, df, matcher):
    per_method = Counter()
    per_tier = Counter()
    for d, method, conf in matcher.matches.values():
        per_method[method] += 1
        per_tier[tier_of(conf)] += 1
    n = len(matcher.matches)
    pairs = [(b, v[0]) for b, v in matcher.matches.items()]
    hipairs = [(b, v[0]) for b, v in matcher.matches.items()
               if v[2] >= 0.95]
    stats = {
        "functions_114b": len(bf),
        "functions_114d": len(df),
        "matched": n,
        "unmatched_114b": len(bf) - n,
        "unmatched_114d": len(df) - n,
        "match_rate_114b": round(n / len(bf), 4) if bf else 0.0,
        "by_method": dict(sorted(per_method.items())),
        "by_tier": dict(sorted(per_tier.items())),
        "rejected_claims": dict(sorted(matcher.rejected.items())),
        "anchors_monotone": len(matcher.anchors()),
        "anchor_runs": len(matcher.anchor_runs()),
        "anchors_ge_0.95": len(hipairs),
        "nonmonotone_by_method": getattr(matcher, "nonmonotone", {}),
        "callgraph_added": getattr(matcher, "cg_added", None),
        "window_added": getattr(matcher, "window_added", None),
        "inversions": {
            "all": count_inversions(pairs) if pairs else 0,
            "conf_ge_0.95": count_inversions(hipairs) if hipairs else 0,
        },
    }
    for attr, key in (("prior_art_stats", "prior_art"),
                      ("file_line_stats", "file_line_external"),
                      ("file_line_key_stats", "file_line"),
                      ("window_stats", "window_last")):
        if getattr(matcher, attr, None):
            stats[key] = getattr(matcher, attr)
    return stats


def resolve_anchor(matcher, bf, addr):
    if addr not in bf:
        return None
    hit = matcher.matches.get(addr)
    if hit is None:
        return {"b_addr": hexa(addr), "d_addr": None, "method": None,
                "confidence": 0.0}
    return {"b_addr": hexa(addr), "d_addr": hexa(hit[0]),
            "method": hit[1], "confidence": hit[2]}


def _read_pair_tsv(path):
    """TSV columns: d_addr, b_addr (research convention) -> {(b, d)}."""
    out = set()
    for line in open(path, encoding="utf-8"):
        t = line.split()
        if len(t) >= 2:
            try:
                out.add((int(t[1], 16), int(t[0], 16)))
            except ValueError:
                pass
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--b-meta", required=True)
    ap.add_argument("--b-pcode", required=True)
    ap.add_argument("--d-meta", required=True)
    ap.add_argument("--d-pcode", required=True)
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--cache-dir", help="feature cache directory")
    ap.add_argument("--anchor", action="append", default=[],
                    help="NAME=0xADDR (1.14b VA) to resolve in the report")
    ap.add_argument("--prior-art", metavar="TOML",
                    help="reimplementations.toml: named 1.14d addresses "
                         "(coverage) and b_candidate signatures (validated, "
                         "seeded only with --trust-prior-art)")
    ap.add_argument("--trust-prior-art", action="store_true")
    ap.add_argument("--sources-toml", metavar="TOML",
                    help="d2-114-sources.toml: [[ported]] pairs; 'verified' "
                         "ones are seeded with --seed-verified, all are "
                         "reported as validation")
    ap.add_argument("--seed-verified", action="store_true")
    ap.add_argument("--file-line-pairs", action="append", default=[],
                    metavar="TSV", help="legacy external __FILE__ pairs "
                    "(d_addr b_addr); validated only")
    ap.add_argument("--seed-pairs", action="append", default=[],
                    metavar="TSV", help="TSV of 'd_addr b_addr' trusted "
                    "anchor pairs (seeded at prior_art confidence)")
    ap.add_argument("--holdout", type=int, default=0, metavar="K",
                    help="withhold every K-th __FILE__ pair for validation")
    ap.add_argument("--hash-holdout", type=int, default=0, metavar="K",
                    help="withhold every K-th unique pcode_hash pair for "
                         "validation (small-function precision)")
    ap.add_argument("--blind", action="store_true",
                    help="withhold all __FILE__ pairs (validation run)")
    ap.add_argument("--legacy", action="store_true",
                    help="v1 linkorder + global shape layers instead of "
                         "windows (comparison only)")
    args = ap.parse_args(argv)

    t0 = time.time()
    bctx = BuildContext(json.load(open(args.b_meta, encoding="utf-8")))
    dctx = BuildContext(json.load(open(args.d_meta, encoding="utf-8")))
    print("loading 1.14b p-code features ...", file=sys.stderr)
    bf = features_from_jsonl(args.b_pcode, bctx, args.cache_dir)
    print("  %d functions (%.0fs)" % (len(bf), time.time() - t0),
          file=sys.stderr)
    print("loading 1.14d p-code features ...", file=sys.stderr)
    df = features_from_jsonl(args.d_pcode, dctx, args.cache_dir)
    print("  %d functions (%.0fs)" % (len(df), time.time() - t0),
          file=sys.stderr)

    matcher = Matcher(bf, df, bctx, dctx)
    seed_pairs = set()
    cand_pairs = set()
    named = []
    if args.prior_art:
        doc = tomllib.load(open(args.prior_art, "rb"))
        for e in doc["corpus_1_14d"]["named_address"]:
            named.append((int(e["addr"], 16), e["name"],
                          e.get("kind", "func")))
            if e.get("b_candidate"):
                cand_pairs.add((int(e["b_candidate"], 16),
                                int(e["addr"], 16)))
        if args.trust_prior_art:
            seed_pairs |= cand_pairs
    for p in args.seed_pairs:
        seed_pairs |= _read_pair_tsv(p)
    ported = None
    if args.sources_toml:
        doc = tomllib.load(open(args.sources_toml, "rb"))

        def as_addr(v):
            return int(v, 16) if isinstance(v, str) else int(v)

        ported = [(as_addr(e["va_114b"]), as_addr(e["va_114d"]),
                   e.get("name", ""), e.get("kind", "func"),
                   e.get("confidence", ""))
                  for e in doc.get("ported", [])]
        if args.seed_verified:
            seed_pairs |= {(b, d) for b, d, _n, k, c in ported
                           if c == "verified" and k == "func"}
    ext_fl = set()
    for p in args.file_line_pairs:
        ext_fl |= _read_pair_tsv(p)

    matcher.run(prior_art_pairs=sorted(seed_pairs), holdout=args.holdout,
                blind=args.blind, legacy=args.legacy,
                hash_holdout=args.hash_holdout)
    stats = build_stats(bf, df, matcher)
    if args.holdout or args.blind:
        stats["heldout_validation"] = validate_heldout(matcher)
    if args.hash_holdout:
        stats["hash_heldout_validation"] = validate_heldout(matcher,
                                                            "hash_heldout")
    if named:
        stats["named_validation"] = validate_named(matcher, named)
    if cand_pairs:
        stats["signature_candidates"] = validate_pairs(
            matcher, cand_pairs, "reimplementations.toml b_candidate")
    if ext_fl:
        stats["external_file_line"] = validate_pairs(
            matcher, ext_fl, "legacy fl_pairs TSV")
    if ported is not None:
        stats["ported_validation"] = validate_ported(matcher, ported)
    stats["deltas"] = delta_clusters(matcher)

    anchors = []
    for spec in args.anchor:
        name, _, addr = spec.partition("=")
        hit = resolve_anchor(matcher, bf, int(addr, 0))
        if hit is None:
            hit = {"b_addr": spec, "error": "not a 1.14b function entry"}
        anchors.append({"name": name, **hit})

    out = {
        "meta": {
            "version": NORM_VERSION,
            "b_meta": os.path.basename(args.b_meta),
            "b_pcode": os.path.basename(args.b_pcode),
            "d_meta": os.path.basename(args.d_meta),
            "d_pcode": os.path.basename(args.d_pcode),
            "image_range_114b": [hexa(bctx.lo), hexa(bctx.hi)],
            "image_range_114d": [hexa(dctx.lo), hexa(dctx.hi)],
            "holdout": args.holdout, "blind": args.blind,
            "hash_holdout": args.hash_holdout,
            "note": "Derived layout facts (addresses); no game bytes.",
        },
        "stats": stats,
        "anchors": anchors,
        "matches": [
            {"b_addr": hexa(b), "d_addr": hexa(v[0]),
             "method": v[1], "confidence": v[2], "tier": tier_of(v[2]),
             "monotone": matcher.monotone.get(b, True)}
            for b, v in sorted(matcher.matches.items())
        ],
    }
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    tmp = args.out + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(out, fh, indent=1)
        fh.write("\n")
    os.replace(tmp, args.out)

    print("stats: %s" % json.dumps(stats, indent=2))
    for a in anchors:
        print("anchor %s: %s" % (a["name"], json.dumps(a)))
    print("wrote %s (%d matches) in %.1fs"
          % (args.out, len(matcher.matches), time.time() - t0))
    return 0


if __name__ == "__main__":
    sys.exit(main())
