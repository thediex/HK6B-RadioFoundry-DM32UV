// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Steven Moreno (HK6B)
// HK6B P130-F02: Tools > APRS Map. Mapa vectorial de vias y calles leido de la zona de mapas de la memoria de datos
// (0xB00000-0xEFFFFF, 4 MiB, fuera del alcance del CPS y de la base de contactos: boards/dm32/board.c openfw_end), en
// el formato .hk6bmap que genera hk6b_mapa.py desde OpenStreetMap y graba stubtool.py --write-map. Cada paquete trae
// su propio origen, asi sirve en cualquier parte del mundo. Sin paquete valido: radar APRS (estaciones por distancia
// y rumbo alrededor de la posicion propia). Teclas: 2/4/6/8 mover, 1 alejar, 3 acercar, 5 seguir la posicion, BACK.
// P130-F05: dentro del mapa los botones laterales son del mapa (SF_APP_KEYS): SK1 acercar, SK2 alejar, SK1 largo
// seguir la posicion; al salir vuelven a lo de Settings > Keys. La funcion "APRS Map" de un boton abre el mapa.
// Datos de mapa (c) OpenStreetMap contributors, ODbL.
#include "config.h"
#if defined(HK6B_FREQCOPY_DM32) && CONFIG_UI_COLOR
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "board.h"
#include "ui_nav.h"
#include "ui_svc.h"
#include "fmt.h"
#include "hal_time.h"
#include "storage/storage.h"
#include "radio/radio.h"
#include "ui_svc_aprs.h"

#define MAP_ADDR	0xB00000u
#define MAP_END		0xF00000u
#define MAP_HDR		64u
#define MAP_LEVELS	3u
#define CRC_STEP	0x10000u	// bytes verificados por dibujo (el CRC se comprueba una vez por encendido)

/* Zoom: metros por pixel. Nivel 0 (vias principales) >= 40, nivel 1 20-10, nivel 2 (calles) <= 5 */
static const uint16_t map_mpp[] = { 640, 320, 160, 80, 40, 20, 10, 5, 3 };	// F13: 640 y 320 ven una region entera
#define MAP_ZOOMS ((uint8_t)(sizeof map_mpp / sizeof map_mpp[0]))	// F15: elementos (antes bytes: 18, y el zoom pasaba del 9)

enum { PK_UNKNOWN, PK_CHECKING, PK_OK, PK_NONE };

static struct {
	uint8_t state;		// PK_*
	uint8_t levels;
	bool sorted;		// F12: cabecera byte 37 bit 0: indice por (tx, ty) y nombres por x (hk6b_mapa.py v4)
	bool told;		// F13: el nombre y tamano del mapa ya se mostraron
	char name[13];		// F13: el nombre del paquete (cabecera, 12 bytes)
	uint32_t size, crc, done, run;	// tamano total, CRC esperado, bytes verificados, CRC parcial
	uint32_t lvl[MAP_LEVELS];	// desplazamiento de cada nivel desde MAP_ADDR
} pk;

static struct {
	int32_t lat0, lon0, kx, ky;	// origen de la proyeccion (del paquete, o la posicion propia en el radar)
	int32_t cx, cy;		// centro de la vista, metros
	uint8_t zoom;
	bool follow, have_pos, ready;
	int32_t plat, plon;	// posicion propia, 1e-7 grado
	uint16_t draw_ms;
} mv;

static int16_t ax0, ay0, ax1, ay1;	// area de dibujo [ax0, ax1) x [ay0, ay1)

/* Lector de la memoria de datos con un bufer pequeno (la RAM libre es poca); solo dentro de la zona de mapas.
   256 bytes: la mitad de transacciones SPI que con 128 (cada una toma el candado de la flash y manda el comando) */
static uint8_t rbuf[256];
static uint32_t rbase = 0xFFFFFFFFu, rlen;
static bool rerr;
/* F13: cache de entradas del indice (ientry) */
#define IC_N	16u
static uint8_t icache[IC_N * 10u];
static uint32_t ic_base = 0xFFFFFFFFu, ic_n;

static uint8_t rb(uint32_t a)
{
	if (a - rbase >= rlen) {
		if (a < MAP_ADDR || a >= MAP_END) {
			rerr = true;
			return 0;
		}
		rlen = MAP_END - a < sizeof rbuf ? MAP_END - a : (uint32_t)sizeof rbuf;
		rbase = a;
		if (board.flash == NULL || !board.flash->read(a, rbuf, rlen)) {
			rerr = true;
			rbase = 0xFFFFFFFFu;
			rlen = 0;
			return 0;
		}
	}
	return rbuf[a - rbase];
}
static uint16_t r16(uint32_t a) { return (uint16_t)(rb(a) | (rb(a + 1) << 8)); }
static uint32_t r32(uint32_t a) { return (uint32_t)r16(a) | ((uint32_t)r16(a + 2) << 16); }
static uint32_t rvar(uint32_t *a)
{
	uint32_t v = 0;
	for (unsigned s = 0; s < 32; s += 7) {
		uint8_t c = rb((*a)++);
		v |= (uint32_t)(c & 0x7Fu) << s;
		if (!(c & 0x80u))
			break;
	}
	return v;
}
static inline int32_t unzz(uint32_t v) { return (int32_t)(v >> 1) ^ -(int32_t)(v & 1u); }

