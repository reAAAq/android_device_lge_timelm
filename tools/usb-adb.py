#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Bridge a host adb to a single CM7 transport over key-only USB NCM."""
import argparse
from pathlib import Path
import socket
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--key", type=Path, required=True)
parser.add_argument("--known-hosts", type=Path, required=True)
parser.add_argument("--port", type=int, default=15557)
args = parser.parse_args()
ssh = [
    "ssh", "-T", "-F", "/dev/null", "-i", str(args.key.resolve(strict=True)),
    "-o", "UserKnownHostsFile=" + str(args.known_hosts.resolve(strict=True)),
    "-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=yes",
    "-o", "IdentitiesOnly=yes", "-o", "ConnectTimeout=5",
    "-o", "ServerAliveInterval=5", "-o", "ServerAliveCountMax=2",
    "-b", "192.168.79.1", "-p", "2222", "root@192.168.79.2",
    "/bin/sh /system/bin/timelm-adb-session",
]
with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
    listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    listener.bind(("127.0.0.1", args.port))
    listener.listen(1)
    listener.settimeout(20)
    print("adb connect 127.0.0.1:%d" % listener.getsockname()[1], flush=True)
    client, _ = listener.accept()
with client:
    raise SystemExit(subprocess.call(ssh, stdin=client, stdout=client))
