#!/usr/bin/env python3
"""port_names.py — names for the 1.14b Game.exe, from every source we have.

Collects community and fleet names (1.14b-direct, 1.14c+delta, 1.14d through
the version map), checks them against the Mac-twin module/TU attribution,
resolves conflicts and writes

  metadata/names/game114b_names.toml    tracked: address, name, module,
                                        source, confidence (+ evidence)
  metadata/names/game114b_modules.toml  tracked: module / source-file
                                        (TU) address ranges from mac_twin
  build/naming/game114b_symbols.tsv     symbol map for lifter / boot probe
  build/naming/report.json              coverage, conflicts, boot-path stats

Facts only (addresses, names, module/file names, counts); no code or bytes.

Subcommands:
  port      build the TOMLs + symbol map (default)
  symmap    rewrite only build/naming/game114b_symbols.tsv from the TOML
  lookup    ADDR... print the name/module of 1.14b addresses (interior ok)
  coverage  naming coverage of a list of 1.14b addresses (file or args)
  ghidra-apply TOML   (Ghidra post-script) rename functions/labels in the
            current program; never overwrites a non-default user name
            unless --force

Usage:
  python3 tools/recomp/port_names.py port
  python3 tools/recomp/port_names.py lookup 0x6256e0 0x4f2870
  tools/ghidra/run_headless.sh -k game114b_names priv/game/1.14b/PC/Game.exe \\
      tools/recomp/port_names.py ghidra-apply metadata/names/game114b_names.toml

Source weights and the confidence rule are documented in
docs/reversing/NAMES.md (section "Confidence").
"""

import bisect
import csv
import glob
import json
import os
import re
import sys
import tomllib
from collections import Counter, defaultdict

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(
    __file__)), "..", ".."))


def P(*parts):
    return os.path.join(ROOT, *parts)


DEFAULTS = {
    "map": P("build", "version_map", "game_114b_114d.json"),
    "b_meta": P("build", "ghidra", "game114b_meta.json"),
    "attrib": P("build", "mac_twin", "win114b_attrib.json"),
    "reimpl": P("metadata", "prior-art", "reimplementations.toml"),
    "sources": P("metadata", "prior-art", "d2-114-sources.toml"),
    "gfx": P("metadata", "prior-art", "d2gfx_slots_community.toml"),
    "fleet": P("metadata", "names", "fleet_verified.toml"),
    "boot": P("metadata", "boot", "boot_path.toml"),
    "menu": P("metadata", "boot", "menu_path.toml"),
    "harvest": P("build", "naming", "harvest"),
    "out_toml": P("metadata", "names", "game114b_names.toml"),
    "out_modules": P("metadata", "names", "game114b_modules.toml"),
    "out_syms": P("build", "naming", "game114b_symbols.tsv"),
    "out_report": P("build", "naming", "report.json"),
}

# Source reliability (0..1): how often the source's own address->name claim
# is right on ITS version. Fleet and research-verified entries are direct
# 1.14b proofs; community tables are usually right on their version.
SOURCE_WEIGHT = {
    "fleet": 0.99,
    "research-verified": 0.98,
    "pe_export": 0.99,
    "ghidra_fid": 0.93,
    "d2gfx-slots": 0.95,
    "boot_path": 0.95,
    "d2-dedicated-server": 0.90,
    "libd2": 0.90,
    "D2MOO": 0.90,
    "research-probable": 0.80,
    "research-candidate": 0.60,
}
DEFAULT_WEIGHT = 0.85
VERSION_PENALTY = {"1.14b": 1.0, "1.14c": 0.93, "1.14d": 1.0}

TIER_HIGH, TIER_MED = 0.88, 0.70

# namespace / prefix -> module
NS_MODULE = {
    "d2client": "D2Client", "d2game": "D2Game", "d2common": "D2Common",
    "fog": "Fog", "storm": "Storm", "d2win": "D2Win", "d2gfx": "D2Gfx",
    "d2cmp": "D2CMP", "d2lang": "D2Lang", "d2net": "D2Net",
    "d2launch": "D2Launch", "d2multi": "D2Multi", "d2sound": "D2Sound",
    "bnclient": "D2BNClient", "d2bnclient": "D2BNClient",
    "d2mcpclient": "D2MCPClient", "d2gdi": "D2Gdi", "d2ddraw": "D2DDraw",
    "d2glide": "D2Glide", "d2direct3d": "D2Direct3D", "d2hell": "D2Hell",
}
GENERIC_RE = re.compile(r"^(FUN|SUB|LAB|DAT|caseD|switchD|thunk|UNK|"
                        r"Ordinal)_|^(entry|default)$|@")


def hx(v):
    return "0x%x" % v


def as_int(v):
    if isinstance(v, int):
        return v
    v = str(v).strip()
    return int(v, 16) if v.lower().startswith("0x") else int(v, 0)


