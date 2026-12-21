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


# CM10.1 changed the display, profiles, SELinux and input ABIs, and
# renumbered anonymous classes. Keep matching call sites and their closures
# together. All other vendor members still come from the three-way merge.
CM_METHODS = {
    "ActivityThread": {"getTopLevelResources"},
    "AudioService": {"<init>"},
    "PhoneWindowManager": {"<init>", "updateSystemUiVisibilityLw", "waitForKeyguard",
                           "interceptKeyBeforeDispatching", "interceptKeyBeforeQueueing"},
    "PackageManagerService": {"scanPackageLI", "deletePackageX"},
    "ServerThread": {"run"},
    "ActivityManagerService$2": {"handleMessage"},
    "ActivityManagerService$8$1": {"run"},
    "ConnectivityService$DefaultNetworkFactory": {"createTracker"},
    "PhoneProxy": {"<init>"},
    "PhoneWindowManager$20": {"run"},
    "ShutdownThread": {"shutdownInner"},
}


def reconcile_cm(clean, target):
    for folder in clean.glob("*.jar.out"):
        for cm in (folder / "smali").rglob("*.smali"):
            name = cm.stem
            if name not in CM_METHODS:
                continue
            dst = target / cm.relative_to(clean)
            text = dst.read_text()
            current = members(text)
            for key, body in members(cm.read_text()).items():
                if key[0] != ".method" or key[1].split("(")[0] not in CM_METHODS[name]:
                    continue
                if key not in current:
                    raise ValueError((cm, key))
                if name == "ServerThread":
                    body = service_hooks(body)
                text = text.replace(current[key], body, 1)
            dst.write_text(text)


def service_hooks(body):
    # CM wires additional battery and display dependencies into run().
    # The pinned CM disassembly keeps Context in v5 and WM in v152.
    anchor = "    invoke-virtual/range {v152 .. v152}, Lcom/android/server/wm/WindowManagerService;->displayReady()V"
    if body.count(anchor) != 1 or "v5, context:Landroid/content/Context;" not in body:
        raise ValueError("unexpected ServerThread register layout")
    lights = "Lcom/android/server/LightsService;"
    body = body.replace("new-instance v6, " + lights, "new-instance v6, Lcom/android/server/MiuiLightsService;")
    body = body.replace(lights + "-><init>", "Lcom/android/server/MiuiLightsService;-><init>")
    hook = """    const-string v7, "miui.usb.service"
    new-instance v9, Lcom/miui/server/MiuiUsbService;
    invoke-direct {v9, v5}, Lcom/miui/server/MiuiUsbService;-><init>(Landroid/content/Context;)V
    invoke-static {v7, v9}, Landroid/os/ServiceManager;->addService(Ljava/lang/String;Landroid/os/IBinder;)V
    const-string v7, "security"
    new-instance v9, Lcom/miui/server/SecurityManagerService;
    invoke-direct {v9, v5}, Lcom/miui/server/SecurityManagerService;-><init>(Landroid/content/Context;)V
    invoke-static {v7, v9}, Landroid/os/ServiceManager;->addService(Ljava/lang/String;Landroid/os/IBinder;)V"""
    return body.replace(anchor, anchor + "\n\n" + hook)


def miui_resources(target):
    # Keep CM's display-specific ResourcesKey but return the resource type
    # expected by MiCode's package-aware getTopLevelResources overload.
    path = target / "framework.jar.out/smali/android/app/ActivityThread.smali"
    text = path.read_text()
    for op in ("new-instance v12, ", "invoke-direct {v12, v7, v9, v8, v0}, "):
        base = op + "Landroid/content/res/Resources;"
        if text.count(base) != 1:
            raise ValueError("unexpected CM Resources constructor")
        text = text.replace(base, op + "Landroid/content/res/MiuiResources;")
    path.write_text(text)


def activity_power(clean, target):
    # The CM launch path dereferences mPm. Keep the vendor constructor's
    # additional fields and copy the original PowerManagerService lookup.
    path = Path("services.jar.out/smali/com/android/server/am/ActivityStack.smali")
    cm = (clean / path).read_text()
    field = "Lcom/android/server/am/ActivityStack;->mPm:Lcom/android/server/power/PowerManagerService;"
    end = cm.index("    iput-object v1, p0, " + field)
    lookup = cm[cm.rindex('    const-string v1, "power"', 0, end):cm.index("\n", end)]
    dst = target / path
    text = dst.read_text()
    begin = text.index(".method constructor <init>(")
    end = text.index(".end method", begin)
    where = text.rindex("    return-void", begin, end)
    if "iput-object v1, p0, " + field not in text[begin:end]:
        dst.write_text(text[:where] + lookup + "\n\n" + text[where:])


