# E10.4 offscreen client

This directory tests a native Android 4.0.4 program linked against
`libGLES_timelm.so`. It runs with the ROM's 32-bit /system/bin/linker and
Bionic. A separate ARM64 service uses the [E10.3 Mesa backend](../README.md).
No library is installed into /system. No start-up service, egl.cfg, gralloc,
SurfaceFlinger, power policy or kernel change is needed.

## Build

Start with the [Mesa build](../README.md) on the CM10 build server.
Keep OUT and SYSROOT exported as absolute paths. Set CM10 to the source
root, CM10_PRODUCT to the built timelm product (including obj/lib), and
CM10_ROOTFS to the legacy Linux chroot used for CM10. The client build
uses bubblewrap, the tree's arm-linux-androideabi 4.4.x compiler and the matching
Android 4.0.4 CRT objects. The host also needs binutils for the ELF checks.

```sh
cd device/lge/timelm/gpu
export CM10="$(cd ../../../.. && pwd)"
export CM10_PRODUCT="$HOME/build/cm10-timelm/out/target/product/timelm"
export CM10_ROOTFS="$HOME/build/cm7-env/rootfs"
export OUT="$PWD/.out"
export SYSROOT="$OUT/root"
./bridge/package
```

The archive is `$OUT/timelm-e104.tar.gz`. Use the existing authenticated
USB adb bridge. On the adb host, from the same gpu directory, run

```sh
./test-adb.py .out/timelm-e104.tar.gz --bridge --rounds 10
```

For a separate power run, use a fresh output directory. Leave the screen
off and the USB cable in place. Keep the other radios and background
workloads unchanged throughout the comparison.

```sh
./test-adb.py .out/timelm-e104.tar.gz --bridge --power .out/power-run
python3 bridge/power.py .out/power-run/power.csv
```

The helper verifies the test archive on the phone. It removes its private
directory when finished. The power sequence takes about 3.5 minutes after
the correctness checks. All timings use the device's monotonic clock.

## Protocol

1. The listener uses a private AF_UNIX SOCK_SEQPACKET socket and checks
   peer credentials. It starts a worker per connection. The listening
   process never initializes EGL or touches KGSL.
2. The worker passes a sealed-size memfd over SCM_RIGHTS. Each half is
   8 MiB, one for batched commands and one for replies. Each command has
   a fixed-width header and an optional inline payload. The server takes
   a snapshot on submission. Tickets and replies carry a serial number.
3. EGL configs, contexts and pbuffers have session-local integer handles.
   `eglMakeCurrent` changes the server binding and the client array state.
4. The generator reads both Android 4.0.4 GLES headers. It derives typed
   encoders and decoders for scalar and vector calls. A wire version
   computed from the command definitions and generated decoder checks
   client and worker compatibility. Always deploy both from one archive.
5. The client snapshots enabled CPU arrays at draw time, preserves VBO
   offsets and submits copied indices, texture data and shader text.
   A query, finish, readback or EGL call flushes pending work.
6. The arm64 process executes Mesa calls and returns data through the
   reply region. No ARM32 pointer is dereferenced as an ARM64 address.

The CM10 symbol check covers the functions declared by GLES/gl.h and
GLES2/gl2.h. It checks exported names. The on-device suite exercises
selected behavior, including fixed-function arrays, RGB565 sprites,
GLSL ES 100, negative shader compilation, VBOs, uniforms, indexed drawing,
pixel readback, two shared contexts and distinct pbuffers. There is no
claim of GLES conformance.

## Test boundaries

This is a same-UID, trusted native test transport, with one rendering
thread per client process. Keep the working directory private. The
service is not a general boundary for untrusted apps. A fresh connection
is required after worker loss. Client array data and shader/texture
payloads must fit the bounded transport. The prototype supports up to 255
handles per EGL object kind, eight texture coordinate sets and 16 vertex
attributes. A context can mirror up to 8 MiB of uploaded element buffers,
including bookkeeping. Mixed draws need a known contiguous range of indices
in that context. Updating an EBO through another shared context is untested.
General
extension forwarding, variable-length GL state queries and the full
range of pixel formats need further work. The renderer and version strings
identify the backend.

The [separate window test](../window/README.md) exercises CM10's system
loader, a real SurfaceView, gralloc copies and KMS scanout in one test
APK. Its display costs are outside the scope of this offscreen suite.
[E10.6](../window/DIRECT.md) adds direct gralloc import with synchronous
completion. Explicit fence hand-off remains open.

See the [on-device validation and power measurements](RESULTS.md) for
the tested workload, timing, transfer costs and limits of the results.