/* coseno x 256 de una latitud en grados enteros (tabla del seno cada 6 grados, como ui_gps.c) */
static int icos(int deg)
{
	static const uint16_t q[16] = { 0, 27, 53, 79, 104, 128, 150, 171, 190, 207, 222, 234, 243, 250, 255, 256 };
	deg = 90 - (deg < 0 ? -deg : deg);
	if (deg < 0)
		deg = 0;
	int i = deg / 6, r = deg % 6;
	return q[i] + (i < 15 ? (q[i + 1] - q[i]) * r / 6 : 0);
}

static void set_origin(int32_t lat_e7, int32_t lon_e7)
{
	mv.lat0 = lat_e7;
	mv.lon0 = lon_e7;
	mv.ky = 185512;						// 110574 m / 1e7 grado, Q24
	mv.kx = (int32_t)(186766L * icos((int)(lat_e7 / 10000000L)) / 256);	// 111320 m x cos(lat) / 1e7, Q24
}

static void to_local(int32_t lat_e7, int32_t lon_e7, int32_t *x, int32_t *y)
{
	*x = (int32_t)(((int64_t)(lon_e7 - mv.lon0) * mv.kx) >> 24);
	*y = (int32_t)(((int64_t)(lat_e7 - mv.lat0) * mv.ky) >> 24);
}

/* Cabecera (64 B, LE): "HK6BMAP1", version 1, 64, tamano total, CRC32 del cuerpo, lat0, lon0 (1e-7), kx, ky (Q24),
 * niveles, 3 desplazamientos de nivel, nombre (12) */
static void pack_open(void)
{
	static const char magic[8] = { 'H', 'K', '6', 'B', 'M', 'A', 'P', '1' };
	pk.state = PK_NONE;
	rerr = false;
	rbase = 0xFFFFFFFFu;
	rlen = 0;
	ic_base = 0xFFFFFFFFu;
	if (board.flash == NULL || board.flash->size < MAP_END || board.flash->map == NULL ||
	    board.flash->map->openfw_end > MAP_ADDR)
		return;			// sin zona de mapas reservada en este radio
	for (unsigned i = 0; i < 8; i++)
		if (rb(MAP_ADDR + i) != (uint8_t)magic[i])
			return;
	pk.size = r32(MAP_ADDR + 12);
	pk.crc = r32(MAP_ADDR + 16);
	pk.levels = rb(MAP_ADDR + 36);
	pk.sorted = (rb(MAP_ADDR + 37) & 1u) != 0;
	if (r16(MAP_ADDR + 8) != 1u || r16(MAP_ADDR + 10) != MAP_HDR || pk.size <= MAP_HDR || pk.size > MAP_END - MAP_ADDR ||
	    pk.levels == 0 || pk.levels > MAP_LEVELS || rerr)
		return;
	for (unsigned i = 0; i < pk.levels; i++) {
		pk.lvl[i] = r32(MAP_ADDR + 40 + 4 * i);
		if (pk.lvl[i] < MAP_HDR || pk.lvl[i] + 8u > pk.size)
			return;
	}
	const int32_t kx = (int32_t)r32(MAP_ADDR + 28), ky = (int32_t)r32(MAP_ADDR + 32);
	if (rerr || kx <= 0 || ky <= 0)
		return;
	mv.lat0 = (int32_t)r32(MAP_ADDR + 20);
	mv.lon0 = (int32_t)r32(MAP_ADDR + 24);
	mv.kx = kx;
	mv.ky = ky;
	for (unsigned i = 0; i < 12u; i++) {
		const uint8_t c = rb(MAP_ADDR + 52u + i);
		pk.name[i] = (char)(c >= 32u && c < 127u ? c : 0);
	}
	pk.name[12] = 0;
	pk.done = MAP_HDR;
	pk.run = 0;
	pk.told = false;
	pk.state = PK_CHECKING;
}

/* El CRC del paquete por partes, para no detener la pantalla */
static void pack_check_step(void)
{
	const uint32_t end = pk.size - pk.done > CRC_STEP ? pk.done + CRC_STEP : pk.size;
	while (pk.done < end && !rerr) {
		rlen = 0;					// fuerza la lectura de rbuf desde esta direccion
		(void)rb(MAP_ADDR + pk.done);
		uint32_t n = end - pk.done;
		if (n > rlen)
			n = rlen;
		if (rerr || rbase != MAP_ADDR + pk.done || n == 0) {
			rerr = true;
			break;
		}
		pk.run = storage_crc32(pk.run, rbuf, n);
		pk.done += n;
	}
	if (rerr)
		pk.state = PK_NONE;
	else if (pk.done >= pk.size)
		pk.state = pk.run == pk.crc ? PK_OK : PK_NONE;
	if (pk.state == PK_NONE)
		ui_toast("Mapa danado: grabelo de nuevo");	// F13: el mapa ya se veia mientras se verificaba
}

