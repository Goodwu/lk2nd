/* SPDX-License-Identifier: BSD-3-Clause */
#include "bullhead-menu.h"

#define POLL_MS 20u
#define MENU_MS 3000u
#define MAX_PRESS_MS 600u
#define ARM_SAMPLES 5u
#define DEBOUNCE_SAMPLES 3u

bool bullhead_choose_linux(const struct bullhead_menu_io *io)
{
	uint32_t started, pressed_at = 0;
	unsigned released = 0, pressed = 0;
	unsigned shown = MENU_MS / 1000;
	int candidate = 0;
	bool armed = false, confirmed = false;

	if (!io->show_prompt(io->ctx))
		return false;
	started = io->now_ms(io->ctx);

	for (unsigned i = 0; i <= MENU_MS / POLL_MS; i++) {
		int keys = io->read_keys(io->ctx);
		uint32_t now = io->now_ms(io->ctx);

		if (keys < 0 || keys & ~(BULLHEAD_VOLUME_UP | BULLHEAD_VOLUME_DOWN | BULLHEAD_POWER))
			return false;
		/* Select Linux only after a released, idle deadline sample. */
		if (now - started >= MENU_MS)
			return armed && !candidate && !keys;

		if (!armed) {
			released = keys ? 0 : released + 1;
			if (released == ARM_SAMPLES) {
				armed = true;
				released = 0;
			}
		} else if (keys) {
			if ((keys != BULLHEAD_VOLUME_UP && keys != BULLHEAD_VOLUME_DOWN) ||
			    (candidate && keys != candidate))
				return false;
			if (!candidate) {
				candidate = keys;
				pressed_at = now;
			}
			released = 0;
			if (++pressed == DEBOUNCE_SAMPLES)
				confirmed = true;
		} else if (candidate) {
			pressed = 0;
			if (++released == DEBOUNCE_SAMPLES) {
				if (confirmed)
					return now - pressed_at <= MAX_PRESS_MS &&
					       candidate == BULLHEAD_VOLUME_UP;
				candidate = 0;
			}
		}
		if (candidate && now - pressed_at > MAX_PRESS_MS)
			return false;
		if (i == MENU_MS / POLL_MS)
			break;
		unsigned delay = POLL_MS;
		unsigned seconds = (MENU_MS - (now - started) + 999) / 1000;

		if (io->show_countdown && seconds < shown) {
			shown = seconds;
			io->show_countdown(io->ctx, seconds);
			/* Use the remaining poll interval after refreshing the digit. */
			uint32_t draw_ms = io->now_ms(io->ctx) - now;
			delay = draw_ms < POLL_MS ? POLL_MS - draw_ms : 0;
		}
		if (delay)
			io->sleep_ms(io->ctx, delay);
	}

	return false;
}
