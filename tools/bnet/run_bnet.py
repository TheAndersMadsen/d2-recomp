#!/usr/bin/env python3
"""run_bnet.py — press BATTLE.NET on the recompiled 1.14d client's main menu
and collect the evidence of how far the game's own code gets.

    python3 tools/bnet/run_bnet.py NAME --script metadata/boot/battlenet-probe.txt \
        [--mode real|offline] [--allow LIST] [--timeout N] [--state-dir DIR]

What it does (lane w95-bncs, docs/fleet/FLEET_WAVE95.md):

  1. runs tools/recomp/run_boot.py once, into build/bnet/w95-bncs/<NAME>/
     (the 1.14d image, the frozen lifted library, every adapter lane, the
     install staged from priv/game/1.14d as reflink copies — never a write
     into priv/), passing --winsock/--winsock-allow/--winsock-log through;
  2. converts every shot to PNG;
  3. reads the adapter's JSON-lines traffic log and writes, next to it:
       entry114d.winsock-events.txt    one compact line per adapter call
       streams/connN-{cs,sc}.bin       each connection's ordered payloads
       entry114d.bncs-timeline.txt     the sends/receives as a time-ordered
                            packet list, decoded passively with the framing
                            observed on the wire (nothing is created,
                            replayed or edited here);
       analysis.json        counts, connections, packets, resolver answers,
                            blocks, sandbox files the game wrote;
  4. copies the game's own BnetLog.txt and GameLogs/* out of the sandbox.

Observed framing (run live-01, streams under build/bnet/w95-bncs/): the
client opens the BNCS stream with one 0x01 byte, then packets are
0xFF, u8 id, u16 little-endian length (header included). The second
connection (BNFTP) carries one 0x02 byte, one request with a u16 length,
then a u32 header length, the header and the file.

This tool never talks to Battle.net itself: it only starts the probe and
reads what the adapter logged. The script decides what the game is made to
press; it must type nothing (no account name, no password).

Real mode is opt-in (--mode real). The adapter's containment defaults are
untouched: without --allow the probe's own default (127.0.0.0/8) applies.
Stdlib only.
"""
import argparse
import hashlib
import json
import shutil
import struct
import subprocess
import sys
import time
from collections import Counter, OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RUN_BOOT = ROOT / "tools/recomp/run_boot.py"
PPM2PNG = ROOT / "tools/mp/ppm2png.py"
ROUND = ROOT / "build/bnet/w95-bncs"
LIB = ROOT / "build/w94-100pct/lift100/game/libgame114d.a"
PLAN = "entry114d"

