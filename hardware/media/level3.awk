# SPDX-License-Identifier: Apache-2.0
# Build a second copy of the platform's AVC component in intermediates.
# Keep Google's module unchanged. KitKat caps its public table at level 2
# for old CPUs, below the 36000 macroblocks/s required for VGA at 30fps.
/^    \{ OMX_VIDEO_AVCLevel2,  AVC_LEVEL2 \},/ {
    print
    print "    { OMX_VIDEO_AVCLevel3,  AVC_LEVEL3 },"
    table++
    next
}
# Output ports are created at the component's default 176x144 size.
# A noisy VGA IDR can exceed the resulting 38016 byte buffer.
/kInputBufferSize > 31584/ {
    gsub("31584", "(640 * 480 * 3 / 2)")
    size++
}
/mAVCEncLevel\(AVC_LEVEL2\)/ {
    sub("AVC_LEVEL2", "AVC_LEVEL3")
    init++
}
{
    gsub("createSoftOMXComponent", "createTimelmEncoder")
    print
}
END { if (table != 1 || init != 1 || size != 1) exit 1 }
