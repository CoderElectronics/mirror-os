#pragma once

#include <zephyr/kernel.h>

/* Custom Management Group ID (64 and above are reserved for user/custom implementations) */
#define MGMT_GROUP_ID_CUSTOM    64

/* Custom Command IDs */
#define CUSTOM_CMD_LIST_FILES   0
#define CUSTOM_CMD_DELETE_FILE  1

/**
 * @brief Registers the custom MCUMGR callbacks.
 *
 * Call this function during initialization (e.g., in main.c)
 * before processing SMP frames.
 */
void mgmt_handlers_init(void);
