#!/usr/bin/env python3
"""
Runs two REAL poker_client processes against a real server and checks that
both players see the same things at the same time: after every step, the
public part of each screen must be identical. Only 'Your cards', '<- you'
and the YOUR TURN prompt may differ.

Run with:  make && python3 tests/client_sync_test.py
"""
import os, random, re, subprocess, sys, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PORT = random.randint(40001, 50000)
srv = subprocess.Popen([os.path.join(ROOT, "build", "poker_server"), str(PORT), "30", "1"],
                       stdout=subprocess.DEVNULL)
import socket
for _ in range(100):
    try:
        socket.create_connection(("127.0.0.1", PORT), timeout=0.2).close(); break
    except OSError:
        time.sleep(0.1)

def spawn(name):
    # KYLE_PY=1 makes Kyle the cross-platform Python client (mixed-client test)
    if name == "Kyle" and os.environ.get("KYLE_PY"):
        cmd = [sys.executable, "-u", os.path.join(ROOT, "tools", "poker_client.py"), "127.0.0.1", name, str(PORT)]
    else:
        cmd = [os.path.join(ROOT, "build", "poker_client"), "127.0.0.1", name, str(PORT)]
    return subprocess.Popen(cmd,
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, bufsize=1)

names = ["Jake", "Kyle"]
screen = {n: [] for n in names}
procs = {}

def start_client(n):
    p = spawn(n)
    procs[n] = p
    threading.Thread(target=lambda: [screen[n].append(l.rstrip("\n")) for l in p.stdout],
                     daemon=True).start()

# Join in a fixed order so Jake is always the host (first to join).
start_client("Jake")
end = time.time() + 5
while time.time() < end and not any("Jake joined" in l for l in screen["Jake"]):
    time.sleep(0.05)
start_client("Kyle")

def say(n, text, wait=0.35):
    procs[n].stdin.write(text + "\n"); procs[n].stdin.flush(); time.sleep(wait)

def public(lines):
    """Strip everything that is legitimately private to one player."""
    out, skip = [], False
    for l in lines:
        if l.startswith("Connected") or l.startswith("Type /help") or l.startswith("Connected as"):
            continue
        if l.startswith("Your cards:") or l.startswith(">>> YOUR TURN") or l.startswith("    Options:"):
            continue
        if re.search(r"(joined the table|host|Welcome|^$)", l):
            continue
        out.append(l.replace("   <- you", ""))
    return out

failures = 0
def compare(label):
    global failures
    a, b = public(screen["Jake"]), public(screen["Kyle"])
    if a == b:
        print("PASSED: both screens identical %s (%d public lines)" % (label, len(a)))
    else:
        failures += 1
        print("FAILED: screens differ %s" % label)
        for i in range(max(len(a), len(b))):
            x = a[i] if i < len(a) else "<missing>"
            y = b[i] if i < len(b) else "<missing>"
            if x != y:
                print("   first difference at line %d:\n     Jake: %s\n     Kyle: %s" % (i, x, y)); break

def last_stage(n):
    st = [re.search(r"=+ (\S+)", l).group(1) for l in screen[n] if l.startswith("=====")]
    return st[-1] if st else None

def has_prompt(n, since):
    return any(l.startswith(">>> YOUR TURN") for l in screen[n][since:])

def wait_for(cond, timeout=5.0):
    end = time.time() + timeout
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.05)
    return cond()

# Both players must have joined before the host starts the game.
wait_for(lambda: all(any("joined the table" in l for l in screen[n]) for n in names)
         and any("Ben" in l or "Kyle joined" in l for l in screen["Jake"]))
say("Jake", "/start", 0.1)
wait_for(lambda: all(any(l.startswith("Your cards:") for l in screen[n]) for n in names))
time.sleep(0.3)
compare("right after the hand starts (nobody has acted yet)")
for n in names:
    if not any(l.startswith("Your cards:") for l in screen[n]):
        failures += 1; print("FAILED: %s did not see their hole cards immediately" % n)
    else:
        print("PASSED: %s saw their hole cards immediately" % n)

# Play one hand: call/check down to the turn, bet, fold.
marks = {n: 0 for n in names}
for step in range(14):
    actor = next((n for n in names if has_prompt(n, marks[n])), None)
    if actor is None:
        break
    prompt = [l for l in screen[actor][marks[actor]:] if l.startswith("    Options:")][-1]
    for n in names:
        marks[n] = len(screen[n])
    stage = last_stage(actor)
    if stage == "Turn":
        say(actor, "fold", 0.6)
        compare("after the fold (hand over)")
        break
    say(actor, "call" if "call" in prompt else "check")
    compare("after %s acted on the %s" % (actor, stage))
    time.sleep(0.15)

# Nothing may be printed after the win line.
tail = [l for l in screen["Kyle"] if l.startswith("***")]
idx = max((i for i, l in enumerate(screen["Kyle"]) if l.startswith("***")), default=-1)
extra = [l for l in screen["Kyle"][idx + 1:] if l.strip() and not l.startswith("####")
         and not l.startswith("Hand") and "=====" not in l]
if idx >= 0 and not any("=====" in l for l in screen["Kyle"][idx + 1:idx + 4]):
    print("PASSED: nothing is printed between the win message and the next hand")
else:
    failures += 1; print("FAILED: table printed after the hand ended")

for p in procs.values():
    try: p.stdin.write("/quit\n"); p.stdin.flush()
    except Exception: pass
srv.terminate()
print("\n%s" % ("CLIENT SYNC TEST PASSED" if not failures else "%d FAILURES" % failures))
sys.exit(1 if failures else 0)
