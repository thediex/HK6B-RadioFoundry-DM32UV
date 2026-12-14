// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)
// HK6B P131: Tools > Air Band (Banda aerea). A receiver for the aeronautical band (108-136 MHz, AM): the radio goes to
// the VFO on an air frequency while the screen is up and back to where it was when it is left. Big frequency on a
// seven segment display, the signal, and the receiver's adjustable set-up (AF gain, filter, gain control, squelch:
// radio_settings_t air_*, hal_radio_t.am_set), which also holds for channels in the air band. Eight favorites and a scan
// over them. A line of readings (the receiver's set-up letter A / B, its noise reading, the gain cut, the 0x48 / 0x43
// words) so a photo of the screen is a field report.
// Keys: Up / Down and the knob move a channel (25 or 8.33 kHz), 0-9 type a frequency (OK or the 6th digit tunes),
// P1 / P2 the previous / next favorite, # saves or removes the favorite, SK1 monitor (long: the settings), SK2 the
// favorites scan (long: saves), OK the settings, BACK leaves. (* stays the radio's Quick menu.)
#include "config.h"
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_UI_COLOR && CONFIG_AM_RX
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stddef.h>
#include "board.h"
#include "ui_nav.h"
#include "ui_svc.h"
#include "fmt.h"
#include "gfx.h"
#include "i18n.h"
#include "hal_time.h"
#include "radio/radio.h"
#include "radio/radio_am.h"
#include "settings/settings.h"

// The 8.33 kHz grid: point n is n x 25000 / 3 Hz, so every third one is a 25 kHz channel. The band is 108-136 MHz here
// (boards/dm32/board.c: the air band, receive only)
#define N_LO		12960u		// 108.000 MHz
#define N_HI		16320u		// 136.000 MHz, exclusive
#define N_DEFAULT	14184u		// 118.200 MHz
#define FAVS		8u
#define SCAN_DWELL_MS	450u		// a favorite without a signal
#define SCAN_HANG_MS	2500u		// after a signal ends, before moving on (the reply)
#define LEGEND_MS	6000u

// Colors: a dark avionics panel. The display holds 16 colors at a time, the status strip's included, so the panel
// uses the dark theme's own (black, white, gray, amber, green, red) and four more of its own. The night theme gets its
// shades of red instead (air_colors)
static color_t C_BG, C_PANEL, C_LINE, C_AMBER, C_GHOST, C_WHITE, C_DIM, C_GREEN, C_RED, C_CYAN, C_DIGIT;

static void air_colors(void)
{
	if (ui_theme_get() == UI_THEME_NIGHT) {
		C_BG = ui_col.bg;
		C_WHITE = C_AMBER = C_RED = C_CYAN = ui_col.fg;
		C_DIM = C_GREEN = ui_col.dim;
		C_LINE = C_GHOST = ui_col.line;
		C_PANEL = ui_col.idle;
		C_DIGIT = ui_col.fg;
		return;
	}
	C_BG = RGB565(0, 0, 0);
	C_WHITE = RGB565(255, 255, 255);
	C_DIM = RGB565(168, 168, 168);
	C_AMBER = RGB565(240, 168, 0);
	C_GREEN = RGB565(40, 184, 72);
	C_RED = RGB565(224, 32, 32);
	C_PANEL = RGB565(0x10, 0x1A, 0x26);
	C_LINE = RGB565(0x2C, 0x50, 0x6E);
	ui_hk6b_digit_colors(&C_DIGIT, &C_GHOST);	// HK6B P133: Settings > Display > Digit color
	C_CYAN = RGB565(0x25, 0xC9, 0xFF);
}

enum { S_OFF, S_START, S_ON };
enum { T_VOL, T_BW, T_AGC, T_SQL, T_NONE = 0xFF };

static struct {
	uint8_t st;		// S_*
	bool was_vfo;
	channel_t saved;	// the VFO as it was (when the radio was in the VFO)
	uint32_t t0;
	uint16_t n;		// the frequency, a grid point
	char ent[7];		// digits typed, ent_len of them
	uint8_t ent_len;
	bool scan;
	uint32_t scan_next, hold_until;
	uint32_t legend_until;
	uint8_t hl;		// the setting tile changed last (T_*), lit for a while
	uint32_t hl_until;
	bool told_fm;		// the "no AM" warning was shown
} air;

static radio_settings_t air_rs;		// off the UI task's stack
static char air_toast[40];
// The draw's text, static too: the UI task's stack has little to spare (make stack-check)
static char t_rf[8], t_line[32], t_dbm[12], t_b1[12], t_b2[16], t_r[48];

static bool es(void)
{
	const char *c = lang_code(lang_current());
	return c != NULL && c[0] == 'e' && c[1] == 's';
}
#define L(en, sp)	(es() ? (sp) : (en))

static uint32_t n_hz(uint16_t n)
{
	return (uint32_t)(((uint64_t)n * 25000u + 1u) / 3u);
}

