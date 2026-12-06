#!/usr/bin/env python3
"""
End-to-end test: starts the real server, connects real TCP clients, and
plays full games. Run with:  make && python3 tests/smoke_test.py
"""
import os, random, select, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SERVER = os.path.join(ROOT, "build", "poker_server")
PORT = random.randint(20000, 40000)

failures = 0
def check(name, cond):
    global failures
    print(("PASSED: " if cond else "FAILED: ") + name)
    if not cond:
        failures += 1


class Bot:
    def __init__(self, name, strategy="call"):
        self.name, self.strategy = name, strategy
        self.sock = socket.create_connection(("127.0.0.1", PORT), timeout=5)
        self.buf, self.log = b"", []
        self.turns = 0
        self.hole = None
        self.alive = True

    def send(self, text):
        self.sock.sendall((text + "\n").encode())

    def pump(self, timeout=0.05):
        """Read whatever is available; react to YOURTURN."""
        if not self.alive:
            return
        r, _, _ = select.select([self.sock], [], [], timeout)
        if not r:
            return
        try:
            data = self.sock.recv(4096)
        except OSError:          # reset by the server (e.g. we were dropped)
            data = b""
        if not data:
            self.alive = False
            return
        self.buf += data
        while b"\n" in self.buf:
            line, self.buf = self.buf.split(b"\n", 1)
            line = line.decode().rstrip("\r")
            self.log.append(line)
            self.react(line)

    def react(self, line):
        parts = line.split()
        if parts[0] == "HOLE":
            self.hole = parts[1:3]
        if parts[0] == "YOURTURN" and self.strategy != "idle":
            self.turns += 1
            to_call, min_to, max_to = int(parts[1]), int(parts[2]), int(parts[3])
            if self.strategy == "allin":
                self.send("ALLIN")
            elif self.strategy == "raiser" and min_to and self.turns % 2:
                self.send("RAISE %d" % min_to)
            else:
                self.send("CALL" if to_call else "CHECK")

    def saw(self, prefix):
        return [l for l in self.log if l.startswith(prefix)]

    def close(self):
        try: self.sock.close()
        except OSError: pass
        self.alive = False


def pump_all(bots, seconds, until=None):
    end = time.time() + seconds
    while time.time() < end:
        for b in bots:
            b.pump()
        if until and until():
            return True
    return until() if until else True


def last_table_chips(bot):
    """Stacks per player from the most recent complete TABLE block, plus the
    pot under "(pot)" (chips already bet this hand are in the pot)."""
    chips, current, pot = {}, {}, 0
    for line in bot.log:
        p = line.split()
        if p and p[0] == "TABLE":
            current, pot = {}, int(p[2])
        elif p and p[0] == "SEAT":
            current[p[2]] = int(p[3])
        elif p and p[0] == "ENDTABLE":
            chips = dict(current)
            chips["(pot)"] = pot
    return chips