def module_of_name(name):
    """Module implied by a namespaced/prefixed community name, or None."""
    for sep in ("::", "."):
        if sep in name:
            head = name.split(sep, 1)[0].lower()
            if head in NS_MODULE:
                return NS_MODULE[head]
    m = re.match(r"^([A-Za-z0-9]+)_", name)
    if m and m.group(1).lower() in NS_MODULE:
        return NS_MODULE[m.group(1).lower()]
    return None


def c_symbol(name):
    """C-identifier form of a name (namespaces -> double underscore)."""
    s = name.replace("::", "__").replace(".", "_")
    s = re.sub(r"[^A-Za-z0-9_]", "_", s)
    if not s or s[0].isdigit():
        s = "_" + s
    return s


# --------------------------------------------------------------------------
# Inputs
# --------------------------------------------------------------------------

class Universe:
    """1.14b function entries (canonical seeded export) + interior lookup."""

    def __init__(self, meta_path):
        meta = json.load(open(meta_path, encoding="utf-8"))
        self.funcs = {}
        for f in meta["functions"]:
            self.funcs[f["entry"]] = f
        self.entries = sorted(self.funcs)
        self.exports = {e["address"]: e["name"]
                        for e in meta.get("exports", [])}
        self.sections = [s for s in meta["sections"]
                         if s.get("name") != "tdb"]

    def containing(self, addr):
        i = bisect.bisect_right(self.entries, addr) - 1
        if i < 0:
            return None
        e = self.entries[i]
        if addr < e + max(1, self.funcs[e].get("size", 1)):
            return e
        return None

    def section_of(self, addr):
        for s in self.sections:
            if s["start"] <= addr < s["end"]:
                return s.get("name")
        return None


class VersionMap:
    def __init__(self, path):
        doc = json.load(open(path, encoding="utf-8"))
        self.meta = doc.get("meta", {})
        self.b2d = {}
        self.d2b = {}
        for m in doc["matches"]:
            b, d = as_int(m["b_addr"]), as_int(m["d_addr"])
            rec = (m["method"], float(m["confidence"]),
                   m.get("monotone", True))
            self.b2d[b] = (d,) + rec
            self.d2b[d] = (b,) + rec


def load_attrib(path):
    if not os.path.exists(path):
        return {}
    doc = json.load(open(path, encoding="utf-8"))
    return {as_int(k): v for k, v in doc["functions"].items()}


class Cand:
    """One name claim: `name` for `addr` on `version`."""
    __slots__ = ("version", "addr", "name", "kind", "source", "license",
                 "evidence", "weight")

    def __init__(self, version, addr, name, kind, source, license="",
                 evidence="", weight=None):
        self.version = version
        self.addr = addr
        self.name = name.strip()
        self.kind = kind
        self.source = source
        self.license = license
        self.evidence = evidence
        self.weight = SOURCE_WEIGHT.get(source, DEFAULT_WEIGHT) \
            if weight is None else weight


def src_reimpl(path):
    if not os.path.exists(path):
        return []
    doc = tomllib.load(open(path, "rb"))
    out = []
    for e in doc.get("corpus_1_14d", {}).get("named_address", []):
        src = e.get("src", "")
        sid = src.split("/", 1)[0]
        out.append(Cand("1.14d", as_int(e["addr"]), e["name"],
                        e.get("kind", "func"), sid, "MIT",
                        "metadata/prior-art/reimplementations.toml (%s)"
                        % src))
    return out


def src_sources(path):
    if not os.path.exists(path):
        return []
    doc = tomllib.load(open(path, "rb"))
    out = []
    for e in doc.get("ported", []):
        conf = e.get("confidence", "candidate")
        out.append(Cand("1.14b", as_int(e["va_114b"]), e["name"],
                        e.get("kind", "func"), "research-" + conf,
                        "", "d2-114-sources.toml [[ported]] %s via %s: %s"
                        % (e.get("source", "?"), conf, e.get("method", ""))))
    return out


def src_gfx(path):
    """D2Gfx driver-table slots: 1.14b wrappers and per-backend impls."""
    if not os.path.exists(path):
        return []
    doc = tomllib.load(open(path, "rb"))
    out = []
    ev = "metadata/prior-art/d2gfx_slots_community.toml slot %d"
    for s in doc.get("slot", []):
        slot = s["d2moo_name"]
        base = slot[2:] if slot.startswith("pf") else slot
        for key, prefix in (("gdi_114b", "GDI"), ("ddraw_114b", "DDraw"),
                            ("glide_114b", "Glide"), ("d3d_114b", "D3D")):
            if s.get(key):
                out.append(Cand("1.14b", as_int(s[key]),
                                "%s_%s" % (prefix, base), "func",
                                "d2gfx-slots", "", ev % s["index"]))
        wrappers = s.get("wrapper_114b") or []
        names = s.get("ord_110_names") or []
        if len(wrappers) == 1 and len(names) == 1:
            out.append(Cand("1.14b", as_int(wrappers[0]), names[0], "func",
                            "d2gfx-slots", "MIT (D2MOO .def name)",
                            ev % s["index"]))
    meta = doc.get("meta", {})
    for k, nm in (("table_ptr_114b", "gpfnGraphics"),
                  ("mode_tables_114b", "gpGfxModeDriverTables"),
                  ("settings_114b", "gGfxSettings"),
                  ("helpers_114b", "gGfxHelpers")):
        if meta.get(k):
            out.append(Cand("1.14b", as_int(meta[k]), nm, "data",
                            "d2gfx-slots", "", "d2gfx_slots_community.toml"
                            " [meta] " + k))
    for ent in meta.get("helpers_114b_entries", []):
        a, _, nm = ent.partition(" ")
        if nm and nm != "?":
            out.append(Cand("1.14b", as_int(a), "D2GFX_Helper_" + nm, "func",
                            "d2gfx-slots", "", "d2gfx_slots_community.toml"
                            " helpers_114b_entries"))
    return out