static uint16_t hz_n(uint32_t hz)
{
	return (uint16_t)(((uint64_t)hz * 3u + 12500u) / 25000u);
}

static bool step833(void)
{
	return SETTINGS_FIELD(hk6b_air_step) == 1u;
}

// n moved dir channels: on the 25 kHz grid (multiples of 3) unless the step is 8.33 kHz; wraps inside the band
static uint16_t n_step(uint16_t n, int dir)
{
	const uint16_t k = step833() ? 1u : 3u;
	if (k == 3u) {
		n = (uint16_t)((n + 1u) / 3u * 3u);	// onto the 25 kHz grid first
	}
	int32_t m = (int32_t)n + dir * (int32_t)k;
	const int32_t top = (int32_t)((N_HI - 1u) / k * k);
	if (m < (int32_t)N_LO) {
		m = top;
	} else if (m > top) {
		m = (int32_t)N_LO;
	}
	return (uint16_t)m;
}

static bool n_ok(uint16_t n)
{
	return n >= N_LO && n < N_HI;
}

static void tune(uint16_t n)
{
	if (!n_ok(n)) {
		return;
	}
	air.n = n;
	if (air.st == S_ON) {
		radio_req_vfo_set(n_hz(n));
	}
	ui_dirty();
}

// --- favorites (settings_t.hk6b_air_fav: grid points, 0 = empty) ---

static uint16_t fav_get(uint8_t i)
{
	return (uint16_t)settings_read_field(offsetof(settings_t, hk6b_air_fav) + (size_t)i * sizeof(uint16_t),
					     sizeof(uint16_t));
}

static int fav_slot(uint16_t n)
{
	for (uint8_t i = 0; i < FAVS; i++) {
		if (fav_get(i) == n) {
			return i;
		}
	}
	return -1;
}

static uint8_t fav_count(void)
{
	uint8_t c = 0;
	for (uint8_t i = 0; i < FAVS; i++) {
		c += n_ok(fav_get(i)) ? 1u : 0u;
	}
	return c;
}

static void fav_toggle(void)
{
	sbuf_t b;
	sb_init(&b, air_toast, sizeof air_toast);
	settings_t *st = settings_begin();
	int i = fav_slot(air.n);
	if (i >= 0) {
		st->hk6b_air_fav[i] = 0;
		sb_str(&b, L("Favorite removed: F", "Favorito borrado: F"));
		sb_u32(&b, (uint32_t)i + 1u, 1);
	} else {
		for (i = 0; i < (int)FAVS && n_ok(st->hk6b_air_fav[i]); i++) {
		}
		if (i < (int)FAVS) {
			st->hk6b_air_fav[i] = air.n;
			sb_str(&b, L("Saved as F", "Guardado como F"));
			sb_u32(&b, (uint32_t)i + 1u, 1);
		} else {
			sb_str(&b, L("8 favorites full: # removes", "8 favoritos llenos: # borra"));
		}
	}
	settings_end(hal_millis());
	ui_toast(air_toast);
	ui_dirty();
}

// The next (dir 1) or previous favorite after the current frequency, in slot order; false: none saved
static bool fav_move(int dir)
{
	int cur = fav_slot(air.n);
	for (uint8_t k = 1; k <= FAVS; k++) {
		int i = ((cur < 0 ? (dir > 0 ? -1 : 0) : cur) + dir * (int)k + 2 * (int)FAVS) % (int)FAVS;
		uint16_t f = fav_get(i);
		if (n_ok(f) && f != air.n) {
			tune(f);
			return true;
		}
	}
	return false;
}

// --- the radio: to the air band while the screen is up, back when it is left ---

static void session_service(void)
{
	if (air.st != S_START) {
		return;
	}
	const radio_view_t *v = ui_view();
	if ((v->scan != 0 && (uint32_t)(hal_millis() - air.t0) < 3000u) || v->state == RS_TX || v->state == RS_TX_DENIED) {
		ui_dirty();		// a scan stopping, or a transmission ending
		return;
	}
	air.was_vfo = v->vfo;
	air.saved = v->ch;
	if (!air.was_vfo) {
		radio_req_vfo(true);
	}
	radio_req_mode(RADIO_MODE_FM);
	radio_req_vfo_set(n_hz(air.n));
	radio_req_vfo_tx(0);
	radio_req_bandwidth(RADIO_BW_25K);
	radio_req_tone(RADIO_TONE_BOTH, (subtone_t){ 0 });
	air.st = S_ON;
}

