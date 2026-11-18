#!/bin/sh
# Regenerates clangd-friendly copies of the libnabu headers.
# Re-run whenever libnabu's gen/include changes.  Usage: ./generate.sh [/path/to/libnabu/gen/include]
#
# clangd can't parse SDCC's `__sfr __at 0xNN NAME;`, so we emit patched header copies.
# libnabu headers are declaration-only (no #include of .c implementations), so no stub .c files.
set -e
DST=$(cd "$(dirname "$0")" && pwd)
SRC=${1:-$DST/../../libnabu/gen/include}
# drop previously generated files (including stale stub .c from the old NABU-LIB layout)
find "$DST" -maxdepth 1 \( -name '*.h' -o -name '*.c' \) -delete
for p in "$SRC"/*.h; do
  sed -E 's/^(volatile[[:space:]]+)?__sfr[[:space:]]+__at[[:space:]]+0x[0-9A-Fa-f]+[[:space:]]+([A-Za-z_0-9]+);/volatile unsigned char \2;/' \
    "$p" > "$DST/$(basename "$p")"
done
echo "generated stubs in $DST from $SRC"
