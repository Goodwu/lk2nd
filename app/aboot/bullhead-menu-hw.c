/* SPDX-License-Identifier: BSD-3-Clause */
#include <arch/ops.h>
#include <bits.h>
#include <dev/fbcon.h>
#include <kernel/thread.h>
#include <libfdt.h>
#include <platform.h>
#include <pm8x41.h>
#include <pm8x41_hw.h>
#include <spmi.h>
#include <string.h>

#include "../../lk2nd/device/device.h"
#include "../../lk2nd/display/cont-splash/cont-splash.h"
#include "bullhead-menu.h"

#define VOLUME_DOWN_GPIO 3
#define GPIO_DIRECTION_MASK 0x70
#define GPIO_DIRECTION_SHIFT 4
#define MENU_LEFT 16
#define MENU_TOP 16
#define MENU_STEP 14
#define COUNTDOWN_PREFIX "No key: Linux in "

static void show_line(const char *text, int y, unsigned scale)
{
	int x = MENU_LEFT;

	for (; *text; ++text, x += 6 * scale)
		fbcon_putc_factor_xy(*text, FBCON_COMMON_MSG, scale, x, y);
}

static void flush_text(const struct fbcon_config *fb)
{
	/* Make the text visible to the display engine before command-mode refresh. */
	arch_clean_cache_range((addr_t)fb->base, fb->width * fb->height * (fb->bpp / 8));
	fbcon_flush();
}

static unsigned menu_scale(const struct fbcon_config *fb)
{
	/* Fit four lines and the longer fallback message at double size. */
	return fb->width >= 900 && fb->height >= 240 ? 4 : 2;
}

static const struct fbcon_config *menu_fb;

static bool show_prompt(void *ctx)
{
	const struct fbcon_config *fb;
	const fdt32_t *board;
	unsigned scale;
	int size, step;

	menu_fb = NULL;
	if (!lk2nd_dev.dtb || !lk2nd_dev.compatible ||
	    strcmp(lk2nd_dev.compatible, "lg,bullhead"))
		return false;
	board = fdt_getprop(lk2nd_dev.dtb, 0, "qcom,board-id", &size);
	if (!board || size != (int)(2 * sizeof(*board)) || fdt32_to_cpu(board[0]) != 0x0a64 ||
	    fdt32_to_cpu(board[1]) || !bullhead_setup_menu_display())
		return false;

	fb = fbcon_display();
	scale = menu_scale(fb);
	step = MENU_STEP * scale;
	fbcon_clear();
	show_line("Release keys, then tap", MENU_TOP, scale);
	show_line("Volume Up: Linux", MENU_TOP + step, scale);
	show_line("Volume Down: Android", MENU_TOP + 2 * step, scale);
	show_line(COUNTDOWN_PREFIX "3 seconds", MENU_TOP + 3 * step, scale);
	flush_text(fb);
	menu_fb = fb;
	return true;
}

static void show_countdown(void *ctx, unsigned seconds)
{
	const struct fbcon_config *fb = fbcon_display();

	if (!fb || fb != menu_fb || fb->update_done)
		return;

	unsigned scale = menu_scale(fb);
	unsigned x = MENU_LEFT + (sizeof(COUNTDOWN_PREFIX) - 1) * 6 * scale;
	unsigned y = MENU_TOP + 3 * MENU_STEP * scale;
	unsigned pixel_bytes = fb->bpp / 8;
	unsigned stride_bytes = fb->stride * pixel_bytes;
	unsigned row_bytes = 5 * scale * pixel_bytes;
	unsigned rows = 12 * scale;
	uint8_t *digit = (uint8_t *)fb->base + y * stride_bytes + x * pixel_bytes;

	/* Replace only the transparent console glyph over the black prompt. */
	for (unsigned row = 0; row < rows; row++)
		memset(digit + row * stride_bytes, 0, row_bytes);
	fbcon_putc_factor_xy('0' + seconds, FBCON_COMMON_MSG, scale, x, y);
	for (unsigned row = 0; row < rows; row++)
		arch_clean_cache_range((addr_t)(digit + row * stride_bytes), row_bytes);

	/* Continuous splash either scans automatically or needs an MDP kick. */
	if (fb->update_start)
		fb->update_start();
}

static bool show_status(const char *message)
{
	const struct fbcon_config *fb = fbcon_display();
	unsigned scale;

	/* Reuse only the framebuffer validated and used by the prompt. */
	if (!fb || fb != menu_fb)
		return false;

	scale = fb->width >= 16 + 12 * strlen(message) ? menu_scale(fb) : 1;
	fbcon_clear();
	show_line(message, 16, scale);
	flush_text(fb);
	return true;
}

void bullhead_show_starting(bool linux_requested)
{
	show_status(linux_requested ? "Starting Linux..." : "Starting Android...");
}

void bullhead_show_android_fallback(void)
{
	if (show_status("Linux unavailable; starting Android"))
		thread_sleep(1000);
}

static int read_keys(void *ctx)
{
	const uint16_t gpio = GPIO_N_PERIPHERAL_BASE(VOLUME_DOWN_GPIO);
	uint8_t mode, enable, level, pon;
	int keys = 0;

	/* Keep the primary bootloader's PMIC setup and validate it before use. */
	if (!spmi_initialized() || spmi_reg_read(0, gpio + GPIO_EN_CTL, &enable, 0) ||
	    !(enable & BIT(PERPH_EN_BIT)) ||
	    spmi_reg_read(0, gpio + GPIO_MODE_CTL, &mode, 0) ||
	    ((mode & GPIO_DIRECTION_MASK) >> GPIO_DIRECTION_SHIFT) != PM_GPIO_DIR_IN ||
	    spmi_reg_read(0, gpio + GPIO_STATUS, &level, 0) ||
	    spmi_reg_read(0, PON_INT_RT_STS, &pon, 0))
		return -1;

	/* The target's legacy logical labels are reversed on Bullhead. */
	if (!(level & BIT(GPIO_STATUS_VAL_BIT)))
		keys |= BULLHEAD_VOLUME_DOWN;
	if (pon & BIT(RESIN_ON_INT_BIT))
		keys |= BULLHEAD_VOLUME_UP;
	if (pon & BIT(KPDPWR_ON_INT_BIT))
		keys |= BULLHEAD_POWER;
	return keys;
}

static uint32_t menu_now(void *ctx)
{
	return current_time();
}

static void menu_sleep(void *ctx, unsigned ms)
{
	thread_sleep(ms);
}

bool bullhead_boot_menu(void)
{
	const struct bullhead_menu_io io = {
		.show_prompt = show_prompt,
		.show_countdown = show_countdown,
		.read_keys = read_keys,
		.now_ms = menu_now,
		.sleep_ms = menu_sleep,
	};

	return bullhead_choose_linux(&io);
}
