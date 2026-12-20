#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Generate a framed H.264 stream and an independent software reference."""
import argparse
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import zlib

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('output', type=Path)
parser.add_argument('--ffmpeg', default='ffmpeg')
parser.add_argument('--full-hd', action='store_true')
args = parser.parse_args()
width, height = (1920, 1080) if args.full_hd else (1280, 720)
count = 120
common = [args.ffmpeg, '-loglevel', 'error', '-nostdin']
with tempfile.TemporaryDirectory() as temp:
    raw = Path(temp) / 'clip.264'
    subprocess.run(common + [
        '-f', 'lavfi', '-i', f'testsrc2=size={width}x{height}:rate=30',
        '-frames:v', str(count), '-vcodec', 'libx264', '-profile:v', 'baseline',
        '-preset', 'veryfast', '-crf', '21', '-pix_fmt', 'yuv420p',
        '-x264-params', 'aud=1:repeat-headers=1:scenecut=0:keyint=30:bframes=0',
        '-f', 'h264', str(raw)], check=True)
    bits = raw.read_bytes()
    starts = [m.start() for m in re.finditer(b'\\x00\\x00\\x00\\x01\\x09', bits)]
    if len(starts) != count or starts[0] != 0:
        raise SystemExit('Invalid H.264 access unit delimiters')
    clip = bytearray(struct.pack('<4sIII', b'V60Y', width, height, count))
    with subprocess.Popen(common + [
            '-hwaccel', 'none', '-i', str(raw), '-f', 'rawvideo',
            '-pix_fmt', 'nv12', '-'], stdout=subprocess.PIPE) as ff:
        for start, end in zip(starts, starts[1:] + [len(bits)]):
            y = ff.stdout.read(width * height)
            uv = ff.stdout.read(width * height // 2)
            if len(y) != width * height or len(uv) != width * height // 2:
                raise SystemExit('Truncated software reference')
            clip += struct.pack('<III', end - start, zlib.crc32(y), zlib.crc32(uv))
            clip += bits[start:end]
        if ff.stdout.read(1) or ff.wait():
            raise SystemExit('Software decode failed')
    args.output.write_bytes(clip)
    print('H.264 access units', count, 'bytes', len(clip))
