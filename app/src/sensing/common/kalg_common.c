/* Project Kraepelin, shared front end (trimmed port)
The MIT License (MIT)

Copyright (c) 2015, Nathaniel T. Stockham

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.

This license is taken to apply to any other files in the Project Kraepelin
Pebble App project.
*/
#include "kalg_common.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

/* convert the raw pim counts to the Actigraph VMC, x100 */
#define RAW_1G_PIM_CPM_TO_REAL_CPM_X100 2408
/* scale needed to prevent overflow when summing squares */
#define VECTOR_MAG_COUNTS_SCALE 10
/* quantisation of the orientation angles, 16 * 15 + 15 = 255 fits a byte */
#define NUM_ANGLES 16
/* the pim threshold is calibrated to Pebble where 125 == 1 G, x1000 */
#define PIM_THRESHOLD_X1000 3750

/* Butterworth 2nd order bandpass 0.25 - 1.75 Hz @ 25 Hz, Q32.32 */
static const int64_t butter_b[KALG_BUTTER_B_COEFFS] = {
    0x000000000721d150LL,                //  0.027859766117136
    0x0000000000000000LL,                //  0.0
    (int64_t)0xfffffffff1bc5d60ULL,      // -0.055719532234272
    0x0000000000000000LL,                //  0.0
    0x000000000721d150LL,                //  0.027859766117136
};

static const int64_t butter_a[KALG_BUTTER_A_COEFFS] = {
    (int64_t)0xfffffffc92b0910cULL,      // -3.426993307709624
    0x0000000473f9a693LL,                //  4.453028117259779
    (int64_t)0xfffffffd633c7d23ULL,      // -2.612358264068663
    0x0000000096405b5cLL,                //  0.586919508061190
};

/* Q32.32 multiply, no 128 bit type on Cortex-M so split into halves */
static inline int64_t fx_mul(int64_t a, int64_t b) {
    int32_t ah = (int32_t)(a >> 32);
    uint32_t al = (uint32_t)a;
    int32_t bh = (int32_t)(b >> 32);
    uint32_t bl = (uint32_t)b;

    return (int64_t)((uint64_t)((int64_t)ah * bh) << 32)
         + (int64_t)ah * (int64_t)bl
         + (int64_t)bh * (int64_t)al
         + (int64_t)(((uint64_t)al * bl) >> 32);
}

/* y[n] = sum(b[k] x[n-k]) - sum(a[k] y[n-k]), newest sample first in the history arrays */
static int64_t fx_filter(int64_t x_new, int64_t *xt, int64_t *yt) {
    memmove(&xt[1], &xt[0], (KALG_BUTTER_B_COEFFS - 1) * sizeof(xt[0]));
    xt[0] = x_new;

    int64_t y = 0;
    for (int i = 0; i < KALG_BUTTER_B_COEFFS; i++) {
        y += fx_mul(butter_b[i], xt[i]);
    }
    for (int i = 0; i < KALG_BUTTER_A_COEFFS; i++) {
        y -= fx_mul(butter_a[i], yt[i]);
    }

    memmove(&yt[1], &yt[0], (KALG_BUTTER_A_COEFFS - 1) * sizeof(yt[0]));
    yt[0] = y;
    return y;
}

int32_t kalg_mean(const int16_t *d, int16_t len) {
    int32_t sum = 0;
    for (int16_t i = 0; i < len; i++) {
        sum += d[i];
    }
    return sum / len;
}

uint32_t kalg_isqrt(uint32_t x) {
    uint32_t op = x;
    uint32_t res = 0;
    uint32_t one = 1UL << 30;

    while (one > op) {
        one >>= 2;
    }

    while (one != 0) {
        if (op >= res + one) {
            op -= res + one;
            res += one << 1;
        }
        res >>= 1;
        one >>= 2;
    }
    return res;
}

/* sum(abs(filtered x)) above a noise floor for one block of one axis */
static uint32_t pim_filter(struct kalg_motion *m, const int16_t *d, int16_t dlen, int axis) {
    int32_t pim = 0;

    for (int16_t i = 0; i < dlen; i++) {
        int64_t y = fx_filter((int64_t)d[i] << 32, m->xt[axis], m->yt[axis]);
        pim += abs((int32_t)(y >> 32));
    }

    int32_t over = pim - (PIM_THRESHOLD_X1000 * dlen) / 1000;
    return over > 0 ? (uint32_t)over : 0;
}

/*
 * Prime the filter with an odd-symmetric extension of the first samples so the first epoch
 * after init does not produce a large VMC from the filter's step response:
 *   p[i] = 2 * x[0] - x[N-1-i]
 */