# Public BNCS packet ids (bnetdocs): names only, for the timeline.
BNCS = {
    0x00: "SID_NULL", 0x05: "SID_NETGAMEPORT", 0x06: "SID_STARTVERSIONING",
    0x07: "SID_REPORTVERSION", 0x08: "SID_STARTADVERTISING",
    0x09: "SID_FINDUPGRADE", 0x0A: "SID_NETGAMEINFO", 0x0B: "SID_NETGAMESTATS",
    0x0C: "SID_JOINCHANNEL", 0x0E: "SID_CHATCOMMAND", 0x0F: "SID_CHATEVENT",
    0x10: "SID_LEAVECHAT", 0x12: "SID_LOBBYLOGIN", 0x13: "SID_LOBBYLOGOUT",
    0x14: "SID_LOBBYMESSAGE", 0x15: "SID_LOBBYREPORT",
    0x19: "SID_CDKEY", 0x1A: "SID_LOGONCHALLENGE", 0x1B: "SID_LOGONRESPONSE",
    0x1C: "SID_CREATEACCOUNT", 0x1D: "SID_GETICONDATA", 0x1E: "SID_GETLADDERDATA",
    0x1F: "SID_FINDLADDERUSER", 0x25: "SID_PING",
    0x26: "SID_READUSERDATA", 0x27: "SID_WRITEUSERDATA", 0x28: "SID_LOGONRESPONSE2",
    0x29: "SID_CHECKDATAFILE2", 0x2A: "SID_WRITEDATAFILE2",
    0x2B: "SID_LOGONREALMEX", 0x2C: "SID_STARTVERSIONING2",
    0x2D: "SID_CLIENTID2", 0x2E: "SID_LEAVECHANNEL", 0x2F: "SID_DISPLAYAD",
    0x30: "SID_NOTIFYJOIN", 0x31: "SID_PINGREQ", 0x32: "SID_PINGRESP",
    0x33: "SID_GETFILETIME", 0x34: "SID_LOGONCHALLENGEEX",
    0x3A: "SID_LOGONRESPONSE2", 0x3E: "SID_LOGONREALMEX",
    0x40: "SID_QUERYREALMS2", 0x46: "SID_NEWS_INFO",
    0x50: "SID_AUTH_INFO", 0x51: "SID_AUTH_CHECK", 0x52: "SID_AUTH_ACCOUNTCREATE",
    0x53: "SID_AUTH_ACCOUNTLOGON", 0x54: "SID_AUTH_ACCOUNTLOGONPROOF",
    0x55: "SID_AUTH_ACCOUNTCHANGEPROOF", 0x56: "SID_AUTH_ACCOUNTUPGRADE",
    0x57: "SID_AUTH_ACCOUNTMD5", 0x58: "SID_AUTH_ACCOUNTCHANGE",
    0x59: "SID_AUTH_ACCOUNTCHANGE2", 0x5A: "SID_AUTH_CHECK2",
    0x5B: "SID_AUTH_ACCOUNTLOGON3", 0x5C: "SID_AUTH_WEBLOGON",
    0x5F: "SID_AUTH_ACCOUNTLOGONFAILED", 0x61: "SID_SETEMAIL",
    0x63: "SID_CHANGEEMAIL", 0x64: "SID_PINGREQ2", 0x65: "SID_PINGRESP2",
    0x66: "SID_LOGONCHALLENGEREQUEST", 0x67: "SID_LOGONCHALLENGERESPONSE",
    0x68: "SID_LOGONRESPONSE3", 0x69: "SID_SETPASSWORD", 0x6A: "SID_LOGONRESULT",
}
AUTH_CHECK_RESULTS = {
    0x000: "OK", 0x001: "OK (old)", 0x100: "old version (upgrade)",
    0x101: "unknown version", 0x102: "must revert version",
    0x200: "invalid cd-key", 0x201: "cd-key in use", 0x202: "cd-key disabled",
    0x203: "cd-key for another product",
}
FILETIME_UNIX_OFFSET = 116444736000000000


def filetime_str(ft: int) -> str:
    """A Windows FILETIME as UTC and as the local time of this host."""
    secs = ft // 10_000_000 - FILETIME_UNIX_OFFSET // 10_000_000
    utc = time.strftime("%Y-%m-%d %H:%M:%S", time.gmtime(secs))
    loc = time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(secs))
    return f"{utc}Z (host-local {loc})"


def cstr(data: bytes, pos: int):
    end = data.find(b"\0", pos)
    if end < 0:
        return None, pos
    return data[pos:end].decode("latin-1"), end + 1


def fourcc(word: int) -> str:
    """A u32 the game built from four chars ('IX86' travels as 0x36385849)."""
    b = struct.pack("<I", word)
    return b[::-1].decode("latin-1") if all(32 <= c < 127 for c in b) else f"0x{word:08x}"


def decode_auth_info_c2s(p: bytes) -> dict:
    d = {}
    if len(p) >= 36:
        proto, plat, prod, ver, lang, ip, bias, loc, ui = struct.unpack_from("<9I", p, 0)
        d.update(protocol=hex(proto), platform=fourcc(plat), product=fourcc(prod),
                 version=ver, language=fourcc(lang),
                 local_ip=".".join(str(x) for x in struct.pack("<I", ip)),
                 utc_offset_min=-struct.unpack("<i", struct.pack("<I", bias))[0],
                 locale=hex(loc), ui_language=hex(ui))
        s, pos = cstr(p, 36)
        for key in ("country_abbr", "country"):
            if s is not None:
                d[key] = s
            s, pos = cstr(p, pos)
    return d


def decode_auth_info_s2c(p: bytes) -> dict:
    d = {}
    if len(p) >= 20:
        proto, logon, udp, ft = struct.unpack_from("<3IQ", p, 0)
        d.update(protocol=hex(proto), dword_at_4=hex(logon), dword_at_8=hex(udp),
                 mpq_filetime=hex(ft), mpq_filetime_utc=filetime_str(ft))
        s, pos = cstr(p, 20)
        if s is not None:
            d["mpq_filename"] = s
            s, pos = cstr(p, pos)
        if s is not None:
            d["value_string"] = s
    return d


