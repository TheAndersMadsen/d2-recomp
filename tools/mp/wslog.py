#!/usr/bin/env python3
"""Analyze the Winsock traffic logs of a run_tcpip.py session.

    wslog.py RUN_DIR [--game-exe priv/game/1.14b/PC/Game.exe] [--out DIR]

For every role's winsock.jsonl (one JSON object per adapter call, written by
runtime/src/winsock_adapters.c) this rebuilds each TCP connection's ordered
C>S and S>C payload streams (MSG_PEEK reads excluded), writes them as
`<role>-<sock>-{cs,sc}.bin` under RUN_DIR/analysis/, and dissects each with
tools/net/dissect.py (--format stream; Huffman-decoded when the hash-gated
--game-exe is supplied). Both ends of every connection seen by the two
processes are paired by 4-tuple and compared byte for byte. Containment is
audited: every connect/accept/sendto endpoint must be inside the run's
allowlist, and every refused attempt is listed.

Side: an accepted socket is the server end (recv = C>S, send = S>C); a
connected socket is the client end (send = C>S, recv = S>C).

Outputs RUN_DIR/analysis/summary.json and prints a compact report. Payload
streams and dissector JSON stay private under build/. Exit 0 when every
stream dissects completely and no endpoint escapes the allowlist.
"""
import argparse
import ipaddress
import json
import subprocess
import sys
from collections import Counter, OrderedDict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DISSECT = ROOT / "tools/net/dissect.py"
ROLES = ("host", "join")


def load(path: Path):
    events = []
    for n, line in enumerate(path.read_text().splitlines(), 1):
        if line.strip():
            try:
                events.append(json.loads(line))
            except json.JSONDecodeError as e:
                raise SystemExit(f"{path}:{n}: bad JSON ({e})")
    seqs = [e["seq"] for e in events]
    if seqs != list(range(len(seqs))):
        raise SystemExit(f"{path}: sequence numbers are not contiguous from 0")
    return events


def allowed(endpoint: str, nets) -> bool:
    host = endpoint.rsplit(":", 1)[0]
    if host == "0.0.0.0":  # bind wildcard, never a destination here
        return True
    return any(ipaddress.ip_address(host) in net for net in nets)


def connections(role: str, events):
    conns = OrderedDict()
    for e in events:
        api, sock = e["api"], e.get("sock")
        if api == "accept" and e.get("rc", -1) != -1 and "new" in e:
            conns[e["new"]] = {"role": role, "sock": e["new"], "side": "server",
                               "local": e.get("local"), "peer": e.get("peer"),
                               "t_open": e["t"], "cs": bytearray(), "sc": bytearray(),
                               "calls": Counter()}
        elif api == "connect" and e.get("rc") == 0:
            conns[sock] = {"role": role, "sock": sock, "side": "client",
                           "local": e.get("local"), "peer": e.get("peer"),
                           "t_open": e["t"], "cs": bytearray(), "sc": bytearray(),
                           "calls": Counter()}
        elif api in ("send", "recv") and sock in conns and e.get("rc", -1) != -1:
            c = conns[sock]
            c["calls"][api] += 1
            c["t_last"] = e["t"]
            if e.get("peek"):
                continue
            data = bytes.fromhex(e.get("hex", ""))
            if len(data) != e.get("n", 0) or e["rc"] != len(data):
                raise SystemExit(f"{role} seq {e['seq']}: payload length mismatch")
            outbound = api == "send"
            direction = ("sc" if outbound else "cs") if c["side"] == "server" else (
                "cs" if outbound else "sc")
            c[direction] += data
            if c["local"] is None:
                c["local"], c["peer"] = e.get("local"), e.get("peer")
        elif api == "closesocket" and sock in conns:
            conns[sock]["t_close"] = e["t"]
    return conns