static void pim_filter_prime(struct kalg_motion *m, const int16_t *d, int axis) {
    const int n = 11;
    int16_t prime[11];

    for (int i = 0; i < n; i++) {
        prime[i] = 2 * d[0] - d[n - 1 - i];
    }
    pim_filter(m, prime, n - 1, axis);
}

uint32_t kalg_vmc_from_pim(const uint32_t pim[KALG_N_AXES]) {
    const uint32_t max_value = 37500; /* cap so the squares cannot overflow */
    uint32_t d[KALG_N_AXES];

    for (int axis = 0; axis < KALG_N_AXES; axis++) {
        d[axis] = KALG_MIN(pim[axis] / VECTOR_MAG_COUNTS_SCALE, max_value);
    }

    uint32_t raw = VECTOR_MAG_COUNTS_SCALE
                 * kalg_isqrt(d[KALG_AXIS_X] * d[KALG_AXIS_X]
                            + d[KALG_AXIS_Y] * d[KALG_AXIS_Y]
                            + d[KALG_AXIS_Z] * d[KALG_AXIS_Z]);

    /* raw counts have 125 == 1G, scale to Actigraph equivalent */
    return raw * RAW_1G_PIM_CPM_TO_REAL_CPM_X100 / 12500;
}

/* angle of (x, y) quantised into num_angles buckets */
static uint8_t angle_encoding(int32_t x, int32_t y, uint8_t num_angles) {
    const float two_pi = 6.28318530718f;

    float a = atan2f((float)y, (float)x);
    if (a < 0.0f) {
        a += two_pi;
    }

    int32_t angle = (int32_t)(a * (65536.0f / two_pi));
    int32_t res = 65536 / num_angles;
    int32_t result = (angle + res / 2) / res;

    /* rounding can land on num_angles at the wrap point */
    return result < num_angles ? (uint8_t)result : 0;
}

void kalg_motion_init(struct kalg_motion *m) {
    memset(m, 0, sizeof(*m));
}

bool kalg_motion_push(struct kalg_motion *m, int16_t x, int16_t y, int16_t z) {
    m->accel[KALG_AXIS_X][m->num_samples] = x;
    m->accel[KALG_AXIS_Y][m->num_samples] = y;
    m->accel[KALG_AXIS_Z][m->num_samples] = z;

    if (++m->num_samples < KALG_SAMPLES_PER_EPOCH) {
        return false;
    }
    m->num_samples = 0;

    if (!m->filter_primed) {
        for (int axis = 0; axis < KALG_N_AXES; axis++) {
            pim_filter_prime(m, m->accel[axis], axis);
        }
        m->filter_primed = true;
    }

    for (int axis = 0; axis < KALG_N_AXES; axis++) {
        m->summary_mean[axis] += kalg_mean(m->accel[axis], KALG_SAMPLES_PER_EPOCH);

        m->epoch_pim[axis] = 0;
        for (int sec = 0; sec < KALG_EPOCH_SECONDS; sec++) {
            uint32_t pim = pim_filter(m, &m->accel[axis][sec * KALG_SAMPLE_HZ],
                                      KALG_SAMPLE_HZ, axis);
            m->summary_pim[axis] += pim;
            m->epoch_pim[axis] += pim;
        }
    }

    return true;
}

void kalg_motion_minute_stats(struct kalg_motion *m, uint16_t *vmc, uint8_t *orientation) {
    /* theta in the x-y plane, relative to +x */
    uint8_t theta = angle_encoding(m->summary_mean[KALG_AXIS_X], m->summary_mean[KALG_AXIS_Y],
                                   NUM_ANGLES);

    /* phi relative to +z: z on the horizontal axis, xy magnitude on the vertical */
    int32_t xy_vm = (int32_t)kalg_isqrt(
        (uint32_t)(m->summary_mean[KALG_AXIS_X] * m->summary_mean[KALG_AXIS_X]
                 + m->summary_mean[KALG_AXIS_Y] * m->summary_mean[KALG_AXIS_Y]));
    uint8_t phi = angle_encoding(m->summary_mean[KALG_AXIS_Z], xy_vm, NUM_ANGLES);

    *orientation = NUM_ANGLES * phi + theta;
    *vmc = (uint16_t)KALG_MIN(kalg_vmc_from_pim(m->summary_pim), UINT16_MAX);

    memset(m->summary_mean, 0, sizeof(m->summary_mean));
    memset(m->summary_pim, 0, sizeof(m->summary_pim));
}