static inline int scr_x(int32_t x, int mpp) { return (ax0 + ax1) / 2 + (int)((x - mv.cx) / mpp); }
static inline int scr_y(int32_t y, int mpp) { return (ay0 + ay1) / 2 - (int)((y - mv.cy) / mpp); }

static uint8_t outcode(int x, int y)
{
	return (uint8_t)((x < ax0) | ((x >= ax1) << 1) | ((y < ay0) << 2) | ((y >= ay1) << 3));
}

/* Cohen-Sutherland contra el area del mapa, luego Bresenham */
static void seg(int x0, int y0, int x1, int y1, color_t c, bool thick)
{
	uint8_t o0 = outcode(x0, y0), o1 = outcode(x1, y1);
	for (int guard = 0; guard < 8 && (o0 | o1); guard++) {
		if (o0 & o1)
			return;
		uint8_t o = o0 ? o0 : o1;
		int x, y;
		if (o & 8) { x = x0 + (int)((int64_t)(x1 - x0) * (ay1 - 1 - y0) / (y1 - y0)); y = ay1 - 1; }
		else if (o & 4) { x = x0 + (int)((int64_t)(x1 - x0) * (ay0 - y0) / (y1 - y0)); y = ay0; }
		else if (o & 2) { y = y0 + (int)((int64_t)(y1 - y0) * (ax1 - 1 - x0) / (x1 - x0)); x = ax1 - 1; }
		else { y = y0 + (int)((int64_t)(y1 - y0) * (ax0 - x0) / (x1 - x0)); x = ax0; }
		if (o == o0) { x0 = x; y0 = y; o0 = outcode(x0, y0); }
		else { x1 = x; y1 = y; o1 = outcode(x1, y1); }
	}
	if (o0 | o1)
		return;
	int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
	int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;
	for (;;) {
		gfx_pixel(x0, y0, c);
		if (thick) {
			if (x0 + 1 < ax1) gfx_pixel(x0 + 1, y0, c);
			if (y0 + 1 < ay1) gfx_pixel(x0, y0 + 1, c);
		}
		if (x0 == x1 && y0 == y1)
			break;
		int e2 = 2 * err;
		if (e2 >= dy) { err += dy; x0 += sx; }
		if (e2 <= dx) { err += dx; y0 += sy; }
	}
}

/* Clases: 0 autopista/troncal, 1 primaria, 2 secundaria, 3 terciaria, 4 calle (5-8 agua/parques: paquete --todo) */
static color_t class_color(uint8_t c)
{
	switch (c) {
	case 0: return RGB565(0xC8, 0x28, 0x1E);
	case 1: return RGB565(0xE1, 0x5A, 0x28);
	case 2: return RGB565(0xEB, 0x96, 0x32);
	case 3: return RGB565(0x78, 0x6E, 0x64);
	case 4: return RGB565(0x96, 0x96, 0x96);
	case 5: case 6: return RGB565(0x3C, 0x6E, 0xD2);
	default: return RGB565(0x50, 0xA0, 0x50);
	}
}
/* Una tesela: sus lineas (clase, n, primer punto relativo a la tesela en q, deltas zigzag) */
static void draw_tile(uint32_t off, uint32_t len, uint32_t data, int32_t q, int32_t ox, int32_t oy, int mpp)
{
	uint32_t p = data + off;
	const uint32_t end = p + len;
	if (end > MAP_ADDR + pk.size || end < p) {
		rerr = true;
		return;
	}
	while (p < end && !rerr) {
		const uint8_t c = rb(p++);
		uint32_t n = rvar(&p);
		int32_t x = (int16_t)r16(p), y = (int16_t)r16(p + 2);
		p += 4;
		if (n > 4096u) {
			rerr = true;	// paquete danado
			return;
		}
		const color_t col = class_color(c);
		const bool thick = c <= 1;
		int sx0 = scr_x(ox + x * q, mpp), sy0 = scr_y(oy + y * q, mpp);
		while (n-- > 1u && p < end) {
			x += unzz(rvar(&p));
			y += unzz(rvar(&p));
			const int sx1 = scr_x(ox + x * q, mpp), sy1 = scr_y(oy + y * q, mpp);
			seg(sx0, sy0, sx1, sy1, col, thick);
			sx0 = sx1;
			sy0 = sy1;
		}
	}
}

/* F13: entradas del indice de a 16 en su propio bufer: el bufer de lectura se va a los datos de cada tesela y
 * volver al indice costaba una lectura por tesela (a 640 m/px, cientos) */

static const uint8_t *ientry(uint32_t idx, uint32_t nt, uint32_t t)
{
	const uint32_t a = idx + t * 10u;
	if (ic_base == 0xFFFFFFFFu || a < ic_base || a >= ic_base + ic_n * 10u) {
		ic_n = nt - t < IC_N ? nt - t : IC_N;
		for (uint32_t i = 0; i < ic_n * 10u; i++)
			icache[i] = rb(a + i);
		ic_base = a;
	}
	return &icache[a - ic_base];
}

