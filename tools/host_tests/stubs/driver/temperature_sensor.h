/* Host-test stub of ESP-IDF's driver/temperature_sensor.h. The sensor is
 * unavailable in the test: install fails, so the code under test takes its
 * "no sensor" paths.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

typedef struct temperature_sensor_obj_t *temperature_sensor_handle_t;

typedef struct {
    int range_min;
    int range_max;
} temperature_sensor_config_t;

#define TEMPERATURE_SENSOR_CONFIG_DEFAULT(min, max) \
    { .range_min = (min), .range_max = (max) }

esp_err_t temperature_sensor_install(const temperature_sensor_config_t *cfg,
                     temperature_sensor_handle_t *out);
esp_err_t temperature_sensor_enable(temperature_sensor_handle_t h);
esp_err_t temperature_sensor_disable(temperature_sensor_handle_t h);
esp_err_t temperature_sensor_uninstall(temperature_sensor_handle_t h);
esp_err_t temperature_sensor_get_celsius(temperature_sensor_handle_t h, float *out);
