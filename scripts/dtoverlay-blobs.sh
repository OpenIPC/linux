#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# Usage: dtoverlay-blobs.sh DTC "CPP ..." OUTPUT [overlay.dtso | board.dts ...]
set -e

dtc=$1
cpp=$2
out=$3
shift 3
tmp=$out.tmp

seen=" "
for f in "$@"; do
	name=$(basename "$f")
	name=${name%.dts*}
	case $seen in
	*" $name "*)
		echo "dtoverlay: $f: another overlay or tree is already named $name" >&2
		exit 1
		;;
	esac
	seen="$seen$name "
	case $name in
	*[!A-Za-z0-9._-]*|'')
		echo "dtoverlay: $f: an overlay name may only use A-Z a-z 0-9 . _ -" >&2
		exit 1
		;;
	esac
done

{
	echo '#include <linux/init.h>'
	echo '#include <linux/compiler.h>'
	echo '#include "dtoverlay.h"'
	n=0
	for f in "$@"; do
		$cpp -o "$tmp.dts" "$f"
		dir=$(dirname "$f")
		$dtc -@ -i "$dir" -i "$dir/.." -I dts -O dtb -o "$tmp.dtbo" "$tmp.dts"
		echo "static const unsigned char dtoverlay_blob$n[] __initconst __aligned(8) = {"
		od -An -v -tx1 "$tmp.dtbo" | sed -e 's/ *\([0-9a-f][0-9a-f]\)/0x\1,/g'
		echo "};"
		n=$((n + 1))
	done
	echo "const struct dtoverlay_blob dtoverlay_blobs[] __initconst = {"
	n=0
	for f in "$@"; do
		name=$(basename "$f")
		full=1
		case $f in *.dtso) full=0 ;; esac
		echo "	{ \"${name%.dts*}\", dtoverlay_blob$n, sizeof(dtoverlay_blob$n), $full },"
		n=$((n + 1))
	done
	echo "	{ NULL, NULL, 0, 0 }"
	echo "};"
} > "$tmp.c"

rm -f "$tmp.dts" "$tmp.dtbo"
mv "$tmp.c" "$out"
