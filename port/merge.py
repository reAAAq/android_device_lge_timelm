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


# CM10.1 changed the display, profiles, SELinux and input ABIs, and
# renumbered anonymous classes. Keep matching call sites and their closures
# together. All other vendor members still come from the three-way merge.
CM_METHODS = {
    "ActivityThread": {"getTopLevelResources"},
    # CM builds the volume panel lazily on its UI handler. Every first
    # update must pass through that handler, including the startup broadcast.
    "AudioService": {"<init>", "sendVolumeUpdate", "sendMasterVolumeUpdate",
                     "sendMasterMuteUpdate", "adjustRemoteVolume", "onNewPlaybackInfoForRcc",
                     "checkSafeMediaVolume", "onCheckMusicActive"},
    "PhoneWindowManager": {"interceptScreenshotChord", "updateSystemUiVisibilityLw", "waitForKeyguard",
                           "interceptKeyBeforeDispatching", "interceptKeyBeforeQueueing"},
    "PackageManagerService": {"scanPackageLI"},
    "ServerThread": {"run"},
    "ActionBarView$ExpandedActionViewMenuPresenter": {"collapseItemActionView", "expandItemActionView"},
    "ActivityManagerService": {"systemReady"},
    "ActivityManagerService$8$1": {"run"},
    "AlarmManagerService": {"<init>"},
    "AlarmManagerService$UninstallReceiver": {"onReceive"},
    # The V60 has no OPPO capacitive key LEDs. CM initializes and
    # controls button lights as part of the normal display policy.
    "PowerManagerService": {"systemReady", "sendPendingNotificationsLocked",
                            "updateUserActivitySummaryLocked"},
    "WindowManagerService": {"<init>", "main"},
    "WindowManagerService$2": {"run"},
    "WindowState": {"hideLw", "showLw"},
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
    body = body.replace("new-instance v6, " + lights, "new-instance v6, Lcom/android/server/OppoLightsService;")
    body = body.replace(lights + "-><init>", "Lcom/android/server/OppoLightsService;-><init>")
    body = body.replace("new-instance v144, Lcom/android/server/VibratorService;",
                        "new-instance v144, Lcom/android/server/OppoVibratorService;")
    body = body.replace("Lcom/android/server/VibratorService;-><init>",
                        "Lcom/android/server/OppoVibratorService;-><init>")
    hook = """    move-object/from16 v0, p0
    move-object/from16 v1, v152
    invoke-direct {v0, v5, v1}, Lcom/android/server/ServerThread;->initOppoExService(Landroid/content/Context;Lcom/android/server/wm/WindowManagerService;)V"""
    return body.replace(anchor, anchor + "\n\n" + hook)


def policy_family(clean, target):
    # Keep CM's input ABI, anonymous class numbering and field accessors.
    # Retype the entire mediator reference, including the numbered callbacks.
    # KeyguardViewManager still accepts the stock ViewMediatorCallback interface.
    folder = Path("android.policy.jar.out/smali/com/android/internal/policy/impl")
    base = "Lcom/android/internal/policy/impl/keyguard/"
    old = base + "KeyguardViewMediator;"
    new = base + "OppoKeyguardViewMediator;"
    keyguard = target / folder / "keyguard"
    impl = (keyguard / "OppoKeyguardViewMediator.smali").read_text()
    if 'com.oppo.LockScreenGlassBoard' not in impl or '->getApkUnlockWindow()' not in impl:
        raise ValueError("Missing OPPO keyguard window integration")
    required = set()
    changed = 0
    for src in (clean / folder).glob("PhoneWindowManager*.smali"):
        text = src.read_text()
        required.update(re.findall(re.escape(old) + r"->([^\s]+)", text))
        changed += old in text
        (target / folder / src.name).write_text(text.replace(old, new))
    exposed = {name for (kind, name), body in members(impl).items()
               if kind == ".method" and " public " in body.splitlines()[0]}
    missing = required - exposed
    if missing or changed != 6 or len(required) != 22:
        raise ValueError(("Unexpected keyguard policy ABI", missing, changed, len(required)))
    print("OPPO keyguard policy", changed, "classes,", len(required), "verified calls")


def lockscreen_visibility(target):
    # LockScreenManagerService reports host visibility via the OPPO extension
    # of IWindowManager. GlassBoard consults KeyguardManager before drawing
    # the clock. Keep authentication and dismissal in the vendor mediator.
    name = "keyguardSetApkLockScreenShowing(Z)V"
    policy = target / "framework.jar.out/smali/android/view/WindowManagerPolicy.smali"
    phone = target / "android.policy.jar.out/smali/com/android/internal/policy/impl/PhoneWindowManager.smali"
    wm = target / "services.jar.out/smali/com/android/server/wm/WindowManagerService.smali"
    mediator = "Lcom/android/internal/policy/impl/keyguard/OppoKeyguardViewMediator;"
    owner = "Lcom/android/internal/policy/impl/PhoneWindowManager;"
    if name in policy.read_text() or name in phone.read_text() or (
            "mKeyguardMediator:" + mediator not in phone.read_text()):
        raise ValueError("Unexpected keyguard callback owner")
    policy.write_text(policy.read_text() + "\n.method public abstract " + name + "\n.end method\n")
    phone.write_text(phone.read_text() + f"""
.method public {name}
    .locals 1
    iget-object v0, p0, {owner}->mKeyguardMediator:{mediator}
    if-eqz v0, :done
    invoke-virtual {{v0, p1}}, {mediator}->{name}
    :done
    return-void
.end method
""")
    text = wm.read_text()
    sig = "onTransact(ILandroid/os/Parcel;Landroid/os/Parcel;I)Z"
    body = members(text)[(".method", sig)]
    if ".locals 3" not in body or body.count("    .prologue") != 1 or "0x2713" in body:
        raise ValueError("Unexpected window service transaction table")
    # The pinned manager runs as its own system APK UID. Reject other
    # callers before accepting a visibility transition, even on eng builds.
    callback = """
    const/16 v0, 0x2713
    if-ne p1, v0, :timelm_standard
    const-string v0, "android.view.IWindowManager"
    invoke-virtual {p2, v0}, Landroid/os/Parcel;->enforceInterface(Ljava/lang/String;)V
    iget-object v0, p0, Lcom/android/server/wm/WindowManagerService;->mContext:Landroid/content/Context;
    invoke-virtual {v0}, Landroid/content/Context;->getPackageManager()Landroid/content/pm/PackageManager;
    move-result-object v0
    const-string v1, "com.oppo.lockmanager"
    const/4 v2, 0x0
    invoke-virtual {v0, v1, v2}, Landroid/content/pm/PackageManager;->getApplicationInfo(Ljava/lang/String;I)Landroid/content/pm/ApplicationInfo;
    move-result-object v0
    iget v1, v0, Landroid/content/pm/ApplicationInfo;->flags:I
    and-int/lit8 v1, v1, 0x1
    if-eqz v1, :timelm_reject
    iget v0, v0, Landroid/content/pm/ApplicationInfo;->uid:I
    invoke-static {}, Landroid/os/Binder;->getCallingUid()I
    move-result v1
    if-ne v0, v1, :timelm_reject
    invoke-virtual {p2}, Landroid/os/Parcel;->readInt()I
    move-result v1
    if-nez v1, :timelm_true
    const/4 v1, 0x0
    goto :timelm_set
    :timelm_true
    const/4 v1, 0x1
    :timelm_set
    iget-object v0, p0, Lcom/android/server/wm/WindowManagerService;->mPolicy:Landroid/view/WindowManagerPolicy;
    invoke-interface {v0, v1}, Landroid/view/WindowManagerPolicy;->keyguardSetApkLockScreenShowing(Z)V
    invoke-virtual {p3}, Landroid/os/Parcel;->writeNoException()V
    const/4 v0, 0x1
    return v0
    :timelm_reject
    new-instance v0, Ljava/lang/SecurityException;
    const-string v1, "Only the OPPO lock manager may report lock screen visibility"
    invoke-direct {v0, v1}, Ljava/lang/SecurityException;-><init>(Ljava/lang/String;)V
    throw v0
    :timelm_standard
"""
    wm.write_text(text.replace(body, body.replace("    .prologue", "    .prologue\n" + callback), 1))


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


def oppo_resources(target):
    # Delegate allocation to the same factory as the OPPO theme APIs.
    path = target / "framework.jar.out/smali/android/app/ActivityThread.smali"
    text = path.read_text()
    start = text.index("    new-instance v12, Landroid/content/res/Resources;")
    end = text.index(";)V", start) + 3
    block = text[start:end]
    if "invoke-direct {v12, v7, v9, v8, v0}" not in block:
        raise ValueError("unexpected display resource lookup")
    signature = block.split("-><init>")[1][:-1]
    factory = ("    move-object/from16 v0, p4\n"
               "    invoke-static {v7, v9, v8, v0}, Landroid/content/res/OppoClassFactory;"
               "->newResources" + signature + "Landroid/content/res/Resources;\n"
               "    move-result-object v12")
    path.write_text(text.replace(block, factory, 1))


def shared_apk_dex(target):
    # On eng builds an APK is normally optimized when its process starts.
    # Launcher and LockScreenManager inflate foreign views in their own
    # processes. Only PackageManager can populate the shared Dalvik cache.
    pms = "Lcom/android/server/pm/PackageManagerService;"
    path = target / "services.jar.out/smali/com/android/server/pm/PackageManagerService.smali"
    text = path.read_text()
    method = members(text)[(".method", "performBootDexOpt()V")]
    line = "    .prologue\n"
    if method.count(line) != 1 or "    .locals 10" not in method:
        raise ValueError("Unexpected Jelly Bean boot dex pass")
    code = ""
    for package in ("LockScreenGlassBoard", "OppoPasswordUnlock", "OppoPatternUnlock",
                    "OppoSimUnlockScreen", "widget.smallweather", "widget.moodalbum",
                    "widget.digitalclock"):
        code += '    const-string v0, "com.oppo.' + package + '"\n'
        code += '    invoke-virtual {p0, v0}, ' + pms + '->performDexOpt(Ljava/lang/String;)Z\n'
    path.write_text(text.replace(method, method.replace(line, line + code, 1), 1))


def volume_panel(target):
    # CM creates its panel from AudioService's anonymous Handler callbacks.
    # The donor sends updates to a second field with the same name but
    # another descriptor. Keep one object for creation and every call site.
    media = target / "framework.jar.out/smali/android/media"
    cm = "Landroid/view/VolumePanel;"
    oppo = "Lcom/oppo/view/VolumePanel;"
    main = media / "AudioService.smali"
    src = main.read_text()
    for descriptor in (cm, oppo):
        if src.count(".field private mVolumePanel:" + descriptor) != 1:
            raise ValueError("Unexpected AudioService volume panel fields")
    main.write_text(src.replace(".field private mVolumePanel:" + cm + "\n", "", 1))
    changed = 0
    for path in media.glob("AudioService*.smali"):
        src = path.read_text()
        if cm in src:
            path.write_text(src.replace(cm, oppo))
            changed += 1
    if changed != 8:
        raise ValueError(("Unexpected AudioService callbacks", changed))


def stream_count(clean, target):
    # The media server and AudioService constructor come from CM. Match
    # the ten streams exposed by this device's audio policy.
    rel = Path("framework.jar.out/smali/android/media/AudioSystem.smali")
    dst = target / rel
    text = dst.read_text()
    original = members((clean / rel).read_text())
    merged = members(text)
    for key in ((".field", "NUM_STREAM_TYPES:I"), (".method", "getNumStreamTypes()I")):
        text = text.replace(merged[key], original[key], 1)
    dst.write_text(text)


def light_count(clean, target):
    # PowerManagerService addresses CM light slots 8 and 9 as well.
    path = target / "services.jar.out/smali/com/android/server/LightsService.smali"
    text = path.read_text()
    if ".field public static final LIGHT_ID_COUNT:I = 0xa" not in text:
        raise ValueError("unexpected light count")
    path.write_text(text.replace("    const/16 v3, 0x8\n", "    const/16 v3, 0xa\n", 1))


def theme_highlight(target):
    # A legacy TextAppearance may leave the highlight as a theme attribute.
    # Keep the caller's default color if the current theme has no value.
    path = target / "framework.jar.out/smali/android/content/res/TypedArray.smali"
    text = path.read_text()
    key = (".method", "getColor(II)I")
    original = members(text)[key]
    anchor = "    if-nez v2, :cond_1"
    if original.count(anchor) != 1:
        raise ValueError("unexpected TypedArray.getColor")
    body = original.replace(anchor, "    const/4 v4, 0x2\n    if-eq v2, v4, :cond_0\n" + anchor)
    path.write_text(text.replace(original, body, 1))


def theme_colors(target):
    # An unresolved textColorHint is not a drawable resource ID. Take the
    # normal missing-value path so TextView can use its inherited colors.
    path = target / "framework.jar.out/smali/android/content/res/TypedArray.smali"
    text = path.read_text()
    key = (".method", "getColorStateList(I)Landroid/content/res/ColorStateList;")
    original = members(text)[key]
    anchor = "    if-eqz v1, :cond_0"
    if original.count(anchor) != 1:
        raise ValueError("unexpected TypedArray.getColorStateList")
    body = original.replace(anchor, anchor + """
    iget v1, v0, Landroid/util/TypedValue;->type:I
    const/4 v2, 0x2
    if-eq v1, v2, :cond_0""")
    path.write_text(text.replace(original, body, 1))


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
    reconcile_cm(clean, target)
    systemui_canvas(target)
    framework_resources(rom, clean, target)
    theme_colors(target)
    theme_highlight(target)
    light_count(clean, target)
    stream_count(clean, target)
    volume_panel(target)
    shared_apk_dex(target)
    oppo_resources(target)
    activity_power(clean, target)
    policy_family(clean, target)
    lockscreen_visibility(target)
    if not counts[".method"] or not counts["changed"]:
        raise SystemExit("No hooks applied")
    print("Framework reconciliation", dict(counts))
    gpu = target / "framework.jar.out/smali/android/view/GLES20Canvas.smali"
    if "debug.timelm.hwui" not in gpu.read_text():
        raise SystemExit("Lost timelm HWUI policy")
