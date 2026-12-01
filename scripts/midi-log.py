#!/usr/bin/env python3
#
# Log MIDI arriving on a USB MIDI port: one line per message, timestamped,
# to the terminal and a file. Use it next to the shieldXL's SD log
# (SD:/logs/NNNN.log) to compare what went in with what came back out.
# Needs alsa-utils (amidi) and access to /dev/snd (audio group).
#
# usage: scripts/midi-log.py [port] [file]
#   port  default hw:0,0,0 (see amidi -l; the H12MIDI Pro's TRS jack 6 is
#         hw:0,0,5)
#   file  default midi-YYYYmmdd-HHMMSS.log in the current directory
#
# Stop with Ctrl-C.
#
import datetime
import os
import subprocess
import sys

NAMES = {0x80: "NoteOff", 0x90: "NoteOn", 0xA0: "PolyAT", 0xB0: "CC",
         0xC0: "Prog", 0xD0: "ChanAT", 0xE0: "Bend",
         0xF0: "SysEx", 0xF1: "MTC", 0xF2: "SongPos", 0xF3: "SongSel",
         0xF6: "Tune", 0xF8: "Clock", 0xFA: "Start", 0xFB: "Cont",
         0xFC: "Stop", 0xFE: "Sense", 0xFF: "Reset"}


def data_length(status):
    if status < 0xF0:
        return 1 if status & 0xF0 in (0xC0, 0xD0) else 2
    return {0xF1: 1, 0xF2: 2, 0xF3: 1}.get(status, 0)


class Parser:
    """Same rules as firmware/midiparser.cpp; keeps SysEx bytes."""

    def __init__(self):
        self.running = None
        self.message = []
        self.needed = 0
        self.sysex = None

    def feed(self, byte):
        if byte >= 0xF8:
            return [[byte]]
        out = []
        if self.sysex is not None:
            if byte < 0x80:
                self.sysex.append(byte)
                return out
            if byte == 0xF7:
                self.sysex.append(byte)
                out.append(self.sysex)
                self.sysex = None
                return out
            out.append(self.sysex + ["aborted"])
            self.sysex = None
        if byte >= 0x80:
            if byte >= 0xF0:
                self.running = None
            if byte == 0xF0:
                self.sysex = [byte]
                return out
            n = data_length(byte)
            if n == 0:
                out.append([byte])
                self.needed = 0
                return out
            if byte < 0xF0:
                self.running = byte
            self.message = [byte]
            self.needed = n
            return out
        if self.needed == 0:
            if self.running is None:
                out.append(["stray", byte])
                return out
            self.message = [self.running]
            self.needed = data_length(self.running)
        self.message.append(byte)
        if len(self.message) == self.needed + 1:
            out.append(self.message)
            self.needed = 0
        return out


def describe(message):
    if message[0] == "stray":
        return "%02X       (stray data byte)" % message[1]
    flag = ""
    if message[-1] == "aborted":
        message = message[:-1]
        flag = " (aborted)"
    status = message[0]
    if status == 0xF0:
        hex_bytes = " ".join("%02X" % b for b in message)
        return "%s  SysEx %uB%s" % (hex_bytes, len(message), flag)
    hex_bytes = " ".join("%02X" % b for b in message)
    name = NAMES.get(status & 0xF0 if status < 0xF0 else status, "?")
    channel = " ch%u" % ((status & 0x0F) + 1) if status < 0xF0 else ""
    return "%-8s  %s%s" % (hex_bytes, name, channel)


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "hw:0,0,0"
    path = sys.argv[2] if len(sys.argv) > 2 else \
        datetime.datetime.now().strftime("midi-%Y%m%d-%H%M%S.log")

    # amidi -r writes the raw bytes as they arrive, unbuffered
    amidi = subprocess.Popen(["amidi", "-p", port, "-r", "/dev/stdout"],
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    print("Logging %s to %s (Ctrl-C to stop)" % (port, path), file=sys.stderr)

    parser = Parser()
    with open(path, "a", buffering=1) as log:
        try:
            while True:
                chunk = os.read(amidi.stdout.fileno(), 256)
                if not chunk:
                    print("amidi exited (port busy or unplugged?)", file=sys.stderr)
                    return 1
                stamp = datetime.datetime.now().strftime("%H:%M:%S.%f")[:-3]
                for byte in chunk:
                    for message in parser.feed(byte):
                        line = "%s %s" % (stamp, describe(message))
                        print(line, flush=True)
                        log.write(line + "\n")
        except KeyboardInterrupt:
            return 0
        finally:
            amidi.terminate()


if __name__ == "__main__":
    sys.exit(main())