static uint32_t le32(const uint8_t *b) { return (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24); }

/* F12: primer elemento del indice con (tx, ty) >= (kx, ky); el indice va ordenado por tx y luego ty (con signo) */
static uint32_t index_lower(uint32_t idx, uint32_t nt, int8_t kx, int8_t ky)
{
	uint32_t lo = 0, hi = nt;
	while (lo < hi && !rerr) {
		const uint32_t mid = lo + (hi - lo) / 2u, e = idx + mid * 10u;
		const int8_t tx = (int8_t)rb(e), ty = (int8_t)rb(e + 1);
		if (tx < kx || (tx == kx && ty < ky))
			lo = mid + 1u;
		else
			hi = mid;
	}
	return lo;
}

static int32_t fdiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int8_t clamp8(int32_t v) { return (int8_t)(v < -128 ? -128 : v > 127 ? 127 : v); }

/* Un nivel: lvl,q,tile/100,nt,nn; indice nt x (tx,ty int8, off u32, len u32); nombres; datos.
   Una sola lectura por tesela: hk6b_mapa.py guarda las lineas de cada tesela en orden de dibujo (agua y parques,
   calles, terciarias, secundarias, primarias, autopistas), asi las vias principales quedan encima. */
static void draw_level(uint32_t base, int mpp)
{
	const int32_t q = rb(base + 1), tile = (int32_t)r16(base + 2) * 100;
	const uint32_t nt = r16(base + 4), nn = r16(base + 6);
	const uint32_t idx = base + 8, data = idx + nt * 10u + nn;
	const int32_t hw = (int32_t)(ax1 - ax0) / 2 * mpp + 600, hh = (int32_t)(ay1 - ay0) / 2 * mpp + 600;
	if (q == 0 || tile == 0)
		return;
	if (pk.sorted && nt >= 512u) {	// F12: solo las teselas a la vista, buscadas en el indice ordenado (un indice corto
					// se lee de corrido: menos lecturas que los saltos de la busqueda)
		const int8_t txa = clamp8(fdiv(mv.cx - hw, tile) - 1), txb = clamp8(fdiv(mv.cx + hw, tile));
		const int8_t tya = clamp8(fdiv(mv.cy - hh, tile) - 1), tyb = clamp8(fdiv(mv.cy + hh, tile));
		for (int32_t tx = txa; tx <= txb && !rerr; tx++) {
			for (uint32_t t = index_lower(idx, nt, (int8_t)tx, tya); t < nt && !rerr; t++) {
				const uint8_t *e = ientry(idx, nt, t);
				if ((int8_t)e[0] != tx || (int8_t)e[1] > tyb)
					break;
				const int32_t ox = tx * tile, oy = (int32_t)(int8_t)e[1] * tile;
				if (ox > mv.cx + hw || ox + tile < mv.cx - hw || oy > mv.cy + hh || oy + tile < mv.cy - hh)
					continue;
				draw_tile(le32(e + 2), le32(e + 6), data, q, ox, oy, mpp);
			}
		}
		return;
	}
	for (uint32_t t = 0; t < nt && !rerr; t++) {
		const uint8_t *e = ientry(idx, nt, t);
		const int32_t ox = (int32_t)(int8_t)e[0] * tile, oy = (int32_t)(int8_t)e[1] * tile;
		if (ox > mv.cx + hw || ox + tile < mv.cx - hw || oy > mv.cy + hh || oy + tile < mv.cy - hh)
			continue;
		draw_tile(le32(e + 2), le32(e + 6), data, q, ox, oy, mpp);
	}
}

static char map_txt[40];
static char map_toast[40];	// F13: el aviso guarda el puntero: su propio texto

static void draw_names(uint32_t base, int mpp)
{
	const uint32_t nt = r16(base + 4), nn = r16(base + 6);
	uint32_t p = base + 8 + nt * 10u;
	const uint32_t end = p + nn;
	const int32_t xmax = mv.cx + (int32_t)(ax1 - ax0) / 2 * mpp;	// F12: nombres ordenados por x: los de mas alla no
	uint8_t occ[24];		// F14: celdas de 40 x 14 px ya ocupadas por un nombre (de lejos se amontonaban)
	memset(occ, 0, sizeof occ);
	while (p + 5u <= end && !rerr) {
		const int32_t x = (int32_t)(int16_t)r16(p) * 8, y = (int32_t)(int16_t)r16(p + 2) * 8;
		if (pk.sorted && x > xmax)
			break;
		uint32_t len = rb(p + 4);
		p += 5;
		const uint32_t next = p + len;
		if (len > sizeof map_txt - 1u)
			len = sizeof map_txt - 1u;
		for (uint32_t i = 0; i < len; i++)
			map_txt[i] = (char)rb(p + i);
		map_txt[len] = 0;
		p = next;
		const int sx = scr_x(x, mpp), sy = scr_y(y, mpp);
		if (sx < ax0 || sx >= ax1 - 2 || sy < ay0 + 2 || sy >= ay1 - ui_layout.tiny->h)
			continue;
		{
			const int row = (sy - ay0) / 14, c0 = (sx - ax0) / 40;
			int c1 = (sx + 3 + gfx_text_width(ui_layout.tiny, map_txt) - ax0) / 40;
			if (row < 0 || row >= (int)sizeof occ || c0 < 0 || c0 > 7)
				continue;
			if (c1 > 7)
				c1 = 7;
			const uint8_t want = (uint8_t)(((0xFFu << c0) & (0xFFu >> (7 - c1))));
			if (occ[row] & want)
				continue;	// se pisaria con otro nombre: este no
			occ[row] |= want;
		}
		gfx_fill(sx - 1, sy - 1, 3, 3, RGB565(0x14, 0x14, 0x14));
		gfx_text(ui_layout.tiny, sx + 3, sy - ui_layout.tiny->h / 2, map_txt, RGB565(0x14, 0x14, 0x14));
	}
}

