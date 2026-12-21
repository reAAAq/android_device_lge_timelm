// SPDX-License-Identifier: Apache-2.0
#pragma once
// Private request/reply protocol. No file paths, sensor IDs or variable
// lengths from clients. Each response is one tightly packed NV21 image.
enum {
    PREVIEW_W = 640,
    PREVIEW_H = 480,
    PHOTO_W = 1920,
    PHOTO_H = 1440,
    PREVIEW_BYTES = PREVIEW_W * PREVIEW_H * 3 / 2,
    PHOTO_BYTES = PHOTO_W * PHOTO_H * 3 / 2,
    PREVIEW = 'P',
    PHOTO = 'J'
};
#define CAMERA_SOCKET "timelm_cam"
