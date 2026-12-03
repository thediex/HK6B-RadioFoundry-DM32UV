// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors
// RDA5807M broadcast FM receiver (rda5807m.h)
#include <stddef.h>
#include <string.h>
#include "rda5807m.h"

#define RESET_MS		5	// soft reset pulse
#define SETTLE_MS		60	// from the configuration to the first tune: the oscillator and the tuner start up
#define BLEND_TH_DEFAULT	0x10u	// 0x07 soft blend threshold, the datasheet default
#define VOLUME_DEFAULT		8u

bool rda5807m_chan(uint32_t khz, uint8_t *band, uint16_t *chan)
{
	if (khz < RDA5807M_LO_KHZ || khz > RDA5807M_HI_KHZ || khz % RDA5807M_GRID_KHZ != 0) {
		return false;
	}
	uint32_t base = khz >= 87000u ? 87000u : khz < RDA5807M_SPLIT_KHZ ? RDA5807M_LO_KHZ : RDA5807M_SPLIT_KHZ;
	*band = khz >= 87000u ? RDA5807M_BAND_COMMERCIAL : khz < RDA5807M_SPLIT_KHZ ? RDA5807M_BAND_EAST : RDA5807M_BAND_WORLD;
	*chan = (uint16_t)((khz - base) / RDA5807M_GRID_KHZ);
	return true;
}

uint32_t rda5807m_khz(uint8_t band, uint16_t chan)
{
	uint32_t base = band == RDA5807M_BAND_COMMERCIAL ? 87000u : band == RDA5807M_BAND_EAST ? RDA5807M_LO_KHZ : RDA5807M_SPLIT_KHZ;
	return base + (uint32_t)(chan & RDA5807M_READCHAN_MASK) * RDA5807M_GRID_KHZ;
}

static bool wr(rda5807m_t *dev, uint8_t reg, uint16_t val)
{
	dev->writes++;
	return dev->bus->write(dev->bus->ctx, reg, val);
}

void rda5807m_attach(rda5807m_t *dev, const rda5807m_bus_t *bus, const rda5807m_cfg_t *cfg)
{
	dev->bus = bus;
	dev->cfg = *cfg;
	dev->r02 = dev->r03 = dev->r04 = dev->r07 = 0;
	dev->r05 = VOLUME_DEFAULT;
	dev->band = RDA5807M_BAND_WORLD;
	dev->on = false;
	dev->writes = 0;
	dev->seek_up = dev->seek_wrapped = dev->seek_edge = false;
	dev->ps_seen = dev->ps_confirmed = 0;
	memset(dev->ps, 0, sizeof dev->ps);
	memset(dev->ps_candidate, 0, sizeof dev->ps_candidate);
	memset(dev->ps_last, 0, sizeof dev->ps_last); dev->ps_cycle=0;
	dev->rt_seen = dev->rt_confirmed = 0; dev->rt_ab = 0xffu;
	dev->pi = dev->pi_pending = 0; dev->last_valid = false; dev->pty = 0;
	memset(dev->rt_work, 0, sizeof dev->rt_work);
	memset(dev->rt, 0, sizeof dev->rt);
}

static void ps_reset(rda5807m_t *dev)
{
	dev->ps_seen = dev->ps_confirmed = 0;
	memset(dev->ps, 0, sizeof dev->ps);
	memset(dev->ps_candidate, 0, sizeof dev->ps_candidate);
	memset(dev->ps_last, 0, sizeof dev->ps_last); dev->ps_cycle=0;
	dev->rt_seen = dev->rt_confirmed = 0; dev->rt_ab = 0xffu;
	dev->pi = dev->pi_pending = 0; dev->last_valid = false; dev->pty = 0;
	memset(dev->rt_work, 0, sizeof dev->rt_work);
	memset(dev->rt, 0, sizeof dev->rt);
}

bool rda5807m_probe(rda5807m_t *dev)
{
	uint16_t id = 0;
	return dev->bus->read(dev->bus->ctx, RDA5807M_REG_CHIPID, &id) && (id >> 8) == RDA5807M_CHIP_ID;
}

