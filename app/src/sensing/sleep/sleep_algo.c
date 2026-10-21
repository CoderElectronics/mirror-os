/* Project Kraepelin, sleep detection (trimmed port)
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
#include "sleep_algo.h"
#include <string.h>

#define SEC_PER_MIN 60

/* a gap in the minute data longer than this resets the state machines */
#define MAX_UPDATE_GAP_S (5 * SEC_PER_MIN)

/* If the candidate not-worn section starts near the start of the session AND ends near the end
 * of it the watch was not worn. Or, if the section is longer than this regardless of where. */
#define NOT_WORN_MIN_LEN_M 150

typedef enum {
    DEEP_ACTION_START,    /* started a new sleep session */
    DEEP_ACTION_CONTINUE, /* new sample for the current sleep session */
    DEEP_ACTION_END,      /* ended the current sleep session */
    DEEP_ACTION_ABORT,    /* aborted the current sleep session */
} deep_action_t;

void sleep_algo_default_params(struct sleep_algo_params *p) {
    *p = (struct sleep_algo_params){
        .max_sleep_minute_score = 330,
        .force_wake_minute_score = 8000,
        .force_wake_minute_vmc = 10000,
        .min_sleep_minutes = 5,

        .max_wake_minute_early_offset = 60,
        .max_wake_minutes_early = 14,
        .max_wake_minutes_late = 11,

        .min_sleep_cycle_len_minutes = 60,
        .min_valid_vmc = 20,
        .max_active_minutes_pct = 89,
        .max_avg_vmc = 180,
        .vmc_clip = 1000,
        .min_sleep_len_for_active_pct_check = 39,

        .max_deep_score = 160,
        .min_deep_score_count = 20,
        .min_minutes_after_sleep_entry = 10,

        .max_non_worn_vmc = 2500,
        .min_worn_vmc = 4,
        .max_low_vmc_run_m = 180,
    };
}

void sleep_algo_reset(struct sleep_algo *s) {
    struct sleep_algo_params params = s->params;
    kalg_time_t last_update = s->last_update_utc;

    memset(s, 0, sizeof(*s));
    s->params = params;
    s->last_update_utc = last_update;
}

void sleep_algo_init(struct sleep_algo *s, const struct sleep_algo_params *params) {
    memset(s, 0, sizeof(*s));

    if (params) {
        s->params = *params;
    } else {
        sleep_algo_default_params(&s->params);
    }
}

void sleep_algo_get_stats(const struct sleep_algo *s, struct sleep_stats *stats) {
    *stats = s->summary_stats;
}

static void report(sleep_session_cb_t cb, void *ctx, sleep_session_type_t type,
                   kalg_time_t start_utc, uint32_t duration_s, bool ongoing, bool deleted) {
    if (cb) {
        cb(ctx, type, start_utc, duration_s, ongoing, deleted);
    }
}

/* ----------------------------------------------------------------------------------------- */
/* Not worn detection */

/* update the not-worn state machine, returns true if it determines the watch was not worn */
static bool not_worn_update(struct sleep_algo *s, kalg_time_t utc_now, uint16_t vmc,
                            uint8_t orientation) {
    const struct sleep_algo_params *p = &s->params;

    bool maybe_not_worn = (orientation == s->prev_orientation)
                       || ((vmc < p->min_worn_vmc) && (s->prev_vmc < p->min_worn_vmc));

    /* upper 4 bits of orientation are the angle to Z, 0x0 or 0x8 means lying flat on a table */
    const uint8_t z_axis = orientation >> 4;
    if ((z_axis == 0x0) || (z_axis == 0x8)) {
        maybe_not_worn = true;
    }

    /* very high VMC must be worn */
    if (vmc > p->max_non_worn_vmc) {
        maybe_not_worn = false;
    }

    if (maybe_not_worn) {
        if (s->maybe_not_worn_count == 0) {
            s->potential_not_worn_start[0] = utc_now;
        }
        s->maybe_not_worn_count++;
        s->potential_not_worn_len_m[0] =
            ((utc_now - s->potential_not_worn_start[0]) / SEC_PER_MIN) + 1;
    } else {
        if (s->potential_not_worn_start[0] != KALG_START_TIME_NONE) {
            /* save not-worn history and reset */
            for (int i = SLEEP_NOT_WORN_SECTIONS - 1; i >= 1; i--) {
                s->potential_not_worn_start[i] = s->potential_not_worn_start[i - 1];
                s->potential_not_worn_len_m[i] = s->potential_not_worn_len_m[i - 1];
            }
            s->potential_not_worn_start[0] = KALG_START_TIME_NONE;
            s->potential_not_worn_len_m[0] = 0;
        }
        s->maybe_not_worn_count = 0;
    }

    s->prev_orientation = orientation;
    s->prev_vmc = vmc;

    return s->maybe_not_worn_count >= p->max_low_vmc_run_m;
}

