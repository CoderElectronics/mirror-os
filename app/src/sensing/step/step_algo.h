#pragma once

/*
 * Kraepelin step counter (FFT based, 5 second epochs). OS independent.
 *
 * Feed samples into a struct kalg_motion (see common/kalg_common.h). Each time
 * kalg_motion_push() reports a full epoch, hand the same kalg_motion to
 * step_algo_process_epoch() to get the steps taken in that epoch.
 */

#include "sensing/common/kalg_common.h"

struct step_algo {
    /* FFT magnitudes of the combined axes, the first KALG_FFT_WIDTH / 2 entries are used */
    int16_t work[KALG_FFT_WIDTH];

    /* used to add or remove half an epoch of steps when walking starts or stops */
    uint8_t prev_5s_steps;
    bool prev_partial_steps;
};

void step_algo_init(struct step_algo *s);

/*
 * Analyse the epoch currently held in m. DESTROYS m->accel (the FFT is done in place), so any
 * other consumer of the raw samples must run first.
 */
uint16_t step_algo_process_epoch(struct step_algo *s, struct kalg_motion *m);