def decode_auth_check_c2s(p: bytes) -> dict:
    d = {}
    if len(p) >= 20:
        tok, ver, hsh, n, spawn = struct.unpack_from("<5I", p, 0)
        d.update(client_token=hex(tok), exe_version=hex(ver), exe_hash=hex(hsh),
                 keys=n, using_spawn=spawn)
        pos = 20
        keys = []
        for _ in range(min(n, 8)):
            if pos + 36 > len(p):
                break
            ln, prod, pub, unk = struct.unpack_from("<4I", p, pos)
            khash = p[pos + 16:pos + 36]
            keys.append(dict(len=ln, product=fourcc(prod), public=hex(pub),
                             unknown=hex(unk), hash=khash.hex()))
            pos += 36
        d["key_records"] = keys
        s, pos = cstr(p, pos)
        if s is not None:
            d["exe_info"] = s
            s, pos = cstr(p, pos)
        if s is not None:
            d["key_owner"] = s
    return d


def decode_auth_check_s2c(p: bytes) -> dict:
    d = {}
    if len(p) >= 4:
        res = struct.unpack_from("<I", p, 0)[0]
        s, _ = cstr(p, 4)
        d.update(result=hex(res), meaning=AUTH_CHECK_RESULTS.get(res & 0xff0f, "?"), info=s)
    return d


DECODERS = {
    ("cs", 0x50): decode_auth_info_c2s, ("sc", 0x50): decode_auth_info_s2c,
    ("cs", 0x51): decode_auth_check_c2s, ("sc", 0x51): decode_auth_check_s2c,
}


def decode_bncs(direction: str, data: bytes, first_chunk: bool = False) -> list:
    """BNCS packets of one chunk: an optional leading 0x01 byte (the first
    byte of the client's stream), then 0xFF, u8 id, u16 length."""
    out, pos = [], 0
    if first_chunk and direction == "cs" and data[:1] == b"\x01":
        out.append({"at": 0, "kind": "protocol-init", "hex": "01"})
        pos = 1
    while pos < len(data):
        if pos + 4 > len(data):
            out.append({"at": pos, "error": f"trailing {len(data) - pos} byte(s)", "hex": data[pos:].hex()})
            break
        marker, pid = data[pos], data[pos + 1]
        ln = struct.unpack_from("<H", data, pos + 2)[0]
        if marker != 0xFF or ln < 4 or pos + ln > len(data):
            out.append({"at": pos, "error": f"bad header marker 0x{marker:02x} id 0x{pid:02x} length {ln}",
                        "hex": data[pos:pos + 32].hex()})
            break
        body = data[pos + 4:pos + ln]
        rec = {"at": pos, "id": f"0x{pid:02x}", "name": BNCS.get(pid, "?"), "len": ln,
               "hex": body[:200].hex()}
        dec = DECODERS.get((direction, pid))
        if dec:
            rec["fields"] = dec(body)
        elif pid == 0x25 and len(body) == 4:
            rec["fields"] = {"ping_value": hex(struct.unpack_from("<I", body)[0])}
        out.append(rec)
        pos += ln
    return out


