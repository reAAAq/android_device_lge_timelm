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
# system_a ends within the ninth block group. Keep its inode bitmap full.
case "$4:$5" in
    system:1192992768) groups=9 ;;
    *)
        if [ "$5" -lt 134217728 ] || [ "$(($5 % 134217728))" -ne 0 ]; then
            echo 'Unsupported ext4 geometry' >&2
            exit 2
        fi
        groups=$(($5 / 134217728)) ;;
esac
sparse=-s
if [ "${TIMELM_RAW_EXT4:-0}" = 1 ]; then sparse=; fi
exec make_ext4fs $sparse -b 4096 -l "$5" -i "$((groups * 32768))" -a "$4" "$2" "$1"
