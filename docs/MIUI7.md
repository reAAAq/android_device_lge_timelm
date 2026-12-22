# MIUI 7 for timelm

The build starts with the complete `cm_timelm-eng` product on Android 4.4.4.
It uses the V60 ARM64 kernel, 32-bit Android runtime, GPU services, HWC 1.2
and Camera2 application. MiCode supplies the XXHDPI system applications,
themes, boot animation and framework patches. The panel runs at 1080 × 2460
and 480 dpi. No Nexus 5 boot, partition map, vendor image or kernel is used.

Use MiCode's [MIUI 7 KitKat manifest](https://github.com/MiCode/patchrom/blob/983c593ea33d33b4a02648dea4cf58a246e53ab3/android-4.4.4.xml).
The project retains the MIUI 6 display and camera paths. MIUI 7 supplies
HTMLViewer, UserDictionaryProvider, DefaultContainerService and VpnDialogs.
The signed miuisystem APK carries the V60 device features. The power service
uses the V7 injector directly. The location service passes its context and
provider map to the five-argument V7 initializer.

## Prepare the work area

Use a Linux host with bubblewrap, overlay mounts, Python 3, GNU Make,
zip, unzip, e2fsprogs and the [CM11 prerequisites](BUILD.md). Prepare the
[GPU runtime](../gpu/README.md), [camera worker](CAMERA.md) and
[vendor files](VENDOR.md) before starting. Point the environment at absolute
paths outside the read-only inputs.

| Variable | Required input |
| --- | --- |
| `WORK` | Dedicated workspace containing this checkout at `device/lge/timelm` |
| `CM11` | Complete CM11 source tree |
| `PATCHROM` | Six checkouts matching [sources.lock](../port/sources.lock), with the listed directory names |
| `ROOTFS` | Legacy build root with Java 6, Python 2 and 32-bit host tools |
| `PATCHROM_JDK` | JDK 8 for MiCode tools, defaults to `$WORK/jdk8` |
| `TIMELM_VENDOR` | Prepared vendor tree for the V60 |
| `BOOT_TEMPLATE`, `BOOT_TOOLS` | Tested rev 1.02 boot template and packer tools |
| `TIMELM_VM` | ARM64 guest launcher taking the image directory and `qemu=1` |

## Build and verify

Run the following in the configured environment. On the original builder,
`$HOME/build/miui-v7/env` defines these paths. Start one build at a time.

```bash
set -e
cd "$WORK"
port="$WORK/device/lge/timelm/port"
"$port/fullbuild"
stage=$(cat current-stage)
"$port/preflight" "$stage"
cmp "$stage/images/SHA256SUMS" "$stage/images/validated"
```

The default make goal produces the entire CM11 base. The second make
invocation exports APK certificates. The build creates a fresh PatchROM
project, imports the reference resource and smali overlays and reconciles
the five framework archives against CM11. It checks static calls to the
merged injector classes before signing. MiCode's `fullota` signs the
target files. The project includes 81 MiCode APKs and 18 product APKs.
Regional databases are copied into a fresh MIUI profile once. The build
uses development keys and omits optional applications installed under data.

The guest uses the generated ramdisk and system image, a separate ARM64
test kernel and virtual scanout. It checks first boot, the foreground
activity, SELinux enforcing mode and HWC buffer ownership. Hardware testing
on the V60 is required to verify the physical panel and peripherals.

## Installation

Keep `out/fullota.zip` as a build artifact. Its file-based installer aborts
on purpose because it cannot update the V60 dynamic partition layout.
Use the [split installer](../recovery/install-split) with the verified
`images` directory, previous partition hashes and the signing procedure
in the [build guide](BUILD.md). The installer checks the current device,
slot, logical partition metadata and source hashes before it can write
`system_a`, `vendor_a` and `boot_a`. Recovery and userdata stay in place.
The MIUI profile uses `.timelm-miui-v7/{data,cache}` on the existing ext4
volume. Do not flash the generated userdata image.

The MIUI 6 profile stays separate. A new V7 profile starts with the MIUI
setup wizard and requires its own USB debugging authorization.

## Branch-specific dependencies

* Rebuild Mesa from this branch with `gpu/mesa`. A CM11 Turnip prebuilt from
  before the command buffer fix can submit a page-aligned 4 MiB IB, one
  dword beyond the KGSL limit. Run `tests/turnip-ib "$OUT/mesa-25.0.7"`
  against the patched source before staging the GPU runtime.
