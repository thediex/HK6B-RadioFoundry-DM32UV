// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// HDLC framing (hdlc.h)
#include <string.h>
#include "aprs/hdlc.h"

void hdlc_enc_init(hdlc_enc_t *e, uint8_t *buf, size_t bytes)
{
	e->buf = buf;
	e->max_bits = (uint32_t)bytes * 8u;
	e->nbits = 0;
	e->level = 1;
	e->ones = 0;
	memset(buf, 0, bytes);
}

// One data bit, NRZI coded: a 0 changes the tone, a 1 keeps it
static bool put(hdlc_enc_t *e, bool bit)
{
	if (e->nbits >= e->max_bits) {
		return false;
	}
	if (!bit) {
		e->level ^= 1u;
	}
	uint8_t m = (uint8_t)(1u << (e->nbits & 7u));
	if (e->level) {
		e->buf[e->nbits >> 3] |= m;
	} else {
		e->buf[e->nbits >> 3] &= (uint8_t)~m;	// written both ways: an encoder state copied back can rewrite
	}
	e->nbits++;
	return true;
}

bool hdlc_enc_flags(hdlc_enc_t *e, uint16_t n)
{
	while (n--) {
		for (int i = 0; i < 8; i++) {
			if (!put(e, (HDLC_FLAG >> i) & 1u)) {
				return false;
			}
		}
	}
	e->ones = 0;
	return true;
}

static bool put_byte(hdlc_enc_t *e, uint8_t b)
{
	for (int i = 0; i < 8; i++) {
		bool bit = (b >> i) & 1u;
		if (!put(e, bit)) {
			return false;
		}
		if (bit) {
			if (++e->ones == 5) {
				if (!put(e, false)) {	// a 0 after five 1s, so data never looks like a flag
					return false;
				}
				e->ones = 0;
			}
		} else {
			e->ones = 0;
		}
	}
	return true;
}

bool hdlc_enc_frame(hdlc_enc_t *e, const uint8_t *frame, size_t n)
{
	uint16_t fcs = ax25_fcs(frame, n);
	e->ones = 0;
	for (size_t i = 0; i < n; i++) {
		if (!put_byte(e, frame[i])) {
			return false;
		}
	}
	return put_byte(e, (uint8_t)fcs) && put_byte(e, (uint8_t)(fcs >> 8));
}

uint16_t hdlc_flags_for_ms(uint16_t ms, uint16_t baud, uint16_t min)
{
	uint32_t n = ((uint32_t)ms * baud + 7999u) / 8000u;	// 8 bits a flag
	return n < min ? min : (uint16_t)n;
}

void hdlc_dec_init(hdlc_dec_t *d)
{
	memset(d, 0, sizeof(*d));
	d->stuff_at = UINT32_MAX;
}

static void append(hdlc_dec_t *d, bool bit)
{
	if (d->nbits >= HDLC_BUF_MAX * 8u) {
		d->in_frame = false;	// too long: wait for the next flag
		d->nbits = 0;
		return;
	}
	if ((d->nbits & 7u) == 0) {
		d->buf[d->nbits >> 3] = 0;
	}
	if (bit) {
		d->buf[d->nbits >> 3] |= (uint8_t)(1u << (d->nbits & 7u));
	}
	d->nbits++;
}

// HK6B P130: a frame whose FCS fails because of one wrong bit, or one wrong tone (two neighbouring bits), is mended. The FCS is a CRC, linear apart from its start
// value and final inversion, so the difference between the FCS computed and the one received (the syndrome) depends
// only on which bit is wrong: the syndrome of bit i is the register after a 1 enters at bit i and the rest of the
// frame's bits enter as 0s. Walking back from the last bit finds the one whose syndrome matches, if any, in one pass
// (no table, no recomputed CRC), the pair's syndrome too. A syndrome of one bit is a wrong bit in the FCS itself: the frame is right. Tried
// only on frames that start with an address of callsign characters, so channel noise isn't turned into frames.
static bool addr_like(const uint8_t *a)
{
	for (int i = 0; i < 6; i++) {
		uint8_t c = (uint8_t)(a[i] >> 1);
		if ((a[i] & 1u) || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) {
			return false;
		}
	}
	return true;
}

