#!/usr/bin/env python3
"""
test_basic.py -- the everyday things a player does over nc.

Needs a fresh server:   ./build/server <port> 30 1
Run:                    python3 tests/net/test_basic.py <port>
"""

import re
from ncplayer import Player, check, finish, lines, port_from_args, RAW_EVENT_WORDS

port = port_from_args()
print("test_basic")

# Connecting shows a welcome banner asking for a name.
jake = Player(port)
maddox = Player(port)
banner = jake.read()
check("welcome banner on connect", "Welcome to the poker server" in banner, banner)

# The first line typed is the player's name; the first to join is the host.
jake.say("Jake")
maddox.say("Maddox")
j = jake.read()
m = maddox.read()
check("name accepted, Jake is host", "You are the host" in j, j)
check("second player waits for host", "Waiting for the host (Jake)" in m, m)
check("command list shown after naming", "Commands:" in j)

# Name rules: no duplicates, no spaces.
dup = Player(port)
dup.read()
dup.say("jake")
check("duplicate name refused (case-insensitive)", "already taken" in dup.read())
dup.say("two words")
check("name with spaces refused", "no spaces" in dup.read())
dup.close()
jake.read(); maddox.read()

# Anything that is not a command is chat, seen by everyone.
jake.say("hello table")
check("chat reaches other players", "[chat] Jake: hello table" in maddox.read())

# Only the host can start.
maddox.say("/start")
check("non-host cannot /start", "Only the host" in maddox.read())

jake.say("/start")
j = jake.wait_for("Your cards")
m = maddox.wait_for("Your cards")
check("hand dealt to both players", "Your cards" in j and "Your cards" in m)
check("lines end in \\r\\n for telnet", "\r\n" in j)

# Each player sees only their own two cards.
jake_cards = re.search(r"Your cards: (.*)", j).group(1).strip()
maddox_cards = re.search(r"Your cards: (.*)", m).group(1).strip()
check("hole cards are private", jake_cards != maddox_cards and
      jake_cards not in m and maddox_cards not in j,
      f"{jake_cards} / {maddox_cards}")
check("no raw protocol lines on screen",
      not any(w in j + m for w in RAW_EVENT_WORDS))

# Work out whose turn it is.
actor, waiter = (jake, maddox) if "YOUR TURN" in j else (maddox, jake)

actor.say("raise 5")
check("raise below the current bet is refused",
      "must be more than the current bet" in actor.read())

actor.say("raise 40abc")
check("bad raise amount gives usage help", "Usage: raise" in actor.read())

waiter.say("call")
check("acting out of turn is refused", "It is not your turn" in waiter.read())

actor.say("raise 40")
seen = waiter.read()
check("a raise is announced to the table", "raises to 40" in seen, seen)
check("the next player is prompted", "YOUR TURN" in seen)

# /table redraws the table for one player.
actor.say("/table")
check("/table redraws the table", "Pot:" in actor.read())

# Someone joining mid-hand waits for the next hand.
sam = Player(port)
sam.read()
sam.say("Sam")
check("late joiner is told they join next hand", "dealt in next hand" in sam.read())

# Disconnecting is announced and /quit closes the connection.
sam.close()
check("disconnect is announced", "Sam left the table" in jake.read() + maddox.read())

jake.say("/quit")
jake.read(0.5)
check("/quit closes the connection", jake.closed)

finish("test_basic")
