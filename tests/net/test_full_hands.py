#!/usr/bin/env python3
"""
test_full_hands.py -- two players call/check every hand down to the showdown.

Checks that hands run all the way through (flop, turn, river, showdown,
payout) and that the next hand starts by itself after the pause.

Needs a fresh server:   ./build/server <port> 30 1
Run:                    python3 tests/net/test_full_hands.py <port>
"""

import time
from ncplayer import Player, check, finish, port_from_args, RAW_EVENT_WORDS

port = port_from_args()
print("test_full_hands")

a = Player(port)
b = Player(port)
a.say("Jake")
time.sleep(0.1)
b.say("Maddox")
a.read(); b.read()
a.say("/start")

HANDS = 3
deadline = time.time() + 30

# Whenever it is someone's turn, they call (or check if nothing to call).
while time.time() < deadline and a.screen.count(" wins ") < HANDS:
    for p in (a, b):
        new = p.read(0.1)
        if "YOUR TURN" in new:
            options = new.split("YOUR TURN")[-1]
            p.say("call" if "call " in options else "check")

screen = a.screen
check(f"{HANDS} hands played to the end", screen.count(" wins ") >= HANDS,
      f"only {screen.count(' wins ')} finished")
for street in ("Flop", "Turn", "River"):
    check(f"{street} was dealt", f"{street} |" in screen)
check("cards revealed at showdown", " shows " in screen)
check("hand names shown at showdown", " with " in screen)
check("next hand started automatically", "Hand #2" in screen)
check("no raw protocol lines on screen",
      not any(w in a.screen + b.screen for w in RAW_EVENT_WORDS))

finish("test_full_hands")
