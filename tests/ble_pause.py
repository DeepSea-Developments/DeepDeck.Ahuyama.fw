"""Opt-in fixture check. Temporarily disconnect an already paired host without unpairing."""
import argparse
import re
import time

import serial
from serial.tools.list_ports import comports

if not __debug__:
    raise RuntimeError("Assertions required")

parser = argparse.ArgumentParser()
parser.add_argument("--port", required=True)
args = parser.parse_args()
assert any(p.device == args.port and (p.vid, p.pid) == (0x10c4, 0xea60) for p in comports())
port = serial.Serial(port=None, baudrate=115200, timeout=.2, write_timeout=.5)
port.port = args.port
port.dtr = port.rts = False


def ask(command, expected):
    port.write(b"DD " + command + b"\n")
    until = time.monotonic() + 4
    while time.monotonic() < until:
        reply = re.fullmatch(b"DD " + expected, port.readline().strip())
        if reply:
            return reply.groups()
    raise TimeoutError(command)


def hosts():
    return tuple(map(int, ask(b"HOSTS", rb"HOSTS (\d+) (\d+) (\d+)")))


with port:
    port.reset_input_buffer()
    ask(b"PING", b"FIXTURE 1")
    count, active, mode = hosts()
    assert count and active and not mode, "Start with an authenticated host"
    ask(b"BLE", b"BLE 1")
    try:
        for i in range(20):
            time.sleep(.6)
            assert hosts() == (count, 0, 3), "Unexpected reconnection or roster change"
        print("PASS 20 paused samples over at least 12 seconds")
    finally:
        ask(b"REJOIN", b"REJOIN 1")
    for i in range(60):
        time.sleep(.5)
        if hosts() == (count, active, 0):
            break
    else:
        raise TimeoutError("Use the saved host to reconnect")
    print("PASS same host reconnected with the saved roster intact")
