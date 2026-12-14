// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// The radio core's task: a request queue in front of the state machine (radio_sm.c), a status poll every
// RADIO_POLL_MS, the DMR call stack every RADIO_TICK_MS, and a snapshot of the view that other tasks copy under a
// mutex. It also implements the hotspot's radio operations (hotspot_radio_ops_t): they post requests and never wait,
// so the host link's MMDVM replies stay fast (docs/testing/mmdvm-audit.md A-15).
#include <string.h>
#include "radio/radio.h"
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK
#include "board.h"
#include "radio/beep.h"
#include "debuglink/dlog.h"
#if CONFIG_SUBTONE
#include "radio/tones.h"
#if CONFIG_APRS_AFSK && CONFIG_APRS_RX && CONFIG_DMR
extern void hrc_fm_rx_stats(uint32_t *halves, uint32_t *dropped);
#endif
extern bool dm32_fc_ctcss_set(uint16_t hz_x10);
extern bool dm32_fc_ctcss_update(uint16_t hz_x10);
extern bool dm32_fc_ctcss_pair(uint16_t a, uint16_t b);
extern uint8_t dm32_fc_ctcss_pair_status(void);
#endif
#endif
#include "radio/radio_sm.h"
#include "radio/radio_trunk.h"
#include "hal_time.h"
#include "config.h"
#if CONFIG_HOTSPOT
#include "hotspot/hotspot.h"
#include "radio/radio_hotspot.h"
#endif
#if CONFIG_DMR
#include "dmr/call/dmr_call.h"
#include "dmr/call/dmr_lc.h"
#endif
#if CONFIG_DMR_DATA_CORE
#include "dmr/dmrDataService.h"
#endif
#if CONFIG_DMR_EMERGENCY
#include "dmr/dmr_emergency.h"
#endif
#if CONFIG_APRS
#include "aprs/aprs.h"
#endif
#if CONFIG_POSITION
#include "position/position.h"
#endif
#if CONFIG_SATELLITE_TLE
#include "satellite/service.h"
#endif
#if CONFIG_ZONE_WRITE
#include "codeplug/zone_edit.h"
#endif
#if CONFIG_AIR_RAW
#include "debuglink/debuglink_air.h"
#endif
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

// Task layout (see core/app/app.c for the whole picture)
#define RADIO_TASK_PRIORITY	4
#if CONFIG_DMR
#define RADIO_TASK_STACK	776	// words: the DMR call stack and the AMBE FEC run here (the deepest maximal build: 2744 B + margin)
#else
#define RADIO_TASK_STACK	512	// words
#endif
#define RADIO_QUEUE_LEN		16

static radio_sm_t sm RFOUNDRY_CPU_RAM;	// owned by the radio task; CPU only
static radio_settings_t pending_settings;	// radio_set_settings -> the radio task, under view_lock
static radio_settings_t shared_settings;	// the published copy, under view_lock
// Settings generations, under view_lock: radio_set_settings counts sent, the radio task notes the one it copied
// (taken) and publish() the one shared_settings now holds (published). While published lags sent, the last sent
// settings are the ones in force soon, so radio_get_settings answers with them
static uint32_t settings_sent, settings_taken, settings_published;
static radio_view_t shared_view;	// the published copy, under view_lock
#if CONFIG_SATELLITE_TLE
static radio_satellite_view_t shared_satellite_view;
// A static for now, not pvPortMalloc: the RTOS heap holds every task stack and, where it is only the CPU RAM the statics
// leave, has no room for this. Zeroed at start-up like any .bss
static satellite_service_t satellite_service_state;
static satellite_service_t *const satellite_service = &satellite_service_state;
static SemaphoreHandle_t satellite_lock;
#endif
#if CONFIG_P25
static radio_p25_settings_t pending_p25;	// radio_req_p25_settings -> the radio task, under view_lock
#endif
#if CONFIG_NXDN
static radio_nxdn_settings_t pending_nxdn;	// radio_req_nxdn_settings -> the radio task, under view_lock
#endif
#if CONFIG_AIR_RAW
static volatile bool bench_held, bench_keyed;	// published sm.air_bench, sm.bench_keyed
static volatile uint8_t bench_ack;		// published sm.bench_seq
static uint8_t bench_seq;			// the debug link task's
static const debuglink_air_core_t bench_core;	// below
#endif
#if CONFIG_DMR_TRUNK
static radio_t3_view_t shared_t3;	// ... and the whole trunking view (radio_get_t3_view)
#endif
static volatile bool dtmf_ready;	// shared_view.dtmf_ready, read without the lock (radio_dtmf_ready)
#if CONFIG_DUAL_WATCH
static channel_t shared_vfo[2];		// the VFOs' settings (radio_get_vfo), under view_lock
static bool shared_vfo_ok[2];
#endif
#if CONFIG_SCAN
static radio_dual_ref_t shared_dual[2];	// dual watch (radio_get_dual), under view_lock
static uint8_t shared_dual_sel, shared_dual_at;
static bool shared_dual_on;
#endif
static volatile uint32_t shared_serial;
static volatile bool power_off_busy;	// radio_req_power_off until the radio core is done
static volatile bool power_off_wanted;	// published view.power_off
static SemaphoreHandle_t view_lock;
static QueueHandle_t requests;

static volatile uint32_t req_handled, req_dropped;

static bool send(const radio_req_t *req, TickType_t wait)
{
	if (xQueueSend(requests, req, wait) != pdTRUE) {
		req_dropped++;	// the queue was full: the request is lost
		return false;
	}
	return true;
}

#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK
/* Experimental bench sweep: no VFO/channel edits. Only the radio task owns RF. */
static fc_t fc, fc_shared;
static fc_dig_t fc_dig;   /* P129: band floor and TDMA peak hold */
static uint32_t fc_gen, fc_shared_gen, fc_started_ms, fc_timeout_ms, fc_origin_hz;
static volatile bool fc_rf_lock;
static radio_fc_origin_t fc_origin;
static bool fc_session;
static bool fc_shared_locked, fc_restore_fault, fc_ptt_inhibit, fc_auto_listen;
/* F04B7A: bounded acquisition diagnostics; no changes to RF decisions. */
static struct {
    uint32_t peak_hz, start_ms;
    int16_t peak_rssi;
    uint8_t n, weak, noisy, good, peak_noise;
} fc_diag;
static void fc_diag_reset(void)
{
    memset(&fc_diag,0,sizeof fc_diag);
}
static void fc_diag_flush(void)
{
    if (!fc_diag.n) return;
    dlog("FC7 n=%u weak=%u noise=%u ok=%u ms=%u",
         (unsigned)fc_diag.n,(unsigned)fc_diag.weak,(unsigned)fc_diag.noisy,
         (unsigned)fc_diag.good,(unsigned)(hal_millis()-fc_diag.start_ms));
    dlog("FC7 peak=%u rssi=%d noise=%u state=%u",
         (unsigned)fc_diag.peak_hz,(int)fc_diag.peak_rssi,
         (unsigned)fc_diag.peak_noise,(unsigned)fc.state);
    fc_diag_reset();
}
static void fc_diag_sample(uint32_t hz, int16_t rssi, uint8_t noise)
{
    if (!fc_diag.n) fc_diag.start_ms=hal_millis();
    if (!fc_diag.n || rssi>fc_diag.peak_rssi) {
        fc_diag.peak_hz=hz; fc_diag.peak_rssi=rssi; fc_diag.peak_noise=noise;
    }
    ++fc_diag.n;
    if (rssi < -85) ++fc_diag.weak;
    else if (noise > 63) ++fc_diag.noisy;
    else ++fc_diag.good;
    if (fc_diag.n>=32) fc_diag_flush();
}

#if CONFIG_DMR
/* F05D: RX-only sync and validated air parameters; no call stack or TX operations. */
static uint8_t fc_dmr_state, fc_dmr_shared;
static volatile uint8_t fc_dmr_meta_rx;
static uint8_t fc_dmr_meta_shared;
/* F38/F54/F55: voice LC header destination on any frequency; no changes to RX policy.
 * The LC header travels in clear even when the voice payload is encrypted.
 * Result: bits 0-23 destination, bit 31 private call (ID), bit 30 privacy service flag. */
#define FC_DMR_DST_PRIVATE 0x80000000u
#define FC_DMR_DST_ENC     0x40000000u
static volatile uint32_t fc_dmr_lab_tg_rx;
static uint32_t fc_dmr_lab_tg_shared;
/* F57 diagnostic: voice LCs decoded in this search and the last FID/FLCO seen. */
static volatile uint8_t fc_dmr_lc_n, fc_dmr_lc_fid, fc_dmr_lc_flco;
/* F58: shared word bits 24-25 RAS (0 unknown, 1 no, 2 probable), bits 28-29 TS of the LC.
 * RAS is a heuristic: LC headers/terminators whose slot type decodes but whose LC check
 * fails, with no valid one heard (an RAS key alters that check). Weak signal can mimic it. */
#define FC_DMR_TS_SHIFT  28u
#define FC_DMR_RAS_SHIFT 24u
static volatile uint8_t fc_dmr_hdr_ok, fc_dmr_hdr_bad;
static bool fc_dmr_continuous;     /* manual DMR FIND: listen until BACK */
static uint32_t fc_dmr_tg_logged;
static uint32_t fc_dmr_lab_header_tg(const dmr_burst_t *b)
{
    uint8_t lc[DMR_LC_BYTES];
    dmr_lc_t l;
    /* F54: any color code and any sync family already accepted by fc_dmr_event (MS, BS, TS1, TS2). */
    if (!b->crc_ok || !b->in_step || b->cc > 15u) return 0;
    if (b->kind == DMR_BURST_VOICE_LC_HEADER || b->kind == DMR_BURST_TERMINATOR_LC) {
        if (b->pi) return 0;
        /* Require parity validation on the current header/terminator, never stale LC. */
        const uint8_t mask = b->kind == DMR_BURST_VOICE_LC_HEADER ?
            DMR_RS_MASK_VOICE_HEADER : DMR_RS_MASK_TERMINATOR;
        if (b->len >= DMR_LC_FULL_BYTES) {
            if (dmr_lc_decode_full(b->payload, mask, lc) < 0 &&
                dmr_lc_decode_full(b->payload, 0, lc) < 0) return 0;
        } else {
            if (!b->lc_valid) return 0;
            memcpy(lc, b->lc, DMR_LC_BYTES);
        }
    } else if (b->kind == DMR_BURST_VOICE && b->lc_valid) {
        /* F57 late entry: embedded LC completed at voice F. The driver only flags an LC
         * of this reception (dmr_call.c rx_late_entry relies on the same contract). */
        memcpy(lc, b->lc, DMR_LC_BYTES);
    } else return 0;
    dmr_lc_unpack(lc, &l);
    fc_dmr_lc_fid=l.fid; fc_dmr_lc_flco=l.flco;
    if (fc_dmr_lc_n<255u) fc_dmr_lc_n++;
    /* F57: FID and PF are not filtered, as in the DMR call stack (Motorola FID 0x10 etc.). */
    if (l.flco != DMR_FLCO_GROUP_VOICE && l.flco != DMR_FLCO_UNIT_VOICE) return 0;
    uint32_t dst = l.dst & 0x00FFFFFFu;
    if (!dst) return 0;
    if (l.flco == DMR_FLCO_UNIT_VOICE) dst |= FC_DMR_DST_PRIVATE;
    if (l.svc & DMR_SVC_PRIVACY) dst |= FC_DMR_DST_ENC;
    return dst;
}
static bool fc_dmr_mode;
/* F33/F54/F55: temporary origin for an unprotected DMR memory; probe on any frequency. */
static bool fc_dmr_lab_origin;
static uint32_t fc_dmr_lab_hz;  /* origin memory RX frequency, checked on return */
/* P129-F04: DMR FIND hands the identified channel to the normal call stack so it is heard (temporary VFO in DMR) */
static bool fc_dmr_listening;
static uint32_t fc_dmr_hz, fc_dmr_cc_ms, fc_dmr_heard_ms;
static uint8_t fc_dmr_origin_cc;
static volatile bool fc_dmr_accept, fc_dmr_seen;
static void fc_dmr_event(const dmr_event_t *ev, void *ctx)
{
    (void)ctx;
    if (ev->kind != DMR_EV_BURST_RX || !ev->burst) return;
    const dmr_burst_t *b=ev->burst;
    if (!b->in_step || b->sync < DMR_SYNC_MS || b->sync > DMR_SYNC_TS2) return;
    /* F58 RAS heuristic counters (headers and terminators only, before the CRC filter). */
    if (fc_dmr_accept && (b->kind==DMR_BURST_VOICE_LC_HEADER || b->kind==DMR_BURST_TERMINATOR_LC)) {
        if (b->crc_ok) { if (fc_dmr_hdr_ok<255u) fc_dmr_hdr_ok++; }
        else if (fc_dmr_hdr_bad<255u) fc_dmr_hdr_bad++;
    }
    if (!b->crc_ok) return;
    uint32_t tg = fc_dmr_lab_header_tg(b);
    if (tg && (b->ts==1 || b->ts==2) &&
        (b->sync==DMR_SYNC_BS || b->sync==DMR_SYNC_TS1 || b->sync==DMR_SYNC_TS2))
        tg |= (uint32_t)b->ts << FC_DMR_TS_SHIFT;
    taskENTER_CRITICAL();
    if (fc_dmr_accept) {
        /* F58: follow the latest call (TG/ID changes are shown while listening). */
        if (tg) fc_dmr_lab_tg_rx=tg;
        fc_dmr_seen=true;
        /* Voice burst A carries no CC. Never present its modem CC as received. */
        if ((unsigned)b->cc<=15u && !(b->kind==DMR_BURST_VOICE && b->voice_index%6u==0u)) {
            unsigned ts=0;
            if ((b->ts==1 || b->ts==2) &&
                (b->sync==DMR_SYNC_BS || b->sync==DMR_SYNC_TS1 || b->sync==DMR_SYNC_TS2))
                ts=(unsigned)b->ts;
            if (!(fc_dmr_meta_rx&0x30u))
                fc_dmr_meta_rx=(uint8_t)(0x80u | (ts<<4) | (unsigned)b->cc);
        }
    }
    taskEXIT_CRITICAL();
}
bool radio_hk6b_fc_dmr(uint32_t generation)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=13,.arg2=generation};
    return requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_dmr_manual(uint32_t hz)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=14,.arg2=hz};
    return requests != NULL && send(&req,0);
}
uint8_t radio_hk6b_fc_dmr_meta(uint32_t generation)
{
    uint8_t v=0;
    if (view_lock != NULL) {
        xSemaphoreTake(view_lock,portMAX_DELAY);
        if (generation==fc_shared_gen && (fc_dmr_shared==FC_DMR_FOUND || fc_dmr_shared==FC_DMR_SEARCH ||
            fc_dmr_shared==FC_DMR_LISTEN)) v=fc_dmr_meta_shared;
        xSemaphoreGive(view_lock);
    }
    return v;
}
uint32_t radio_hk6b_fc_dmr_lab_tg(uint32_t generation)
{
    uint32_t v=0;
    if (view_lock != NULL) {
        xSemaphoreTake(view_lock,portMAX_DELAY);
        if (generation==fc_shared_gen && (fc_dmr_shared==FC_DMR_FOUND || fc_dmr_shared==FC_DMR_SEARCH ||
            fc_dmr_shared==FC_DMR_LISTEN)) v=fc_dmr_lab_tg_shared;
        xSemaphoreGive(view_lock);
    }
    return v;
}
uint8_t radio_hk6b_fc_dmr_view(uint32_t generation)
{
    uint8_t v=FC_DMR_IDLE;
    if (view_lock != NULL) {
        xSemaphoreTake(view_lock,portMAX_DELAY);
        if (generation==fc_shared_gen) v=fc_dmr_shared;
        xSemaphoreGive(view_lock);
    }
    return v;
}
#endif

