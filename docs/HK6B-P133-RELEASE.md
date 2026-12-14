# HK6B V12 P133 - Baofeng DM-32UV

## What's new / Novedades

- Solid digits (Settings > Display > Solid digits): the frequency on the home screen and in the Air Band app is drawn
  with continuous, thicker and taller strokes instead of the seven-segment display, for people who find the segments
  hard to read (requested by a colleague with astigmatism).
- Digit color (Settings > Display > Digit color): amber, green, white, yellow, orange, red, cyan or light blue, with
  solid digits or seven segments. The frequency stays red while transmitting; the Night theme uses its own color.
- Calls in large text on the HK6B home screen: the NXDN and P25 caller ID shows the name (alias, two lines when long),
  the ID and the talk group in large letters; on DMR the caller and the group are large, the ID, slot and talker alias
  medium. The classic screen does not change.
- Frequency Copy > DMR FIND works from any channel or VFO (FM, DMR, NXDN, P25, DMR with a privacy key): it no longer
  says "DMR unavailable". While it searches the radio listens on that frequency in FM; exiting returns to the origin
  channel or VFO.
- All P132 features kept.

## Guia rapida

Ajustes > Pantalla > Numeros solidos: Si. Ajustes > Pantalla > Color de numeros: cada OK pasa al siguiente color.
Manual: https://haking-test.org/dm32uv/manual.html#es-numeros

## Validation / Validacion

- C-SKY GCC 14 build (P133-F05): FLASH 92.57 %, RAM 99.40 %; stack check: every task fits (UI 208 bytes free).
- Host tests: core and UI suites: PASS. UI simulator layout check: 1584 screens, every theme, 0 problems.
- Field: runs on the author's DM-32UV; DMR FIND, solid digits and digit colors checked on the radio.

## Firmware

File: HK6B-V12-P133.bin
Size: 834204 bytes

SHA256:
4ff3e7084fe95f56a046cb732eb03263c0229c99e86691e50e6af6a6fa423d73

Build: P133-F05 on P132 (P132-R3).

No proprietary codec, personal codeplug or privacy keys are included.

## Installation center

https://haking-test.org/dm32uv/

Install from factory firmware or update from P121, P126, P127, P128, P129, P129 R2, P130, P130 R2, P131 or P132.
An installed P133 is detected and not rewritten. For Update, power the radio on normally (do not hold SK1 + PTT).

Development supported by ASOREC.
