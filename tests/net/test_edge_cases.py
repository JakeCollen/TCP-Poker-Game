#!/usr/bin/env python3
"""
test_edge_cases.py -- awkward situations a real network game has to handle.

  - the host leaves the lobby: the next player is told they are now host
  - the table is full (10 players): the 11th connection is turned away
  - the player whose turn it is disconnects: they are folded and the game
    carries on (here it ends, since only one player is left)
  - a 0-second pause between hands still deals the next hand

Needs a fresh server with no pause between hands:
                        ./build/server <port> 30 0
Run:                    python3 tests/net/test_edge_cases.py <port>
"""

import time
from ncplayer import Player, check, finish, lines, port_from_args

port = port_from_args()
print("test_edge_cases")

# --- Host leaves the lobby -------------------------------------------------
ana, ben, cal = Player(port), Player(port), Player(port)
for p, name in ((ana, "Ana"), (ben, "Ben"), (cal, "Cal")):
    p.read(0.05)
    p.say(name)
    time.sleep(0.1)
for p in (ana, ben, cal):
    p.read()

ana.close()
b = ben.read()
c = cal.read()
check("next player is told they are now host", "You are now the host" in b, lines(b))
check("other players are not told they are host", "now the host" not in c)

# --- Table full --------------------------------------------------------------
# Ben and Cal hold 2 of the 10 slots; 8 more fill the table, the 11th is refused.
extras = [Player(port) for _ in range(8)]
time.sleep(0.2)
eleventh = Player(port)
msg = eleventh.read()
eleventh.read(0.3)
check("11th connection is told the table is full", "table is full" in msg, msg)
check("11th connection is closed", eleventh.closed)
for p in extras:
    p.close()

# --- Player on turn disconnects (heads-up) ------------------------------------
ben.read(); cal.read()
ben.say("/start")
b = ben.wait_for("Your cards")
c = cal.wait_for("Your cards")
on_turn, other = (ben, cal) if "YOUR TURN" in b else (cal, ben)

on_turn.close()
o = other.wait_for("Back in the lobby", timeout=5)
check("disconnected player is folded, other wins", "everyone else folded" in o, lines(o))
check("game ends with one player left", "GAME OVER" in o)
check("lobby message names the host", "(the host) can type /start" in o)

# --- 0-second pause between hands --------------------------------------------
x, y = Player(port), Player(port)
for p, name in ((x, "Xia"), (y, "Yan")):
    p.read(0.05)
    p.say(name)
    time.sleep(0.1)
other.read(); x.read(); y.read()

# `other` is still connected and is now the host.
other.say("/start")
deadline = time.time() + 15
while time.time() < deadline and "Hand #3" not in other.screen:
    for p in (other, x, y):
        new = p.read(0.1)
        if "YOUR TURN" in new:
            p.say("fold")          # end each hand quickly
check("with a 0-second pause, hands keep coming", "Hand #3" in other.screen)

finish("test_edge_cases")