def src_fleet(path):
    if not os.path.exists(path):
        return []
    doc = tomllib.load(open(path, "rb"))
    return [Cand("1.14b", as_int(e["address"]), e["name"], e["kind"],
                 "fleet", "", "%s: %s" % (e["agent"], e["evidence"]))
            for e in doc.get("entry", [])]


def src_boot(path):
    """boot_path.toml stage primaries get a readable boot_<stage> name."""
    if not os.path.exists(path):
        return []
    doc = tomllib.load(open(path, "rb"))
    out = []
    for st in doc.get("stage", []):
        if "va" in st:
            out.append(Cand("1.14b", as_int(st["va"]), "boot_" + st["id"],
                            "func", "boot_path", "",
                            "metadata/boot/boot_path.toml stage %s"
                            % st["id"], weight=0.80))
    return out


def src_meta(univ):
    """Ghidra Function-ID / analyzer names and PE exports on 1.14b."""
    out = []
    for e, f in univ.funcs.items():
        n = f.get("name") or ""
        if f.get("is_thunk") or GENERIC_RE.search(n):
            continue
        out.append(Cand("1.14b", e, n, "func", "ghidra_fid", "",
                        "build/ghidra/game114b_meta.json"))
    for a, n in univ.exports.items():
        if n and not GENERIC_RE.search(n):
            out.append(Cand("1.14b", a, n, "func", "pe_export", "",
                            "Game.exe export table"))
    return out


def src_harvest(dirpath):
    """build/naming/harvest/*.tsv (version addr name kind source license
    evidence); ord:* rows are kept aside for ordinal bridging."""
    rows, ords = [], []
    for p in sorted(glob.glob(os.path.join(dirpath, "*.tsv"))):
        with open(p, encoding="utf-8", newline="") as fh:
            for r in csv.DictReader(fh, delimiter="\t"):
                try:
                    ver = (r.get("version") or "").strip()
                    if ver.startswith("ord:"):
                        ords.append(r)
                        continue
                    if ver not in ("1.14b", "1.14c", "1.14d"):
                        continue
                    addr = as_int(r["addr"])
                except (ValueError, KeyError, TypeError):
                    continue
                name = (r.get("name") or "").strip()
                if not name:
                    continue
                kind = (r.get("kind") or "func").strip()
                rows.append(Cand(ver, addr, name, kind,
                                 (r.get("source") or os.path.basename(p)
                                  ).strip(),
                                 (r.get("license") or "").strip(),
                                 (r.get("evidence") or "").strip()))
    return rows, ords


def _ordver(v):
    v = v.lower()
    return "1.10f" if v in ("1.10", "1.10f", "1.10s") else v


def bridge_ordinals(cands, ords):
    """Ordinal bridging: a source row naming a 1.14d address, plus the same
    source's ordinal for that name in some DLL-era version, plus D2MOO's
    name for that (version, DLL, ordinal) -> a D2MOO-style 1.14d name."""
    d2moo = {}
    for r in ords:
        src = (r.get("source") or "").strip()
        if not src.startswith("d2moo"):
            continue
        _o, ver, dll = r["version"].split(":")[:3]
        try:
            d2moo.setdefault((_ordver(ver), dll.lower(), int(r["addr"], 0)),
                             r["name"].strip())
        except ValueError:
            pass
    by_name = defaultdict(list)
    for r in ords:
        src = (r.get("source") or "").strip()
        if src.startswith("d2moo"):
            continue
        _o, ver, dll = r["version"].split(":")[:3]
        try:
            by_name[(src, r["name"].strip())].append(
                (_ordver(ver), dll.lower(), int(r["addr"], 0)))
        except ValueError:
            pass
    out = []
    seen = set()
    for c in cands:
        if c.version != "1.14d" or (c.source, c.name) not in by_name:
            continue
        for ver, dll, ordn in sorted(by_name[(c.source, c.name)]):
            nm = d2moo.get((ver, dll, ordn))
            if nm and (c.addr, nm) not in seen:
                seen.add((c.addr, nm))
                out.append(Cand("1.14d", c.addr, nm, c.kind, "d2moo_def",
                                "MIT", "D2MOO .def %s %s ordinal %d, bridged"
                                " by %s row %r" % (ver, dll, ordn, c.source,
                                                   c.name), weight=0.86))
                break
    return out


