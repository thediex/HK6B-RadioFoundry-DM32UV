# HK6B V11 P130 R2 - Baofeng DM-32UV

## What's new / Novedades

- APRS Map: offline street map of any region of the world (roads and streets from OpenStreetMap) with the APRS
  stations drawn on top. Without a map the app shows a radar view with distance rings.
- Two modes on entry: APRS tracking (switches to the APRS frequency and returns to your channel on exit) and My position.
- Side key function "APRS Map" (Settings > Keys). Inside the map: SK1 / SK2 zoom in and out, 2 / 4 / 6 / 8 move,
  5 returns to the GPS position.
- New Maps page (https://haking-test.org/dm32uv/mapas/): choose an area, check that it fits (4 MiB, up to 480 km
  across), download it in parts with automatic retries, convert it in the browser and write it through the
  programming cable.
- The map lives in the external flash at 0xB00000-0xEFFFFF (4 MiB); the CPS area and the DMR ID database end below it.
- APRS receive fixed for transmitters such as the Quansheng UV-K10PRO, with one-bit repair.
- On-screen notice for every APRS packet received.
- Stable GPS position outdoors: one sentence without a fix no longer drops the fix given a moment before.
- R2 fix: the radio no longer restarts when you keep zooming the map in past its closest scale (the zoom table count
  was taken in bytes instead of entries, which led to a division by zero).
- R2: ASOREC mark under HK6B on the boot screen, shown for 5 seconds.
- All P129 R2 features kept.

## Guia rapida

1. Instala o actualiza en https://haking-test.org/dm32uv/ (enciende el radio normal; no uses SK1 + PTT).
2. Entra a Mapas (enlace arriba a la derecha): elige la zona, la pagina revisa si cabe, la descarga, la convierte
   y la graba por el cable de programacion.
3. En el radio: Tools > APRS Map, o la funcion "APRS Map" en un boton lateral (Settings > Keys).
   SK1 acerca, SK2 aleja, 2 / 4 / 6 / 8 mueven, 5 vuelve al GPS.

## Validation / Validacion

- Physical DM-32UV testing by the owner: map written from the live Maps page (Risaralda, 2,360.5 KiB,
  591 sectors in 4 min 16 s) and shown on the radio; zoom fix, 5 s boot screen with ASOREC: PASS.
- Zoom restart: cause read from the radio's crash log (divide by zero in the map's screen projection) and
  reproduced on the PC with UBSan before the fix.
- C-SKY GCC 14 build and stack check PASS (UI task 208 bytes free).
- Host tests: map zoom (20 presses past the closest scale), uiFlowTest, uiFlowTestNoColor, gfxTest: PASS.
- The browser map converter gives the same bytes as the reference Python converter.

## Firmware

File: HK6B-V11-P130-R2.bin
Size: 814828 bytes

SHA256:
567aa12f3009ba478e41898066e442143d184ba8539a4a8747112b421accd8e9

Build: P130-F15 on the P129 R2 publication base (73039d6b).

No proprietary codec, personal codeplug or privacy keys are included.

## Installation center

https://haking-test.org/dm32uv/

Install from factory firmware or update from P121, P126, P127, P128, P129 or P130. An installed P130 R2 is detected
and not rewritten. Power the radio on normally: the page puts it in update mode by itself (do not hold SK1 + PTT).

Maps: https://haking-test.org/dm32uv/mapas/ - map data (c) OpenStreetMap contributors (ODbL).

Development supported by ASOREC.
