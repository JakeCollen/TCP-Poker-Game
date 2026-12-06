#!/usr/bin/env python3
"""
test_random_play.py -- several players make random choices for a while.

Players fold, check, call, raise random amounts, go all-in, type invalid
commands, sometimes let their turn clock run out, and occasionally drop
their connection. The test passes if the server is still up and accepting
new players afterwards and nobody ever saw a raw protocol line.

Needs a fresh server with short timers:
                        ./build/server <port> 1 1
Run:                    python3 tests/net/test_random_play.py <port> [seconds] [players] [seed]
"""

import random
import re
import sys
import time
from ncplayer import Player, check, finish, port_from_args, RAW_EVENT_WORDS

port = port_from_args()
seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 20
count = int(sys.argv[3]) if len(sys.argv) > 3 else 4
random.seed(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
print(f"test_random_play ({count} players, {seconds:.0f}s)")

players = []
for i in range(count):
    p = Player(port)
    p.read(0.05)
    p.say(f"Bot{i}")
    players.append(p)
    time.sleep(0.05)

players[0].say("/help")
players[1].say("/nonsense")
players[0].say("/start")

all_text = ""
hands_seen = 0
deadline = time.time() + seconds

while time.time() < deadline:
    for p in list(players):
        new = p.read(0.03)
        all_text += new
        if "YOUR TURN" not in new:
            continue

        limits = re.search(r"min (\d+), max (\d+)", new)
        roll = random.random()
        if roll < 0.05:
            continue                                  # let the clock run out
        elif roll < 0.15:
            p.say("fold")
        elif roll < 0.30 and limits:
            low, high = int(limits.group(1)), int(limits.group(2))
            p.say(f"raise {random.randint(low, high)}")
        elif roll < 0.40:
            p.say("allin")
        elif roll < 0.45:
            p.say("raise 1")                          # refused: too small
        else:
            options = new.split("YOUR TURN")[-1]
            p.say("call" if "call " in options else "check")

    # Now and then a player drops out mid-game.
    if random.random() < 0.004 and len(players) > 2:
        players.pop().close()

    hands_seen = max(hands_seen, len(re.findall(r"Hand #\d+", all_text)))

check("several hands were played", hands_seen >= 3, f"saw {hands_seen}")
check("no raw protocol lines on any screen",
      not any(w in all_text for w in RAW_EVENT_WORDS))

late = Player(port)
check("server still accepts new players afterwards",
      "Welcome to the poker server" in late.read(0.5))

finish("test_random_play")
