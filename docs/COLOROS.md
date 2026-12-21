# ColorOS integration on timelm

The base is CM10.1.3 with the [archived ColorOS PatchROM](https://github.com/DerekUI/patchrom/tree/jellybean42).
[Source lock](../port/sources.lock) records the six inputs. Run
`port/fullbuild` in the build environment for a new base. When only the
port scripts change, `port/fullota` creates a new working directory
from the same platform output and assembles the vendor framework and
system applications again. The VM probe in the ramdisk is guarded by
`/run/e7-vm`.

## Window policy and GlassBoard

The [U988S policy](https://github.com/wuxianlin/ColorOS_patchrom_U988S/blob/5ce6adf14e4b8129ee46a07e997928e22e288e57/smali/android.policy.jar.out/smali/com/android/internal/policy/impl/PhoneWindowManager.smali#L7597),
[A5300 policy](https://github.com/wuxianlin/ColorOS_patchrom_A5300/blob/417650e275ff6247332f8221661b8b249334ac39/smali/android.policy.jar.out/smali/com/android/internal/policy/impl/PhoneWindowManager.smali#L8544)
and [V970 policy](https://github.com/wangtongli/ColorOS_PATCHROM_V970/blob/d4c5073281ea9e30812f1e1038cb256945de23ad/smali/android.policy.jar.out/smali/com/android/internal/policy/impl/PhoneWindowManager.smali#L8147)
use OppoKeyguardViewMediator. The V60 keeps the CM display, power and
input interfaces. The merge step changes the mediator in the policy and
its callbacks together and checks all 22 referenced method signatures.

LockScreenManagerService reports visibility through the OPPO extension
of IWindowManager. The transaction accepts only the system lock manager
UID. It reports the host state to the policy. The mediator still owns
authentication and dismissal. GlassBoard queries restricted input before
updating the clock texture. A visible window can therefore show wallpaper
without a clock if the policy missed that transition.

The 3D glass renderer requests four samples. The timelm EGL window path
imports single-sample buffers. The chooser retries without the sample
count only when the first choice is empty. It keeps RGBA8888 and the
16-bit depth buffer. The fallback is confined to the lock screen APK.

## Application integration

- The framework reads the compiled `isOPPOTheme` attribute. The regular,
  overlay and startup window layouts are assigned to a parameter register
  in OppoPhoneWindow. Rebinding only local registers selected an unrelated
  power menu row for a normal window. Check the three assignments against
  aapt and inspect the compiled action bar views in both decor variants.
- The file and video search headers need the same voice button as the
  regular search field, even when that button starts hidden.
- The first stream change must reach AudioService's UI handler before
  using the volume panel. Panel resources carry an OppoSeekBar and
  expansion controls per row. Both layout variants are checked after aapt.
- Launcher recognizes the bundled weather and album views by system APK
  path, package and signing identity. Custom classes are loaded only for
  the provider's initial layout. RemoteViews updates keep Android's filter.
- If Gesture is disabled, the SystemUI shortcut opens app details. It
  preserves the enabled state. New CN profiles use the bundled LatinIME.
- The archive targets a different OPPO device. Its front camera, flash,
  autofocus and breathing LED claims are removed from the feature list.
  The paired CM rear camera and gallery retain their intent ownership.

## Device checks

Build the API 17 harness with `tests/build-api17`. Put the resulting JAR
at `/run/timelm-api17.jar` on the V60. Run the two scripts from
`tests/power` using the device's `/bin/sh`. Use a USB-connected test phone
with the stock slide-only profile. Avoid touching the panel while the
test injects power keys and horizontal swipes.

- `coloros-wake 3` checks backlight, display readiness, input dispatch
  and window draw timeouts. Command duration includes starting the
  Android input tool and is an upper bound on backlight latency.
- `coloros-glassboard 3` checks the stock host, the restricted input
  flag, a normal swipe, the return to unrestricted input and process
  continuity. It exits when a secure credential is selected.
- Check the clock, wallpaper and navigation area visually. Check startup
  logs for widget inflation and receiver failures.
- From the unlocked home screen, run `tests/audio/coloros-volume` with
  speaker ring volume at least two steps above zero. It checks the panel,
  stream restoration and process continuity. Run `tests/app/coloros-launch`
  to open nine launcher entries and return home after each. This checks
  foreground windows and delayed initialization only.

## Boot animation

The pinned ColorSystem media directory supplies audio and themes. The
current system image inherits CM's `vendor/cm/prebuilt/common/bootanimation/720.zip`
as `/system/media/bootanimation.zip` (720 × 720 at 24 fps). SurfaceFlinger
requests the `bootanim` service through `ctl.start`. The presence of both
the executable and the ZIP in the image does not confirm visible playback.
