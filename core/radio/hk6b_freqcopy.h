/* SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Steven Moreno (HK6B)
 * HK6B P127: hardware-independent receive-only sweep.
 * Caller owns RF, restores it on every terminal state.
 */
#ifndef HK6B_FREQCOPY_H
#define HK6B_FREQCOPY_H
#include <stdint.h>
#include <stdbool.h>

typedef enum { FC_IDLE, FC_TUNE, FC_SETTLE, FC_FOUND, FC_EMPTY,
               FC_CANCELLED, FC_ERROR, FC_REJECTED, FC_PAUSED } fc_state_t;
typedef struct {
    uint32_t low, high, step, hz, due, best_hz;
    int16_t best_rssi;
    uint16_t visited;
    uint8_t best_noise, state, phase;
    bool loop;
    uint32_t band_lo, band_hi;
    uint32_t resume;
    uint8_t priority, segment, confirms;
    int8_t dir;
    uint8_t bins[16];
    uint16_t coarse; /* P129-F03: coarse sweep step (12500 / 6250 / 2500 Hz), 0 = 12500 */
} fc_t;
_Static_assert(sizeof(fc_t) <= 68, "FC state budget");
/* P129-F03: every coarse step divides 12.5 kHz, so the 12.5 kHz raster and its offsets stay on the grid */
#define FC_STEP_OK(s) ((s)==12500u || (s)==6250u || (s)==2500u)
static inline uint32_t fc_coarse(const fc_t *f) { return f->coarse ? f->coarse : 12500u; }
static inline bool fc_active(const fc_t *f) {
    return f->state == FC_TUNE || f->state == FC_SETTLE || f->state == FC_PAUSED;
}
static inline bool fc_start(fc_t *f, uint32_t lo, uint32_t hi, uint32_t step) {
    if (fc_active(f) || !((lo >= 136000000u && hi <= 174000000u) ||
        (lo >= 400000000u && hi <= 640000000u)) ||
        hi < lo || !FC_STEP_OK(step) || (hi-lo)%step != 0) return false;
    *f = (fc_t){ .low=lo, .high=hi, .step=step, .hz=lo,
                 .best_rssi=INT16_MIN, .state=FC_TUNE, .band_lo=lo, .band_hi=hi, .dir=1, .coarse=(uint16_t)step };
    return true;
}
static inline void fc_tuned(fc_t *f, uint32_t now_us, bool ok) {
    if (f->state != FC_TUNE) return;
    if (!ok) { f->state=FC_ERROR; return; }
    f->due=now_us+15000u;
    /* P129-F03: each looping pass starts 0-31 ms later (spread by visited). With a fixed time per step, a
     * pass length near a multiple of the 60 ms TDMA frame read a simplex burst always in its gap */
    if (f->phase==0 && f->loop && f->hz==(f->dir<0?f->high:f->low))
        f->due+=(uint32_t)((uint16_t)(f->visited*40503u)>>11)*1000u;
    f->state=FC_SETTLE;
}
static inline bool fc_ready(const fc_t *f, uint32_t now_us) {
    return f->state==FC_SETTLE && (uint32_t)(now_us-f->due)<0x80000000u;
}
/* Priority UHF: disjoint coarse segments; refinement can cross boundaries. */
static inline void fc_priority_uhf(fc_t *f) {
    f->priority=1; f->segment=0;
    f->low=430000000u; f->high=470000000u; f->hz=f->low;
}
static inline void fc_segment(fc_t *f) {
    if (f->segment==0) { f->low=430000000u; f->high=470000000u; }
    else if (f->segment==1) { f->low=470012500u; f->high=480000000u; }
    else { f->low=400000000u; f->high=429987500u; }
}
/* P129-F03: a resume point from an older (coarser) step stays on the current grid (no-op at 12.5 kHz) */
static inline uint32_t fc_on_grid(const fc_t *f, uint32_t hz) {
    return hz>=f->band_lo ? f->band_lo+((hz-f->band_lo)/fc_coarse(f))*fc_coarse(f) : hz;
}
static inline void fc_resume(fc_t *f) {
    f->phase=0; f->step=fc_coarse(f); f->best_hz=0; f->best_rssi=INT16_MIN;
    f->best_noise=0; f->confirms=0;
    if (f->priority==2) {
        f->low=f->band_lo; f->high=f->band_hi;
        if (f->resume>=f->low && f->resume<=f->high) { f->hz=fc_on_grid(f,f->resume); f->state=FC_TUNE; }
        else if (f->loop) { f->hz=f->dir<0?f->high:f->low; f->state=FC_TUNE; }
        else f->state=FC_EMPTY;
        return;
    }
    fc_segment(f);
    if (f->resume<=f->high) { f->hz=fc_on_grid(f,f->resume); f->state=FC_TUNE; }
    else if (f->segment<2) { ++f->segment; fc_segment(f); f->hz=f->low; f->state=FC_TUNE; }
    else if (f->loop) { f->segment=0; fc_segment(f); f->hz=f->low; f->state=FC_TUNE; }
    else f->state=FC_EMPTY;
}
static inline bool fc_continue(fc_t *f) {
    if (f->state!=FC_FOUND || !f->best_hz) return false;
    /* P129-F03: c=12500 gives the P128 values ((best/12.5k+2)*12.5k up, (best/12.5k)*12.5k-12.5k down) */
    const uint32_t c=fc_coarse(f), g=(f->best_hz/c)*c;
    uint32_t next=g+12500u+c;
    if (f->priority==2) {
        f->resume=f->dir<0 ? g-12500u : next;
        fc_resume(f);
    } else if (f->priority) {
        if (next>f->resume) f->resume=next;
        fc_resume(f);
    } else {
        uint32_t hi=f->band_hi;
        if (f->loop) { f->priority=2; f->resume=next; fc_resume(f); }
        else if (next>hi) { f->best_hz=0; f->state=FC_EMPTY; }
        else { uint16_t visited=f->visited; if (!fc_start(f,next,hi,c)) return false; f->visited=visited; }
    }
    return true;
}
/* Direction change abandons partial refinement, never changes RF directly. */
static inline bool fc_direction(fc_t *f, int dir) {
    if (!fc_active(f) && f->state!=FC_FOUND) return false;
    if (f->state==FC_PAUSED && f->dir==dir) { f->state=FC_TUNE; return true; }
    if (fc_active(f) && f->dir==dir) return true;
    if (f->state==FC_FOUND && f->priority==1 && dir>0) return fc_continue(f);
    uint32_t at=f->state==FC_FOUND?f->best_hz:f->hz;
    bool found=f->state==FC_FOUND;
    f->priority=2; f->dir=dir<0?-1:1;
    const uint32_t c=fc_coarse(f);
    uint32_t grid=f->band_lo+((at-f->band_lo)/c)*c;
    f->resume=f->dir<0?grid-c:grid+c;
    if (found) { if (f->dir>0) f->resume+=12500u; else f->resume-=12500u; }
    fc_resume(f); return true;
}
static inline void fc_refine(fc_t *f) {
    uint32_t radius=f->phase==0?12500u:2500u;
    uint32_t center=f->best_hz;
    f->step=f->phase==0?2500u:250u;
    f->low=center-radius<f->band_lo?f->band_lo:center-radius;
    f->high=center+radius>f->band_hi?f->band_hi:center+radius;
    f->hz=f->low; ++f->phase; f->state=FC_TUNE;
}
/* P129: digital-aware acquisition. The FD6818 noise reading is an FM measure and stays high on 4FSK
 * (DMR -58 dBm read noise 66-76 in P128-F04B7E), so digital carriers failed noise<=63. A sample is also good
 * when it stands FC_DIG_MARGIN_DB over the band's floor (an average of non-candidate reads in the coarse pass).
 * TDMA bursts (30 ms on / 30 ms off) are bridged by holding the peak of FC_PEAK_READS reads, 15 ms apart,
 * while refining and confirming. The state lives outside fc_t (its 64-byte budget is full). */