static void session_stop(void)
{
	if (air.st == S_ON) {
		if (ui_view()->monitor) {
			radio_req_monitor(false);
		}
		if (air.was_vfo) {		// the VFO as it was
			radio_req_mode(air.saved.mode);
			radio_req_vfo_set(air.saved.rx_hz);
			radio_req_vfo_tx(air.saved.tx_hz != air.saved.rx_hz ? air.saved.tx_hz : 0u);
			radio_req_bandwidth((radio_bw_t)air.saved.bw);
			radio_req_tone(RADIO_TONE_RX, air.saved.rx_tone);
			radio_req_tone(RADIO_TONE_TX, air.saved.tx_tone);
		} else {
			radio_req_vfo(false);	// the channel it was on
		}
		if (SETTINGS_FIELD(hk6b_air_last) != air.n) {
			settings_t *st = settings_begin();
			st->hk6b_air_last = air.n;
			settings_end(hal_millis());
		}
	}
	air.st = S_OFF;
	air.scan = false;
	air.ent_len = 0;
}

static void scan_service(void)
{
	if (!air.scan || air.st != S_ON) {
		return;
	}
	const radio_view_t *v = ui_view();
	const uint32_t now = hal_millis();
	if (fav_count() < 2u) {
		air.scan = false;
		return;
	}
	if (v->state == RS_RX || v->monitor) {
		air.hold_until = now + SCAN_HANG_MS;	// a signal: stay, and after it the hang time
	} else if ((int32_t)(now - air.hold_until) >= 0 && (int32_t)(now - air.scan_next) >= 0) {
		(void)fav_move(1);
		air.scan_next = now + SCAN_DWELL_MS;
	}
	ui_dirty();
}

static void scan_toggle(void)
{
	if (air.scan) {
		air.scan = false;
		ui_toast(L("Scan off", "Barrido apagado"));
	} else if (fav_count() < 2u) {
		ui_toast(L("Save 2+ favorites with #", "Guarda 2+ favoritos con #"));
	} else {
		air.scan = true;
		air.hold_until = air.scan_next = hal_millis();
		ui_toast(L("Scanning favorites", "Barriendo favoritos"));
	}
	ui_dirty();
}

static void monitor_toggle(void)
{
	radio_req_monitor(!ui_view()->monitor);
	ui_dirty();
}

// --- drawing ---

// Seven segments: a..g as bits 0..6
static const uint8_t seg_digit[10] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F };
#define SEG_DASH	0x40u

static void seg_draw(int x, int y, int w, int h, int t, uint8_t on)
{
	const int hh = h / 2, v = hh - t - t / 2;	// a vertical segment's length
	const struct { int x, y, w, h; } s[7] = {
		{ x + t, y, w - 2 * t, t },			// a
		{ x + w - t, y + t, t, v },			// b
		{ x + w - t, y + hh + t / 2 + 1, t, v },	// c
		{ x + t, y + h - t, w - 2 * t, t },		// d
		{ x, y + hh + t / 2 + 1, t, v },		// e
		{ x, y + t, t, v },				// f
		{ x + t, y + hh - t / 2, w - 2 * t, t },	// g
	};
	for (int i = 0; i < 7; i++) {
		// one pixel off each end: the segments stand apart, as on a real display
		const bool horiz = s[i].w > s[i].h;
		gfx_fill(s[i].x + (horiz ? 1 : 0), s[i].y + (horiz ? 0 : 1), s[i].w - (horiz ? 2 : 0), s[i].h - (horiz ? 0 : 2),
			 (on >> i) & 1u ? C_DIGIT : C_GHOST);
	}
}

// The frequency (or what is being typed) as 000.000 on seven segments, centered on cx
static void freq_draw(int cx, int y, int dw, int dh)
{
	char d[6];
	if (air.ent_len > 0) {
		for (uint8_t i = 0; i < 6; i++) {
			d[i] = i < air.ent_len ? air.ent[i] : '-';
		}
	} else {
		uint32_t khz = (n_hz(air.n) + 500u) / 1000u;
		for (int i = 5; i >= 0; i--) {
			d[i] = (char)('0' + khz % 10u);
			khz /= 10u;
		}
	}
	if (ui_hk6b_solid()) {
		// HK6B P133: Settings > Display > Solid digits: the frequency in a font, strokes unbroken
		char t[8];
		int k = 0;
		for (int i = 0; i < 6; i++) {
			// the next digit to type blinks, as on the segments
			t[k++] = air.ent_len > 0 && i >= air.ent_len && ((hal_millis() / 400u) & 1u) ? ' ' : d[i];
			if (i == 2)
				t[k++] = '.';
		}
		t[k] = 0;
		(void)ui_hk6b_big_text(cx, y, dh, t, C_DIGIT);
		return;
	}
	const int t = dw / 4 > 3 ? dw / 4 : 3, gap = dw / 4, dot = t + 4;
	const int total = 6 * dw + 5 * gap + dot;
	int x = cx - total / 2;
	for (int i = 0; i < 6; i++) {
		uint8_t on = d[i] == '-' ? SEG_DASH : seg_digit[(uint8_t)(d[i] - '0') % 10u];
		if (air.ent_len > 0 && i >= air.ent_len && ((hal_millis() / 400u) & 1u)) {
			on = 0;		// the next digit to type blinks
		}
		seg_draw(x, y, dw, dh, t, on);
		x += dw + gap;
		if (i == 2) {
			gfx_fill(x - gap / 2, y + dh - t, t, t, C_DIGIT);	// the point
			x += dot;
		}
	}
}

