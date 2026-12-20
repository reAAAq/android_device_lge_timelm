// SPDX-License-Identifier: Apache-2.0
// Only the extra 4.19 V4L2 UAPI fields needed by the CM7 ARM32 probe.
// Use the existing Bionic ioctl definitions and its 32-bit timeval.
#ifndef V4L2_CAP_VIDEO_CAPTURE_MPLANE
#define V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE 10
#define V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE 9
#define V4L2_PIX_FMT_H264 v4l2_fourcc('H', '2', '6', '4')
#define V4L2_BUF_FLAG_ERROR 0x0040
struct v4l2_plane {
    uint32_t bytesused, length;
    union { uint32_t mem_offset; unsigned long userptr; int32_t fd; } m;
    uint32_t data_offset, reserved[11];
};
struct v4l2_pix_format_mplane {
    uint32_t width, height, pixelformat, field, colorspace;
    struct { uint32_t sizeimage, bytesperline; uint16_t reserved[6]; } plane_fmt[8];
    uint8_t num_planes, flags, encoding, quantization, xfer_func, reserved[7];
};
typedef char check_plane[(sizeof(struct v4l2_plane) == 60) ? 1 : -1];
typedef char check_buffer[(sizeof(struct v4l2_buffer) == 68) ? 1 : -1];
typedef char check_format[(sizeof(struct v4l2_format) == 204) ? 1 : -1];
#endif
