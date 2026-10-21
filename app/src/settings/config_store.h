#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * Managed configuration store: small named values (brightness, units, ...) that survive reboots.
 * Built on the Zephyr settings subsystem with the file backend, the data lives in the file named
 * by CONFIG_SETTINGS_FILE_PATH (/storage/config.bin) on the internal LittleFS partition.
 *
 * All values are cached in RAM when the store starts, so reads never touch flash. Writes go
 * through to the file right away, and a write of the value that is already stored does nothing,
 * so it is fine to set a value from a UI handler without worrying about flash wear.
 *
 * Get a handle once and pass it around, like the other HALs:
 *
 *     struct config_store *config = config_store_init();     // main.c, after the hardware is up
 *     ...
 *     struct config_store *config = config_store_handle();   // anywhere else
 *     int32_t brightness = config_store_get_i32_or(config, "display/brightness", 5);
 *     config_store_set_i32(config, "display/brightness", 7);
 *
 * Keys are paths made of letters, digits and "_-./", up to CONFIG_STORE_MAX_KEY_LEN characters,
 * like "display/brightness". Thread safe. A NULL handle makes every call return -ENODEV, so a
 * failed config_store_init() does not need special handling at the call sites.
 */

#define CONFIG_STORE_MAX_ENTRIES   24
#define CONFIG_STORE_MAX_KEY_LEN   32
#define CONFIG_STORE_MAX_VALUE_LEN 48

struct config_store;
struct config_store *config_store_init(void);
struct config_store *config_store_handle(void);

/*
 * Raw values. get returns the number of bytes copied, -ENOENT if the key does not exist,
 * -ENOBUFS if buf is too small. set returns 0, -EINVAL for a bad key or a value longer than
 * CONFIG_STORE_MAX_VALUE_LEN (or empty), -ENOSPC if the store is full, or the error from the
 * file backend (the stored value is then unchanged).
 */
int config_store_get(struct config_store *cs, const char *key, void *buf, size_t buf_len);
int config_store_set(struct config_store *cs, const char *key, const void *value, size_t len);

/* 0 on success, also if it did not exist. */
int config_store_delete(struct config_store *cs, const char *key);

/*
 * Forgets every value and removes the config file. 0 on success, also if there was no file.
 * Code that already read its values keeps using them until it reads again, usually the next boot,
 * when everything is back to its defaults.
 */
int config_store_erase_all(struct config_store *cs);
bool config_store_has(struct config_store *cs, const char *key);

/*
 * Typed helpers. get returns 0 and fills *value, or -ENOENT if the key is missing or holds a value
 * of a different size. The _or variants return the default instead of an error.
 */
int config_store_get_i32(struct config_store *cs, const char *key, int32_t *value);
int config_store_set_i32(struct config_store *cs, const char *key, int32_t value);
int32_t config_store_get_i32_or(struct config_store *cs, const char *key, int32_t fallback);

int config_store_get_bool(struct config_store *cs, const char *key, bool *value);
int config_store_set_bool(struct config_store *cs, const char *key, bool value);
bool config_store_get_bool_or(struct config_store *cs, const char *key, bool fallback);

/* Strings are stored without the terminator and get one added. The _get length excludes it. */
int config_store_get_str(struct config_store *cs, const char *key, char *buf, size_t buf_len);
int config_store_set_str(struct config_store *cs, const char *key, const char *str);