// A small plane, seen from above, nose to the right
static void plane(int x, int y, color_t c)
{
	gfx_fill(x, y + 5, 15, 3, c);		// fuselage
	gfx_fill(x + 15, y + 6, 2, 1, c);	// nose
	gfx_fill(x + 7, y, 4, 13, c);		// wings
	gfx_fill(x + 1, y + 2, 2, 9, c);	// tail
}

static int chip(const font_t *f, int x, int y, int h, const char *s, color_t fg, color_t bg, bool outline)
{
	const int w = gfx_text_width(f, s) + 10;
	if (outline) {
		gfx_rect(x, y, w, h, bg);
		gfx_text(f, x + 5, y + (h - f->h) / 2, s, fg);
	} else {
		gfx_round_fill(x, y, w, h, bg);
		gfx_text_bg(f, x + 5, y + (h - f->h) / 2, s, fg, bg);
	}
	return w;
}

static const char *vol_text(uint8_t v, char *buf, size_t n)
{
	sbuf_t b;
	sb_init(&b, buf, n);
	sb_u32(&b, v, 1);
	return buf;
}

static const char *bw_text(uint8_t bw)
{
	static const char *const en[HAL_AM_BW_COUNT] = { "Factory", "Medium", "Wide", "Wider", "Widest" };
	static const char *const sp[HAL_AM_BW_COUNT] = { "F\xE1" "brica", "Medio", "Amplio", "M\xE1s amplio", "M\xE1ximo" };
	return bw < HAL_AM_BW_COUNT ? (es() ? sp[bw] : en[bw]) : "?";
}

static const char *agc_text(uint8_t agc)
{
	static const char *const en[HAL_AM_AGC_COUNT] = { "Auto", "Max fixed", "-10 dB", "-20 dB" };
	static const char *const sp[HAL_AM_AGC_COUNT] = { "Auto", "Fija m\xE1x", "-10 dB", "-20 dB" };
	return agc < HAL_AM_AGC_COUNT ? (es() ? sp[agc] : en[agc]) : "?";
}

// The squelch value: the radio's level (0) or 1..10 = level 0..9 (0 open)
static const char *sql_text(uint8_t s, char *buf, size_t n)
{
	sbuf_t b;
	sb_init(&b, buf, n);
	if (s == 0u) {
		sb_str(&b, L("Radio ", "Radio "));
		sb_u32(&b, ui_view()->squelch, 1);
	} else if (s == 1u) {
		sb_str(&b, L("Open", "Abierto"));
	} else {
		sb_u32(&b, (uint32_t)s - 1u, 1);
	}
	return buf;
}

static void tile(int x, int y, int w, int h, uint8_t which, const char *title, const char *value)
{
	const bool lit = air.hl == which && (int32_t)(air.hl_until - hal_millis()) > 0;
	gfx_fill(x, y, w, h, C_PANEL);
	gfx_rect(x, y, w, h, lit ? C_CYAN : C_LINE);
	const font_t *t = ui_layout.tiny;
	gfx_text_bg(t, x + 5, y + 2, title, C_DIM, C_PANEL);
	const font_t *f = gfx_text_width(ui_layout.small, value) <= w - 10 ? ui_layout.small : t;
	gfx_text_bg(f, x + 5, y + h - f->h - 2, value, lit ? C_CYAN : C_WHITE, C_PANEL);
	if (lit) {
		ui_dirty();		// until it goes out
	}
}

static void legend(int y0, int y1)
{
	static const char *const en[] = { "Arrows, knob: frequency", "0-9: type it, OK tunes", "P1/P2: prev./next fav.",
					  "#: save favorite", "SK1: monitor   SK2: scan", "OK: menu    BACK: exit" };
	static const char *const sp[] = { "Flechas y perilla: frec.", "0-9: teclear, OK sintoniza",
					  "P1/P2: favorito ant./sig.", "#: guardar favorito", "SK1: monitor   SK2: barrer",
					  "OK: men\xFA    BACK: salir" };
	const font_t *f = ui_layout.tiny;
	const int n = 6, lh = f->h + 3, w = gfx_width() - 12, h = n * lh + 10;
	const int x = 6, y = y0 + (y1 - y0 - h) / 2;
	gfx_fill(x - 2, y - 2, w + 4, h + 4, C_CYAN);
	gfx_fill(x, y, w, h, C_BG);
	for (int i = 0; i < n; i++) {
		gfx_text(f, x + 6, y + 5 + i * lh, es() ? sp[i] : en[i], C_WHITE);
	}
}

