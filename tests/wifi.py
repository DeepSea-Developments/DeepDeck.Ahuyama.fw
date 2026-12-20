"""Run Wi-Fi fault tests against a provisioned Ahuyama USB fixture only."""
import argparse
from release_version import FIXTURE_VERSION
import http.client
import ipaddress
import json
import re
import time

import serial
from serial.tools.list_ports import comports

if not __debug__:
    raise RuntimeError("Tests require assertions")


def observe(port, command):
    port.reset_input_buffer()
    port.write(b"DD PING\n")
    limit = time.monotonic() + 4
    while time.monotonic() < limit:
        if port.readline().strip() == b"DD FIXTURE 1":
            break
    else:
        raise RuntimeError("USB fixture unavailable")
    port.write(command + b"\n")
    start = time.monotonic()
    events = []
    boots = 0
    ready = False
    while time.monotonic() - start < 170:
        line = port.readline()
        assert not any(x in line for x in (b"Guru Meditation", b"Brownout", b"panic", b"assert failed"))
        if b"rst:0x" in line:
            boots += 1
        if ("DD ready " + FIXTURE_VERSION).encode() in line:
            ready = True
        match = re.search(rb"DD WIFI ([A-Z_]+)(?: (-?\d+))?", line)
        if match:
            elapsed = time.monotonic() - start
            events.append((match[1], match[2], elapsed))
            print(f"{elapsed:.2f}s", match[1].decode(), (match[2] or b"").decode(), flush=True)
        lease = re.search(rb"DD station ([0-9.]+)", line)
        if not lease:
            continue
        assert ready and boots == 1, "Unexpected boot count or missing keyboard task"
        ip = ipaddress.IPv4Address(lease[1].decode())
        assert ip.is_private and not ip.is_loopback and not ip.is_link_local
        return events, str(ip), time.monotonic() - start
    raise AssertionError("No station address before deadline")


def verify_http(address):
    for attempt in range(3):
        client = http.client.HTTPConnection(address, timeout=8)
        try:
            client.request("GET", "/api/health")
            response = client.getresponse()
            assert response.status == 200
            health = json.loads(response.read())
            assert health["version"] == FIXTURE_VERSION and not health["unlocked"]
            return
        except (ConnectionError, TimeoutError):
            if attempt == 2:
                raise
            time.sleep(1)
        finally:
            client.close()


def check(port, scenario):
    command = b"DD NOIP" if scenario == "lease" else b"DD REJECT"
    events, address, elapsed = observe(port, command)
    names = [name for name, _, _ in events]
    starts = [t for name, code, t in events if name == b"START" and code == b"-1"]
    if scenario == "lease":
        assert b"DROPPED" in names and b"TIMEOUT" in names and b"AP" not in names
        assert names.index(b"DROPPED") < names.index(b"TIMEOUT")
        assert names.count(b"START") >= 2
    else:
        assert len(starts) == 6 and b"AP" in names and b"RESUME" in names
        for i in range(5):
            assert abs(starts[i+1] - starts[i] - (1 << i)) < 0.75
        idle = events[names.index(b"RESUME")][2] - events[names.index(b"AP")][2]
        assert 59 <= idle <= 65
    verify_http(address)
    print(f"PASS {scenario}, IP after {elapsed:.2f}s, HTTP ready, no extra reset")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", required=True)
    parser.add_argument("--test", choices=["lease", "fallback", "both"], default="both")
    args = parser.parse_args()
    assert any(p.device == args.port and p.vid == 0x10c4 and p.pid == 0xea60 for p in comports())
    uart = serial.Serial(port=None, baudrate=115200, timeout=.15, write_timeout=.4)
    uart.port = args.port
    uart.dtr = uart.rts = False
    with uart:
        for name in ("lease", "fallback"):
            if args.test in (name, "both"):
                check(uart, name)
