/* Project Kraepelin, step counting (trimmed port)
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
#include "step_algo.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* 2^7 = 128 elements > 125 samples to allow the FFT */
#define FFT_WIDTH_LOG2 7

/* reduces input magnitudes so the in-place FFT cannot overflow */
#define FFT_SCALE 2

/* min and max stepping frequency, in FFT bins (one bin == one step per 5 s epoch / 5 s) */
#define MIN_STEP_FREQ 7
#define MAX_STEP_FREQ 20

/*
 * Twiddle factors for the FFT, index is angle / (2 pi / 128), scaled to +-65535. With a 128
 * point FFT only angles below pi are ever requested, so 64 entries are enough.
 */
#define TWIDDLE_ENTRIES 64
#define TRIG_SCALE 65535

static int32_t tw_sin[TWIDDLE_ENTRIES];
static int32_t tw_cos[TWIDDLE_ENTRIES];

/* half-sine window over one epoch, scaled to 0..65535 */
static uint16_t window[KALG_SAMPLES_PER_EPOCH];

static bool tables_ready = false;

static void tables_init(void) {
    const float pi = 3.14159265359f;

    if (tables_ready) {
        return;
    }

    for (int i = 0; i < TWIDDLE_ENTRIES; i++) {
        float angle = 2.0f * pi * (float)i / (float)KALG_FFT_WIDTH;
        tw_sin[i] = (int32_t)lroundf(sinf(angle) * TRIG_SCALE);
        tw_cos[i] = (int32_t)lroundf(cosf(angle) * TRIG_SCALE);
    }

    for (int i = 0; i < KALG_SAMPLES_PER_EPOCH; i++) {
        window[i] = (uint16_t)lroundf(sinf(pi * (float)i / (float)KALG_SAMPLES_PER_EPOCH)
                                      * TRIG_SCALE);
    }

    tables_ready = true;
}

void step_algo_init(struct step_algo *s) {
    tables_init();
    memset(s, 0, sizeof(*s));
}

static int32_t integral_abs(const int16_t *d, int16_t start, int16_t end) {
    int32_t sum = 0;

    for (int16_t i = start; i <= end; i++) {
        sum += abs(d[i]);
    }
    return sum;
}

/*
 * Real valued, in-place, radix-2 FFT from Henrik V. Sorensen's 1987 paper "Real-valued Fast
 * Fourier Transform Algorithms", output layout:
 *   [Re(0), Re(1), ..., Re(N/2-1), Re(N/2), Im(N/2-1), ..., Im(1)]
 */
static void fft_2radix_real(int16_t *d, int16_t width, int16_t width_log_2) {
    int16_t n = width;
    int16_t j = 1;
    int16_t n1 = n - 1;
    int16_t k, dt;

    for (int16_t i = 1; i <= n1; i++) {
        if (i < j) {
            dt = d[j - 1];
            d[j - 1] = d[i - 1];
            d[i - 1] = dt;
        }
        k = n / 2;
        while (k < j) {
            j = j - k;
            k = k / 2;
        }
        j = j + k;
    }

    for (int16_t i = 1; i <= n; i += 2) {
        dt = d[i - 1];
        d[i - 1] = dt + d[i];
        d[i] = dt - d[i];
    }

    int16_t n2 = 1;
    int16_t n4, i1, i2, i3, i4, t1, t2;

    for (int16_t stage = 2; stage <= width_log_2; stage++) {
        n4 = n2;
        n2 = 2 * n4;
        n1 = 2 * n2;

        /* angle step in table indices: (65536 / n1) / 512 */
        int16_t e_idx = KALG_FFT_WIDTH / n1;

        for (int16_t i = 1; i <= n; i += n1) {
            dt = d[i - 1];
            d[i - 1] = dt + d[i + n2 - 1];
            d[i + n2 - 1] = dt - d[i + n2 - 1];
            d[i + n4 + n2 - 1] = -1 * d[i + n4 + n2 - 1];

            int16_t a_idx = e_idx;
            for (int16_t jj = 1; jj <= (n4 - 1); jj++) {
                i1 = i + jj;
                i2 = i - jj + n2;
                i3 = i + jj + n2;
                i4 = i - jj + n1;

                int32_t ss = tw_sin[a_idx];
                int32_t cc = tw_cos[a_idx];
                a_idx += e_idx;

                t1 = (int16_t)(((int64_t)d[i3 - 1] * cc + (int64_t)d[i4 - 1] * ss) / 65536);
                t2 = (int16_t)(((int64_t)d[i3 - 1] * ss - (int64_t)d[i4 - 1] * cc) / 65536);

                d[i4 - 1] = d[i2 - 1] - t2;
                d[i3 - 1] = -d[i2 - 1] - t2;
                d[i2 - 1] = d[i1 - 1] - t1;
                d[i1 - 1] = d[i1 - 1] + t1;
            }
        }
    }
}