#if CONFIG_SUBTONE
static fc_ctcss_view_t css, css_shared;
static uint32_t css_due;
static uint8_t css_phase, css_good, css_bad;
static bool css_dual, css_probe;
static bool css_fast;
_Static_assert(2*sizeof(fc_ctcss_view_t)+sizeof(uint32_t)+3u+3*sizeof(bool) <= 32u, "P128 CTCSS state budget");
bool radio_hk6b_fc_ctcss(uint32_t generation)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=12,.arg2=generation};
    return requests != NULL && send(&req,0);
}
fc_ctcss_view_t radio_hk6b_fc_ctcss_view(uint32_t generation)
{
    fc_ctcss_view_t v={0};
    if (view_lock != NULL) {
        xSemaphoreTake(view_lock,portMAX_DELAY);
        if (generation==fc_shared_gen) v=css_shared;
        xSemaphoreGive(view_lock);
    }
    return v;
}
#endif
bool radio_hk6b_fc_locked(void) { return fc_rf_lock; }

bool radio_hk6b_fc_request(bool start)
{
    radio_req_t req = { .type = RREQ_HK6B_FC, .arg = start ? 1 : 0 };
    return requests != NULL && send(&req, 0);
}

bool radio_hk6b_fc_range(unsigned mode)
{
    radio_req_t req = { .type=RREQ_HK6B_FC, .arg=(int32_t)mode };
    return mode>=2 && mode<=4 && requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_copy(uint32_t generation)
{
    radio_req_t req = { .type=RREQ_HK6B_FC, .arg=5, .arg2=generation };
    return requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_next(uint32_t generation)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=6,.arg2=generation};
    return requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_custom(uint32_t lo, uint32_t hi)
{
    if (lo<136000000u || lo>480000000u || hi<lo || hi>480000000u || lo%12500u || hi%12500u) return false;
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=-(int32_t)lo,.arg2=hi};
    return requests != NULL && send(&req,0);
}
/* P129-F03: coarse step 12.5 / 6.25 / 2.5 kHz (keys 4 / 5 / 6 while sweeping) */
bool radio_hk6b_fc_step(uint32_t generation, uint32_t step_hz)
{
    int32_t a=step_hz==12500u?15:step_hz==6250u?16:step_hz==2500u?17:0;
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=a,.arg2=generation};
    return a && requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_dir(uint32_t generation, bool up)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=up?8:7,.arg2=generation};
    return requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_pause(uint32_t generation)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=9,.arg2=generation};
    return requests != NULL && send(&req,0);
}
bool radio_hk6b_fc_exit(uint32_t generation, bool keep)
{
    radio_req_t req={.type=RREQ_HK6B_FC,.arg=keep?11:10,.arg2=generation};
    return requests != NULL && send(&req,0);
}
void radio_hk6b_fc_snapshot(fc_t *f, uint32_t *gen, bool *locked)
{
    if (view_lock == NULL) { memset(f, 0, sizeof *f); *gen=0; *locked=false; return; }
    xSemaphoreTake(view_lock, portMAX_DELAY);
    *f=fc_shared; *gen=fc_shared_gen; *locked=fc_shared_locked;
    xSemaphoreGive(view_lock);
}

static bool fc_safe(bool listen)
{
    if ((sm.view.state != RS_IDLE && !(sm.view.state == RS_RX && (sm.view.bcast || listen))) || sm.view.monitor ||
        sm.ptt || sm.hotspot || sm.host_audio || sm.view.scan || sm.view.vox_on ||
        sm.view.tx_auto || sm.view.aprs_tx || sm.view.power_off || sm.power_off_req ||
        sm.view.battery == RADIO_BATT_CRITICAL || sm.retune_due || sm.retune_pending ||
        sm.reload_pending)
        return false;
#if CONFIG_DMR
    if (sm.dmr_keyed) return false;
#endif
#if CONFIG_AIR
    if (sm.air_tx || sm.air_keyed) return false;
#endif
#if CONFIG_AIR_RAW
    if (sm.air_bench || sm.bench_keyed) return false;
#endif
#if CONFIG_APRS_AFSK
    if (sm.aprs_phase != 0 || aprs_rf_pending() || aprs_rx_listening()) return false;
#endif
#if CONFIG_SATELLITE_TLE
    if (sm.satellite_session || sm.satellite_pending || sm.satellite_view.tracking) return false;
#endif
#if RADIO_SM_CW
    if (sm.cw_phase) return false;
#endif
    return true;
}

#if CONFIG_BCAST_FM && CONFIG_VFO_FM
/* Independent origin: Frequency Copy may be entered from broadcast FM. */
static radio_fc_origin_t fm_origin;
static bool fm_session;
static uint8_t fm_vfo_index;
_Static_assert(sizeof(radio_fc_origin_t) + 2u <= 32u, "FM origin RAM budget");

bool radio_hk6b_fm_session(uint32_t hz)
{
    radio_req_t req={.type=RREQ_HK6B_FM_SESSION,.arg=(int32_t)hz};
    return requests != NULL && send(&req,0);
}

static void fm_session_request(uint32_t hz)
{
    if (fc_rf_lock || fc_session || fc_ptt_inhibit || !fc_safe(true)) return;
    if (!hz) {
        if (!sm.view.vfo || !sm.view.bcast) return;
        if (fm_session) {
            if (sm.view.vfo_index==fm_vfo_index &&
                radio_sm_fc_return(&sm,&fm_origin,hal_millis())) fm_session=false;
        } else {
            /* A broadcast frequency entered manually has no captured origin. */
            radio_req_t leave={.type=RREQ_VFO,.arg=0};
            radio_sm_request(&sm,&leave,hal_millis());
        }
        return;
    }
    if (hz<87500000u || hz>107900000u || (hz-87500000u)%50000u ||
        sm.view.bcast || sm.view.state!=RS_IDLE ||
        (!sm.view.vfo && sm.view.temporary)) return;
    radio_sm_fc_capture(&sm,&fm_origin);
    fm_vfo_index=sm.view.vfo_index;
    fm_session=true;
    radio_req_t enter={.type=RREQ_VFO_SET,.arg=(int32_t)hz};
    radio_sm_request(&sm,&enter,hal_millis());
    if (!sm.view.vfo || !sm.view.bcast || sm.view.ch.rx_hz!=hz || sm.view.bcast_fault) {
        if (radio_sm_fc_return(&sm,&fm_origin,hal_millis())) fm_session=false;
    }
}

static void fm_session_check(void)
{
    /* FC has its own origin and temporarily leaves broadcast. */
    if (fm_session && !fc_session && (!sm.view.bcast || !sm.view.vfo ||
        sm.view.vfo_index!=fm_vfo_index || sm.view.zone_index!=fm_origin.zone ||
        sm.view.zone_pos!=fm_origin.pos)) fm_session=false;
}
#endif

static bool fc_comm_hz(uint32_t hz)
{
    return (hz>=136000000u && hz<=174000000u) || (hz>=400000000u && hz<=480000000u);
}
static bool fc_allowed(bool listen)
{
    if (!fc_safe(listen) || !sm.view.vfo || sm.view.ch.mode!=RADIO_MODE_FM ||
        sm.board_mode!=RADIO_MODE_FM || sm.view.am || sm.view.bcast || !fc_comm_hz(sm.view.ch.rx_hz)) return false;
#if CONFIG_DMR
    if (sm.dmr_running) return false;
#endif
    return true;
}
static bool fc_prepare(unsigned mode)
{
    if (!fc_safe(true) || fc_ptt_inhibit) return false;
    if (fc_allowed(true)) return true;
    uint32_t hz=sm.view.ch.rx_hz;
    /* P129-F05: VHF prepares on 140 MHz. 136.000 MHz is inside the air band (108-137 MHz), where the VFO receives
     * in AM and the sweep was refused whenever the radio was not already on an FM VFO (a memory channel, DMR, ...) */
    if (!fc_comm_hz(hz) || mode==3 || mode==4)
        hz=mode==3?140000000u:430000000u;
    radio_req_t set={.type=RREQ_VFO_SET,.arg=(int32_t)hz};
    radio_sm_request(&sm,&set,hal_millis());
    if (!sm.view.vfo || sm.view.ch.rx_hz!=hz || sm.view.bcast || sm.view.am) return false;
    if (sm.view.ch.mode!=RADIO_MODE_FM) {
        radio_req_t fm={.type=RREQ_MODE,.arg=RADIO_MODE_FM};
        radio_sm_request(&sm,&fm,hal_millis());
    }
    return fc_allowed(true);
}

