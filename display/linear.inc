// SPDX-License-Identifier: Apache-2.0
// Included in gralloc_alloc after the stock format and stride calculation.
// Keep the logical dimensions unchanged for Layer::lockPageFlip.
if ((usage & TIMELM_LINEAR_USAGE) && !(usage & GRALLOC_USAGE_HW_FB)) {
    if (w<1 || h<1 || w>4096 || h>4096 ||
        (format!=HAL_PIXEL_FORMAT_RGB_565 && format!=HAL_PIXEL_FORMAT_RGBA_8888 &&
         format!=HAL_PIXEL_FORMAT_RGBX_8888)) return -EINVAL;
    stride=linear_stride(w,bpp);
    size=stride*linear_rows(h)*bpp;
}
