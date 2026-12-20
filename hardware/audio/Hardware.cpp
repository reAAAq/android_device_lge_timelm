// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "TimelmAudio"
#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <hardware_legacy/AudioHardwareBase.h>
#include <media/AudioRecord.h>
#include <utils/Log.h>
#include <utils/threads.h>
#include "primary.h"
#include "HandsetInput.h"

namespace android_audio_legacy {
using android::Mutex;
using android::AudioRecord;

class PrimaryStream : public AudioStreamOut {
    Mutex lock;
    timelm_output out;
    uint32_t route;
    unsigned int writes, failures, opens;
    int lastError;

    void stop() {
        int rc = timelm_close(&out, 0);
        if (rc < 0) {
            lastError = rc;
            ++failures;
            ALOGE("Cannot release primary output (%d)", rc);
        }
    }
public:
    PrimaryStream() : route(AudioSystem::DEVICE_OUT_SPEAKER), writes(0),
                      failures(0), opens(0), lastError(0) {
        out.pcm = out.control = out.afe = -1;
        out.route = 0;
        out.underruns = 0;
    }
    ~PrimaryStream() { standby(); }
    uint32_t sampleRate() const { return TIMELM_RATE; }
    size_t bufferSize() const { return TIMELM_FRAME * TIMELM_PERIOD; }
    uint32_t channels() const { return AudioSystem::CHANNEL_OUT_STEREO; }
    int format() const { return AudioSystem::PCM_16_BIT; }
    uint32_t latency() const { return TIMELM_PERIOD * TIMELM_PERIODS * 1000 / TIMELM_RATE; }
    status_t setVolume(float, float) { return INVALID_OPERATION; }
    status_t getRenderPosition(uint32_t *) { return INVALID_OPERATION; }

