# E10.7 · LG V60 compatibility and power

Device: timelm, CM7 Android 2.3.7 (API 10), 32-bit Bionic applications,
64-bit KGSL worker, Mesa 25.0.7 Zink on Turnip Adreno 650. Tested over
USB adb with the [temporary triple-buffer trial](APPS.md). No APK was
modified. No boot image or system partition was flashed.

## Measurements

| App and scene | Path | Seconds | Frames | FPS | p95 ms | Mean W | Peak GPU °C | Peak cell °C |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Arity 1.27, result screen | Canvas | 21.50 | — | — | — | 1.362 | 34.2 | 29.8 |
| Gears ES2 v7, portrait | ES2 565 | 21.25 | 1102 | 51.86 | 23.37 | 2.149 | 38.9 | 30.5 |
| Gears ES2 v7, landscape | ES2 565 | 21.82 | 1231 | 56.42 | 16.82 | 2.237 | 39.3 | 30.3 |
| glTron 1.1.2, attract loop | ES1 565 | 21.76 | 1195 | 54.92 | 41.48 | 2.647 | 39.3 | 29.4 |
| glTron 1.1.2, play and restart | ES1 565 | 21.08 | 1140 | 54.08 | 41.54 | 2.636 | 39.3 | 29.4 |
| Replica Island 1.4, Memory 001 | ES1 565 | 21.32 | 1197 | 56.14 | 16.81 | 2.581 | 38.9 | 29.4 |
| Shattered Pixel Dungeon 0.9.3c, first floor | ES2 565 | 21.34 | 1108 | 51.92 | 21.82 | 2.398 | 38.5 | 29.8 |
| Freebloks 1.0.0, scrolling piece rack | ES1 RGBX | 20.80 | 243 | 11.68 | 109.96 | 2.881 | 40.5 | 30.0 |

Each GL sample used the three slots of a single surface. Worker teardown
confirmed three imported buffers and zero presentation readbacks in each
measured session. FPS counts successful render completions after glFinish
and KGSL cache synchronization divided by the telemetry time span.
The p95 column describes gaps between those completions. Actual panel
presentation, dropped frames in SurfaceFlinger and input latency need
separate instrumentation. CM7 still composites in software and scales the
720 × 1544 content area to the panel. The independent navigation strip stays
outside this window.

For each scene there were 86–90 samples at roughly 4 Hz, matched by boot
time. Panel brightness setting stayed at 146. Mean power is the average
of USB input V × A plus battery V × signed discharge A. The estimate
includes the display, CPU, radios, USB, conversion losses and GPU. The
static calculator is a reference with different content. These short runs
cannot establish sustained thermal behavior or battery life. The
[earlier same-scene comparison](DIRECT-RESULTS.md) covers buffer counts.
This run did not compare the same game in two-buffer mode.

## Functional checks and caveats

* Arity returned 3 for 1 + 2. Its calculator screen had no GPU worker frames.
  The optional 3D graph was not tested.
* Gears rendered all three moving gears and the FPS display in both final
  orientations. An early capture during the initial tests showed a cropped
  view. It did not recur in the two final cold starts.
* glTron accepted touch input, started races and displayed collisions and
  scores. The play sample included transitions after a loss. Mesa warned
  that smoothLines was unavailable. Line quality may differ.
* Replica Island proceeded through difficulty selection and multiple
  dialogue transitions into Memory 001. The sample covers continuous
  rendering at the start of the level, with the player stationary.
  The introduction stops rendering behind the dialogue activity, so its
  mixed window was excluded.
* Shattered Pixel Dungeon loaded the warrior, moved on the first floor,
  and resumed a save. The EBO fix restored Chinese captions on the title,
  save and in-game screens. The measured scene is an active floor view
  without continuous input. The stock software path failed to launch the
  GLES2 game after detaching the trial.
* Freebloks selected a 10-bit multisample configuration before filtering.
  Its subsequent ETC1 upload failed until CM7's decoder was used. The
  installed boot image also needed a temporary loopback hosts alias and
  RLIMIT_NICE 20 on the game process. The local game then reached Blue's
  turn with a textured board. The sample repeatedly swiped the piece rack.
  Its session issued 2,193,256 batches for 529 rendered frames including
  startup. Frequent synchronous error checks merit profiling. No full match
  or network play was tested. The equivalent device-tree boot changes
  still need validation in a newly built image.

## Rotation and regressions

With the original rotation effect enabled, launching glTron from portrait
produced 36 of 750 KMS samples with a majority of bright green points.
All 684 points were simultaneously green on both the RAM front and the
display in the worst sample of each stream. With CM7's rotation animation
disabled, the same software transition produced zero green points over
64 observed flips. Triple-buffer glTron (portrait to landscape, 111 flips)
and Pixel Dungeon (landscape to portrait, 132 flips) also had zero
green points in 750 samples each. The persistent property was applied
on the running handset and the framework restarted.

The ARM32 offscreen suite passed 10 rounds, including the client-array
draw with an updated EBO and nonzero offset. The direct ashmem test passed
eight alternating pixel patterns at 720 × 1544, 1544 × 720 and 720 × 1435
in both RGB565 and RGBA8888. The temporary EGL bind was also detached
with a live reference to the software library, followed by another app UID.
The reference retained the original software library hash.