static void air_draw(void)
{
	session_service();
	scan_service();
	air_colors();
	const radio_view_t *v = ui_view();
	const uint32_t now = hal_millis();
	radio_get_settings(&air_rs);
	hal_am_info_t ai = { 0 };
	const bool info = board.radio != NULL && board.radio->am_info != NULL && board.radio->am_info(&ai);

	gfx_clear(C_BG);
	{
		// The panel's colors take their palette entries first (16 at a time on this display): text drawn before them
		// fills the free ones with its anti-aliased edges, and a color that finds none takes the nearest (the digits
		// came out in their own ghost color). One pixel each where the status strip is drawn over them next
		const color_t pal[] = { C_PANEL, C_LINE, C_AMBER, C_GHOST, C_WHITE, C_DIM, C_GREEN, C_RED, C_CYAN, C_DIGIT };
		for (unsigned i = 0; i < sizeof pal / sizeof pal[0]; i++) {
			gfx_pixel((int)i, 0, pal[i]);
		}
	}
	const int top = ui_draw_top(v, &ui_st, "Tools", L("Air Band", "Banda a\xE9rea"));
	const int W = gfx_width(), bottom = ui_layout.hint_y > top + 120 ? ui_layout.hint_y : gfx_height();
	const font_t *tiny = ui_layout.tiny, *small = ui_layout.small;
	int y = top + 3;

	// Banner: the plane and the band's name; what the receiver does (AM, or FM when it refused AM) and its set-up
	plane(4, y + 2, C_CYAN);
	gfx_text(small, 24, y + (17 - small->h) / 2, L("AIR BAND", "BANDA A\xC9REA"), C_CYAN);
	{
		char *rf = t_rf;
		str_copy(rf, sizeof t_rf, "RF ?");
		if (info && ai.rf != 0) {
			rf[3] = ai.rf;
		}
		int x = W - 3 - (gfx_text_width(tiny, rf) + 10);
		chip(tiny, x, y, 17, rf, C_CYAN, C_CYAN, true);
		const bool am_on = v->am && air.st == S_ON;
		const char *m = am_on ? "AM" : air.st == S_ON ? "FM!" : "...";
		x -= gfx_text_width(tiny, m) + 10 + 3;
		chip(tiny, x, y, 17, m, C_BG, am_on ? C_GREEN : air.st == S_ON ? C_RED : C_DIM, false);
		if (air.st == S_ON && !v->am && !air.told_fm && v->ch.rx_hz == n_hz(air.n)) {
			air.told_fm = true;
			ui_toast(L("This radio can't receive AM", "Este radio no recibe AM"));
		}
	}
	y += 21;

	// The frequency panel: seven segments, MHz, and a line under them (favorite slot, step, or how to finish typing)
	const int dh = 44, ph = dh + 22;
	gfx_fill(2, y, W - 4, ph, C_PANEL);
	gfx_rect(2, y, W - 4, ph, C_LINE);
	freq_draw(W / 2 - 12, y + 5, 22, dh);
	gfx_text_bg(tiny, W - 4 - gfx_text_width(tiny, "MHz") - 3, y + 5 + dh - tiny->h, "MHz", C_DIM, C_PANEL);
	{
		char *line = t_line;
		sbuf_t b;
		sb_init(&b, line, sizeof t_line);
		int fs = fav_slot(air.n);
		if (air.ent_len > 0) {
			sb_str(&b, L("OK tunes  BACK clears", "OK sintoniza  BACK borra"));
		} else {
			if (fs >= 0) {
				sb_str(&b, "F");
				sb_u32(&b, (uint32_t)fs + 1u, 1);
				sb_str(&b, "  ");
			}
			sb_str(&b, step833() ? L("8.33 kHz step", "paso 8.33 kHz") : L("25 kHz step", "paso 25 kHz"));
		}
		gfx_text_bg(tiny, 8, y + ph - tiny->h - 3, line, fs >= 0 && air.ent_len == 0 ? C_AMBER : C_DIM, C_PANEL);
	}
	y += ph + 4;

	// State and signal on one row: the state pill left, the meter right of it, dBm under the meter
	{
		const bool rx = v->state == RS_RX;
		const char *st;
		color_t bg, fg = C_BG;
		if (v->monitor) {
			st = "MONITOR";
			bg = C_AMBER;
		} else if (rx) {
			st = L("RECEIVING", "RECIBIENDO");
			bg = C_GREEN;
		} else if (air.scan) {
			st = L("SCANNING", "BARRIENDO");
			bg = C_CYAN;
		} else {
			st = L("LISTENING", "ESCUCHA");
			bg = C_LINE;
			fg = C_WHITE;
		}
		const int h = small->h + 6, pw = 96;
		gfx_round_fill(2, y, pw, h, bg);
		gfx_text_bg(small, 2 + (pw - gfx_text_width(small, st)) / 2, y + 3, st, fg, bg);
		if (air.scan || rx || v->monitor) {
			ui_dirty();
		}
		// 12 segments, -125 to -65 dBm (5 dB each)
		const int seg = 12, mx = pw + 8, sw = (W - 2 - mx) / seg, sh = 9;
		int lit = (v->rssi_dbm + 125) / 5;
		lit = lit < 0 ? 0 : lit > seg ? seg : lit;
		for (int i = 0; i < seg; i++) {
			color_t c = i >= lit ? C_PANEL : i < 7 ? C_GREEN : i < 10 ? C_AMBER : C_RED;
			gfx_fill(mx + i * sw, y + 1, sw - 2, sh, c);
		}
		char *dbm = t_dbm;
		sbuf_t b;
		sb_init(&b, dbm, sizeof t_dbm);
		sb_i32(&b, v->rssi_dbm);
		sb_str(&b, " dBm");
		gfx_text(tiny, W - 3 - gfx_text_width(tiny, dbm), y + h - tiny->h, dbm, C_WHITE);
		gfx_text(tiny, mx, y + h - tiny->h, L("SIGNAL", "SE\xD1" "AL"), C_DIM);
		y += h + 5;
	}

	// The receiver's set-up: four tiles
	{
		char *b1 = t_b1, *b2 = t_b2;
		const int tw = (W - 4 - 3) / 2, th = tiny->h + small->h + 6, x1 = 2, x2 = 2 + tw + 3;
		tile(x1, y, tw, th, T_VOL, L("VOLUME AM", "VOLUMEN AM"), vol_text(air_rs.air_vol, b1, sizeof t_b1));
		tile(x2, y, tw, th, T_BW, L("FILTER", "FILTRO"), bw_text(air_rs.air_bw));
		y += th + 3;
		tile(x1, y, tw, th, T_AGC, L("GAIN (AGC)", "GANANCIA"), agc_text(air_rs.air_agc));
		tile(x2, y, tw, th, T_SQL, "SQUELCH", sql_text(air_rs.air_sql, b2, sizeof t_b2));
		y += th + 4;
	}

	// The favorites: F1-F8, saved ones lit, the current one amber
	const int fh = tiny->h + 5;
	{
		const int bw = (W - 4) / (int)FAVS;
		for (uint8_t i = 0; i < FAVS && y + fh <= bottom; i++) {
			const uint16_t f = fav_get(i);
			const bool has = n_ok(f), cur = has && f == air.n;
			const int x = 2 + i * bw;
			char s3[3] = { 'F', (char)('1' + i), 0 };
			const color_t bg = cur ? C_AMBER : has ? C_PANEL : C_BG;
			gfx_fill(x + 1, y, bw - 2, fh, bg);
			gfx_rect(x + 1, y, bw - 2, fh, cur ? C_AMBER : has ? C_LINE : C_PANEL);
			gfx_text_bg(tiny, x + (bw - gfx_text_width(tiny, s3)) / 2, y + 3, s3, cur ? C_BG : has ? C_WHITE : C_LINE,
				    bg);
		}
		y += fh + 3;
	}

	// The report line, for a photo: the receiver's set-up letter is in the banner; its noise reading, gain cut and
	// the 0x48 / 0x43 words here
	if (info && y + tiny->h <= bottom) {
		char *r = t_r;
		sbuf_t b;
		sb_init(&b, r, sizeof t_r);
		sb_str(&b, "N");
		sb_u32(&b, ai.noise_raw, 1);
		sb_str(&b, " AGC-");
		sb_u32(&b, ai.cut_db, 1);
		sb_str(&b, " 48:");
		sb_hex(&b, ai.af_word, 4);
		sb_str(&b, " 43:");
		sb_hex(&b, ai.bw_word, 4);
		gfx_text(tiny, 3, y, r, C_DIM);
	}

	if ((int32_t)(air.legend_until - now) > 0) {
		legend(top, bottom);
		ui_dirty();
	}
	if (air.ent_len > 0) {
		ui_dirty();	// the blinking digit
	}
	ui_draw_bottom(&ui_st, L("OK menu #fav SK2 scan", "OK men\xFA #fav SK2 barre"));
	ui_draw_banner(&ui_st);
}

