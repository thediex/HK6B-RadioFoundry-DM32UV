// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)
// HK6B P130: tone meter on the APRS receive audio (hk6b_aprs_scope.h). Goertzel filters on 32-sample blocks (4 ms at
// 8 kHz, about 250 Hz wide: AFSK at 1200 baud spreads its tones, so a long coherent window would miss them), their
// powers summed over the window and compared with the window's total power. Integer per sample, float once a window.
// Runs in the radio task with the demodulator; about 1 % of the CPU at 8 kHz.
#include "config.h"
#if CONFIG_APRS_RX && defined(HK6B_FREQCOPY_DM32)
#include <string.h>
#include "aprs/hk6b_aprs_scope.h"
#include "board.h"

static int16_t *cap;			// the codec window, once taken
static uint32_t cap_max;
static volatile uint32_t cap_n;
static volatile uint8_t cap_state;

bool hk6b_scope_capture_arm(void)	// debug link task
{
	if (cap == NULL) {
		if (board.system == NULL || board.system->stub_region == NULL) {
			return false;
		}
		uint32_t size = 0;
		uint8_t *p = board.system->stub_region(&size);	// parks the codec first
		if (p == NULL || size < 2048u) {
			return false;
		}
		cap = (int16_t *)(void *)p;
		cap_max = size / 2u;
	}
	cap_state = 0;
	cap_n = 0;
	cap_state = 1;
	return true;
}

void hk6b_scope_capture_state(uint8_t *state, uint32_t *samples, uint32_t *addr)
{
	*state = cap_state;
	*samples = cap_n;
	*addr = (uint32_t)(uintptr_t)cap;
}

#define BLOCK		32u
#define WINDOW		2048u		// 256 ms at 8 kHz
#define HOLD_MS		4000u		// the best window is kept this long

const uint16_t hk6b_scope_hz[HK6B_SCOPE_BINS] = { 600, 900, 1200, 1500, 1700, 1900, 2200, 2500, 3000 };
// 2 cos(2 pi f / 8000) in Q12
static const int16_t coef[HK6B_SCOPE_BINS] = { 7299, 6229, 4815, 3135, 1912, 643, -1282, -3135, -5793 };

static struct {
	int32_t s1[HK6B_SCOPE_BINS], s2[HK6B_SCOPE_BINS];
	float pw[HK6B_SCOPE_BINS];	// band power summed over the window's blocks
	float energy;			// sum of x^2 (x scaled down by 16)
	int64_t sum;
	uint16_t peak, zc, nb;		// nb: samples in the block
	uint32_t n;
	int16_t prev;
	hk6b_scope_t best, last;
} sc;

static void block_end(void)
{
	for (int b = 0; b < HK6B_SCOPE_BINS; b++) {
		float a = (float)sc.s1[b], c = (float)sc.s2[b];
		sc.pw[b] += a * a + c * c - ((float)coef[b] / 4096.0f) * a * c;
		sc.s1[b] = sc.s2[b] = 0;
	}
	sc.nb = 0;
}

static void window_end(uint32_t now_ms)
{
	hk6b_scope_t w;
	memset(&w, 0, sizeof w);
	w.ms = now_ms;
	float mean_sq = sc.energy / (float)sc.n;		// in (x/16)^2
	float rms = 0.0f;
	if (mean_sq > 0.0f) {			// a few Newton steps: no sqrtf (no FPU, no libm here)
		rms = mean_sq > 1.0f ? mean_sq : 1.0f;
		for (int i = 0; i < 20; i++) {
			rms = 0.5f * (rms + mean_sq / rms);
		}
	}
	float r16 = rms * 16.0f;
	w.rms = (uint16_t)(r16 > 65535.0f ? 65535.0f : r16);
	w.peak = sc.peak;
	w.dc = (int16_t)(sc.sum / (int64_t)sc.n);
	w.zc_hz = (uint16_t)((uint32_t)sc.zc * 8000u / (2u * sc.n));
	for (int b = 0; b < HK6B_SCOPE_BINS; b++) {
		float v = sc.energy > 0.0f ? 2000.0f * sc.pw[b] / ((float)BLOCK * sc.energy) : 0.0f;
		w.permille[b] = (uint16_t)(v > 1000.0f ? 1000.0f : v);
	}
	sc.last = w;
	uint32_t tones = (uint32_t)w.permille[2] + w.permille[6];
	uint32_t best = (uint32_t)sc.best.permille[2] + sc.best.permille[6];
	if (sc.best.ms == 0u || (uint32_t)(now_ms - sc.best.ms) > HOLD_MS || tones > best) {
		sc.best = w;
	}
	memset(sc.pw, 0, sizeof sc.pw);
	sc.energy = 0.0f;
	sc.sum = 0;
	sc.peak = 0;
	sc.zc = 0;
	sc.n = 0;
}

void hk6b_scope_feed(const int16_t *s, size_t n, uint32_t now_ms)
{
	if (cap_state == 1u) {			// radio task: the samples as the demodulator gets them
		uint32_t k = cap_n;
		for (size_t i = 0; i < n && k < cap_max; i++) {
			cap[k++] = s[i];
		}
		cap_n = k;
		if (k >= cap_max) {
			cap_state = 2;
		}
	}
	for (size_t i = 0; i < n; i++) {
		int16_t x = s[i];
		int32_t xs = x >> 4;				// |xs| <= 2048: the filters stay in 32 bits
		uint16_t ax = (uint16_t)(x < 0 ? -(int32_t)x : x);
		if (ax > sc.peak) {
			sc.peak = ax;
		}
		if ((x < 0) != (sc.prev < 0)) {
			sc.zc++;
		}
		sc.prev = x;
		sc.sum += x;
		sc.energy += (float)(xs * xs);
		for (int b = 0; b < HK6B_SCOPE_BINS; b++) {
			int32_t v = xs + ((coef[b] * sc.s1[b]) >> 12) - sc.s2[b];
			sc.s2[b] = sc.s1[b];
			sc.s1[b] = v;
		}
		if (++sc.nb == BLOCK) {
			block_end();
		}
		if (++sc.n == WINDOW) {
			window_end(now_ms);
		}
	}
}

void hk6b_scope_get(hk6b_scope_t *best, hk6b_scope_t *last)
{
	*best = sc.best;
	*last = sc.last;
}
#endif