/* magnitude of the FFT coefficients, written back to the first width/2 elements */
static void fft_mag(int16_t *d, int16_t width) {
    for (int16_t i = 1; i < (width / 2); i++) {
        d[i] = (int16_t)kalg_isqrt(d[i] * d[i] + d[width - i] * d[width - i]);
    }
}

/* remove the mean, zero pad, FFT, magnitude */
static void fftmag_0pad_mean0(int16_t *d, int16_t num_samples) {
    for (int16_t i = 0; i < num_samples; i++) {
        d[i] = d[i] / FFT_SCALE;
    }

    int16_t mean = (int16_t)kalg_mean(d, num_samples);
    for (int16_t i = 0; i < num_samples; i++) {
        d[i] = d[i] - mean;
    }
    for (int16_t i = num_samples; i < KALG_FFT_WIDTH; i++) {
        d[i] = 0;
    }

    fft_2radix_real(d, KALG_FFT_WIDTH, FFT_WIDTH_LOG2);
    fft_mag(d, KALG_FFT_WIDTH);
}

/*
 * Taper both ends of the epoch to zero (half-sine window) so stacking the epoch end to end for
 * the FFT does not introduce false high frequencies.
 */
static void filt_cosine_win_mean0(int16_t *d, int16_t width) {
    int32_t d_mean = kalg_mean(d, width);

    for (int16_t i = 0; i < width; i++) {
        d[i] = (int16_t)(((d[i] - d_mean) * (int32_t)window[i]) / TRIG_SCALE);
    }
}

/*
 * Find the bin with the maximum magnitude between lhz and hhz and return its energy in *energy.
 */
static int16_t max_mag(const int16_t *d, int16_t lhz, int16_t hhz, uint32_t *energy) {
    int32_t max_hz_val = 0;
    int32_t max_hz_energy = 0;
    int16_t max_hz_i = lhz;

    for (int16_t i = lhz; i <= hhz; i++) {
        int32_t test_energy = abs(d[i]);

        if (test_energy > max_hz_val) {
            max_hz_val = test_energy;
            max_hz_i = i;
            max_hz_energy = test_energy;
        }
    }

    *energy = max_hz_energy;
    return max_hz_i;
}

/*
 * Total energy of the stepping frequency plus the arm swing frequency and their harmonics.
 */
static uint32_t compute_signal_energy(const int16_t *d, uint16_t walk_hz) {
    const int min_arm_freq = 5;

    uint32_t walk_energy;
    max_mag(d, walk_hz, walk_hz, &walk_energy);

    /* arm swing shows up at half the walking rate */
    uint32_t arm_energy = 0;
    uint16_t arm_hz = max_mag(d, (walk_hz / 2) - 1, (walk_hz / 2) + 1, &arm_energy);

    uint32_t arm_3_energy = 0;
    max_mag(d, walk_hz + arm_hz - 1, walk_hz + arm_hz + 1, &arm_3_energy);

    uint32_t walk_2_energy;
    uint16_t walk_2_hz = max_mag(d, (walk_hz * 2) - 1, (walk_hz * 2) + 1, &walk_2_energy);

    /*
     * Upstream stores this result into arm_3_energy rather than arm_5_energy (so arm_3_energy
     * ends up holding the arm 5th harmonic and arm_5_energy is always 0). The thresholds were
     * tuned with that behaviour, so it is kept as is.
     */
    uint32_t arm_5_energy = 0;
    max_mag(d, (2 * walk_hz) + arm_hz - 1, (2 * walk_hz) + arm_hz + 1, &arm_3_energy);

    uint32_t walk_3_energy;
    uint16_t walk_3_hz = max_mag(d, walk_hz + walk_2_hz - 1, walk_hz + walk_2_hz + 1,
                                 &walk_3_energy);

    uint32_t walk_4_energy;
    uint16_t walk_4_hz = max_mag(d, walk_3_hz + walk_hz - 1, walk_3_hz + walk_hz + 1,
                                 &walk_4_energy);

    uint32_t walk_5_energy;
    max_mag(d, walk_4_hz + walk_hz - 1, walk_4_hz + walk_hz + 1, &walk_5_energy);

    /* very low arm frequencies are mostly non-stepping activity, ignore them */
    if (arm_hz < min_arm_freq) {
        arm_energy = 0;
    }

    return walk_energy + arm_energy + arm_3_energy + walk_2_energy + arm_5_energy
         + walk_3_energy + walk_4_energy + walk_5_energy;
}