# --------------------------------------------------------------------------
# Porting
# --------------------------------------------------------------------------

def c114c_to_b(addr, deltas):
    for lo, hi, dl in deltas:
        if lo <= addr < hi:
            return addr + dl
    return None


def load_deltas(path):
    if not os.path.exists(path):
        return []
    doc = tomllib.load(open(path, "rb"))
    return [(as_int(d["from_va"]), as_int(d["to_va"]), as_int(d["delta"]))
            for d in doc.get("delta_114c_to_114b", [])]


class Claim:
    """A candidate resolved onto a 1.14b address."""
    __slots__ = ("b", "cand", "via", "conf", "interior")

    def __init__(self, b, cand, via, conf, interior=False):
        self.b = b
        self.cand = cand
        self.via = via
        self.conf = conf
        self.interior = interior


def resolve(cands, univ, vmap, deltas, log):
    """Turn every candidate into zero or one Claim on a 1.14b address."""
    claims = []
    why = Counter()
    for c in cands:
        if c.kind == "interior":
            why["interior:skipped (patch sites / mid-function)"] += 1
            continue
        if c.kind in ("data", "ptr"):
            if c.version == "1.14b":
                claims.append(Claim(c.addr, c, "direct", c.weight))
                why["data:direct"] += 1
            elif c.version == "1.14c":
                b = c114c_to_b(c.addr, deltas)
                if b is None:
                    why["data:1.14c_no_delta"] += 1
                    continue
                claims.append(Claim(b, c, "1.14c+delta %s" % hx(c.addr),
                                    c.weight * VERSION_PENALTY["1.14c"]))
                why["data:1.14c"] += 1
            else:
                why["data:1.14d_unmapped"] += 1  # needs the data map
            continue
        if c.version == "1.14b":
            if c.addr in univ.funcs:
                claims.append(Claim(c.addr, c, "direct", c.weight))
                why["func:direct"] += 1
            elif c.kind == "label":
                claims.append(Claim(c.addr, c, "direct-label", c.weight,
                                    interior=True))
                why["label:direct"] += 1
            else:
                e = univ.containing(c.addr)
                if e is not None:
                    claims.append(Claim(c.addr, c, "direct-interior of %s"
                                        % hx(e), c.weight, interior=True))
                    why["func:direct_interior"] += 1
                else:
                    claims.append(Claim(c.addr, c, "direct-nofunc",
                                        c.weight * 0.9, interior=True))
                    why["func:direct_not_a_function"] += 1
            continue
        if c.version == "1.14c":
            b = c114c_to_b(c.addr, deltas)
            if b is None:
                why["func:1.14c_no_delta"] += 1
                continue
            if b in univ.funcs:
                claims.append(Claim(b, c, "1.14c+delta %s" % hx(c.addr),
                                    c.weight * VERSION_PENALTY["1.14c"]))
                why["func:1.14c"] += 1
            else:
                why["func:1.14c_not_entry"] += 1
            continue
        # 1.14d -> 1.14b through the version map
        hit = vmap.d2b.get(c.addr)
        if hit is None:
            why["func:1.14d_unmapped"] += 1
            continue
        b, method, mconf, mono = hit
        claims.append(Claim(b, c, "1.14d %s %s %.2f%s"
                            % (hx(c.addr), method, mconf,
                               "" if mono else " nonmonotone"),
                            c.weight * mconf))
        why["func:1.14d_mapped"] += 1
    log["resolve"] = dict(sorted(why.items()))
    return claims


def norm_key(name):
    """Comparison key: last namespace component, case/underscore-folded."""
    tail = re.split(r"::|\.", name)[-1]
    return re.sub(r"[^a-z0-9]", "", tail.lower())


D2MOO_STYLE = re.compile(r"^[A-Z][A-Z0-9]*(?:_[A-Z0-9]+)*_[A-Za-z0-9_]+$")
QUALITY_SOURCE = {"D2MOO": 2.0, "d2moo_def": 2.0, "d2moo_114d": 2.0,
                  "d2-dedicated-server": 1.0, "dedicated_server_map": 1.0,
                  "dedicated_server_code": 0.9, "libd2": 1.0,
                  "research-verified": 1.0, "d2gfx-slots": 1.0,
                  "plugy": 0.6, "charon": 0.6, "d2bsng": 0.5, "d2bs": 0.5,
                  "fleet": 0.5, "ghidra_fid": 0.8, "pe_export": 1.0,
                  "boot_path": -1.0}


def display_name(name):
    """Namespaced community names show their D2MOO-style tail
    (D2Game::Game::Server::QSERVER_TickAllGames -> QSERVER_TickAllGames)."""
    if "::" in name:
        tail = name.rsplit("::", 1)[1]
        if D2MOO_STYLE.match(tail):
            return tail
    return name


