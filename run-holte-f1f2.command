#!/bin/bash
# ---------------------------------------------------------------------------
# Holte CP/M 3.0 -- STANDARD boot EPROM, the original f1/f2 hard disks.
#
# This is the pre-OMTI arrangement, reconstructed from the old
# configs/GIIIsHolte-HD21.t8c: the standard Genie IIIs boot EPROM
# (g3s_8501004_bootrom_2732.bin, 2732/4 KB), booting from a FLOPPY, with the
# 21.4 MB drives attached as hard disks.
#
#   disk0  g3s-holte-2wd.dmk  boot floppy  (the machine comes up from here)
#   hard0  g3s-hard21-f1.hdv  drive C:
#   hard1  g3s-hard21-f2.hdv  drive D:
#
# The BIOS that defines TWO Winchesters lives on the boot floppy, not in the
# EPROM. g3s-holte-2wd.dmk ("2 Winchester drives") and g3s-holte-cd.dmk
# ("C and D") both carry it; g3s-holte-21.dmk carries the single-hard-disk
# BIOS, and booting that one leaves D: undefined -- attaching a second image
# then just yields "CP/M Error On D: Invalid Drive".
#
# This matches the old configs: GenieIIIs-2HD-Feb23.t8c paired hard0+hard1
# with g3s-holte-2wd.dmk, and GenieIIIs-2-21MB_HD.t8c paired them with
# g3s-holte-cd.dmk -- all on this same standard EPROM. Only
# GIIIsHolte-HD21.t8c, which booted g3s-holte-21.dmk, used a single disk.
#
# Usage:
#   ./run-holte-f1f2.command            # 2wd BIOS, f1=C: f2=D:
#   ./run-holte-f1f2.command cd         # same, booting g3s-holte-cd.dmk
#   ./run-holte-f1f2.command 8k         # 8k variant, g3s-holte-2wd-8k.dmk
#
# nohdboot is deliberate: with the standard EPROM the machine has no
# hard-disk boot path, so it boots the floppy and the CP/M on it then
# addresses the Winchester. That is the opposite of run-holte-omti.command,
# where Arnulf Sopp's EPROM boots the hard disk directly with no floppy.
# EPROM, controller and disk are a matched set -- mixing them means the disk
# is simply not found.
#
# The .hdv files used here are WORKING COPIES under HDV/ (gitignored). The
# originals in "G3S disks and HD/GenieIIIs-local-only-HDV/" are never
# attached, so nothing the emulator writes can reach them. Refresh a working
# copy by re-copying the original over it.
#
# Requires the ./sdl2trs symlink -> sdltrs-MultiHDC/build/sdl2trs, the same
# one run-holte-omti.command uses.
# ---------------------------------------------------------------------------
set -e
cd "$(dirname "$0")"
REPO="$(pwd)"

BIN="$REPO/sdl2trs"
ROM="$REPO/rom/g3s_8501004_bootrom_2732.bin"
# Which two-drive BIOS to boot. All three define C: and D:.
case "$(echo "${1:-2wd}" | tr '[:upper:]' '[:lower:]')" in
  ""|2wd)  FLOPPY="$REPO/DMK/g3s-holte-2wd.dmk" ;;
  cd)      FLOPPY="$REPO/DMK/g3s-holte-cd.dmk" ;;
  8k)      FLOPPY="$REPO/DMK/g3s-holte-2wd-8k.dmk" ;;
  *) echo "unknown boot floppy: $1 (expected 2wd, cd or 8k)"; exit 1 ;;
esac

HD0="$REPO/HDV/g3s-hard21-f1-work.hdv"
HD1="$REPO/HDV/g3s-hard21-f2-work.hdv"

die() {
  echo
  echo "$1"
  [ -t 0 ] && read -n 1 -s -r -p "Press any key to close..."
  exit 1
}

[ -x "$BIN" ] || die "sdl2trs not found at $BIN
Create the symlink:  ln -s /path/to/sdltrs-MultiHDC/build/sdl2trs \"$BIN\""
[ -f "$ROM" ]    || die "Standard boot EPROM not found: $ROM"
[ -f "$FLOPPY" ] || die "Boot floppy not found: $FLOPPY"
for h in "$HD0" "$HD1"; do
  [ -f "$h" ] || die "Hard-disk image not found: $h
These are gitignored working copies. Recreate them with:
  cp \"<collection>/g3s-hard21-f1.hdv\" \"$HD0\"
  cp \"<collection>/g3s-hard21-f2.hdv\" \"$HD1\""
done

CFG="$REPO/run-holte-f1f2.t8c"
cat > "$CFG" <<EOF
model=1
romfile1=$ROM
nohdboot
fdc
sound
lowercase
scale=2
foreground=0xff00
background=0x0
EOF

echo "Holte CP/M 3.0 -- standard EPROM, floppy boot, f1 and f2 as C: and D:"
echo "  rom   : $ROM"
echo "  disk0 : $FLOPPY   (boot -- this is the BIOS that defines C: and D:)"
echo "  hard0 : $HD0   -> C:"
echo "  hard1 : $HD1   -> D:"
echo
echo "Files are spread across CP/M user areas and DIR only lists the current"
echo "one. Use  USER 9  then  DIR  for the C sources (BIOS3.C, WINDOW.C and"
echo "the .H headers); USER 1 holds the bulk of the toolchain."
echo
echo "Alt-D / Alt-F: floppy management   Alt-H: hard-disk management"
echo

exec "$BIN" "$CFG" \
  -disk0 "$FLOPPY" -disk1 "" -disk2 "" -disk3 "" \
  -disk4 "" -disk5 "" -disk6 "" -disk7 "" \
  -hard0 "$HD0" -hard1 "$HD1" -hard2 "" -hard3 "" \
  -nofullscreen
