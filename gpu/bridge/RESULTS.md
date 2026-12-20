# V60 E10.4 validation

On the ARM64 4.19.325 V60 running Android 2.3.7, the client executables
were 32-bit ARM EABI5 linked to Bionic and libGLES_timelm.so. The worker
used EGL 1.5 and Zink over Turnip (Adreno 650, Mesa 25.0.7). The ROM
continued to use PixelFlinger while these offscreen probes ran.

- The build found 145 of 145 GLES/gl.h and 142 of 142 GLES2/gl2.h
  function names in the ARM32 shared library. The APIs overlap.
- Ten rounds each passed the context lifecycle test, ES 1.1 client
  arrays, RGB565 glDrawTexiOES and an ES 2.0 shader. No channel error
  was detected in 4,032 checked triangle pixels per draw. The texture
  test matched 4,096 pixels per round.
- In separate traced sessions, the render workers submitted four and
  two successful IOCTL_KGSL_GPU_COMMAND calls respectively for ES 1.1
  and ES 2.0. Each client sent 48 commands in 22 or 23 batches.
- The ten-round suite also checks shared texture visibility, pbuffer
  switching and error retrieval from intentionally invalid GLSL.

## Power comparison

The V60 stayed connected to USB NCM with the screen off and battery
at full charge. No charger or clock override was applied. A BusyBox
loop sampled the phone's own supply sensors about four times a second.
The reported power is the mean of USB voltage times input current plus
battery voltage times signed BMS discharge current. This is an estimate
of whole-device input including conversion losses. USB power and the
battery gauge have different update periods and unrelated system work
also contributes.

Each active client drew two indexed triangles covering a 720 by 1544
RGBA pbuffer with an alternating color and gradient. The client targeted
60 Hz and checked the changed color every frame. The small-read case
uses one pixel to force completion. The full-read case transfers
4,446,720 bytes per frame across the bridge. Each active stage runs
for 44 seconds with about 40 seconds sampled. Other phases have about
22 seconds of samples. The first run used the initial load harness.
The second used the expanded API and introspection tests.

| Phase | First mean W | Second mean W | Peak GPU °C | Peak battery °C |
| --- | ---: | ---: | ---: | ---: |
| Listener off | 1.210 | 1.186 | 33.1 | 28.7 |
| Idle listener | 1.151 | 1.182 | 32.7 | 28.7 |
| Client holding an EGL context | 1.187 | 1.187 | 32.7 | 28.7 |
| Draw and read one pixel | 1.281 | 1.311 | 33.5 | 28.7 |
| Draw and read full RGBA | 1.647 | 1.659 | 35.4 | 28.9 |
| Client released, listener idle | 1.207 | 1.193 | 33.8 | 28.9 |
| Listener off again | 1.220 | 1.219 | 33.1 | 28.9 |

Relative to the mean of the two off phases in each run, one-pixel
readback added about 0.07–0.11 W. Full-frame readback added about
0.43–0.46 W. Idle deltas were within the variation of the test. Full
readback's 95th-percentile input samples reached 3.14 and 3.00 W even
though the mean was much lower.

Both active workloads completed 2,641 frames per run in about 44.015 s.
The client recorded no missed pacing deadlines. Those are offscreen
completion counts without SurfaceFlinger, gralloc, panel output or a
game workload. The test cannot establish unplugged battery life,
suspend behavior or sustained thermal performance. Retain small reads
for validation and prioritize shared buffers for the window path.