def dissect(path: Path, direction: str, game_exe):
    cmd = [sys.executable, "-I", str(DISSECT), str(path), "--format", "stream",
           "--direction", direction]
    if game_exe:
        cmd += ["--game-exe", str(game_exe)]
    res = subprocess.run(cmd, capture_output=True, text=True)
    out = path.with_suffix(".jsonl")
    out.write_text(res.stdout)
    records = [json.loads(line) for line in res.stdout.splitlines() if line.strip()]
    packets = [r for r in records if r.get("kind") == "packet"]
    frames = [r for r in records if r.get("kind") == "frame"]
    info = {
        "rc": res.returncode, "error": res.stderr.strip()[:300],
        "packets": len(packets), "frames": len(frames),
        "undecoded_frames": sum(1 for f in frames if not f.get("decoded")),
        "opcodes": dict(sorted(Counter(p["opcode"] for p in packets).items())),
        "first": [p["opcode"] for p in packets[:16]],
        "dissect_jsonl": str(out),
    }
    for p in packets:
        if p["opcode"] == "0x68" and direction == "cs":
            info["join_request"] = {k: p[k] for k in ("character_class", "game_version", "locale")}
        if p["opcode"] == "0x67" and direction == "cs":
            info["create_request"] = True
        if p["opcode"] == "0xaf" and direction == "sc":
            info["compression_mode"] = p.get("compression_mode")
    return info


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("run", type=Path)
    ap.add_argument("--game-exe", type=Path,
                    default=ROOT / "build/impl-walkfix/run1/inputs/image/Game.exe")
    ap.add_argument("--out", type=Path)
    args = ap.parse_args(argv)
    run = args.run.resolve()
    meta = json.loads((run / "run.json").read_text())
    nets = [ipaddress.ip_network(n) for n in meta["allow"].split(",") if n and n != "none"]
    out = args.out or run / "analysis"
    out.mkdir(parents=True, exist_ok=True)
    game_exe = args.game_exe if args.game_exe and args.game_exe.exists() else None
    summary = {"run": str(run), "allow": meta["allow"], "game_exe": str(game_exe),
               "roles": {}, "connections": [], "pairs": [], "violations": []}
    all_conns = []
    for role in ROLES:
        log = run / role / "winsock.jsonl"
        if not log.exists():
            continue
        events = load(log)
        apis = Counter(e["api"] for e in events)
        blocks = [{k: e.get(k) for k in ("seq", "t", "call", "dest", "name")}
                  for e in events if e["api"] == "block"]
        r = {"events": len(events), "apis": dict(sorted(apis.items())), "blocked": blocks,
             "binds": [{k: e.get(k) for k in ("sock", "addr", "rc")} for e in events
                       if e["api"] == "bind"],
             "listens": [{k: e.get(k) for k in ("sock", "local", "backlog", "rc")}
                         for e in events if e["api"] == "listen"],
             "connects": [{k: e.get(k) for k in ("sock", "addr", "rc", "err", "local")}
                          for e in events if e["api"] == "connect"],
             "accepts": [{k: e.get(k) for k in ("sock", "new", "local", "peer", "rc")}
                         for e in events if e["api"] == "accept"],
             "resolver": [{k: e.get(k) for k in ("name", "local", "rc", "err", "addrs")}
                          for e in events if e["api"] == "gethostbyname"][:3],
             "reset": [e for e in events if e["api"] == "reset"]}
        summary["roles"][role] = r
        for e in events:
            for key in ("addr", "dest", "peer"):
                ep = e.get(key)
                if ep and e["api"] in ("connect", "accept", "sendto") and e.get("rc", -1) != -1 \
                        and not allowed(ep, nets):
                    summary["violations"].append({"role": role, "seq": e["seq"],
                                                  "api": e["api"], key: ep})
        for c in connections(role, events).values():
            all_conns.append(c)
    ok = not summary["violations"]
    for c in all_conns:
        entry = {k: c.get(k) for k in ("role", "sock", "side", "local", "peer", "t_open",
                                        "t_last", "t_close")}
        entry["calls"] = dict(c["calls"])
        for d in ("cs", "sc"):
            path = out / f"{c['role']}-{c['sock']}-{d}.bin"
            path.write_bytes(bytes(c[d]))
            entry[f"{d}_bytes"] = len(c[d])
            entry[d] = dissect(path, d, game_exe) if c[d] else {"rc": None, "packets": 0}
            if c[d] and entry[d]["rc"] != 0:
                ok = False
            if c[d] and game_exe and entry[d].get("undecoded_frames"):
                ok = False
        summary["connections"].append(entry)
    for a in all_conns:
        for b in all_conns:
            if a is b or a["side"] != "client" or b["side"] != "server":
                continue
            if a["local"] == b["peer"] and a["peer"] == b["local"]:
                cs_match = bytes(a["cs"]) == bytes(b["cs"])
                sc_match = bytes(a["sc"]) == bytes(b["sc"])
                pair = {"client": f"{a['role']}:{a['sock']}", "server": f"{b['role']}:{b['sock']}",
                        "tuple": f"{a['local']} -> {a['peer']}",
                        "cs_bytes": [len(a["cs"]), len(b["cs"])],
                        "sc_bytes": [len(a["sc"]), len(b["sc"])],
                        "cs_identical": cs_match, "sc_identical": sc_match,
                        "cs_prefix": bytes(b["cs"]).startswith(bytes(a["cs"])) or
                                     bytes(a["cs"]).startswith(bytes(b["cs"])),
                        "sc_prefix": bytes(a["sc"]).startswith(bytes(b["sc"])) or
                                     bytes(b["sc"]).startswith(bytes(a["sc"]))}
                summary["pairs"].append(pair)
    summary["ok"] = ok
    (out / "summary.json").write_text(json.dumps(summary, indent=1) + "\n")
    for role, r in summary["roles"].items():
        print(f"[{role}] events={r['events']} blocked={len(r['blocked'])} "
              f"listens={[(x['local'], x['rc']) for x in r['listens']]} "
              f"connects={[(x['addr'], x['rc']) for x in r['connects']]}")
        for blk in r["blocked"][:4]:
            print(f"  block {blk['call']} {blk.get('dest') or blk.get('name')}")
    for c in summary["connections"]:
        cs, sc = c["cs"], c["sc"]
        print(f"[{c['role']} {c['sock']} {c['side']}] {c['local']} -> {c['peer']} "
              f"cs={c['cs_bytes']}B/{cs.get('packets')}pk rc={cs.get('rc')} "
              f"sc={c['sc_bytes']}B/{sc.get('packets')}pk frames={sc.get('frames')} "
              f"undecoded={sc.get('undecoded_frames')} rc={sc.get('rc')}")
        if cs.get("first"):
            print(f"    cs first: {' '.join(cs['first'])}  join={cs.get('join_request')}")
        if sc.get("first"):
            print(f"    sc first: {' '.join(sc['first'])}")
    for p in summary["pairs"]:
        print(f"[pair] {p['client']} <-> {p['server']} {p['tuple']} "
              f"cs {p['cs_bytes']} identical={p['cs_identical']} "
              f"sc {p['sc_bytes']} identical={p['sc_identical']}")
    print(f"violations={len(summary['violations'])} ok={ok}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