static uint32_t fixed_n;
static uint8_t bad_keep[HDLC_BAD_KEEP];
static uint16_t bad_len;

uint32_t hdlc_fixed(void)
{
	return fixed_n;
}

size_t hdlc_last_bad(uint8_t *out, size_t max, size_t *len)
{
	size_t n = bad_len < HDLC_BAD_KEEP ? bad_len : HDLC_BAD_KEEP;
	if (n > max) {
		n = max;
	}
	memcpy(out, bad_keep, n);
	*len = bad_len;
	return n;
}

static bool fix_one_bit(uint8_t *buf, size_t len)	// len: the frame and its FCS
{
	const size_t n = len - 2u;
	const uint16_t fcs = (uint16_t)(buf[n] | (buf[n + 1u] << 8));
	const uint16_t syn = (uint16_t)(ax25_fcs(buf, n) ^ fcs);

	if (syn == 0u || !addr_like(buf)) {
		return false;
	}
	if ((syn & (syn - 1u)) == 0u) {
		return true;		// the wrong bit is in the FCS
	}
	// A tone decided wrong flips two neighbouring bits (NRZI: the change before it and the one after): bits i and i + 1
	// together have the syndrome s(i) ^ s(i + 1)
	uint16_t s = 0x8408u, next = 0u;	// s(i): a 1 in the last bit, then each bit before it one more step
	for (uint32_t i = (uint32_t)n * 8u; i-- > 0u;) {
		if (s == syn) {
			buf[i >> 3] ^= (uint8_t)(1u << (i & 7u));
			return true;
		}
		if (next != 0u && (uint16_t)(s ^ next) == syn) {
			buf[i >> 3] ^= (uint8_t)(1u << (i & 7u));
			buf[(i + 1u) >> 3] ^= (uint8_t)(1u << ((i + 1u) & 7u));
			return true;
		}
		next = s;
		s = (s & 1u) ? (uint16_t)((s >> 1) ^ 0x8408u) : (uint16_t)(s >> 1);
	}
	return false;
}

size_t hdlc_dec_bit(hdlc_dec_t *d, bool mark)
{
	bool bit = (uint8_t)mark == d->last;	// NRZI: no change = 1
	d->last = (uint8_t)mark;
	size_t out = 0;

	if (bit) {
		if (++d->ones >= 7) {		// seven 1s: abort (or an idle channel)
			if (d->in_frame && d->ones == 7) {
				d->aborts++;
			}
			d->in_frame = false;
			d->nbits = 0;
			return 0;
		}
		if (d->in_frame) {
			append(d, true);
		}
		return 0;
	}
	if (d->ones == 6) {			// 0111111 0: a flag
		if (d->in_frame && d->nbits >= 7u) {
			uint32_t n = d->nbits - 7u;	// the flag's first seven bits went in
			// HK6B P130: a sender that leaves out the stuffed 0 after a frame ending in five 1s (seen on a Quansheng
			// UV-K10PRO's APRS) makes the flag's own 0 read as that stuffed 0: the frame then ends where it was dropped
			if ((n & 7u) != 0 && d->stuff_at == d->nbits - 6u) {
				n = d->stuff_at;
			}
			if ((n & 7u) == 0 && n / 8u >= HDLC_FRAME_MIN) {
				size_t len = n / 8u;
				uint16_t fcs = (uint16_t)(d->buf[len - 2u] | (d->buf[len - 1u] << 8));
				bool good = ax25_fcs(d->buf, len - 2u) == fcs;
				if (!good && fix_one_bit(d->buf, len)) {
					good = true;
					fixed_n++;
				}
				if (good) {
					d->frames++;
					out = len - 2u;
				} else {
					d->fcs_errors++;
					bad_len = (uint16_t)len;
					memcpy(bad_keep, d->buf, len < HDLC_BAD_KEEP ? len : HDLC_BAD_KEEP);
				}
			}
		}
		d->in_frame = true;
		d->nbits = 0;
		d->stuff_at = UINT32_MAX;
	} else if (d->ones == 5) {
		// a stuffed 0: dropped
		d->stuff_at = d->nbits;
	} else if (d->in_frame) {
		append(d, false);
	}
	d->ones = 0;
	return out;
}
