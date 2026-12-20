#!/usr/bin/env python3
"""Replay SMB5 online paths through CM7's native battery reader on Linux."""
from pathlib import Path
import argparse
import subprocess
import tempfile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('cm7', type=Path, help='Gingerbread source tree')
root = parser.parse_args().cm7
jni = (root / 'frameworks/base/services/jni/com_android_server_BatteryService.cpp').read_text()
nodes = (Path(__file__).resolve().parents[1] / 'rootdir/timelm_nodes.c').read_text()

def section(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]

# Use a temporary file link as the bind mount and capture JNI boolean writes.
# The actual V60 trial separately checks the mount and Android service.
src = r'''
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define POWER_SUPPLY_PATH "supplies"
#define LOGE(...) ((void)0)
#define PROPERTY_VALUE_MAX 92
#define MS_BIND 4096
static int mount(const char *from, const char *to, const char *, int op, void *) {
    if (op != MS_BIND || strncmp(to, "supplies/", 9)) abort();
    if (unlink(to)) return -1;
    return link(from, to);
}
static int property_get(const char *, char *, const char *) { return 0; }
typedef bool jboolean;
typedef int jfieldID;
typedef int jobject;
struct JNIEnv {
    bool fields[2];
    void SetBooleanField(jobject, jfieldID id, bool value) { fields[id] = value; }
};
'''
src += section(nodes, 'static void publish_charger(', 'static int binder_node(').replace(
    '/sys/class/power_supply/', 'supplies/').replace('/dev/.timelm-mains', 'label')
src += section(jni, 'struct PowerSupplyPaths', 'static jint getBatteryStatus')
src += section(jni, 'static int readFromFile(', 'static void setIntField(')
src += section(jni, 'int register_android_server_BatteryService(', '    if (!gPaths.acOnlinePath)')
src += r'''
    return 0;
}
static void put(const char *path, int bit) {
    FILE *f = fopen(path, "w");
    if (!f || fprintf(f, "%d\n", bit) < 0 || fclose(f)) abort();
}
int main(int argc, char **) {
    JNIEnv env = {};
    if (argc > 1) publish_charger();
    if (register_android_server_BatteryService(&env)) return 1;
    for (int state = 0; state < 3; ++state) {
        put("supplies/usb/online", state == 1);
        put("supplies/pc_port/online", state == 2);
        setBooleanField(&env, 0, gPaths.acOnlinePath, 0);
        setBooleanField(&env, 0, gPaths.usbOnlinePath, 1);
        printf("usb=%d pc_port=%d -> CM7 AC=%d USB=%d\n", state == 1, state == 2,
               env.fields[0], env.fields[1]);
        if (env.fields[0] != (argc > 1 && state == 1) || env.fields[1] != (state == 2))
            return 2;
    }
    return 0;
}
'''

with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp)
    for supply, label in [('usb', 'USB_PD'), ('pc_port', 'USB')]:
        directory = work / 'supplies' / supply
        directory.mkdir(parents=True)
        (directory / 'type').write_text(label + '\n')
        (directory / 'online').write_text('0\n')
    (work / 'test.cpp').write_text(src)
    subprocess.run(['g++', '-std=c++11', 'test.cpp', '-o', 'test'], cwd=work, check=True)
    for args in ([], ['mapped']):
        print('Replay', 'mapped' if args else 'original', flush=True)
        subprocess.run(['./test'] + args, cwd=work, check=True)