// --- keys ---

static void entry_commit(void)
{
	if (air.ent_len == 0) {
		return;
	}
	uint32_t khz = 0;
	for (uint8_t i = 0; i < 6; i++) {
		khz = khz * 10u + (i < air.ent_len ? (uint32_t)(air.ent[i] - '0') : 0u);
	}
	air.ent_len = 0;
	uint16_t n = hz_n(khz * 1000u);
	if (!step833()) {
		n = (uint16_t)((n + 1u) / 3u * 3u);	// the nearest 25 kHz channel
	}
	if (!n_ok(n)) {
		ui_toast(L("108.000 - 135.975 MHz", "108.000 - 135.975 MHz"));
		ui_dirty();
		return;
	}
	air.scan = false;
	tune(n);
}

static bool air_key(const input_event_t *ev)
{
	if (ev->action == ACT_HK6B_APP_SK1 || ev->action == ACT_HK6B_APP_SK2) {
		const bool sk1 = ev->action == ACT_HK6B_APP_SK1;
		if (ev->gesture == GESTURE_PRESS) {
			if (sk1) {
				monitor_toggle();
			} else {
				scan_toggle();
			}
		} else if (ev->gesture == GESTURE_LONG) {
			if (sk1) {
				ui_push(SCR_HK6B_AIR_SET, 0);
			} else {
				fav_toggle();
			}
		}
		return true;		// the side keys are this screen's
	}
	if (ev->action == ACT_ENC_STEP) {
		air.scan = false;
		air.ent_len = 0;
		tune(n_step(air.n, ev->value > 0 ? 1 : -1));
		return true;
	}
	if (ev->gesture != GESTURE_PRESS && ev->gesture != GESTURE_REPEAT && ev->gesture != GESTURE_LONG) {
		return false;
	}
	air.legend_until = 0;		// any key: the legend goes
	switch (ev->action) {
	case ACT_NAV_UP:
	case ACT_NAV_DOWN:
		if (ev->gesture == GESTURE_LONG) {
			return true;	// the repeats follow
		}
		air.scan = false;
		air.ent_len = 0;
		tune(n_step(air.n, ev->action == ACT_NAV_UP ? 1 : -1));
		return true;
	case ACT_NAV_LEFT:
	case ACT_NAV_RIGHT:
		if (ev->gesture != GESTURE_PRESS) {
			return true;
		}
		air.scan = false;
		if (!fav_move(ev->action == ACT_NAV_RIGHT ? 1 : -1)) {
			ui_toast(L("No favorites: # saves one", "Sin favoritos: # guarda uno"));
		}
		return true;
	case ACT_DIGIT_0: case ACT_DIGIT_1: case ACT_DIGIT_2: case ACT_DIGIT_3: case ACT_DIGIT_4:
	case ACT_DIGIT_5: case ACT_DIGIT_6: case ACT_DIGIT_7: case ACT_DIGIT_8: case ACT_DIGIT_9:
		if (ev->gesture != GESTURE_PRESS) {
			return true;
		}
		if (air.ent_len < 6u) {
			air.ent[air.ent_len++] = (char)('0' + (ev->action - ACT_DIGIT_0));
		}
		if (air.ent_len == 6u) {
			entry_commit();
		}
		ui_dirty();
		return true;
	case ACT_CONTEXT:
		if (ev->gesture == GESTURE_PRESS) {
			fav_toggle();
		}
		return true;
	case ACT_SELECT:
		if (ev->gesture != GESTURE_PRESS) {
			return true;
		}
		if (air.ent_len > 0) {
			entry_commit();
		} else {
			ui_push(SCR_HK6B_AIR_SET, 0);
		}
		return true;
	case ACT_BACK:
		if (air.ent_len > 0) {
			air.ent_len = 0;	// BACK clears what was typed; the next one leaves
			ui_dirty();
			return true;
		}
		return false;
	default:
		return false;
	}
}