/*
 * Should a potential sleep session be rejected because of a not-worn section that overlaps it?
 */
static bool not_worn_during_session(const struct sleep_algo *s, kalg_time_t session_start_utc,
                                    uint16_t session_len_m, bool ongoing) {
    const int32_t max_start_margin_m = session_len_m / 10;
    const int32_t min_end_margin_m = session_len_m / 8;

    kalg_time_t not_worn_start_boundary = session_start_utc + (max_start_margin_m * SEC_PER_MIN);
    kalg_time_t not_worn_end_boundary =
        session_start_utc + ((session_len_m - min_end_margin_m) * SEC_PER_MIN);
    kalg_time_t session_end = session_start_utc + (session_len_m * SEC_PER_MIN);

    for (int i = 0; i < SLEEP_NOT_WORN_SECTIONS; i++) {
        if (s->potential_not_worn_len_m[i] == 0) {
            continue;
        }
        kalg_time_t not_worn_end =
            s->potential_not_worn_start[i] + (s->potential_not_worn_len_m[i] * SEC_PER_MIN);

        kalg_time_t overlap_start = KALG_MAX(s->potential_not_worn_start[i], session_start_utc);
        kalg_time_t overlap_end = KALG_MIN(not_worn_end, session_end);
        if ((overlap_end - overlap_start) >= (NOT_WORN_MIN_LEN_M * SEC_PER_MIN)) {
            return true;
        }

        /* boundary constraints are only checked for sessions that have ended */
        if (ongoing) {
            continue;
        }

        if ((s->potential_not_worn_start[i] <= not_worn_start_boundary)
         && (not_worn_end >= not_worn_end_boundary)) {
            return true;
        }
    }
    return false;
}

/* ----------------------------------------------------------------------------------------- */
/* Deep sleep detection */

static void deep_sleep_register_sessions(struct sleep_algo *s, kalg_time_t sample_time,
                                         bool abort, bool ongoing, sleep_session_cb_t cb,
                                         void *ctx) {
    if (s->deep_sleep_start_time == KALG_START_TIME_NONE) {
        return;
    }

    for (uint8_t i = 0; i < s->deep_num_sessions; i++) {
        kalg_time_t start_utc = s->deep_sleep_start_time + s->deep_start_delta_sec[i];
        report(cb, ctx, SLEEP_SESSION_DEEP, start_utc, s->deep_len_m[i] * SEC_PER_MIN, ongoing,
               abort);
    }

    /* update/delete the session that might still be in progress */
    if (s->deep_start_time != KALG_START_TIME_NONE) {
        report(cb, ctx, SLEEP_SESSION_DEEP, s->deep_start_time, sample_time - s->deep_start_time,
               ongoing, abort);
    }
}

/* minutes of deep sleep found so far in the current session, including one in progress */
static uint16_t deep_total_m(const struct sleep_algo *s, kalg_time_t now) {
    uint32_t total = 0;

    for (uint8_t i = 0; i < s->deep_num_sessions; i++) {
        total += s->deep_len_m[i];
    }
    if (s->deep_start_time != KALG_START_TIME_NONE && now > s->deep_start_time) {
        total += (uint32_t)((now - s->deep_start_time) / SEC_PER_MIN);
    }

    return (uint16_t)KALG_MIN(total, (uint32_t)UINT16_MAX);
}

static void deep_sleep_clear(struct sleep_algo *s) {
    s->deep_sleep_start_time = KALG_START_TIME_NONE;
    s->deep_start_time = KALG_START_TIME_NONE;
    s->deep_score_count = 0;
    s->non_deep_score_count = 0;
    s->deep_ok_to_register = false;
    s->deep_num_sessions = 0;
    memset(s->deep_start_delta_sec, 0, sizeof(s->deep_start_delta_sec));
    memset(s->deep_len_m, 0, sizeof(s->deep_len_m));
}

/*
 * Waits for the caller to say a sleep session started (START), then tracks deep periods on each
 * CONTINUE. Detected periods are only registered once the container sleep session is known to
 * be valid (ok_to_register) and are finalised on END, or forgotten on ABORT.
 */
