# E10.7 · Third-party windows on Gingerbread

Use this lab on the CM7 timelm engineering build. The boot default stays on
software EGL. A trial selects one application UID at a time. The demo and
the third-party tests use the same GPU backend. The original APK and its
native libraries stay intact. See [measured results](APPS-RESULTS.md).

## Obtain the apps

Run from `device/lge/timelm/gpu`. The host needs Bash, curl, shasum, an
Android SDK build-tools directory on PATH for apksigner, and adb.
[apps.list](apps.list) pins the package, activity, version, minimum SDK,
[F-Droid archive](https://f-droid.org/archive/) filename and SHA-256.
Review the list before downloading. The script checks each whole-file
hash and verifies the APK signature for API 10. The archive APKs and
game data are excluded from Git and from the runtime tarball.

```sh
./window/fetch-apps .out/apks
```

Use [the build and staging procedure](README.md#build-and-stage) to
unpack `timelm-e107.tar.gz` on the phone. Stop before installing Vista or
starting its trial. Check that the temporary directory is new. Check
`pm path` before installing each test APK. Keep any existing installation
and data. Only matching hashes are accepted by the trial.

## Run one scene

The example below selects glTron. For a different app set `pkg` to
the exact first field of its row. Use a root adb shell on the authenticated
USB link. Avoid launching other apps during a trial. The EGL directory is
mounted system-wide and its hardware library is restricted by app group.
Return to Home before switching targets.

```sh
pkg=com.glTron
dir=/data/local/tmp/timelm-e105
activity=$(awk -v app="$pkg" '$1==app {print $2}' window/apps.list)
file=$(awk -v app="$pkg" '$1==app {print $5}' window/apps.list)
adb shell "pm path $pkg"
# Run the next two commands only for a fresh install.
adb push ".out/apks/$file" "$dir/$file"
adb shell "chmod 755 $dir && chmod 644 $dir/$file && pm install -f $dir/$file"
adb shell "cd $dir && /bin/sh ./trial start triple $pkg"
adb shell "am start -n $pkg/$activity"
```

On this build `am` can linger in VM shutdown after delivery. Check focus
from a second shell. Enter the intended scene, keep the screen bright and
collect a continuous window. Android 2.3 selects internal storage with
`pm install -f`. Replica Island's default external ASEC install failed here.

```sh
adb shell "cd $dir && /bin/sh ./profile"
# Check for Finished, then press Home. Wait for the renderer to release.
adb shell "cd $dir && /bin/sh ./trial stop"
mkdir -p ".out/runs/$pkg"
adb pull "$dir/server.log" ".out/runs/$pkg/"
adb pull "$dir/power.csv" ".out/runs/$pkg/"
python3 window/summarize.py ".out/runs/$pkg"
```

The next start replaces the server log. The next profile replaces the CSV.
A run needs stable focus and the same scene throughout. Verify the scene
visually. The script checks foreground and screen state at both ends.
Read [cleanup](README.md#remove) before removing staged files. Keep saved
games unless their owner explicitly wants to remove them. Closing the
trial restores software EGL. GLES2-only games may fail on this fallback.

## Compatibility details

* Window config enumeration filters out multisampled and 10-bit formats
  before applying the caller's limit. The native path supports RGB565 and
  32-bit RGBX/RGBA. The stride is aligned to 64 bytes and the allocation to
  four rows. Only the visible rectangle is passed to the compositor.
* The system ETC1 decoder expands compressed mip levels at upload time.
  Presentation still uses shared window buffers. The client tracks element
  buffer contents to determine the required vertex span for indexed client
  arrays. The mirrors are local to the current context.
* CM7 falls back to drawing a solid green FreezeSurface when
  `ScreenRotationAnimation` receives a null screenshot. The product sets
  `persist.sys.rotationanimation=false` so WindowManager uses display freeze.
  Sensor orientation and application rotation requests remain enabled.
  An existing phone reads this persistent flag at framework startup.
* Local multiplayer code can also be used for a single-player game.
  Freebloks calls `InetAddress.getLocalHost()` and starts a HandlerThread
  from a background thread. Both boot fixtures set the hostname to
  localhost and allow a return to nice 0 via RLIMIT_NICE 20. The ROM's
  original 40 limit would also allow negative nice levels.
* Run `./ld-linux-aarch64.so.1 --library-path . ./rotation` inside the
  staging directory immediately before an orientation change. The probe
  measures green coverage on the RGB565 front and the active KMS plane.
  It takes 750 grid samples with a 4 ms sleep and stores no framebuffer
  contents. Use a scene without large green surfaces. Check for actual
  orientation changes and active page flips separately.
