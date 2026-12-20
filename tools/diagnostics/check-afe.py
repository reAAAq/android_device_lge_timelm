#!/usr/bin/env python3
"""Compare staged AFE inputs with the vendor database lookup tables."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile

def require(test, message):
    if not test:
        raise ValueError(message)

def fields(data, offset, count=1):
    return struct.unpack_from("<" + "I" * count, data, offset)

def chunks(path, kind):
    blob = path.read_bytes()
    require(blob[:8] == b"QCMSNDDB" and blob[16:20] == kind, "database type")
    require(fields(blob, 24, 2) == (len(blob) - 32,) * 2, "compressed or truncated")
    offset, sections = 32, {}
    while offset < len(blob):
        key, size = struct.unpack_from("<8sI", blob, offset)
        offset += 12
        require(offset + size <= len(blob) and key not in sections, "bad section")
        sections[key] = blob[offset:offset + size]
        offset += size
    return sections

def lookup(table, key):
    width = len(key) + 1
    require(len(table) == 4 + 4 * width * fields(table, 0)[0], "bad lookup count")
    matches = [row[-1] for row in struct.iter_unpack("<" + "I" * width, table[4:])
               if row[:-1] == key]
    require(len(matches) == 1, "ambiguous lookup")
    return matches[0]

def item(db, offset):
    pool = db[b"DATAPOOL"]
    size, = fields(pool, offset)
    offset += 4
    require(offset + size <= len(pool), "bad pool offset")
    return pool[offset:offset + size]

def global_table(db):
    table = item(db, lookup(db[b"GPROPLUT"], (0x132ac,)))
    count, = fields(table, 0)
    cursor, tfa = 4, []
    for _ in range(count):
        version, topology, _, modules = fields(table, cursor, 4)
        require(version == 2, "topology layout")
        if topology == 0x1000b900:
            tfa.append(fields(table, cursor + 16)[0])
        cursor += 16 + 8 * modules
    require(cursor == len(table) and tfa == [0x1000b910], "missing TFA RX")
    return table

def speaker_params(db):
    table = db[b"AFEILUT0"]
    require(len(table) == 4 + 16 * fields(table, 0)[0], "bad AFE index")
    rows = [r for r in struct.iter_unpack("<4I", table[4:]) if r[:2] == (15, 48000)]
    require(len(rows) == 1, "missing speaker")
    _, _, ci, oi = rows[0]
    defs, offsets = db[b"AFEICDFT"], db[b"AFEICDOT"]
    require(fields(defs, ci) == fields(offsets, oi) == (4,), "bad parameter count")
    output = bytearray()
    for n in range(4):
        module, instance, param = fields(defs, ci + 4 + 12 * n, 3)
        require(module == 0x1000b910 and instance == 0, "unexpected module")
        data = item(db, fields(offsets, oi + 4 + 4 * n)[0])
        require(len(data) == 4, "unexpected size")
        output.extend(struct.pack("<IIHH", module, param, len(data), 0) + data)
    return output

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("acdbdata", type=Path)
    directory = parser.parse_args().acdbdata.resolve()
    expected = {
        "topologies": global_table(chunks(directory / "Global_cal.acdb", b"GCDB")),
        "speaker": speaker_params(chunks(directory / "Speaker_cal.acdb", b"AVDB")),
    }
    source = Path(__file__).resolve().parents[2] / "services/audio-dsp"
    script = source.read_text()
    start = script.index("    sha256sum -c -")
    end = script.index("    for node in ion", start)
    stage = script[start:end].replace("dst=/dev/snd/afe", 'dst="$1/afe"')
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["sh", "-ec", stage, "stage", tmp], cwd=directory, check=True)
        for name, data in expected.items():
            actual = (Path(tmp) / "afe" / name).read_bytes()
            require(data == actual, name + " contents")
            print("PASS", name, len(data), "bytes", hashlib.sha256(data).hexdigest())

if __name__ == "__main__":
    main()