bool rda5807m_power(rda5807m_t *dev, bool on, uint32_t khz)
{
	if (!on) {
		dev->r02 &= (uint16_t)~(RDA5807M_ENABLE | RDA5807M_SEEK | RDA5807M_DMUTE);
		dev->on = false;
		return wr(dev, RDA5807M_REG_CTRL, dev->r02);
	}
	// Audio outputs driven, muted; the board's reference clock; the datasheet's recommended tuning method
	uint16_t r02 = (uint16_t)(RDA5807M_DHIZ | ((dev->cfg.clk_mode & 7u) << RDA5807M_CLK_SHIFT) | RDA5807M_NEW_METHOD |
		RDA5807M_ENABLE | 0x0008u); // RDS_EN
	if (dev->cfg.rclk_direct) {
		r02 |= RDA5807M_RCLK_DIRECT;
	}
	bool ok = wr(dev, RDA5807M_REG_CTRL, (uint16_t)(r02 | RDA5807M_SOFT_RESET));
	if (dev->bus->delay_ms != NULL) {
		dev->bus->delay_ms(RESET_MS);
	}
	dev->r02 = r02;
	ok = wr(dev, RDA5807M_REG_CTRL, dev->r02) && ok;
	dev->r04 = dev->cfg.de_50us ? RDA5807M_DE_50US : 0;
	ok = wr(dev, RDA5807M_REG_R4, dev->r04) && ok;
	uint8_t th = dev->cfg.seek_th <= 15 ? dev->cfg.seek_th : 8;
	dev->r05 = (uint16_t)(RDA5807M_INT_MODE | ((uint16_t)th << RDA5807M_SEEKTH_SHIFT) | RDA5807M_LNA_PORT2 |
		(dev->r05 & RDA5807M_VOLUME_MASK));
	ok = wr(dev, RDA5807M_REG_VOL, dev->r05) && ok;
	dev->r07 = (uint16_t)((BLEND_TH_DEFAULT << RDA5807M_BLEND_TH_SHIFT) | RDA5807M_65M_MODE | RDA5807M_SOFTBLEND);
	ok = wr(dev, RDA5807M_REG_R7, dev->r07) && ok;
	dev->on = ok;
	// A tune written straight after the reset is lost: the first one after power-up left static on air until a retune
	if (ok && dev->bus->delay_ms != NULL) {
		dev->bus->delay_ms(SETTLE_MS);
	}
	return ok && rda5807m_tune(dev, khz);
}

bool rda5807m_tune(rda5807m_t *dev, uint32_t khz)
{
	uint8_t band;
	uint16_t chan;
	if (!dev->on || !rda5807m_chan(khz, &band, &chan)) {
		return false;
	}
	if (dev->r02 & RDA5807M_SEEK) {
		dev->r02 &= (uint16_t)~RDA5807M_SEEK;	// a tune ends a seek still running
		wr(dev, RDA5807M_REG_CTRL, dev->r02);
	}
	ps_reset(dev);
	dev->seek_edge = dev->seek_wrapped = false;
	dev->band = band;
	dev->r03 = (uint16_t)(((uint16_t)chan << RDA5807M_CHAN_SHIFT) | ((uint16_t)band << RDA5807M_BAND_SHIFT) |
		RDA5807M_SPACE_50K);
	// The channel first with TUNE low, then TUNE: the chip tunes on TUNE's rising edge, so a write that carries the
	// channel and TUNE together is missed when TUNE is still high from a tune in progress
	bool ok = wr(dev, RDA5807M_REG_CHAN, dev->r03);
	return wr(dev, RDA5807M_REG_CHAN, (uint16_t)(dev->r03 | RDA5807M_TUNE)) && ok;
}

static bool seek_start(rda5807m_t *dev, bool up)
{
 dev->r02 &= (uint16_t)~(RDA5807M_SEEK | RDA5807M_SEEKUP | RDA5807M_SKMODE);
 if (!wr(dev, RDA5807M_REG_CTRL, dev->r02)) return false;
 dev->r02 |= RDA5807M_SEEK | (up ? RDA5807M_SEEKUP : 0u);
 return wr(dev, RDA5807M_REG_CTRL, dev->r02);
}
bool rda5807m_seek(rda5807m_t *dev, bool up)
{
 if (!dev->on) return false;
 ps_reset(dev);
 dev->seek_up = up; dev->seek_wrapped = dev->seek_edge = false;
 return seek_start(dev, up);
}