typedef struct { int16_t floor_q3, peak_rssi; uint8_t peak_noise, reads; bool floor_ok; } fc_dig_t;
#define FC_DIG_MARGIN_DB 12
#define FC_DIG_MIN_RSSI  (-95)
#define FC_PEAK_READS    4u
static inline bool fc_analog_good(int16_t rssi, uint8_t noise) { return rssi>=-85 && noise<=63; }
static inline void fc_dig_reset(fc_dig_t *d) { *d=(fc_dig_t){0}; }
static inline bool fc_dig_candidate(const fc_dig_t *d, int16_t rssi) {
    return d->floor_ok && rssi>=FC_DIG_MIN_RSSI && rssi>=d->floor_q3/8+FC_DIG_MARGIN_DB;
}
static inline void fc_dig_floor(fc_dig_t *d, int16_t rssi, bool candidate) {
    if (!d->floor_ok) { d->floor_q3=(int16_t)(rssi*8); d->floor_ok=true; return; }
    if (!candidate) d->floor_q3=(int16_t)(d->floor_q3+(rssi*8-d->floor_q3)/8);
}
/* One read in; true when a sample is ready: every read in the coarse pass; after it, the first good read
 * (P129-F02: no wait on a continuous carrier) or else the peak of FC_PEAK_READS reads (a TDMA gap) */
static inline bool fc_dig_read(fc_dig_t *d, const fc_t *f, int16_t *rssi, uint8_t *noise) {
    /* An analog find (low FM noise at detection) keeps the P128 timing: one read per step */
    if (f->phase==0 || f->best_noise<=63u) { d->reads=0; return true; }
    const bool good=fc_analog_good(*rssi,*noise) || fc_dig_candidate(d,*rssi);
    if (!d->reads || *rssi>d->peak_rssi) { d->peak_rssi=*rssi; d->peak_noise=*noise; }
    if (!good && ++d->reads<FC_PEAK_READS) return false;
    *rssi=d->peak_rssi; *noise=d->peak_noise; d->reads=0;
    return true;
}
/* P129-F02: a digital carrier (FM noise reading over 63) needs no 250 Hz pass: after the 2.5 kHz pass it is
 * confirmed at its peak. Call right after the sample that ended phase 1. True when phase 2 was skipped */