static void deep_sleep_update(struct sleep_algo *s, kalg_time_t sample_time, uint32_t score,
                              deep_action_t action, bool ok_to_register, sleep_session_cb_t cb,
                              void *ctx) {
    const struct sleep_algo_params *p = &s->params;

    switch (action) {
    case DEEP_ACTION_START:
        deep_sleep_clear(s);
        s->deep_sleep_start_time = sample_time;
        return;

    case DEEP_ACTION_CONTINUE:
        /* first time we may register: go back and register what was found so far as ongoing */
        if (ok_to_register && !s->deep_ok_to_register) {
            deep_sleep_register_sessions(s, sample_time, false, true, cb, ctx);
            s->deep_ok_to_register = true;
        }
        break;

    case DEEP_ACTION_ABORT:
        deep_sleep_register_sessions(s, sample_time, true, false, cb, ctx);
        deep_sleep_clear(s);
        return;

    case DEEP_ACTION_END:
        deep_sleep_register_sessions(s, sample_time, false, false, cb, ctx);
        deep_sleep_clear(s);
        return;
    }

    bool is_deep_minute = (score <= p->max_deep_score);

    uint16_t last_deep_run_size = s->deep_score_count;
    if (!is_deep_minute) {
        s->non_deep_score_count++;
        s->deep_score_count = 0;
    } else {
        s->non_deep_score_count = 0;
        s->deep_score_count++;
    }

    if (s->deep_start_time == KALG_START_TIME_NONE) {
        /* look for a start */
        if (s->deep_score_count >= p->min_deep_score_count) {
            s->deep_start_time = sample_time - (s->deep_score_count * SEC_PER_MIN);
        }
        return;
    }

    /* a deep session is in progress, work out its end time and length */
    kalg_time_t start_time = s->deep_start_time;
    kalg_time_t end_time = sample_time;

    if ((s->non_deep_score_count > 0) && (last_deep_run_size < p->min_deep_score_count)) {
        /* it ended last_deep_run_size minutes ago */
        end_time = sample_time - (last_deep_run_size * SEC_PER_MIN);
        int64_t len = (end_time - start_time) / SEC_PER_MIN;
        uint16_t len_m = len > 0 ? (uint16_t)len : 0;

        if (s->deep_num_sessions < SLEEP_MAX_DEEP_SESSIONS) {
            int64_t delta = start_time - s->deep_sleep_start_time;
            s->deep_start_delta_sec[s->deep_num_sessions] = delta > 0 ? (uint16_t)delta : 0;
            s->deep_len_m[s->deep_num_sessions] = len_m;
            s->deep_num_sessions++;
        }
        /* wait for another one */
        s->deep_start_time = KALG_START_TIME_NONE;
    }

    if (s->deep_ok_to_register) {
        report(cb, ctx, SLEEP_SESSION_DEEP, start_time, end_time - start_time, true, false);
    }
}

/* ----------------------------------------------------------------------------------------- */
/* Sleep detection */

/* weighted sum of the VMCs around index i */
static uint32_t compute_sleep_score(const struct sleep_minute *samples, int i) {
    static const int weights[SLEEP_FILTER_WIDTH] = {10, 15, 28, 31, 85, 15, 10, 0, 0};
    const int weight_divisor = 100;

    uint32_t score = 0;
    for (int j = 0; j < SLEEP_FILTER_WIDTH; j++) {
        score += weights[j] * samples[i - SLEEP_HALF_WIDTH + j].vmc;
    }
    return score / weight_divisor;
}

/*
 * Add this minute to the history and update running stats.
 * Returns true if there is enough history to compute the score for a minute.
 */