bool rda5807m_volume(rda5807m_t *dev, uint8_t level)
{
	if (level > 15) {
		level = 15;
	}
	dev->r05 = (uint16_t)((dev->r05 & ~RDA5807M_VOLUME_MASK) | level);
	return !dev->on || wr(dev, RDA5807M_REG_VOL, dev->r05);
}

bool rda5807m_mute(rda5807m_t *dev, bool mute)
{
	if (mute) {
		dev->r02 &= (uint16_t)~RDA5807M_DMUTE;
	} else {
		dev->r02 |= RDA5807M_DMUTE;
	}
	return !dev->on || wr(dev, RDA5807M_REG_CTRL, dev->r02);	// SEEK stays set while a seek runs
}

/* Clean first complete PS cycle; changed names need a second coherent cycle,
 * unless a substantial suffix/prefix overlap indicates scrolling Dynamic PS. */
static void ps_publish(rda5807m_t *d)
{
 char next[9]; memcpy(next,d->ps_candidate,8); next[8]=0;
 unsigned n=8; while(n && next[n-1]==' ') next[--n]=0;
 if(!n) return;
 unsigned start=0; while(next[start]==' ') ++start;
 if(start) { memmove(next,next+start,n-start+1); n-=start; }
 unsigned old=(unsigned)strlen(d->ps_last), overlap=0;
 for(unsigned k=old<n?old:n;k>=3;--k) {
  if(!memcmp(d->ps_last+old-k,next,k)) {overlap=k;break;}
 }
 if(!d->ps[0]) { memcpy(d->ps,next,n+1); }
 else if(overlap>=3 && overlap<n && overlap<old+1) {
  unsigned len=(unsigned)strlen(d->ps);
  if(len>=old && !memcmp(d->ps+len-old,d->ps_last,old)) {
   unsigned add=n-overlap;
   if(len+add>32) { unsigned drop=len+add-32; memmove(d->ps,d->ps+drop,len-drop+1);len-=drop; }
   memcpy(d->ps+len,next+overlap,add+1);
  } else memcpy(d->ps,next,n+1);
 } else if(strcmp(d->ps_last,next)==0 && d->ps_cycle==1) {
  /* A repeated window is a valid name; keep a longer reconstructed message. */
  unsigned len=(unsigned)strlen(d->ps);
  if(len<n || memcmp(d->ps+len-n,next,n)) memcpy(d->ps,next,n+1);
 }
 d->ps_cycle=1; memcpy(d->ps_last,next,n+1);
}

