#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Reconcile the pinned Android and vendor smali against a clean CM disassembly."""
from collections import Counter
from pathlib import Path
import re
import shutil
import sys


def normalized(text):
    # Registers and labels belong to a whole method. Ignore debug locations
    # and changes caused only by the string table growing past 65535 entries.
    return tuple(s.replace("const-string/jumbo ", "const-string ")
                 for s in map(str.strip, text.splitlines())
                 if s and not s.startswith(("#", ".line ", ".local ", ".end local ",
                                            ".restart local ", ".prologue")))


def members(text):
    found = {}
    for match in re.finditer(r"(?ms)^\.method [^\n]+\n.*?^\.end method$"
                             r"|^\.field [^\n]+(?:\n[ \t]+\.annotation .*?^\.end field)?$"
                             r"|^\.implements [^\n]+$", text):
        body = match.group()
        line = body.split("\n", 1)[0]
        key = (line.split()[0], line.split(" = ", 1)[0].split()[-1])
        if key in found:
            raise ValueError("Duplicate member " + str(key))
        found[key] = body
    return found


def merge(base, rom, local, path):
    a, b, c = map(members, (base, rom, local))
    additions = []
    for key, value in b.items():
        stock = a.get(key, "")
        current = c.get(key, "")
        if normalized(stock) == normalized(value) or normalized(current) == normalized(value):
            continue
        if key[0] == ".method" and " native " in current.partition("\n")[0]:
            continue
        if current:
            if normalized(stock) != normalized(current):
                print("vendor member", path, key[1])
            local = local.replace(current, value, 1)
        elif key[0] == ".method":
            additions.append(value)
        else:
            pos = local.find("\n.method ")
            if pos < 0:
                pos = len(local)
            local = local[:pos] + "\n" + value + "\n" + local[pos:]
        counts[key[0]] += 1
    for directive in (".class ", ".super "):
        def declaration(text):
            return next(x for x in text.splitlines() if x.startswith(directive))
        if declaration(base) != declaration(rom):
            local = local.replace(declaration(local), declaration(rom), 1)
    return local.rstrip() + "\n\n" + "\n\n".join(additions) + "\n"


def reconcile(jar, source, target):
    for file in (rom / jar / "smali").rglob("*.smali"):
        rel = file.relative_to(rom / jar)
        old = base / jar / rel
        dst = target / jar / rel
        if not old.exists():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(file, dst)
            counts["new"] += 1
            continue
        before = old.read_text()
        after = file.read_text()
        if before == after or normalized(before) == normalized(after):
            continue
        cm = source / jar / rel
        if not cm.is_file():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(file, dst)
            counts["restored"] += 1
            continue
        result = merge(before, after, cm.read_text(), rel)
        dst.write_text(result)
        counts["changed"] += 1


def settings_reader(clean, target):
    # OPPO's constructor predates CM's explicit SDK and onlyCore arguments.
    # Transplant exactly the operand setup, leaving OPPO resource loading intact.
    path = Path("services.jar.out/smali/com/android/server/pm/PackageManagerService.smali")
    start = "    move-result-object v3\n"
    prefix = "Lcom/android/server/pm/Settings;->readLPw(Ljava/util/List;"
    reference = (clean / path).read_text()
    end = reference.index(prefix + "IZ)Z") + len(prefix + "IZ)Z")
    args = reference[reference.rindex(start, 0, end):end]
    if "->mSdkVersion:I" not in args or "->mOnlyCore:Z" not in args:
        raise ValueError("CM package settings signature changed")
    rom = (target / path).read_text()
    end = rom.index(prefix + ")Z") + len(prefix + ")Z")
    before = rom[rom.rindex(start, 0, end):end]
    if "invoke-virtual {v2, v3}" not in before:
        raise ValueError("OPPO package settings call changed")
    (target / path).write_text(rom.replace(before, args, 1))


if __name__ == "__main__":
    upstream, stage = map(Path, sys.argv[1:])
    clean = stage / "pristine"
    counts = Counter()
    base = upstream / "smali/android"
    rom = upstream / "smali/color"
    target = stage / "smali"
    for folder in sorted(clean.glob("*.jar.out")):
        dst = target / folder.name
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(folder, dst)
        reconcile(folder.name, clean, target)
    settings_reader(clean, target)
    if not counts[".method"] or not counts["changed"]:
        raise SystemExit("No hooks applied")
    print("Framework reconciliation", dict(counts))
    gpu = target / "framework.jar.out/smali/android/view/GLES20Canvas.smali"
    if "debug.timelm.hwui" not in gpu.read_text():
        raise SystemExit("Lost timelm HWUI policy")
