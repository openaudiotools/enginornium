#!/usr/bin/env python3
#
# Receive the shieldXL's network event log (UDP, see NET_LOG_SERVER in
# firmware/config.h) and print it with the PC's receive time, to the
# terminal and a file.
#
# usage: scripts/netlog.py [port] [file]
#   port  default 5140 (NET_LOG_PORT)
#   file  default netlog-YYYYmmdd-HHMMSS.log in the current directory
#
# Each line: PC time, sender address, then the Pi's line (seconds since its
# boot, message). Stop with Ctrl-C.
#
# From WSL, mirrored networking mode (networkingMode=mirrored in .wslconfig)
# lets the Pi reach this listener at the PC's LAN address. If nothing
# arrives, Windows Firewall may be blocking inbound UDP on this port.
#
import datetime
import socket
import sys


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 5140
    path = sys.argv[2] if len(sys.argv) > 2 else \
        datetime.datetime.now().strftime("netlog-%Y%m%d-%H%M%S.log")

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("0.0.0.0", port))
    print("Listening on UDP port %u, writing %s (Ctrl-C to stop)" % (port, path),
          file=sys.stderr)

    with open(path, "a", buffering=1) as log:
        try:
            while True:
                data, (address, _) = sock.recvfrom(65535)
                stamp = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
                text = data.decode("utf-8", errors="replace")
                for line in text.splitlines():
                    if not line:
                        continue
                    out = "%s %s %s" % (stamp, address, line)
                    print(out, flush=True)
                    log.write(out + "\n")
        except KeyboardInterrupt:
            return 0


if __name__ == "__main__":
    sys.exit(main())
