#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CM7's make_ext4fs leaves padding bits clear in partial inode bitmaps.
# At a 4 KiB block size, each 128 MiB group contains 32768 blocks.
# Allocate 32768 inodes per group to fill each bitmap exactly.
set -eu
if [ "$#" != 5 ] || [ "$3" != ext4 ] || [ ! -d "$1" ]; then
    echo 'Usage: mkuserimg.sh SRC OUTPUT ext4 MOUNT_POINT SIZE_BYTES' >&2
    exit 2
fi
case "$4" in system|data) ;; *) echo "Unexpected image: $4" >&2; exit 2 ;; esac
case "$5" in ''|*[!0-9]*) echo 'Expected a byte count' >&2; exit 2 ;; esac
if [ "$5" -lt 134217728 ] || [ "$(($5 % 134217728))" -ne 0 ]; then
    echo 'Image size must be a positive multiple of 128 MiB' >&2
    exit 2
fi
exec make_ext4fs -s -b 4096 -l "$5" -i "$(($5 / 4096))" -a "$4" "$2" "$1"