def lockscreen_abi(rom, target):
    # MIUI Settings and its framework use Android 4.2's static methods.
    # Keep the donor implementations intact and align CM's instance calls.
    root = target / "framework.jar.out/smali/com/android/internal/widget"
    lock = root / "LockPatternUtils.smali"
    current = lock.read_text()
    cm = members(current)
    vendor = members((rom / lock.relative_to(target)).read_text())
    for name in ("patternToHash", "patternToString", "stringToPattern"):
        key, = [k for k in vendor if k[0] == ".method" and k[1].startswith(name + "(")]
        if " static " not in vendor[key].splitlines()[0]:
            raise ValueError(key)
        current = current.replace(cm[key], vendor[key], 1)
    lock.write_text(current)
    cell = root / "LockPatternView$Cell.smali"
    text = cell.read_text()
    if " of(IIB)" not in text or " of(II)" in text:
        raise ValueError("unexpected cell factory")
    # AOSP and MIUI use the standard three-column grid.
    cell.write_text(text + """
.method public static of(II)Lcom/android/internal/widget/LockPatternView$Cell;
    .locals 1
    const/4 v0, 0x3
    invoke-static {p0, p1, v0}, Lcom/android/internal/widget/LockPatternView$Cell;->of(IIB)Lcom/android/internal/widget/LockPatternView$Cell;
    move-result-object v0
    return-object v0
.end method
""")
    calls = re.compile(r"invoke-(?:virtual|direct) \{[pv]\d+, ([pv]\d+)\}, "
                       r"(Lcom/android/internal/widget/LockPatternUtils;->(?:patternToHash|patternToString|stringToPattern)\()")
    for path in target.glob("*.jar.out/smali/**/*.smali"):
        body = path.read_text()
        if "LockPatternUtils;->" in body:
            fixed = calls.sub(r"invoke-static {\1}, \2", body)
            if body != fixed:
                path.write_text(fixed)


def lock_dispatch(target):
    # MIUI exposes some helpers to subclasses. Retained CM call sites
    # must use Dalvik virtual dispatch for those exact overloads.
    path = target / "framework.jar.out/smali/com/android/internal/widget/LockPatternUtils.smali"
    text = path.read_text()
    methods = members(text)
    def dispatch(m):
        method = methods[(".method", m[2])].splitlines()[0]
        if " private " in method or " constructor " in method:
            return m[0]
        if " static " in method:
            raise ValueError(method)
        return m[0].replace("invoke-direct", "invoke-virtual", 1)
    text = re.sub(r"invoke-direct(/range)? \{.*?\}, Lcom/android/internal/widget/LockPatternUtils;->(\S+)", dispatch, text)
    path.write_text(text)


def framework_resources(rom, clean, target):
    # Private android.R numbers drift between AOSP and CM, even on API 17.
    # Rewrite only methods inherited from the donor. A CM call site can
    # already use the same integer for an entirely different view.
    def symbols(root):
        path = root / "framework.jar.out/smali/com/android/internal"
        return {(f.stem, key): int(raw, 16)
                for f in path.glob("R$*.smali") if f.stem != "R$styleable"
                for key, raw in re.findall(r" (\w+):I = (0x1[0-9a-f]{6})\b", f.read_text())}
    stock, cm = symbols(rom), symbols(clean)
    mapped = {v: cm[k] for k, v in stock.items() if k in cm and v != cm[k]}
    if mapped.get(0x1020359) != 0x102035a:
        raise ValueError("unexpected action_bar_container resource")
    pattern = re.compile(r"(?m)(^\s*const(?:/jumbo)? [pv]\d+, )(0x1[0-9a-f]{6})\b")
    def swap(m):
        v = int(m[2], 16)
        return m[1] + hex(mapped.get(v, v))
    changed = 0
    for folder in clean.glob("*.jar.out"):
        for src in (rom / folder.name / "smali").rglob("*.smali"):
            dest = target / src.relative_to(rom)
            donor = src.read_text()
            if "0x10" not in donor and "0x11" not in donor:
                continue
            if not dest.is_file() or not pattern.search(donor):
                continue
            text = dest.read_text()
            cmfile = clean / src.relative_to(rom)
            baseline = members(cmfile.read_text()) if cmfile.is_file() else {}
            current = members(text)
            for k, code in members(donor).items():
                if k[0] != ".method" or not pattern.search(code):
                    continue
                if current.get(k) != code or baseline.get(k) == code:
                    continue
                updated = pattern.sub(swap, code)
                if updated != code:
                    text = text.replace(code, updated, 1)
                    changed += 1
            if text != dest.read_text():
                dest.write_text(text)
    print("Rebound Android resource IDs in", changed, "methods")


