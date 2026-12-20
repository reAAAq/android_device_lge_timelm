#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Select MIUI additions without replacing CM's Android classes."""
import os
import shutil
import subprocess
from pathlib import Path
from zipfile import ZipFile
from headers import write_jar

work = Path(os.environ['WORK'])
src = work / 'patchrom'
lab = work / 'lab'
output = work / 'overlay/vendor/timelm-miui'
output.mkdir(parents=True, exist_ok=True)
lab.mkdir(exist_ok=True)
extra = lab / 'extra'
if extra.exists():
    shutil.rmtree(extra)


def java(tool, *args):
    subprocess.run(['bwrap', '--unshare-all', '--die-with-parent',
                    '--ro-bind', os.environ['ROOTFS'], '/', '--dev', '/dev',
                    '--proc', '/proc', '--tmpfs', '/tmp', '--ro-bind', src, '/mnt',
                    '--bind', lab, '/tmp/lab', '--chdir', '/tmp/lab', '--clearenv',
                    '/usr/lib/jvm/java-6-openjdk-amd64/bin/java', '-Xmx1g',
                    '-jar', '/mnt/tools/' + tool + '.jar', *args], check=True)


files = {}
for name, expected in [('framework', 396), ('android.policy', 322), ('services', 15)]:
    base = src / 'android/google-framework' / (name + '.jar.out') / 'smali'
    donor = lab / name
    if donor.exists():
        shutil.rmtree(donor)
    java('baksmali', '-o', name, '/mnt/miui/system/framework/' + name + '.jar')
    before = len(files)
    for path in sorted(donor.rglob('*.smali')):
        rel = path.relative_to(donor)
        key = str(rel.with_suffix(''))
        outer = key.partition('$')[0]
        if (base / (outer + '.smali')).exists():
            continue
        if outer == 'com/android/internal/telephony/cat/BIPClientParams':
            continue  # CM9 also defines this type.
        if key in files:
            raise ValueError(key)
        target = extra / rel
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, target)
        files[key] = target
    if len(files) - before != expected:
        raise ValueError((name, len(files) - before))
    print(name, expected, flush=True)

# The desktop owns its private gadget backups. A system-UID shelld cannot
# create files there. Keep the public signature and the Binder path for all
# other destinations. FileUtils runs here under the requesting app's UID.
shell = files['miui/os/Shell']
text = shell.read_text()
method = '.method public static copy(Ljava/lang/String;Ljava/lang/String;)Z'
start = text.index(method)
end = text.index('.end method', start)
body = text[start:end]
call = '    invoke-static {p0, p1}, Lmiui/os/Shell;->nativeCopy'
if body.count(call) != 1 or body.count('.registers 3') != 1:
    raise ValueError('unexpected Shell.copy implementation')
local = """    if-eqz p1, :remote
    const-string v0, "/data/data/com.miui.home/app_"
    invoke-virtual {p1, v0}, Ljava/lang/String;->startsWith(Ljava/lang/String;)Z
    move-result v0
    if-eqz v0, :remote
    new-instance v0, Ljava/io/File;
    invoke-direct {v0, p0}, Ljava/io/File;-><init>(Ljava/lang/String;)V
    new-instance v1, Ljava/io/File;
    invoke-direct {v1, p1}, Ljava/io/File;-><init>(Ljava/lang/String;)V
    invoke-static {v0, v1}, Landroid/os/FileUtils;->copyFile(Ljava/io/File;Ljava/io/File;)Z
    move-result v0
    return v0

    :remote
"""
body = body.replace('.registers 3', '.registers 4').replace(call, local + call)
shell.write_text(text[:start] + body + text[end:])

write_jar(files, output / 'headers.jar')
java('smali', '-o', 'classes.dex', 'extra')
with ZipFile(output / 'timelm-miui.jar', 'w') as runtime:
    runtime.write(lab / 'classes.dex', 'classes.dex')
