#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#include "config_store.h"

LOG_MODULE_REGISTER(config_store, LOG_LEVEL_INF);

/* every key is stored in the settings subsystem under this subtree */
#define SUBTREE "cfg"

struct entry {
    bool used;
    uint8_t len;
    char key[CONFIG_STORE_MAX_KEY_LEN + 1];
    uint8_t data[CONFIG_STORE_MAX_VALUE_LEN];
};

struct config_store {
    struct entry entries[CONFIG_STORE_MAX_ENTRIES];
    struct k_mutex lock;
};

static struct config_store store;
static bool store_ready = false;

static bool key_valid(const char *key) {
    if (!key) {
        return false;
    }

    size_t len = strlen(key);
    if (len == 0 || len > CONFIG_STORE_MAX_KEY_LEN) {
        return false;
    }

    for (size_t i = 0; i < len; i++) {
        char c = key[i];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                  c == '_' || c == '-' || c == '.' || c == '/';
        if (!ok) {
            return false;
        }
    }

    /* the settings subsystem splits names on '/', empty path parts are not allowed */
    return key[0] != '/' && key[len - 1] != '/' && strstr(key, "//") == NULL;
}

static struct entry *find_entry(struct config_store *cs, const char *key) {
    for (int i = 0; i < CONFIG_STORE_MAX_ENTRIES; i++) {
        if (cs->entries[i].used && strcmp(cs->entries[i].key, key) == 0) {
            return &cs->entries[i];
        }
    }
    return NULL;
}

static struct entry *free_entry(struct config_store *cs) {
    for (int i = 0; i < CONFIG_STORE_MAX_ENTRIES; i++) {
        if (!cs->entries[i].used) {
            return &cs->entries[i];
        }
    }
    return NULL;
}

/* name in the settings subsystem, "cfg/<key>" */
static void settings_name(char *out, size_t out_len, const char *key) {
    snprintf(out, out_len, SUBTREE "/%s", key);
}

