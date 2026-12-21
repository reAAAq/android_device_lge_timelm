# CM10.1 graphics on timelm

## Current rendering policy

The product builds Android 4.2.2 libhwui and its JNI bindings. A device
[javac wrapper](../compat/graphics/hwui-javac) adds the selection logic to
a temporary copy of GLES20Canvas during compilation. This changes the
generated framework on the device. The platform checkout stays clean.
The decision is local to each app after the Zygote fork. Keep it in sync
with the [EGL loader](../compat/graphics/egl-routing.h).

| `debug.timelm.hwui` | Eligible processes |
| --- | --- |
| `off` | Software Canvas, default when no GPU runtime is packaged |
| Numeric app UID | That app UID in 10000–19999 |
| `home` | Trebuchet |
| `ui` | Trebuchet, SystemUI and Settings |
| `apps` | UIDs 10000–19999 and Settings, default with the GPU runtime |

An app still needs to request hardware acceleration and be able to access
the render socket. The loader checks the process name for Settings under
UID 1000. Its worker drops to UID 9999. System server stays on the software
driver. ImageWallpaper retains the Canvas path. With the runtime packaged,
`debug.timelm.sf=gpu` selects an independent UID 9999 worker for the exact
SurfaceFlinger executable. The loader keeps libagl available for virtual
boots without KGSL or a ready service. Set `debug.timelm.sf=off` before
starting the compositor for a software comparison.
The separate `debug.timelm.gpu` override can select an app UID or `apps`
for direct GL trials independently of HWUI. Leave it unset or `off` during
HWUI comparisons. Restart the relevant process after changing either value.

The ARMv7 EGL client forwards commands to an ARM64 worker running Mesa
Zink and Turnip on Adreno 650. Window resize invalidates old buffer imports.
The worker waits for a KHR fence before KGSL cache handoff, falling back
to glFinish. This wait still serializes handoff. Only the implemented
extensions are exposed to HWUI. Windows use full redraws.

## Composition

