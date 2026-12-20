// SPDX-License-Identifier: Apache-2.0
#include <hardware_legacy/AudioPolicyManagerBase.h>

namespace android {
extern "C" AudioPolicyInterface *createAudioPolicyManager(AudioPolicyClientInterface *client)
{
    return new AudioPolicyManagerBase(client);
}

extern "C" void destroyAudioPolicyManager(AudioPolicyInterface *policy)
{
    delete policy;
}
}
