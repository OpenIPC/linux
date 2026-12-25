#!/bin/sh
# SPDX-License-Identifier: GPL-2.0
# Usage: dtoverlay-init.sh OBJCOPY OBJDUMP INPUT OUTPUT
set -e

objcopy=$1
objdump=$2
in=$3
out=$4

args=
for s in $($objdump -h "$in" | awk '$1 ~ /^[0-9]+$/ { print $2 }'); do
	case $s in
	.text|.text.*)		to=.init.text ;;
	.rodata|.rodata.*)	to=.init${s} ;;
	.data|.data.*|.bss)	to=.init.data ;;
	.ARM.exidx)		to=.ARM.exidx.init.text ;;
	.ARM.extab)		to=.ARM.extab.init.text ;;
	*)			continue ;;
	esac
	args="$args --rename-section $s=$to"
done

$objcopy $args "$in" "$out"
