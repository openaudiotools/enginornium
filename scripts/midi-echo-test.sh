#!/usr/bin/env bash
#
# Loop test for the TRS MIDI thru: send byte patterns through a USB MIDI
# interface into the shieldXL's TRS In and check that TRS Out returns them
# unchanged. Needs alsa-utils (amidi) and access to /dev/snd (audio group).
#
#   PC --USB--> interface MIDI OUT --> shieldXL TRS IN
#   PC <--USB-- interface MIDI IN  <-- shieldXL TRS OUT
#
# usage: scripts/midi-echo-test.sh [port]   (default hw:0,0,0; see amidi -l)
#
# The firmware routes whole messages (TRS -> TRS by default) and sends them
# with running status. The USB leg changes the bytes too: USB MIDI 1.0
# carries complete messages, so running status comes back expanded and
# real-time bytes come back outside the message they interrupted. Patterns
# list the bytes expected back where these differ from what is sent.
# Clock (F8) and active sensing (FE) are left out: the CME H12MIDI Pro drops
# them by default. To check whether a failure is the interface's doing, loop
# its OUT straight into its own IN and compare.
#
set -u

port="${1:-hw:0,0,0}"

if ! command -v amidi >/dev/null; then
	echo "amidi not found: sudo apt install alsa-utils" >&2
	exit 2
fi

patterns=(
	"note on/off|90 3C 7F 80 3C 00"
	"running status|90 3C 7F 3E 60 40 00|90 3C 7F 90 3E 60 90 40 00"
	"CC and program|B0 07 64 C0 05"
	"pitch bend|E0 00 40 E0 7F 7F"
	"real-time inside|90 3C FA 7F FC|90 3C 7F FA FC"
	"SysEx|F0 7E 7F 06 01 F7"
	"data byte 0A|B0 0A 0A"
	"all channels|90 40 40 91 40 40 92 40 40 93 40 40 94 40 40 95 40 40 96 40 40 97 40 40 98 40 40 99 40 40 9A 40 40 9B 40 40 9C 40 40 9D 40 40 9E 40 40 9F 40 40"
)

failed=0
for entry in "${patterns[@]}"; do
	IFS='|' read -r name sent expected <<< "$entry"
	expected="${expected:-$sent}"

	# amidi opens the input before sending, so the echo is not missed;
	# -t 1 stops listening after one second of silence
	got=$(amidi -p "$port" -S "$sent" -d -t 1 2>/dev/null | tr -s ' \n' ' ' | sed 's/^ //; s/ $//')

	if [ "$got" == "$expected" ]; then
		printf 'ok    %s\n' "$name"
	else
		printf 'FAIL  %s\n      sent:     %s\n      expected: %s\n      got:      %s\n' \
			"$name" "$sent" "$expected" "${got:-(nothing)}"
		failed=$((failed + 1))
	fi
done

echo "$failed of ${#patterns[@]} failed"
[ "$failed" -eq 0 ]
