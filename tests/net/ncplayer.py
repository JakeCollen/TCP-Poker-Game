"""
ncplayer.py -- a tiny stand-in for a person using `nc`, for the network tests.

It opens a plain TCP connection to the server, sends lines exactly as nc
would when you press Enter, and collects whatever text the server sends
back. Nothing here knows the server's internals: the tests only see what a
real nc player would see.
"""

import socket
import sys
import time

# Internal event names that must never reach a player's screen raw.
RAW_EVENT_WORDS = ("HOLE ", "TABLE ", "SEAT ", "YOURTURN", "ENDTABLE", "NAMEOK")

failures = 0


class Player:
    def __init__(self, port, host="127.0.0.1"):
        self.sock = socket.create_connection((host, port), timeout=5)
        self.sock.settimeout(0.05)
        self.screen = ""        # everything received so far
        self.closed = False

    def say(self, text):
        """Type a line and press Enter (nc sends "\\n"; telnet "\\r\\n")."""
        self.sock.sendall((text + "\r\n").encode())

    def read(self, wait=0.3):
        """Wait a moment, then return the new text received since last read."""
        time.sleep(wait)
        chunks = []
        while True:
            try:
                data = self.sock.recv(65536)
            except socket.timeout:
                break
            except OSError:
                self.closed = True
                break
            if not data:
                self.closed = True
                break
            chunks.append(data.decode(errors="replace"))
        new = "".join(chunks)
        self.screen += new
        return new

    def wait_for(self, text, timeout=5.0):
        """Read until `text` appears in the new output or the timeout passes."""
        collected = ""
        deadline = time.time() + timeout
        while time.time() < deadline:
            collected += self.read(0.05)
            if text in collected:
                return collected
        return collected

    def close(self):
        self.sock.close()


def check(name, condition, detail=""):
    global failures
    if condition:
        print(f"  PASS  {name}")
    else:
        failures += 1
        print(f"  FAIL  {name}" + (f": {detail}" if detail else ""))


def lines(text):
    return [l.strip() for l in text.splitlines() if l.strip()]


def finish(test_name):
    if failures == 0:
        print(f"{test_name}: ALL PASSED")
        sys.exit(0)
    print(f"{test_name}: {failures} FAILED")
    sys.exit(1)


def port_from_args():
    if len(sys.argv) < 2:
        print(f"usage: {sys.argv[0]} <port>   (a server must be running on it)")
        sys.exit(2)
    return int(sys.argv[1])