#if CONFIG_SUBTONE && CONFIG_APRS_AFSK && CONFIG_APRS_RX && CONFIG_DMR
/* B7C3 diagnostic only: five fixed-frequency correlators, one second. */
#define CSS_PCM_N 8000u
#define CSS_PCM_BINS 5u
static const float css_pcm_coef[CSS_PCM_BINS]={1.9972315980f, 1.9938346675f, 1.9906749276f, 1.9603039596f, 1.4142135624f};
typedef struct {
    float q1[CSS_PCM_BINS], q2[CSS_PCM_BINS], energy;
    int64_t sum;
    uint64_t squares;
    int16_t lo, hi;
    float lp60, lp300, lp3000, low_energy, voice_energy;
    uint32_t n;
} css_pcm_measure_t;
static void css_pcm_feed(css_pcm_measure_t *m, int16_t sample)
{
    float x=(float)sample/32768.0f;
    m->energy+=x*x;
    if (!m->n) { m->lo=m->hi=sample; m->lp60=m->lp300=m->lp3000=x; }
    if (sample<m->lo) m->lo=sample;
    if (sample>m->hi) m->hi=sample;
    m->sum+=sample;
    m->squares+=(uint64_t)((int32_t)sample*(int32_t)sample);
    m->lp60+=0.046030f*(x-m->lp60);
    m->lp300+=0.209919f*(x-m->lp300);
    m->lp3000+=0.905220f*(x-m->lp3000);
    float low=m->lp300-m->lp60, voice=m->lp3000-m->lp300;
    m->low_energy+=low*low;
    m->voice_energy+=voice*voice;
    for (unsigned i=0;i<CSS_PCM_BINS;i++) {
        float q=x+css_pcm_coef[i]*m->q1[i]-m->q2[i];
        m->q2[i]=m->q1[i]; m->q1[i]=q;
    }
    m->n++;
}
static unsigned css_pcm_permille(const css_pcm_measure_t *m,unsigned i)
{
    if (!m->n || m->energy<=0.0f) return 0;
    float a=m->q1[i], b=m->q2[i];
    float v=2000.0f*(a*a+b*b-css_pcm_coef[i]*a*b)/((float)m->n*m->energy);
    if (!(v>0.0f)) return 0;
    return v>=1000.0f ? 1000u : (unsigned)(v+0.5f);
}
static uint32_t css_pcm_ac_ms(const css_pcm_measure_t *m)
{
    if (!m->n) return 0;
    uint64_t n=m->n;
    return (uint32_t)((n*m->squares-(uint64_t)(m->sum*m->sum))/(n*n));
}
static uint32_t css_pcm_band_ms(float e,uint32_t n)
{
    return n ? (uint32_t)(e/(float)n*1073741824.0f) : 0;
}
static css_pcm_measure_t css_pcm_m;
static bool css_pcm_active, css_pcm_attempted;
static uint32_t css_pcm_start_ms, css_pcm_drop0, css_pcm_half0;
static size_t css_pcm_heap0;
static unsigned css_pcm_skip;
static void css_pcm_stop(void)
{
    if (css_pcm_active) {
        board.afsk->rx_stop();
        css_pcm_active=false;
    }
}
static bool css_pcm_begin(uint32_t now)
{
    css_pcm_attempted=true;
    if (board.afsk==NULL || board.afsk->rx_start==NULL || board.afsk->rx_read==NULL ||
        board.afsk->rx_stop==NULL || board.afsk->rx_rate_hz!=8000u) return false;
    css_pcm_heap0=xPortGetFreeHeapSize();
    hrc_fm_rx_stats(&css_pcm_half0,&css_pcm_drop0);
    if (!board.afsk->rx_start()) { dlog("B7C3 PCM start failed heap=%u",(unsigned)css_pcm_heap0); return false; }
    css_pcm_active=true;
    css_pcm_start_ms=now;
    css_pcm_skip=256u;
    memset(&css_pcm_m,0,sizeof css_pcm_m);
    dlog("B7C3 PCM start heap=%u/%u",(unsigned)css_pcm_heap0,(unsigned)xPortGetFreeHeapSize());
    return true;
}
static void css_pcm_report(void)
{
    uint32_t h,d;
    hrc_fm_rx_stats(&h,&d);
    css_pcm_stop();
    dlog("B7C3 PCM n=%u halves=%u drops=%u heap=%u",(unsigned)css_pcm_m.n,(unsigned)(h-css_pcm_half0),(unsigned)(d-css_pcm_drop0),(unsigned)xPortGetFreeHeapSize());
    dlog("B7C3 PCM permille 67=%u 100=%u 123=%u 254.1=%u 1000=%u",css_pcm_permille(&css_pcm_m,0),css_pcm_permille(&css_pcm_m,1),css_pcm_permille(&css_pcm_m,2),css_pcm_permille(&css_pcm_m,3),css_pcm_permille(&css_pcm_m,4));
    if (css_pcm_m.n) {
        dlog("B7C9 PCM level min=%d max=%d dc=%d ac_ms=%u",(int)css_pcm_m.lo,(int)css_pcm_m.hi,(int)(css_pcm_m.sum/(int64_t)css_pcm_m.n),(unsigned)css_pcm_ac_ms(&css_pcm_m));
        dlog("B7C9 PCM bands low_ms=%u voice_ms=%u",(unsigned)css_pcm_band_ms(css_pcm_m.low_energy,css_pcm_m.n),(unsigned)css_pcm_band_ms(css_pcm_m.voice_energy,css_pcm_m.n));
    }
}
/* Bounded work per service; all capture exits release the existing APRS ring. */
static bool css_pcm_service(uint32_t now)
{
    int16_t buf[32];
    for (unsigned k=0;k<16u && css_pcm_m.n<CSS_PCM_N;k++) {
        uint16_t n=board.afsk->rx_read(buf,32u);
        if (!n) break;
        for (unsigned j=0;j<n && css_pcm_m.n<CSS_PCM_N;j++) {
            if (css_pcm_skip) css_pcm_skip--;
            else css_pcm_feed(&css_pcm_m,buf[j]);
        }
    }
    if (css_pcm_m.n>=CSS_PCM_N || now-css_pcm_start_ms>=1800u) {
        css_pcm_report();
        return false;
    }
    return true;
}
#endif

#if CONFIG_DMR
/* The conventional state machine owns the return to the original DMR memory. */
static bool fc_dmr_lab_return(void)
{
    if (!fc_dmr_lab_origin) return true;
    bool ok=radio_sm_fc_return(&sm,&fc_origin,hal_millis());
    ok=ok && !sm.view.vfo && sm.view.ch.rx_hz==fc_dmr_lab_hz &&
        sm.view.ch.mode==RADIO_MODE_DMR && sm.board_mode==RADIO_MODE_DMR &&
        sm.dmr_running;
    dlog("F33 lab return=%u",(unsigned)ok);
    if (!ok) {
        fc.state=FC_ERROR; fc.best_hz=0;
        fc_dmr_state=FC_DMR_REJECT;
        fc_restore_fault=true; fc_rf_lock=true;
        return false;
    }
    fc_dmr_lab_origin=false;
    return true;
}
#endif
static void fc_restore(void)
{
    if (!fc_rf_lock || fc_restore_fault) return;
    fc_diag_flush();
#if CONFIG_DMR
    if (fc_dmr_mode) {
        taskENTER_CRITICAL();
        fc_dmr_accept=false;
        taskEXIT_CRITICAL();
        board.dmr->stop();
        board.radio->set_mode(RADIO_MODE_FM);
        fc_dmr_mode=false;
        fc_dmr_continuous=false;
        if (fc_dmr_state==FC_DMR_SEARCH) fc_dmr_state=FC_DMR_IDLE;
    }
#endif
#if CONFIG_SUBTONE && CONFIG_APRS_AFSK && CONFIG_APRS_RX && CONFIG_DMR
    css_pcm_stop();
#endif
#if CONFIG_SUBTONE
    if ((css.state==FC_CTCSS_SCAN || css.state==FC_CTCSS_WAIT)) css.state=FC_CTCSS_CANCEL;
#endif
#if CONFIG_DMR
    if (fc_dmr_lab_origin) {
        if (!fc_dmr_lab_return()) return;
        fc_rf_lock=false;
        return;
    }
#endif
    if (!board.radio->rx(sm.view.ch.rx_hz, (radio_bw_t)sm.view.ch.bw, &sm.view.ch.rx_tone)) {
        fc.state=FC_ERROR; fc.best_hz=0; fc_restore_fault=true;
#if CONFIG_DMR
        fc_dmr_state=FC_DMR_REJECT;
#endif
#if CONFIG_SUBTONE
        css=(fc_ctcss_view_t){.state=FC_CTCSS_REJECT};
#endif
        return;
    }
    board.radio->audio(sm.audio_out > 0);
#if CONFIG_BATTERY_SAVE
    sm.save_on=sm.save_asleep=false;
    sm.view.rx_sleeping=false;
#endif
    sm.activity_ms=hal_millis();
    fc_rf_lock=false;
}

#if CONFIG_DMR
static void fc_dmr_probe(uint32_t hz)
{
    static const subtone_t none={TONE_NONE,0};
    /* F55: RX only on any frequency; CC follows RX. Passive layer-2 timing (proven in LAB) receives
     * direct and repeater bursts alike; the repeater flag only changes TX slot following. */
    static const dmr_config_t lab_cfg={.own_id=0,.cc=-1,.access=DMR_ACCESS_POLITE_ALL,.repeater=false};
    fc_dmr_state=FC_DMR_REJECT;
    if (!fc_allowed(true) || fc_ptt_inhibit || !fc_comm_hz(hz) ||
        !board.dmr || !board.dmr->start || !board.dmr->stop || !board.radio->set_mode) {
        dlog("F29 reject allowed=%u safe=%u ptt=%u band=%u",
             (unsigned)fc_allowed(true), (unsigned)fc_safe(true),
             (unsigned)fc_ptt_inhibit, (unsigned)fc_comm_hz(hz));
        dlog("F29 vfo=%u mode=%u board=%u dmr=%u",
             (unsigned)sm.view.vfo, (unsigned)sm.view.ch.mode,
             (unsigned)sm.board_mode, (unsigned)sm.dmr_running);
        dlog("F29 state=%u monitor=%u retune=%u reload=%u",
             (unsigned)sm.view.state, (unsigned)sm.view.monitor,
             (unsigned)(sm.retune_due || sm.retune_pending), (unsigned)sm.reload_pending);
        return;
    }
    fc_rf_lock=true;
    fc_restore_fault=false;
    board.radio->audio(false);
    fc_dmr_mode=true;
    board.radio->set_mode(RADIO_MODE_DMR);
    if (!board.radio->rx(hz,RADIO_BW_12K5,&none)) {
        dlog("F29 reject rx"); fc_restore(); return;
    }
    taskENTER_CRITICAL();
    fc_dmr_seen=false; fc_dmr_meta_rx=0; fc_dmr_lab_tg_rx=0; fc_dmr_accept=true;
    fc_dmr_lc_n=0; fc_dmr_lc_fid=0; fc_dmr_lc_flco=0;
    fc_dmr_hdr_ok=0; fc_dmr_hdr_bad=0; fc_dmr_tg_logged=0;
    taskEXIT_CRITICAL();
    fc_dmr_hz=hz; fc_dmr_cc_ms=0;
    /* F59: the proven passive RX configuration for every origin (VFO FM included). */
    if (!board.dmr->start(&lab_cfg,fc_dmr_event,NULL)) {
        dlog("F29 reject start"); fc_restore(); return;
    }
    dlog("F29 search started");
    fc_dmr_state=FC_DMR_SEARCH;
    fc_started_ms=hal_millis();
}
static void fc_dmr_start(uint32_t generation)
{
    if (generation!=fc_gen || fc_rf_lock || fc.state!=FC_FOUND) return;
    fc_dmr_state=FC_DMR_REJECT;
    if (!fc_session || !fc_auto_listen || !fc.best_hz || sm.view.ch.rx_hz!=fc.best_hz) return;
    fc_dmr_probe(fc.best_hz);
    /* F59: key 2 on a found frequency opens the continuous DMR FIND (BACK ends it). */
    fc_dmr_continuous=fc_dmr_mode && fc_dmr_state==FC_DMR_SEARCH;
}
static void fc_dmr_manual_start(uint32_t hz)
{
    dlog("F29 manual lock=%u session=%u", (unsigned)fc_rf_lock, (unsigned)fc_session);
    /* HK6B P133: a Frequency Copy session already open (a sweep done first) no longer stops DMR FIND: its origin is
     * captured and BACK still returns there. Only a sweep running or a found DMR call being played waits */
    if (fc_rf_lock || fc_dmr_listening) return;
    ++fc_gen;
    memset(&fc,0,sizeof fc);
    fc_auto_listen=false;
    fc_dmr_state=FC_DMR_REJECT;
    fc_dmr_meta_rx=0;
    fc_dmr_lab_tg_rx=0;
    /* F33/F54/F55: permit transition from any clear DMR memory; the probe frequency entered
     * in DMR FIND may differ from the memory. All other origins retain the original F29
     * eligibility checks.
     * F56: the memory may be receiving (RS_RX) or have the hear all latch; MONITOR held,
     * TX, scan and the rest are still refused by fc_safe. */
    if (!sm.view.vfo && sm.view.ch.mode==RADIO_MODE_DMR) {
        dlog("F56 origin hz=%u ch=%u",(unsigned)hz,(unsigned)sm.view.ch.rx_hz);
        dlog("F56 priv=%u kill=%u hear=%u run=%u state=%u safe=%u ptt=%u",
             (unsigned)sm.view.dmr.privacy,(unsigned)sm.view.dmr.killed,
             (unsigned)sm.view.dmr.hear_all,(unsigned)sm.dmr_running,(unsigned)sm.view.state,
             (unsigned)fc_safe(true),(unsigned)fc_ptt_inhibit);
    }
    if (!sm.view.vfo && sm.view.ch.mode==RADIO_MODE_DMR &&
        fc_comm_hz(hz) && sm.view.ch.rx_hz!=0u &&
        !sm.view.dmr.privacy && !sm.view.dmr.killed &&
        sm.dmr_running && (sm.view.state==RS_IDLE || sm.view.state==RS_RX) &&
        fc_safe(true) && !fc_ptt_inhibit) {
        radio_sm_fc_capture(&sm,&fc_origin);
        fc_dmr_lab_hz=sm.view.ch.rx_hz;
        fc_dmr_lab_origin=true;
        fc_restore_fault=false;
        if (!fc_prepare(2)) {
            dlog("F33 lab prepare failed");
            (void)fc_dmr_lab_return();
            return;
        }
        dlog("F33 lab prepared");
    } else if (!fc_allowed(true) && fc_comm_hz(hz) && fc_safe(true) && !fc_ptt_inhibit &&
               !(sm.view.ch.mode==RADIO_MODE_DMR && sm.view.dmr.killed)) {
        /* HK6B P133: every other origin (an FM, NXDN or P25 memory, a DMR or NXDN VFO, a DMR memory with a privacy
         * key) answered DMR UNAVAILABLE: the probe runs on an FM VFO only. As the sweeps do, Frequency Copy's own
         * session takes the radio to an FM VFO first (fc_prepare) and BACK puts the origin back
         * (radio_sm_fc_return, request 10) */
        if (!fc_session) { radio_sm_fc_capture(&sm,&fc_origin); fc_session=true; }
        bool prep=fc_prepare(2);
        dlog("P133 find from vfo=%u mode=%u prep=%u",(unsigned)fc_origin.vfo,(unsigned)fc_origin.mode,(unsigned)prep);
    }
    fc_dmr_probe(hz);
    /* F58: manual DMR FIND keeps listening until BACK. */
    fc_dmr_continuous=fc_dmr_mode && fc_dmr_state==FC_DMR_SEARCH;
    /* A rejected probe may have returned before taking RF ownership. */
    if (fc_dmr_lab_origin && !fc_rf_lock) (void)fc_dmr_lab_return();
}
/* P129-F04: the identified channel on the VFO, in DMR, with its color code, slot and hear all latched: the normal
 * call stack plays it (encrypted calls are not played). The origin (channel or VFO) comes back on exit as before;
 * the VFO color code, which the origin record does not hold, is put back here. */
