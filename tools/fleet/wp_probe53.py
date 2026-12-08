#!/usr/bin/env python3
"""wp_probe53 — the minimal in-world instrument for run53.

The run52 armer refusal left one unknown: the live player unit's type
field (*pPlayer, the armer's `*pPlayer == 0` guard). This probe reads
it in-world, then tries the full interact chain once:
  read *pPlayer, client, queue
  callf 0x45bf40 0x13 pPlayer 2 10          (arm)
  read queue                                 (armed?)
  wait; read queue                           (frame-loop drain?)
  callf 0x47d470 pPlayer                     (explicit drain)
  shot panel; entry click 220 140; shot
  tail: ESC -> click 355 255 -> save-hash poll -> ESC+click retry
"""
import hashlib
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gamectl import Driver, guest_alive, MANIFEST_PID, now

run_dir = os.path.abspath(sys.argv[1])
MANIFEST_PID[0] = json.load(open(os.path.join(run_dir, 'manifest.json')))['pid']
log_path = os.path.join(run_dir, 'gamectl.log')


def log(m):
    with open(log_path, 'a') as f:
        f.write(f"{now()} {m}\n")
    print(m, flush=True)


assert guest_alive(MANIFEST_PID[0]), "guest dead"
drv = Driver(run_dir, log)
assert drv.open(), "no fifo reader"
log("WP53-ATTACH (the in-world type read + the interact chain)")


def step(l, p, timeout=60.0):
    r = drv.step(l, p, timeout)
    assert r is not None, f"fifo dead at {l!r}"
    return r


def wait_p(n):
    step(f"wait presents {n}", ["INPUT"])


def read_mem(a, n):
    r = step(f"read 0x{a:08x} {n}", ["MEM ", "MEM-ERR"])
    return bytes.fromhex(r.split("hex=")[1].split()[0]) if "hex=" in r \
        else None


def callf(a, *args):
    argv = " ".join(f"0x{v:08x}" for v in args)
    r = step(f"callf 0x{a:x}" + (f" {argv}" if args else ""),
             ["CALLGUESTF", "BLOCKER"])
    assert "BLOCKER" not in r, r
    return int(r.split("eax=")[1].split()[0], 16) if "eax=" in r else None


def u32(b, o=0):
    return int.from_bytes(b[o:o + 4], 'little')


try:
    pp = callf(0x45F5F0)
    if not pp:
        log("[p53] GetPlayerUnit=0 (not in world?) — aborting")
        sys.exit(2)
    head = read_mem(pp, 16)
    log(f"[p53] pPlayer {pp:08x} head: {head.hex(' ')}")
    log(f"[p53] *pPlayer (type) = {u32(head)}")
    client = u32(read_mem(pp + 0x14, 4))
    log(f"[p53] client = {client:08x}")
    log(f"[p53] queue pre = {read_mem(client + 0x150, 16).hex(' ')}")
    callf(0x45BF40, 0x13, pp, 2, 10)
    q = read_mem(client + 0x150, 16)
    log(f"[p53] queue post-arm = {q.hex(' ')}")
    if u32(q) != 1:
        log("[p53] armer refused; the walk-first queue entry is the "
            "only remaining interact (see run47)")
    # out of range the frame loop walks the hero to the object first
    # (the queue stays armed during the walk — the ticker re-arms);
    # give the walk time, polling
    for i in range(1, 5):
        wait_p(150)
        q = read_mem(client + 0x150, 16)
        log(f"[p53] queue poll{i} = {q.hex(' ')}")
        if u32(q) != 1:
            break
    q = read_mem(client + 0x150, 16)
    if u32(q) == 1:
        log("[p53] still armed; explicit drain")
        callf(0x47D470, pp)
        wait_p(60)
        q = read_mem(client + 0x150, 16)
        log(f"[p53] queue after drain = {q.hex(' ')}")
    step("shot wp53-panel", ["INPUT-SHOT"])
    wait_p(20)
    step("click 220 140", ["INPUT"])
    wait_p(40)
    step("shot wp53-after-entry", ["INPUT-SHOT"])
    save = os.path.join(run_dir, 'sandbox/Diablo II/Save/FleetHero.d2s')
    h0 = hashlib.sha256(open(save, 'rb').read()).hexdigest()
    step("key ESCAPE", ["INPUT"]); wait_p(8)
    step("shot wp53-menu", ["INPUT-SHOT"])
    step("click 355 255", ["INPUT"]); wait_p(60)
    step("shot wp53-after-save", ["INPUT-SHOT"])
    dl = time.time() + 30
    while time.time() < dl and \
            hashlib.sha256(open(save, 'rb').read()).hexdigest() == h0:
        time.sleep(2)
    if hashlib.sha256(open(save, 'rb').read()).hexdigest() == h0:
        log("[p53] save unchanged; ESC+click retry")
        step("key ESCAPE", ["INPUT"]); wait_p(8)
        step("click 355 255", ["INPUT"]); wait_p(60)
        step("shot wp53-after-save2", ["INPUT-SHOT"])
    h1 = hashlib.sha256(open(save, 'rb').read()).hexdigest()
    log(f"[p53] done; save {'CHANGED' if h1 != h0 else 'UNCHANGED'}")
finally:
    step("log WP53-DONE", ["INPUT"])