def policy_callbacks(clean, target):
    # The anonymous classes are numbered differently in CM. Rebind references
    # inside MIUI methods while keeping their surrounding policy decisions.
    path = Path("android.policy.jar.out/smali/com/android/internal/policy/impl")
    name = "PhoneWindowManager"
    dst = target / path / (name + ".smali")
    text = dst.read_text()
    methods = members(text)
    mapping = {
        "dismissKeyguardLw()V": {18: 23},
        "finishPostLayoutPolicyLw()I": {8: 11, 9: 12, 10: 13},
        "launchHomeFromHotKey()V": {5: 8},
        "systemReady()V": {19: 24},
    }
    for sig, numbers in mapping.items():
        original = methods[".method", sig]
        old_ids = set(map(int, re.findall(r"PhoneWindowManager\$(\d+);", original)))
        if old_ids != set(numbers):
            raise ValueError((sig, old_ids))
        updated = re.sub(r"PhoneWindowManager\$(\d+);",
                         lambda m: name + "$%d;" % numbers[int(m[1])], original)
        text = text.replace(original, updated, 1)
    # CM's constructor accepts a nullable device handler. The no-argument
    # MIUI entry point must initialize the same CM callbacks and receivers.
    original = methods[".method", "<init>()V"]
    text = text.replace(original, """.method public constructor <init>()V
    .locals 1
    const/4 v0, 0x0
    invoke-direct {p0, v0}, Lcom/android/internal/policy/impl/PhoneWindowManager;-><init>(Lcom/android/internal/os/IDeviceHandler;)V
    return-void
.end method""", 1)
    dst.write_text(text)
    for src in (clean / path).glob(name + "$[0-9]*.smali"):
        shutil.copyfile(src, dst.parent / src.name)


def keyguard_wake(target):
    # CM's waitForKeyguard uses its own ShowListener implementation. Keep
    # that callback, but notify the same MIUI mediator used on screen-off.
    base = target / "android.policy.jar.out/smali/com/android/internal/policy/impl"
    path = base / "PhoneWindowManager.smali"
    text = path.read_text()
    policy = members(text)
    sig = "waitForKeyguard(Landroid/view/WindowManagerPolicy$ScreenOnListener;)V"
    wake = policy[".method", sig]
    impl = "Lcom/android/internal/policy/impl/"
    cm = impl + "KeyguardViewMediator;"
    miui = impl + "MiuiKeyguardViewMediator;"
    field = "mKeyguardMediator:"
    notify = "onScreenTurnedOn(" + impl + "KeyguardViewManager$ShowListener;)V"
    # The vendor mediator is added later by PatchROM. Its method is
    # checked in customize_framework.sh before android.policy is assembled.
    if ((".field", field + miui) not in policy
            or field + miui not in policy[".method", "screenTurnedOff(I)V"]
            or wake.count(field + cm) != 3 or wake.count(cm + "->" + notify) != 2):
        raise ValueError("unexpected MIUI keyguard wake callback")
    updated = wake.replace(field + cm, field + miui)
    updated = updated.replace(cm + "->" + notify, miui + "->" + notify)
    path.write_text(text.replace(wake, updated, 1))


def systemui_canvas(target):
    # The vendor SystemUI is prebuilt, outside the CM javac wrapper. Like
    # the V4 port, let its ImageWallpaper use Canvas with software EGL.
    dst = target / "framework.jar.out/smali/android/app/ActivityManager.smali"
    text = dst.read_text()
    original = members(text)[".method", "isHighEndGfx()Z"]
    start = "    .locals 10\n"
    if original.count(start) != 1:
        raise ValueError("unexpected isHighEndGfx locals")
    guard = """
    invoke-static {}, Landroid/app/ActivityThread;->currentPackageName()Ljava/lang/String;
    move-result-object v0
    const-string v1, "com.android.systemui"
    invoke-virtual {v1, v0}, Ljava/lang/String;->equals(Ljava/lang/Object;)Z
    move-result v0
    if-eqz v0, :timelm_default_gfx
    const/4 v0, 0x0
    return v0
    :timelm_default_gfx
"""
    updated = original.replace(start, start + guard, 1)
    dst.write_text(text.replace(original, updated, 1))


