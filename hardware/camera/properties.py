# SPDX-License-Identifier: Apache-2.0
"""Generate the private Bionic property area for the stock arm64 runtime."""
import struct
from pathlib import Path

PROPERTIES = {
    "ro.board.platform": "kona",
    "ro.hardware": "qcom",
    "ro.product.board": "kona",
    "ro.product.device": "timelm",
    "ro.soc.manufacturer": "QTI",
    "ro.hardware.egl": "adreno",
    "ro.build.version.sdk": "36",
    "ro.vendor.build.version.sdk": "36",
    "ro.product.cpu.abi": "arm64-v8a",
    "ro.arch": "arm64",
    "ro.build.version.codename": "REL",
}

# Offsets are relative to the area payload, after its 128-byte header.
# Reserve the first 128 bytes for the root and the long-property error.
data = bytearray(128)
node = struct.Struct("<5I")  # name length, property, left, right, children
word = struct.Struct("<I")


def allocate(blob):
    offset = len(data)
    data.extend(blob)
    data.extend(bytes(-len(data) % 4))
    return offset


def child(parent, part):
    link = parent + 16
    while True:
        offset, = word.unpack_from(data, link)
        if not offset:
            offset = allocate(node.pack(len(part), 0, 0, 0, 0) + part + b"\0")
            word.pack_into(data, link, offset)
            return offset
        size, = word.unpack_from(data, offset)
        start = offset + node.size
        name = data[start:start + size]
        if name == part:
            return offset
        # Bionic sorts siblings by byte length, then lexicographically.
        link = offset + (8 if (len(part), part) < (size, name) else 12)


for key, value in PROPERTIES.items():
    parent = 0
    for part in key.encode().split(b"."):
        parent = child(parent, part)
    encoded = value.encode()
    if len(encoded) >= 92:
        raise ValueError("property too long: " + key)
    info = struct.pack("<I92s", len(encoded) << 24, encoded)
    offset = allocate(info + key.encode() + b"\0")
    word.pack_into(data, parent + 4, offset)

header = struct.pack("<4I", len(data), 1, 0x504F5250, 0xFC6ED0AB)
area = header + bytes(112) + data
if len(area) > 131072:
    raise ValueError("property area overflow")
Path("props.bin").write_bytes(area.ljust(131072, b"\0"))