def decode_bnftp(direction: str, data: bytes) -> list:
    """The second connection as observed: the client sends one 0x02 byte,
    then one request (u16 length, u8 type, u8 version, 4cc platform, 4cc
    product, u32, u32, u32, u64 FILETIME, filename); the server answers a
    u32 header length, that header (u64 size, u32, u64 FILETIME, filename)
    and then the file."""
    out, pos = [], 0
    while pos < len(data):
        if direction == "cs" and pos == 0 and data[pos:pos + 1] == b"\x02":
            out.append({"at": 0, "kind": "bnftp-query", "hex": "02"})
            pos += 1
            continue
        if direction == "sc" and pos == 0:
            hl = struct.unpack_from("<I", data, 0)[0]
            if hl < 24 or pos + hl > len(data):
                out.append({"at": 0, "error": f"bad bnftp header length {hl}", "hex": data[:48].hex()})
                break
            size, extra, ft = struct.unpack_from("<QIQ", data, 4)
            out.append({"at": 0, "kind": "bnftp-reply", "header_len": hl, "size": size, "field": extra,
                        "filetime": hex(ft), "filetime_utc": filetime_str(ft),
                        "filename": cstr(data, 24)[0]})
            pos += hl
            out.append({"at": pos, "kind": "file", "len": len(data) - pos,
                        "magic": data[pos:pos + 4].decode("latin-1"),
                        "sha256": hashlib.sha256(data[pos:]).hexdigest(),
                        "hex": data[pos:pos + 64].hex()})
            break
        if pos + 2 > len(data):
            out.append({"at": pos, "error": "trailing", "hex": data[pos:].hex()})
            break
        ln = struct.unpack_from("<H", data, pos)[0]
        if ln < 33 or pos + ln > len(data):
            out.append({"at": pos, "error": f"bad bnftp request length {ln}", "hex": data[pos:pos + 48].hex()})
            break
        req = data[pos:pos + ln]
        ft = struct.unpack_from("<Q", req, 24)[0]
        out.append({"at": pos, "kind": "bnftp-request", "len": ln, "type": req[2],
                    "version": req[3], "platform": req[4:8].decode("latin-1")[::-1],
                    "product": req[8:12].decode("latin-1")[::-1],
                    "f12": struct.unpack_from("<I", req, 12)[0],
                    "f16": struct.unpack_from("<I", req, 16)[0],
                    "f20": struct.unpack_from("<I", req, 20)[0],
                    "filetime": hex(ft), "filetime_utc": filetime_str(ft),
                    "filename": cstr(req, 32)[0], "hex": req[:200].hex()})
        pos += ln
    return out


# --------------------------------------------------------------- winsock ----

def load_events(path: Path) -> list:
    events = []
    for n, line in enumerate(path.read_text(errors="replace").splitlines(), 1):
        if line.strip():
            try:
                events.append(json.loads(line))
            except json.JSONDecodeError as e:
                raise SystemExit(f"{path}:{n}: bad JSON ({e})")
    seqs = [e["seq"] for e in events]
    if seqs != list(range(len(seqs))):
        raise SystemExit(f"{path}: sequence numbers are not contiguous from 0")
    return events


def connections(events: list) -> OrderedDict:
    conns = OrderedDict()
    for e in events:
        api, sock = e["api"], e.get("sock")
        if api == "connect":
            c = conns.setdefault(sock, {"sock": sock, "cs": bytearray(), "sc": bytearray(),
                                        "connects": [], "calls": Counter(), "events": []})
            c["connects"].append(e)
            if "peer" in e:
                c["local"], c["peer"] = e.get("local"), e["peer"]
        elif api in ("send", "recv") and sock in conns and e.get("rc", -1) != -1:
            c = conns[sock]
            c["calls"][api] += 1
            if e.get("peek"):
                continue
            data = bytes.fromhex(e.get("hex", ""))
            if len(data) != e.get("n", 0) or e["rc"] != len(data):
                raise SystemExit(f"seq {e['seq']}: payload length mismatch")
            c["cs" if api == "send" else "sc"] += data
            c["events"].append(e)
            if c.get("local") is None:
                c["local"], c["peer"] = e.get("local"), e.get("peer")
        elif api == "closesocket" and sock in conns:
            conns[sock]["t_close"] = e["t"]
    return conns


def compact(e: dict) -> str:
    parts = [f"{k}={v}" for k, v in e.items() if k not in ("seq", "t", "hex", "tid")]
    hexs = e.get("hex")
    if hexs is not None:
        shown = hexs[:96] + ("..." if len(hexs) > 96 else "")
        parts.append(f"hex[{len(hexs) // 2}B]={shown}")
    return " ".join(parts)


QUIET = {"select", "__WSAFDIsSet", "ioctlsocket", "setsockopt", "WSAGetLastError",
         "WSASetLastError", "htons", "ntohs", "inet_addr", "inet_ntoa", "getsockname"}