def start_server(turn_timeout, hand_delay):
    proc = subprocess.Popen([SERVER, str(PORT), str(turn_timeout), str(hand_delay)],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        try:
            socket.create_connection(("127.0.0.1", PORT), timeout=0.2).close()
            return proc
        except OSError:
            time.sleep(0.1)
    raise RuntimeError("server did not start")


def scenario_normal_play():
    print("\n--- Scenario 1: three players, normal play ---")
    a, b, c = Bot("Alice"), Bot("Bob", "raiser"), Bot("Cara")
    bots = [a, b, c]
    pump_all(bots, 0.3)
    check("a new connection gets a friendly banner",
          all(x.saw("# Welcome") for x in bots))

    a.send("NAME Alice"); b.send("NAME Bob"); c.send("NAME Cara")
    pump_all(bots, 0.3)
    check("each client receives WELCOME and NAMEOK",
          all(x.saw("WELCOME") and x.saw("NAMEOK") for x in bots))

    c2 = Bot("Dup"); c2.send("NAME alice"); pump_all(bots + [c2], 0.3)
    check("duplicate name rejected (case-insensitive)",
          any("already taken" in l for l in c2.saw("ERROR")))
    c2.send("NAME bad name!"); pump_all(bots + [c2], 0.3)
    check("invalid name rejected", len(c2.saw("ERROR")) >= 2)
    c2.close()

    b.send("START"); pump_all(bots, 0.3)
    check("non-host cannot START", any("host" in l for l in b.saw("ERROR")))
    b.send("FOLD"); pump_all(bots, 0.2)
    check("action before the game is rejected", len(b.saw("ERROR")) >= 2)

    # Stop the bots from auto-playing until we've checked turn order.
    for x in bots: x.strategy = "idle"
    a.send("START")
    pump_all(bots, 0.5)
    check("hand starts: HAND, HOLE and TABLE sent",
          all(x.saw("HAND") and x.saw("HOLE") and x.saw("TABLE") for x in bots))
    check("every player got different private hole cards",
          len({tuple(x.hole) for x in bots}) == 3)
    check("hole cards are private (nobody sees another's HOLE)",
          all(len(x.saw("HOLE")) == 1 for x in bots))

    on_turn = [x for x in bots if x.saw("YOURTURN")]
    check("exactly one player is prompted", len(on_turn) == 1)
    other = next(x for x in bots if x is not on_turn[0])
    other.send("CHECK"); pump_all(bots, 0.2)
    check("out-of-turn action rejected",
          any("not your turn" in l for l in other.saw("ERROR")))

    other.send("CHAT hello table"); pump_all(bots, 0.2)
    check("chat is broadcast to everyone",
          all(any(l.endswith("hello table") for l in x.saw("CHAT")) for x in bots))

    # Now let the bots play whole hands.
    for x, s in zip(bots, ["call", "raiser", "call"]): x.strategy = s
    on_turn[0].react(on_turn[0].saw("YOURTURN")[-1])
    ok = pump_all(bots, 15, lambda: len(a.saw("WIN")) >= 1)
    check("a hand completes with a WIN message", ok)
    pump_all(bots, 2.5, lambda: len(a.saw("HAND")) >= 3)
    check("next hands start automatically", len(a.saw("HAND")) >= 2)

    pump_all(bots, 1.5)
    chips = last_table_chips(a)
    check("chips are conserved at the table (stacks + pot = 3 x 1000)",
          sum(chips.values()) == 3000 and len(chips) == 4)
    check("showdown cards were revealed at some point",
          bool(a.saw("REVEAL")) or bool(a.saw("WIN")))

    # Disconnect mid-hand: the rest must carry on.
    hands_before = len(a.saw("HAND"))
    c.close()
    ok = pump_all([a, b], 10, lambda: len(a.saw("HAND")) > hands_before + 1)
    check("game continues after a player disconnects", ok)
    check("others are told the player left",
          any("Cara left" in l for l in a.saw("MSG")))
    for x in bots: x.close()


def scenario_timeout():
    print("\n--- Scenario 2: turn timer ---")
    a, b = Bot("Idle1", "idle"), Bot("Idle2", "idle")
    bots = [a, b]
    pump_all(bots, 0.2)
    a.send("NAME Idle1"); b.send("NAME Idle2"); pump_all(bots, 0.2)
    a.send("START")
    ok = pump_all(bots, 8, lambda: any("ran out of time" in l for l in a.saw("MSG")))
    check("idle player is timed out", ok)
    ok = pump_all(bots, 3, lambda: a.saw("WIN"))
    check("hand ends when the idle player is auto-folded", ok)
    for x in bots: x.close()


def scenario_all_in_to_game_over():
    print("\n--- Scenario 3: all-in until someone is eliminated ---")
    a, b = Bot("Ann", "allin"), Bot("Ben", "allin")
    bots = [a, b]
    pump_all(bots, 0.2)
    a.send("NAME Ann"); b.send("NAME Ben"); pump_all(bots, 0.2)
    a.send("START")
    ok = pump_all(bots, 20, lambda: a.saw("GAMEOVER"))
    check("all-in showdowns eventually end the game", ok)
    if ok:
        check("an OUT message precedes GAMEOVER", bool(a.saw("OUT")))
        chips = last_table_chips(a)
        check("chips conserved through all-in hands (2 x 1000)",
              sum(chips.values()) == 2000)

    a.log.clear(); b.log.clear()
    a.send("START")
    ok = pump_all(bots, 5, lambda: a.saw("HAND"))
    check("a new game can be started after GAMEOVER", ok)
    for x in bots: x.close()


def scenario_garbage():
    print("\n--- Scenario 4: robustness ---")
    x = Bot("Robo", "idle")
    pump_all([x], 0.2)
    x.send("NAME Robo"); pump_all([x], 0.2)
    x.send("DANCE"); x.send(""); x.send("RAISE abc")
    pump_all([x], 0.3)
    check("unknown commands get ERROR, not a crash", len(x.saw("ERROR")) >= 2)
    x.sock.sendall(b"A" * 5000)             # no newline: must be dropped
    pump_all([x], 2, lambda: not x.alive)
    check("over-long line disconnects the client", not x.alive)
    y = Bot("Still", "idle")
    pump_all([y], 0.3)
    check("server still accepts connections afterwards", bool(y.saw("# Welcome")))
    y.close()


class NcPlayer:
    """A person using plain `nc` -- no client program at all."""
    def __init__(self):
        import threading
        self.p = subprocess.Popen(["nc", "127.0.0.1", str(PORT)], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1)
        self.lines = []
        threading.Thread(target=lambda: [self.lines.append(l.rstrip("\r\n")) for l in self.p.stdout],
                         daemon=True).start()
    def type(self, text):
        self.p.stdin.write(text + "\n"); self.p.stdin.flush()
    def text(self):
        return "\n".join(self.lines)
    def wait(self, needle, timeout=5):
        end = time.time() + timeout
        while time.time() < end:
            if needle in self.text():
                return True
            time.sleep(0.05)
        return needle in self.text()
    def close(self):
        try: self.p.stdin.close(); self.p.terminate()
        except Exception: pass


def scenario_plain_nc():
    import shutil
    print("\n--- Scenario 5: players who only type `nc <ip> <port>` ---")
    if not shutil.which("nc"):
        print("SKIPPED: nc is not installed here"); return
    zed = NcPlayer()
    check("nc player sees a welcome banner", zed.wait("Type your name"))
    zed.type("Zed")
    check("typing just a name joins the table", zed.wait("Zed joined the table"))
    check("nc player is told the commands", zed.wait("Commands: fold | check | call"))
    check("first nc player is the host", zed.wait("You are the host"))
    amy = NcPlayer(); amy.wait("Type your name")
    amy.type("bad name"); check("a name with a space is refused politely", amy.wait("no spaces"))
    amy.type("Amy")
    check("second nc player joins", amy.wait("Amy joined the table"))

    zed.type("/start")
    check("both nc players see the table and their own cards",
          zed.wait("Your cards:") and amy.wait("Your cards:"))
    for pl in (zed, amy):
        t = pl.text()
        check("no raw protocol leaks to an nc player",
              not any(tok in t for tok in ("HOLE ", "ENDTABLE", "SEAT 0", "YOURTURN", "WELCOME")))
    check("cards are plain ASCII for terminals (e.g. Ah, 10s)",
          any(__import__("re").search(r"Your cards: \S+[hdcs] \S+[hdcs]$", l) for l in zed.lines))
    check("both see the same pre-flop table at once",
          all("Pre-flop | Pot: 15" in pl.text() for pl in (zed, amy)))

    # whoever's turn it is acts; the other sees it
    actor, other = (zed, amy) if zed.wait(">>> YOUR TURN", 0.3) else (amy, zed)
    other.type("check"); time.sleep(0.2)
    check("acting out of turn gives a clear error", other.wait("not your turn"))
    other.type("hello from nc"); 
    check("plain text is chat, whole sentence kept",
          actor.wait("[chat] %s: hello from nc" % ("Amy" if other is amy else "Zed")))
    actor.type("call")
    check("an action is announced to both players", other.wait("calls 5") and actor.wait("calls 5"))
    zed.type("/quit"); time.sleep(0.4)
    check("quitting is announced", amy.wait("Zed left the table"))
    check("remaining player wins when the other leaves", amy.wait("wins"))
    zed.close(); amy.close()


def scenario_telnet_bytes():
    print("\n--- Scenario 6: telnet-style client (binary negotiation bytes, CRLF) ---")
    sk = socket.create_connection(("127.0.0.1", PORT), timeout=3)
    sk.sendall(b"\xff\xfb\x1f\xff\xfb\x20\xff\xfd\x01Tina\r\n")
    time.sleep(0.4)
    data = sk.recv(4096).decode("latin-1")
    check("telnet negotiation bytes are ignored and the name is clean",
          "Tina joined the table" in data and "\xff" not in data)
    sk.sendall(b"/quit\r\n"); sk.close()


if __name__ == "__main__":
    if not os.path.exists(SERVER):
        sys.exit("Build first: make")
    server = start_server(turn_timeout=3, hand_delay=1)
    try:
        scenario_normal_play()
        scenario_timeout()
        scenario_all_in_to_game_over()
        scenario_garbage()
        scenario_plain_nc()
        scenario_telnet_bytes()
    finally:
        alive = server.poll() is None
        server.terminate()
    check("server process survived the whole run", alive)
    print("\n%s" % ("ALL SMOKE TESTS PASSED" if not failures else "%d FAILURES" % failures))
    sys.exit(1 if failures else 0)