static void ring_px(int x, int y, color_t c)
{
	if (x >= ax0 && x < ax1 && y >= ay0 && y < ay1)
		gfx_pixel(x, y, c);
}

/* Radar sin mapa: anillos cada 50 px alrededor de la posicion propia, con su distancia */
static void draw_rings(int cx, int cy, int mpp)
{
	const color_t c = RGB565(0xA0, 0xA0, 0xA0);
	for (int r = 50; r <= 200; r += 50) {
		int x = r, y = 0, err = 1 - r;		// circulo de punto medio
		while (x >= y) {
			ring_px(cx + x, cy + y, c); ring_px(cx + y, cy + x, c); ring_px(cx - y, cy + x, c); ring_px(cx - x, cy + y, c);
			ring_px(cx - x, cy - y, c); ring_px(cx - y, cy - x, c); ring_px(cx + y, cy - x, c); ring_px(cx + x, cy - y, c);
			y++;
			if (err < 0) {
				err += 2 * y + 1;
			} else {
				x--;
				err += 2 * (y - x) + 1;
			}
		}
		const uint32_t m = (uint32_t)r * (uint32_t)mpp;
		sbuf_t s;
		sb_init(&s, map_txt, sizeof map_txt);
		sb_u32(&s, m >= 1000u ? m / 1000u : m, 1);
		sb_str(&s, m >= 1000u ? " km" : " m");
		if (cy - r - ui_layout.tiny->h > ay0 && cx + 2 < ax1 - 30)
			gfx_text(ui_layout.tiny, cx + 2, cy - r - ui_layout.tiny->h, map_txt, c);
	}
	if (cy >= ay0 && cy < ay1)
		gfx_fill(ax0, cy, ax1 - ax0, 1, c);
	if (cx >= ax0 && cx < ax1)
		gfx_fill(cx, ay0, 1, ay1 - ay0, c);
}

static ui_position_t map_pos;	// estaticos: la pila de la tarea de pantalla es corta
#if CONFIG_APRS
static aprs_station_t map_st;
#endif

static void map_position(void)
{
	mv.have_pos = false;
	if (ui_svc_position(&map_pos) && map_pos.fix && (map_pos.lat_e7 || map_pos.lon_e7)) {
		mv.plat = map_pos.lat_e7;
		mv.plon = map_pos.lon_e7;
		mv.have_pos = true;
	}
}

/* F14: la posicion propia bien visible: punto rojo con borde blanco y anillo oscuro, y una cruz larga encima */
static void disc(int cx, int cy, int r, color_t c)
{
	for (int dy = -r; dy <= r; dy++) {
		int w = 0;
		while ((w + 1) * (w + 1) + dy * dy <= r * r)
			w++;
		const int y = cy + dy, x0 = cx - w < ax0 ? ax0 : cx - w, x1 = cx + w >= ax1 ? ax1 - 1 : cx + w;
		if (y >= ay0 && y < ay1 && x1 >= x0)
			gfx_fill(x0, y, x1 - x0 + 1, 1, c);
	}
}

static void own_mark(int sx, int sy)
{
	if (sx < ax0 - 10 || sx >= ax1 + 10 || sy < ay0 - 10 || sy >= ay1 + 10)
		return;
	disc(sx, sy, 9, RGB565(0x20, 0x20, 0x20));
	disc(sx, sy, 7, RGB565(0xFF, 0xFF, 0xFF));
	disc(sx, sy, 5, RGB565(0xE0, 0x00, 0x00));
	if (sx - 14 >= ax0 && sx + 14 < ax1 && sy >= ay0 && sy < ay1) {
		gfx_fill(sx - 14, sy, 5, 1, RGB565(0xE0, 0x00, 0x00));
		gfx_fill(sx + 10, sy, 5, 1, RGB565(0xE0, 0x00, 0x00));
	}
	if (sy - 14 >= ay0 && sy + 14 < ay1 && sx >= ax0 && sx < ax1) {
		gfx_fill(sx, sy - 14, 1, 5, RGB565(0xE0, 0x00, 0x00));
		gfx_fill(sx, sy + 10, 1, 5, RGB565(0xE0, 0x00, 0x00));
	}
	gfx_fill(sx - 1, sy - 1, 3, 3, RGB565(0xFF, 0xFF, 0xFF));
}


