/*
 * Copyright (c) 2021 Nordic Semiconductor ASA
 * SPDX-License-Identifier: Apache-2.0
 */

/*#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(main, CONFIG_APP_LOG_LEVEL);

int main(void) {
  printk("Mirror OS\n");

  while (1) {
    printk("Loop running...\n");

    k_sleep(K_MSEC(2000));
  }

  return 0;
}*/

/*
 * Mounts a LittleFS file system on the external MX25R6435F flash and
 * increments a counter stored in a file every time the program runs.
 *
 * If the partition doesn't already hold a valid littlefs image (e.g. first
 * flash of a fresh chip), fs_mount() formats it automatically.
 */

/*
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/fs/fs.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/logging/log.h>
#include <stdint.h>

LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);

#define PARTITION_NODE   DT_NODELABEL(lfs1)
#define COUNTER_FILE_PATH "/lfs1/boot_count.bin"

FS_FSTAB_DECLARE_ENTRY(PARTITION_NODE);

static int littlefs_mount(struct fs_mount_t *mp)
{
	int rc = fs_mount(mp);

	if (rc < 0) {
		LOG_ERR("Failed to mount %s: %d", mp->mnt_point, rc);
		return rc;
	}

	LOG_INF("%s mounted", mp->mnt_point);
	return 0;
}

static int read_and_increment_counter(uint32_t *out_value)
{
	struct fs_file_t file;
	uint32_t value = 0;
	ssize_t rc;

	fs_file_t_init(&file);

	rc = fs_open(&file, COUNTER_FILE_PATH, FS_O_CREATE | FS_O_RDWR);
	if (rc < 0) {
		LOG_ERR("Failed to open %s: %d", COUNTER_FILE_PATH, (int)rc);
		return (int)rc;
	}

	rc = fs_read(&file, &value, sizeof(value));
	if (rc < 0) {
		LOG_ERR("Failed to read counter: %d", (int)rc);
		fs_close(&file);
		return (int)rc;
	}
	if (rc < (ssize_t)sizeof(value)) {
		value = 0;
	}

	value++;

	rc = fs_seek(&file, 0, FS_SEEK_SET);
	if (rc < 0) {
		LOG_ERR("Failed to seek: %d", (int)rc);
		fs_close(&file);
		return (int)rc;
	}

	rc = fs_write(&file, &value, sizeof(value));
	if (rc < 0) {
		LOG_ERR("Failed to write counter: %d", (int)rc);
		fs_close(&file);
		return (int)rc;
	}

	fs_close(&file);
	*out_value = value;
	return 0;
}

int main(void)
{
	struct fs_mount_t *mp = &FS_FSTAB_ENTRY(PARTITION_NODE);
	uint32_t boot_count;
	int rc;

	LOG_INF("MX25R6435F + LittleFS boot-counter test");

	rc = littlefs_mount(mp);
	if (rc < 0) {
		LOG_ERR("Cannot continue without a mounted file system");
		return 0;
	}

	rc = read_and_increment_counter(&boot_count);
	if (rc < 0) {
		LOG_ERR("Failed to update boot counter");
		return 0;
	}

	printk("Boot count: %u\n", boot_count);

	return 0;
}
*/
