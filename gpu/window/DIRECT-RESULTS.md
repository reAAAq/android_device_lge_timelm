# E10.6 V60 measurements

## Validation on CM7 2.3.7

- The [native check](check-native.c) rendered eight alternating split
  colors per orientation. It compared all visible pixels in a separate
  CPU mapping of the same ashmem object, including the padded landscape
  case. Both dimensions passed.
- The first landscape test exposed a stale 720 × 1544 SurfaceView layer
  behind a 1544 × 720 activity. The size latch fixed this. Eight successive
  rotations validated the activity, layer dimensions, renderer and queue.
- [Static output comparison](check-scanout) matched all 10,627,200 bytes
  of each 1080 × 2460 KMS capture in both orientations for both APIs.
  The check includes CM7 composition and the navigation strip.
- An early version incorrectly treated ashmem as a semaphore-exportable
  dma-buf. After the Zink fix the worker's fd count stayed constant across
  each phase at 6 for readback, 8 for direct and 9 for triple. The fixed
  runs logged no Mesa errors. Screen off released the render worker and
  GPU busy returned to zero. Resume created a new worker, imported three
  buffers and presented the animated scene again.
- The updated service passed ten rounds of the E10.4 offscreen suite.
  The temporary bind mount, test app, scratch files and worker were removed.

## Foreground comparison

The [comparison script](compare) recorded 1,255 samples on one V60 connected
to USB with the panel setting fixed at 146. Power is estimated whole-device
input, USB voltage times current plus battery voltage times signed discharge
current. The sensors are asynchronous. The two-buffer control runs used the
E10.5 readback path in the updated worker, with the same APK as direct mode.
A separate trial used three buffers. All runs used portrait 720 × 1544.

The app measured intervals between completed swaps after a 2.5 s warmup.
Swap rate does not measure unique panel refreshes or input latency.
Each paced number is the mean of two runs with 19–20 s of power sampling
each. The last column gives the 95th percentile of the frame interval in
each run, in ms. Lower is better for this column.

| Scene | Mode | Power W | Swaps/s | mJ/swap | Interval p95 A / B |
| --- | --- | ---: | ---: | ---: | ---: |
| ES 2 shader | Copy | 2.428 | 29.64 | 81.90 | 34.15 / 34.39 |
| ES 2 shader | Direct | 2.275 | 29.26 | 77.75 | 52.51 / 34.06 |
| ES 2 shader | Triple | 2.394 | 29.87 | 80.17 | 33.97 / 33.90 |
| ES 1 triangle | Copy | 2.404 | 29.76 | 80.79 | 34.53 / 34.10 |
| ES 1 triangle | Direct | 2.313 | 29.30 | 78.94 | 57.55 / 56.49 |
| ES 1 triangle | Triple | 2.240 | 29.78 | 75.20 | 33.51 / 33.46 |

Removing the app's frame delay gave these short runs, with about 11.5 s
of power samples per mode.

| Scene | Mode | Power W | Swaps/s | Interval p95 ms | Peak GPU °C |
| --- | --- | ---: | ---: | ---: | ---: |
| ES 2 shader | Copy | 3.463 | 54.36 | 25.15 | 44.8 |
| ES 2 shader | Direct | 3.060 | 52.14 | 33.27 | 44.4 |
| ES 2 shader | Triple | 3.339 | 54.05 | 25.19 | 44.0 |
| ES 1 triangle | Copy | 3.528 | 54.11 | 25.40 | 45.5 |
| ES 1 triangle | Direct | 3.052 | 54.63 | 25.27 | 44.0 |
| ES 1 triangle | Triple | 3.158 | 54.76 | 25.27 | 43.6 |

The worker counted 4,444 presentation readbacks in the controls. The
4,449 direct and 4,482 triple frames used zero presentation readbacks.
Counts include warmup. Battery temperature peaked at 31.5 °C.

Double buffering lowered average power in both scenes but produced more
long intervals. Three buffers restored consistent pacing at the cost of
another 4,448,256-byte portrait allocation and potentially deeper queuing.
It is the better candidate for further testing. The ES 2 triple runs
averaged 2.303 and 2.486 W, so the small mean difference from copy is
within the observed run-to-run variation. These results do not establish a
general FPS improvement, game compatibility or unplugged battery life.
