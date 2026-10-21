#pragma once

/*
 * Shared front end for the Kraepelin step and sleep algorithms.
 *
 * Derived from Project Kraepelin (MIT, (c) 2015 Nathaniel T. Stockham) as used in PebbleOS,
 * see the license in kalg_common.c.
 *
 * Everything under sensing/common, sensing/step and sensing/sleep is plain C with no OS
 * dependencies (only libc + libm). The Zephyr glue lives in sensing/motion_tracker.c.
 *
 * Input samples are 3-axis acceleration in units of 1/125 g, sampled at KALG_SAMPLE_HZ.
 */

#include <stdint.h>
#include <stdbool.h>

/* UTC seconds */
typedef int64_t kalg_time_t;
#define KALG_START_TIME_NONE 0

#define KALG_SAMPLE_HZ           25
#define KALG_SAMPLES_PER_G       125
#define KALG_EPOCH_SECONDS       5
#define KALG_SAMPLES_PER_EPOCH   (KALG_SAMPLE_HZ * KALG_EPOCH_SECONDS) /* 125 */
#define KALG_EPOCHS_PER_MINUTE   (60 / KALG_EPOCH_SECONDS)             /* 12 */
#define KALG_FFT_WIDTH           128                                   /* > samples per epoch */

#define KALG_N_AXES 3
#define KALG_AXIS_X 0
#define KALG_AXIS_Y 1
#define KALG_AXIS_Z 2

#define KALG_MIN(a, b) ((a) < (b) ? (a) : (b))
#define KALG_MAX(a, b) ((a) > (b) ? (a) : (b))
#define KALG_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

#define KALG_BUTTER_B_COEFFS 5
#define KALG_BUTTER_A_COEFFS 4

struct kalg_motion {
    /* One epoch of samples split per axis. The step algorithm does its FFT in place on this. */
    int16_t accel[KALG_N_AXES][KALG_FFT_WIDTH];
    uint16_t num_samples;

    /* Bandpass (0.25-1.75 Hz) filter history, Q32.32 */
    int64_t xt[KALG_N_AXES][KALG_BUTTER_B_COEFFS];
    int64_t yt[KALG_N_AXES][KALG_BUTTER_A_COEFFS];
    bool filter_primed;

    /* Per-epoch result, valid right after kalg_motion_push() returns true */
    uint32_t epoch_pim[KALG_N_AXES];

    /* Accumulated until kalg_motion_minute_stats() */
    int32_t summary_mean[KALG_N_AXES];
    uint32_t summary_pim[KALG_N_AXES];
};

void kalg_motion_init(struct kalg_motion *m);

/*
 * Feed one sample (1/125 g units). Returns true when a full 5 second epoch has been collected
 * and its VMC statistics folded in. The caller must consume m->accel / m->epoch_pim before
 * pushing the next sample.
 */
bool kalg_motion_push(struct kalg_motion *m, int16_t x, int16_t y, int16_t z);

/*
 * Close out a minute of data: returns the VMC (Actigraph-equivalent vector magnitude counts) and
 * a quantised orientation byte (high nibble: angle to Z, low nibble: angle in XY), then clears
 * the minute accumulators.
 */
void kalg_motion_minute_stats(struct kalg_motion *m, uint16_t *vmc, uint8_t *orientation);

/* helpers shared with the step algorithm */
uint32_t kalg_isqrt(uint32_t x);
uint32_t kalg_vmc_from_pim(const uint32_t pim[KALG_N_AXES]);
int32_t kalg_mean(const int16_t *d, int16_t len);