def glow_pad_dispatch(target):
    # The CM-only target refresh still calls a private method. MIUI makes
    # hideTargets overridable by its answer widget, so Dalvik requires a
    # virtual call from the shared navigation search panel as well.
    stem = "com/android/internal/widget/multiwaveview/GlowPadView"
    src = target / ("framework.jar.out/smali/" + stem + ".smali")
    text = src.read_text()
    original = members(text)[".method", "internalSetTargetResources(Ljava/util/ArrayList;)V"]
    call = "invoke-direct {p0, v2, v2}, L" + stem + ";->hideTargets(ZZ)V"
    if ".method hideTargets(ZZ)V\n" not in text or original.count(call) != 1:
        raise ValueError("unexpected MIUI GlowPadView dispatch")
    updated = original.replace(call, call.replace("invoke-direct", "invoke-virtual"))
    src.write_text(text.replace(original, updated, 1))


def twilight_listener(target):
    # CM inserts a theme receiver before the TwilightService listener.
    # Keep the donor's UI mode observer, but register the actual listener.
    base = target / "services.jar.out/smali/com/android/server"
    file = base / "UiModeManagerService.smali"
    text = file.read_text()
    listener = "Lcom/android/server/TwilightService$TwilightListener;"
    if ".implements " + listener not in (base / "UiModeManagerService$5.smali").read_text():
        raise ValueError("CM twilight callback not found")
    old = "Lcom/android/server/UiModeManagerService$4;"
    ctor, = [v for (kind, name), v in members(text).items()
             if kind == ".method" and name.startswith("<init>(")]
    if ctor.count(old) != 2 or "->mTwilightListener:" + listener not in ctor:
        raise ValueError("unexpected MIUI twilight listener")
    file.write_text(text.replace(ctor, ctor.replace(old, old.replace("$4", "$5")), 1))


def profile_service(target):
    # CM's LockPatternUtils consults the active profile. MIUI's ContextImpl
    # ends the platform registry after UserManager, before the CM services.
    base = target / "framework.jar.out/smali/android/app"
    file = base / "ContextImpl.smali"
    text = file.read_text()
    anchor = "    invoke-static {}, Landroid/app/ContextImpl;->registerMiuiServices()V"
    if (text.count(anchor) != 1 or '"profile"' in text or
            "new-instance v1, Landroid/app/ProfileManager;" not in
            (base / "ContextImpl$41.smali").read_text()):
        raise ValueError("unexpected CM profile service registration")
    block = """    const-string/jumbo v0, "profile"
    new-instance v1, Landroid/app/ContextImpl$41;
    invoke-direct {v1}, Landroid/app/ContextImpl$41;-><init>()V
    invoke-static {v0, v1}, Landroid/app/ContextImpl;->registerService(Ljava/lang/String;Landroid/app/ContextImpl$ServiceFetcher;)V

"""
    file.write_text(text.replace(anchor, block + anchor, 1))


if __name__ == "__main__":
    upstream, stage = map(Path, sys.argv[1:])
    clean = stage / "pristine"
    counts = Counter()
    rom = upstream / "android"
    base = rom / "base-framework"
    target = stage
    for folder in sorted(clean.glob("*.jar.out")):
        dst = target / folder.name
        if dst.exists():
            shutil.rmtree(dst)
        shutil.copytree(folder, dst)
        reconcile(folder.name, clean, target)
    reconcile_cm(clean, target)
    profile_service(target)
    twilight_listener(target)
    glow_pad_dispatch(target)
    systemui_canvas(target)
    policy_callbacks(clean, target)
    keyguard_wake(target)
    framework_resources(rom, clean, target)
    lock_dispatch(target)
    lockscreen_abi(rom, target)
    activity_power(clean, target)
    miui_resources(target)
    if not counts[".method"] or not counts["changed"]:
        raise SystemExit("No hooks applied")
    print("Framework reconciliation", dict(counts))
    gpu = target / "framework.jar.out/smali/android/view/GLES20Canvas.smali"
    if "debug.timelm.hwui" not in gpu.read_text():
        raise SystemExit("Lost timelm HWUI policy")
