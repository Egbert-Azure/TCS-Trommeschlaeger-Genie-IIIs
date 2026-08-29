#!/bin/bash
# ---------------------------------------------------------------------------
# Holte CP/M 3.0 -- Sopp HD-boot EPROM, OMTI controller, boots off the hard disk.
#
# Double-click in Finder, or run from a terminal.
#
# Boot EPROM, controller and .hdv are a matched set: the Sopp HD-boot EPROM
# (g3s_hd-omti_bootrom_2764.bin) talks to the OMTI controller, and the OMTI
# controller is what the Holte system on this .hdv expects. Swap any one of
# them and the disk is simply not found -- see sdltrs-MultiHDC's
# run-multihdc.command, which this mirrors.
#
# nohdboot is correct and deliberate: the machine boots from the hard disk
# via the EPROM, not via sdltrs's own hdboot flag. Setting hdboot breaks it.
#
# C: and D: are two partitions of the one image (cyl 2 and cyl 307).
# No floppy is needed; the system boots straight off the hard disk.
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
HDV="$REPO/HDV/g3s-holte-omti-st225.hdv"

die() {
  echo
  echo "$1"
  [ -t 0 ] && read -n 1 -s -r -p "Press any key to close..."
  exit 1
}

[ -x "$BIN" ] || die "sdl2trs not found at $BIN
Create the symlink:  ln -s /path/to/sdltrs-MultiHDC/build/sdl2trs \"$BIN\""
[ -f "$ROM" ] || die "Boot EPROM not found: $ROM"
[ -f "$HDV" ] || die "Hard-disk image not found: $HDV
It is gitignored; copy it from sdltrs-MultiHDC/HDV/g3s-omti-WORKING.hdv"

# Write a session .t8c so ~/.sdltrs.t8c is never read and nothing stale leaks in.
CFG="$REPO/run-holte-omti.t8c"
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
foreground=0xff00
background=0x0
EOF

echo "Holte CP/M 3.0 -- Sopp HD-boot EPROM, OMTI controller"
echo "  disk: $HDV"
echo "  rom : $ROM"
echo
echo "Boots straight off the hard disk: GENIE IIIs banner, CP/M V3.0 loader,"
echo "RESBIOS3/BNKBIOS3/RESBDOS3/BNKBDOS3, 60K TPA, then C>."
echo

exec "$BIN" -config "$CFG"