def name_quality(cl):
    n = display_name(cl.cand.name)
    q = QUALITY_SOURCE.get(cl.cand.source, 0.3)
    if GENERIC_RE.search(n):
        q -= 6.0  # analyzer placeholder (FUN_/SUB_/...): a real name always
        #            wins; D2MOO_STYLE would otherwise match hex tails
    elif D2MOO_STYLE.match(n):
        q += 3.0
    elif "::" in n:
        q += 1.0
    if len(n) < 6 or n[:1].islower() and "_" not in n:
        q -= 3.0
    if re.search(r"\d{4,}$", n) or n.startswith(("FID_conflict", "D2Common1",
                                                 "Ordinal")):
        q -= 2.0
    return q


def pick(claims_at, attrib_mod):
    """Choose the primary name among claims for one address; returns
    (primary_claim, aliases, conf, notes)."""
    notes = []
    groups = defaultdict(list)
    for cl in claims_at:
        groups[norm_key(cl.cand.name)].append(cl)

    def gscore(cls):
        # independent sources agreeing on the same name reinforce it
        srcs = {c.cand.source for c in cls}
        best = max(c.conf for c in cls)
        return min(0.995, best + 0.04 * (len(srcs) - 1))

    ranked = sorted(groups.values(), key=lambda g: -gscore(g))
    conf = gscore(ranked[0])
    # The address evidence is the best claim; the displayed name is the
    # best-quality name among claims of comparable confidence (synonyms).
    near = [c for g in ranked if gscore(g) >= conf - 0.15 for c in g]
    primary = max(near, key=lambda c: (name_quality(c), c.conf))
    if GENERIC_RE.search(display_name(primary.cand.name)):
        notes.append("placeholder name only (no community name found)")
    aliases = []
    for g in ranked:
        for c in g:
            for n in (c.cand.name, display_name(c.cand.name)):
                if n != display_name(primary.cand.name) and \
                        n not in aliases:
                    aliases.append(n)
    if len(ranked) > 1:
        notes.append("%d distinct names" % len(ranked))
    nm_mod = module_of_name(primary.cand.name)
    if attrib_mod and nm_mod:
        if attrib_mod == nm_mod:
            conf = min(0.995, conf + 0.05)
            notes.append("module agrees with Mac twin")
        else:
            # Community namespaces are often the author's own grouping
            # (d2-dedicated-server files server-unit code under D2Common),
            # so a mismatch is weak evidence against the name itself.
            conf -= 0.05
            notes.append("MODULE CONFLICT: name says %s, Mac twin says %s"
                         % (nm_mod, attrib_mod))
    return primary, aliases, conf, notes


def tier(conf):
    if conf >= TIER_HIGH:
        return "high"
    if conf >= TIER_MED:
        return "medium"
    return "low"


def toml_str(s):
    return '"%s"' % (str(s).replace("\\", "\\\\").replace('"', '\\"')
                     .replace("\n", " "))


def module_ranges(attrib, univ):
    """Contiguous module / source-file runs in 1.14b address order."""
    runs_mod, runs_file = [], []
    for e in univ.entries:
        a = attrib.get(e)
        if not a or univ.funcs[e].get("is_thunk"):
            continue
        end = e + max(1, univ.funcs[e].get("size", 1))
        mod = a.get("module")
        if mod:
            if runs_mod and runs_mod[-1][2] == mod:
                runs_mod[-1][1] = end
                runs_mod[-1][3] += 1
            else:
                runs_mod.append([e, end, mod, 1])
        sf = a.get("source_file")
        if sf:
            how = a.get("file_how", "")
            if runs_file and runs_file[-1][2] == sf:
                runs_file[-1][1] = end
                runs_file[-1][3] += 1
                runs_file[-1][5][how] += 1
            else:
                runs_file.append([e, end, sf, 1, mod, Counter({how: 1})])
    return runs_mod, runs_file


