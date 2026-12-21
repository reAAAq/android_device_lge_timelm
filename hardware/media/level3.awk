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
# KitKat queries the initial output port to write the MP4 track header.
# Start both ports at VGA so the output allocation also fits a full IDR.
/mVideoWidth\(176\)/ { sub("176", "640"); width++ }
/mVideoHeight\(144\)/ { sub("144", "480"); height++ }
/mAVCEncLevel\(AVC_LEVEL2\)/ {
    sub("AVC_LEVEL2", "AVC_LEVEL3")
    init++
}
{
    gsub("createSoftOMXComponent", "createTimelmEncoder")
    print
}
END { if (table != 1 || init != 1 || width != 1 || height != 1) exit 1 }
