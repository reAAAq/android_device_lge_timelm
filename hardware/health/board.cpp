// SPDX-License-Identifier: Apache-2.0
#include <healthd.h>

void healthd_board_init(struct healthd_config *config)
{
    // Both battery and veneer report type Battery on the V60. Select the
    // physical pack consistently and let healthd enumerate chargers.
    const char base[] = "/sys/class/power_supply/battery/";
    config->batteryStatusPath = android::String8(base) + "status";
    config->batteryHealthPath = android::String8(base) + "health";
    config->batteryPresentPath = android::String8(base) + "present";
    config->batteryCapacityPath = android::String8(base) + "capacity";
    config->batteryVoltagePath = android::String8(base) + "voltage_now";
    config->batteryTemperaturePath = android::String8(base) + "temp";
    config->batteryTechnologyPath = android::String8(base) + "technology";
    config->batteryCurrentNowPath = android::String8(base) + "current_now";
    config->batteryChargeCounterPath = android::String8(base) + "charge_counter";
}

int healthd_board_battery_update(struct android::BatteryProperties *)
{
    return 1;
}
