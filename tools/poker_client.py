#!/usr/bin/env python3
"""
Poker client for any laptop (Windows, macOS, Linux) -- needs only Python 3.6+.
It speaks the same text protocol as the C client (see include/protocol.h).

    python3 poker_client.py [server_ip] [name] [port]

Commands:  fold | check | call | raise <total> | bet <total> | allin
           /start (host)  /table  /help  /quit      anything else is chat
"""
import os
import socket
import sys
import threading

DEFAULT_PORT = 8080
SYMBOLS = {"H": "♥", "D": "♦", "C": "♣", "S": "♠"}
RED = {"H", "D"}
PRINT_LOCK = threading.Lock()

if os.name == "nt":
    os.system("")   # turns on ANSI colours in the Windows console
try:
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
except AttributeError:
    pass

USE_COLOR = sys.stdout.isatty()


def out(text=""):
    with PRINT_LOCK:
        print(text)
        sys.stdout.flush()


def card(code):
    if len(code) != 2 or code[1] not in SYMBOLS:
        return code
    rank = "10" if code[0] == "T" else code[0]
    text = rank + SYMBOLS[code[1]]
    if USE_COLOR and code[1] in RED:
        text = "\033[31m" + text + "\033[0m"
    return text


def cards(codes):
    return " ".join(card(c) for c in codes)


STAGES = {"PREFLOP": "Pre-flop", "FLOP": "Flop", "TURN": "Turn",
          "RIVER": "River", "SHOWDOWN": "Showdown"}


class State:
    def __init__(self):
        self.my_name = ""
        self.hole = []
        self.table = {}
        self.seats = {}
        self.board = []
        self.receiving = False


def render_table(st):
    t = st.table
    lines = ["", "========== %s | Pot: %d | Bet to match: %d ==========" % (
        STAGES.get(t["stage"], t["stage"]), t["pot"], t["bet"])]
    lines.append("Board: " + (cards(st.board) if st.board else "(no cards yet)"))
    lines.append("")
    for i in sorted(st.seats):
        s = st.seats[i]
        roles = []
        if i == t["dealer"]: roles.append("D")
        if i == t["sb"]: roles.append("SB")
        if i == t["bb"]: roles.append("BB")
        line = " %s %-6s %-15s %6d chips" % (">" if i == t["turn"] else " ",
                                             "/".join(roles), s["name"], s["chips"])
        if s["bet"] > 0: line += "   bet %d" % s["bet"]
        if s["status"] == "FOLDED": line += "   (folded)"
        if s["status"] == "ALLIN": line += "   (ALL-IN)"
        if s["name"] == st.my_name: line += "   <- you"
        lines.append(line)
    if st.hole:
        lines += ["", "Your cards: " + cards(st.hole)]
    out("\n".join(lines))


def action_text(parts):
    name, verb = parts[0], parts[1]
    rest = parts[2:]
    flag = " (all-in!)" if "ALLIN" in rest else ""
    amount = next((r for r in rest if r != "ALLIN"), "")
    if verb == "FOLD": return "%s folds." % name
    if verb == "CHECK": return "%s checks." % name
    if verb == "CALL": return "%s calls %s%s." % (name, amount, flag)
    if verb == "BET": return "%s bets %s%s." % (name, amount, flag)
    if verb == "RAISE": return "%s raises to %s%s." % (name, amount, flag)
    return " ".join(parts)