static void fc_dmr_listen_start(uint8_t meta, uint32_t tg)
{
    const uint8_t cc=(uint8_t)(meta&15u);
    uint8_t ts=(uint8_t)((meta>>4)&3u);
    const uint8_t lts=(uint8_t)((tg>>FC_DMR_TS_SHIFT)&3u);
    if (lts==1u || lts==2u) ts=lts;
    if (ts!=2u) ts=1u;      /* simplex (MS sync) carries no slot: TS1 */
    const uint32_t hz=fc_dmr_hz;
    fc_dmr_continuous=false;
    fc_restore();           /* stops the passive monitor; a DMR memory origin is back on its channel */
    if (fc_rf_lock || fc_restore_fault) return;
    if (!fc_session) { radio_sm_fc_capture(&sm,&fc_origin); fc_session=true; }
    fc_dmr_origin_cc=sm.vfo_ch.color_code;
    const uint32_t now=hal_millis();
    radio_req_t r;
    if (!sm.view.vfo || sm.view.ch.rx_hz!=hz) { r=(radio_req_t){.type=RREQ_VFO_SET,.arg=(int32_t)hz}; radio_sm_request(&sm,&r,now); }
    r=(radio_req_t){.type=RREQ_VFO_TX,.arg=0}; radio_sm_request(&sm,&r,now);
    r=(radio_req_t){.type=RREQ_MODE,.arg=RADIO_MODE_DMR}; radio_sm_request(&sm,&r,now);
    r=(radio_req_t){.type=RREQ_DMR_CC,.arg=cc}; radio_sm_request(&sm,&r,now);
    r=(radio_req_t){.type=RREQ_DMR_TS,.arg=ts}; radio_sm_request(&sm,&r,now);
    r=(radio_req_t){.type=RREQ_DMR_HEAR_ALL,.arg=1}; radio_sm_request(&sm,&r,now);
    const bool ok=sm.view.vfo && sm.view.ch.rx_hz==hz && sm.view.ch.mode==RADIO_MODE_DMR &&
                  sm.view.ch.color_code==cc && sm.view.ch.timeslot==ts;
    dlog("F04 listen hz=%u cc=%u ts=%u ok=%u",(unsigned)hz,(unsigned)cc,(unsigned)ts,(unsigned)ok);
    fc_dmr_listening=true;  /* also on failure: the exit puts the VFO back */
    fc_dmr_heard_ms=dmr_call_view()->last_heard_ms;
    fc_dmr_state=ok?FC_DMR_LISTEN:FC_DMR_REJECT;
}
/* fm: back to FM on the found frequency (BACK to the Frequency Copy result); else the origin return follows */
static void fc_dmr_unlisten(bool fm)
{
    if (!fc_dmr_listening) return;
    fc_dmr_listening=false;
    const uint32_t now=hal_millis();
    radio_req_t r={.type=RREQ_DMR_HEAR_ALL,.arg=0};
    radio_sm_request(&sm,&r,now);
    if (sm.view.vfo && sm.view.ch.mode==RADIO_MODE_DMR) {
        r=(radio_req_t){.type=RREQ_DMR_CC,.arg=fc_dmr_origin_cc}; radio_sm_request(&sm,&r,now);
    }
    if (fm) { r=(radio_req_t){.type=RREQ_MODE,.arg=RADIO_MODE_FM}; radio_sm_request(&sm,&r,now); }
    fc_dmr_state=FC_DMR_IDLE;
    dlog("F04 listen end fm=%u mode=%u",(unsigned)fm,(unsigned)sm.view.ch.mode);
}
/* While listening: the talkgroup / ID, slot and color code of the latest call heard (dmr_call), as DMR FIND shows */
static void fc_dmr_listen_service(void)
{
    if (fc_dmr_state!=FC_DMR_LISTEN) return;
    if (sm.view.ch.mode!=RADIO_MODE_DMR || !sm.view.vfo || sm.view.ch.rx_hz!=fc_dmr_hz) {
        fc_dmr_listening=false; fc_dmr_state=FC_DMR_IDLE; return;   /* changed elsewhere */
    }
    const dmr_call_view_t *cv=dmr_call_view();
    if (!cv->last_heard_ms || cv->last_heard_ms==fc_dmr_heard_ms) return;
    fc_dmr_heard_ms=cv->last_heard_ms;
    const dmr_caller_t *l=&cv->last_heard;
    const uint32_t ts=(cv->rx_ts==1u || cv->rx_ts==2u)?cv->rx_ts:0u;
    uint32_t tg=(l->dst&0x00FFFFFFu) | (ts<<FC_DMR_TS_SHIFT);
    if (!l->group) tg|=0x80000000u;
    if (l->encrypted) tg|=0x40000000u;
    taskENTER_CRITICAL();
    if (tg&0x00FFFFFFu) fc_dmr_lab_tg_rx=tg;
    if (cv->rx_cc<=15u) fc_dmr_meta_rx=(uint8_t)(0x80u | ((ts?ts:(fc_dmr_meta_rx>>4)&3u)<<4) | cv->rx_cc);
    taskEXIT_CRITICAL();
}
static void fc_dmr_service(void)
{
    bool seen;
    uint8_t meta;
    uint32_t tg;
    taskENTER_CRITICAL();
    seen=fc_dmr_seen;
    meta=fc_dmr_meta_rx;
    tg=fc_dmr_lab_tg_rx;
    taskEXIT_CRITICAL();
    if (fc_dmr_continuous) {
        /* F58: manual DMR FIND has no time limit; BACK (fc_cancel + fc_restore) ends it. */
        if (tg!=fc_dmr_tg_logged) {
            fc_dmr_tg_logged=tg;
            dlog("F58 dst=%u ts=%u flags=%u",(unsigned)(tg&0x00FFFFFFu),
                 (unsigned)((tg>>FC_DMR_TS_SHIFT)&3u),(unsigned)(tg>>30));
            dlog("F58 lc n=%u fid=%u flco=%u hdr ok=%u bad=%u",(unsigned)fc_dmr_lc_n,
                 (unsigned)fc_dmr_lc_fid,(unsigned)fc_dmr_lc_flco,
                 (unsigned)fc_dmr_hdr_ok,(unsigned)fc_dmr_hdr_bad);
        }
        /* P129-F04: CC, slot and talkgroup known: listen at once. CC alone (simplex has no slot, an encrypted
         * call may hide its talkgroup): listen after 2 s */
        if (seen && (meta&0x80u)) {
            if (!fc_dmr_cc_ms) fc_dmr_cc_ms=hal_millis()|1u;
            if (((meta&0x30u) && (tg&0x00FFFFFFu)) || hal_millis()-fc_dmr_cc_ms>=2000u) fc_dmr_listen_start(meta,tg);
        }
        return;
    }
    if (seen && (meta&0x80u) && (fc_dmr_lab_origin ? tg!=0 : (meta&0x30u)!=0)) fc_dmr_state=FC_DMR_FOUND;
    else if (hal_millis()-fc_started_ms>=15000u)
        fc_dmr_state=seen?FC_DMR_FOUND:FC_DMR_TIMEOUT;
    else return;
    dlog("F29 search ended state=%u", (unsigned)fc_dmr_state);
    dlog("F57 lc n=%u fid=%u flco=%u tg=%u",(unsigned)fc_dmr_lc_n,(unsigned)fc_dmr_lc_fid,
         (unsigned)fc_dmr_lc_flco,(unsigned)(tg&0x00FFFFFFu));
    fc_restore();
}
#endif

#if CONFIG_SUBTONE
/* P128 experimental: each candidate is reset, allowed to settle, and sampled three times.
 * RF ownership is the same as the frequency sweep; every exit goes through fc_restore. */
