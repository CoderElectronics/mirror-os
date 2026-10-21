#pragma once

#include <zephyr/device.h>

struct sensing_hal_device {
    const struct device *baro; /* BMP581 */
    const struct device *imu;  /* LSM6DSO32 */
};

struct sensing_baro_sample {
    float pressure_pa;
    float temperature_c;
    float altitude_m; /* relative to the sea level reference pressure */
};

const struct sensing_hal_device *sensing_init(void);
const struct sensing_hal_device *sensing_handle(void);

/*
 * Take a BMP581 measurement. The sensor idles in deep standby; this wakes it for a single
 * forced conversion (~30 ms) and puts it back, so the reading is always fresh. Blocks while the
 * conversion runs, so do not call from an ISR.
 * Returns -EAGAIN if the conversion did not complete.
 */
int sensing_baro_measure(struct sensing_baro_sample *sample);

/*
 * Altitude uses the international barometric formula against a sea level reference pressure,
 * default 101325 Pa. Weather shifts real sea level pressure by a few hundred Pa (~30 m of error),
 * so for absolute altitude set it from a local forecast or calibrate from a known altitude.
 */
int sensing_baro_set_sea_level_pa(float sea_level_pa);
int sensing_baro_calibrate_altitude(float known_altitude_m);
float sensing_baro_get_sea_level_pa(void);
float sensing_pressure_to_altitude_m(float pressure_pa, float sea_level_pa);