static bool sleep_update_stats(struct sleep_algo *s, kalg_time_t utc_now, uint16_t vmc,
                               uint8_t orientation, uint32_t *score_ret,
                               kalg_time_t *sample_utc_ret, bool *is_sleep_minute_ret) {
    const struct sleep_algo_params *p = &s->params;

    const unsigned int history_capacity = KALG_ARRAY_LEN(s->minute_history);
    if (s->num_history_entries >= history_capacity) {
        memmove(s->minute_history, s->minute_history + 1,
                (history_capacity - 1) * sizeof(struct sleep_minute));
        s->num_history_entries--;
    }
    s->minute_history[s->num_history_entries++] = (struct sleep_minute){
        .vmc = vmc,
        .orientation = orientation,
    };

    bool not_worn = not_worn_update(s, utc_now, vmc, orientation);

    /* need at least a filter's worth of data */
    if (s->num_history_entries < history_capacity) {
        return false;
    }

    /* the minute scored starts SLEEP_HALF_WIDTH + 1 minutes ago */
    kalg_time_t sample_utc = utc_now - ((SLEEP_HALF_WIDTH + 1) * SEC_PER_MIN);
    uint32_t score = compute_sleep_score(s->minute_history, SLEEP_HALF_WIDTH);
    bool is_sleep_minute = ((score <= p->max_sleep_minute_score) && !not_worn);

    if (is_sleep_minute) {
        s->current_stats.consecutive_sleep_minutes++;
        s->current_stats.consecutive_awake_minutes = 0;
    } else {
        s->current_stats.consecutive_sleep_minutes = 0;
        s->current_stats.consecutive_awake_minutes++;
    }
    if (score > p->min_valid_vmc) {
        s->current_stats.num_non_zero_minutes++;
    }
    if (s->current_stats.start_time != KALG_START_TIME_NONE) {
        s->current_stats.vmc_sum += KALG_MIN(p->vmc_clip, vmc);
    }

    s->last_sample_utc = sample_utc;

    *score_ret = score;
    *sample_utc_ret = sample_utc;
    *is_sleep_minute_ret = is_sleep_minute;
    return true;
}

/* start a new sleep session or decide that the current one has ended */
static void sleep_update_session_state(struct sleep_algo *s, kalg_time_t sample_utc,
                                       uint16_t vmc, uint32_t score,
                                       unsigned minutes_since_sleep_started, bool shutting_down,
                                       sleep_session_cb_t cb, void *ctx,
                                       kalg_time_t *sleep_end_time, bool *reject_session) {
    const struct sleep_algo_params *p = &s->params;

    unsigned pct_non_zero = 0;
    uint16_t avg_vmc = 0;
    if (s->current_stats.start_time != KALG_START_TIME_NONE) {
        pct_non_zero = (s->current_stats.num_non_zero_minutes * 100) / minutes_since_sleep_started;
        avg_vmc = s->current_stats.vmc_sum / minutes_since_sleep_started;
    }

    *reject_session = false;
    *sleep_end_time = KALG_START_TIME_NONE;

    if (s->current_stats.start_time == KALG_START_TIME_NONE) {
        /* not asleep yet, see if sleep should start */
        if (s->current_stats.consecutive_sleep_minutes >= p->min_sleep_minutes) {
            s->current_stats.start_time =
                sample_utc - (s->current_stats.consecutive_sleep_minutes * SEC_PER_MIN);
            s->current_stats.num_non_zero_minutes = 0;
            s->current_stats.vmc_sum = 0;

            deep_sleep_update(s, s->current_stats.start_time, score, DEEP_ACTION_START, false,
                              cb, ctx);
        }
        return;
    }

    /* asleep, see if we should wake yet */
    uint32_t wake_minutes_threshold = (minutes_since_sleep_started < p->max_wake_minute_early_offset)
                                    ? p->max_wake_minutes_early
                                    : p->max_wake_minutes_late;

    if (not_worn_during_session(s, s->current_stats.start_time, minutes_since_sleep_started,
                                true)) {
        *sleep_end_time = sample_utc;
        *reject_session = true;
    } else if (s->current_stats.consecutive_awake_minutes >= wake_minutes_threshold) {
        *sleep_end_time = sample_utc - (s->current_stats.consecutive_awake_minutes * SEC_PER_MIN);
    } else if (vmc > p->force_wake_minute_vmc) {
        *sleep_end_time = sample_utc;
    } else if (score > p->force_wake_minute_score) {
        *sleep_end_time = sample_utc;
    } else if ((minutes_since_sleep_started > p->min_sleep_len_for_active_pct_check)
            && (pct_non_zero > p->max_active_minutes_pct)) {
        /* too many awake minutes */
        *sleep_end_time = sample_utc;
        *reject_session = true;
    } else if ((minutes_since_sleep_started > p->min_sleep_len_for_active_pct_check)
            && (avg_vmc > p->max_avg_vmc)) {
        /* too high an average VMC */
        *sleep_end_time = sample_utc;
        *reject_session = true;
    } else if (shutting_down) {
        *sleep_end_time = sample_utc;
    }
}