/* F14: modos. Seguimiento APRS: el radio pasa a la frecuencia APRS (la region del menu APRS) en VFO FM 25 kHz y al
 * salir del mapa vuelve a donde estaba; el escaneo se detiene. Mi posicion: la frecuencia no se toca. Las estaciones
 * oidas son las mismas en los dos (la lista del motor APRS). */
enum { TR_OFF, TR_START, TR_ON };
static struct {
	uint8_t st;
	bool track;		// el modo elegido en el menu
	bool was_vfo;
	uint32_t t0, aprs_hz;
	channel_t saved;	// el VFO como estaba (solo si estaba en VFO)
	uint32_t legend_until;
} trk;

static void track_service(void)
{
	if (trk.st != TR_START)
		return;
	const radio_view_t *v = ui_view();
	if (v->scan != 0 && (uint32_t)(hal_millis() - trk.t0) < 3000u) {
		ui_dirty();		// esperando que el escaneo pare
		return;
	}
	aprs_view_t av;
	trk.aprs_hz = ui_svc_aprs_view(&av) ? av.freq_hz : 0u;
	if (trk.aprs_hz == 0u || v->state == RS_TX) {
		trk.st = TR_OFF;
		ui_toast(trk.aprs_hz == 0u ? "Sin frecuencia APRS: menu APRS" : "En TX: seguimiento no iniciado");
		return;
	}
	trk.was_vfo = v->vfo;
	trk.saved = v->ch;
	if (!trk.was_vfo)
		radio_req_vfo(true);
	radio_req_mode(RADIO_MODE_FM);
	radio_req_vfo_set(trk.aprs_hz);
	radio_req_vfo_tx(0);
	radio_req_bandwidth(RADIO_BW_25K);
	radio_req_tone(RADIO_TONE_BOTH, (subtone_t){ 0 });
	trk.st = TR_ON;
}

static void track_stop(void)
{
	if (trk.st == TR_ON) {
		if (trk.was_vfo) {		// el VFO como estaba
			radio_req_mode(trk.saved.mode);
			radio_req_vfo_set(trk.saved.rx_hz);
			radio_req_vfo_tx(trk.saved.tx_hz != trk.saved.rx_hz ? trk.saved.tx_hz : 0u);
			radio_req_bandwidth((radio_bw_t)trk.saved.bw);
			radio_req_tone(RADIO_TONE_RX, trk.saved.rx_tone);
			radio_req_tone(RADIO_TONE_TX, trk.saved.tx_tone);
		} else {
			radio_req_vfo(false);	// al canal de antes
		}
	}
	trk.st = TR_OFF;
}

static void legend(void)
{
	static const char *const lines[] = { "SK1  acercar     SK2  alejar", "2 4 6 8  mover   5  mi posicion",
					     "BACK  salir del mapa" };
	const int h = ui_layout.tiny->h + 3, w = 200, x = (ax0 + ax1 - w) / 2, y = ay1 - 3 * h - 26;	// abajo: el centro es la posicion
	gfx_fill(x - 2, y - 2, w + 4, 3 * h + 8, RGB565(0x20, 0x20, 0x20));
	gfx_fill(x, y, w, 3 * h + 4, RGB565(0xFF, 0xFF, 0xF0));
	for (int i = 0; i < 3; i++)
		gfx_text(ui_layout.tiny, x + 6, y + 3 + i * h, lines[i], RGB565(0x14, 0x14, 0x14));
}

