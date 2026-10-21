#pragma once

/*
 * Ultra low power step and sleep tracking on the LSM6DSO32 accelerometer.
 *
 * The accelerometer runs in low-power mode at 26 Hz and batches into its own hardware FIFO. The
 * MCU only wakes every MOTION_POLL_PERIOD_MS to drain the FIFO in a single burst and run the
 * Kraepelin algorithms (sensing/step, sensing/sleep) on it, no interrupt line is needed.
 *
 * Step and sleep tracking can be switched on and off independently at runtime. While both are
 * off the accelerometer is restored to whatever the devicetree configured and nothing runs.
 * Sleep tracking costs very little on top of step tracking (no FFT).
 *
 * Requires sensing_init() to have succeeded first. Does not depend on anything else in the OS,
 * the caller provides the clock and receives sleep sessions via a callback.
 */

#include <stdbool.h>
#include <stdint.h>
#include "sensing/common/kalg_common.h"
#include "sensing/sleep/sleep_algo.h"

/* how often the FIFO is drained (the FIFO holds ~19 s at 26 Hz, keep this well below that) */
#define MOTION_POLL_PERIOD_MS 10000

/*
 * Maps the sensor axes to the algorithm axes: algorithm axis i = sign[i] * sensor axis src[i].
 * The algorithms need Z to point out of the watch face (used to detect "lying flat" when the
 * watch is off the wrist) and +/- signs only matter for that and the minute orientation.
 */
struct motion_axis_map {
    uint8_t src[3];  /* 0 = X, 1 = Y, 2 = Z */
    int8_t sign[3];  /* +1 or -1 */
};

struct motion_tracker_config {
    /* UTC seconds. Required for sleep tracking, may be NULL if only counting steps. */
    kalg_time_t (*utc_now)(void);

    /* Called from the system workqueue (never from an ISR) when sleep sessions change. */
    sleep_session_cb_t sleep_cb;
    void *sleep_cb_ctx;

    /* NULL for the defaults, copied during init */
    const struct sleep_algo_params *sleep_params;

    /* NULL for X, Y, Z straight through, copied during init */
    const struct motion_axis_map *axis_map;
};

int motion_tracker_init(const struct motion_tracker_config *config);

/* Enabling starts the accelerometer sampling, disabling the last one stops it. */
int motion_tracker_set_steps_enabled(bool enabled);
int motion_tracker_set_sleep_enabled(bool enabled);
bool motion_tracker_steps_enabled(void);
bool motion_tracker_sleep_enabled(void);

/* total steps counted since init or the last reset, while step tracking was enabled */
uint32_t motion_tracker_get_steps(void);
void motion_tracker_reset_steps(void);

void motion_tracker_get_sleep_stats(struct sleep_stats *stats);
