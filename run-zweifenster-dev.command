#!/bin/bash
# ---------------------------------------------------------------------------
# Zweifenster development boot -- same Sopp HD-boot EPROM / OMTI controller
# as run-holte-omti.command, but against a disposable DEV copy of the ST-225
# image instead of the golden one, so test builds can be written to C:0
# freely without ever touching g3s-holte-omti-st225.hdv or WORKING.hdv.
#
# Double-click in Finder, or run from a terminal.
#
# Refresh the dev copy from the golden image at any time with:
#   cp HDV/g3s-holte-omti-st225.hdv HDV/g3s-holte-omti-st225-dev.hdv
#
# Requires the ./sdl2trs symlink -> sdltrs-MultiHDC/build/sdl2trs (gitignored,
# machine-local). Create it on a fresh clone with:
#   ln -s /path/to/sdltrs-MultiHDC/build/sdl2trs sdl2trs
# ---------------------------------------------------------------------------
set -e
cd "$(dirname "$0")"
REPO="$(pwd)"

BIN="$REPO/sdl2trs"
ROM="$REPO/rom/g3s_hd-omti_bootrom_2764.bin"
HDV="$REPO/HDV/g3s-holte-omti-st225-dev.hdv"

die() {
  echo
  echo "$1"
  [ -t 0 ] && read -n 1 -s -r -p "Press any key to close..."
  exit 1
}

[ -x "$BIN" ] || die "sdl2trs not found at $BIN
Create the symlink:  ln -s /path/to/sdltrs-MultiHDC/build/sdl2trs \"$BIN\""
[ -f "$ROM" ] || die "Boot EPROM not found: $ROM"
[ -f "$HDV" ] || die "Dev hard-disk image not found: $HDV
It is gitignored; create it with:
  cp HDV/g3s-holte-omti-st225.hdv HDV/g3s-holte-omti-st225-dev.hdv"

# Write a session .t8c so ~/.sdltrs.t8c is never read and nothing stale leaks in.
CFG="$REPO/run-zweifenster-dev.t8c"
cat > "$CFG" <<EOF
model=1
romfile1=$ROM
hard0=$HDV
hard1=
hard2=
hard3=
disk0=
disk1=
disk2=
disk3=
nohdboot
fdc
sound
lowercase
scale=2
foreground=0x4dffa0
background=0x061109
EOF

echo "Zweifenster DEV boot -- Sopp HD-boot EPROM, OMTI controller"
echo "  disk: $HDV  (disposable dev copy -- not the golden image)"
echo "  rom : $ROM"
echo
echo "Boots straight to C>. Test builds get written to C:0 by the deploy"
echo "step; run them by typing their bare name, e.g.  M1"
echo

exec "$BIN" "$CFG"
