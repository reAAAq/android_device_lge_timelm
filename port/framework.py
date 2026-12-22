#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Connect MiCode's KitKat classes to the native methods of the actual ROM."""
import os
import re
from pathlib import Path
from shutil import copyfile

JARS = ("framework", "framework2", "services", "android.policy", "telephony-common")


def declarations(text):
    return {m[2]: m[1] for m in re.finditer(
        r"^([.]method [^\n]*\bnative (\S+)[^\n]*\n.*?^[.]end method)", text, re.M | re.S)}


def once(text, old, new):
    if text.count(old) != 1:
        raise ValueError(old)
    return text.replace(old, new)


def adapt(path, content):
    if path == "android/content/res/AssetManager.smali":
        # The CM runtime expects the system-assets flag on construction.
        old = "invoke-direct {p0}, Landroid/content/res/AssetManager;->init()V"
        if content.count(old) != 2:
            raise ValueError(path)
        for arg in ("v0", "p1"):
            call = "invoke-direct {p0, " + arg + "}, Landroid/content/res/AssetManager;->init(Z)V"
            if arg == "v0":
                call = "const/4 v0, 0x0\n    " + call
            content = content.replace(old, call, 1)
        content = once(content, "native init()V", "native init(Z)V")
    if path == "com/android/server/location/GpsLocationProvider.smali":
        # CM11 passes the optional scrambling code before the cell id.
        old = declarations(content)["native_agps_set_ref_location_cellid(IIIII)V"]
        content = once(content, old, """.method private native_agps_set_ref_location_cellid(IIIII)V
    .locals 7
    move-object v0, p0
    move v1, p1
    move v2, p2
    move v3, p3
    move v4, p4
    const/4 v5, -0x1
    move v6, p5
    invoke-direct/range {v0 .. v6}, Lcom/android/server/location/GpsLocationProvider;->native_agps_set_ref_location_cellid(IIIIII)V
    return-void
.end method""")
    return content


def location_policy():
    # MIUI 7 tracks both active receivers and the original location providers.
    # Pass the constructor context and live maps under the service's own lock.
    path = Path("services.jar.out/smali/com/android/server/LocationManagerService.smali")
    service = "Lcom/android/server/LocationManagerService;"
    injector = service[:-1] + "Injector;->init(" + service + "Ljava/lang/Object;"
    constructor = ".method public constructor <init>(Landroid/content/Context;)V"
    text = once(path.read_text(), constructor + "\n    .locals 2", constructor + "\n    .locals 3")
    old = "invoke-static {p0, v0, v1}, " + injector + "Ljava/util/HashMap;)V"
    prefix = text.split(old)[0]
    for entry in ("iget-object v0, p0, " + service + "->mLock:Ljava/lang/Object;",
                  "iget-object v1, p0, " + service + "->mReceivers:Ljava/util/HashMap;",
                  "iput-object v0, p0, " + service + "->mRealProviders:Ljava/util/HashMap;"):
        if entry not in prefix:
            raise ValueError(entry)
    new = ("iget-object v2, p0, " + service + "->mRealProviders:Ljava/util/HashMap;\n"
           "    invoke-static {p0, v0, p1, v2, v1}, " + injector +
           "Landroid/content/Context;Ljava/util/HashMap;Ljava/util/HashMap;)V")
    # The MIUI policy injector asks the service whether a listener belongs
    # to the foreground user before taking over its location updates.
    if "callIsCurrentProfile(I)Z" in text:
        raise ValueError("unexpected existing foreground user helper")
    text += """
.method final callIsCurrentProfile(I)Z
    .locals 1
    iget v0, p0, Lcom/android/server/LocationManagerService;->mCurrentUserId:I
    if-ne p1, v0, :other_profile
    const/4 v0, 0x1
    return v0
    :other_profile
    const/4 v0, 0x0
    return v0
.end method
"""
    path.write_text(once(text, old, new))


