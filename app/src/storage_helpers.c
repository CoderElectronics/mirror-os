#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/fs/fs.h>

#include "storage_helpers.h"

int check_create_dir(const char *path)
{
    char buf[128];
    struct fs_dirent st;
    int ret;

    if (!path || path[0] != '/' || strlen(path) >= sizeof(buf)) {
        return -EINVAL;
    }
    strcpy(buf, path);

    /* Create parents, skipping the mount point (first component) */
    char *p = strchr(buf + 1, '/');
    while (p && (p = strchr(p + 1, '/'))) {
        *p = '\0';
        ret = fs_mkdir(buf);
        *p = '/';
        if (ret && ret != -EEXIST) {
            return ret;
        }
    }

    ret = fs_mkdir(buf);
    if (ret == -EEXIST) {
        ret = (fs_stat(buf, &st) == 0 && st.type == FS_DIR_ENTRY_DIR) ? 0 : -ENOTDIR;
    }

    return ret;
}

int erase_dir(const char *dir)
{
    for (;;) {
        struct fs_dir_t d;
        struct fs_dirent e;
        char path[128];
        int ret;

        fs_dir_t_init(&d);
        ret = fs_opendir(&d, dir);
        if (ret) {
            return ret;
        }

        /* Always re-read the first entry: unlinking while iterating can skip entries */
        ret = fs_readdir(&d, &e);
        fs_closedir(&d);
        if (ret || !e.name[0]) {
            return ret;
        }

        if (snprintf(path, sizeof(path), "%s/%s", dir, e.name) >= (int)sizeof(path)) {
            return -ENAMETOOLONG;
        }

        if (e.type == FS_DIR_ENTRY_DIR) {
            ret = erase_dir(path);
            if (ret) {
                return ret;
            }
        }

        ret = fs_unlink(path);
        if (ret) {
            return ret;
        }
    }
}