static void map_draw(void)
{
	const uint32_t t0 = hal_millis();
	const color_t paper = RGB565(0xEC, 0xE8, 0xDC), ink = RGB565(0x14, 0x14, 0x14);
	track_service();
	if (pk.state == PK_UNKNOWN)
		pack_open();
	if (pk.state == PK_CHECKING) {
		pack_check_step();
		if (pk.state == PK_CHECKING)
			ui_dirty();	// la siguiente parte enseguida
	}
	// F13: el mapa se dibuja desde que se abre; el CRC se verifica por partes mientras tanto (antes la pantalla esperaba)
	const bool map = pk.state == PK_OK || pk.state == PK_CHECKING;
	if (map && !pk.told) {
		pk.told = true;
		sbuf_t n;
		sb_init(&n, map_toast, sizeof map_toast);
		sb_str(&n, "Mapa ");
		sb_str(&n, pk.name);
		sb_chr(&n, ' ');
		sb_u32(&n, (pk.size + 512u) / 1024u, 1);
		sb_str(&n, " KB");
		ui_toast(map_toast);
	}
	gfx_clear(paper);
	const int top = ui_draw_top(ui_view(), &ui_st, "Tools", trk.track ? "APRS Track" : map ? "APRS Map" : "APRS Radar");
	ax0 = 0;
	ay0 = (int16_t)top;
	ax1 = (int16_t)gfx_width();
	ay1 = (int16_t)(ui_layout.hint_y > top + 40 ? ui_layout.hint_y : gfx_height());
	map_position();
	if (mv.zoom >= MAP_ZOOMS)
		mv.zoom = MAP_ZOOMS - 1u;	// F15: nunca fuera de la tabla (una escala 0 dividia por cero)
	const int mpp = map_mpp[mv.zoom];
	if (!map && mv.have_pos && pk.state != PK_CHECKING)
		set_origin(mv.plat, mv.plon);		// radar: la posicion propia es el origen
	if (map || mv.have_pos)
		mv.ready = true;
	int32_t px = 0, py = 0;
	if (mv.have_pos) {
		to_local(mv.plat, mv.plon, &px, &py);
		if (mv.follow) {
			mv.cx = px;
			mv.cy = py;
		}
	}
	if (map) {
		const uint8_t l = mpp >= 40 ? 0 : mpp >= 10 ? 1 : 2;
		const uint32_t base = MAP_ADDR + pk.lvl[l < pk.levels ? l : pk.levels - 1u];
		draw_level(base, mpp);
		if (!rerr)
			draw_names(base, mpp);
		if (rerr)
			pk.state = PK_NONE;		// lectura fallida o paquete danado: radar desde el proximo dibujo
	} else if (mv.have_pos) {
		draw_rings(scr_x(px, mpp), scr_y(py, mpp), mpp);
	}
#if CONFIG_APRS
	if (mv.ready) {
		aprs_station_t *const sp = &map_st;
		for (uint8_t i = 0; i < ui_svc_aprs_station_count() && i < 40; i++) {
			if (!ui_svc_aprs_station(i, sp) || !sp->has_pos)
				continue;
			int32_t x, y;
			to_local(sp->lat, sp->lon, &x, &y);
			const int sx = scr_x(x, mpp), sy = scr_y(y, mpp);
			if (sx < ax0 + 3 || sx >= ax1 - 3 || sy < ay0 + 3 || sy >= ay1 - 3)
				continue;
			gfx_fill(sx - 2, sy - 2, 5, 5, RGB565(0xD2, 0x1E, 0x8C));
			gfx_text(ui_layout.tiny, sx + 4, sy - ui_layout.tiny->h, sp->call, RGB565(0xD2, 0x1E, 0x8C));
		}
	}
#endif
	if (mv.have_pos)
		own_mark(scr_x(px, mpp), scr_y(py, mpp));
	sbuf_t s;
	sb_init(&s, map_txt, sizeof map_txt);
	const uint32_t bar = (uint32_t)mpp * 50u;
	sb_u32(&s, bar >= 1000u ? bar / 1000u : bar, 1);
	sb_str(&s, bar >= 1000u ? " km " : " m ");
	sb_str(&s, mv.follow ? "GPS " : "PAN ");
	if (pk.state == PK_CHECKING) {
		sb_str(&s, "verif. ");
		sb_u32(&s, (uint32_t)((uint64_t)pk.done * 100u / pk.size), 1);
		sb_str(&s, "%");
	} else {
		sb_u32(&s, mv.draw_ms, 1);
		sb_str(&s, "ms");
	}
	gfx_fill(ax0 + 2, ay0 + 2, 50, 2, ink);		// barra de escala: 50 px
	gfx_text_bg(ui_layout.tiny, ax0 + 2, ay0 + 6, map_txt, ink, paper);
	gfx_text(ui_layout.tiny, ax1 - 10, ay0 + 4, "N", ink);
	if (!mv.have_pos) {		// aviso legible sobre el mapa claro: blanco sobre rojo oscuro, con margen
		const char *t = "Sin posicion GPS";
		int16_t w = (int16_t)gfx_text_width(ui_layout.tiny, t), y = (int16_t)(ay1 - 2 * ui_layout.tiny->h - 4);
		gfx_fill(ax0 + 2, y - 1, w + 4, ui_layout.tiny->h + 2, RGB565(0xA0, 0x10, 0x10));
		gfx_text_bg(ui_layout.tiny, ax0 + 4, y, t, RGB565(0xFF, 0xFF, 0xFF), RGB565(0xA0, 0x10, 0x10));
	}
	{				// pie derecho alineado al borde: el texto completo, sin cortes
		const char *t = map ? "(c) OpenStreetMap" : (pk.state == PK_NONE ? "Sin mapa" : NULL);
		if (t != NULL) {
			int16_t x = (int16_t)(ax1 - gfx_text_width(ui_layout.tiny, t) - 4);
			gfx_text(ui_layout.tiny, x > ax0 ? x : ax0, ay1 - ui_layout.tiny->h - 2, t, RGB565(0x30, 0x30, 0x30));
		}
	}
	if ((int32_t)(trk.legend_until - hal_millis()) > 0) {
		legend();
		ui_dirty();		// hasta que se cumpla el tiempo de la leyenda
	}
	ui_draw_bottom(&ui_st, "SK1+ SK2-  2468 mover  5 GPS");
	ui_draw_banner(&ui_st);
	mv.draw_ms = (uint16_t)(hal_millis() - t0);
}

