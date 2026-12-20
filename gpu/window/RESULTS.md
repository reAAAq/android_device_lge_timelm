# V60 window validation

Tested on the timelm CM7 2.3.7 engineering build over USB. Only the
temporary EGL directory mount and the dedicated test app were used.
See the [procedure](README.md) for the setup and removal steps.

## Path and lifecycle

- The ARMv7 JNI library depends on the ROM's libEGL, libGLESv1_CM and
  libGLESv2. The app process mapped libGLES_timelm.so and
  gralloc.timelm.so. Both GLES contexts identified the renderer as
  Zink on Vulkan 1.3, Turnip Adreno 650. The ARM64 worker mapped
  libvulkan_freedreno.so and opened /dev/kgsl-3d0.
- Separate two-second ioctl traces of the worker showed 127 successful
  KGSL GPU_COMMAND submissions for the ES 2 landscape scene and 131 for
  the ES 1 portrait scene. No failed GPU_COMMAND was observed in either
  trace. Submission count depends on the workload and is distinct from fps.
- Initial rotation tests caught stale Surface::query dimensions. CM7
  refreshes the cached width and height on dequeue. After the fix, all
  eight consecutive orientation switches across both APIs posted a frame
  with the expected geometry. The windows were 720 × 1544 or 1544 × 720,
  in RGBA8888 with pixel stride equal to width. The active KMS framebuffer
  was 1080 × 2460 XRGB8888 with a 4352-byte pitch. Read-only captures
  showed the two scenes, text overlay and separate navigation strip.
- Home and screen off both released the worker. The listener retained no
  KGSL descriptor and GPU busy returned to zero. Reopening the activity
  and unlocking created new workers. A fresh scanout after unlock showed
  the ES 2 scene and 30 fps. A static frame held the context and stopped
  scheduling draws. Across both corrected test runs the app logged 12,992
  successful swaps with no further geometry rejection. These counts track
  submissions to the window queue and do not measure panel refresh.
- After removal the original EGL directory contained only
  libGLES_android.so. The [offscreen suite](../bridge/README.md)
  passed ten rounds with the updated bridge.

## Power with the display on

The Vista app targeted 30 fps with a 33 ms callback interval. Recorded
one-second rates ranged from 29 to 31 fps. The USB-connected V60 was at
full charge. The requested panel brightness stayed at 146. The device
reported a constant zero in actual_brightness, so the test checked the
power service's bright-screen state and used the brightness setting.
Each portrait scene used about 20 s static, 40 s animated, then 20 s
static again. The six phases produced 647 supply samples. The static
scene holds its initial frame with the EGL context alive.

| Scene | Static before W | Animated W | Static after W | Delta W | Animated p95 W | GPU busy | Peak GPU °C |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| ES 2 shader | 1.450 | 2.552 | 1.375 | +1.139 | 3.793 | 6.98% | 40.5 |
| ES 1 triangle | 1.334 | 2.416 | 1.354 | +1.072 | 3.484 | 2.08% | 40.1 |

Delta uses the mean of the two static phases for each scene. Whole-device
input is estimated from USB voltage times input current plus battery
voltage times signed discharge current. Battery temperature peaked at
30.5 °C. The USB and battery sensors update at different rates. Pixel
content, CPU work, readback, copies, composition and panel output all
contribute. The test cannot isolate GPU rail power, sustained game
performance or unplugged battery life.

One 720 × 1544 RGBA frame contains 4,446,720 bytes. At 30 fps a single
full-frame transfer is about 133 MB/s, before the additional gralloc copy
and software composition. Shared buffer import and synchronization are
the next performance experiments. The trial establishes the window path
for Vista only. General game compatibility and GPU composition remain open.
