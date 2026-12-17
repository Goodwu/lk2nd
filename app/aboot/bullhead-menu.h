/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef BULLHEAD_MENU_H
#define BULLHEAD_MENU_H

#include <stdbool.h>
#include <stdint.h>

enum bullhead_key {
	BULLHEAD_VOLUME_UP = 1 << 0,
	BULLHEAD_VOLUME_DOWN = 1 << 1,
	BULLHEAD_POWER = 1 << 2,
};

struct bullhead_menu_io {
	bool (*show_prompt)(void *ctx);
	void (*show_countdown)(void *ctx, unsigned seconds);
	int (*read_keys)(void *ctx);
	uint32_t (*now_ms)(void *ctx);
	void (*sleep_ms)(void *ctx, unsigned ms);
	void *ctx;
};

bool bullhead_choose_linux(const struct bullhead_menu_io *io);
bool bullhead_boot_menu(void);
void bullhead_show_starting(bool linux_requested);
void bullhead_show_android_fallback(void);

#endif