/*
 * Most likely walking frequency of this epoch and its scores relative to the rest of the
 * spectrum.
 */
static uint16_t compute_scores(const int16_t *d, uint32_t real_vmc_5s, int16_t d_len,
                               uint16_t *score_0_ret, uint16_t *score_hf_ret,
                               uint16_t *score_lf_ret, int32_t *total_ret) {
    const int high_freq_min = 50;
    const int low_freq_max = 4;

    /* below this VMC look for a slow walk, <= slow_walk_max_hz */
    const unsigned int slow_walk_max_vmc = 340;
    const int slow_walk_max_hz = 10;

    /* below this VMC look for a medium walk, <= med_walk_max_hz */
    const unsigned int med_walk_max_vmc = 2000;
    const int med_walk_max_hz = 12;

    /* for very high VMC (running) ignore low bins so arm swing is not taken as the step rate */
    const int run_min_hz = 10;

    /* above this VMC also check for a much stronger running frequency */
    const unsigned int min_run_vmc = 1000;

    uint16_t min_allowed_hz;
    uint16_t max_allowed_hz;
    if (real_vmc_5s < slow_walk_max_vmc) {
        min_allowed_hz = MIN_STEP_FREQ;
        max_allowed_hz = slow_walk_max_hz;
    } else if (real_vmc_5s < med_walk_max_vmc) {
        min_allowed_hz = MIN_STEP_FREQ;
        max_allowed_hz = med_walk_max_hz;
    } else {
        min_allowed_hz = run_min_hz;
        max_allowed_hz = MAX_STEP_FREQ;
    }

    uint32_t walk_energy;
    uint16_t center_hz = max_mag(d, min_allowed_hz, max_allowed_hz, &walk_energy);

    /* a run in the medium VMC range may have only latched onto the arm swing */
    if ((real_vmc_5s >= min_run_vmc) && (max_allowed_hz < MAX_STEP_FREQ)) {
        uint32_t test_energy;
        uint16_t higher_hz = max_mag(d, max_allowed_hz, MAX_STEP_FREQ, &test_energy);
        if (test_energy > (walk_energy * 3 / 2)) {
            center_hz = higher_hz;
            max_allowed_hz = MAX_STEP_FREQ;
        }
    }

    /* scan around that frequency for the max energy */
    uint16_t walk_hz = center_hz;
    uint32_t max_mag_energy = 0;
    for (uint16_t test_hz = center_hz - 2; test_hz <= center_hz + 2; test_hz++) {
        if ((test_hz < min_allowed_hz) || (test_hz > max_allowed_hz)) {
            continue;
        }
        uint32_t energy = compute_signal_energy(d, test_hz);
        if (energy > max_mag_energy) {
            max_mag_energy = energy;
            walk_hz = test_hz;
        }
    }

    uint16_t score_0 = 0;
    int32_t total_energy = integral_abs(d, 0, d_len - 1);
    if (total_energy > 0) {
        score_0 = max_mag_energy * 100 / total_energy;
    }

    /* high frequency content is a good indication of driving, which we want to ignore */
    int16_t score_high_freq = 0;
    if (max_mag_energy > 0) {
        score_high_freq = 100 * integral_abs(d, high_freq_min, d_len - 1) / max_mag_energy;
    }

    /* low frequency content is a good indication of washing up and the like */
    int16_t score_low_freq = 0;
    if (max_mag_energy > 0) {
        score_low_freq = 100 * integral_abs(d, 0, low_freq_max) / max_mag_energy;
    }

    *score_0_ret = score_0;
    *score_hf_ret = score_high_freq;
    *score_lf_ret = score_low_freq;
    *total_ret = total_energy;
    return walk_hz;
}