/* called by the settings subsystem for every stored value while loading */
static int load_handler(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg) {
    if (!key_valid(key) || len == 0 || len > CONFIG_STORE_MAX_VALUE_LEN) {
        LOG_WRN("skip val \"%s\"", key ? key : "?");
        return 0;
    }

    struct entry *e = find_entry(&store, key);
    if (!e) {
        e = free_entry(&store);
    }
    if (!e) {
        LOG_WRN("store full, drop \"%s\"", key);
        return 0;
    }

    ssize_t read = read_cb(cb_arg, e->data, len);
    if (read <= 0) {
        e->used = false;
        return 0;
    }

    e->used = true;
    e->len = read;
    strncpy(e->key, key, sizeof(e->key) - 1);
    e->key[sizeof(e->key) - 1] = '\0';
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(config_store, SUBTREE, NULL, load_handler, NULL, NULL);

struct config_store *config_store_init(void) {
    if (store_ready) {
        return &store;
    }

    k_mutex_init(&store.lock);

    int ret = settings_subsys_init();
    if (ret < 0) {
        LOG_ERR("init err %d", ret);
        return NULL;
    }

    ret = settings_load_subtree(SUBTREE);
    if (ret < 0) {
        LOG_ERR("load err %d", ret);
        return NULL;
    }

    store_ready = true;

    int count = 0;
    for (int i = 0; i < CONFIG_STORE_MAX_ENTRIES; i++) {
        count += store.entries[i].used;
    }
    LOG_INF("init done, %d values", count);
    return &store;
}

struct config_store *config_store_handle(void) {
    return store_ready ? &store : NULL;
}

int config_store_get(struct config_store *cs, const char *key, void *buf, size_t buf_len) {
    if (!cs) {
        return -ENODEV;
    }
    if (!key_valid(key) || (!buf && buf_len)) {
        return -EINVAL;
    }

    k_mutex_lock(&cs->lock, K_FOREVER);

    int ret;
    const struct entry *e = find_entry(cs, key);

    if (!e) {
        ret = -ENOENT;
    } else if (e->len > buf_len) {
        ret = -ENOBUFS;
    } else {
        memcpy(buf, e->data, e->len);
        ret = e->len;
    }

    k_mutex_unlock(&cs->lock);
    return ret;
}

int config_store_set(struct config_store *cs, const char *key, const void *value, size_t len) {
    if (!cs) {
        return -ENODEV;
    }
    if (!key_valid(key) || !value || len == 0 || len > CONFIG_STORE_MAX_VALUE_LEN) {
        return -EINVAL;
    }

    k_mutex_lock(&cs->lock, K_FOREVER);

    int ret = 0;
    struct entry *e = find_entry(cs, key);

    if (e && e->len == len && memcmp(e->data, value, len) == 0) {
        goto out; /* already stored, skip the flash write */
    }

    if (!e) {
        e = free_entry(cs);
        if (!e) {
            ret = -ENOSPC;
            goto out;
        }
    }

    /* the cache only changes once the file has the new value */
    char name[SETTINGS_MAX_NAME_LEN + 1];
    settings_name(name, sizeof(name), key);

    ret = settings_save_one(name, value, len);
    if (ret < 0) {
        LOG_ERR("unable to save \"%s\" (%d)", key, ret);
        goto out;
    }

    e->used = true;
    e->len = len;
    strncpy(e->key, key, sizeof(e->key) - 1);
    e->key[sizeof(e->key) - 1] = '\0';
    memcpy(e->data, value, len);
    ret = 0;

out:
    k_mutex_unlock(&cs->lock);
    return ret;
}

int config_store_delete(struct config_store *cs, const char *key) {
    if (!cs) {
        return -ENODEV;
    }
    if (!key_valid(key)) {
        return -EINVAL;
    }

    k_mutex_lock(&cs->lock, K_FOREVER);

    int ret = 0;
    struct entry *e = find_entry(cs, key);

    if (e) {
        char name[SETTINGS_MAX_NAME_LEN + 1];
        settings_name(name, sizeof(name), key);

        ret = settings_delete(name);
        if (ret < 0) {
            LOG_ERR("unable to delete \"%s\" (%d)", key, ret);
        } else {
            e->used = false;
            ret = 0;
        }
    }

    k_mutex_unlock(&cs->lock);
    return ret;
}

int config_store_erase_all(struct config_store *cs) {
    if (!cs) {
        return -ENODEV;
    }

    k_mutex_lock(&cs->lock, K_FOREVER);

    /* the settings backend opens the file for every operation, so nothing holds it open */
    int ret = fs_unlink(CONFIG_SETTINGS_FILE_PATH);
    if (ret == -ENOENT) {
        ret = 0;
    }

    if (ret < 0) {
        LOG_ERR("could not remove " CONFIG_SETTINGS_FILE_PATH " (%d)", ret);
    } else {
        memset(cs->entries, 0, sizeof(cs->entries));
        LOG_INF("config erased");
    }

    k_mutex_unlock(&cs->lock);
    return ret;
}

bool config_store_has(struct config_store *cs, const char *key) {
    if (!cs || !key_valid(key)) {
        return false;
    }

    k_mutex_lock(&cs->lock, K_FOREVER);
    bool has = find_entry(cs, key) != NULL;
    k_mutex_unlock(&cs->lock);
    return has;
}

/* reads a value that must be exactly `size` bytes, so a key reused for something else is "missing" */
static int get_fixed(struct config_store *cs, const char *key, void *value, size_t size) {
    uint8_t buf[CONFIG_STORE_MAX_VALUE_LEN];
    int ret = config_store_get(cs, key, buf, sizeof(buf));

    if (ret < 0) {
        return ret;
    }
    if ((size_t)ret != size) {
        return -ENOENT;
    }

    memcpy(value, buf, size);
    return 0;
}

int config_store_get_i32(struct config_store *cs, const char *key, int32_t *value) {
    return get_fixed(cs, key, value, sizeof(*value));
}

int config_store_set_i32(struct config_store *cs, const char *key, int32_t value) {
    return config_store_set(cs, key, &value, sizeof(value));
}

int32_t config_store_get_i32_or(struct config_store *cs, const char *key, int32_t fallback) {
    int32_t value;

    return config_store_get_i32(cs, key, &value) == 0 ? value : fallback;
}

int config_store_get_bool(struct config_store *cs, const char *key, bool *value) {
    uint8_t raw;
    int ret = get_fixed(cs, key, &raw, sizeof(raw));

    if (ret == 0) {
        *value = raw != 0;
    }
    return ret;
}

int config_store_set_bool(struct config_store *cs, const char *key, bool value) {
    uint8_t raw = value ? 1 : 0;

    return config_store_set(cs, key, &raw, sizeof(raw));
}

bool config_store_get_bool_or(struct config_store *cs, const char *key, bool fallback) {
    bool value;

    return config_store_get_bool(cs, key, &value) == 0 ? value : fallback;
}

int config_store_get_str(struct config_store *cs, const char *key, char *buf, size_t buf_len) {
    if (!buf || buf_len == 0) {
        return -EINVAL;
    }

    /* room for the terminator */
    int ret = config_store_get(cs, key, buf, buf_len - 1);
    if (ret >= 0) {
        buf[ret] = '\0';
    }
    return ret;
}

int config_store_set_str(struct config_store *cs, const char *key, const char *str) {
    if (!str) {
        return -EINVAL;
    }

    return config_store_set(cs, key, str, strlen(str));
}
