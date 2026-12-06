# Texas Hold'em over TCP

A multiplayer No-Limit Texas Hold'em poker game played over the network.
One computer runs the server; everyone else joins from a terminal with a
single command:

```
nc <server-ip> 8080
```

Players don't install anything. The server deals the cards, runs the betting,
pays out the pots and draws every player's table as plain text.

**ECSE 4670 Computer Communication Networks, Fall 2026, final project**
Jake Collen and Maddox McCormick

---

## Quick start

**Requirements (server computer):** Linux or WSL (Windows Subsystem for Linux), `gcc` and `make`.
**Requirements (players):** `nc` (netcat) or `telnet`. Both are built into macOS and Linux.

```bash
make                  # builds build/server
./build/server        # listens on TCP port 8080
```

On each player's computer:

```bash
nc <server-ip> 8080   # or: telnet <server-ip> 8080
```

To test on one machine, open a few terminals and run `nc localhost 8080` in each.

### Playing

1. Type your name and press Enter.
2. The **first player to join is the host**. When everyone is in, the host types `/start`.
3. When it's your turn, type one of the commands below.

| Command | What it does |
|---|---|
| `fold` | Give up this hand |
| `check` | Pass, when there is nothing to call |
| `call` | Match the current bet |
| `raise 60` | Raise so that your **total** bet this round is 60 (`bet 60` also works) |
| `allin` | Bet all your chips |
| `/table` | Redraw the table |
| `/help` | Show the command list |
| `/quit` | Leave the game |
| anything else | Sent to the table as chat |

Each player starts with 1000 chips, and the blinds are 5/10. You have 60
seconds to act; if your time runs out you check if you can, otherwise you
fold. Players who run out of chips are eliminated, and the last player left
wins.

### Server options

```
./build/server [port] [turn_seconds] [pause_between_hands_seconds]
./build/server 9000 30 3     # port 9000, 30-second turns, 3-second pause
```

A turn time of `0` turns off the turn timer.

---

## Letting other computers connect when the server runs in WSL

WSL 2 runs Linux in a small virtual machine behind its own NAT, so other
computers can't reach it directly. On the Windows machine:

1. Find the WSL address with `hostname -I` (inside WSL). Find the Windows
   Wi-Fi address with `ipconfig` (in Windows). Players connect to the
   **Windows** address.
2. In **PowerShell as Administrator**, forward port 8080 into WSL and allow it
   through the firewall:

   ```powershell
   netsh interface portproxy add v4tov4 listenport=8080 listenaddress=0.0.0.0 connectport=8080 connectaddress=<WSL-IP>
   New-NetFirewallRule -DisplayName "Poker 8080" -Direction Inbound -Protocol TCP -LocalPort 8080 -Action Allow
   ```

3. The WSL address can change after a reboot. If connections stop working,
   delete the forward and add it again with the new address:

   ```powershell
   netsh interface portproxy delete v4tov4 listenport=8080 listenaddress=0.0.0.0
   ```

4. When you are finished, remove the firewall rule:

   ```powershell
   Remove-NetFirewallRule -DisplayName "Poker 8080"
   ```

How to read the symptoms:

- If `nc` **hangs**, packets are being dropped. The firewall rule may be
  missing, or the computers may not be on the same network.
- If it **fails immediately** with "connection refused", nothing is listening.
  The server may not be running, or the forward may point at an old WSL address.
- Some campus and public Wi-Fi networks block devices from talking to each
  other. A phone hotspot avoids that.

Windows doesn't include `nc`. Windows players can use WSL, or turn on the
built-in Telnet Client (under "Turn Windows features on or off") and run
`telnet <server-ip> 8080`.

### Layout

```
Makefile               make / make test / make clean
include/
  poker.h              game types: cards, players, the table, pots
  protocol.h           message list, line buffer, command parser
  render.h             turns game events into the text a player sees
src/server/server.c    sockets, select() loop, game flow, player input
src/common/protocol.c  send_all, line buffering, parsing, card names
src/common/render.c    draws the table, cards, actions and results as text
src/game/deck.c        building and shuffling (Fisher-Yates) the deck
src/game/hand_eval.c   scoring the best 5-card hand from 7 cards
src/game/game.c        betting rules, streets, side pots, payouts
src/game/betting.c     whose turn it is, when a street ends, next hand setup
tests/                 unit and network tests (see below)
```

The code is commented throughout. A good starting point is the comment at
the top of `server.c`, which explains the order to read the file in.