See [the runtime guide](BUILD.md#runtime-design) for the HWC 1.1, mixed
and client paths. A premultiplied band over the implicit black background
can count as opaque only when it is disjoint from all lower content.
This lets the status bar qualify without hiding anything beneath it.
FramebufferSurface reserves three RGBX buffers. For client composition,
the EGL bridge retains each latched Android native buffer until the
texture changes. It imports a DMA-BUF into a Mesa EGLImage only at draw
time. The worker logs mode 2 for that import and mode 1 for an upload.
Ashmem, unsupported formats and rejected imports still need an upload.
The external texture adaptation covers SurfaceFlinger's ES 1.x path.

Gralloc tags linear GPU window allocations and keeps the single-fd
private handle layout. Eligible unrotated layers reach KMS via PRIME
and ADDFB2. The DPU can crop at scanout and assign its VIG scaler to
one eligible rectangular layer at 0.5x to 2x. Fractional clipping,
combined transforms and HWC skip flags fall back to client composition.
A staging bank handles software allocations and RGB rotations.

After a successful flip HWC passes a KGSL release fence to each newly
displayed direct buffer. The fence stays pending until a later flip
removes the buffer. Reusing the same live buffer keeps its old fence.
The product's libsync uses poll and the sync_file merge ABI. Gralloc
checks both operations at startup and uses staging on failure.
Consecutive full DPU frames allow one nonblocking atomic update in
flight. A worker checks the matching flip event and signals outgoing
fences. Mixed and client handoffs remain blocking.

`debug.timelm.compose` accepts `auto` (default), `stage` (copy layers),
`sync` (blocking direct scanout) and `client` (force client composition).
The HWC dump retains the historical `software` counter for client-only
posts, even when the client is Adreno. Inspect the GLES line as well.
`direct` counts new PRIME presentations, `released` their retirements,
`copied` CPU layer snapshots, and `reused` unchanged layers. These
counters exclude texture uploads and application-side rasterization.

## KitKat display changes

The CM11 device tree extends the CM10.1 path described above. Keep
the three window buffers and the original 32-bit gralloc handle layout.

* A CPU-written RGBX panorama with texture and composer usage receives a
  cached ION allocation. Lock and unlock bracket CPU access. An unrotated
  wallpaper uses the full source image and a moving SDE crop. If direct
  import fails, the staging bank holds a full copy for the lifetime of
  the current layer. A different buffer generation invalidates the copy.
* After swap, a known native slot can record its next FRAME_SELECT and
  subsequent commands in the same batch. The client waits for the pending
  release fence before sending the ticket. New imports and resizes still
  select synchronously. The worker rejects the batch on selection failure.
  Measure the plane update intervals alongside gfxinfo because a wait can
  move outside eglSwapBuffers.
* HWC 1.2 passes the mixed target release fence through FramebufferSurface.
  A single flip may be outstanding when outgoing buffers are protected.
  The completion thread checks the page flip cookie before signaling them.
  Unprotected targets and software handoffs retain the blocking path.
* The scaler handles one unrotated rectangle between 0.25x and 2x, subject
  to atomic validation. A fifth physical pipe can keep wallpaper, launcher,
  animated window and both system bars on the DPU. It must be unbound at
  discovery, have the current CRTC bit and be independent of Smart DMA
  children. Failed five-plane tests retry with a smaller overlay suffix.
  A split visible region on a full-screen underlay can use one plane
  only when the visible rectangles and opaque layers above it cover
  every pixel of the panel. A translucent window cannot fill a gap.

In the SurfaceFlinger dump, `directPans` counts crop moves on an imported
panorama. `clientFences` and `mixedQueued` track protected client targets
and nonblocking mixed commits. Release totals include client targets.
`fivePlane` and `fiveRejected` distinguish accepted and rejected plans.

## Incremental build checks

The runtime must rebuild all seven renderer-dependent JNI units when
enabling HWUI. The three View objects provide the renderer. Bitmap, Path,
Shader and ColorFilter use the corresponding HWUI resource finalizers.
With stale software-only objects, destroying a Java bitmap can free pixels
still referenced by a display list. The product checker verifies the
finalizers and bitmap recycling imports in libandroid_runtime.

An all-overlay flip releases the previous framebuffer. When a rotation
holds a mixed scene, gralloc copies the current client target to the
replacement slot and rebinds it below the same overlays. Keep the rotation
and buffer-lock checks in the [hardware probe procedure](../tests/README.md#hardware-composition-and-rotation).

## GPU composition on LAO rev 1.02

Device revision `33f244d8` passed the default full product make, image
checks, e2fsck, ARM64 virtual boot and virtual HWC tests. The recovery
installer verified the previous hashes and changed only system_a.
Boot, recovery, DTBO and vbmeta matched the previous readback. The cold
boot used Android 4.2.2, API 17, at 1080 × 2460 with 480 dpi. The 22
runtime files checked against the development build matched. SurfaceFlinger
reported Mesa 25.0.7, Zink and Turnip on Adreno 650.

### Settings and launcher

The [transition probe](../tests/README.md#opening-settings-and-returning-home)
opened Settings and returned home over ADB. The baseline used three
pairs on the previous image. The flashed GPU build ran three pairs after
boot and six more after rotation testing. Measurements are CRTC framebuffer
ID changes. They do not establish when a touch reached the panel.

| Measurement | Previous build | GPU composition |
| --- | ---: | ---: |
| Open, median client interval | 66.49 ms | 16.62 ms |
| Open, p95 client interval | 116.41 ms | 16.65 ms |
| Home, median client interval | 66.51 ms | 16.63 ms |
| Home, p95 client interval | 66.53 ms | 16.65 ms |
| Client intervals over 25 ms | 25 / 25 | 0 / 221 |
| Last observed DPU change to first client frame on Home, median | 166.24 ms | 80.09 ms |
| CPU layer snapshots per pair | 68 | 1 |

The longest observed client interval was 17.73 ms. The Home boundary
still took 63.25–81.19 ms, outside the consecutive client frame samples.
A stationary primary may hide other plane updates. This measurement
alone cannot assign the entire gap to a particular framework component.
The nine pairs registered 641 new direct presentations, 641 releases,
734 async commits, 9 scaler commits, 9 staged copies and 2631 reused
layers. No commit errors, failed presents or async fallbacks occurred.

An eight-second Trebuchet drag capture tracked the translucent workspace
plane. It recorded 400 changes with a median interval of 16.01 ms and
p95 of 23.00 ms. Its only interval over 25 ms was the initial 99.30 ms
before the first change. Twelve portrait/landscape changes preserved
the Settings, SystemUI and SurfaceFlinger PIDs and the rotation settings.
The sampler found no near-black targets in 22 client frames.

Before flashing, the same graphics binaries passed the panel swatch test
with a 32-bit HWUI app and 16-bit and 32-bit software apps, both normally
and with forced GPU composition. All six checks matched seven colors
and sixteen grays, with 565 quantization tolerance for the 16-bit source.
The Zink memory-fd fix was required for repeated rotation. After the fix
the compositor worker held 10–15 descriptors during the preflash test.

### Power measurements

The USB supply stayed attached at full charge and brightness setting 117.
The nine paired runs averaged 1.812 W across 120 samples. The battery
sensor peaked at 30.8 °C. The separate drag run averaged 2.06 W over
27 samples. The older three-pair capture averaged 1.640 W. Differences
in startup activity and the short windows limit comparisons across boots.

The flashed image also ran a four-window control at full charge in
auto, stage, stage, auto order. Each window included three pairs.
The stage control keeps Adreno client composition and disables both
direct plane import and async submission. The same USB method sampled
each configuration 80 times.

| Mode | USB window means | Pooled mean | CPU snapshots | Home exit to DPU, median |
| --- | --- | ---: | ---: | ---: |
| Auto | 1.705 W, 1.577 W | 1.641 W | 6 | 16.65 ms |
| Stage | 1.778 W, 1.792 W | 1.785 W | 435 | 33.28 ms |

Across all 15 automatic pairs (the first nine plus the six controls),
365 consecutive client intervals stayed below 25 ms. The median Home
entry boundary was 80.09 ms, spanning 46.87–81.66 ms. HWC reported
1074 direct presentations and 15 CPU snapshots. Three live direct
layers remained on the launcher. The 200 USB samples averaged 1.743 W.
The preflash comparison yielded 1.706 W for auto and 1.715 W for stage.
These brief measurements include idle gaps, ADB sampling and the phone's
charging electronics. They cannot establish battery life or an isolated
GPU energy saving.

## Previous HWUI baseline on LAO rev 1.02

The earlier runtime used device revision `6672adc` on the same ARM64
kernel, 1080 × 2460 at 480 dpi. Default make, product and filesystem
checks, ARM64 virtual boot and HWC 1.1 scanout, Recovery dry run and
partition readback passed. The installed libandroid_runtime, gralloc
and hwcomposer hashes match the tested libraries after reboot.
The measurements in this section predate GPU client composition.

### Same legacy gestures across builds

Four pairs of opposing `input swipe` calls over an eight-second capture.
Observe the CRTC on the original software build and the changing
translucent workspace plane on the DPU builds. The probe samples
framebuffer IDs, so the intervals include idle gaps and polling error.
They do not measure finger-to-panel latency. The Settings comparison uses
the CRTC primary in both cases.

| Workload | Intervals | p50 ms | p95 ms | Over 25 ms | Mean USB W |
| --- | ---: | ---: | ---: | ---: | ---: |
| Home, original software composition | 205 | 33.81 | 37.42 | 205 | 2.43 |
| Home, software Views and full DPU | 379 | 16.64 | 16.69 | 12 | 2.12 |
| Home, HWUI and HWC 0.1 | 393 | 16.63 | 16.67 | 2 | 2.12 |
| Home, HWUI and HWC 1.1, run 1 | 393 | 16.63 | 16.66 | 1 | 1.92 |
| Home, HWUI and HWC 1.1, run 2 | 392 | 16.63 | 16.67 | 1 | 2.07 |
| Settings, original | 221 | 16.10 | 33.72 | 17 | — |
| Settings, HWUI and HWC 1.1 | 223 | 16.63 | 19.20 | 11 | — |

Both final launcher runs exceeded 25 ms only from probe start to the first
change. Together they added 786 full DPU commits, 1,235 plane copies
and 1,909 reuses. Software, mixed, failure and timer counters stayed
unchanged during these runs. Enabling DPU composition alone accounts for
most of the change in median home cadence. USB input was sampled 27
times per run with a full battery and brightness 117. These short
plugged-in samples cannot establish battery life or energy savings.

### Timed drags and continuous workloads

API 17's shell swipe sends ACTION_UP at the starting coordinates.
The separate [TimelmSwipe](../tests/framework/TimelmSwipe.java) path
releases at the destination. An early synchronous injector slept 16 ms
after dispatch and produced a Settings p95 of 33.29 ms. Its input period
included app processing. With absolute deadlines each drag lasted 256–257
ms and no dispatch interval exceeded 17 ms. Keep these runs separate
from the legacy comparison.

| Workload | Intervals | p50 ms | p95 ms | Over 25 ms |
| --- | ---: | ---: | ---: | ---: |
| Home, timed drags | 399 | 16.63 | 16.66 | 1 |
| Settings, timed drags | 393 | 16.63 | 16.67 | 3 |
| Animated HWUI Canvas | 361 | 16.63 | 16.65 | 0 |
| Vista GLES 1 | 361 | 16.63 | 16.65 | 0 |
| Vista GLES 2 | 361 | 16.63 | 16.65 | 0 |

The drag captures were eight seconds each. The other three captures
were six seconds each after warm-up. Both GL workers mapped KGSL and
exited with the probe. Canvas logged hardware acceleration. Trebuchet,
SystemUI and Settings loaded libGLES_timelm and recorded display lists.
Settings used an unprivileged renderer. Mixed composition was active
during UI transitions. A 120-event vblank check averaged 16.628 ms
with no interval over 25 ms.

### Regression coverage

* Twelve Settings rotations on the flashed build preserved process IDs
  and restored the original rotation preferences. WindowManager
  acknowledgement took 6–38 ms. Of 42 primary changes, 12 identified a
  software target. None of these reached the near-black threshold.
  The probe cannot score the appearance of a composed panel.
* Three notification shade cycles, screen sleep, wake and the normal
  unlock drag succeeded. No new EGL buffer-lock errors or crashes were
  seen during the cold-boot checks.
* RGB565 and RGBX8888 software tests and the accelerated 32-bit test each
  matched seven colors and sixteen gray levels at the DPU input.
* The application bridge still relies on a single active rendering
  thread per client. Concurrent GL contexts, long-term memory pressure
  and compatibility across arbitrary applications remain unverified.

## Original software baseline

The remaining measurements in this section describe the J-series build.
### Who renders a frame

* The product builds without HWUI. The view hierarchy runs in the application
  and the ordinary Canvas rasterizes on the CPU. A manifest requesting hardware
  acceleration cannot supply a missing renderer. The SystemUI wallpaper selects
  its Canvas path at build time.
* The [loader policy](../compat/graphics/egl-routing.h) chooses one EGL driver
  in a process. The default is libagl. For a controlled GLES trial, choose the
  test application's numeric UID via `debug.timelm.gpu` before starting it.
  Only UIDs 10000 through 19999 with socket access qualify. Stop the process
  and restore the property afterwards. Do not route system processes through
  the app bridge.
* An opted-in 32-bit GLES client talks to an ARM64 worker. The worker runs
  Mesa Zink over Turnip on the Adreno 650. The [window adapter](../gpu/window/window.c)
  rotates three slots, waits for the acquire fence and queues a completed
  frame. The worker uses `glFinish` before handing back a native frame.
  This still serializes the producer and consumer.

### How it reaches the panel

SurfaceFlinger consumes application buffers from BufferQueue. The
[HWC 0.1 module](../hardware/display/hwcomposer.cpp) either promotes the
whole stack or returns every layer to the framebuffer path.

* Up to four eligible layers can use the DPU. The
  [planner](../hardware/display/layers.cpp) checks crops, transforms, blend
  modes and complete opaque coverage. The [backend](../hardware/display/dpu.cpp)
  tests the atomic KMS plan and takes CPU snapshots into the next bank of
  display buffers before committing it. Sharing a GPU render target does not
  remove this copy.
* Otherwise PixelFlinger composites the layers on the CPU and the display
  scans a single RGBX framebuffer with a 1088-pixel stride. Both paths drive
  the same 1080 x 2460 panel. The API 0.1 adapter uses the 60 Hz VSyncThread.
  The nominal refresh budget is 16.67 ms.

### Reproduction

At the Android root, run `device/lge/timelm/tests/app/build canvas`.
Install `out/timelm-canvas.apk`. Leave the navigation
bar visible. Each run requests acceleration and logs the actual Canvas type
with the tag `TimelmCanvas`. Run the following on the phone from the directory
containing the native display probes. Repeat with `fullscreen=true`.

```sh
fullscreen=false
package=org.cyanogenmod.timelm.canvas
am force-stop "$package"
am start -W -n "$package/.CanvasProbe" --ez fullscreen "$fullscreen"
sleep 2
dumpsys SurfaceFlinger | grep timelm
./display-cadence 6
dumpsys SurfaceFlinger | grep timelm
./display-planes
am force-stop "$package"
```

Compare counter differences within one run. The cadence probe polls CRTC
framebuffer IDs. Exclude its first observation, which lacks a preceding frame.
This measures observed scanout changes. It cannot measure input latency, count
identical refreshes or distinguish pauses in a gesture from a dropped frame.

### On-device measurements

Measured on LAO rev 1.02 using system build `3e17b1c`, with the default 480 dpi
and the original kernel. The launcher and Settings trials used four pairs of
opposing ADB swipes over eight seconds. All other windows ran continuously
for six seconds after a two-second warm-up. Values include idle gaps between
gestures. The different workloads are not a GPU speedup benchmark.

| Workload | Observed intervals | Median (ms) | p95 (ms) | Composition |
| --- | ---: | ---: | ---: | --- |
| Trebuchet, horizontal swipes | 228 | 33.81 | 37.41 | CPU |
| Settings, vertical swipes | 221 | 16.10 | 33.72 | CPU |
| Animated Canvas, status visible | 360 | 16.07 | 17.85 | CPU |
| Animated Canvas, status hidden | 360 | 16.64 | 16.66 | Two DPU planes |
| Vista ES 1, fast mode | 360 | 16.64 | 16.66 | Three DPU planes |
| Vista ES 2, fast mode | 360 | 16.64 | 16.65 | Three DPU planes |

For home and Settings the respective increments in the HWC `software` and
`stack` counters were 228/228 and 221/221. There were no extra skip, region,
geometry, DPU commit or hardware error counts. In portrait, all visible
application and wallpaper pixels started at y=75. The non-opaque status bar
alone occupied [0,75). Navigation covered [2316,2460). With no opaque base
under the top band, the coverage sweep rejected the entire stack. Neither
case included rotated RGB565 content, the other stack rejection condition.
The two earlier launcher medians were 33.77 and 33.83 ms.

The same eight-second launcher test on the final system build `2a590b1`
produced 208 observed intervals with a median of 33.82 ms and p95 of
37.40 ms. The software counter rose from 1035 to 1243 and the stack
counter from 989 to 1197. DPU commits stayed at 69, with zero DPU errors.
SurfaceFlinger used 514 CPU ticks and Trebuchet 231 over this interval.
This confirms the previous behavior after the Bluetooth-only runtime change.

The same Canvas APK kept navigation visible and reported
`Canvas.isHardwareAccelerated() == false` in both modes. With the status
bar visible, SurfaceFlinger consumed 369 CPU ticks. Without it the process
consumed 204 ticks, about 45% less. Application CPU ticks changed from 233
to 242. Counts are differences in utime + stime from each process's
`/proc/PID/stat` around the same six-second window, including sampling
overhead. The status-bar test isolates composition eligibility, not the cost
of rendering a particular launcher page. No power saving is inferred.

The ES 2 worker mapped Mesa Gallium and the freedreno Vulkan ICD and held
`/dev/kgsl-3d0`. In four further ES 2/1 start-stop cycles the app worker
exited each time and the parent returned to five open descriptors. This is
a short lifecycle check.

### HWUI feasibility

A separate output overlay compiled `libhwui` and `libandroid_runtime` with
`USE_OPENGL_RENDERER=true`. Force a rebuild of the three JNI objects for
GLES20Canvas, GLES20DisplayList and HardwareRenderer when toggling this
flag. A relink alone reused the stub implementations in the incremental
build. The rebuilt runtime had a dependency on libhwui and 37 imported
uirenderer symbols. These libraries were not installed on the device.

Of 73 distinct GL imports from libhwui, the bridge exported 65 directly.
The other eight were framebuffer discard, QCOM tile begin/end, three debug
marker functions and two debug label functions. The platform GLES wrapper
sits between HWUI and the driver. The optional paths are extension-gated.
Check the advertised extension string against working calls before enabling
them. A symbol match alone cannot demonstrate rendering correctness.

Start the Canvas probe with `--ez egl true` to request the API 17 ES 2
RGBA8888 window configuration. With the default software driver, neither
request matched. With the test UID routed to libGLES_timelm, a normal
window matched and a preserved-swap window did not. HardwareRenderer has
a full-frame retry for this case. Canvas remained software in both runs.