def analyze(run_dir: Path) -> dict:
    rep = json.loads((run_dir / "report.json").read_text())
    run = rep["runs"][0]
    plan = run["plan"]
    ws = run.get("winsock") or {}
    log = Path(ws["log"]) if ws.get("log") else None
    out = {"run_dir": str(run_dir), "status": run["status"], "rc": run["rc"],
           "winsock": run["parsed"].get("winsock"), "winsock_setup": run["parsed"].get("winsock_setup"),
           "sandbox": run["sandbox"], "install_files": run["install"].get("files", []),
           "build": {k: rep.get("build", {}).get(k) for k in ("ok", "warnings")},
           "provenance_stable": rep.get("provenance", {}).get("stable"),
           "tree_stable": rep.get("tree_stable"),
           "input": run["parsed"].get("input", [])[-1:],
           "result": run["parsed"].get("result"),
           "teardown": [ln for ln in run["parsed"].get("input", []) if "TEARDOWN" in ln]}
    if log and log.is_file():
        events = load_events(log)
        t0 = events[0]["t"] if events else 0
        out["events"] = len(events)
        out["apis"] = dict(sorted(Counter(e["api"] for e in events).items()))
        out["connects"] = [dict(e, dt=round(e["t"] - t0, 3)) for e in events if e["api"] == "connect"]
        out["connect_count"] = len(out["connects"])
        out["resolver"] = [dict(e, dt=round(e["t"] - t0, 3)) for e in events if e["api"] == "gethostbyname"]
        out["blocks"] = [e for e in events if e["api"] == "block"]
        out["reset"] = [e for e in events if e["api"] == "reset"]
        with open(run_dir / f"{plan}.winsock-events.txt", "w") as f:
            f.write("# seq   t-rel(s)  event (t = seconds after the first logged call, CLOCK_MONOTONIC)\n")
            for e in events:
                f.write(f"{e['seq']:>6} {e['t'] - t0:9.3f}  {compact(e)}\n")
        sdir = run_dir / "streams"
        sdir.mkdir(exist_ok=True)
        conns = []
        for i, (sock, c) in enumerate(connections(events).items()):
            cs, sc = bytes(c["cs"]), bytes(c["sc"])
            entry = {k: c.get(k) for k in ("sock", "local", "peer", "t_close")}
            entry["connect_dt"] = [round(e["t"] - t0, 3) for e in c["connects"]]
            entry["calls"] = dict(c["calls"])
            entry["first_io_dt"] = round(c["events"][0]["t"] - t0, 3) if c["events"] else None
            entry["last_io_dt"] = round(c["events"][-1]["t"] - t0, 3) if c["events"] else None
            if "t_close" in c:
                entry["close_dt"] = round(c["t_close"] - t0, 3)
            for d in ("cs", "sc"):
                (sdir / f"conn{i}-{d}.bin").write_bytes(bytes(c[d]))
                entry[f"{d}_bytes"] = len(c[d])
            # The BNCS stream opens with 0x01 0xFF; the BNFTP stream with 0x02.
            first = next((x for x in (cs, sc) if x), b"")
            kind = "bncs" if first[:2] == b"\x01\xff" else "bnftp"
            entry["kind"] = kind
            if kind == "bncs":
                entry["cs_packets"] = decode_bncs("cs", cs, first_chunk=True)
                entry["sc_packets"] = decode_bncs("sc", sc)
            else:
                entry["cs_packets"] = decode_bnftp("cs", cs)
                entry["sc_packets"] = decode_bnftp("sc", sc)
            conns.append((entry, c))
        out["connections"] = [e for e, _ in conns]
        with open(run_dir / f"{plan}.bncs-timeline.txt", "w") as f:
            f.write("# t = seconds after the first logged adapter call (CLOCK_MONOTONIC); "
                    "C>S = what the game sent\n")
            for e in events:
                if e["api"] not in QUIET and e["api"] not in ("send", "recv"):
                    f.write(f"{e['t'] - t0:9.3f}  {compact(e)}\n")
            for i, (entry, c) in enumerate(conns):
                f.write(f"\n# connection {i}: sock {entry['sock']} {entry.get('local')} -> {entry.get('peer')} "
                        f"({entry['kind']}); connect at {entry['connect_dt']}\n")
                first = {"cs": True, "sc": True}
                for e in c["events"]:
                    data = bytes.fromhex(e.get("hex", ""))
                    d = "cs" if e["api"] == "send" else "sc"
                    if entry["kind"] == "bncs":
                        pk = decode_bncs(d, data, first_chunk=first[d])
                        names = [f"{p['id']} {p['name']}({p['len']}B)" if "id" in p else p.get("kind", p.get("error", "raw"))
                                 for p in pk]
                    elif d == "cs":
                        pk = decode_bnftp(d, data)
                        names = [p.get("kind", p.get("error", "raw")) for p in pk]
                    elif first[d]:
                        # server → client BNFTP: the header once, then file bytes
                        pk = decode_bnftp(d, bytes(c["sc"]))
                        names = ["(header and file digest below; the file arrives in 1460-byte reads)"]
                    else:
                        pk = []
                        names = ["(file bytes)"]
                    first[d] = False
                    f.write(f"{e['t'] - t0:9.3f}  {'C>S' if d == 'cs' else 'S>C'} n={len(data):<5} {' '.join(names)}\n")
                    f.write(f"{'':9}  {'':4}  hex {data[:192].hex()}{'...' if len(data) > 192 else ''}\n")
                    for p in pk:
                        if p.get("fields"):
                            f.write(f"{'':9}  {'':4}  {p['name']}: {json.dumps(p['fields'])}\n")
                        elif p.get("kind") in ("bnftp-request", "bnftp-reply", "file"):
                            f.write(f"{'':9}  {'':4}  {p['kind']}: " + json.dumps({k: v for k, v in p.items() if k not in ("hex", "at")}) + "\n")
    # files the game wrote in the sandbox (everything that is not a staged install file)
    installed = {f["name"].lower() for f in run["install"].get("files", [])}
    guest = []
    for p in sorted(Path(run["sandbox"]).rglob("*")):
        if p.is_symlink() or not p.is_file():
            continue
        rel = p.relative_to(run["sandbox"])
        if len(rel.parts) == 2 and rel.parts[0] == "Diablo II" and p.name.lower() in installed:
            continue
        data = p.read_bytes()
        guest.append({"path": str(rel), "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
    out["sandbox_files_not_installed"] = guest
    return out


def collect_guest_logs(run_dir: Path, analysis: dict, keep_sandbox: bool = False) -> list:
    """Copy every guest-written sandbox file (BnetLog.txt in the current
    directory, the D2<yymmddhh>.txt log under "My Documents\\Diablo II\\
    GameLogs\\", anything else that is not a staged install file) into
    guest/, then remove the sandbox unless asked to keep it: the staged
    install is a full 1.9 GB copy per run (the sources under priv/ are
    symlinks onto another filesystem, so the runner's reflink request falls
    back to a copy), which AGENTS.md's storage rule does not allow to
    accumulate."""
    taken = []
    sandbox = Path(analysis["sandbox"])
    taken = []
    if not sandbox.is_dir():
        for p in sorted((run_dir / "guest").rglob("*")):
            if p.is_file():
                taken.append(f"{p.relative_to(run_dir)} ({p.stat().st_size} B)")
        analysis["guest_files_kept"] = taken
        analysis["sandbox_removed"] = analysis.get("sandbox_removed") or \
            "sandbox already removed; guest-written files are under guest/"
        return taken
    for rel in sorted(analysis["sandbox_files_not_installed"], key=lambda g: g["path"]):
        src = sandbox / rel["path"]
        dst = run_dir / "guest" / rel["path"]
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_bytes(src.read_bytes())
        taken.append(f"guest/{rel['path']} ({src.stat().st_size} B)")
    analysis["guest_files_kept"] = taken
    if not keep_sandbox:
        shutil.rmtree(sandbox)
        analysis["sandbox_removed"] = ("staged install removed after the run to honour "
                                       "AGENTS.md storage rule; guest-written files are under guest/")
    else:
        analysis["sandbox_removed"] = None
    return taken


def shots_to_png(run_dir: Path, plan: str) -> list:
    sys.path.insert(0, str(PPM2PNG.parent))
    from ppm2png import convert  # noqa: E402
    made = []
    for shot in sorted((run_dir / f"{plan}.shots").glob("*.ppm")):
        png = shot.with_suffix(".png")
        if not png.exists():
            convert(shot, png)
        made.append(png.name)
    return made


# ------------------------------------------------------------------ main ----

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("name", help="run name: build/bnet/w95-bncs/<name>/ (must not exist)")
    ap.add_argument("--script", type=Path, help="data-only input script")
    ap.add_argument("--mode", choices=("real", "offline"), default="offline")
    ap.add_argument("--allow", default=None,
                    help="egress allowlist (the probe's default 127.0.0.0/8 without it)")
    ap.add_argument("--timeout", type=int, default=120, help="guest watchdog seconds")
    ap.add_argument("--lib", type=Path, default=LIB)
    ap.add_argument("--analyze-only", action="store_true", help="the run exists; only redo steps 2-4")
    ap.add_argument("--state-dir", type=Path, default=None,
                    help="run_boot.py --state-dir: registry.txt and files/ seeded into the "
                         "sandbox before the run (e.g. files/Temp/.keep makes the temp "
                         "directory the GetTempPathA shim names actually exist)")
    ap.add_argument("--keep-sandbox", action="store_true",
                    help="keep the staged 1.9 GB sandbox (default: guest-written files are "
                         "copied to guest/ and the sandbox is removed)")
    a = ap.parse_args(argv)
    name = a.name.strip("/")
    if not name or ".." in Path(name).parts or Path(name).is_absolute():
        ap.error("name must be a simple relative path under build/bnet/w95-bncs/")
    run_dir = ROUND / name
    if a.analyze_only:
        if not (run_dir / "report.json").is_file():
            ap.error(f"{run_dir / 'report.json'} missing")
    else:
        if run_dir.exists():
            ap.error(f"{run_dir} exists: each run needs its own directory")
        if not a.script or not a.script.is_file():
            ap.error(f"script {a.script} missing")
        run_dir.parent.mkdir(parents=True, exist_ok=True)
        cmd = ["nice", "-n", "10", sys.executable, str(RUN_BOOT),
               "--game-version", "1.14d", "--lib", str(a.lib), "--plan", PLAN,
               "--install-data", "auto", "--input", str(a.script),
               "--out", str(run_dir), "--timeout", str(a.timeout),
               "--winsock", a.mode, "--winsock-log"]
        if a.allow:
            cmd += ["--winsock-allow", a.allow]
        if a.state_dir:
            cmd += ["--state-dir", str(a.state_dir)]
        (run_dir.parent / f"{name.replace('/', '-')}.cmd.txt").write_text(
            "cd " + str(ROOT) + "\n" + " ".join(cmd) + "\n")
        p = subprocess.run(cmd, capture_output=True, text=True)
        (run_dir / "run_boot.out.txt").write_text(p.stdout)
        (run_dir / "run_boot.err.txt").write_text(p.stderr)
        for ln in p.stdout.splitlines():
            if not ln.startswith(("lane ", "registrar gap")):
                print(ln)
        print(f"run_boot exit {p.returncode}")
    rep = json.loads((run_dir / "report.json").read_text())
    if not rep.get("runs"):
        print("no run recorded:", rep.get("status"))
        return 1
    analysis = analyze(run_dir)
    analysis["png_shots"] = shots_to_png(run_dir, PLAN)
    analysis["guest_logs_copied"] = collect_guest_logs(run_dir, analysis, a.keep_sandbox)
    (run_dir / "analysis.json").write_text(json.dumps(analysis, indent=1) + "\n")
    w = analysis.get("winsock") or {}
    print("status:", analysis["status"], "rc", analysis["rc"], "| build ok:", analysis["build"]["ok"],
          "| provenance stable:", analysis["provenance_stable"])
    print("winsock:", w.get("line"))
    print("connects:", analysis.get("connect_count"),
          [(c.get("addr"), c.get("rc"), c.get("err"), c.get("dt")) for c in analysis.get("connects", [])])
    print("resolver:", [(c.get("name"), c.get("rc"), c.get("err"), c.get("addrs"), c.get("dt"))
                        for c in analysis.get("resolver", [])])
    print("blocks:", len(analysis.get("blocks", [])))
    for c in analysis.get("connections", []):
        print(f"conn {c['sock']} {c.get('local')} -> {c.get('peer')} {c['kind']} "
              f"cs={c['cs_bytes']}B sc={c['sc_bytes']}B io={c.get('first_io_dt')}..{c.get('last_io_dt')} "
              f"close={c.get('close_dt')}")
        for key in ("cs_packets", "sc_packets"):
            for pk in c.get(key, []):
                if pk.get("fields"):
                    print(f"   {key[:2]} {pk['name']}: {json.dumps(pk['fields'])}")
                else:
                    print(f"   {key[:2]} {json.dumps(pk)[:400]}")
    print("guest files:", [(g["path"], g["size"]) for g in analysis["sandbox_files_not_installed"]])
    print("guest logs copied:", analysis["guest_logs_copied"])
    print("shots:", len(analysis["png_shots"]))
    print("analysis:", run_dir / "analysis.json")
    return 0


if __name__ == "__main__":
    sys.exit(main())
