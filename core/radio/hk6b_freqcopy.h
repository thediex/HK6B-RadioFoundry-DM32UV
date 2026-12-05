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
} fc_t;
_Static_assert(sizeof(fc_t) <= 64, "FC state budget");
static inline bool fc_active(const fc_t *f) {
    return f->state == FC_TUNE || f->state == FC_SETTLE || f->state == FC_PAUSED;
}
static inline bool fc_start(fc_t *f, uint32_t lo, uint32_t hi, uint32_t step) {
    if (fc_active(f) || !((lo >= 136000000u && hi <= 174000000u) ||
        (lo >= 400000000u && hi <= 640000000u)) ||
        hi < lo || step != 12500u || (hi-lo)%step != 0) return false;
    *f = (fc_t){ .low=lo, .high=hi, .step=step, .hz=lo,
                 .best_rssi=INT16_MIN, .state=FC_TUNE, .band_lo=lo, .band_hi=hi, .dir=1 };
    return true;
}
static inline void fc_tuned(fc_t *f, uint32_t now_us, bool ok) {
    if (f->state != FC_TUNE) return;
    if (!ok) { f->state=FC_ERROR; return; }
    f->due=now_us+15000u;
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
static inline void fc_resume(fc_t *f) {
    f->phase=0; f->step=12500u; f->best_hz=0; f->best_rssi=INT16_MIN;
    f->best_noise=0; f->confirms=0;
    if (f->priority==2) {
        f->low=f->band_lo; f->high=f->band_hi;
        if (f->resume>=f->low && f->resume<=f->high) { f->hz=f->resume; f->state=FC_TUNE; }
        else if (f->loop) { f->hz=f->dir<0?f->high:f->low; f->state=FC_TUNE; }
        else f->state=FC_EMPTY;
        return;
    }
    fc_segment(f);
    if (f->resume<=f->high) { f->hz=f->resume; f->state=FC_TUNE; }
    else if (f->segment<2) { ++f->segment; fc_segment(f); f->hz=f->low; f->state=FC_TUNE; }
    else if (f->loop) { f->segment=0; fc_segment(f); f->hz=f->low; f->state=FC_TUNE; }
    else f->state=FC_EMPTY;
}
static inline bool fc_continue(fc_t *f) {
    if (f->state!=FC_FOUND || !f->best_hz) return false;
    uint32_t next=(f->best_hz/12500u+2u)*12500u;
    if (f->priority==2) {
        f->resume=f->dir<0 ? (f->best_hz/12500u)*12500u-12500u : next;
        fc_resume(f);
    } else if (f->priority) {
        if (next>f->resume) f->resume=next;
        fc_resume(f);
    } else {
        uint32_t hi=f->band_hi;
        if (f->loop) { f->priority=2; f->resume=next; fc_resume(f); }
        else if (next>hi) { f->best_hz=0; f->state=FC_EMPTY; }
        else { uint16_t visited=f->visited; if (!fc_start(f,next,hi,12500u)) return false; f->visited=visited; }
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
    uint32_t grid=f->band_lo+((at-f->band_lo)/12500u)*12500u;
    f->resume=f->dir<0?grid-12500u:grid+12500u;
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
static inline bool fc_sample(fc_t *f, uint32_t now_us, int16_t rssi, uint8_t noise) {
    if (!fc_ready(f,now_us)) return false;
    if (f->visited<UINT16_MAX) ++f->visited;
    if (f->hz>=f->band_lo && f->hz<=f->band_hi) {
        uint32_t bin=((f->hz-f->band_lo)*16u)/(f->band_hi-f->band_lo+1u);
        int level=rssi+130; if (level<1) level=1; if (level>130) level=130;
        if (bin<16 && level>f->bins[bin]) f->bins[bin]=(uint8_t)level;
    }
    bool good=rssi>=-85 && noise<=63;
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
        f->resume=f->dir<0?f->hz-12500u:f->hz+12500u; fc_refine(f); return true;
    }
    if ((f->phase==0 && f->dir<0)?f->hz<=f->low:f->hz>=f->high) {
        if (f->best_hz && f->phase<2) fc_refine(f);
        else if (f->priority && f->phase==2 && f->best_hz) {
            f->phase=3; f->confirms=0; f->hz=f->best_hz; f->state=FC_TUNE;
        } else if (f->priority) { f->resume=f->dir<0?f->low-12500u:f->high+12500u; fc_resume(f); }
        else if (f->loop && !f->best_hz) { f->hz=f->dir<0?f->high:f->low; f->state=FC_TUNE; }
        else f->state=f->best_hz?FC_FOUND:FC_EMPTY;
    } else { if (f->phase==0 && f->dir<0) f->hz-=f->step; else f->hz+=f->step; f->state=FC_TUNE; }
    return true;
}
static inline bool fc_pause_toggle(fc_t *f) {
    if (f->state==FC_PAUSED) { f->state=FC_TUNE; return true; }
    if (f->state!=FC_TUNE && f->state!=FC_SETTLE) return false;
    if (f->phase==3) f->confirms=0;
    f->state=FC_PAUSED; return true;
}
static inline void fc_cancel(fc_t *f) {
    if (fc_active(f)) { f->best_hz=0; f->state=FC_CANCELLED; }
}
#endif
