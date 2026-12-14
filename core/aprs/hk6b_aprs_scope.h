// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)
// HK6B P130: a tone meter on the APRS receive audio (the samples the demodulator gets), for the debug link. Every
// 256 ms window: RMS, DC, peak, the mean frequency from zero crossings, and the share of the audio's power in 250 Hz
// bands at 600 ... 3000 Hz. The window with the most 1200 + 2200 Hz of the last few seconds is kept, and the last one.
#ifndef HK6B_APRS_SCOPE_H
#define HK6B_APRS_SCOPE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define HK6B_SCOPE_BINS	9	// 600, 900, 1200, 1500, 1700, 1900, 2200, 2500, 3000 Hz

typedef struct {
	uint32_t ms;		// when the window ended
	uint16_t rms, peak, zc_hz;	// zc_hz: zero crossings / 2 per second (the mean frequency of a tone)
	int16_t dc;
	uint16_t permille[HK6B_SCOPE_BINS];	// share of the window's power in each band
} hk6b_scope_t;

void hk6b_scope_feed(const int16_t *s, size_t n, uint32_t now_ms);
// best: the window of the last HK6B_SCOPE_HOLD_MS with the most 1200 + 2200 Hz; last: the newest
void hk6b_scope_get(hk6b_scope_t *best, hk6b_scope_t *last);
extern const uint16_t hk6b_scope_hz[HK6B_SCOPE_BINS];

// Capture of the raw receive audio for the host (debug link): the codec's RAM window (hal_system_t.stub_region, 80 KB:
// 40960 samples, 5.1 s at 8 kHz, 16 bit) is taken (DMR voice is off until the radio restarts) and filled with the next
// samples. State: 0 none, 1 recording, 2 done. False: the platform has no such window
bool hk6b_scope_capture_arm(void);
void hk6b_scope_capture_state(uint8_t *state, uint32_t *samples, uint32_t *addr);

#endif
