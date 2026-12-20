# Hardware probes

Run only on an engineering boot of timelm. Build the Java tests against
the private CM7 framework and package classes.dex with the platform dx.
Start each class with app_process and pass the JAR in CLASSPATH. Run
TimelmScreen separately, after the sensor test. TimelmWifi toggles
the radio and counts scan results. It does not join a network.

## GPU and decoder

Build kgsl.c, venus.c and vidc.c separately with the ARM32 CM7 static
Bionic toolchain. The latter also builds on AArch64 Linux with modern
V4L2 headers. The phone requires its matching firmware, read/write
access to /dev/kgsl-3d0, /dev/video32 and /dev/ion, and an engineering
shell. Keep the character devices private to the test. The ION heap
and plane metadata are specific to the downstream Qualcomm kernel.

Generate a single Annex B IDR frame on the host.

```sh
ffmpeg -f lavfi \
  -i 'color=black:s=384x256,drawbox=x=192:y=0:w=192:h=256:color=white:t=fill' \
  -frames:v 1 -pix_fmt yuv420p -c:v libx264 -profile:v baseline \
  -preset ultrafast -x264-params keyint=1 -f h264 bars.264
```

Copy the clip and the three executables into a temporary directory.
Run the following on the phone.

```sh
./cm7-kgsl
./cm7-venus
timeout 10 ./cm7-vidc bars.264
```

The KGSL test creates and destroys a context. The format test lists the
Venus queues. The decode test submits the IDR several times and checks
the first NV12 frame using the returned stride. All 98,304 luma samples
must be within three levels of 16 on the left and 235 on the right. It
does not test chroma, seeking, sustained playback or Stagefright.
