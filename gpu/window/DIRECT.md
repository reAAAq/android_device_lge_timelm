# E10.6 · Shared CM7 window buffers

This describes the historical CM7 experiment. See the [CM9 display
path](../../docs/cm9/README.md#runtime-design) for the current allocation strategy
and [validation](../../docs/cm9/VALIDATION.md) for the native-resolution tests.

## Scope

The opt-in native path eliminates the presentation readback and row copy
between the GPU and CM7's window queue. SurfaceFlinger still composes in
software and the existing display code still scales and paints the physical
framebuffer. The 720 × 1544 RGBA window contains 4,446,720 visible bytes.
At 30 fps this saves about 133 MB/s of readback payload plus the subsequent
copy of that payload. This calculation excludes cache traffic and scanout.

## Ownership

1. The client dequeues and locks a CM7 RGBA8888 gralloc buffer before drawing.
   It checks the one-fd, six-int handle layout, the magic and zero offset.
   Each slot retains a reference to its native buffer to prevent reuse of
   the same address for an unrelated object.
2. First use sends one fd over the existing same-UID SOCK_SEQPACKET channel.
   The service accepts only an isolated import ticket with one SCM_RIGHTS fd.
   It validates the page-rounded ashmem extent, linear stride and 8 MiB cap.
3. The private surfaceless DRI path uses the fd import interface to describe a
   linear ABGR8888 image. The actual backing is Android ashmem. During image
   creation a thread-local hook registers the mapped span with KGSL using
   USER_MEM_TYPE_ADDR. Turnip owns the resulting GPU handle. Ordinary Mesa
   processes have no worker hooks. Each slot gets a separate EGL surface.
4. Zink excludes these ashmem images from dma-buf semaphore export. The
   worker calls glFinish and invalidates the KGSL cache before acknowledging
   the frame. Only then can the client queue it, acquire the next slot and
   rebind its surface. Reused slots travel by index. No native fences are
   passed. The first implementation is intentionally synchronous.
5. Unbinding cancels any outstanding dequeue. Destruction drops the retained
   buffer references, EGL surfaces and worker mappings. A failed native
   import aborts that test surface to keep fallback out of the counters.

A6xx requires a 64-byte linear pitch and space for four-row blocks.
Portrait already meets both requirements. For landscape the client
queues one cleared 1544 × 720 buffer so CM7 can latch the true layer
size at rotation, requests a 1552 × 720 allocation and crops to the
original 1544 visible columns. This transition includes a CPU clear,
with no copy of a rendered frame. The direct path here covers the
trusted Vista GLES 1.1 and 2.0 RGBA8888 scenes only. Arbitrary sizes,
multi-threaded contexts, general game behavior and explicit fences
are outside the test.

## Run

Use the [staging instructions](README.md). The archive ships a private
Mesa runtime. It needs all three patches in the device tree. Do not
mix its libraries with an earlier worker, even when the protocol matches.
Use a fresh activity for each mode. After a trial, return Home and run
`/bin/sh ./trial stop` from the staging directory before starting another.

| Trial argument | Presenter | Queue |
| --- | --- | --- |
| `start copy` | Pbuffer readback and CPU row copy | CM7 default |
| `start direct` | GPU render to gralloc ashmem | CM7 default |
| `start triple` | GPU render to gralloc ashmem | Three buffers |

The test marker lives in the root-owned staging directory and is read
at window creation. An existing CM7 queue can grow but cannot shrink.
Stop the trial before switching away from three buffers.

Run the optional isolated shared-pixel probe from an adb shell in
`/data/local/tmp/timelm-e105` with no active trial.

```sh
export HOME="$PWD" XDG_RUNTIME_DIR="$PWD" VK_DRIVER_FILES="$PWD/turnip.json"
export EGL_PLATFORM=surfaceless MESA_LOADER_DRIVER_OVERRIDE=zink MESA_SHADER_CACHE_DISABLE=true
./ld-linux-aarch64.so.1 --library-path . ./check-native
```

For timing and supply telemetry use an unlocked phone, stable brightness
and the same USB connection. The two-buffer sequence runs readback,
direct, direct, readback for each API followed by uncapped draws.
The separate triple sequence runs two paced scenes and one uncapped
scene per API. Each invocation overwrites power.csv and compare.log.
Collect the first set before starting another trial.

```sh
# On the host, from gpu/. Set run to a fresh local directory for each trial.
run=.out/comparison
mkdir -p "$run"
adb shell 'cd /data/local/tmp/timelm-e105 && /bin/sh ./compare >compare.log 2>&1 && tail -1 compare.log'
for f in power.csv compare.log server.log; do
    adb pull "/data/local/tmp/timelm-e105/$f" "$run/"
done
python3 window/compare.py "$run"
```

For a pixel-level check, use `/bin/sh ./check-scanout` in the active
trial directory while unlocked. The script briefly presents both static
scenes in both orientations and compares each pair of tightly packed KMS
frames. It checks foreground activity and mode before each capture and
deletes the raw files on exit. The output includes a hash of each match.

The validator checks acquisition count, presentation mode, sample coverage,
frame interval totals and constant brightness. An FD count change within
a measured phase aborts the device script. The unpaced test removes the
app timer, leaving GPU completion, buffer availability and composition in
the timing. See [the device measurements](DIRECT-RESULTS.md).
