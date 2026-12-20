// SPDX-License-Identifier: Apache-2.0
#ifndef TIMELM_HANDSET_INPUT_H
#define TIMELM_HANDSET_INPUT_H
#include "capture.h"
#include <string.h>

namespace android_audio_legacy {
using android::Mutex;
using android::AudioRecord;
class HandsetInput : public AudioStreamIn {
    Mutex guard;
    timelm_input *capture;
    bool muted, routed;
    const unsigned rate;
    void stop() {
        if (timelm_capture_close(capture)) ALOGE("Cannot restore handset controls");
        capture = NULL;
    }
public:
    status_t addAudioEffect(effect_handle_t) { return INVALID_OPERATION; }
    status_t removeAudioEffect(effect_handle_t) { return INVALID_OPERATION; }
    HandsetInput(unsigned hz, bool silent)
        : capture(NULL), muted(silent), routed(true), rate(hz) {}
    ~HandsetInput() { standby(); }
    uint32_t sampleRate() const { return rate; }
    size_t bufferSize() const { return rate / 50 * 2; }
    uint32_t channels() const { return AudioSystem::CHANNEL_IN_MONO; }
    int format() const { return AudioSystem::PCM_16_BIT; }
    status_t setGain(float) { return INVALID_OPERATION; }
    unsigned int getInputFramesLost() const { return 0; }
    status_t standby() {
        Mutex::Autolock lock(guard);
        stop();
        return NO_ERROR;
    }
    void setMuted(bool value) {
        Mutex::Autolock lock(guard);
        muted = value;
        if (muted) stop();
    }
    ssize_t read(void *buffer, ssize_t bytes) {
        if (!buffer || bytes <= 0 || (bytes & 1) || (size_t)bytes > bufferSize())
            return BAD_VALUE;
        Mutex::Autolock lock(guard);
        if (muted || !routed) {
            memset(buffer, 0, bytes);
            usleep((bytes / 2) * 1000000ULL / rate);
            return bytes;
        }
        if (!capture) capture = timelm_capture_open();
        if (!capture) {
            int rc = -errno;
            usleep(20000);
            return rc;
        }
        const unsigned ratio = TIMELM_RATE / rate;
        int16_t raw[TIMELM_PERIOD];
        ssize_t rc = timelm_capture_read(capture, raw, bytes * ratio);
        if (rc != (ssize_t)(bytes * ratio)) {
            stop();
            return rc < 0 ? rc : -EIO;
        }
        int16_t *out = static_cast<int16_t *>(buffer);
        for (int i = 0; i < bytes / 2; ++i) {
            int sum = 0;
            for (unsigned j = 0; j < ratio; ++j)
                sum += raw[i * ratio + j];
            out[i] = sum / (int)ratio;
        }
        return bytes;
    }
    status_t setParameters(const String8& pairs) {
        AudioParameter params(pairs);
        int route;
        if (params.getInt(String8(AudioParameter::keyRouting), route) == NO_ERROR) {
            Mutex::Autolock lock(guard);
            routed = route == AudioSystem::DEVICE_IN_BUILTIN_MIC;
            if (!routed) stop();
            if (!routed && route) return BAD_VALUE;
        }
        return NO_ERROR;
    }
    String8 getParameters(const String8&) { return String8(); }
    status_t dump(int, const Vector<String16>&) { return NO_ERROR; }
};
}
#endif
