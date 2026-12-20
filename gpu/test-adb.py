#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Test a local E10 archive over the engineering USB adb connection."""
import argparse
import hashlib
from pathlib import Path
import re
import subprocess
import sys


def shell(cmd):
    return subprocess.check_output(["adb", "shell", cmd], text=True).strip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--rounds", type=int, default=1)
    parser.add_argument("--strace", type=Path, help="Optional arm64 strace for KGSL ioctls")
    parser.add_argument("--bridge", action="store_true", help="Run the CM7 ARM32 bridge tests")
    parser.add_argument("--power", type=Path, help="Save power telemetry to a new directory after --bridge")
    args = parser.parse_args()
    if args.power and (not args.bridge or args.power.exists()):
        parser.error("--power requires --bridge and a new output directory")
    if args.strace and args.bridge:
        parser.error("--strace traces the standalone ARM64 probes only")
    if not 1 <= args.rounds <= 100:
        parser.error("choose 1 to 100 rounds")
    if shell("getprop ro.product.device") != "timelm" or shell("getprop ro.build.version.release") != "2.3.7":
        sys.exit("Expected the timelm Gingerbread engineering image")
    digest = hashlib.sha256(args.archive.read_bytes()).hexdigest()
    tmp = shell("umask 077; /bin/mktemp -d /data/local/tmp/timelm-e10.XXXXXX")
    if not re.fullmatch(r"/data/local/tmp/timelm-e10\.[a-zA-Z0-9]{6}", tmp):
        sys.exit(f"Bad temporary path: {tmp!r}")
    try:
        subprocess.run(["adb", "push", args.archive, tmp + "/test.tgz"], check=True)
        if shell(f"cd {tmp} && /bin/sha256sum test.tgz") != digest + "  test.tgz":
            sys.exit("Archive checksum mismatch")
        print("Archive SHA256", digest, flush=True)
        runner = "check-bridge" if args.bridge else "check"
        log = shell(f"cd {tmp} && /bin/tar xzf test.tgz && /bin/sh ./{runner} {args.rounds}")
        print(log, flush=True)
        # Gingerbread adb shell may return success even when the child failed.
        stage = "E10.4 ARM32 through KGSL" if args.bridge else "E10.1-E10.3"
        if not log.endswith(f"PASS {stage} rounds={args.rounds}"):
            sys.exit("Missing completion marker")
        if args.power:
            args.power.mkdir(parents=True)
            print("Keep the display off for the power sequence", flush=True)
            marker = shell(f"cd {tmp} && /bin/sh ./measure >measure.log 2>&1 && tail -1 measure.log")
            for name in ("power.csv", "measure.log", "power-daemon.log"):
                subprocess.run(["adb", "pull", tmp + "/" + name, args.power], check=True)
            if marker != "PASS power sequence":
                sys.exit("Incomplete sampling, check measure.log")
            subprocess.run([sys.executable, Path(__file__).parent / "bridge/power.py",
                            args.power / "power.csv"], check=True)
        if args.strace:
            subprocess.run(["adb", "push", args.strace, tmp + "/strace"], check=True)
            for test in ("triangle", "es1", "es2"):
                trace = shell(f"cd {tmp} && /bin/timeout 30 ./ld-linux-aarch64.so.1 "
                              "--library-path . ./strace -f -qq -e trace=ioctl -y "
                              f"-o trace /bin/sh ./run {test} && cat trace && echo traced")
                # IOCTL_KGSL_GPU_COMMAND in the SM8250 arm64 msm_kgsl.h UAPI.
                submits = re.findall(r"/dev/kgsl-3d0>.*0x9, 0x4a, 0x40\).* = 0$", trace, re.M)
                if not trace.endswith("traced") or not submits or "PASS E10." not in trace:
                    sys.exit(f"{test}: no successful KGSL submission or missing test result")
                print(f"{test}: {len(submits)} successful KGSL GPU_COMMAND calls")
    finally:
        shell(f"rm -rf {tmp}")


if __name__ == "__main__":
    main()