def cmd_port(args):
    log = {}
    univ = Universe(DEFAULTS["b_meta"])
    vmap = VersionMap(DEFAULTS["map"])
    attrib = load_attrib(DEFAULTS["attrib"])
    deltas = load_deltas(DEFAULTS["sources"])
    cands = []
    per_src = Counter()
    for fn, arg in ((src_fleet, DEFAULTS["fleet"]),
                    (src_sources, DEFAULTS["sources"]),
                    (src_gfx, DEFAULTS["gfx"]),
                    (src_reimpl, DEFAULTS["reimpl"]),
                    (src_boot, DEFAULTS["boot"])):
        got = fn(arg)
        cands += got
    cands += src_meta(univ)
    hv, ords = src_harvest(DEFAULTS["harvest"])
    cands += hv
    br = bridge_ordinals(cands, ords)
    cands += br
    log["ordinal_rows"] = len(ords)
    log["ordinal_bridged"] = len(br)
    for c in cands:
        per_src[(c.source, c.version)] += 1
    log["candidates"] = {"%s@%s" % k: v for k, v in sorted(per_src.items())}
    claims = resolve(cands, univ, vmap, deltas, log)

    by_b = defaultdict(list)
    for cl in claims:
        by_b[(cl.b, cl.cand.kind in ("data", "ptr"))].append(cl)

    entries = []
    for (b, is_data), cls in sorted(by_b.items()):
        a = attrib.get(b) or {}
        amod = a.get("module") if not is_data else None
        primary, aliases, conf, notes = pick(cls, amod)
        rec = {
            "address": b,
            "name": display_name(primary.cand.name),
            "kind": "data" if is_data else (
                "label" if primary.interior else "func"),
            "module": amod or module_of_name(primary.cand.name) or "",
            "source": primary.cand.source,
            "confidence": tier(conf),
            "score": round(conf, 3),
            "via": primary.via,
            "evidence": primary.cand.evidence,
            "aliases": aliases,
            "sources": sorted({c.cand.source for c in cls}),
            "notes": notes,
        }
        if a.get("source_file"):
            rec["file"] = a["source_file"]
        entries.append(rec)

    # global name collisions: the same name on two addresses
    by_name = defaultdict(list)
    for r in entries:
        by_name[r["name"]].append(r)
    collisions = []
    for name, rs in by_name.items():
        if len(rs) < 2:
            continue
        rs.sort(key=lambda r: -r["score"])
        collisions.append({"name": name,
                           "addresses": [hx(r["address"]) for r in rs]})
        for r in rs[1:]:
            r["notes"].append("name also claimed at %s (higher score)"
                              % hx(rs[0]["address"]))
            r["score"] = round(r["score"] - 0.2, 3)
            r["confidence"] = tier(r["score"])
    # unique C symbols
    seen = Counter()
    for r in sorted(entries, key=lambda r: (-r["score"], r["address"])):
        s = c_symbol(r["name"])
        seen[s] += 1
        r["sym"] = s if seen[s] == 1 else "%s_%x" % (s, r["address"])

    write_names_toml(entries, univ, vmap, log, DEFAULTS["out_toml"])
    runs_mod, runs_file = module_ranges(attrib, univ)
    write_modules_toml(runs_mod, runs_file, attrib, DEFAULTS["out_modules"])
    write_symbols(entries, DEFAULTS["out_syms"])

    report = build_report(entries, univ, attrib, log, collisions)
    os.makedirs(os.path.dirname(DEFAULTS["out_report"]), exist_ok=True)
    with open(DEFAULTS["out_report"], "w", encoding="utf-8") as fh:
        json.dump(report, fh, indent=1)
    print(json.dumps(report["summary"], indent=1))
    return 0


def menu_functions(doc):
    """Function entries a menu_path.toml reaches (stages + hazard owners)."""
    out = set()
    for st in doc.get("stage", []):
        out.update(st.get("functions", []))
    for hz in doc.get("hazard", []):
        if isinstance(hz.get("owning_function"), int):
            out.add(hz["owning_function"])
    return out


def build_report(entries, univ, attrib, log, collisions):
    funcs = [r for r in entries if r["kind"] == "func"]
    named = {r["address"] for r in funcs}
    summary = {
        "entries": len(entries),
        "functions_named": len(funcs),
        "functions_total": len(univ.funcs),
        "data_named": sum(1 for r in entries if r["kind"] == "data"),
        "labels_named": sum(1 for r in entries if r["kind"] == "label"),
        "by_confidence": dict(Counter(r["confidence"] for r in entries)),
        "by_source": dict(Counter(r["source"] for r in entries)
                          .most_common()),
        "module_conflicts": sum(1 for r in entries
                                if any("MODULE CONFLICT" in n
                                       for n in r["notes"])),
        "name_collisions": len(collisions),
        "multi_source_agree": sum(1 for r in entries
                                  if len(r["sources"]) > 1),
    }
    # boot / menu path coverage
    menu = DEFAULTS["menu"]
    if os.path.exists(menu):
        doc = tomllib.load(open(menu, "rb"))
        reached = menu_functions(doc) & set(univ.funcs)
        summary["menu_path_functions"] = len(reached)
        summary["menu_path_named"] = len(reached & named)
        summary["menu_path_module_known"] = sum(
            1 for e in reached if (attrib.get(e) or {}).get("module"))
    return {"summary": summary, "log": log, "collisions": collisions,
            "module_conflicts": [
                {"address": hx(r["address"]), "name": r["name"],
                 "notes": r["notes"], "via": r["via"]}
                for r in entries
                if any("MODULE CONFLICT" in n for n in r["notes"])]}


