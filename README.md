# Texas Hold'em over TCP

A multiplayer no-limit Texas Hold'em game written in C. One server hosts a
table for 2-10 players; each player connects with a terminal client.

## Build and run

    make                 # builds build/poker_server and build/poker_client
    make test            # unit tests (deck, hand evaluation, game, betting, protocol)
    make smoke           # end-to-end test: real server + real TCP clients

    ./build/poker_server [port] [turn_timeout_s] [hand_delay_s]   # defaults: 8080 60 5
    ./build/poker_client [server_ip] [name] [port]                # defaults: 127.0.0.1, asks, 8080

Start the server, then run one client per player (several terminals, or other
machines using the server's IP). The first player to join is the host and
types `/start` once everyone has arrived.

## Playing

| Type | Meaning |
|------|---------|
| `fold`, `check`, `call` | the usual |
| `raise 60` / `bet 60` | raise **to** a total of 60 this betting round |
| `allin` | bet everything |
| `/start` | host: start the game (2+ players) |
| `/table` | redraw the table |
| `/help`, `/quit` | help, leave |
| anything else | chat to the table |

Everyone starts with 1000 chips, blinds are 5/10. When it is your turn the
client lists exactly what you can do. A player who runs out of the turn timer
is checked (if free) or folded. Busted players are eliminated; the last
player standing wins and the table returns to the lobby. Players who join
mid-game are dealt in on the next hand; a player who disconnects is folded.

## Layout

    include/poker.h       shared game structs and game API
    include/protocol.h    wire protocol (documented at the top), parsing helpers
    src/game/deck.c       deck, shuffle, deal
    src/game/game.c       actions, blinds, pots, side pots, showdown settlement
    src/game/hand_eval.c  7-card hand evaluation and ranking
    src/game/betting.c    hand flow: who acts next, street transitions, run-outs,
                          starting a hand, between-hand bookkeeping
    src/common/protocol.c line buffering, command parsing, card/hand text
    src/server/server.c   select() loop, sessions, timers, broadcasting
    src/client/client.c   terminal UI
    tests/                unit tests, randomized hand fuzzer, end-to-end smoke test

The game logic never touches the network, so everything except the sockets is
unit-tested. `tests/test_betting.c` plays 6000 random hands (uneven stacks, 2-10
players, constant all-ins) and checks that chips are never created or lost.

## Wire protocol

Plain text, one message per line, so you can also play with `nc localhost 8080`
(`NAME bob`, `START`, `CALL` ...). The full message list is in `include/protocol.h`.

## Changes made to the original code

* `game.c`: `post_blinds` now uses the shared `get_blind_positions`, and a
  short-stacked big blind can no longer lower the amount to match below the
  small blind.
* `tests/test_game.c`: fixed two test bugs (expected 1000 instead of 1100 chips in
  the "multiple folds" test, and the total test count was 5 for 6 tests, so a
  failing test was hidden behind "5/5 passed").
* `Makefile`: removed a duplicate rule, `make` builds the game, `make test`
  runs every suite.
