/* SPDX-License-Identifier: Apache-2.0 */
#pragma once
#include <vulkan/vulkan.h>
#include "../kgsl.h"

#define VK_OK(call) do { VkResult rc_ = (call); if (rc_ != VK_SUCCESS) { \
    fprintf(stderr, "%s returned %d\n", #call, rc_); exit(1); } } while (0)

static VkPhysicalDevice probe(VkInstance *instance)
{
    setbuf(stdout, NULL);
    VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "timelm-e10", .apiVersion = VK_API_VERSION_1_3,
    };
    VkInstanceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
    };
    VK_OK(vkCreateInstance(&ci, NULL, instance));
    VkPhysicalDevice gpu;
    uint32_t n = 1;
    VK_OK(vkEnumeratePhysicalDevices(*instance, &n, &gpu));
    if (n != 1) { fprintf(stderr, "Expected one GPU, got %u\n", n); exit(1); }
    VkPhysicalDeviceDriverProperties drv = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES,
    };
    VkPhysicalDeviceProperties2 info = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, .pNext = &drv,
    };
    vkGetPhysicalDeviceProperties2(gpu, &info);
    const VkPhysicalDeviceProperties *p = &info.properties;
    printf("Vulkan %u.%u.%u %s vendor=%#x device=%#x driver=%s (%s)\n",
           VK_API_VERSION_MAJOR(p->apiVersion), VK_API_VERSION_MINOR(p->apiVersion),
           VK_API_VERSION_PATCH(p->apiVersion), p->deviceName, p->vendorID, p->deviceID,
           drv.driverName, drv.driverInfo);
    if (p->apiVersion < VK_API_VERSION_1_3 || drv.driverID != VK_DRIVER_ID_MESA_TURNIP || p->vendorID != 0x5143 ||
        !strstr(p->deviceName, "650") || p->deviceType != VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
        fprintf(stderr, "Expected Turnip on Adreno 650\n");
        exit(1);
    }
    require_kgsl();
    return gpu;
}