    ssize_t write(const void *buffer, size_t bytes) {
        Mutex::Autolock guard(lock);
        if (!bytes || bytes > bufferSize() || bytes % TIMELM_FRAME)
            return BAD_VALUE;
        int rc = 0;
        if (route != AudioSystem::DEVICE_OUT_SPEAKER) {
            rc = -ENODEV;
        } else if (out.pcm < 0) {
            rc = timelm_open(&out);
            if (!rc) ++opens;
        }
        if (!rc) rc = timelm_write(&out, buffer, bytes);
        if (rc < 0) {
            if (rc != lastError) ALOGE("Primary playback failed (%d)", rc);
            lastError = rc;
            ++failures;
            stop();
            // Pace the mixer when the physical device is offline.
            usleep(bytes * 1000000ULL / (TIMELM_FRAME * TIMELM_RATE));
        } else {
            lastError = 0;
            ++writes;
        }
        return rc;
    }
    status_t standby() {
        Mutex::Autolock guard(lock);
        stop();
        return NO_ERROR;
    }
    status_t setParameters(const String8& pairs) {
        AudioParameter params(pairs);
        String8 key(AudioParameter::keyRouting);
        int requested;
        if (params.getInt(key, requested) == NO_ERROR) {
            Mutex::Autolock guard(lock);
            route = requested;
            if (route != AudioSystem::DEVICE_OUT_SPEAKER) {
                stop();
                if (route != 0) return BAD_VALUE;
            }
            params.remove(key);
        }
        return params.size() ? BAD_VALUE : NO_ERROR;
    }
    String8 getParameters(const String8& keys) {
        Mutex::Autolock guard(lock);
        AudioParameter params(keys), answer;
        String8 key(AudioParameter::keyRouting), value;
        if (params.get(key, value) == NO_ERROR)
            answer.addInt(key, route);
        return answer.toString();
    }
    status_t dump(int fd, const Vector<String16>&) {
        Mutex::Autolock guard(lock);
        char text[192];
        snprintf(text, sizeof(text),
                 "timelm primary: route=%u active=%d opens=%u writes=%u errors=%u last=%d underruns=%u\n",
                 route, out.pcm >= 0, opens, writes, failures, lastError, out.underruns);
        return ::write(fd, text, strlen(text)) < 0 ? -errno : NO_ERROR;
    }
};

class TimelmHardware : public AudioHardwareBase {
    Mutex lock;
    PrimaryStream *output;
    HandsetInput *input;
    bool muted;
public:
    TimelmHardware() : output(NULL), input(NULL), muted(false) {}
    ~TimelmHardware() { delete input; delete output; }
    status_t initCheck() { return NO_ERROR; }
    status_t setVoiceVolume(float) { return INVALID_OPERATION; }
    status_t setMasterVolume(float) { return INVALID_OPERATION; }
    status_t setMicMute(bool value) {
        Mutex::Autolock guard(lock);
        muted = value;
        if (input) input->setMuted(muted);
        return NO_ERROR;
    }
    status_t getMicMute(bool *value) {
        if (!value) return BAD_VALUE;
        Mutex::Autolock guard(lock);
        *value = muted;
        return NO_ERROR;
    }
    size_t getInputBufferSize(uint32_t rate, int format, int count) {
        if (format != AudioSystem::PCM_16_BIT || count < 1 || count > 2 ||
            rate < 8000 || rate > TIMELM_RATE) return 0;
        return ((rate + 49) / 50) * count * sizeof(int16_t);
    }
    AudioStreamIn *openInputStream(uint32_t device, int *format, uint32_t *channels,
            uint32_t *rate, status_t *status, AudioSystem::audio_in_acoustics) {
        Mutex::Autolock guard(lock);
        unsigned requested = rate ? *rate : 0;
        unsigned hz = requested <= 8000 && requested ? 8000 :
                      requested <= 16000 && requested ? 16000 :
                      requested <= 24000 && requested ? 24000 : TIMELM_RATE;
        status_t rc = NO_ERROR;
        if (input || device != AudioSystem::DEVICE_IN_BUILTIN_MIC) rc = INVALID_OPERATION;
        else if ((format && *format && *format != AudioSystem::PCM_16_BIT) ||
                 (channels && *channels && *channels != AudioSystem::CHANNEL_IN_MONO) ||
                 (requested && requested != hz)) rc = BAD_VALUE;
        if (format) *format = AudioSystem::PCM_16_BIT;
        if (rate) *rate = hz;
        if (channels) *channels = AudioSystem::CHANNEL_IN_MONO;
        if (status) *status = rc;
        if (rc != NO_ERROR) return NULL;
        input = new HandsetInput(hz, muted);
        return input;
    }
    void closeInputStream(AudioStreamIn *stream) {
        Mutex::Autolock guard(lock);
        if (input == stream) {
            delete input;
            input = NULL;
        }
    }
    AudioStreamOut *openOutputStream(uint32_t devices, int *format,
            uint32_t *channels, uint32_t *rate, status_t *status) {
        Mutex::Autolock guard(lock);
        status_t rc = NO_ERROR;
        if (output) rc = INVALID_OPERATION;
        else if ((devices && devices != AudioSystem::DEVICE_OUT_SPEAKER) ||
                 (format && *format && *format != AudioSystem::PCM_16_BIT) ||
                 (channels && *channels && *channels != AudioSystem::CHANNEL_OUT_STEREO) ||
                 (rate && *rate && *rate != TIMELM_RATE))
            rc = BAD_VALUE;
        if (format) *format = AudioSystem::PCM_16_BIT;
        if (channels) *channels = AudioSystem::CHANNEL_OUT_STEREO;
        if (rate) *rate = TIMELM_RATE;
        if (status) *status = rc;
        if (rc != NO_ERROR) return NULL;
        output = new PrimaryStream();
        return output;
    }
    void closeOutputStream(AudioStreamOut *stream) {
        Mutex::Autolock guard(lock);
        if (output == stream) {
            delete output;
            output = NULL;
        }
    }
    status_t dump(int fd, const Vector<String16>& args) {
        Mutex::Autolock guard(lock);
        return output ? output->dump(fd, args) : NO_ERROR;
    }
};

extern "C" AudioHardwareInterface *createAudioHardware()
{
    return new TimelmHardware();
}
}