bool rda5807m_status(rda5807m_t *dev, rda5807m_status_t *st)
{
	uint16_t a = 0, b = 0;
	if (!dev->on || !dev->bus->read(dev->bus->ctx, RDA5807M_REG_STATUS, &a) ||
	    !dev->bus->read(dev->bus->ctx, RDA5807M_REG_RSSI, &b)) {
		return false;
	}
	st->khz = rda5807m_khz(dev->band, (uint16_t)(a & RDA5807M_READCHAN_MASK));
	st->done = (a & RDA5807M_STC) != 0;
	st->seek_failed = (a & RDA5807M_SF) != 0;
	st->stereo = (a & RDA5807M_ST) != 0;
	st->station = (b & RDA5807M_FM_TRUE) != 0;
	st->rssi = (uint8_t)(b >> RDA5807M_RSSI_SHIFT);
 /* Never report an out-of-range commercial seek as completed. Wrap once. */
 if (st->done && (dev->r02 & RDA5807M_SEEK)) {
  dev->r02 &= (uint16_t)~RDA5807M_SEEK;
  if (dev->band == RDA5807M_BAND_COMMERCIAL &&
      (st->seek_failed || st->khz < 87500u || st->khz > 107900u)) {
   if (!dev->seek_wrapped) {
    bool up = dev->seek_up;
    if (!rda5807m_tune(dev, up ? 87500u : 107900u)) return false;
    dev->seek_up = up; dev->seek_wrapped = dev->seek_edge = true;
    st->done = false;
   } else st->seek_failed = true;
  }
 }
 else if (st->done && dev->seek_edge) {
  dev->seek_edge = false;
  if (!st->station || st->khz != (dev->seek_up ? 87500u : 107900u)) {
   if (!seek_start(dev, dev->seek_up)) return false;
   st->done = false;
  }
 }
 /* Read two complete snapshots; reject torn groups and repeated polls of the same group.
    BLER A/B and ABCD_E are in register 0B. C/D are confirmed by repetition. */
 if (st->done && !st->seek_failed && !(dev->r02 & RDA5807M_SEEK) &&
     !dev->seek_edge && (a & 0x9000u) == 0x9000u && !(b & 0x001fu)) {
  uint16_t g[4], h[4]; bool ok = true;
  for (unsigned i=0;i<4;++i) ok = dev->bus->read(dev->bus->ctx, (uint8_t)(0x0cu+i), &g[i]) && ok;
  for (unsigned i=0;i<4;++i) ok = dev->bus->read(dev->bus->ctx, (uint8_t)(0x0cu+i), &h[i]) && ok;
  if (ok && g[0] && !memcmp(g,h,sizeof g) && (!dev->last_valid || memcmp(g,dev->last_group,sizeof g))) {
   memcpy(dev->last_group,g,sizeof g); dev->last_valid=true;
   if (g[0] != dev->pi) {
    if (g[0] == dev->pi_pending) {
     ps_reset(dev); dev->pi=g[0]; dev->pi_pending=g[0];
     memcpy(dev->last_group,g,sizeof g); dev->last_valid=true;
    } else dev->pi_pending=g[0];
   } else dev->pi_pending=dev->pi;
   if (g[0] == dev->pi) {
    uint16_t rb=g[1], rd=g[3];
    dev->pty=(uint8_t)((rb>>5)&31u);
    if ((rb>>12)==0u) {
     unsigned seg=rb&3u, bit=1u<<seg;
     char c=(char)(rd>>8), d=(char)rd;
     if ((unsigned char)c>=32 && (unsigned char)c<=126 && (unsigned char)d>=32 && (unsigned char)d<=126) {
      if (seg==0 || (dev->ps_seen&bit)) dev->ps_seen=0; /* start a fresh cycle at segment zero */
      dev->ps_seen|=bit; dev->ps_candidate[2*seg]=c; dev->ps_candidate[2*seg+1]=d;
      if (dev->ps_seen==15u) { ps_publish(dev); dev->ps_seen=0; }
     }
    } else if ((rb>>12)==2u) {
     unsigned ver=(rb>>11)&1u, mode=((rb>>4)&1u)|(ver<<1), seg=rb&15u, stride=ver?2u:4u;
     if (dev->rt_ab!=mode) { dev->rt_ab=(uint8_t)mode; dev->rt_seen=dev->rt_confirmed=0; memset(dev->rt_work,0,sizeof dev->rt_work); }
     uint8_t bytes[4]={(uint8_t)(g[2]>>8),(uint8_t)g[2],(uint8_t)(rd>>8),(uint8_t)rd};
     char part[4]; bool clean=true;
     for(unsigned i=0;i<stride;++i) { uint8_t c=bytes[i+(ver?2u:0u)]; if(c!=13 && (c<32 || c>126)) clean=false; part[i]=c==13?0:(char)c; }
     if(clean) {
      unsigned bit=1u<<seg;
      if((dev->rt_seen&bit) && !memcmp(dev->rt_work+seg*stride,part,stride)) dev->rt_confirmed|=bit;
      else { dev->rt_confirmed=0; dev->rt_seen|=bit; memcpy(dev->rt_work+seg*stride,part,stride); }
      unsigned n=0; while(n<16u*stride && (dev->rt_confirmed&(1u<<(n/stride))) && dev->rt_work[n]) ++n;
      if(n && (n==16u*stride || ((dev->rt_confirmed&(1u<<(n/stride))) && !dev->rt_work[n]))) { memset(dev->rt,0,sizeof dev->rt); memcpy(dev->rt,dev->rt_work,n); }
     }
    }
   }
  }
 }
 memcpy(st->ps,dev->ps,sizeof st->ps);
 memcpy(st->rt,dev->rt,sizeof st->rt);
 st->pty=dev->pty;
	return true;
}
