#!/usr/bin/env python3
"""Receives the Wii U app's UDP debug log (port 4405) and prints / saves it.

  python3 logserver.py                 # print everything
  python3 logserver.py -o session.log  # also save to a file
  python3 logserver.py -b 192.168.1.20 # listen on one interface only

Set debug=1 in chiaki.conf on the Wii U (optionally debug_host=<this computer's IP>;
without it the app broadcasts, which some routers/Wi-Fi setups filter).
Same wire format as devkitPro's udplogserver, so that tool works too.
"""
import argparse
import socket
import sys

ap = argparse.ArgumentParser()
ap.add_argument("-p", "--port", type=int, default=4405)
ap.add_argument("-b", "--bind", default="0.0.0.0")
ap.add_argument("-o", "--out", help="also write the log to this file")
args = ap.parse_args()

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
sock.bind((args.bind, args.port))
out = open(args.out, "a", buffering=1) if args.out else None
print(f"listening on {args.bind}:{args.port} (Ctrl+C to stop)", file=sys.stderr)

seen = set()
try:
    while True:
        data, addr = sock.recvfrom(4096)
        if addr[0] not in seen:
            seen.add(addr[0])
            print(f"--- first packet from {addr[0]} ---", file=sys.stderr)
        text = data.decode("utf-8", errors="replace")
        sys.stdout.write(text if text.endswith("\n") else text + "\n")
        sys.stdout.flush()
        if out:
            out.write(text if text.endswith("\n") else text + "\n")
except KeyboardInterrupt:
    pass
