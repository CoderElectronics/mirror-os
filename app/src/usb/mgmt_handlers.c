#include <zephyr/kernel.h>
#include <zephyr/fs/fs.h>
#include <zephyr/logging/log.h>
#include <zephyr/mgmt/mcumgr/mgmt/mgmt.h>
#include <zephyr/mgmt/mcumgr/smp/smp.h>
#include <zephyr/mgmt/mcumgr/mgmt/handlers.h>
#include <zcbor_common.h>
#include <zcbor_decode.h>
#include <zcbor_encode.h>

#include "mgmt_handlers.h"

LOG_MODULE_REGISTER(mgmt_callbacks, LOG_LEVEL_INF);

/*
 * Handler for CUSTOM_CMD_LIST_FILES (Read Command)
 */
static int list_files_handler(struct smp_streamer *ctxt)
{
    zcbor_state_t *zse = ctxt->writer->zs;
    zcbor_state_t *zsd = ctxt->reader->zs;
    bool ok;
    struct zcbor_string path = {0};
    char path_str[64];
    struct fs_dir_t dirp;
    struct fs_dirent entry;
    int rc = 0;

    /* 1. Decode incoming payload for the 'path' parameter */
    ok = zcbor_map_start_decode(zsd);
    if (ok) {
        do {
            struct zcbor_string key;
            ok = zcbor_tstr_decode(zsd, &key);
            if (ok) {
                if (key.len == 4 && memcmp(key.value, "path", 4) == 0) {
                    ok = zcbor_tstr_decode(zsd, &path);
                } else {
                    ok = zcbor_any_skip(zsd, NULL);
                }
            }
        } while (ok);

        /* ok becomes false when the map end marker is hit.
         * zcbor_map_end_decode confirms it was a valid end. */
        ok = zcbor_map_end_decode(zsd);
    }

    if (!ok || path.len == 0 || path.len >= sizeof(path_str)) {
        LOG_ERR("Invalid or missing 'path' parameter");
        return MGMT_ERR_EINVAL;
    }

    memcpy(path_str, path.value, path.len);
    path_str[path.len] = '\0';

    fs_dir_t_init(&dirp);
    rc = fs_opendir(&dirp, path_str);

    /* 2. Start encoding the response payload */
    ok = zcbor_tstr_put_lit(zse, "files") &&
         zcbor_list_start_encode(zse, 50);

    if (rc == 0) {
        while (1) {
            rc = fs_readdir(&dirp, &entry);
            if (rc || entry.name[0] == '\0') {
                break;
            }
            if (entry.type == FS_DIR_ENTRY_FILE) {
                ok = ok && zcbor_tstr_put_term(zse, entry.name, strlen(entry.name));
            }
        }
        fs_closedir(&dirp);
        rc = 0;
    } else {
        LOG_ERR("Failed to open dir: %s (err %d)", path_str, rc);
    }

    ok = ok && zcbor_list_end_encode(zse, 50);

    /* Append command status code (rc) */
    ok = ok && zcbor_tstr_put_lit(zse, "rc") && zcbor_int32_put(zse, rc);

    return ok ? MGMT_ERR_EOK : MGMT_ERR_EMSGSIZE;
}

/*
 * Handler for CUSTOM_CMD_DELETE_FILE (Write Command)
 */
static int delete_file_handler(struct smp_streamer *ctxt)
{
    zcbor_state_t *zse = ctxt->writer->zs;
    zcbor_state_t *zsd = ctxt->reader->zs;
    bool ok;
    struct zcbor_string path = {0};
    char path_str[64];
    int rc = 0;

    /* 1. Decode incoming payload for the 'path' parameter */
    ok = zcbor_map_start_decode(zsd);
    if (ok) {
        do {
            struct zcbor_string key;
            ok = zcbor_tstr_decode(zsd, &key);
            if (ok) {
                if (key.len == 4 && memcmp(key.value, "path", 4) == 0) {
                    ok = zcbor_tstr_decode(zsd, &path);
                } else {
                    ok = zcbor_any_skip(zsd, NULL);
                }
            }
        } while (ok);

        ok = zcbor_map_end_decode(zsd);
    }

    if (!ok || path.len == 0 || path.len >= sizeof(path_str)) {
        LOG_ERR("Invalid or missing 'path' parameter");
        return MGMT_ERR_EINVAL;
    }

    memcpy(path_str, path.value, path.len);
    path_str[path.len] = '\0';

    /* 2. Execute FS unlink */
    rc = fs_unlink(path_str);
    if (rc != 0) {
        LOG_WRN("Failed to delete file: %s (err %d)", path_str, rc);
    } else {
        LOG_INF("Deleted file: %s", path_str);
    }

    /* 3. Encode the response payload */
    ok = zcbor_tstr_put_lit(zse, "rc") && zcbor_int32_put(zse, rc);

    return ok ? MGMT_ERR_EOK : MGMT_ERR_EMSGSIZE;
}

static const struct mgmt_handler custom_mgmt_handlers[] = {
    [CUSTOM_CMD_LIST_FILES] = {
        .mh_read  = list_files_handler,
        .mh_write = NULL,
    },
    [CUSTOM_CMD_DELETE_FILE] = {
        .mh_read  = NULL,
        .mh_write = delete_file_handler,
    },
};

static struct mgmt_group custom_mgmt_group = {
    .mg_handlers       = custom_mgmt_handlers,
    .mg_handlers_count = ARRAY_SIZE(custom_mgmt_handlers),
    .mg_group_id       = MGMT_GROUP_ID_CUSTOM,
};

void mgmt_handlers_init(void)
{
    mgmt_register_group(&custom_mgmt_group);
    LOG_INF("MCUMGR group registered (ID: %d)", MGMT_GROUP_ID_CUSTOM);
}
