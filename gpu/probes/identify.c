/* SPDX-License-Identifier: Apache-2.0 */
#include "vk-probe.h"

int main(void)
{
    VkInstance instance;
    probe(&instance);
    vkDestroyInstance(instance, NULL);
    puts("PASS E10.1 Turnip on KGSL");
    return 0;
}