static inline bool fc_skip_fine(fc_t *f) {
    if (!f->priority || f->phase!=2 || f->state!=FC_TUNE || !f->best_hz || f->best_noise<=63u) return false;
    /* Digital channels sit on the raster: snap the 2.5 kHz peak (fading moves it a few kHz) to the coarse
     * grid (P129-F03: 12.5 / 6.25 / 2.5 kHz as chosen; 12.5 kHz is the F02 behaviour) */
    const uint32_t c=fc_coarse(f);
    uint32_t snap=((f->best_hz+c/2u)/c)*c;
    if (snap>=f->band_lo && snap<=f->band_hi) f->best_hz=snap;
    f->phase=3; f->confirms=0; f->hz=f->best_hz; f->state=FC_TUNE;
    return true;
}
static inline bool fc_sample_ex(fc_t *f, uint32_t now_us, int16_t rssi, uint8_t noise, bool digital) {
    if (!fc_ready(f,now_us)) return false;
    if (f->visited<UINT16_MAX) ++f->visited;
    if (f->hz>=f->band_lo && f->hz<=f->band_hi) {
        uint32_t bin=((f->hz-f->band_lo)*16u)/(f->band_hi-f->band_lo+1u);
        int level=rssi+130; if (level<1) level=1; if (level>130) level=130;
        if (bin<16 && level>f->bins[bin]) f->bins[bin]=(uint8_t)level;
    }
    bool good=fc_analog_good(rssi,noise) || digital;
    if (f->priority && f->phase==3) {
        /* Three fresh measurements at the refined frequency, not old peak data. */
        if (!good || rssi < f->best_rssi-12) fc_resume(f);
        else if (++f->confirms>=3) { f->best_rssi=rssi; f->best_noise=noise; f->state=FC_FOUND; }
        else f->due=now_us+15000u;
        return true;
    }
    if (good && (!f->best_hz || rssi>f->best_rssi ||
        (rssi==f->best_rssi && noise<f->best_noise))) {
        f->best_hz=f->hz; f->best_rssi=rssi; f->best_noise=noise;
    }
    if (f->priority && f->phase==0 && good) {
        f->resume=f->dir<0?f->hz-fc_coarse(f):f->hz+fc_coarse(f); fc_refine(f); return true;
    }
    if ((f->phase==0 && f->dir<0)?f->hz<=f->low:f->hz>=f->high) {
        if (f->best_hz && f->phase<2) fc_refine(f);
        else if (f->priority && f->phase==2 && f->best_hz) {
            f->phase=3; f->confirms=0; f->hz=f->best_hz; f->state=FC_TUNE;
        } else if (f->priority) { f->resume=f->dir<0?f->low-fc_coarse(f):f->high+fc_coarse(f); fc_resume(f); }
        else if (f->loop && !f->best_hz) { f->hz=f->dir<0?f->high:f->low; f->state=FC_TUNE; }
        else f->state=f->best_hz?FC_FOUND:FC_EMPTY;
    } else { if (f->phase==0 && f->dir<0) f->hz-=f->step; else f->hz+=f->step; f->state=FC_TUNE; }
    return true;
}
/* The original analog-only criterion (host tests, DebugLink bench) */
static inline bool fc_sample(fc_t *f, uint32_t now_us, int16_t rssi, uint8_t noise) {
    return fc_sample_ex(f,now_us,rssi,noise,false);
}
static inline bool fc_pause_toggle(fc_t *f) {
    if (f->state==FC_PAUSED) { f->state=FC_TUNE; return true; }
    if (f->state!=FC_TUNE && f->state!=FC_SETTLE) return false;
    if (f->phase==3) f->confirms=0;
    f->state=FC_PAUSED; return true;
}
/* P129-F03: change the coarse step while sweeping or on a result. In the coarse pass the sweep realigns
 * to the new grid at once; during refine / confirm (and on FOUND) it applies from the next coarse pass */
static inline bool fc_set_coarse(fc_t *f, uint32_t step) {
    if (!FC_STEP_OK(step) || (!fc_active(f) && f->state!=FC_FOUND)) return false;
    f->coarse=(uint16_t)step;
    if (f->phase==0 && f->state!=FC_FOUND) {
        f->step=step;
        f->hz=fc_on_grid(f,f->hz);
        if (f->state==FC_SETTLE) f->state=FC_TUNE;
    }
    return true;
}
static inline void fc_cancel(fc_t *f) {
    if (fc_active(f)) { f->best_hz=0; f->state=FC_CANCELLED; }
}
#endif