static bool map_key(const input_event_t *ev)
{
	/* Botones laterales propios del mapa (SF_APP_KEYS): SK1 acercar, SK2 alejar; largo SK1 seguir el GPS */
	if (ev->action == ACT_HK6B_APP_SK1 || ev->action == ACT_HK6B_APP_SK2) {
		const bool sk1 = ev->action == ACT_HK6B_APP_SK1;
		if (ev->gesture == GESTURE_PRESS) {
			if (sk1 && mv.zoom + 1u < MAP_ZOOMS) mv.zoom++;
			else if (!sk1 && mv.zoom > 0) mv.zoom--;
		} else if (ev->gesture == GESTURE_LONG && sk1) {
			mv.follow = true;
			if (!mv.have_pos) ui_toast("Sin posicion GPS");
		} else {
			return true;	/* el boton es del mapa: no hace nada mas aqui */
		}
		ui_dirty();
		return true;
	}
	if (ev->gesture != GESTURE_PRESS && ev->gesture != GESTURE_REPEAT)
		return false;
	if (mv.zoom >= MAP_ZOOMS)
		mv.zoom = MAP_ZOOMS - 1u;
	const int32_t step = (int32_t)map_mpp[mv.zoom] * 60;
	switch (ev->action) {
	case ACT_DIGIT_2: case ACT_NAV_UP: mv.cy += step; mv.follow = false; break;
	case ACT_DIGIT_8: case ACT_NAV_DOWN: mv.cy -= step; mv.follow = false; break;
	case ACT_DIGIT_4: case ACT_NAV_LEFT: mv.cx -= step; mv.follow = false; break;
	case ACT_DIGIT_6: case ACT_NAV_RIGHT: mv.cx += step; mv.follow = false; break;
	case ACT_DIGIT_1: if (mv.zoom > 0) mv.zoom--; break;
	case ACT_DIGIT_3: if (mv.zoom + 1u < MAP_ZOOMS) mv.zoom++; break;
	case ACT_DIGIT_5:
		mv.follow = true;
		if (!mv.have_pos) ui_toast("Sin posicion GPS");
		break;
	default:
		return false;
	}
	ui_dirty();
	return true;
}

static void map_enter(void)
{
	trk.legend_until = hal_millis() + 4000u;	// F14: la leyenda de teclas los primeros 4 s
	if (pk.state == PK_NONE)
		pk.state = PK_UNKNOWN;	// pudo grabarse un mapa nuevo: se vuelve a leer la cabecera (y el CRC)
	if (!mv.ready) {
		mv.zoom = 0;		// F13: de lejos: se ve la region entera y donde hay mapa
		mv.follow = true;
	}
}

static void map_leave(void)
{
	track_stop();		// F14: el radio vuelve a donde estaba
}

const ui_scr_def_t hk6b_map_screen = {
	.name = "hk6b-aprs-map", .flags = SF_FIELD | SF_APP_KEYS, .key = map_key, .draw = map_draw, .enter = map_enter,
#if CONFIG_BACKLIGHT_TEST || CONFIG_SATELLITE_TLE
	.leave = map_leave,
#endif
};

/* F14: menu al entrar: 1 Seguimiento APRS (cambia a la frecuencia APRS), 2 Mi posicion (no toca la frecuencia) */
static char menu_val[24];

static uint16_t menu_count(void) { return 2; }

static void menu_item(uint16_t i, ui_item_t *it)
{
	it->num = (char)('1' + i);
	if (i == 0) {
		str_copy(it->label, sizeof it->label, "Seguimiento APRS");
		aprs_view_t av;
		sbuf_t b;
		sb_init(&b, menu_val, sizeof menu_val);
		if (ui_svc_aprs_view(&av) && av.freq_hz != 0u)
			sb_freq(&b, av.freq_hz);
		else
			sb_str(&b, "sin frec.");
		str_copy(it->value, sizeof it->value, menu_val);
	} else {
		str_copy(it->label, sizeof it->label, "Mi posicion");
		str_copy(it->value, sizeof it->value, "esta frec.");
	}
}

static void menu_select(uint16_t i, bool hold)
{
	(void)hold;
	trk.track = i == 0;
	if (trk.track) {
		trk.st = TR_START;
		trk.t0 = hal_millis();
		if (ui_view()->scan != 0)
			radio_req_scan(RSCAN_STOP);	// el escaneo se detiene (al salir queda en el canal)
	}
	ui_push(SCR_HK6B_MAP, 0);
}

static const char *menu_title(void) { return "APRS Map"; }

const ui_scr_def_t hk6b_map_menu_screen = {
	.name = "hk6b-aprs-map-menu", .flags = SF_LIST | SF_NUMBERED | SF_FIELD,
	.count = menu_count, .item = menu_item, .select = menu_select, .title = menu_title,
};
#endif