static bool is_stepping(uint16_t max_mag_hz, uint16_t score_0, uint16_t score_high_freq,
                        uint16_t score_low_freq, uint32_t real_vmc_5s, int32_t total_energy,
                        bool *partial_steps) {
    *partial_steps = false;

    /* min score and vmc for full stepping epochs and for partial epochs */
    const uint16_t min_score = 15;
    const uint16_t min_vmc = 135;
    const uint16_t partial_min_score = 9;
    const uint16_t partial_min_vmc = 120;

    /* a high step frequency (near running) must come with a high VMC */
    const uint32_t high_step_freq_threshold = 12;
    const uint32_t high_step_freq_vmc = 1000;

    const int16_t score_high_freq_max = 120; /* probably driving */
    const int16_t score_low_freq_max = 145;  /* probably washing up */
    const int32_t min_total_energy = 1000;

    bool stepping = false;
    if ((max_mag_hz >= MIN_STEP_FREQ) && (max_mag_hz <= MAX_STEP_FREQ)) {
        if ((score_0 >= min_score) && (real_vmc_5s >= min_vmc)) {
            stepping = true;
        }
    }

    if (score_high_freq > score_high_freq_max) {
        stepping = false;
    }
    if (score_low_freq > score_low_freq_max) {
        stepping = false;
    }
    if (max_mag_hz >= high_step_freq_threshold && real_vmc_5s < high_step_freq_vmc) {
        stepping = false;
    }
    if (total_energy < min_total_energy) {
        stepping = false;
    }

    /* epochs that include the start or stop of a walk */
    if (!stepping && (max_mag_hz >= MIN_STEP_FREQ - 1) && (max_mag_hz <= MAX_STEP_FREQ)) {
        if ((score_0 >= partial_min_score) && (real_vmc_5s >= partial_min_vmc)) {
            *partial_steps = true;
        }
    }

    return stepping;
}

uint16_t step_algo_process_epoch(struct step_algo *s, struct kalg_motion *m) {
    /* FFT magnitude of each axis independently, then combine the three */
    for (int axis = 0; axis < KALG_N_AXES; axis++) {
        filt_cosine_win_mean0(m->accel[axis], KALG_SAMPLES_PER_EPOCH);
        fftmag_0pad_mean0(m->accel[axis], KALG_SAMPLES_PER_EPOCH);
    }

    for (int i = 0; i < KALG_FFT_WIDTH / 2; i++) {
        s->work[i] = (int16_t)kalg_isqrt(m->accel[0][i] * m->accel[0][i]
                                       + m->accel[1][i] * m->accel[1][i]
                                       + m->accel[2][i] * m->accel[2][i]);
    }

    uint32_t real_vmc_5s = kalg_vmc_from_pim(m->epoch_pim);

    uint16_t score_0, score_hf, score_lf;
    int32_t total_energy;
    uint16_t max_mag_hz = compute_scores(s->work, real_vmc_5s, KALG_FFT_WIDTH / 2, &score_0,
                                         &score_hf, &score_lf, &total_energy);

    bool partial_steps = false;
    bool stepping = is_stepping(max_mag_hz, score_0, score_hf, score_lf, real_vmc_5s,
                                total_energy, &partial_steps);

    /* adjust for starting or ending a walk */
    uint16_t step_count = stepping ? max_mag_hz : 0;
    uint16_t return_steps = step_count;
    if (s->prev_partial_steps && (step_count > 0)) {
        /* non-walking to walking */
        return_steps += step_count / 2;
    } else if ((s->prev_5s_steps > 0) && partial_steps) {
        /* walking to non-walking */
        return_steps += s->prev_5s_steps / 2;
    }

    s->prev_partial_steps = partial_steps;
    s->prev_5s_steps = (uint8_t)step_count;

    return return_steps;
}