static void css_finish(uint8_t state)
{
    dlog("B7C22 finish state=%u idx=%u ms=%u",(unsigned)state,(unsigned)css.index,(unsigned)(hal_millis()-fc_started_ms));
    css.state=state;
    if (state!=FC_CTCSS_MATCH) css.tone=0;
    fc_restore();
    /* P129-F04: the tone found goes on the VFO (RX and TX), so the squelch opens only for that station */
    if (state==FC_CTCSS_MATCH && !fc_rf_lock && !fc_restore_fault && sm.view.vfo && sm.view.ch.rx_hz==fc.best_hz) {
        radio_req_t t={.type=RREQ_TONE,.arg=radio_tone_arg(RADIO_TONE_BOTH,(subtone_t){TONE_CTCSS,css.tone})};
        radio_sm_request(&sm,&t,hal_millis());
        dlog("F04 tone=%u set=%u",(unsigned)css.tone,(unsigned)(sm.view.ch.rx_tone.type==TONE_CTCSS));
    }
}
static void css_start(uint32_t generation)
{
    if (generation!=fc_gen || fc_rf_lock || fc.state!=FC_FOUND) return;
    css=(fc_ctcss_view_t){.state=FC_CTCSS_REJECT};
#if CONFIG_DMR
    fc_dmr_state=FC_DMR_IDLE;
#endif
    /* P129-F04: a retry measures again without the tone a previous match put on the VFO */
    if (fc_session && fc_auto_listen && sm.view.vfo && sm.view.ch.rx_hz==fc.best_hz &&
        sm.view.ch.rx_tone.type!=TONE_NONE) {
        radio_req_t t={.type=RREQ_TONE,.arg=(int32_t)((uint32_t)RADIO_TONE_BOTH<<24)};
        radio_sm_request(&sm,&t,hal_millis());
    }
    if (!fc_session || !fc_auto_listen || !fc_allowed(true) || fc_ptt_inhibit ||
        !fc.best_hz || sm.view.ch.rx_hz!=fc.best_hz ||
        sm.view.ch.rx_tone.type!=TONE_NONE) return;
    fc_rf_lock=true;
    fc_restore_fault=false;
    board.radio->audio(false);
    css.state=FC_CTCSS_WAIT;
    css_dual=false; css_probe=false; css_fast=true;
#if CONFIG_APRS_AFSK && CONFIG_APRS_RX && CONFIG_DMR
    css_pcm_attempted=true; /* B7C22: isolate hardware timing; no PCM acquisition. */
#endif
    css_phase=0; css_good=0; css_bad=0;
    fc_started_ms=hal_millis();
    if (!dm32_fc_ctcss_set(0)) { css_finish(FC_CTCSS_REJECT); return; }
    css_due=hal_millis()+25u;
}
static void css_service(void)
{
    uint32_t now=hal_millis();
    if (now-fc_started_ms>=120000u) { css_finish(FC_CTCSS_LOST); return; }
    if ((uint32_t)(now-css_due)>=0x80000000u) return;
    radio_status_t st;
    board.radio->status(&st);
    bool signal=st.rssi_dbm >= -100 && st.noise <= 63;
    if (!signal) {
#if CONFIG_APRS_AFSK && CONFIG_APRS_RX && CONFIG_DMR
        if (css_pcm_active) { css_pcm_stop(); css_pcm_attempted=false; dlog("B7C3 PCM interrupted"); }
#endif
        if (css.state!=FC_CTCSS_WAIT && !dm32_fc_ctcss_set(0)) {
            css_finish(FC_CTCSS_REJECT); return;
        }
        css.state=FC_CTCSS_WAIT;
        css_phase=0; css_good=0; css_bad=0;
        css_due=now+25u;
        return;
    }
    if (css.state==FC_CTCSS_WAIT) {
        if (++css_bad<3u) { css_due=now+25u; return; }
        css_bad=0; css.state=FC_CTCSS_SCAN;
    }
#if CONFIG_APRS_AFSK && CONFIG_APRS_RX && CONFIG_DMR
    if (!css_pcm_attempted && css_phase==0 && css.index==0) (void)css_pcm_begin(now);
    if (css_pcm_active) {
        if (css_pcm_service(now)) { css_due=now+5u; return; }
        /* The diagnostic never accepts a tone; resume the proven single detector. */
        css_due=hal_millis()+25u;
        return;
    }
#endif
    if (css_phase==0) {
        bool ok=css_fast ? dm32_fc_ctcss_update(tones_ctcss[css.index]) : css_dual ? dm32_fc_ctcss_pair(tones_ctcss[css.index], tones_ctcss[css.index+1u]) :
                           dm32_fc_ctcss_set(tones_ctcss[css.index]);
        if (!ok) { css_finish(FC_CTCSS_REJECT); return; }
        css_phase=1; css_good=0; css_due=hal_millis()+(css_fast ? 100u : 200u);
        return;
    }
    if (css_fast) {
        if (st.tone_ok) {
            dlog("B7C22 candidate=%u ms=%u",(unsigned)tones_ctcss[css.index],(unsigned)(now-fc_started_ms));
            css_fast=false; css_probe=true;
        } else if (++css.index>=TONES_CTCSS_COUNT) {
            dlog("B7C22 fallback: no candidate");
            css_fast=false; css.index=0;
        } else {
            css_phase=0; css_good=0; css_due=hal_millis()+5u;
            return;
        }
    } else if (css_dual) {
        uint8_t bits=dm32_fc_ctcss_pair_status();
        if (bits==1u || bits==2u) {
            /* Independent single-tone confirmation; if a pair is misleading,
             * the entire proven B7A scan remains available. */
            css.index+=(bits==2u);
            css_dual=false;
            css_probe=true;
        } else {
            css.index+=2u;
            if (css.index>=TONES_CTCSS_COUNT || bits==3u) {
                css_dual=false; css.index=0;
            }
        }
    } else {
        if (st.tone_ok) {
            if (++css_good>=3u) { css.tone=tones_ctcss[css.index]; css_finish(FC_CTCSS_MATCH); return; }
            css_due=hal_millis()+25u; return;
        }
        if (css_probe) { dlog("B7C22 fallback: confirm failed"); css_probe=false; css.index=0; }
        else if (++css.index>=TONES_CTCSS_COUNT) { css_finish(FC_CTCSS_EMPTY); return; }
    }
    if (!dm32_fc_ctcss_set(0)) { css_finish(FC_CTCSS_REJECT); return; }
    css_phase=0; css_good=0; css_due=hal_millis()+25u;
}
#endif

static void fc_begin(unsigned mode, uint32_t custom_lo, uint32_t custom_hi)
{
    if (fc_rf_lock || (mode==1 && fc_session)) return;
    ++fc_gen;
#if CONFIG_DMR
    fc_dmr_state=FC_DMR_IDLE;
#endif
#if CONFIG_SUBTONE
    css=(fc_ctcss_view_t){0};
#endif
    if (mode==5 && (!fc_comm_hz(custom_lo) || !fc_comm_hz(custom_hi) || custom_hi<custom_lo ||
        (custom_lo<200000000u)!=(custom_hi<200000000u) || custom_lo%12500u || custom_hi%12500u)) {
        memset(&fc,0,sizeof fc); fc.state=7; return;
    }
    if (mode!=1 && !fc_session && fc_safe(true) && !fc_ptt_inhibit) {
        radio_sm_fc_capture(&sm,&fc_origin); fc_session=true;
    }
    if (!(mode==1 ? fc_allowed(false) : fc_prepare(mode)) || fc_ptt_inhibit) {
        memset(&fc,0,sizeof fc); fc.state=7; /* rejected */
        return;
    }
    uint32_t lo=430000000u, hi=431000000u;
    fc_auto_listen=mode!=1;
    fc_origin_hz=sm.view.ch.rx_hz;
    if (mode==2) {
        uint32_t min=fc_origin_hz<200000000u?136000000u:400000000u;
        uint32_t max=fc_origin_hz<200000000u?174000000u:480000000u;
        uint32_t center=(fc_origin_hz/12500u)*12500u;
        lo=center-500000u < min ? min : center-500000u;
        hi=center+500000u > max ? max : center+500000u;
    } else if (mode==3) { lo=136000000u; hi=174000000u; }
    else if (mode==4) { lo=400000000u; hi=480000000u; }
    else if (mode==5) { lo=custom_lo; hi=custom_hi; }
    /* P129-F04: every sweep starts at 2.5 kHz; 4 / 5 / 6 change it for this search only */
    if (!fc_start(&fc,lo,hi,mode==1?12500u:2500u)) { fc.state=FC_ERROR; return; }
    fc_diag_reset();
    fc_dig_reset(&fc_dig);
    dlog("FC7 start lo=%u hi=%u mode=%u step=%u",(unsigned)lo,(unsigned)hi,mode,(unsigned)fc.step);
    fc.loop=mode!=1;
    if (mode==1) fc.phase=2; /* preserve verified DebugLink bench sweep */
    if (mode==4) fc_priority_uhf(&fc);
    /* F59: VHF stops at the first signal (refine + confirm) like CUSTOM, instead of one
     * 38 MHz pass that only reports the strongest carrier at the end. */
    if (mode==3 || mode==5) fc.priority=2;
    fc_timeout_ms=8000u; /* UI sweep: inactivity watchdog, refreshed per sample */
    fc_restore_fault=false;
    fc_started_ms=hal_millis();
    fc_rf_lock=true;
    board.radio->audio(false);
}

static void fc_next(uint32_t generation)
{
    if (fc_rf_lock || generation!=fc_gen || fc.state!=FC_FOUND) return;
    ++fc_gen;
#if CONFIG_DMR
    fc_dmr_state=FC_DMR_IDLE;
#endif
#if CONFIG_SUBTONE
    css=(fc_ctcss_view_t){0};
#endif
    if (!fc_allowed(fc_auto_listen) || fc_ptt_inhibit || sm.view.ch.rx_hz!=fc_origin_hz || !fc_continue(&fc)) {
        fc.state=7; fc.best_hz=0; return;
    }
    if (!fc_active(&fc)) return;
    fc_started_ms=hal_millis();
    fc_restore_fault=false;
    fc_rf_lock=true;
    board.radio->audio(false);
}

static void fc_dir(uint32_t generation, bool up)
{
    if (generation!=fc_gen || !fc_auto_listen || fc_restore_fault) return;
#if CONFIG_SUBTONE
    if ((css.state==FC_CTCSS_SCAN || css.state==FC_CTCSS_WAIT)) return;
    css=(fc_ctcss_view_t){0};
#endif
    if (fc_rf_lock) {
        if (fc_direction(&fc,up?1:-1)) {
            fc_started_ms=hal_millis();
            if (!fc_active(&fc)) fc_restore();
        }
    } else if (fc.state==FC_FOUND && fc_allowed(true) && !fc_ptt_inhibit && sm.view.ch.rx_hz==fc_origin_hz) {
        if (fc_direction(&fc,up?1:-1) && fc_active(&fc)) {
            fc_started_ms=hal_millis(); fc_rf_lock=true; board.radio->audio(false);
        }
    }
}
static void fc_service(void)
{
    if (!fc_rf_lock || fc_restore_fault) return;
    radio_sm_fc_battery(&sm,hal_millis());
    if (sm.view.battery == RADIO_BATT_CRITICAL || sm.view.power_off
#if CONFIG_APRS_AFSK
        || aprs_rf_pending()
#endif
       ) { fc_cancel(&fc); fc_restore(); return; }
#if CONFIG_DMR
    if (fc_dmr_mode) { fc_dmr_service(); return; }
#endif
#if CONFIG_SUBTONE
    if ((css.state==FC_CTCSS_SCAN || css.state==FC_CTCSS_WAIT)) { css_service(); return; }
#endif
    if (fc.state==FC_PAUSED) {
        if (hal_millis()-fc_started_ms >= 300000u) { fc_cancel(&fc); fc_restore(); }
        return;
    }
    if (hal_millis()-fc_started_ms >= fc_timeout_ms) {
        fc.state=FC_ERROR; fc.best_hz=0;
    }
    if (fc_ready(&fc,hal_micros())) {
        radio_status_t st;
        board.radio->status(&st);
        const uint32_t sampled_hz=fc.hz;
        int16_t rssi=st.rssi_dbm;
        uint8_t noise=st.noise;
        /* P129: past the coarse pass, wait for the peak of FC_PEAK_READS reads (one TDMA frame) */
        if (!fc_dig_read(&fc_dig,&fc,&rssi,&noise)) fc.due=hal_micros()+15000u;
        else {
            const bool dig=fc_dig_candidate(&fc_dig,rssi);
            const uint8_t phase=fc.phase;
            if (phase==0) fc_dig_floor(&fc_dig,rssi,dig || fc_analog_good(rssi,noise));
            if (fc_sample_ex(&fc,hal_micros(),rssi,noise,dig)) {
                if (fc.loop) fc_started_ms=hal_millis();
                fc_diag_sample(sampled_hz,rssi,noise);
                /* P129-F02: a digital find skips the 250 Hz pass and confirms on the 12.5 kHz raster */
                if (phase==1) (void)fc_skip_fine(&fc);
            }
        }
    }
    if (fc.state==FC_TUNE) {
        static const subtone_t none={TONE_NONE,0};
        bool ok=board.radio->rx(fc.hz,RADIO_BW_12K5,&none);
        fc_tuned(&fc,hal_micros(),ok);
    }
    if (!fc_active(&fc)) {
        fc_restore();
        if (!fc_rf_lock && fc_auto_listen && fc.state==FC_FOUND && fc.best_hz) {
            /* Same VFO request path as explicit copy; no automatic PTT. */
            radio_req_t copy={.type=RREQ_VFO_SET,.arg=(int32_t)fc.best_hz};
            radio_sm_request(&sm,&copy,hal_millis());
            radio_req_t tone={.type=RREQ_TONE,.arg=(int32_t)((uint32_t)RADIO_TONE_BOTH<<24)};
            radio_sm_request(&sm,&tone,hal_millis());
            radio_req_t simplex={.type=RREQ_VFO_TX,.arg=0};
            radio_sm_request(&sm,&simplex,hal_millis());
            if (sm.view.vfo && sm.view.ch.rx_hz==fc.best_hz && sm.view.ch.tx_hz==fc.best_hz &&
                sm.view.ch.rx_tone.type==TONE_NONE && sm.view.ch.tx_tone.type==TONE_NONE) {
                fc_origin_hz=fc.best_hz;
            } else { fc.state=FC_ERROR; fc.best_hz=0; }
        }
    }
}
#endif

#if CONFIG_DMR
// The DMR stack's wake (dmr_call_set_wake): the end of a transmission is acted on at once, not at the next tick up to
// RADIO_TICK_MS later, so the receiver is back for a reply 30 ms after the last burst. One in the queue at a time.
// Only the modem's event callback posts it, from one task, so the flag needs no atomics
static volatile bool wake_posted;