* Rebuild both sides of the GLES bridge with `gpu/bridge/build` and stage
  them together with `gpu/stage-apps`. The loader, client and listener
  share the MIUI UID policy in [app-uid.h](../gpu/app-uid.h). The listener
  accounts sessions per peer and confines platform workers to UID 9999.
  The theme picker uses UID 9801 and requires GLES 2 during first boot.
* MiuiHome calls `ActivityOptions.makeClipRevealAnimation` only when
  opening an icon. The reference device overlay lacks this API. The
  build imports the adapter from MiCode's pinned Android project and
  verifies the signature of its KitKat scaling callback before signing.
* The target SQLite extension supplies the phonebook index used by
  ContactsProvider. The local implementation is derived from
  [AOSP code in CM10.1](../compat/sqlite/README.md).
* The Camera2 application requires the CM11 Camera class family, including
  the Qualcomm callbacks and CM torch Binder interfaces. Camera open and
  close tolerate a missing TorchService.
* MIUI publishes per-slot telephony services under the radio UID. Having
  `phone.0` registered confirms the service is alive. The product retains
  `ro.radio.noril=true`, so the port has no cellular modem support.
* ThemeManager uses MiCode's `miui.shell` service, running as UID 1000 in
  the `timelm_theme` domain. The ramdisk labels binderfs and creates the
  theme directories. The executable has no setuid bit.
* MiCode's FindDevice client calls the Binder service `miui.fdpp` during
  telephony broadcasts. The V60 starts the stock daemon as UID 1000 in
  `timelm_fdpp`. The original permission checks stay in the MiCode library.
  Run [the delayed test](../tests/README.md#miui-7-finddevice) in addition
  to checking that the daemon has registered.
* This KitKat distribution attempts to load `com.miui.server.TidaService`
  reflectively. The pinned MiCode binaries contain no implementation.
  SystemServerInjector catches the exception and startup continues.

Run the [device checks](../tests/README.md#miui-7-startup) after unlocking
the phone. Also compare the SurfaceFlinger and system_server process IDs
with the earliest boot trace. Check the kernel log for `invalid ib size`
during the first launcher transition after an update.

## First boot on USB

A new MIUI profile has its own debugging permissions. With USB connected,
the authorization dialog can open before the setup wizard. Handle the
dialog on the device. The KitKat framework signals boot completion when
the home stack is in front. If the wizard has not appeared, return to
Home and verify `sys.boot_completed` and the window in focus.
The engineering image keeps a separate clock offset for this profile.
Set the local time and zone during setup if network time is unavailable.

## Hardware observations

The first V60 build (`86980d6`) displayed the Chinese welcome page,
launcher, Settings and Calculator at 1080 × 2460. The launcher was opened
directly during setup. Camera2 produced rear preview frames and released
the camera on return to the launcher. Wi-Fi scanning returned 18 entries.
Association, cellular service and Xiaomi cloud functions were not tested.
The inherited no-modem configuration can coincide with a Xiaomi system
framework warning about an invalid device ID.

At 152 seconds the first build logged a background FindDevice ANR during
`SERVICE_STATE`. Its main thread was waiting for the missing `miui.fdpp`
service. The follow-up image (`8b5cde8`) includes the daemon startup and
its SELinux policy. Recovery verified the installed images on the V60.

The signed follow-up image reached Provision in the ARM64 guest with
SELinux enforcing and both MIUI Binder services registered. A second
guest run used that same system image and an instrumented copy of the
ramdisk to extend the observation window. The FindDevice service and
client kept their process IDs from 80 to 183 seconds. The system log
showed no FindDevice ANR. The physical V60 on that image also passed
the service and client test after 9,013 seconds of uptime.

On the V60, the setup theme picker in `8b5cde8` hit an uninitialized EGL
config. The follow-up build `790b7af` opened the picker and Themes with
the hardware client mapped at UID 9801. Once setup finished, tapping a
launcher icon exposed a separate missing method in ActivityOptions.
Direct activity starts had missed this path.

The V60 running `1369c2b` retained the completed setup. Three Settings
icon launches and three Themes icon launches returned to the original
launcher process. Each test used the visible icon, with the default
floating assistant left in place. The same system server, SystemUI and
compositor survived six sleep and wake cycles. The rear preview queue
advanced from 38 to 99 over two seconds and closed on return. FindDevice
passed the local check at 182 seconds. There were no new launcher or
theme crashes, ANRs, HWC failures or SDE commit errors during the run.

The Xiaomi device ID warning remains disruptive. The system recorded
four `WARN_INVALID_DEVICE_ID` launches in the first 275 seconds, including
a warning visible after unlocking. Dismissing it returns to the foreground
application. A running FindDevice process does not establish a working
Xiaomi account, cloud backup or remote location service.