def handle(st, line):
    parts = line.split()
    if not parts:
        return
    tag, rest = parts[0], line[len(parts[0]):].strip()

    if tag.startswith("#"):      # banner / comment lines are for plain terminals
        return

    if tag == "WELCOME":
        out("Connected as player #%s." % (parts[1] if len(parts) > 1 else "?"))
    elif tag == "NAMEOK" and len(parts) > 1:
        st.my_name = parts[1]
    elif tag == "MSG":
        out(rest)
    elif tag == "ERROR":
        out("! " + rest)
    elif tag == "CHAT" and len(parts) > 1:
        out("[chat] %s: %s" % (parts[1], line.split(None, 2)[2] if len(parts) > 2 else ""))
    elif tag == "HAND" and len(parts) >= 3:
        st.hole = []
        out("\n######## Hand #%s (dealer: %s) ########" % (parts[1], parts[2]))
    elif tag == "HOLE" and len(parts) >= 3:
        st.hole = parts[1:3]
    elif tag == "TABLE" and len(parts) >= 9:
        st.table = {"stage": parts[1], "pot": int(parts[2]), "bet": int(parts[3]),
                    "dealer": int(parts[4]), "sb": int(parts[5]), "bb": int(parts[6]),
                    "turn": int(parts[7])}
        st.seats, st.board, st.receiving = {}, [], True
    elif tag == "SEAT" and st.receiving and len(parts) >= 6:
        st.seats[int(parts[1])] = {"name": parts[2], "chips": int(parts[3]),
                                   "bet": int(parts[4]), "status": parts[5]}
    elif tag == "BOARD" and st.receiving:
        st.board = [c for c in parts[1:] if c != "-"]
    elif tag == "ENDTABLE" and st.receiving:
        st.receiving = False
        render_table(st)   # every table update is shown to every player
    elif tag == "YOURTURN" and len(parts) >= 5:
        to_call, min_to, max_to, secs = (int(x) for x in parts[1:5])
        msg = "\n>>> YOUR TURN" + (" (%d seconds)" % secs if secs > 0 else "")
        opts = "fold | call %d" % to_call if to_call > 0 else "check"
        if min_to > 0:
            verb = "bet" if st.table.get("bet", 0) == 0 else "raise"
            if min_to < max_to:
                opts += " | %s <total> (min %d, max %d)" % (verb, min_to, max_to)
            opts += " | allin (%d)" % max_to
        out(msg + "\n    Options: " + opts)
    elif tag == "ACTION" and len(parts) >= 3:
        out(action_text(parts[1:]))
    elif tag == "REVEAL" and len(parts) >= 4:
        out("%s shows %s - %s" % (parts[1], cards(parts[2:4]), " ".join(parts[4:])))
    elif tag == "WIN" and len(parts) >= 3:
        st.hole = []
        how = " ".join(parts[3:])
        if how:
            out("*** %s wins %s with %s ***" % (parts[1], parts[2], how))
        else:
            out("*** %s wins %s (everyone else folded) ***" % (parts[1], parts[2]))
    elif tag == "OUT" and len(parts) > 1:
        out("%s is out of chips and has been eliminated." % parts[1])
    elif tag == "GAMEOVER" and len(parts) > 1:
        st.hole = []
        out("\n######## GAME OVER - %s wins! ########" % parts[1])
    else:
        out(line)


def reader(sock, st):
    buf = b""
    while True:
        try:
            data = sock.recv(4096)
        except OSError:
            data = b""
        if not data:
            out("\nServer disconnected.")
            os._exit(0)
        buf += data
        while b"\n" in buf:
            raw, buf = buf.split(b"\n", 1)
            handle(st, raw.decode("utf-8", "replace").rstrip("\r"))


HELP = """
Commands:
  fold | check | call | raise <total> | bet <total> | allin
      (raise/bet amounts are the TOTAL you want to have bet this round)
  /start   host only: start the game
  /table   redraw the table
  /help    show this help
  /quit    disconnect
  anything else is sent as chat to the table
"""


def user_line(sock, text):
    """Returns False to quit."""
    text = text.strip()
    if not text:
        return True
    if text.startswith("/"):
        word = text[1:].strip().lower()
        if word in ("help", "?"):
            out(HELP)
        elif word == "quit":
            return False
        elif word in ("start", "table", "fold", "check", "call", "allin"):
            sock.sendall((word.upper() + "\n").encode())
        else:
            out("Unknown command. Type /help for the list.")
        return True
    words = text.split()
    verb = words[0].lower()
    if verb in ("fold", "check", "call", "allin") and len(words) == 1:
        sock.sendall((verb.upper() + "\n").encode())
    elif verb in ("raise", "bet"):
        if len(words) == 2 and words[1].isdigit() and int(words[1]) > 0:
            sock.sendall(("RAISE %s\n" % words[1]).encode())
        else:
            out("Usage: raise <total amount>   (for example: raise 60)")
    else:
        sock.sendall(("CHAT " + text + "\n").encode())
    return True


def main():
    ip = sys.argv[1] if len(sys.argv) > 1 else input("Server IP [127.0.0.1]: ").strip() or "127.0.0.1"
    name = sys.argv[2] if len(sys.argv) > 2 else input("Your name: ").strip()
    port = int(sys.argv[3]) if len(sys.argv) > 3 else DEFAULT_PORT

    try:
        sock = socket.create_connection((ip, port), timeout=10)
    except OSError as err:
        sys.exit("Could not connect to %s:%d (%s)" % (ip, port, err))
    sock.settimeout(None)

    out("Connected to poker server! (python client)")
    out("Type /help for commands, /quit to disconnect.\n")

    st = State()
    threading.Thread(target=reader, args=(sock, st), daemon=True).start()
    sock.sendall(("NAME %s\n" % name).encode())

    try:
        for line in sys.stdin:
            if not user_line(sock, line):
                break
    except (KeyboardInterrupt, OSError):
        pass
    try:
        sock.sendall(b"QUIT\n")
    except OSError:
        pass
    sock.close()
    out("Disconnected from server.")


if __name__ == "__main__":
    main()