static void wake(void)
{
	if (!wake_posted) {
		wake_posted = true;
		radio_req_t req = { .type = RREQ_WAKE };
		if (xQueueSend(requests, &req, 0) != pdTRUE) {
			wake_posted = false;	// the queue was full: the tick comes anyway
		}
	}
}
#endif

#if CONFIG_HOTSPOT
// radio_hotspot.c's way into the queue: from the host link task, never waiting except for a request that must not be
// lost (the leave: the channel comes back with it)
static void hs_post(const radio_req_t *req, bool must)
{
	if (requests != NULL) {
		send(req, must ? pdMS_TO_TICKS(50) : 0);
	}
}
#endif

static void publish(void)
{
#if CONFIG_SATELLITE_TLE
	satellite_service_live_view_t satellite_live;
	satellite_service_live_view(satellite_service, &satellite_live);
#endif
	xSemaphoreTake(view_lock, portMAX_DELAY);
#if CONFIG_DMR_TRUNK
	radio_sm_t3_brief(&sm);
	shared_t3 = radio_t3v;
#endif
	shared_view = sm.view;
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK
	fc_shared=fc; fc_shared_gen=fc_gen; fc_shared_locked=fc_rf_lock;
#if CONFIG_SUBTONE
    css_shared=css;
#endif
#if CONFIG_DMR
    fc_dmr_shared=fc_dmr_state;
    fc_dmr_meta_shared=fc_dmr_meta_rx;
    {
        const uint8_t hok=fc_dmr_hdr_ok, hbad=fc_dmr_hdr_bad;
        const uint32_t ras=hok?1u:(hbad>=3u && fc_dmr_seen)?2u:0u;
        fc_dmr_lab_tg_shared=(fc_dmr_lab_tg_rx & ~(3u<<FC_DMR_RAS_SHIFT)) | (ras<<FC_DMR_RAS_SHIFT);
    }
#endif
#endif
#if CONFIG_SATELLITE_TLE
	shared_satellite_view.tracking = sm.satellite_view;
	shared_satellite_view.valid = sm.satellite_view.tracking && satellite_live.pass_valid;
	shared_satellite_view.visible_now = shared_satellite_view.valid && satellite_live.pass_visible_now;
	shared_satellite_view.los_known = shared_satellite_view.valid && satellite_live.pass_los_known;
	shared_satellite_view.horizon_clipped =
		shared_satellite_view.valid && satellite_live.pass_horizon_clipped;
	shared_satellite_view.aos_in_s = satellite_live.aos_in_s;
	shared_satellite_view.los_in_s = satellite_live.los_in_s;
	shared_satellite_view.maximum_elevation_tenths = satellite_live.maximum_elevation_tenths;
	shared_satellite_view.elevation_tenths = satellite_live.elevation_tenths;
#endif
	dtmf_ready = sm.view.dtmf_ready;
	radio_sm_shown_view(&sm, &shared_view);	// a roaming survey visit: the screens keep the site it left
	shared_serial = sm.serial;
	shared_settings = sm.set;
	settings_published = settings_taken;
#if CONFIG_DUAL_WATCH
	shared_vfo[sm.vfo_idx & 1u] = sm.vfo_ch;
	shared_vfo_ok[sm.vfo_idx & 1u] = sm.vfo_seeded;
	shared_vfo[!sm.vfo_idx] = sm.vfo_other.ch;
	shared_vfo_ok[!sm.vfo_idx] = sm.vfo_other.seeded;
#endif
#if CONFIG_SCAN
	shared_dual_on = sm.scan.kind == SCAN_DUAL;
	shared_dual[0] = sm.dual[0];
	shared_dual[1] = sm.dual[1];
	shared_dual_sel = sm.dual_sel;
	shared_dual_at = sm.dual_at;
#endif
	xSemaphoreGive(view_lock);
	power_off_wanted = sm.view.power_off;
	if (sm.power_off_req) {
		power_off_busy = sm.power_off_busy;
	}
#if CONFIG_HOTSPOT
	radio_hs_publish(&sm);
#endif
#if CONFIG_AIR_RAW
	bench_held = sm.air_bench;
	bench_keyed = sm.bench_keyed;
	bench_ack = sm.bench_seq;
#endif
}
static void apply_pending_settings(void)
{
	radio_settings_t set;
	xSemaphoreTake(view_lock, portMAX_DELAY);
	set = pending_settings;
	settings_taken = settings_sent;
	xSemaphoreGive(view_lock);
	radio_sm_set_settings(&sm, &set, hal_millis());
}


#if CONFIG_SATELLITE_TLE
static satellite_service_channel_t satellite_channel(void)
{
	return (satellite_service_channel_t){
		.vfo = sm.view.vfo,
		.vfo_index = sm.view.vfo_index,
		.zone_index = sm.view.zone_index,
		.zone_pos = sm.view.zone_pos,
		.channel_number = sm.view.channel_number,
		.hotspot = sm.view.hotspot,
		.scan = sm.view.scan,
	};
}

static void satellite_apply_update(const satellite_service_update_t *update, uint32_t now_ms)
{
	radio_sm_satellite_update(&sm, update->tracking, update->record_index, update->status,
				  update->nominal_rx_hz, update->nominal_tx_hz, update->tx_tone_tenths,
				  update->override_active, update->targets.rx_hz, update->targets.tx_hz,
				  update->targets.rx_offset_hz, update->targets.tx_offset_hz, now_ms);
}

static void satellite_request(bool enabled, uint8_t record_index, uint32_t now_ms)
{
	satellite_service_update_t update;
	satellite_service_channel_t channel = satellite_channel();
	satellite_service_tracking_request(satellite_service, enabled, record_index, now_ms, &channel, &update);
	satellite_apply_update(&update, now_ms);
}

static void satellite_scan_request(bool enabled, uint32_t now_ms)
{
	satellite_service_update_t update;
	bool changed = satellite_service_scan_request(satellite_service, enabled, now_ms, &update);
	if (changed)
		satellite_apply_update(&update, now_ms);
}

static void satellite_run(uint32_t now_ms)
{
	satellite_service_channel_t channel = satellite_channel();
	satellite_service_update_t update;
	satellite_service_scan_step(satellite_service, now_ms);
	bool changed = satellite_service_tick(satellite_service, now_ms, &channel, &update);
	if (changed)
		satellite_apply_update(&update, now_ms);
}
#endif


static void radio_task(void *arg)
{
	(void)arg;
#if CONFIG_SATELLITE_TLE
	satellite_service_init(satellite_service);
#endif
	TickType_t period = pdMS_TO_TICKS(RADIO_POLL_MS);
	TickType_t tick_period = pdMS_TO_TICKS(RADIO_TICK_MS);
	TickType_t next_poll = xTaskGetTickCount() + period;
	TickType_t next_tick = xTaskGetTickCount() + tick_period;

	for (;;) {
		TickType_t due = (int32_t)(next_tick - next_poll) < 0 ? next_tick : next_poll;
		int32_t left = (int32_t)(due - xTaskGetTickCount());
		radio_req_t req;
		bool woken = false;
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK
		if (fc_rf_lock) { TickType_t w=pdMS_TO_TICKS(5); left=w ? (int32_t)w : 1; }
#endif
		if (xQueueReceive(requests, &req, left > 0 ? (TickType_t)left : 0) == pdTRUE) {
			do {
				req_handled++;
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK
#if CONFIG_BCAST_FM && CONFIG_VFO_FM
                fm_session_check();
                if (req.type == RREQ_HK6B_FM_SESSION) {
                    fm_session_request((uint32_t)req.arg);
                    continue;
                }
#endif
#if CONFIG_DMR
                if (fc_dmr_mode && req.type!=RREQ_HK6B_FC && req.type!=RREQ_WAKE && req.type!=RREQ_POWER_OFF) {
                    /* No regular requests (including PTT/data TX) enter the stack while probing. */
                    if (req.type==RREQ_PTT) {
                        fc_ptt_inhibit=req.arg!=0;
                        fc_cancel(&fc); fc_restore();
                    }
                    continue;
                }
#endif
                if (req.type == RREQ_HK6B_FC) {
#if CONFIG_DMR
                    if (fc_dmr_mode && req.arg!=0 && req.arg!=10) continue;
                    if (req.arg==13) { fc_dmr_start(req.arg2); continue; }
                    if (req.arg==14) { fc_dmr_manual_start(req.arg2); continue; }
#endif
#if CONFIG_SUBTONE
                    if (req.arg==12) { css_start(req.arg2); continue; }
                    if ((css.state==FC_CTCSS_SCAN || css.state==FC_CTCSS_WAIT) && req.arg!=0 && req.arg!=10) continue;
#endif
                    if (req.arg==5) {
                        if (!fc_rf_lock && fc.state==FC_FOUND && req.arg2==fc_gen &&
                            fc.best_hz && fc_allowed(false) && !fc_ptt_inhibit && sm.view.ch.rx_hz==fc_origin_hz) {
                            radio_req_t copy={.type=RREQ_VFO_SET,.arg=(int32_t)fc.best_hz};
                            radio_sm_request(&sm,&copy,hal_millis());
                            if (sm.view.ch.rx_hz==fc.best_hz) {
                                radio_req_t simplex={.type=RREQ_VFO_TX,.arg=0};
                                radio_sm_request(&sm,&simplex,hal_millis());
                                if (sm.view.ch.tx_hz==fc.best_hz) fc.state=FC_IDLE;
                            }
                            if (fc.state!=FC_IDLE) { fc.state=7; fc.best_hz=0; }
                        } else if (!fc_rf_lock && req.arg2==fc_gen) { fc.state=7; fc.best_hz=0; }
                    } else if (req.arg==6) fc_next(req.arg2);
                    else if (req.arg==7 || req.arg==8) fc_dir(req.arg2,req.arg==8);
                    else if (req.arg==9 && fc_rf_lock && !fc_restore_fault && fc_auto_listen && req.arg2==fc_gen) {
                        if (fc_pause_toggle(&fc)) fc_started_ms=hal_millis();
                    }
                    else if ((req.arg==10 || req.arg==11) && req.arg2==fc_gen) {
                        if (fc_rf_lock) { fc_cancel(&fc); fc_restore(); }
#if CONFIG_DMR
                        /* P129-F04: 10 returns to the origin (hear all off, VFO color code back); 11 keeps the VFO as is */
                        if (fc_dmr_listening) {
                            if (req.arg==11) { fc_dmr_listening=false; fc_dmr_state=FC_DMR_IDLE; }
                            else fc_dmr_unlisten(false);
                        }
#endif
                        if (!fc_rf_lock && !fc_restore_fault) {
                            bool ok=true;
                            if (fc_session && req.arg==10) ok=!fc_ptt_inhibit && radio_sm_fc_return(&sm,&fc_origin,hal_millis());
                            fc_session=false; fc.state=ok?FC_IDLE:FC_ERROR; fc.best_hz=0; ++fc_gen;
#if CONFIG_SUBTONE
                            css=(fc_ctcss_view_t){0};
#endif
                        }
                    }
                    else if (req.arg>=15 && req.arg<=17) {
                        const uint32_t step=req.arg==15?12500u:req.arg==16?6250u:2500u;
                        if (fc_rf_lock && req.arg2==fc_gen && fc_set_coarse(&fc,step)) {
                            fc_started_ms=hal_millis(); dlog("P129 step=%u",(unsigned)step);
                        }
                    }
                    else if (req.arg<0) fc_begin(5,(uint32_t)(-(int64_t)req.arg),req.arg2);
                    else if (req.arg>=1 && req.arg<=4) fc_begin((unsigned)req.arg,0,0);
                    else if (req.arg==0 && fc_rf_lock) { fc_cancel(&fc); fc_restore(); }
#if CONFIG_DMR
                    else if (req.arg==0 && fc_dmr_listening) fc_dmr_unlisten(true);
#endif
                    continue;
                }
                if (req.type == RREQ_PTT && fc_ptt_inhibit) {
                    if (!req.arg) fc_ptt_inhibit=false;
                    continue;
                }
                /* UI posts a key beep BEFORE the actual direction/pause request.
                 * Do not let that non-RF notification cancel the sweep. */
#if CONFIG_BEEP
                if (fc_rf_lock && req.type==RREQ_BEEP && req.arg==BEEP_KEY) continue;
#endif
                if (fc_rf_lock && req.type != RREQ_WAKE) {
                    fc_cancel(&fc); fc_restore();
                    if (req.type == RREQ_PTT) { fc_ptt_inhibit=req.arg != 0; continue; }
                    if (fc_rf_lock) { req_dropped++; continue; }
                }
#endif
				if (req.type == RREQ_WAKE) {
#if CONFIG_DMR
					wake_posted = false;
#endif
					woken = true;
#if CONFIG_P25
				} else if (req.type == RREQ_P25_SET) {
					radio_p25_settings_t p;
					xSemaphoreTake(view_lock, portMAX_DELAY);
					p = pending_p25;
					xSemaphoreGive(view_lock);
					radio_p25_set_settings(&p);
					radio_sm_request(&sm, &req, hal_millis());
#endif
#if CONFIG_NXDN
				} else if (req.type == RREQ_NXDN_SET) {
					radio_nxdn_settings_t n;
					xSemaphoreTake(view_lock, portMAX_DELAY);
					n = pending_nxdn;
					xSemaphoreGive(view_lock);
					radio_nxdn_set_settings(&n);
					radio_sm_request(&sm, &req, hal_millis());
#endif
				} else if (req.type == RREQ_SETTINGS) {
					apply_pending_settings();
				}
#if CONFIG_SATELLITE_TLE
				else if (req.type == RREQ_SATELLITE_TRACK) {
					satellite_request(req.arg != 0, (uint8_t)req.arg2, hal_millis());
				}
				else if (req.type == RREQ_SATELLITE_SCAN) {
					satellite_scan_request(req.arg != 0, hal_millis());
				}
#endif
				else {
					radio_sm_request(&sm, &req, hal_millis());
				}
			} while (xQueueReceive(requests, &req, 0) == pdTRUE);
		}
		#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK
        if (fc_rf_lock) {
            fc_service();
            publish();
            next_tick=xTaskGetTickCount()+tick_period;
            next_poll=xTaskGetTickCount()+period;
            continue;
        }
#if CONFIG_DMR
        if (fc_dmr_listening) fc_dmr_listen_service();
#endif
#endif
		TickType_t now = xTaskGetTickCount();
		if (woken || (int32_t)(now - next_tick) >= 0) {
			radio_sm_tick(&sm, hal_millis());
			next_tick += tick_period;
			if (woken || (int32_t)(now - next_tick) >= 0) {
				next_tick = now + tick_period;	// a wake's tick counts as the next one
			}
		}
		#if CONFIG_SATELLITE_TLE
		satellite_run(hal_millis());
		#endif
		if ((int32_t)(now - next_poll) >= 0) {
			radio_sm_poll(&sm, hal_millis());
#if CONFIG_HOTSPOT
			radio_hs_watch(&sm, hal_millis());
#endif
			next_poll += period;
			if ((int32_t)(now - next_poll) >= 0) {	// fell behind: don't try to catch up
				next_poll = now + period;
			}
		}
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_DEBUGLINK && CONFIG_BCAST_FM && CONFIG_VFO_FM
        fm_session_check();
#endif
		publish();
	}
}

