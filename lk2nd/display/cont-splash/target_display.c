// SPDX-License-Identifier: BSD-3-Clause
/* Copyright (c) 2019-2022, Stephan Gerhold <stephan@gerhold.net> */

#include <arch/defines.h>
#include <debug.h>
#include <dev/fbcon.h>
#include <platform.h>
#include <platform/clock.h>
#include <reg.h>
#include <target.h>

#include <lk2nd/util/mmu.h>

#include "cont-splash.h"

static bool mdp_prepare_fb(struct fbcon_config *fb)
{
	uintptr_t base = (uintptr_t)fb->base;
#if LK2ND_BULLHEAD_DUALBOOT
	/* Bullhead's continuous splash reservation, exclusive of the end. */
	const uintptr_t splash_base = 0x03400000u;
	const uintptr_t splash_end = 0x04000000u;
	uint64_t size;

	if (fb->width < 384 || fb->height < 128 || fb->width > 0xffffu ||
	    fb->height > 0xffffu || fb->stride != fb->width)
		return false;
	if (!((fb->format == FB_FORMAT_RGB565 && fb->bpp == 16) ||
	      (fb->format == FB_FORMAT_RGB888 && (fb->bpp == 24 || fb->bpp == 32))))
		return false;
	if (base < splash_base || base >= splash_end || base % CACHE_LINE)
		return false;

	size = (uint64_t)fb->width * fb->height * (fb->bpp / 8);
	size = (size + CACHE_LINE - 1) & ~(uint64_t)(CACHE_LINE - 1);
	if (size > splash_end - base)
		return false;
#else
	uint32_t size = fb->stride * fb->bpp/8 * fb->height;

	if (fb->stride == 0 || fb->width == 0 || fb->height == 0)
		return false;
#endif

	return lk2nd_mmu_map_ram_dynamic("continuous splash", base, (uint32_t)size);
}

__WEAK bool mdp_read_dma_config(struct fbcon_config *fb) { return false; }
__WEAK bool mdp_read_pipe_config(struct fbcon_config *fb) { return false; }

static bool mdp_read_config(struct fbcon_config *fb)
{
	return mdp_read_pipe_config(fb) || mdp_read_dma_config(fb);
}

#if !defined(MDP_GDSCR) && defined(MDSS_GDSCR)
#define MDP_GDSCR	MDSS_GDSCR
#endif

static bool mdp_setup_cont_splash(void)
{
	static struct fbcon_config fb;

#ifdef MDP_GDSCR
	/*
	 * Reading MDP registers will fail if necessary clocks/power domains
	 * are not enabled. Check if the MDP power domain (GDSC) is enabled
	 * to try to avoid crashing if the clocks are disabled.
	 */
	if (!(readl(MDP_GDSCR) & GDSC_POWER_ON_BIT)) {
		dprintf(CRITICAL, "No continuous splash: MDP GDSC is not enabled\n");
		return false;
	}
#endif

	if (!mdp_read_config(&fb)) {
		dprintf(CRITICAL, "Continuous splash not detected\n");
		return false;
	}
	if (!mdp_prepare_fb(&fb) || !mdp_setup_refresh(&fb))
		return false;

	fbcon_setup(&fb);
	return true;
}

#if LK2ND_BULLHEAD_DUALBOOT
bool bullhead_setup_menu_display(void)
{
	return mdp_setup_cont_splash();
}
#endif

void target_display_init(const char *panel_name)
{
	if (fbcon_display() || mdp_setup_cont_splash())
		display_image_on_screen();
}