static void sleep_activity_update(struct sleep_algo *s, kalg_time_t utc_now, uint16_t vmc,
                                  uint8_t orientation, bool shutting_down,
                                  sleep_session_cb_t cb, void *ctx) {
    const struct sleep_algo_params *p = &s->params;

    uint32_t score = 0;
    kalg_time_t sample_utc = 0;
    bool is_sleep_minute = false;

    if (shutting_down) {
        /* re-run the end detection on the last scored minute with the shutting down constraint */
        sample_utc = s->last_sample_utc;
    } else if (!sleep_update_stats(s, utc_now, vmc, orientation, &score, &sample_utc,
                                   &is_sleep_minute)) {
        return;
    }

    unsigned minutes_since_sleep_started = 0;
    if (s->current_stats.start_time != KALG_START_TIME_NONE) {
        minutes_since_sleep_started = (sample_utc - s->current_stats.start_time) / SEC_PER_MIN;
    }

    bool reject_session;
    kalg_time_t sleep_end_time;
    sleep_update_session_state(s, sample_utc, vmc, score, minutes_since_sleep_started,
                               shutting_down, cb, ctx, &sleep_end_time, &reject_session);

    if (sleep_end_time != KALG_START_TIME_NONE) {
        /* reached the end of a sleep cycle, validate it */
        uint16_t session_len_m = (sleep_end_time - s->current_stats.start_time) / SEC_PER_MIN;

        if (minutes_since_sleep_started < p->min_sleep_cycle_len_minutes) {
            reject_session = true;
        }

        if (not_worn_during_session(s, s->current_stats.start_time, session_len_m, false)) {
            reject_session = true;
        }

        if (!reject_session) {
            report(cb, ctx, SLEEP_SESSION_SLEEP, s->current_stats.start_time,
                   session_len_m * SEC_PER_MIN, false, false);

            /* END clears the deep sleep state, so total it up first */
            uint16_t deep_m = deep_total_m(s, sample_utc);
            deep_sleep_update(s, sample_utc, score, DEEP_ACTION_END, true, cb, ctx);

            s->summary_stats = (struct sleep_stats){
                .sleep_start_utc = s->current_stats.start_time,
                .uncertain_start_utc = 0,
                .sleep_len_m = session_len_m,
                .deep_len_m = deep_m,
            };
        } else {
            /* delete the previously reported ongoing session */
            report(cb, ctx, SLEEP_SESSION_SLEEP, s->current_stats.start_time,
                   session_len_m * SEC_PER_MIN, true, true);

            deep_sleep_update(s, sample_utc, score, DEEP_ACTION_ABORT, false, cb, ctx);

            if (s->summary_stats.sleep_start_utc == s->current_stats.start_time) {
                memset(&s->summary_stats, 0, sizeof(s->summary_stats));
            }
        }
        memset(&s->current_stats, 0, sizeof(s->current_stats));
        return;
    }

    /* sleep has not ended */
    if (s->current_stats.start_time != KALG_START_TIME_NONE) {
        if (minutes_since_sleep_started >= p->min_sleep_cycle_len_minutes) {
            report(cb, ctx, SLEEP_SESSION_SLEEP, s->current_stats.start_time,
                   minutes_since_sleep_started * SEC_PER_MIN, true, false);

            const int max_uncertain_m = p->max_wake_minutes_early + SLEEP_HALF_WIDTH + 1;
            s->summary_stats.sleep_start_utc = s->current_stats.start_time;
            s->summary_stats.uncertain_start_utc = utc_now - (max_uncertain_m * SEC_PER_MIN);
            s->summary_stats.sleep_len_m =
                (s->summary_stats.uncertain_start_utc - s->summary_stats.sleep_start_utc)
                / SEC_PER_MIN;
        }

        bool ok_to_register = (minutes_since_sleep_started >= p->min_sleep_cycle_len_minutes);
        deep_sleep_update(s, sample_utc, score, DEEP_ACTION_CONTINUE, ok_to_register, cb, ctx);

        if (ok_to_register) {
            s->summary_stats.deep_len_m = deep_total_m(s, sample_utc);
        }
    }
}

void sleep_algo_update(struct sleep_algo *s, kalg_time_t utc_now, uint16_t vmc,
                       uint8_t orientation, bool shutting_down, sleep_session_cb_t cb,
                       void *ctx) {
    if (!shutting_down) {
        /* time travel (clock set, long gap) would wreck the state machines */
        if ((utc_now < s->last_update_utc) || (utc_now > (s->last_update_utc + MAX_UPDATE_GAP_S))) {
            sleep_algo_reset(s);
        }
        s->last_update_utc = utc_now;
    }

    sleep_activity_update(s, utc_now, vmc, orientation, shutting_down, cb, ctx);
}