static void air_enter(void)
{
	if (air.st == S_OFF) {
		uint16_t n = SETTINGS_FIELD(hk6b_air_last);
		const radio_view_t *v = ui_view();
		if (v->vfo && radio_am_band(v->ch.rx_hz)) {
			n = hz_n(v->ch.rx_hz);	// already in the air band: stay there
		}
		air.n = n_ok(n) ? n : N_DEFAULT;
		air.st = S_START;
		air.t0 = hal_millis();
		air.scan = false;
		air.ent_len = 0;
		air.told_fm = false;
		air.legend_until = hal_millis() + LEGEND_MS;
		if (v->scan != 0) {
			radio_req_scan(RSCAN_STOP);	// the scan stops (it stays where it was when the screen is left)
		}
	}
}

static void air_leave(void)
{
	session_stop();
}

const ui_scr_def_t hk6b_air_screen = {
	.name = "hk6b-air-band", .flags = SF_FIELD | SF_APP_KEYS, .key = air_key, .draw = air_draw, .enter = air_enter,
#if CONFIG_BACKLIGHT_TEST || CONFIG_SATELLITE_TLE
	.leave = air_leave,
#endif
};

// --- settings: a list; OK steps a value forward, a long OK back ---

enum { A_VOL, A_BW, A_AGC, A_SQL, A_STEP, A_CLEAR, A_RESET, A_COUNT };
static char set_val[24];

static uint16_t set_count(void)
{
	return A_COUNT;
}

