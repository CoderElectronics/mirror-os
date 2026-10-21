#pragma once

/*
 * Kraepelin sleep detection: sleep sessions, deep ("restful") sleep sessions and not-worn
 * rejection. OS independent.
 *
 * Call sleep_algo_update() once per minute with the VMC and orientation from
 * kalg_motion_minute_stats(). Sessions are reported through a callback:
 *   - a session reported with ongoing = true may keep growing and be reported again
 *   - ongoing = false means the session finished and is final
 *   - deleted = true means a previously reported session was rejected and should be dropped
 * Sleep is detected with a delay of about KALG_SLEEP_HALF_WIDTH + 1 minutes.
 */

#include "sensing/common/kalg_common.h"

#define SLEEP_HALF_WIDTH         4
#define SLEEP_FILTER_WIDTH       (2 * SLEEP_HALF_WIDTH + 1)
#define SLEEP_MAX_DEEP_SESSIONS  8
#define SLEEP_NOT_WORN_SECTIONS  3

typedef enum {
    SLEEP_SESSION_SLEEP,
    SLEEP_SESSION_DEEP,
} sleep_session_type_t;

typedef void (*sleep_session_cb_t)(void *ctx, sleep_session_type_t type, kalg_time_t start_utc,
                                   uint32_t duration_s, bool ongoing, bool deleted);

struct sleep_stats {
    kalg_time_t sleep_start_utc;
    /* the last minutes of an ongoing session are not yet certain, 0 when not ongoing */
    kalg_time_t uncertain_start_utc;
    uint16_t sleep_len_m;
    /* minutes of deep (restful) sleep detected within this session so far */
    uint16_t deep_len_m;
};

struct sleep_algo_params {
    /* weighted VMC integral around a minute (score) <= this makes it a "sleep minute" */
    uint16_t max_sleep_minute_score;
    /* score or VMC above these for even one minute means we are awake */
    uint16_t force_wake_minute_score;
    uint16_t force_wake_minute_vmc;
    /* this many sleep minutes in a row start a session */
    uint16_t min_sleep_minutes;
    /* this many awake minutes in a row end it, with a stricter limit early in the session */
    uint16_t max_wake_minute_early_offset;
    uint16_t max_wake_minutes_early;
    uint16_t max_wake_minutes_late;
    uint16_t min_sleep_cycle_len_minutes;
    /* scores at or below this count as no movement */
    uint16_t min_valid_vmc;
    /* a session needs to be sparse in activity and low in average VMC */
    uint16_t max_active_minutes_pct;
    uint16_t max_avg_vmc;
    uint16_t vmc_clip;
    uint16_t min_sleep_len_for_active_pct_check;

    /* deep sleep */
    uint16_t max_deep_score;
    uint16_t min_deep_score_count;
    uint16_t min_minutes_after_sleep_entry;

    /* not worn */
    uint16_t max_non_worn_vmc;
    uint16_t min_worn_vmc;
    uint16_t max_low_vmc_run_m;
};

struct sleep_minute {
    uint16_t vmc;
    uint8_t orientation;
};

struct sleep_session_stats {
    kalg_time_t start_time;
    uint16_t num_non_zero_minutes;
    uint32_t vmc_sum;
    uint16_t consecutive_sleep_minutes;
    uint16_t consecutive_awake_minutes;
};

struct sleep_algo {
    struct sleep_algo_params params;

    /* sleep */
    uint8_t num_history_entries;
    struct sleep_minute minute_history[SLEEP_FILTER_WIDTH];
    struct sleep_session_stats current_stats;
    struct sleep_stats summary_stats;
    kalg_time_t last_sample_utc;

    /* deep sleep */
    kalg_time_t deep_sleep_start_time;
    kalg_time_t deep_start_time;
    uint16_t deep_score_count;
    uint16_t non_deep_score_count;
    bool deep_ok_to_register;
    uint8_t deep_num_sessions;
    uint16_t deep_start_delta_sec[SLEEP_MAX_DEEP_SESSIONS];
    uint16_t deep_len_m[SLEEP_MAX_DEEP_SESSIONS];

    /* not worn, index 0 is the most recent */
    uint16_t maybe_not_worn_count;
    uint8_t prev_orientation;
    uint16_t prev_vmc;
    kalg_time_t potential_not_worn_start[SLEEP_NOT_WORN_SECTIONS];
    uint16_t potential_not_worn_len_m[SLEEP_NOT_WORN_SECTIONS];

    kalg_time_t last_update_utc;
};

/* Pebble tuned defaults. The accelerometer noise floor differs per part, see the VMC params. */
void sleep_algo_default_params(struct sleep_algo_params *params);

/* params may be NULL for the defaults */
void sleep_algo_init(struct sleep_algo *s, const struct sleep_algo_params *params);

/* drop all state without reporting anything */
void sleep_algo_reset(struct sleep_algo *s);

/*
 * Process one minute. With shutting_down = true no new data is added and any session in
 * progress is ended (and validated) immediately, use it when turning tracking off.
 * A jump in utc_now (backwards, or more than 5 minutes forwards) resets the state.
 */
void sleep_algo_update(struct sleep_algo *s, kalg_time_t utc_now, uint16_t vmc,
                       uint8_t orientation, bool shutting_down, sleep_session_cb_t cb,
                       void *ctx);

void sleep_algo_get_stats(const struct sleep_algo *s, struct sleep_stats *stats);