#if CONFIG_DMR_DATA_CORE
// The data service's API (dmr_data_api.h) is called from the UI and debug link tasks: its copies are short (an inbox
// message), so the scheduler is held rather than a mutex taken (no priority games with the radio task)
static void data_lock(void) { vTaskSuspendAll(); }
static void data_unlock(void) { (void)xTaskResumeAll(); }
#endif

#if CONFIG_POSITION
// The position service's and the APRS engine's any-task calls (position.h, aprs.h): short copies, the same way
static void copy_lock(void) { vTaskSuspendAll(); }
static void copy_unlock(void) { (void)xTaskResumeAll(); }
#endif

#if CONFIG_SATELLITE_TLE
static void satellite_set_locked(bool locked)
{
	if (locked)
		xSemaphoreTake(satellite_lock, portMAX_DELAY);
	else
		xSemaphoreGive(satellite_lock);
}
#endif

void radio_core_start(void)
{
#if CONFIG_APRS
	aprs_set_lock(copy_lock, copy_unlock);
#endif
#if CONFIG_POSITION
	position_set_lock(copy_lock, copy_unlock);
#endif
#if CONFIG_DMR_DATA_CORE
	dmrDataServiceSetLock(data_lock, data_unlock);
#endif
#if CONFIG_DMR_EMERGENCY
	dmr_emergency_set_lock(data_lock, data_unlock);	// the same short copies
#endif
	view_lock = xSemaphoreCreateMutex();
	requests = xQueueCreate(RADIO_QUEUE_LEN, sizeof(radio_req_t));
	configASSERT(view_lock != NULL && requests != NULL);
#if CONFIG_SATELLITE_TLE
	satellite_lock = xSemaphoreCreateMutex();
	configASSERT(satellite_lock != NULL);
	satellite_service_set_lock(satellite_set_locked);
#endif
#if CONFIG_ZONE_WRITE
	// A zone add or delete a power cut interrupted: the saved zone indexes match the zones before the radio core reads
	// them. Here, not in radio_sm_init: its frame isn't live under the settings save down to the flash driver
	zone_edit_settle();
#endif
	radio_sm_init(&sm, hal_millis());
#if CONFIG_DMR
	dmr_call_set_wake(wake);
#endif
#if CONFIG_DMR_TRUNK
	radio_sm_t3_brief(&sm);
	shared_t3 = radio_t3v;
#endif
	shared_view = sm.view;
	shared_serial = sm.serial;
	shared_settings = sm.set;
#if CONFIG_HOTSPOT
	radio_hs_init(hs_post);
#endif
	xTaskCreate(radio_task, "radio", RADIO_TASK_STACK, NULL, RADIO_TASK_PRIORITY, NULL);
#if CONFIG_AIR_RAW
	debuglink_air_set_core(&bench_core);
#endif
#if CONFIG_HOTSPOT
	hotspot_set_radio(&radio_hs_ops);
#endif
}