static void set_item(uint16_t i, ui_item_t *it)
{
	radio_get_settings(&air_rs);
	it->num = (char)('1' + i);
	set_val[0] = 0;
	switch (i) {
	case A_VOL:
		str_copy(it->label, sizeof it->label, L("AM volume", "Volumen AM"));
		vol_text(air_rs.air_vol, set_val, sizeof set_val);
		if (air_rs.air_vol == 13u) {
			str_copy(set_val, sizeof set_val, L("13 factory", "13 f\xE1" "brica"));
		}
		break;
	case A_BW:
		str_copy(it->label, sizeof it->label, L("Filter", "Filtro"));
		str_copy(set_val, sizeof set_val, bw_text(air_rs.air_bw));
		break;
	case A_AGC:
		str_copy(it->label, sizeof it->label, L("Gain (AGC)", "Ganancia (AGC)"));
		str_copy(set_val, sizeof set_val, agc_text(air_rs.air_agc));
		break;
	case A_SQL:
		str_copy(it->label, sizeof it->label, L("Air squelch", "Squelch a\xE9reo"));
		sql_text(air_rs.air_sql, set_val, sizeof set_val);
		break;
	case A_STEP:
		str_copy(it->label, sizeof it->label, L("Step", "Paso"));
		str_copy(set_val, sizeof set_val, step833() ? "8.33 kHz" : "25 kHz");
		break;
	case A_CLEAR:		// long OK (a press says so)
		str_copy(it->label, sizeof it->label, L("Clear favorites", "Borrar favoritos"));
		break;
	default:
		str_copy(it->label, sizeof it->label, L("Factory values", "Valores de f\xE1" "brica"));
		break;
	}
	str_copy(it->value, sizeof it->value, set_val);
}

static uint8_t cycle(uint8_t v, uint8_t lo, uint8_t hi, bool back)
{
	if (back) {
		return v <= lo ? hi : (uint8_t)(v - 1u);
	}
	return v >= hi ? lo : (uint8_t)(v + 1u);
}

static void lit(uint8_t which)
{
	air.hl = which;
	air.hl_until = hal_millis() + 3000u;
}

static void set_select(uint16_t i, bool hold)
{
	radio_get_settings(&air_rs);
	switch (i) {
	case A_VOL:
		air_rs.air_vol = cycle(air_rs.air_vol, 1u, 15u, hold);
		lit(T_VOL);
		break;
	case A_BW:
		air_rs.air_bw = cycle(air_rs.air_bw, 0u, HAL_AM_BW_COUNT - 1u, hold);
		lit(T_BW);
		break;
	case A_AGC:
		air_rs.air_agc = cycle(air_rs.air_agc, 0u, HAL_AM_AGC_COUNT - 1u, hold);
		lit(T_AGC);
		break;
	case A_SQL:
		air_rs.air_sql = cycle(air_rs.air_sql, 0u, 10u, hold);	// the radio's, then 0 (open) .. 9 (radio_view_t.squelch)
		lit(T_SQL);
		break;
	case A_STEP: {
		settings_t *st = settings_begin();
		st->hk6b_air_step = st->hk6b_air_step == 1u ? 0u : 1u;
		settings_end(hal_millis());
		if (!step833()) {
			tune((uint16_t)((air.n + 1u) / 3u * 3u));	// back on the 25 kHz grid
		}
		ui_dirty();
		return;
	}
	case A_CLEAR:
		if (!hold) {
			ui_toast(L("Hold OK to clear", "Mant\xE9n OK para borrar"));
			return;
		}
		{
			settings_t *st = settings_begin();
			memset(st->hk6b_air_fav, 0, sizeof st->hk6b_air_fav);
			settings_end(hal_millis());
		}
		air.scan = false;
		ui_toast(L("Favorites cleared", "Favoritos borrados"));
		ui_dirty();
		return;
	default:
		if (!hold) {
			ui_toast(L("Hold OK for factory values", "Mant\xE9n OK: valores de f\xE1" "brica"));
			return;
		}
		air_rs.air_vol = 13u;
		air_rs.air_bw = 0;
		air_rs.air_agc = 0;
		air_rs.air_sql = 0;
		ui_toast(L("Factory values", "Valores de f\xE1" "brica"));
		break;
	}
	radio_set_settings(&air_rs);	// the radio core saves it and gives the receiver its part (hal_radio_t.am_set)
	ui_dirty();
}

static const char *set_title(void)
{
	return L("Air Band", "Banda a\xE9rea");
}

// The side keys stay the Air Band's here too: SK1 monitor, SK2 nothing (the scan needs the band screen)
static bool set_key(const input_event_t *ev)
{
	if (ev->action == ACT_HK6B_APP_SK1 || ev->action == ACT_HK6B_APP_SK2) {
		if (ev->action == ACT_HK6B_APP_SK1 && ev->gesture == GESTURE_PRESS) {
			monitor_toggle();
		}
		return true;
	}
	return false;
}

const ui_scr_def_t hk6b_air_set_screen = {
	.name = "hk6b-air-band-settings", .flags = SF_LIST | SF_NUMBERED | SF_FIELD | SF_APP_KEYS,
	.count = set_count, .item = set_item, .select = set_select, .title = set_title, .key = set_key,
};

// Tools > Air Band and its side key function: open it, or close it from either screen
void ui_hk6b_air_open(void)
{
	ui_push(SCR_HK6B_AIR, 0);
}
#endif