def wallpaper_dimensions():
    # MIUI requests a 5412-pixel panorama on timelm. Use the display's
    # long edge as the backing limit in both orientations. ImageWallpaper
    # can still pan by 1380 pixels in portrait and fill the landscape panel.
    path = Path("services.jar.out/smali/com/android/server/WallpaperManagerService.smali")
    service = "Lcom/android/server/WallpaperManagerService;"
    data = service[:-1] + "$WallpaperData;"
    text = path.read_text()
    # The stock loader already raises each dimension to the long edge.
    # Reset oversize hints from an existing profile there as well, before
    # the first engine is attached. Never resize the user's wallpaper file.
    for field, label in (("width", "cond_7"), ("height", "cond_8")):
        read = f"iget v13, v12, {data}->{field}:I\n\n    "
        text = once(text, read + "if-ge v13, v1, :" + label,
                    read + "if-eq v13, v1, :" + label)
    # Cap new suggestions after the stock checks and orientation minima,
    # before testing for changes, saving settings or notifying the engine.
    anchor = "move-result p2\n\n    .line 665\n    iget v3, v2, " + data + "->width:I"
    cap = """move-result p2

    invoke-direct {p0}, Lcom/android/server/WallpaperManagerService;->getMaximumSizeDimension()I
    move-result v3
    invoke-static {p1, v3}, Ljava/lang/Math;->min(II)I
    move-result p1
    invoke-static {p2, v3}, Ljava/lang/Math;->min(II)I
    """
    path.write_text(once(text, anchor, cap + anchor))


def launcher_animation():
    # The MiCode device overlay predates MiuiHome's icon animation API.
    # Import the KitKat adapter from the pinned MIUI 7 framework.
    relative = Path("framework.jar.out/smali/android/app/ActivityOptions.smali")
    upstream = (Path(os.environ["PATCHROM"]) / "android" / relative).read_text()
    target = relative.read_text()
    signature = "(Landroid/view/View;IIII)Landroid/app/ActivityOptions;"
    clip = "makeClipRevealAnimation" + signature
    scale = "makeScaleUpAnimation" + signature
    methods = re.findall(r"(?ms)^\.method public static " + re.escape(clip)
                         + r"\n.*?^\.end method", upstream)
    if (len(methods) != 1 or "Landroid/app/ActivityOptions;->" + scale not in methods[0]
            or clip in target or ".method public static " + scale not in target):
        raise ValueError("unexpected MIUI 7 launcher animation interface")
    relative.write_text(target + "\n" + methods[0] + "\n")


def activity_access():
    # ActivityInjector looks up the Activity's user and invokes SecurityManager.
    path = Path("framework.jar.out/smali/android/app/Activity.smali")
    text = path.read_text()
    start = text.index('.method protected onResume()V')
    end = text.index('.end method', start)
    resume = text[start:end]
    begin = resume.index('    const-string v1, "security"')
    call = "Lmiui/security/SecurityManager;->checkAccessControl(Landroid/app/Activity;)V"
    stop = resume.index(call, begin) + len(call)
    hook = "    invoke-static {p0}, Landroid/app/ActivityInjector;->checkAccessControl(Landroid/app/Activity;)V"
    path.write_text(once(text, resume[begin:stop], hook))

    # MIUI 7 checks launches for a result and the target user. Keep v4 as
    # ActivityInfo for the following resolveCheckIntent call.
    path = Path("services.jar.out/smali/com/android/server/am/ActivityStackSupervisor.smali")
    text = path.read_text()
    for param in ('p6, "resultTo"', 'p8, "requestCode"', 'p15, "userId"'):
        if ".param " + param not in text:
            raise ValueError(param)
    prefix = ("Lcom/android/server/am/ExtraActivityManagerService;->checkAccessControl("
              "Landroid/content/Context;Landroid/content/pm/ActivityInfo;Landroid/content/Intent;")
    old = "invoke-static {v2, v4, v3}, " + prefix + ")Landroid/content/Intent;"
    new = """move-object v5, v2
    move-object v6, v4
    move-object v7, v3
    const/4 v8, 0x0
    if-eqz p6, :timelm_check_launch
    const/4 v8, 0x1
    :timelm_check_launch
    move/from16 v9, p8
    move/from16 v10, p15
    invoke-static/range {v5 .. v10}, """ + prefix + "ZII)Landroid/content/Intent;"
    path.write_text(once(text, old, new))