void radio_get_view(radio_view_t *v)
{
	if (view_lock == NULL) {
		memset(v, 0, sizeof(*v));
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	*v = shared_view;
	xSemaphoreGive(view_lock);
}

void radio_get_channel_profile(channel_t *ch)
{
	if (ch == NULL)
		return;
	if (view_lock == NULL) {
		memset(ch, 0, sizeof(*ch));
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	*ch = shared_view.ch;
#if CONFIG_SATELLITE_TLE
	if (shared_satellite_view.tracking.tracking) {
		if (shared_satellite_view.tracking.nominal_rx_hz != 0u)
			ch->rx_hz = shared_satellite_view.tracking.nominal_rx_hz;
		if (shared_satellite_view.tracking.nominal_tx_hz != 0u)
			ch->tx_hz = shared_satellite_view.tracking.nominal_tx_hz;
	}
#endif
	xSemaphoreGive(view_lock);
}

#if CONFIG_SATELLITE_TLE
bool radio_get_satellite_path(satellite_path_view_t *path)
{
	if (path == NULL)
		return false;
	if (satellite_lock == NULL) {
		memset(path, 0, sizeof(*path));
		return false;
	}
	xSemaphoreTake(satellite_lock, portMAX_DELAY);
	satellite_service_path_view(satellite_service, path);
	xSemaphoreGive(satellite_lock);
	return true;
}

bool radio_get_satellite_view(radio_satellite_view_t *view)
{
	if (view == NULL)
		return false;
	if (view_lock == NULL) {
		memset(view, 0, sizeof(*view));
		return false;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	*view = shared_satellite_view;
	xSemaphoreGive(view_lock);
	return true;
}

void radio_req_satellite_scan(bool enabled)
{
	if (requests == NULL)
		return;
	radio_req_t req = { .type = RREQ_SATELLITE_SCAN, .arg = enabled };
	send(&req, 0);
}

void radio_get_satellite_scan(uint8_t *status, uint8_t *completed, uint8_t *total, uint8_t *passes)
{
	if (satellite_lock == NULL) {
		if (status != NULL) *status = RADIO_SAT_SCAN_IDLE;
		if (completed != NULL) *completed = 0u;
		if (total != NULL) *total = 0u;
		if (passes != NULL) *passes = 0u;
		return;
	}
	xSemaphoreTake(satellite_lock, portMAX_DELAY);
	satellite_service_scan_state(satellite_service, status, completed, total, passes, NULL, NULL);
	xSemaphoreGive(satellite_lock);
}

bool radio_get_satellite_pass(uint8_t rank, radio_satellite_pass_t *pass)
{
	if (pass == NULL || satellite_lock == NULL)
		return false;
	xSemaphoreTake(satellite_lock, portMAX_DELAY);
	uint32_t packed;
	int64_t aos_s;
	int64_t scan_start_utc_s;
	uint32_t scan_start_ms;
	satellite_service_scan_state(satellite_service, NULL, NULL, NULL, NULL,
				    &scan_start_utc_s, &scan_start_ms);
	if (!satellite_service_scan_result(satellite_service, rank, &packed, &aos_s)) {
		xSemaphoreGive(satellite_lock);
		return false;
	}
	uint32_t now_ms = hal_millis();
	int64_t now_utc_s = scan_start_utc_s + (uint32_t)(now_ms - scan_start_ms) / 1000u;
	pass->record_index = satellite_pass_summary_index(packed);
	pass->aos_minutes = satellite_pass_eta_minutes(aos_s, now_utc_s);
	pass->maximum_elevation_deg = satellite_pass_summary_maximum_elevation(packed);
	pass->visible_now = satellite_pass_summary_visible_now(packed);
	xSemaphoreGive(satellite_lock);
	return true;
}

bool radio_get_satellite_pass_summary(uint8_t record_index, satellite_record_brief_t *summary)
{
	if (summary == NULL || satellite_lock == NULL)
		return false;
	xSemaphoreTake(satellite_lock, portMAX_DELAY);
	bool valid = satellite_service_summary(satellite_service, record_index, summary);
	xSemaphoreGive(satellite_lock);
	return valid;
}

bool radio_get_satellite_oldest_tle_epoch(uint32_t *epoch)
{
	if (epoch == NULL || satellite_lock == NULL)
		return false;
	xSemaphoreTake(satellite_lock, portMAX_DELAY);
	bool valid = satellite_service_oldest_tle_epoch(satellite_service, epoch);
	xSemaphoreGive(satellite_lock);
	return valid;
}

uint32_t radio_get_satellite_generation(void)
{
	if (satellite_lock == NULL)
		return satellite_store_generation();
	xSemaphoreTake(satellite_lock, portMAX_DELAY);
	uint32_t generation = satellite_service->store_generation;
	xSemaphoreGive(satellite_lock);
	return generation;
}
#endif

#if CONFIG_DMR_TRUNK
void radio_with_t3_view(void (*fn)(const radio_t3_view_t *x, void *ctx), void *ctx)
{
	if (view_lock == NULL) {
		fn(&shared_t3, ctx);	// all zero: the radio task hasn't started
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	fn(&shared_t3, ctx);
	xSemaphoreGive(view_lock);
}
#endif

radio_state_t radio_get_state(void)
{
	if (view_lock == NULL) {
		return RS_IDLE;		// as radio_get_view's zeroed view
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	radio_state_t st = shared_view.state;
	xSemaphoreGive(view_lock);
	return st;
}

bool radio_get_zone_pos(uint16_t *zone, uint16_t *pos, uint16_t *size)
{
	if (view_lock == NULL) {
		*zone = 0;
		*pos = 0;
		*size = 0;
		return false;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	*zone = shared_view.zone_index;
	*pos = shared_view.zone_pos;
	*size = shared_view.zone_size;
	bool ready = shared_view.state != RS_TX && !shared_view.hotspot;	// radio_sm_request's busy
	xSemaphoreGive(view_lock);
	return ready;
}

uint32_t radio_view_serial(void)
{
	return shared_serial;
}

static void post(uint8_t type, int32_t arg, TickType_t wait)
{
	if (requests == NULL) {
		return;
	}
	radio_req_t req = { .type = type, .arg = arg };
	send(&req, wait);
}

void radio_req_stats(uint32_t *handled, uint32_t *dropped)
{
	*handled = req_handled;
	*dropped = req_dropped;
}


void radio_req_channel_step(int8_t dir) { post(RREQ_CH_STEP, dir, 0); }
void radio_req_zone_pos(uint16_t pos) { post(RREQ_ZONE_POS, pos, 0); }
void radio_req_zone(uint16_t index) { post(RREQ_ZONE, index, 0); }
void radio_req_vfo(bool on) { post(RREQ_VFO, on, 0); }
void radio_req_vfo_step(int8_t dir) { post(RREQ_VFO_STEP, dir, 0); }
void radio_req_bcast_seek(bool up) { post(RREQ_HK6B_BCAST_SEEK, up ? 1 : -1, 0); }
void radio_req_vfo_copy(void) { post(RREQ_VFO_COPY, 0, 0); }
#if CONFIG_SATELLITE_TLE
bool radio_req_satellite_tracking(bool enabled, uint8_t record_index)
{
	if (requests == NULL)
		return false;
	radio_req_t req = { .type = RREQ_SATELLITE_TRACK, .arg = enabled, .arg2 = record_index };
	return send(&req, 0);
}
void radio_req_satellite_arm(void) { post(RREQ_SATELLITE_ARM, 0, 0); }
#endif

radio_vfo_copy_t radio_req_vfo_copy_checked(void)
{
	radio_vfo_copy_t r = VFO_COPY_NO_VFO;
	if (view_lock != NULL) {
		xSemaphoreTake(view_lock, portMAX_DELAY);
		r = radio_vfo_copy_check(&shared_view.ch, shared_view.vfo);
		xSemaphoreGive(view_lock);
	}
	if (r == VFO_COPY_OK) {
		radio_req_vfo_copy();
	}
	return r;
}
void radio_req_vfo_set(uint32_t hz) { post(RREQ_VFO_SET, (int32_t)hz, 0); }
void radio_req_vfo_tx(uint32_t hz) { post(RREQ_VFO_TX, (int32_t)hz, 0); }
void radio_req_vfo_step_size(uint32_t hz) { post(RREQ_VFO_STEP_SIZE, (int32_t)hz, 0); }
// PTT and monitor edges must not be lost (a lost release would keep transmitting until the time-out)
void radio_req_ptt(bool down) { post(RREQ_PTT, down, pdMS_TO_TICKS(50)); }
void radio_req_ptt_host(bool down) { post(RREQ_PTT, down ? 2 : 0, pdMS_TO_TICKS(50)); }
void radio_req_monitor(bool down) { post(RREQ_MONITOR, down, pdMS_TO_TICKS(50)); }
void radio_req_monitor_held_up(void) { post(RREQ_MONITOR, 2, pdMS_TO_TICKS(50)); }
void radio_req_power(int8_t dir) { post(RREQ_POWER, dir, 0); }
void radio_req_squelch(int8_t dir) { post(RREQ_SQUELCH, dir, 0); }
// The level must not be lost: the user looks at the bar, and the setting is already saved
void radio_req_volume(uint8_t step) { post(RREQ_VOLUME, step, pdMS_TO_TICKS(50)); }
void radio_req_volume_override(int8_t step) { post(RREQ_VOLUME_OVERRIDE, step, pdMS_TO_TICKS(50)); }
void radio_req_volume_hold(bool hold) { post(RREQ_VOLUME_HOLD, hold, pdMS_TO_TICKS(50)); }
void radio_req_clear_temporary(void) { post(RREQ_CLEAR_TEMP, 0, 0); }
void radio_req_retune(void) { post(RREQ_RETUNE, 0, pdMS_TO_TICKS(50)); }
void radio_req_reload(void) { post(RREQ_RELOAD, 0, pdMS_TO_TICKS(50)); }
void radio_req_bandwidth(radio_bw_t bw) { post(RREQ_BANDWIDTH, bw, 0); }
void radio_req_tone(uint8_t which, subtone_t tone) { post(RREQ_TONE, radio_tone_arg(which, tone), 0); }
#if CONFIG_DMR
void radio_req_reply_cancel(void) { post(RREQ_REPLY_CANCEL, 0, 0); }
void radio_req_dmr_target(uint32_t id, bool private_call)
{
	post(RREQ_DMR_TARGET, (int32_t)((id & 0xFFFFFFu) | (private_call ? 1u << 24 : 0u)), 0);
}
void radio_req_dmr_contact(uint16_t index) { post(RREQ_DMR_CONTACT, index, 0); }
void radio_req_dmr_call_back(void) { post(RREQ_DMR_CALL_BACK, 0, 0); }
void radio_req_dmr_target_clear(void) { post(RREQ_DMR_TARGET_CLEAR, 0, 0); }
void radio_req_dmr_timeslot(uint8_t ts) { post(RREQ_DMR_TS, ts, 0); }
void radio_req_dmr_color_code(uint8_t cc) { post(RREQ_DMR_CC, cc, 0); }
void radio_req_vfo_sfr(uint8_t a) { post(RREQ_VFO_SFR, a, 0); }
void radio_req_dmr_hear_all(bool on) { post(RREQ_DMR_HEAR_ALL, on, 0); }
// A lost focus change would send the next PTT to the wrong target: wait a little for room in the queue
void radio_req_dmr_focus(uint32_t id, bool private_call)
{
	post(RREQ_DMR_FOCUS, (int32_t)((id & 0xFFFFFFu) | (private_call ? 1u << 24 : 0u)), pdMS_TO_TICKS(20));
}
#if CONFIG_DMR_PRIVACY
void radio_req_dmr_privacy(uint8_t type, uint16_t key) { post(RREQ_DMR_PRIVACY, (int32_t)(((uint32_t)type << 16) | key), 0); }
#endif
#endif

static void post_pair(uint8_t type, int32_t arg, uint32_t arg2, TickType_t wait)
{
	if (requests == NULL) {
		return;
	}
	radio_req_t req = { .type = type, .arg = arg, .arg2 = arg2 };
	send(&req, wait);
}

#if CONFIG_DMR || CONFIG_P25 || CONFIG_NXDN
void radio_req_mode(uint8_t mode) { post(RREQ_MODE, mode, 0); }
#endif
#if CONFIG_P25
void radio_req_p25_settings(const radio_p25_settings_t *s)
{
	if (view_lock == NULL) {
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	pending_p25 = *s;
	xSemaphoreGive(view_lock);
	post(RREQ_P25_SET, 0, pdMS_TO_TICKS(50));
}
#endif
#if CONFIG_NXDN
void radio_req_nxdn_settings(const radio_nxdn_settings_t *s)
{
	if (view_lock == NULL) {
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	pending_nxdn = *s;
	xSemaphoreGive(view_lock);
	post(RREQ_NXDN_SET, 0, pdMS_TO_TICKS(50));
}
#endif

#if CONFIG_AIR_RAW
// The air interface bench's way to the radio (debuglink_air_core_t), from the debug link task. Enter and keying wait
// for the radio task's answer: it runs above the debug link, so it is normally there when the post returns, but a
// retune or a keying may sleep (a synthesizer locking). The unkey comes from the modem's task too: it only posts
static bool bench_wait(uint8_t type, int32_t arg, uint32_t arg2)
{
	uint8_t seq = ++bench_seq;
	post_pair(type, arg | ((int32_t)seq << 8), arg2, pdMS_TO_TICKS(50));
	for (int i = 0; i < 50 && bench_ack != seq; i++) {
		vTaskDelay(pdMS_TO_TICKS(2));
	}
	return bench_ack == seq;
}

static bool bench_enter(void)
{
	return bench_held || (bench_wait(RREQ_AIR_BENCH, 1, 0) && bench_held);
}

static void bench_leave(void)
{
	post_pair(RREQ_AIR_BENCH, 0, 0, pdMS_TO_TICKS(50));	// must not be lost: the channel comes back with it
}

static bool bench_tx(bool on, uint16_t max_ms)
{
	if (!on) {
		post_pair(RREQ_AIR_TX, 0, 0, 0);
		return true;
	}
	return bench_wait(RREQ_AIR_TX, 1, max_ms) && bench_keyed;
}

static const debuglink_air_core_t bench_core = { bench_enter, bench_leave, bench_tx };
#endif

void radio_req_scan(uint8_t cmd) { post(RREQ_SCAN, cmd, 0); }
void radio_req_scan_vfo(uint32_t lo_hz, uint32_t hi_hz) { post_pair(RREQ_SCAN_VFO, (int32_t)lo_hz, hi_hz, 0); }
void radio_req_scan_dual(uint16_t pos) { post_pair(RREQ_SCAN, RSCAN_DUAL, pos, 0); }
bool radio_dtmf_ready(void)
{
	return dtmf_ready;
}

// A lost key up would hold the tone until PTT is released: wait a little for room, as PTT does. Without CONFIG_DTMF
// the radio core drops it
void radio_req_dtmf(char digit, bool down) { post(RREQ_DTMF, (uint8_t)digit | (down ? 0x100 : 0), pdMS_TO_TICKS(50)); }

void radio_req_dual(const radio_dual_ref_t ref[2], uint8_t sel)
{
	if (ref == NULL) {
		post_pair(RREQ_DUAL, 0, 0, 0);
		return;
	}
	post_pair(RREQ_DUAL, (int32_t)radio_dual_arg(&ref[0], sel == 0), radio_dual_arg(&ref[1], sel != 0), 0);
}

bool radio_get_vfo(uint8_t index, channel_t *out)
{
#if CONFIG_DUAL_WATCH
	if (view_lock == NULL) {
		return false;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	*out = shared_vfo[index & 1u];
	bool ok = shared_vfo_ok[index & 1u];
	xSemaphoreGive(view_lock);
	return ok;
#else
	(void)index;
	(void)out;
	return false;
#endif
}
bool radio_get_dual(radio_dual_ref_t ref[2], uint8_t *sel, uint8_t *at)
{
#if CONFIG_SCAN
	if (view_lock == NULL) {
		return false;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	ref[0] = shared_dual[0];
	ref[1] = shared_dual[1];
	*sel = shared_dual_sel;
	*at = shared_dual_at;
	bool on = shared_dual_on;
	xSemaphoreGive(view_lock);
	return on;
#else
	(void)ref;
	(void)sel;
	(void)at;
	return false;
#endif
}
void radio_req_beep(uint8_t b) { post(RREQ_BEEP, b, 0); }
void radio_req_beep_after(uint8_t b, uint32_t delay_ms) { post_pair(RREQ_BEEP, b, delay_ms, 0); }
void radio_req_vibrate(uint8_t pattern) { post(RREQ_VIBRATE, pattern, 0); }
void radio_req_roam(uint8_t cmd) { post(RREQ_ROAM, cmd, 0); }
void radio_req_t3(uint8_t cmd) { post(RREQ_T3, cmd, 0); }
void radio_req_t3_poll(uint32_t dst) { post_pair(RREQ_T3_POLL, 0, dst, 0); }
void radio_req_t3_dial(const char *digits)
{
#if CONFIG_DMR_TRUNK_GW
	uint32_t w[2];
	radio_t3_dial_args(digits, w);
	post_pair(RREQ_T3_DIAL, (int32_t)w[0], w[1], 0);
#else
	(void)digits;
#endif
}
// A lost release would leave the burst keyed until the time-out
void radio_req_tone_burst(bool on, uint32_t max_ms) { post_pair(RREQ_TONE_BURST, on, max_ms, pdMS_TO_TICKS(50)); }
void radio_req_tone_burst_key(bool down) { post(RREQ_TONE_BURST_KEY, down, pdMS_TO_TICKS(50)); }

void radio_set_settings(const radio_settings_t *s)
{
	if (view_lock == NULL) {
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	pending_settings = *s;
	settings_sent++;
	xSemaphoreGive(view_lock);
	post(RREQ_SETTINGS, 0, pdMS_TO_TICKS(50));
}

void radio_get_settings(radio_settings_t *s)
{
	if (view_lock == NULL) {
		radio_settings_default(s);
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	*s = settings_published == settings_sent ? shared_settings : pending_settings;
	xSemaphoreGive(view_lock);
}

void radio_get_sfr_settings(uint8_t *rx, uint8_t *cwid)
{
	*rx = 0;		// the defaults (radio_settings_default), before the task runs
	*cwid = 0;
	if (view_lock == NULL) {
		return;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	const radio_settings_t *p = settings_published == settings_sent ? &shared_settings : &pending_settings;
	*rx = p->sfr_rx;
	*cwid = p->sfr_cwid;
	xSemaphoreGive(view_lock);
}

void radio_req_power_off(void)
{
	power_off_busy = true;
	post(RREQ_POWER_OFF, 0, pdMS_TO_TICKS(50));
}

void radio_req_power_off_cancel(void)
{
	power_off_busy = false;
	post(RREQ_POWER_OFF, 1, pdMS_TO_TICKS(50));
}

bool radio_power_off_busy(void)
{
	return power_off_busy;
}

bool radio_power_off_wanted(void)
{
	return power_off_wanted;
}

uint8_t radio_backlight_pct(uint8_t brightness, uint32_t idle_ms)
{
	if (view_lock == NULL) {
		return brightness;
	}
	xSemaphoreTake(view_lock, portMAX_DELAY);
	uint16_t dim_s = shared_settings.backlight_dim_s, off_s = shared_settings.backlight_off_s;
	uint8_t level = shared_view.battery;
	xSemaphoreGive(view_lock);
	return batt_backlight_pct(brightness, dim_s, off_s, idle_ms, level);
}

#if CONFIG_HOTSPOT
uint32_t radio_hotspot_serial(void)
{
	return radio_hs_serial();
}
#endif