def write_names_toml(entries, univ, vmap, log, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    cnt = Counter(r["confidence"] for r in entries)
    lines = [
        "# game114b_names.toml — names for LoD Game.exe 1.14b (image base",
        "# 0x400000). GENERATED by tools/recomp/port_names.py; do not edit by",
        "# hand (add direct 1.14b facts to metadata/names/fleet_verified.toml",
        "# instead and re-run). Facts only: addresses, names, module/file",
        "# attribution, provenance. Method and confidence rule:",
        "# docs/reversing/NAMES.md.",
        "#",
        "# Fields: address (1.14b VA), name (as published by the source),",
        "#   sym (unique C identifier), kind (func|data|label), module (Mac-",
        "#   twin attribution or name namespace), source (primary provenance),",
        "#   confidence (high|medium|low), score, via (how the address was",
        "#   reached: direct / 1.14c+delta / 1.14d <addr> <map method> <map",
        "#   conf>), evidence, sources (all agreeing providers), aliases,",
        "#   file (Mac-twin source file), notes.",
        "",
        "[meta]",
        "schema = 1",
        'binary = "Game.exe"',
        'version = "1.14b"',
        "image_base = 0x400000",
        "functions_in_universe = %d" % len(univ.funcs),
        "entries = %d" % len(entries),
        "high = %d" % cnt.get("high", 0),
        "medium = %d" % cnt.get("medium", 0),
        "low = %d" % cnt.get("low", 0),
        "version_map = %s" % toml_str("build/version_map/game_114b_114d.json"
                                      " (version_match.py v%s)"
                                      % vmap.meta.get("version", "?")),
        "",
    ]
    for r in sorted(entries, key=lambda r: (r["address"], r["kind"])):
        lines.append("[[name]]")
        lines.append("address = 0x%x" % r["address"])
        lines.append("name = %s" % toml_str(r["name"]))
        lines.append("sym = %s" % toml_str(r["sym"]))
        lines.append("kind = %s" % toml_str(r["kind"]))
        lines.append("module = %s" % toml_str(r["module"]))
        lines.append("source = %s" % toml_str(r["source"]))
        lines.append("confidence = %s" % toml_str(r["confidence"]))
        lines.append("score = %.3f" % r["score"])
        lines.append("via = %s" % toml_str(r["via"]))
        if r["evidence"]:
            lines.append("evidence = %s" % toml_str(r["evidence"]))
        if len(r["sources"]) > 1:
            lines.append("sources = [%s]" % ", ".join(
                toml_str(s) for s in r["sources"]))
        if r["aliases"]:
            lines.append("aliases = [%s]" % ", ".join(
                toml_str(s) for s in r["aliases"][:8]))
        if r.get("file"):
            lines.append("file = %s" % toml_str(r["file"]))
        if r["notes"]:
            lines.append("notes = [%s]" % ", ".join(
                toml_str(s) for s in r["notes"]))
        lines.append("")
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    os.replace(tmp, path)
    tomllib.load(open(path, "rb"))  # must parse


def write_modules_toml(runs_mod, runs_file, attrib, path):
    lines = [
        "# game114b_modules.toml — module and source-file (TU) address ranges",
        "# of LoD Game.exe 1.14b, from the Mac 1.14b twin (tools/recomp/",
        "# mac_twin.py; build/mac_twin/win114b_attrib.json). GENERATED by",
        "# tools/recomp/port_names.py. Facts only.",
        "#",
        "# [[module]]: maximal runs of functions attributed to one former DLL",
        "#   (start inclusive, end exclusive = last function end).",
        "# [[tu]]: maximal runs attributed to one source file; `how` counts",
        "#   the attribution kinds (direct = the function passes this",
        "#   __FILE__ itself; mac-* = via the matched Mac function; win-fill /",
        "#   module-fill = inside a same-file/module run). Runs that contain",
        "#   no direct or mac-direct anchor are inferred.",
        "",
        "[meta]",
        "schema = 1",
        "modules = %d" % len(runs_mod),
        "tus = %d" % len(runs_file),
        "",
    ]
    for s, e, mod, n in runs_mod:
        lines += ["[[module]]", "start = 0x%x" % s, "end = 0x%x" % e,
                  "module = %s" % toml_str(mod), "functions = %d" % n, ""]
    for s, e, sf, n, mod, how in runs_file:
        lines += ["[[tu]]", "start = 0x%x" % s, "end = 0x%x" % e,
                  "file = %s" % toml_str(sf),
                  "module = %s" % toml_str(mod or ""),
                  "functions = %d" % n,
                  "how = {%s}" % ", ".join("%s = %d" % (
                      re.sub(r"[^a-z_]", "_", k or "none"), v)
                      for k, v in sorted(how.items())), ""]
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    os.replace(tmp, path)
    tomllib.load(open(path, "rb"))


def write_symbols(entries, path):
    """addr<TAB>sym<TAB>kind<TAB>module<TAB>confidence<TAB>name — sorted by
    address; the format the lifter/boot probe hooks read."""
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        fh.write("# addr\tsym\tkind\tmodule\tconfidence\tname\n")
        for r in sorted(entries, key=lambda r: r["address"]):
            fh.write("0x%08x\t%s\t%s\t%s\t%s\t%s\n" % (
                r["address"], r["sym"], r["kind"], r["module"] or "-",
                r["confidence"], r["name"]))
    os.replace(tmp, path)


# --------------------------------------------------------------------------
# Consumers
# --------------------------------------------------------------------------

class Names:
    """Read side for other tools: name lookup incl. interior addresses."""

    def __init__(self, toml_path=None, meta_path=None, modules_path=None):
        doc = tomllib.load(open(toml_path or DEFAULTS["out_toml"], "rb"))
        self.by_addr = {}
        for r in doc.get("name", []):
            if r["kind"] != "data" or r["address"] not in self.by_addr:
                self.by_addr[r["address"]] = r
        self.univ = Universe(meta_path or DEFAULTS["b_meta"]) \
            if os.path.exists(meta_path or DEFAULTS["b_meta"]) else None
        self.tus = []
        mp = modules_path or DEFAULTS["out_modules"]
        if os.path.exists(mp):
            mdoc = tomllib.load(open(mp, "rb"))
            self.tus = sorted((t["start"], t["end"], t["file"], t["module"])
                              for t in mdoc.get("tu", []))
            self.mods = sorted((m["start"], m["end"], m["module"])
                               for m in mdoc.get("module", []))
        else:
            self.mods = []

    def module_at(self, addr):
        i = bisect.bisect_right(self.mods, (addr, 1 << 40, "")) - 1
        if i >= 0 and self.mods[i][0] <= addr < self.mods[i][1]:
            return self.mods[i][2]
        return None

    def describe(self, addr):
        """'name+0xoff [module]' for any 1.14b address."""
        r = self.by_addr.get(addr)
        if r is not None:
            return "%s [%s]" % (r["name"], r["module"] or "?")
        if self.univ:
            e = self.univ.containing(addr)
            if e is not None:
                r = self.by_addr.get(e)
                base = r["name"] if r else "FUN_%08x" % e
                mod = (r and r["module"]) or self.module_at(e) or "?"
                return "%s+0x%x [%s]" % (base, addr - e, mod)
        return "%s [%s]" % (hx(addr), self.module_at(addr) or "?")


def cmd_lookup(argv):
    n = Names()
    for a in argv:
        addr = as_int(a)
        print("%s  %s" % (hx(addr), n.describe(addr)))
    return 0


def cmd_coverage(argv):
    n = Names()
    addrs = []
    for a in argv:
        if os.path.exists(a):
            addrs += [as_int(t) for t in re.findall(r"0x[0-9a-fA-F]+",
                                                    open(a).read())]
        else:
            addrs.append(as_int(a))
    funcs = {n.univ.containing(a) for a in addrs} - {None}
    named = [f for f in funcs if f in n.by_addr]
    print("addresses %d -> functions %d, named %d (%.1f%%)" % (
        len(addrs), len(funcs), len(named),
        100.0 * len(named) / max(1, len(funcs))))
    print("by confidence:", dict(Counter(n.by_addr[f]["confidence"]
                                         for f in named)))
    return 0


def cmd_symmap(_argv):
    doc = tomllib.load(open(DEFAULTS["out_toml"], "rb"))
    write_symbols(doc.get("name", []), DEFAULTS["out_syms"])
    print("wrote", DEFAULTS["out_syms"])
    return 0


# --------------------------------------------------------------------------
# Ghidra side (PyGhidra post-script; `currentProgram` is injected)
# --------------------------------------------------------------------------

def ghidra_apply(toml_path, force=False, min_conf="low"):  # pragma: no cover
    from ghidra.program.model.symbol import SourceType  # noqa
    prog = currentProgram  # noqa: F821
    fm = prog.getFunctionManager()
    st = prog.getSymbolTable()
    af = prog.getAddressFactory().getDefaultAddressSpace()
    order = {"low": 0, "medium": 1, "high": 2}
    doc = tomllib.load(open(toml_path, "rb"))
    done = skipped = labels = 0
    for r in doc.get("name", []):
        if order[r["confidence"]] < order[min_conf]:
            continue
        a = af.getAddress(r["address"])
        nm = r["sym"]
        f = fm.getFunctionAt(a) if r["kind"] == "func" else None
        if f is not None:
            cur = f.getName()
            if not force and not cur.startswith("FUN_") and \
                    f.getSymbol().getSource() == SourceType.USER_DEFINED:
                skipped += 1
                continue
            f.setName(nm, SourceType.IMPORTED)
            done += 1
        else:
            st.createLabel(a, nm, SourceType.IMPORTED)
            labels += 1
        setPlateComment(a, "%s | %s | %s | %s" % (  # noqa: F821
            r["name"], r["module"], r["source"], r["confidence"]))
    print("port_names: renamed %d functions, %d labels, skipped %d user names"
          % (done, labels, skipped))


def _in_ghidra():
    try:
        currentProgram  # noqa: F821,B018
        return True
    except NameError:
        return False


def main(argv):
    cmd = argv[1] if len(argv) > 1 else "port"
    if cmd == "port":
        return cmd_port(argv[2:])
    if cmd == "lookup":
        return cmd_lookup(argv[2:])
    if cmd == "coverage":
        return cmd_coverage(argv[2:])
    if cmd == "symmap":
        return cmd_symmap(argv[2:])
    print(__doc__)
    return 2


if _in_ghidra():  # pragma: no cover - Ghidra only
    _args = list(getScriptArgs())  # noqa: F821
    if _args and _args[0] == "ghidra-apply":
        ghidra_apply(_args[1] if len(_args) > 1 else DEFAULTS["out_toml"],
                     force="--force" in _args)
elif __name__ == "__main__":
    sys.exit(main(sys.argv))