def main():
    # Camera2 on this product was built with CM11's Qualcomm Camera API.
    # Keep the complete class family matched to libandroid_runtime.
    relatives = Path("smali/android/hardware")
    camera = Path("cm/framework") / relatives
    if not (camera / "Camera$CameraDataCallback.smali").is_file():
        raise ValueError("missing CM11 camera data callback")
    # Camera notifies Torch if the optional CM service is registered.
    # Its Binder types are resolved even when no service is published.
    for family in ("Camera", "ITorchService"):
        for f in [camera / (family + ".smali")] + sorted(camera.glob(family + "$*.smali")):
            copyfile(f, Path("framework.jar.out") / relatives / f.name)

    # MIUI does not register CM's TorchService. Keep both open and close
    # notifications when available, and let camera HAL1 own flash otherwise.
    camera_class = Path("framework.jar.out") / relatives / "Camera.smali"
    binder = ("Landroid/hardware/ITorchService$Stub;->asInterface(Landroid/os/IBinder;)"
              "Landroid/hardware/ITorchService;\n\n    move-result-object v1")
    ready = binder + "\n    if-nez v1, :torch_ready\n    return-void\n    :torch_ready"
    camera_class.write_text(once(camera_class.read_text(), binder, ready))

    # The KitKat maintenance branch uses the Java EXIF implementation.
    # The pre-maintenance version tries to load the removed jhead_jni.
    for f in Path("cm/framework/smali/android/media").glob("ExifInterface*.smali"):
        copyfile(f, Path("framework.jar.out/smali/android/media") / f.name)
    count = 0
    for jar in JARS:
        stock = Path("cm") / jar / "smali"
        for source in stock.rglob("*.smali"):
            body = source.read_text()
            if " native " not in body:
                continue
            name = source.relative_to(stock).as_posix()
            expected = declarations(body)
            if not expected:
                continue
            dest = Path(jar + ".jar.out/smali") / name
            if not dest.is_file():
                raise ValueError("No class for native registration " + name)
            original = dest.read_text()
            changed = adapt(name, original)
            for desc in sorted(expected.keys() - declarations(changed).keys()):
                if re.search(r"^\.method .* " + re.escape(desc) + "$", changed, re.M):
                    raise ValueError("Conflicting method " + name + " " + desc)
                changed += "\n" + expected[desc] + "\n"
                count += 1
            if changed != original:
                dest.write_text(changed)
    print("Added", count, "CM11 native declarations")


def bluetooth_settings():
    # The Bluetooth application comes from CM11 and stores the last A2DP
    # endpoint type under the same per-address key as the CM Bluetooth stack.
    global_settings = Path("smali/android/provider/Settings$Global.smali")
    address_key = "getBluetoothLastConnectedA2dpSepTypeKey(Ljava/lang/String;)Ljava/lang/String;"
    cm_settings = (Path("cm/framework") / global_settings).read_text()
    method = re.search(r"(?ms)^\.method public static final " + re.escape(address_key) +
                       r"\n.*?^\.end method", cm_settings)
    settings = Path("framework.jar.out") / global_settings
    if not method or address_key in settings.read_text():
        raise ValueError("unexpected CM11 Bluetooth settings API")
    with settings.open("a") as output:
        output.write("\n" + method.group() + "\n")


if __name__ == "__main__":
    main()
    bluetooth_settings()
    location_policy()
    activity_access()
    launcher_animation()
    wallpaper_dimensions()
